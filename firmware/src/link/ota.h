// Firmware updates over Bluetooth: the parts that do not need the radio.
//
// The Mac writes, on the update control characteristic (firmware/src/link/ble.h):
//   begin <size> <md5> <signature>   a new firmware of <size> bytes is coming
//   end                              all of it has been sent: check it and switch over
//   abort                            give up; the running firmware stays
// and the image itself, in order, on the update data characteristic. The
// board answers on TX: "ota ready", "ota <percent>", "ota ok" (then it
// restarts into the new firmware) or "ota error <why>".
//
// <signature> is ECDSA P-256 over the image's SHA-256, r then s, 128 hex
// digits, made with the private key on the Mac (host/ble); the board checks
// it with the public key in update_key.h before it switches over, so only
// firmware signed on that Mac is ever run. <md5> only catches transfer errors.
#pragma once

#include <stdint.h>

struct UpdateBegin {
  uint32_t size = 0;
  // Lower case, terminated.
  char md5[33] = {0};
  uint8_t signature[64] = {0};
};

// Reads a begin line; false unless it has all three parts, well formed.
bool parseUpdateBegin(const char* line, UpdateBegin* out);
