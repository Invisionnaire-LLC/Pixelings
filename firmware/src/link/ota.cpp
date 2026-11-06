#include "ota.h"

#include <stdlib.h>
#include <string.h>

namespace {
int hexDigit(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

bool atEnd(char ch) { return ch == '\0' || ch == '\n' || ch == '\r'; }
}  // namespace

bool parseUpdateBegin(const char* line, UpdateBegin* out) {
  if (strncmp(line, "begin ", 6) != 0) return false;
  char* end = nullptr;
  const unsigned long n = strtoul(line + 6, &end, 10);
  if (end == line + 6 || *end != ' ' || n == 0 || n > 0xFFFFFFFFul) return false;

  UpdateBegin b;
  const char* hex = end + 1;
  for (int i = 0; i < 32; i++) {
    const int d = hexDigit(hex[i]);
    if (d < 0) return false;
    b.md5[i] = "0123456789abcdef"[d];
  }
  if (hex[32] != ' ') return false;

  const char* sig = hex + 33;
  for (int i = 0; i < 64; i++) {
    const int hi = hexDigit(sig[2 * i]), lo = hi < 0 ? -1 : hexDigit(sig[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    b.signature[i] = (uint8_t)(hi << 4 | lo);
  }
  if (!atEnd(sig[128])) return false;

  b.size = (uint32_t)n;
  *out = b;
  return true;
}
