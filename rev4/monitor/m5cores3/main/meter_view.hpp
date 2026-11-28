// Draws the analog meter. Centre = neutral; negative charge swings the
// needle to the left (light blue sector), positive to the right (red sector).
//
// The frame is drawn as two strips (upper and lower half) into two 16-bit
// buffers in DMA-capable internal RAM: while one strip is being sent to the
// panel by DMA, the other is drawn. Every layer is drawn for every strip,
// shifted by the strip's y offset; what falls outside the strip is clipped
// by the canvas. A full frame takes 31 ms on the bus (320x240x16 bit at the
// 40 MHz the panel accepts), so that is the frame period: about 32 fps.
#pragma once

#include <M5Unified.h>

#include <cstdint>

class MeterView {
 public:
  struct State {
    float needle;      // -1..+1
    float bias;        // the measured polarity bias, -1..+1
    float n;           // averaged ADC readings, in ADC counts (0..255)
    float p;
    bool signal;       // false -> "NO SIGNAL"
  };

  bool init();
  // Draws the frame and starts sending it; returns after the previous
  // frame's transfer has finished, i.e. paced by the bus.
  void draw(const State &s);

  // Statistics of the last frame.
  int64_t drawTimeUs() const { return draw_us_; }
  int64_t waitTimeUs() const { return wait_us_; }   // time blocked on the bus

 private:
  static constexpr int BUFFERS = 2;
  static constexpr int STRIPS = 2;

  void drawScale();
  void drawSector(float needle);
  void drawNeedle(float needle);
  void drawReadout(const State &s);
  // Fills the annular sector (angles clockwise from "up", radii r_in..r_out
  // around the pivot) with one horizontal span per row.
  void fillSector(float a0_deg, float a1_deg, float r_in, float r_out, uint16_t color);
  // Screen y to canvas y of the strip being drawn.
  int Y(int y) const { return y - oy_; }

  M5Canvas canvas_{&M5.Display};
  uint16_t *buf_[BUFFERS] = {};
  int next_ = 0;
  bool pending_ = false;
  int oy_ = 0;         // y offset of the strip being drawn

  int w_ = 0;
  int h_ = 0;
  int strip_h_ = 0;
  int cx_ = 0;         // pivot
  int cy_ = 0;
  int r_scale_ = 0;    // outer radius of the scale band

  int64_t draw_us_ = 0;
  int64_t wait_us_ = 0;
};
