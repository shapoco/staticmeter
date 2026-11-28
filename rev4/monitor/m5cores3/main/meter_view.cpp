#include "meter_view.hpp"

#include <esp_heap_caps.h>
#include <esp_timer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "config.hpp"

namespace {

constexpr float DEG2RAD = 3.14159265f / 180.0f;

constexpr uint16_t COL_BG = TFT_BLACK;
constexpr uint16_t COL_SCALE = TFT_LIGHTGREY;
constexpr uint16_t COL_TICK = TFT_WHITE;
constexpr uint16_t COL_NEEDLE = TFT_WHITE;
constexpr uint16_t COL_HUB = TFT_DARKGREY;
constexpr uint16_t COL_NEG = 0x5E7F;   // light blue: negative charge, left
constexpr uint16_t COL_POS = 0xF800;   // red: positive charge, right
constexpr uint16_t COL_TEXT = TFT_WHITE;
constexpr uint16_t COL_DIM = TFT_DARKGREY;
constexpr uint16_t COL_ALERT = TFT_RED;

// Needle value (-1..+1) to a clockwise angle from "up", in degrees:
// negative charge to the left, positive to the right.
inline float needleDeg(float x) { return x * cfg::METER_SWEEP_DEG; }

}  // namespace

bool MeterView::init() {
  w_ = M5.Display.width();
  h_ = M5.Display.height();
  cx_ = w_ / 2;
  cy_ = h_ - 5;
  r_scale_ = h_ * 3 / 4 + 1;  // 181 on 320x240: the needle reaches y = 54

  strip_h_ = h_ / STRIPS;
  const size_t bytes = static_cast<size_t>(w_) * strip_h_ * 2;
  for (int i = 0; i < BUFFERS; ++i) {
    buf_[i] = static_cast<uint16_t *>(heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (buf_[i] == nullptr) {
      std::printf("MeterView: strip buffer %d (%u bytes) alloc failed\n", i, (unsigned)bytes);
      return false;
    }
  }
  canvas_.setColorDepth(16);  // rgb565 in the panel's byte order
  canvas_.setBuffer(buf_[0], w_, strip_h_, 16);

  // The bus is ours alone: keep the transaction open so a transfer may run
  // on while the next frame is drawn (endWrite would wait for it).
  M5.Display.startWrite();
  return true;
}

void MeterView::draw(const State &s) {
  draw_us_ = 0;
  wait_us_ = 0;
  for (int k = 0; k < STRIPS; ++k) {
    // Draw the strip into the buffer that is not being sent.
    oy_ = k * strip_h_;
    canvas_.setBuffer(buf_[next_], w_, strip_h_, 16);
    const int64_t t0 = esp_timer_get_time();
    canvas_.fillScreen(COL_BG);
    if (s.signal) drawSector(s.needle);
    drawScale();
    drawNeedle(s.needle);
    drawReadout(s);
    const int64_t t1 = esp_timer_get_time();

    // Let the previous strip finish, then hand this one to the bus.
    if (pending_) M5.Display.waitDMA();
    const int64_t t2 = esp_timer_get_time();
    M5.Display.setWindow(0, oy_, w_ - 1, oy_ + strip_h_ - 1);
    M5.Display.writePixelsDMA(buf_[next_], w_ * strip_h_, false);
    pending_ = true;
    next_ = (next_ + 1) % BUFFERS;

    draw_us_ += t1 - t0;
    wait_us_ += t2 - t1;
  }
}

// ---------------------------------------------------------------------------
// Layers

void MeterView::fillSector(float a0_deg, float a1_deg, float r_in, float r_out, uint16_t color) {
  if (a0_deg > a1_deg) std::swap(a0_deg, a1_deg);
  const float t0 = std::tan(a0_deg * DEG2RAD), t1 = std::tan(a1_deg * DEG2RAD);
  auto hline = [&](int y, float a, float b) {
    const int xa = static_cast<int>(std::ceil(a)), xb = static_cast<int>(std::floor(b));
    if (xb >= xa) canvas_.drawFastHLine(cx_ + xa, Y(y), xb - xa + 1, color);
  };
  const int y_from = std::max(oy_, cy_ - static_cast<int>(r_out));
  const int y_to = std::min(cy_, oy_ + strip_h_);
  for (int y = y_from; y < y_to; ++y) {
    const float h = static_cast<float>(cy_ - y);   // height above the pivot
    if (h >= r_out) continue;
    const float wo = std::sqrt(r_out * r_out - h * h);
    const float wi = (h < r_in) ? std::sqrt(r_in * r_in - h * h) : 0.0f;
    const float lo = std::max(-wo, h * t0), hi = std::min(wo, h * t1);
    if (lo >= hi) continue;
    if (wi > 0.0f) {
      hline(y, lo, std::min(hi, -wi));
      hline(y, std::max(lo, wi), hi);
    } else {
      hline(y, lo, hi);
    }
  }
}

void MeterView::drawScale() {
  const float sweep = cfg::METER_SWEEP_DEG;
  const int r1 = r_scale_;
  const int r0 = r_scale_ - 4;

  // Scale band and ticks every 1/4 of full scale on both sides.
  fillSector(-sweep, sweep, r0, r1, COL_SCALE);
  for (int i = -4; i <= 4; ++i) {
    const float a = (needleDeg(i / 4.0f) - 90.0f) * DEG2RAD;   // screen angle
    const int len = (i % 2 == 0) ? 16 : 9;
    const float ca = std::cos(a), sa = std::sin(a);
    const int xa = cx_ + static_cast<int>(std::lround((r1 - len) * ca));
    const int ya = cy_ + static_cast<int>(std::lround((r1 - len) * sa));
    const int xb = cx_ + static_cast<int>(std::lround(r1 * ca));
    const int yb = cy_ + static_cast<int>(std::lround(r1 * sa));
    canvas_.drawWideLine(xa, Y(ya), xb, Y(yb), (i == 0) ? 3.0f : 2.0f, COL_TICK);
  }

  // Polarity labels at the ends of the scale and the neutral mark.
  const int ly = h_ / 2 - 30;
  canvas_.setTextDatum(middle_center);
  canvas_.setTextSize(3);
  canvas_.setTextColor(COL_NEG, COL_BG);
  canvas_.drawString("-", 24, Y(ly));
  canvas_.setTextColor(COL_POS, COL_BG);
  canvas_.drawString("+", w_ - 24, Y(ly));
  canvas_.setTextSize(2);
  canvas_.setTextColor(COL_SCALE, COL_BG);
  canvas_.drawString("0", cx_, Y(cy_ - r_scale_ - 14));
}

void MeterView::drawSector(float needle) {
  const float deg = needleDeg(std::clamp(needle, -1.0f, 1.0f));
  if (std::fabs(deg) < 0.25f) return;
  const uint16_t color = (needle < 0.0f) ? COL_NEG : COL_POS;
  fillSector(std::fmin(0.0f, deg), std::fmax(0.0f, deg), 28.0f, r_scale_ - 8.0f, color);
}

void MeterView::drawNeedle(float needle) {
  const float a = (needleDeg(std::clamp(needle, -1.0f, 1.0f)) - 90.0f) * DEG2RAD;
  const float ca = std::cos(a), sa = std::sin(a);
  const float len = r_scale_ - 2.0f;
  const float half_w = 3.0f;

  const int tx = cx_ + static_cast<int>(std::lround(len * ca));
  const int ty = cy_ + static_cast<int>(std::lround(len * sa));
  // Base corners: perpendicular to the needle direction.
  const int bx0 = cx_ + static_cast<int>(std::lround(-sa * half_w));
  const int by0 = cy_ + static_cast<int>(std::lround(ca * half_w));
  const int bx1 = cx_ - static_cast<int>(std::lround(-sa * half_w));
  const int by1 = cy_ - static_cast<int>(std::lround(ca * half_w));
  canvas_.fillTriangle(tx, Y(ty), bx0, Y(by0), bx1, Y(by1), COL_NEEDLE);
  canvas_.fillCircle(cx_, Y(cy_), 12, COL_HUB);
  canvas_.fillCircle(cx_, Y(cy_), 4, COL_NEEDLE);
}

void MeterView::drawReadout(const State &s) {
  char buf[16];
  canvas_.setTextSize(2);

  // Raw readings, bottom corners.
  canvas_.setTextDatum(bottom_left);
  canvas_.setTextColor(s.signal ? COL_TEXT : COL_DIM, COL_BG);
  std::snprintf(buf, sizeof buf, "N %5.1f", s.n);
  canvas_.drawString(buf, 6, Y(h_ - 4));
  canvas_.setTextDatum(bottom_right);
  std::snprintf(buf, sizeof buf, "P %5.1f", s.p);
  canvas_.drawString(buf, w_ - 6, Y(h_ - 4));

  // Title and the normalised bias (or the alarm) at the top.
  canvas_.setTextDatum(top_left);
  canvas_.setTextColor(COL_DIM, COL_BG);
  canvas_.drawString("ELECTROSTATIC LEVEL", 6, Y(4));
  canvas_.setTextDatum(top_right);
  if (s.signal) {
    canvas_.setTextColor(COL_TEXT, COL_BG);
    std::snprintf(buf, sizeof buf, "%+.1f", s.bias * 100.0f);
  } else {
    canvas_.setTextColor(COL_ALERT, COL_BG);
    std::snprintf(buf, sizeof buf, "NO SIGNAL");
  }
  canvas_.drawString(buf, w_ - 6, Y(4));
}
