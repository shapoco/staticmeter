// USB CDC-ACM for CH552. See usb_cdc.h.
//
// Based on the WCH CDC example as distributed in Blinkinlabs/ch554_sdcc
// (examples/usb_device_cdc/main.c). The UART1 bridge, the suspend-to-sleep
// behaviour and the debug printf have been removed; a small API for the
// application and a 1200 bps bootloader trigger have been added.

#include <stdint.h>
#include <string.h>

#include <ch554.h>
#include <ch554_usb.h>

#include "usb_cdc.h"

// ---------------------------------------------------------------------------
// Endpoint buffers (fixed XRAM addresses below XRAM_LOC, see Makefile)
// ---------------------------------------------------------------------------
__xdata __at (0x0000) uint8_t Ep0Buffer[DEFAULT_ENDP0_SIZE];   // EP0 OUT/IN
__xdata __at (0x0040) uint8_t Ep1Buffer[DEFAULT_ENDP1_SIZE];   // EP1 IN (notification, unused)
__xdata __at (0x0080) uint8_t Ep2Buffer[2 * MAX_PACKET_SIZE];  // EP2 OUT (first half) / IN (second half)

#define EP2_IN_BUF (Ep2Buffer + MAX_PACKET_SIZE)

// ---------------------------------------------------------------------------
// Descriptors
// ---------------------------------------------------------------------------
#define USB_VID 0x1A86   // WCH
#define USB_PID 0x5722   // WCH CDC example PID; replace if you obtain your own

__code uint8_t DevDesc[] = {
    0x12, 0x01, 0x10, 0x01,             // bLength, DEVICE, bcdUSB 1.10
    0x02, 0x00, 0x00,                   // class CDC, subclass 0, protocol 0
    DEFAULT_ENDP0_SIZE,
    USB_VID & 0xFF, USB_VID >> 8,
    USB_PID & 0xFF, USB_PID >> 8,
    0x00, 0x01,                         // bcdDevice 1.00
    0x01, 0x02, 0x03,                   // iManufacturer, iProduct, iSerialNumber
    0x01                                // bNumConfigurations
};

__code uint8_t CfgDesc[] = {
    // Configuration: 2 interfaces, 67 bytes total, bus powered, 100 mA
    0x09, 0x02, 0x43, 0x00, 0x02, 0x01, 0x00, 0x80, 0x32,
    // Interface 0: CDC communication class, 1 endpoint
    0x09, 0x04, 0x00, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00,
    0x05, 0x24, 0x00, 0x10, 0x01,       // header functional descriptor, CDC 1.10
    0x05, 0x24, 0x01, 0x00, 0x00,       // call management
    0x04, 0x24, 0x02, 0x02,             // ACM: line coding + control line state
    0x05, 0x24, 0x06, 0x00, 0x01,       // union: control 0, data 1
    0x07, 0x05, 0x81, 0x03, 0x08, 0x00, 0xFF,   // EP1 IN interrupt, 8 bytes
    // Interface 1: CDC data class, 2 endpoints
    0x09, 0x04, 0x01, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00,
    0x07, 0x05, 0x02, 0x02, 0x40, 0x00, 0x00,   // EP2 OUT bulk, 64 bytes
    0x07, 0x05, 0x82, 0x02, 0x40, 0x00, 0x00,   // EP2 IN bulk, 64 bytes
};

__code uint8_t LangDes[] = { 0x04, 0x03, 0x09, 0x04 };   // en-US

// String descriptors are UTF-16LE: length byte = 2 + 2 * chars.
__code uint8_t Manuf_Des[] = {
    2 + 2 * 7, 0x03,
    's', 0, 'h', 0, 'a', 0, 'p', 0, 'o', 0, 'c', 0, 'o', 0,
};

__code uint8_t Prod_Des[] = {
    2 + 2 * 25, 0x03,
    'E', 0, 'l', 0, 'e', 0, 'c', 0, 't', 0, 'r', 0, 'o', 0, 's', 0, 't', 0, 'a', 0, 't', 0, 'i', 0, 'c', 0,
    ' ', 0, 'L', 0, 'e', 0, 'v', 0, 'e', 0, 'l', 0, ' ', 0, 'M', 0, 'e', 0, 't', 0, 'e', 0, 'r', 0,
};

__code uint8_t SerDes[] = {
    2 + 2 * 4, 0x03,
    'r', 0, 'e', 0, 'v', 0, '4', 0,
};

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
#define SET_LINE_CODING         0x20
#define GET_LINE_CODING         0x21
#define SET_CONTROL_LINE_STATE  0x22

static uint16_t SetupLen;
static uint8_t SetupReq, UsbConfig;
static const uint8_t *pDescr;
#define UsbSetupBuf ((PUSB_SETUP_REQ)Ep0Buffer)

// 115200 bps, 1 stop bit, no parity, 8 data bits (only reported back to the host)
static __xdata uint8_t LineCoding[7] = { 0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08 };

static volatile __idata uint8_t rx_count = 0;      // bytes left in EP2 OUT buffer
static volatile __idata uint8_t rx_pos = 0;        // read position in EP2 OUT buffer
static volatile __idata uint8_t tx_busy = 0;       // EP2 IN packet pending

static volatile __idata uint8_t baud_is_1200 = 0;
volatile __idata uint8_t usb_cdc_boot_request = 0;
volatile __idata uint8_t usb_cdc_dtr = 0;

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
uint8_t usb_cdc_configured(void)
{
    return UsbConfig;
}

uint8_t usb_cdc_write(const uint8_t *buf, uint8_t len)
{
    if (!UsbConfig || tx_busy) return 0;
    if (len > MAX_PACKET_SIZE) len = MAX_PACKET_SIZE;
    memcpy(EP2_IN_BUF, buf, len);
    UEP2_T_LEN = len;
    tx_busy = 1;
    UEP2_CTRL = UEP2_CTRL & ~MASK_UEP_T_RES | UEP_T_RES_ACK;
    return len;
}

int16_t usb_cdc_read(void)
{
    uint8_t c;
    if (!rx_count) return -1;
    c = Ep2Buffer[rx_pos++];
    rx_count--;
    if (!rx_count) {
        // Buffer drained: let the host send the next packet.
        UEP2_CTRL = UEP2_CTRL & ~MASK_UEP_R_RES | UEP_R_RES_ACK;
    }
    return c;
}

// ---------------------------------------------------------------------------
// Initialisation
// ---------------------------------------------------------------------------
static void usb_device_cfg(void)
{
    USB_CTRL = 0x00;
    USB_CTRL &= ~bUC_HOST_MODE;
    USB_CTRL |= bUC_DEV_PU_EN | bUC_INT_BUSY | bUC_DMA_EN;   // device mode, pull-up on, NAK while busy
    USB_DEV_AD = 0x00;
    USB_CTRL &= ~bUC_LOW_SPEED;
    UDEV_CTRL &= ~bUD_LOW_SPEED;                             // full speed
    UDEV_CTRL = bUD_PD_DIS;                                  // no DP/DM pull-down
    UDEV_CTRL |= bUD_PORT_EN;
}

static void usb_endpoint_cfg(void)
{
    UEP1_DMA = (uint16_t)Ep1Buffer;
    UEP2_DMA = (uint16_t)Ep2Buffer;
    UEP2_3_MOD = 0xCC;                                       // EP2 single buffer, IN+OUT
    UEP2_CTRL = bUEP_AUTO_TOG | UEP_T_RES_NAK | UEP_R_RES_ACK;
    UEP1_CTRL = bUEP_AUTO_TOG | UEP_T_RES_NAK;
    UEP0_DMA = (uint16_t)Ep0Buffer;
    UEP4_1_MOD = 0x40;                                       // EP1 IN buffer; EP0 single buffer
    UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
}

static void usb_int_cfg(void)
{
    USB_INT_EN |= bUIE_SUSPEND | bUIE_TRANSFER | bUIE_BUS_RST;
    USB_INT_FG |= 0x1F;
    IE_USB = 1;
}

void usb_cdc_init(void)
{
    usb_device_cfg();
    usb_endpoint_cfg();
    usb_int_cfg();
    UEP0_T_LEN = 0;
    UEP1_T_LEN = 0;
    UEP2_T_LEN = 0;
}

// ---------------------------------------------------------------------------
// Interrupt handler
// ---------------------------------------------------------------------------
void usb_isr(void) __interrupt(INT_NO_USB)
{
    uint16_t len;

    if (UIF_TRANSFER) {
        switch (USB_INT_ST & (MASK_UIS_TOKEN | MASK_UIS_ENDP)) {

        case UIS_TOKEN_IN | 1:                              // EP1 IN (notification): nothing to send
            UEP1_T_LEN = 0;
            UEP1_CTRL = UEP1_CTRL & ~MASK_UEP_T_RES | UEP_T_RES_NAK;
            break;

        case UIS_TOKEN_IN | 2:                              // EP2 IN collected by host
            UEP2_T_LEN = 0;
            UEP2_CTRL = UEP2_CTRL & ~MASK_UEP_T_RES | UEP_T_RES_NAK;
            tx_busy = 0;
            break;

        case UIS_TOKEN_OUT | 2:                             // EP2 OUT received
            if (U_TOG_OK) {
                rx_count = USB_RX_LEN;
                rx_pos = 0;
                // NAK further packets until the application has drained the buffer
                UEP2_CTRL = UEP2_CTRL & ~MASK_UEP_R_RES | UEP_R_RES_NAK;
            }
            break;

        case UIS_TOKEN_SETUP | 0:
            len = USB_RX_LEN;
            if (len == sizeof(USB_SETUP_REQ)) {
                SetupLen = ((uint16_t)UsbSetupBuf->wLengthH << 8) | UsbSetupBuf->wLengthL;
                len = 0;
                SetupReq = UsbSetupBuf->bRequest;
                if ((UsbSetupBuf->bRequestType & USB_REQ_TYP_MASK) != USB_REQ_TYP_STANDARD) {
                    // Class requests (CDC ACM)
                    switch (SetupReq) {
                    case GET_LINE_CODING:
                        pDescr = LineCoding;
                        len = sizeof(LineCoding);
                        len = SetupLen >= DEFAULT_ENDP0_SIZE ? DEFAULT_ENDP0_SIZE : SetupLen;
                        memcpy(Ep0Buffer, pDescr, len);
                        SetupLen -= len;
                        pDescr += len;
                        break;
                    case SET_CONTROL_LINE_STATE:
                        usb_cdc_dtr = UsbSetupBuf->wValueL & 0x01;
                        if (!usb_cdc_dtr && baud_is_1200) {
                            usb_cdc_boot_request = 1;
                        }
                        break;
                    case SET_LINE_CODING:
                        break;                              // data arrives in the OUT stage
                    default:
                        len = 0xFF;
                        break;
                    }
                } else {
                    // Standard requests
                    switch (SetupReq) {
                    case USB_GET_DESCRIPTOR:
                        switch (UsbSetupBuf->wValueH) {
                        case 1:
                            pDescr = DevDesc;
                            len = sizeof(DevDesc);
                            break;
                        case 2:
                            pDescr = CfgDesc;
                            len = sizeof(CfgDesc);
                            break;
                        case 3:
                            if (UsbSetupBuf->wValueL == 0) {
                                pDescr = LangDes;
                                len = sizeof(LangDes);
                            } else if (UsbSetupBuf->wValueL == 1) {
                                pDescr = Manuf_Des;
                                len = sizeof(Manuf_Des);
                            } else if (UsbSetupBuf->wValueL == 2) {
                                pDescr = Prod_Des;
                                len = sizeof(Prod_Des);
                            } else {
                                pDescr = SerDes;
                                len = sizeof(SerDes);
                            }
                            break;
                        default:
                            len = 0xFF;
                            break;
                        }
                        if (SetupLen > len) SetupLen = len;
                        len = SetupLen >= DEFAULT_ENDP0_SIZE ? DEFAULT_ENDP0_SIZE : SetupLen;
                        memcpy(Ep0Buffer, pDescr, len);
                        SetupLen -= len;
                        pDescr += len;
                        break;

                    case USB_SET_ADDRESS:
                        SetupLen = UsbSetupBuf->wValueL;
                        break;

                    case USB_GET_CONFIGURATION:
                        Ep0Buffer[0] = UsbConfig;
                        if (SetupLen >= 1) len = 1;
                        break;

                    case USB_SET_CONFIGURATION:
                        UsbConfig = UsbSetupBuf->wValueL;
                        break;

                    case USB_GET_INTERFACE:
                        break;

                    case USB_CLEAR_FEATURE:
                        if ((UsbSetupBuf->bRequestType & 0x1F) == USB_REQ_RECIP_DEVICE) {
                            len = 0xFF;                     // remote wakeup not supported
                        } else if ((UsbSetupBuf->bRequestType & USB_REQ_RECIP_MASK) == USB_REQ_RECIP_ENDP) {
                            switch (UsbSetupBuf->wIndexL) {
                            case 0x82:
                                UEP2_CTRL = UEP2_CTRL & ~(bUEP_T_TOG | MASK_UEP_T_RES) | UEP_T_RES_NAK;
                                break;
                            case 0x02:
                                UEP2_CTRL = UEP2_CTRL & ~(bUEP_R_TOG | MASK_UEP_R_RES) | UEP_R_RES_ACK;
                                break;
                            case 0x81:
                                UEP1_CTRL = UEP1_CTRL & ~(bUEP_T_TOG | MASK_UEP_T_RES) | UEP_T_RES_NAK;
                                break;
                            default:
                                len = 0xFF;
                                break;
                            }
                        } else {
                            len = 0xFF;
                        }
                        break;

                    case USB_SET_FEATURE:
                        if ((UsbSetupBuf->bRequestType & 0x1F) == USB_REQ_RECIP_DEVICE) {
                            len = 0xFF;                     // remote wakeup not supported
                        } else if ((UsbSetupBuf->bRequestType & 0x1F) == USB_REQ_RECIP_ENDP) {
                            if ((((uint16_t)UsbSetupBuf->wValueH << 8) | UsbSetupBuf->wValueL) == 0x00) {
                                switch (((uint16_t)UsbSetupBuf->wIndexH << 8) | UsbSetupBuf->wIndexL) {
                                case 0x82:
                                    UEP2_CTRL = UEP2_CTRL & (~bUEP_T_TOG) | UEP_T_RES_STALL;
                                    break;
                                case 0x02:
                                    UEP2_CTRL = UEP2_CTRL & (~bUEP_R_TOG) | UEP_R_RES_STALL;
                                    break;
                                case 0x81:
                                    UEP1_CTRL = UEP1_CTRL & (~bUEP_T_TOG) | UEP_T_RES_STALL;
                                    break;
                                default:
                                    len = 0xFF;
                                    break;
                                }
                            } else {
                                len = 0xFF;
                            }
                        } else {
                            len = 0xFF;
                        }
                        break;

                    case USB_GET_STATUS:
                        Ep0Buffer[0] = 0x00;
                        Ep0Buffer[1] = 0x00;
                        len = SetupLen >= 2 ? 2 : SetupLen;
                        break;

                    default:
                        len = 0xFF;
                        break;
                    }
                }
            } else {
                len = 0xFF;                                 // malformed setup packet
            }

            if (len == 0xFF) {
                SetupReq = 0xFF;
                UEP0_CTRL = bUEP_R_TOG | bUEP_T_TOG | UEP_R_RES_STALL | UEP_T_RES_STALL;
            } else if (len <= DEFAULT_ENDP0_SIZE) {
                UEP0_T_LEN = len;
                UEP0_CTRL = bUEP_R_TOG | bUEP_T_TOG | UEP_R_RES_ACK | UEP_T_RES_ACK;   // DATA1
            } else {
                UEP0_T_LEN = 0;
                UEP0_CTRL = bUEP_R_TOG | bUEP_T_TOG | UEP_R_RES_ACK | UEP_T_RES_ACK;
            }
            break;

        case UIS_TOKEN_IN | 0:                              // EP0 IN
            switch (SetupReq) {
            case USB_GET_DESCRIPTOR:
                len = SetupLen >= DEFAULT_ENDP0_SIZE ? DEFAULT_ENDP0_SIZE : SetupLen;
                memcpy(Ep0Buffer, pDescr, len);
                SetupLen -= len;
                pDescr += len;
                UEP0_T_LEN = len;
                UEP0_CTRL ^= bUEP_T_TOG;
                break;
            case USB_SET_ADDRESS:
                USB_DEV_AD = USB_DEV_AD & bUDA_GP_BIT | SetupLen;
                UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
                break;
            default:
                UEP0_T_LEN = 0;                             // status stage / zero-length packet
                UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
                break;
            }
            break;

        case UIS_TOKEN_OUT | 0:                             // EP0 OUT
            if (SetupReq == SET_LINE_CODING) {
                if (U_TOG_OK) {
                    memcpy(LineCoding, UsbSetupBuf, USB_RX_LEN);
                    // dwDTERate is little-endian; 1200 = 0x000004B0
                    baud_is_1200 = (LineCoding[0] == 0xB0 && LineCoding[1] == 0x04 &&
                                    LineCoding[2] == 0x00 && LineCoding[3] == 0x00);
                    UEP0_T_LEN = 0;
                    UEP0_CTRL |= UEP_R_RES_ACK | UEP_T_RES_ACK;
                }
            } else {
                UEP0_T_LEN = 0;
                UEP0_CTRL |= UEP_R_RES_ACK | UEP_T_RES_NAK;
            }
            break;

        default:
            break;
        }
        UIF_TRANSFER = 0;
    }

    if (UIF_BUS_RST) {
        UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
        UEP1_CTRL = bUEP_AUTO_TOG | UEP_T_RES_NAK;
        UEP2_CTRL = bUEP_AUTO_TOG | UEP_T_RES_NAK | UEP_R_RES_ACK;
        USB_DEV_AD = 0x00;
        UIF_SUSPEND = 0;
        UIF_TRANSFER = 0;
        UIF_BUS_RST = 0;
        rx_count = 0;
        rx_pos = 0;
        UsbConfig = 0;
        tx_busy = 0;
        usb_cdc_dtr = 0;
        baud_is_1200 = 0;
    }

    if (UIF_SUSPEND) {
        // Keep running during suspend: the MCU is powered from VBUS anyway
        // and the meter should keep working while the host sleeps.
        UIF_SUSPEND = 0;
    } else {
        USB_INT_FG = 0xFF;                                  // unexpected: clear everything
    }
}
