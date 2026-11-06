#ifndef NATIVE_BUILD

#include "sensors.h"

#include <Arduino.h>
#include <SensorQMI8658.hpp>
#include <TouchDrvCSTXXX.hpp>
#include <Wire.h>

#include "../sense/motion.h"
#include "board.h"
#include "power.h"

// Touch: CST9217, register-compatible with the CST92xx driver. Pins and the
// axis swap/mirror as Waveshare's BSP and Clawdmeter's port have them for
// this panel's upright orientation (MADCTL 0x30).
#define TP_INT 5
#define TP_RST 11
#define CST92XX_ADDR 0x5A
// The side buttons, active low: BOOT and KEY (KEY found by Clawdmeter's port).
#define BTN_BOOT 9
#define BTN_KEY 10

static SensorQMI8658 imu;
static TouchDrvCST92xx touch;
static MotionSense motion;
static TouchSense touchSense;
static ButtonSense buttons;
static SensorStatus status;
static volatile bool touchIrq = false;
static bool pressed = false;
static int touchX = 0, touchY = 0;
static uint32_t lastImuAt = 0;
static uint32_t lastPowerKeyAt = 0;
static uint32_t lastTouchAt = 0;

static void IRAM_ATTR onTouch() { touchIrq = true; }

void sensors_init() {
  pinMode(BTN_BOOT, INPUT_PULLUP);
  pinMode(BTN_KEY, INPUT_PULLUP);

  if (imu.begin(Wire, QMI8658_L_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
    imu.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_62_5Hz, SensorQMI8658::LPF_MODE_3);
    imu.enableAccelerometer();
    status.imu = true;
    Serial.println("imu up");
  } else {
    Serial.println("imu init failed");
  }

  touch.setPins(TP_RST, TP_INT);
  if (touch.begin(Wire, CST92XX_ADDR, IIC_SDA, IIC_SCL)) {
    touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
    touch.setSwapXY(true);
    touch.setMirrorXY(true, false);
    pinMode(TP_INT, INPUT_PULLUP);
    attachInterrupt(TP_INT, onTouch, FALLING);
    status.touch = true;
    Serial.println("touch up");
  } else {
    Serial.println("touch init failed");
  }
}

void sensors_poll(uint32_t now, Senses& senses) {
  buttons.sample(digitalRead(BTN_BOOT) == LOW, digitalRead(BTN_KEY) == LOW, now, senses);
  // The power button lives on the power chip: ask it every 50 ms.
  if (now - lastPowerKeyAt >= 50) {
    lastPowerKeyAt = now;
    if (board_power_key_pressed()) {
      buttons.powerPressed(now, senses);
      Serial.printf("power key: face %s\n", senses.faceHeld ? "held" : "released");
    }
  }
  if (status.imu && now - lastImuAt >= 20) {
    lastImuAt = now;
    float ax, ay, az;
    if (imu.getAccelerometer(ax, ay, az)) {
      status.ax = ax;
      status.ay = ay;
      status.az = az;
      motion.accel(ax, ay, az, now, senses);
    }
  }
  if (status.touch) {
    // The interrupt says something changed; while pressed, keep reading so a
    // release (which may not interrupt) is seen.
    if (touchIrq || (pressed && now - lastTouchAt >= 30)) {
      if (touchIrq) touchSense.irq(now);
      touchIrq = false;
      lastTouchAt = now;
      int16_t xs[5], ys[5];
      const uint8_t n = touch.getPoint(xs, ys, touch.getSupportTouchPoint());
      pressed = n > 0;
      if (pressed) {
        touchX = xs[0];
        touchY = ys[0];
      }
    }
    touchSense.sample(pressed, touchX, touchY, now, senses);
  }
}

const SensorStatus& sensors_status() { return status; }

#endif
