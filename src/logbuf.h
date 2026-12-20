#pragma once

#include <Arduino.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Tiny ring buffer for the web UI system log (last 80 events since boot).
struct LogRec {
  uint32_t ms;
  char level;
  char msg[96];
};

namespace logbuf_detail {
inline constexpr size_t kMaxLogs = 80;
inline LogRec &slot(size_t i) {
  static LogRec recs[kMaxLogs];
  return recs[i];
}
inline size_t &head() {
  static size_t h = 0;
  return h;
}
inline size_t &count() {
  static size_t c = 0;
  return c;
}
}  // namespace logbuf_detail

inline void logAdd(char level, const char *fmt, ...) {
  using namespace logbuf_detail;
  LogRec &r = slot(head());
  r.ms = millis();
  r.level = level;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(r.msg, sizeof(r.msg), fmt, ap);
  va_end(ap);
  head() = (head() + 1) % kMaxLogs;
  if (count() < kMaxLogs) count()++;
}

// Copies at most maxRecs records in chronological order and returns the count.
inline size_t logSnapshot(LogRec *out, size_t maxRecs) {
  using namespace logbuf_detail;
  size_t n = count();
  if (n > maxRecs) n = maxRecs;
  size_t start = (head() + kMaxLogs - n) % kMaxLogs;
  for (size_t i = 0; i < n; i++) out[i] = slot((start + i) % kMaxLogs);
  return n;
}
