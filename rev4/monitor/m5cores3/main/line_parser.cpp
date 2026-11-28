#include "line_parser.hpp"

#include <cstdlib>

#include "config.hpp"

bool LineParser::feed(uint8_t c, Sample *out) {
  if (c == '\n' || c == '\r') {
    bool ok = false;
    if (synced_ && len_ > 0) {
      buf_[len_] = '\0';
      ok = parse(out);
    }
    // An empty line is the second half of a CR LF pair: nothing to do.
    synced_ = true;
    len_ = 0;
    return ok;
  }
  if (!synced_) return false;
  if (len_ >= MAX_LINE) {
    // Garbage or a run of noise: drop it and wait for the next terminator.
    synced_ = false;
    len_ = 0;
    return false;
  }
  buf_[len_++] = static_cast<char>(c);
  return false;
}

namespace {

// Reads one decimal field; *s is left after the separator (or at the end).
bool field(const char **s, char sep, long *v) {
  char *end;
  *v = std::strtol(*s, &end, 10);
  if (end == *s) return false;
  while (*end == ' ') ++end;
  if (*end != sep) return false;
  *s = (sep == '\0') ? end : end + 1;
  return true;
}

}  // namespace

bool LineParser::parse(Sample *out) const {
  const char *s = buf_;
  long bias, p, n;
  if (!field(&s, ',', &bias) || !field(&s, ',', &p) || !field(&s, '\0', &n)) return false;
  if (bias < -cfg::BIAS_FULL || bias > cfg::BIAS_FULL) return false;
  if (p < 0 || p > 255 * 256 || n < 0 || n > 255 * 256) return false;
  out->bias = static_cast<int32_t>(bias);
  out->p = static_cast<uint16_t>(p);
  out->n = static_cast<uint16_t>(n);
  return true;
}
