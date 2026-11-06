#pragma once

#include <stdint.h>

// QSPI bus and CO5300 panel. Call after board_power_init(). Returns false
// when the panel does not answer.
bool display_init();
void display_fill(uint16_t rgb565);
// Pushes a w x h block of RGB565 pixels with its top-left at x, y.
void display_push(int x, int y, int w, int h, const uint16_t* px);
void display_set_brightness(uint8_t level);
