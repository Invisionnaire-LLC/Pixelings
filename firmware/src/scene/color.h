// Colours: 8-bit RGB in the scene, RGB565 in the buffers.
#pragma once

#include <stdint.h>

struct Rgb {
  uint8_t r, g, b;
};

constexpr uint16_t rgb565(Rgb c) {
  return (uint16_t)(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));
}

// Back to 8 bits per channel (low bits zero).
constexpr Rgb unpack565(uint16_t p) {
  return Rgb{(uint8_t)(((p >> 11) & 0x1F) << 3), (uint8_t)(((p >> 5) & 0x3F) << 2),
             (uint8_t)((p & 0x1F) << 3)};
}

// `over` at `alpha` (255 = opaque) on top of `under`, in RGB565 directly:
// one multiply on all three channels at once (32 alpha steps). The C6 has no
// FPU and a slow divider; the glow alone blends tens of thousands of pixels.
inline uint16_t blend565(uint16_t under, uint16_t over, uint8_t alpha) {
  if (alpha >= 252) return over;
  const uint32_t a5 = (alpha + 4u) >> 3;
  if (a5 == 0) return under;
  const uint32_t bg = (under | ((uint32_t)under << 16)) & 0x07E0F81Fu;
  const uint32_t fg = (over | ((uint32_t)over << 16)) & 0x07E0F81Fu;
  const uint32_t mixed = ((((fg - bg) * a5) >> 5) + bg) & 0x07E0F81Fu;
  return (uint16_t)((mixed >> 16) | mixed);
}

inline uint16_t blend565(uint16_t under, Rgb over, uint8_t alpha) { return blend565(under, rgb565(over), alpha); }
