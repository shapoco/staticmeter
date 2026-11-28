// Electrostatic Level Meter rev.4 - CH552E firmware
//
// Samples the two level signals with the ADC continuously, averages them
// over the report interval and streams one CSV line per interval over USB
// CDC and over TXOUT (UART1):
//
//     <bias>, <P>, <N>\r\n              e.g.  -12345, 1280, 5632
//
//   bias  -65536..+65536: polarity bias, (P / P_full) - (N / N_full),
//         clamped to +-1 and scaled by 65536. Negative = negative charge.
//   P, N  averaged ADC readings in 8.8 fixed point (0..65280 = 0..255).
//
// ADC_N (P1.5 / AIN2) follows LVL_N, i.e. the blue (negative charge) side.
// ADC_P (P1.4 / AIN1) follows VCC - LVL_P, i.e. the red (positive charge)
// side, after the PNP level shifter. Both are 8-bit values referenced to
// VBUS (0..255 = 0..VCC).
//
// Commands (CR/LF terminated, no echo) are accepted on RXIN and on USB CDC:
//
//     interval <ms>      report interval, 10..10000 ms (default 100)
//
// Pin usage (MSOP-10):
//   P1.4  AIN1  ADC_P        analog input, no pull-up
//   P1.5  AIN2  ADC_N        analog input, no pull-up
//   P1.6  RXD1  RXIN         high-impedance input, no pull-up (3.3 V device)
//   P1.7  TXD1  TXOUT        left at reset default (idles high through R38/R39)
//   P3.6  UDP / P3.7  UDM    USB
//
// Bootloader: a "1200 bps touch" on the CDC port (set 1200 bps, then drop
// DTR) makes the firmware jump into the WCH ISP bootloader so that wchisp
// can reflash without pressing the Boot button.

#include <stdint.h>

#include <ch554.h>
#include <debug.h>
#include <bootloader.h>

#include "usb_cdc.h"

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------
#define DEFAULT_INTERVAL_MS  100
#define MIN_INTERVAL_MS      10
#define MAX_INTERVAL_MS      10000

#define ADC_CH_P  1                 // P1.4 / AIN1
#define ADC_CH_N  2                 // P1.5 / AIN2

// Full-scale ADC readings in 8.8 fixed point, from the circuit constants.
// LVL_N and VCC-LVL_P top out where the 7th LED of the ladder lights
// (six 1N4148 drops plus one Vbe, about 4.8 V); the ADC reference is VBUS
// (5.0 V assumed).
//   N: LVL_N * 470k/(100k+470k)          -> 4.8 * 0.8246 / 5.0 * 255 = 201.85
//   P: (VCC-LVL_P - Vbe) * 100k/120k     -> (4.8-0.6) * 0.8333 / 5.0 * 255 = 178.5
#define ADC_FULL_N_88        51674u // 201.85 * 256
#define ADC_FULL_P_88        45696u // 178.5 * 256
#define BIAS_FULL            65536UL

#define TXOUT_BAUD           115200 // TXOUT (P1.7 / TXD1), fixed

#define ACC_MAX_COUNT        1000000UL  // sampling stops here (never reached in 10 s)

// ---------------------------------------------------------------------------
// 1 ms system tick (Timer 0, mode 1, Fsys/12 = 2 MHz)
// ---------------------------------------------------------------------------
#define T0_RELOAD (65536u - (FREQ_SYS / 12u / 1000u))

static volatile __idata uint16_t tick_ms = 0;

void timer0_isr(void) __interrupt(INT_NO_TMR0)
{
    TL0 = (uint8_t)(T0_RELOAD & 0xFF);
    TH0 = (uint8_t)(T0_RELOAD >> 8);
    tick_ms++;
}

static void timer0_init(void)
{
    T2MOD &= ~bT0_CLK;                  // Fsys/12
    TMOD = (TMOD & ~(bT0_GATE | bT0_CT | MASK_T0_MOD)) | bT0_M0;   // mode 1, 16-bit
    TL0 = (uint8_t)(T0_RELOAD & 0xFF);
    TH0 = (uint8_t)(T0_RELOAD >> 8);
    TF0 = 0;
    ET0 = 1;
    TR0 = 1;
}

static uint16_t millis(void)
{
    uint16_t t;
    ET0 = 0;
    t = tick_ms;
    ET0 = 1;
    return t;
}

// ---------------------------------------------------------------------------
// GPIO
// ---------------------------------------------------------------------------
static void gpio_init(void)
{
    // P1.4, P1.5 (ADC) and P1.6 (RXIN): open-drain with pull-up disabled and
    // the output latch high -> true high-impedance inputs. This removes the
    // 5 V pull-up that would otherwise be presented to a 3.3 V device on
    // RXIN. P1.7 (TXOUT) keeps the reset default so the line idles high.
    P1_MOD_OC |= 0x70;
    P1_DIR_PU &= ~0x70;
    P1 |= 0x70;
}

// ---------------------------------------------------------------------------
// UART1 (TXD1 = P1.7 / TXOUT, RXD1 = P1.6 / RXIN): 8 bit, no parity, fixed
// baud. Receive goes through a small ring buffer filled by the interrupt;
// transmit is blocking, paced by the same interrupt.
// ---------------------------------------------------------------------------
#define RX_RING_SIZE 16             // power of two

static volatile __idata uint8_t rx_ring[RX_RING_SIZE];
static volatile __idata uint8_t rx_head = 0;      // written by the ISR
static volatile __idata uint8_t rx_tail = 0;      // read by main
static volatile __bit uart1_tx_busy = 0;

void uart1_isr(void) __interrupt(INT_NO_UART1)
{
    if (U1RI) {
        uint8_t c = SBUF1;
        uint8_t next = (rx_head + 1) & (RX_RING_SIZE - 1);
        U1RI = 0;
        if (next != rx_tail) {          // full: drop the byte
            rx_ring[rx_head] = c;
            rx_head = next;
        }
    }
    if (U1TI) {
        U1TI = 0;
        uart1_tx_busy = 0;
    }
}

static void uart1_init(void)
{
    U1SM0  = 0;                         // 8 data bits
    U1SMOD = 1;                         // fast mode: Fsys / 16 / (256 - SBAUD1)
    SBAUD1 = (uint8_t)(256u - (FREQ_SYS + 8u * TXOUT_BAUD) / (16u * TXOUT_BAUD));
    U1RI   = 0;
    U1TI   = 0;
    U1REN  = 1;
    IE_UART1 = 1;
}

// Blocking write; a 22-byte line takes ~1.9 ms at 115200 bps.
static void uart1_write(const uint8_t *buf, uint8_t len)
{
    while (len--) {
        while (uart1_tx_busy) ;
        uart1_tx_busy = 1;
        SBUF1 = *buf++;
    }
}

// Next received byte, or -1 if none is pending.
static int16_t uart1_read(void)
{
    uint8_t c;
    if (rx_tail == rx_head) return -1;
    c = rx_ring[rx_tail];
    rx_tail = (rx_tail + 1) & (RX_RING_SIZE - 1);
    return c;
}

// ---------------------------------------------------------------------------
// ADC
// ---------------------------------------------------------------------------
static void adc_init(void)
{
    ADC_CFG = (ADC_CFG & ~bADC_CLK);    // slow clock: 384 Fosc cycles per conversion
    ADC_CFG |= bADC_EN;
}

// One conversion on the given channel (~16 us plus 20 us settling).
static uint8_t adc_read(uint8_t ch)
{
    ADC_CHAN1 = (ch >> 1) & 1;
    ADC_CHAN0 = ch & 1;
    mDelayuS(20);                       // let the sample/hold settle after switching
    ADC_START = 1;
    while (ADC_START) ;
    return ADC_DATA;
}

// ---------------------------------------------------------------------------
// Arithmetic
// ---------------------------------------------------------------------------
// Rounded average of acc over cnt samples, in 8.8 fixed point. Done in two
// steps so that acc * 256 never has to fit in 32 bits.
static uint16_t avg_88(uint32_t acc, uint32_t cnt)
{
    uint32_t q = acc / cnt;                     // integer part, <= 255
    uint32_t r = acc - q * cnt;                 // remainder, < cnt
    return (uint16_t)((q << 8) + (((r << 8) + (cnt >> 1)) / cnt));
}

// v / full scaled to 0..65536, clamped.
static uint32_t norm_16(uint16_t v88, uint16_t full88)
{
    uint32_t t = ((uint32_t)v88 << 16) / full88;
    return (t > BIAS_FULL) ? BIAS_FULL : t;
}

// ---------------------------------------------------------------------------
// Output formatting (no printf: it would drag in UART0 and a lot of code)
// ---------------------------------------------------------------------------
static uint8_t put_u32(uint8_t *dst, uint32_t v)
{
    static __xdata uint8_t tmp[10];
    uint8_t n = 0, i;
    do {
        tmp[n++] = '0' + (uint8_t)(v % 10);
        v /= 10;
    } while (v);
    for (i = 0; i < n; i++) dst[i] = tmp[n - 1 - i];
    return n;
}

static uint8_t put_i32(uint8_t *dst, int32_t v)
{
    if (v < 0) {
        *dst = '-';
        return 1 + put_u32(dst + 1, (uint32_t)(-v));
    }
    return put_u32(dst, (uint32_t)v);
}

// ---------------------------------------------------------------------------
// Commands: "<name> <value>" lines, one parser state per input.
// ---------------------------------------------------------------------------
#define CMD_MAX 15

typedef struct {
    uint8_t len;
    uint8_t drop;                       // line too long: ignore until the terminator
    uint8_t buf[CMD_MAX + 1];
} cmd_buf_t;

static __xdata cmd_buf_t cmd_uart;
static __xdata cmd_buf_t cmd_usb;

static __xdata uint16_t report_interval = DEFAULT_INTERVAL_MS;
static __bit restart_request = 0;     // interval changed: restart the averaging

static const uint8_t CMD_INTERVAL[] = "interval";

static void cmd_execute(__xdata uint8_t *s, uint8_t len)
{
    uint8_t i = 0;
    uint16_t v = 0;
    uint8_t digits = 0;

    while (CMD_INTERVAL[i]) {
        if (i >= len || s[i] != CMD_INTERVAL[i]) return;
        i++;
    }
    if (i >= len || s[i] != ' ') return;
    while (i < len && s[i] == ' ') i++;
    while (i < len && s[i] >= '0' && s[i] <= '9') {
        if (v <= 6553) v = v * 10 + (s[i] - '0'); else v = 65535;
        i++;
        digits++;
    }
    while (i < len && s[i] == ' ') i++;
    if (!digits || i != len) return;

    if (v < MIN_INTERVAL_MS) v = MIN_INTERVAL_MS;
    if (v > MAX_INTERVAL_MS) v = MAX_INTERVAL_MS;
    report_interval = v;
    restart_request = 1;
}

static void cmd_feed(__xdata cmd_buf_t *cb, uint8_t c)
{
    if (c == '\r' || c == '\n') {
        if (!cb->drop && cb->len) cmd_execute(cb->buf, cb->len);
        cb->len = 0;
        cb->drop = 0;
        return;
    }
    if (cb->drop) return;
    if (cb->len >= CMD_MAX) {
        cb->drop = 1;
        return;
    }
    cb->buf[cb->len++] = c;
}

// ---------------------------------------------------------------------------
// Bootloader entry
// ---------------------------------------------------------------------------
static void jump_to_bootloader(void)
{
    EA = 0;
    USB_INT_EN = 0;
    USB_CTRL = 0x06;                    // release the D+ pull-up so the host sees a disconnect
    mDelaymS(100);
    bootloader();
    while (1) ;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
void main(void)
{
    // Large or long-lived state lives in XRAM: the 128 bytes of direct RAM
    // are shared with the stack and the USB stack.
    static __xdata uint32_t acc_n = 0, acc_p = 0;
    static __xdata uint32_t acc_count = 0;
    static __xdata uint8_t line[24];
    uint16_t last_report, now;
    uint8_t len;
    int16_t c;

    CfgFsys();                          // 24 MHz
    mDelaymS(5);
    gpio_init();
    uart1_init();
    adc_init();
    timer0_init();
    usb_cdc_init();
    cmd_uart.len = cmd_uart.drop = 0;
    cmd_usb.len = cmd_usb.drop = 0;
    EA = 1;

    last_report = millis();

    while (1) {
        now = millis();

        // Free-running sampling: one conversion per channel per pass.
        if (acc_count < ACC_MAX_COUNT) {
            acc_n += adc_read(ADC_CH_N);
            acc_p += adc_read(ADC_CH_P);
            acc_count++;
        }

        if (restart_request) {
            restart_request = 0;
            acc_n = acc_p = 0;
            acc_count = 0;
            last_report = now;
        }

        // Report every report_interval ms.
        if ((uint16_t)(now - last_report) >= report_interval) {
            last_report += report_interval;
            if ((uint16_t)(now - last_report) >= report_interval) {
                last_report = now;      // fell behind by more than a period: resync
            }
            if (acc_count) {
                static __xdata uint16_t n88, p88;
                static __xdata int32_t bias;
                n88 = avg_88(acc_n, acc_count);
                p88 = avg_88(acc_p, acc_count);
                bias = (int32_t)norm_16(p88, ADC_FULL_P_88)
                     - (int32_t)norm_16(n88, ADC_FULL_N_88);
                len = put_i32(line, bias);
                line[len++] = ',';
                line[len++] = ' ';
                len += put_u32(line + len, p88);
                line[len++] = ',';
                line[len++] = ' ';
                len += put_u32(line + len, n88);
                line[len++] = '\r';
                line[len++] = '\n';
                uart1_write(line, len);     // always
                usb_cdc_write(line, len);   // dropped if the host is not reading
            }
            acc_n = acc_p = 0;
            acc_count = 0;
        }

        // Commands from either input.
        while ((c = usb_cdc_read()) >= 0) {
            cmd_feed(&cmd_usb, (uint8_t)c);
        }
        while ((c = uart1_read()) >= 0) {
            cmd_feed(&cmd_uart, (uint8_t)c);
        }

        if (usb_cdc_boot_request) {
            jump_to_bootloader();
        }
    }
}
