// USB CDC-ACM (virtual COM port) for CH552.
// Adapted from the WCH / Blinkinlabs ch554_sdcc usb_device_cdc example,
// with the UART bridge removed. Bulk IN is endpoint 2, bulk OUT is
// endpoint 2, the notification endpoint 1 is declared but unused.

#pragma once

#include <stdint.h>
#include <ch554.h>

// Must be visible in the translation unit that contains main() so that
// SDCC emits the interrupt vector.
void usb_isr(void) __interrupt(INT_NO_USB);

void usb_cdc_init(void);

// Non-zero once the host has configured the device.
uint8_t usb_cdc_configured(void);

// Queue up to 64 bytes for transmission. Returns the number of bytes
// accepted: 0 if the previous packet has not been collected by the host
// yet (the caller may simply drop the data). Never blocks.
uint8_t usb_cdc_write(const uint8_t *buf, uint8_t len);

// Returns the next received byte, or -1 if none is pending.
int16_t usb_cdc_read(void);

// Set when the host performed a "1200 bps touch" (set the line coding to
// 1200 bps and then dropped DTR). The main loop should jump to the
// bootloader when it sees this.
extern volatile __idata uint8_t usb_cdc_boot_request;

// Current DTR state as last set by the host.
extern volatile __idata uint8_t usb_cdc_dtr;
