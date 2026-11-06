// Renders the v2 showcase as raw RGB24 frames on stdout, from the firmware's
// own code (link, demo, scene, face), for ffmpeg to encode:
//
//   pio run -e showcase && .pio/build/showcase/program | \
//     ffmpeg -f rawvideo -pix_fmt rgb24 -s 480x480 -r 25 -i - out.mp4
//
// Parts: the board's demo (84 s); a reel of every face act; a tap and a
// shake on the face and on the desk; the desk events while Claude works.
// `program --only=faces` renders just the face reel.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

#include "../src/link/state.h"
#include "../src/scene/events.h"
#include "../src/scene/screen.h"

static const int W = 480, H = 480, FPS = 25;
static const uint32_t FRAME_MS = 1000 / FPS;

static std::vector<uint16_t> px(W* H);
static std::vector<uint8_t> rgb(W* H * 3);

static void emit(const ScreenInput& in, uint32_t now) {
  Canvas c;
  c.buf = px.data();
  c.width = W;
  c.stripY0 = 0;
  c.stripH = H;
  drawScreen(c, in, now);
  for (int i = 0; i < W * H; i++) {
    const Rgb p = unpack565(px[i]);
    rgb[i * 3] = p.r | (p.r >> 5);
    rgb[i * 3 + 1] = p.g | (p.g >> 6);
    rgb[i * 3 + 2] = p.b | (p.b >> 5);
  }
  fwrite(rgb.data(), 1, rgb.size(), stdout);
}

// The board's own demo, frame by frame.
static uint32_t demo(uint32_t now) {
  SceneLink link;
  link.begin(now);
  link.startDemo(now);
  const uint32_t end = now + demoStepStart(10) + 1500;
  for (; now < end; now += FRAME_MS) {
    link.tick(now);
    ScreenInput in;
    in.scene = link.state();
    in.meter = link.meter();
    emit(in, now);
  }
  return now;
}

// One face on the orange, full screen.
static void emitFace(const FaceParams& f, uint32_t now, uint32_t seed) {
  Canvas c;
  c.buf = px.data();
  c.width = W;
  c.stripH = H;
  c.fillRect(0, 0, W, H, COLOR_BODY);
  drawFaceParams(c, f, now);
  glitchRows(c, f.glitch, now, seed);
  for (int i = 0; i < W * H; i++) {
    const Rgb p = unpack565(px[i]);
    rgb[i * 3] = p.r | (p.r >> 5);
    rgb[i * 3 + 1] = p.g | (p.g >> 6);
    rgb[i * 3 + 2] = p.b | (p.b >> 5);
  }
  fwrite(rgb.data(), 1, rgb.size(), stdout);
}

// Every act of the face, one after another, each from its start; then
// every quirk.
static uint32_t faceReel(uint32_t now) {
  for (int a = (int)Act::Tongue; a < (int)Act::Count; a++) {
    const uint32_t dur = actDuration((Act)a);
    for (uint32_t t = 0; t < dur + 400; t += FRAME_MS) {
      FaceCtx ctx;
      ctx.now = now;
      ctx.seed = 4158375936u;
      ctx.ask = (Act)a == Act::Attention ? Ask::Permission : Ask::None;
      ctx.costText = "$3.87";
      emitFace(faceAct((Act)a, t < dur ? t : dur - 1, ctx), now, ctx.seed);
      now += FRAME_MS;
    }
  }
  for (int k = 1; k < (int)Quirk::Count; k++) {
    QuirkBeat q;
    q.quirk = (Quirk)k;
    q.dur = 1400;
    q.flip = k % 2 == 0;
    for (uint32_t t = 0; t < q.dur + 200; t += FRAME_MS) {
      FaceCtx ctx;
      ctx.now = now;
      ctx.seed = 4158375936u;
      q.t = t < q.dur ? t : q.dur - 1;
      emitFace(faceWithQuirk(q, ctx), now, ctx.seed);
      now += FRAME_MS;
    }
  }
  return now;
}

static ScreenInput sample(Mode mode, Mode from, int pct, uint32_t since) {
  ScreenInput in;
  in.scene.mode = mode;
  in.scene.from = from;
  in.scene.since = since;
  in.scene.deskSince = 1;
  in.scene.seedSince = 4158375936u;
  in.scene.seedDesk = 4158375937u;
  in.scene.pct = pct;
  MeterData& m = in.meter;
  m.hasPct = true;
  m.pct = m.prevPct = pct;
  m.has5 = m.hasR5 = m.has7 = m.hasR7 = m.hasCost = m.hasTod = true;
  m.u5 = 23;
  m.reset5At = since + 8040u * 1000;
  m.u7 = 61;
  m.reset7At = since + 3u * 86400 * 1000;
  m.cost = 3.87f;
  snprintf(m.model, sizeof m.model, "Opus 5.5");
  m.todSec = 14 * 3600 + 5 * 60;
  m.todAt = since;
  return in;
}

// A tap and a shake, on the face and at the desk.
static uint32_t touches(uint32_t now) {
  ScreenInput face = sample(Mode::Waiting, Mode::Working, 30, now - FACE_AFTER_MS - 2000);
  const uint32_t start = now;
  for (; now < start + 9000; now += FRAME_MS) {
    const uint32_t t = now - start;
    if (t >= 1500 && !face.senses.tapped) {
      face.senses.tapped = true;
      face.senses.tapAt = now;
      face.senses.tapX = 240;
      face.senses.tapY = 240;
    }
    if (t >= 4500 && !face.senses.shaken) {
      face.senses.shaken = true;
      face.senses.shakeAt = now;
    }
    // A slow lean, left then right, the last two seconds.
    if (t >= 7000) face.senses.tiltX = (t < 8000 ? -1.0f : 1.0f) * 0.9f;
    emit(face, now);
  }
  ScreenInput desk = sample(Mode::Working, Mode::Working, 30, now - 60000);
  const uint32_t d0 = now;
  for (; now < d0 + 5000; now += FRAME_MS) {
    const uint32_t t = now - d0;
    if (t >= 800 && !desk.senses.tapped) {
      desk.senses.tapped = true;
      desk.senses.tapAt = now;
    }
    if (t >= 2500 && !desk.senses.shaken) {
      desk.senses.shaken = true;
      desk.senses.shakeAt = now;
    }
    emit(desk, now);
  }
  return now;
}

// Claude at work long enough for the desk's random events to come round.
static uint32_t events(uint32_t now) {
  ScreenInput in = sample(Mode::Working, Mode::Working, 45, now);
  // Jump to just before each event the schedule plays, and show it whole.
  int shown = 0;
  for (uint32_t probe = DESK_EVENT_SLOT_MS; probe < 60 * DESK_EVENT_SLOT_MS && shown < 7; probe += 250) {
    const DeskEventNow e = deskEventAt(in.scene, in.scene.since + probe);
    if (e.kind == DeskEvent::None || e.t > 250) continue;
    const uint32_t from = in.scene.since + probe - 500;
    for (uint32_t t = 0; t < e.dur + 1000; t += FRAME_MS) emit(in, from + t);
    probe += e.dur;
    shown++;
  }
  return now;
}

// Idle from boot for `seconds`, one frame every 2 s (for comparing an idle
// stretch frame for frame with other firmware).
static void idle(uint32_t seconds) {
  SceneLink link;
  link.begin(0);
  for (uint32_t t = 2000; t <= seconds * 1000; t += 2000) {
    link.tick(t);
    ScreenInput in;
    in.scene = link.state();
    in.meter = link.meter();
    emit(in, t);
  }
}

int main(int argc, char** argv) {
  if (argc > 1 && strncmp(argv[1], "--idle=", 7) == 0) {
    idle((uint32_t)atoi(argv[1] + 7));
    return 0;
  }
  const bool facesOnly = argc > 1 && strcmp(argv[1], "--only=faces") == 0;
  uint32_t now = 1000000;
  if (!facesOnly) now = demo(now);
  now = faceReel(now);
  if (!facesOnly) {
    now = touches(now);
    now = events(now);
  }
  return 0;
}
