// The Bluetooth LE link: the same lines as the USB serial port, so the board
// works off the cable (on its battery or any USB charger). Replies (`info`)
// and taps (desk.h's tapLine) go back as notifications. The Mac's old
// clawd-ble helper is gone with the desk board's first life; Pixelings
// drives the board over USB only for now.
//
// Service  617dcf00-e84e-408d-8078-672448e7d529
//   RX     b975b55e-d478-4ea2-81c1-11ad11109138  write: line bytes, any chunking
//   TX     9f11b275-c823-4e69-b2e0-ba5b48defea8  notify: one reply per line
//   UPDATE 4b5ba5b4-26b7-42e6-b343-154363d9207a  write: begin / end / abort
//   IMAGE  ed2429fe-8892-406e-a8d6-e6c15622c81e  write: the firmware, in order
//
// A firmware update (link/ota.h) goes into the spare app slot; the board
// switches to it and restarts only once all of it arrived and checked out.
//
// The UUIDs were shared with host/ble/ClawdBLE.swift (in the history at
// bdec721^).
#pragma once

#include <stdint.h>

#include "commands.h"
#include "desk.h"

// Starts advertising as "Clawd-XXXX" (the last two bytes of the MAC).
void ble_link_init();
// Applies whatever lines have arrived over Bluetooth.
void ble_link_poll(Desk& link, uint32_t now, const InfoExtra& extra);
// A Mac is connected.
bool ble_link_connected();
// State lines taken over Bluetooth since boot.
uint32_t ble_link_lines();
// A firmware update arriving: its percent, -1 none.
int ble_link_updating();
// Hangs up, then restarts the board (as after an update), in under a second.
void ble_link_restart();
// Sends one line (no newline) to the connected Mac, if any.
void ble_link_send(const char* line);
