// Assembles serial bytes into lines.
//
// A JSON state line starts with "{" and holds no other "{", so a "{" in the
// middle of a line means its start was the tail of a line that lost its end
// (and its newline) in a full receive buffer: the reader starts over there,
// and the next good line comes through whole.
#pragma once

#include <stddef.h>

class LineReader {
 public:
  // Longer than any line the mod sends (~200 bytes); an overlong line is
  // thrown away whole.
  static constexpr size_t CAP = 600;

  // Takes one byte; true when it completed a line, which line() then holds.
  bool push(char c);
  const char* line() const { return buf_; }

 private:
  char buf_[CAP];
  size_t len_ = 0;
  bool overflow_ = false;
};
