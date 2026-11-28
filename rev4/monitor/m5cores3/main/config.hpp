// Build-time constants of the monitor: wiring, the meter's data format and
// the look of the needle.
#pragma once

#include <cstdint>

namespace cfg {

// ---------------------------------------------------------------------------
// Wiring: CoreS3 Port A (Grove) <-> meter J1/J2
//   G2 <- TXOUT (pin 2)    G1 -> RXIN (pin 1)    GND - GND (pin 4)
constexpr int UART_RX_GPIO = 2;
constexpr int UART_TX_GPIO = 1;
constexpr int UART_BAUD = 115200;

// ---------------------------------------------------------------------------
// Data from the rev.4 board: "<bias>, <P>, <N>" per report interval.
//   bias  -65536..+65536, (P/P_full - N/N_full) clamped to +-1, times 65536
//   P, N  averaged ADC readings in 8.8 fixed point (0..65280)
constexpr int32_t BIAS_FULL = 65536;
constexpr float FIXED_ONE = 256.0f;

// Report interval requested from the meter, matched to the ~32 fps the panel
// allows. Sent when the signal appears and whenever the measured line rate
// drifts away from it (the meter falls back to 100 ms after a reset).
constexpr int REQUEST_INTERVAL_MS = 32;

// A line older than this is shown as "NO SIGNAL".
constexpr int64_t SIGNAL_TIMEOUT_US = 1000 * 1000;

// ---------------------------------------------------------------------------
// Screen: full-scale deflection of the needle to either side, in degrees.
// Negative charge swings left, positive right.
constexpr float METER_SWEEP_DEG = 55.0f;

}  // namespace cfg
