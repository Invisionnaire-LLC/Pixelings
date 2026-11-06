// Reads lines from the USB serial port and feeds them to the scene.
#pragma once

#include <stdint.h>

#include "commands.h"
#include "desk.h"

// Reads whatever has arrived; each complete line is parsed and applied.
void serial_link_poll(Desk& link, uint32_t now, const InfoExtra& extra);
// State lines taken over USB since boot.
uint32_t serial_link_lines();
