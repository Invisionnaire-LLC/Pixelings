// Waveshare ESP32-C6-Touch-AMOLED-2.16: pins and constants.
//
// Pin assignments follow Waveshare's BSP for this board (and Clawdmeter's
// port of it, which proved them on this exact hardware).
#pragma once

#include <stdint.h>

#define LCD_WIDTH  480
#define LCD_HEIGHT 480

// QSPI display (CO5300 / SH8601 family). No reset GPIO: the panel's reset is
// the AXP2101's ALDO3 rail, pulsed in board_power_init().
#define LCD_CS    15
#define LCD_SCLK  0
#define LCD_SDIO0 1
#define LCD_SDIO1 2
#define LCD_SDIO2 3
#define LCD_SDIO3 4

// I2C bus shared by the PMU, touch and IMU.
#define IIC_SDA 8
#define IIC_SCL 7
#define AXP2101_ADDR 0x34

#define LCD_BRIGHTNESS 200

// The band's panel colour, rgb(21,21,21), as RGB565: the scene's own
// COLOR_BACKGROUND, so a boot fill and a drawn strip match exactly.
#define BG_565 ((uint16_t)0x10A2)
