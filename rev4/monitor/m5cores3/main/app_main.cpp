// UART monitor for the rev.4 Electrostatic Level Meter on an M5Stack CoreS3.
//
// A reader task collects "<bias>, <P>, <N>" lines from the meter's TXOUT on
// G1 and keeps the latest sample; the main loop shows it on the meter. The
// meter's report interval is set over G2 ("interval <ms>") to match the
// frame rate.

#include <M5Unified.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "config.hpp"
#include "line_parser.hpp"
#include "meter_view.hpp"

namespace {

constexpr uart_port_t UART_PORT = UART_NUM_1;

struct Latest {
  LineParser::Sample sample{0, 0, 0};
  int64_t time_us = 0;      // esp_timer time of the last valid line, 0 = none
  uint32_t lines = 0;       // valid lines received so far
};

portMUX_TYPE g_latest_mux = portMUX_INITIALIZER_UNLOCKED;
Latest g_latest;

void uartInit() {
  uart_config_t uc = {};
  uc.baud_rate = cfg::UART_BAUD;
  uc.data_bits = UART_DATA_8_BITS;
  uc.parity = UART_PARITY_DISABLE;
  uc.stop_bits = UART_STOP_BITS_1;
  uc.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  uc.source_clk = UART_SCLK_DEFAULT;
  ESP_ERROR_CHECK(uart_driver_install(UART_PORT, 2048, 0, 0, nullptr, 0));
  ESP_ERROR_CHECK(uart_param_config(UART_PORT, &uc));
  ESP_ERROR_CHECK(uart_set_pin(UART_PORT, cfg::UART_TX_GPIO, cfg::UART_RX_GPIO,
                               UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
  // Pull the input up so an open RX line idles high instead of floating.
  ESP_ERROR_CHECK(gpio_set_pull_mode(static_cast<gpio_num_t>(cfg::UART_RX_GPIO),
                                     GPIO_PULLUP_ONLY));
}

// Asks the meter to report every REQUEST_INTERVAL_MS.
void requestInterval() {
  char cmd[24];
  const int n = std::snprintf(cmd, sizeof cmd, "interval %d\r\n", cfg::REQUEST_INTERVAL_MS);
  uart_write_bytes(UART_PORT, cmd, n);
}

void readerTask(void *) {
  LineParser parser;
  uint8_t buf[128];
  for (;;) {
    // Wait for the first byte, then take whatever else has already arrived.
    // (uart_read_bytes restarts its timeout every time the ring buffer runs
    // dry, so asking for a full buffer with a timeout would not return until
    // the buffer is full as long as lines keep coming faster than the timeout.)
    int n = uart_read_bytes(UART_PORT, buf, 1, portMAX_DELAY);
    if (n <= 0) continue;
    size_t avail = 0;
    uart_get_buffered_data_len(UART_PORT, &avail);
    if (avail > 0) {
      avail = std::min(avail, sizeof buf - 1);
      n += uart_read_bytes(UART_PORT, buf + 1, avail, 0);
    }
    for (int i = 0; i < n; ++i) {
      LineParser::Sample s;
      if (!parser.feed(buf[i], &s)) continue;
      const int64_t now = esp_timer_get_time();
      portENTER_CRITICAL(&g_latest_mux);
      g_latest.sample = s;
      g_latest.time_us = now;
      ++g_latest.lines;
      portEXIT_CRITICAL(&g_latest_mux);
    }
  }
}

Latest latest() {
  portENTER_CRITICAL(&g_latest_mux);
  const Latest l = g_latest;
  portEXIT_CRITICAL(&g_latest_mux);
  return l;
}

}  // namespace

extern "C" void app_main() {
  auto m5cfg = M5.config();
  m5cfg.internal_spk = false;
  m5cfg.internal_mic = false;
  m5cfg.internal_imu = false;
  m5cfg.internal_rtc = false;
  M5.begin(m5cfg);
  M5.Display.setRotation(1);
  M5.Display.setBrightness(160);
  M5.Display.fillScreen(TFT_BLACK);

  MeterView view;
  if (!view.init()) {
    M5.Display.setTextSize(2);
    M5.Display.drawString("canvas alloc failed", 10, 10);
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
  }

  uartInit();
  xTaskCreate(readerTask, "uart_rx", 4096, nullptr, 5, nullptr);
  std::printf("staticmeter monitor: RX GPIO%d, TX GPIO%d @ %d bps, requesting interval %d ms\n",
              cfg::UART_RX_GPIO, cfg::UART_TX_GPIO, cfg::UART_BAUD, cfg::REQUEST_INTERVAL_MS);

  int64_t last_log_us = esp_timer_get_time();
  int frames = 0;
  uint32_t last_lines = 0;
  int64_t draw_acc = 0, wait_acc = 0;
  bool prev_signal = false;
  for (;;) {
    const int64_t now = esp_timer_get_time();
    const Latest l = latest();
    const bool signal = l.time_us != 0 && (now - l.time_us) < cfg::SIGNAL_TIMEOUT_US;
    if (signal && !prev_signal) requestInterval();   // the meter has (re)appeared
    prev_signal = signal;

    const float bias = static_cast<float>(l.sample.bias) / cfg::BIAS_FULL;
    MeterView::State st;
    st.needle = signal ? bias : 0.0f;
    st.bias = bias;
    st.n = l.sample.n / cfg::FIXED_ONE;
    st.p = l.sample.p / cfg::FIXED_ONE;
    st.signal = signal;
    // Paced by the bus: draw() returns once the previous frame has been sent.
    view.draw(st);
    ++frames;
    draw_acc += view.drawTimeUs();
    wait_acc += view.waitTimeUs();

    if (now - last_log_us >= 1000 * 1000) {
      const float sec = (now - last_log_us) * 1e-6f;
      const float rate = (l.lines - last_lines) / sec;
      std::printf("%s bias=%+ld N=%.1f P=%.1f | rx %.0f lines/s | %.1f fps, draw %lld us, bus wait %lld us\n",
                  signal ? "ok" : "NO SIGNAL", static_cast<long>(l.sample.bias), st.n, st.p,
                  rate, frames / sec,
                  static_cast<long long>(draw_acc / frames),
                  static_cast<long long>(wait_acc / frames));
      // The meter reverts to its default interval after a reset: if the line
      // rate is off by more than a quarter, ask again.
      const float expected = 1000.0f / cfg::REQUEST_INTERVAL_MS;
      if (signal && (rate < expected * 0.75f || rate > expected * 1.25f)) requestInterval();
      last_log_us = now;
      last_lines = l.lines;
      frames = 0;
      draw_acc = wait_acc = 0;
    }
    // The bus wait above blocks without yielding; give the idle task and
    // the UART reader a moment each frame.
    vTaskDelay(1);
  }
}
