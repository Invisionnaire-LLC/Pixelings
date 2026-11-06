#ifndef NATIVE_BUILD

#include "display.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>

#include "board.h"

static Arduino_DataBus* bus = nullptr;
static Arduino_CO5300* gfx = nullptr;

// Arduino_CO5300::begin() does everything but this panel's manufacturer
// page-0x20 driving-voltage registers (without them the screen stays black)
// and the MADCTL that puts the image upright on this board.
static void panel_fixups() {
  bus->beginWrite();
  bus->writeC8D8(0xFE, 0x20);  // manufacturer command page
  bus->writeC8D8(0x19, 0x10);  // panel driving voltage
  bus->writeC8D8(0x1C, 0xA0);  // panel driving voltage
  bus->writeC8D8(0xFE, 0x00);  // back to the user page
  bus->writeC8D8(0x36, 0x30);  // MADCTL: MV + ML, upright on the stand
  bus->endWrite();
  delay(20);
}

bool display_init() {
  bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
  gfx = new Arduino_CO5300(bus, GFX_NOT_DEFINED, 0, LCD_WIDTH, LCD_HEIGHT, 0, 0, 0, 0);
  if (!gfx->begin()) {
    Serial.println("display init failed");
    return false;
  }
  panel_fixups();
  gfx->fillScreen(0x0000);
  gfx->setBrightness(LCD_BRIGHTNESS);
  Serial.println("display up");
  return true;
}

void display_fill(uint16_t rgb565) {
  if (gfx) gfx->fillScreen(rgb565);
}

void display_push(int x, int y, int w, int h, const uint16_t* px) {
  // The non-const overload: the const one is for PROGMEM bitmaps and writes
  // one pixel per bus transaction (seconds per frame); this one bulk-writes.
  if (gfx) gfx->draw16bitRGBBitmap(x, y, const_cast<uint16_t*>(px), w, h);
}

void display_set_brightness(uint8_t level) {
  if (gfx) gfx->setBrightness(level);
}

#endif
