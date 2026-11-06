#pragma once

// Brings up I2C and the AXP2101 rails the display and touch hang off, and
// pulses the panel's reset (ALDO3). Must run before display_init().
void board_power_init();

// The power button was pressed briefly since the last call.
bool board_power_key_pressed();
