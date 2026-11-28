// Parses the meter's serial stream: lines of "<bias>, <P>, <N>" terminated by
// CR/LF. Bytes before the first line terminator are discarded so that a
// stream joined mid-line resynchronises on its own.
#pragma once

#include <cstddef>
#include <cstdint>

class LineParser {
 public:
  struct Sample {
    int32_t bias;    // -65536..+65536
    uint16_t p;      // 8.8 fixed point, 0..65280
    uint16_t n;
  };

  // Feeds one byte. Returns true when a complete, valid line was parsed into
  // *out.
  bool feed(uint8_t c, Sample *out);

 private:
  static constexpr size_t MAX_LINE = 31;

  bool parse(Sample *out) const;

  char buf_[MAX_LINE + 1];
  size_t len_ = 0;
  bool synced_ = false;
};
