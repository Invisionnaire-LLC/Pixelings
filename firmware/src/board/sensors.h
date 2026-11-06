// The board's motion sensor (QMI8658) and touch panel (CST9217), fed into
// Senses through the pure logic in src/sense/motion.
#pragma once

#include <stdint.h>

#include "../scene/senses.h"

struct SensorStatus {
  bool imu = false;
  bool touch = false;
  // The last raw accelerometer reading, in g (for the info command).
  float ax = 0, ay = 0, az = 0;
};

// Call after board_power_init() (the touch panel runs off its rails).
void sensors_init();
// Reads whatever is due (accelerometer ~50 Hz, touch on its interrupt).
void sensors_poll(uint32_t now, Senses& senses);
const SensorStatus& sensors_status();
