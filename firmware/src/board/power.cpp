#ifndef NATIVE_BUILD

#include "power.h"

#include <Arduino.h>
#include <Wire.h>
#include <XPowersLib.h>

#include "board.h"

static XPowersPMU pmu;
static bool pmuUp = false;

void board_power_init() {
  Wire.begin(IIC_SDA, IIC_SCL);
  if (!pmu.begin(Wire, AXP2101_ADDR, IIC_SDA, IIC_SCL)) {
    Serial.println("AXP2101 init failed");
    return;
  }

  // DC1 is the system rail; ALDO1-4 feed the LCD, touch and sensors.
  pmu.setALDO1Voltage(3300);
  pmu.setALDO2Voltage(3300);
  pmu.setALDO3Voltage(3300);
  pmu.setALDO4Voltage(3300);
  pmu.enableALDO1();
  pmu.enableALDO2();
  pmu.enableALDO4();

  // ALDO3 doubles as the panel's reset line: high, low, high with 100 ms
  // holds, or the panel stays black however well the QSPI init goes.
  pmu.enableALDO3();
  delay(100);
  pmu.disableALDO3();
  delay(100);
  pmu.enableALDO3();
  delay(100);

  // The power button: a short press is ours to read (a long hold still
  // turns the board off in the chip itself).
  pmu.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
  pmu.clearIrqStatus();
  pmu.enableIRQ(XPOWERS_AXP2101_PKEY_SHORT_IRQ);
  pmuUp = true;

  Serial.println("rails up");
}

bool board_power_key_pressed() {
  if (!pmuUp) return false;
  pmu.getIrqStatus();
  const bool pressed = pmu.isPekeyShortPressIrq();
  if (pressed) pmu.clearIrqStatus();
  return pressed;
}

#endif
