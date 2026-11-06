#include "commands.h"

#include <stdio.h>

#include "protocol.h"

#ifndef CLAWD_VERSION
#define CLAWD_VERSION "dev"
#endif
// An optional tag for one build (-DCLAWD_BUILD=\"...\"), to tell builds of
// the same version apart, e.g. after an update over Bluetooth.
#ifndef CLAWD_BUILD
#define CLAWD_BUILD ""
#endif

void linkHandleLine(Desk& link, const char* text, uint32_t now, const InfoExtra& x, LinkReply reply) {
  const LinkMessage msg = parseLine(text);
  switch (msg.kind) {
    case LineKind::State:
    case LineKind::SetMode:
      link.stopDemo();
      link.apply(msg.update, now);
      break;
    case LineKind::Demo:
      link.startDemo(now);
      reply("demo started");
      break;
    case LineKind::Info: {
      const SceneState& s = link.thread(link.primary()).state();
      char out[400];
      snprintf(out, sizeof out,
               "{\"fw\":\"%s%s\",\"mode\":\"%s\",\"pct\":%d,\"fps\":%lu,\"demo\":%s,\"act\":\"%s\","
               "\"tilt\":[%.2f,%.2f],\"accel\":[%.2f,%.2f,%.2f],\"imu\":%s,\"touch\":%s,\"ble\":%s,\"threads\":%d,\"up\":%lu,\"boot\":\"%s\","
               "\"stalls\":%lu,\"worst\":\"%s %lums\"}",
               CLAWD_VERSION, CLAWD_BUILD, modeName(s.mode), s.pct, (unsigned long)x.fps, link.demoRunning() ? "true" : "false",
               x.act, x.tiltX, x.tiltY, x.ax, x.ay, x.az, x.imu ? "true" : "false", x.touch ? "true" : "false",
               x.ble ? "true" : "false", link.count(), (unsigned long)x.upSec, x.boot, (unsigned long)x.stalls, x.worstPhase, (unsigned long)x.worstMs);
      reply(out);
      break;
    }
    case LineKind::Restart:
      reply("restarting");
      if (x.restart != nullptr) x.restart();
      break;
    case LineKind::History:
      if (x.history != nullptr) x.history(reply);
      break;
    case LineKind::Ignored:
    default: break;
  }
}
