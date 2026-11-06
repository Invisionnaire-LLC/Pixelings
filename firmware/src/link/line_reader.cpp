#include "line_reader.h"

bool LineReader::push(char c) {
  if (c == '\n') {
    const bool complete = !overflow_;
    buf_[len_] = '\0';
    len_ = 0;
    overflow_ = false;
    return complete;
  }
  if (c == '{' && len_ > 0) {
    // The start of a new state line inside an unfinished one: resync.
    len_ = 0;
    overflow_ = false;
  }
  if (len_ < CAP - 1) {
    buf_[len_++] = c;
  } else {
    overflow_ = true;
  }
  return false;
}
