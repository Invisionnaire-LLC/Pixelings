#ifndef NATIVE_BUILD

#include "serial.h"

#include <Arduino.h>

#include "line_reader.h"

static LineReader reader;
static uint32_t lines = 0;

uint32_t serial_link_lines() { return lines; }

static void replySerial(const char* line) { Serial.println(line); }

void serial_link_poll(Desk& link, uint32_t now, const InfoExtra& extra) {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (reader.push((char)c)) {
      if (reader.line()[0] == '{') lines++;
      linkHandleLine(link, reader.line(), now, extra, replySerial);
    }
  }
}

#endif
