// Renders the scenes to frames/<name>.ppm, the way the board lays them out
// (480x480, scene.h's LAYOUT_*), so they can be looked at on the Mac.
// Convert with tools/ppm2png.py.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "../src/scene/events.h"
#include "../src/scene/face.h"
#include "../src/scene/pen.h"
#include "../src/scene/scene.h"
#include "../src/scene/screen.h"

static const int W = 480;
static const int H = 480;

static void writePpm(const char* path, const std::vector<uint16_t>& px) {
  FILE* f = fopen(path, "wb");
  if (!f) {
    perror(path);
    return;
  }
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  for (uint16_t p : px) {
    const Rgb c = unpack565(p);
    const uint8_t rgb[3] = {(uint8_t)(c.r | (c.r >> 5)), (uint8_t)(c.g | (c.g >> 6)), (uint8_t)(c.b | (c.b >> 5))};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

static void render(const char* name, Mode mode, Mode from, int pct, uint32_t t, uint32_t seed = 4158375936u,
                   bool deskJustDropped = false) {
  std::vector<uint16_t> px(W * H, rgb565(COLOR_BACKGROUND));
  Canvas canvas;
  canvas.buf = px.data();
  canvas.width = W;
  canvas.stripY0 = 0;
  canvas.stripH = H;

  SceneState s;
  s.mode = mode;
  s.from = from;
  s.since = 1000;
  // The desk has been there a while unless it is dropping in now.
  s.deskSince = mode == Mode::Idle ? 0 : deskJustDropped ? 1000 : 1;
  s.seedSince = seed;
  s.seedDesk = seed + 1;
  s.pct = pct;
  drawScreen(canvas, s, 1000 + t);

  char path[128];
  snprintf(path, sizeof path, "frames/%s.ppm", name);
  writePpm(path, px);
  printf("%s overflow=%d\n", path, canvas.overflowCount);
}

int main() {
  render("idle-t0", Mode::Idle, Mode::Idle, 0, 0);
  render("idle-t5000", Mode::Idle, Mode::Idle, 0, 5000);
  render("idle-hop", Mode::Idle, Mode::Idle, 0, 7550);
  render("idle-drowsy", Mode::Idle, Mode::Idle, 0, 100000);
  render("idle-asleep", Mode::Idle, Mode::Idle, 0, 160000);

  render("working-drop", Mode::Working, Mode::Idle, 0, 300, 4158375936u, true);
  render("working-hop", Mode::Working, Mode::Idle, 0, 800, 4158375936u, true);
  const int pcts[] = {0, 65, 75, 85, 95};
  for (int pct : pcts) {
    char name[64];
    snprintf(name, sizeof name, "working-pct%d", pct);
    render(name, Mode::Working, Mode::Working, pct, 2000);
  }

  // Three seeds, at a moment the waiting gesture's bubble is showing.
  for (uint32_t i = 0; i < 3; i++) {
    char name[64];
    snprintf(name, sizeof name, "waiting-seed%u", (unsigned)i);
    render(name, Mode::Waiting, Mode::Working, 0, 1000, 4158375936u + i * 7919u);
  }
  render("waiting-drowsy", Mode::Waiting, Mode::Working, 0, 100000);
  render("waiting-asleep", Mode::Waiting, Mode::Working, 0, 160000);

  render("compacting-t500", Mode::Compacting, Mode::Working, 95, 500);
  render("compacting-t1500", Mode::Compacting, Mode::Working, 95, 1500);
  render("compacting-t3000", Mode::Compacting, Mode::Working, 95, 3000);

  // The meter over the desk: everything known, and with a pending question.
  {
    ScreenInput in;
    in.scene.mode = Mode::Working;
    in.scene.from = Mode::Working;
    in.scene.since = 1000;
    in.scene.deskSince = 1;
    in.scene.seedSince = 4158375936u;
    in.scene.seedDesk = in.scene.seedSince + 1;
    const int pcts[] = {42, 72, 95};
    for (int pct : pcts) {
      in.scene.pct = pct;
      MeterData& m = in.meter;
      m.hasPct = true;
      m.pct = m.prevPct = pct;
      m.has5 = m.hasR5 = m.has7 = m.hasR7 = m.hasCost = m.hasTod = true;
      m.u5 = 23;
      m.reset5At = 6000 + 8040u * 1000;
      m.u7 = 61;
      m.reset7At = 6000 + 3u * 86400 * 1000;
      m.cost = 3.87f;
      snprintf(m.model, sizeof m.model, pct == 95 ? "Opus 4.6[1m]" : "Opus 5.5");
      m.cost = pct == 95 ? 12.34f : 3.87f;
      m.todSec = 14 * 3600 + 5 * 60;
      m.todAt = 6000;
      for (int ask = 0; ask < 2; ask++) {
        in.scene.ask = ask ? Ask::Question : Ask::None;
        std::vector<uint16_t> px(W * H, 0);
        Canvas c;
        c.buf = px.data();
        c.width = W;
        c.stripH = H;
        drawScreen(c, in, 6000);
        char path[128];
        snprintf(path, sizeof path, "frames/meter-pct%d%s.ppm", pct, ask ? "-ask" : "");
        writePpm(path, px);
        printf("%s overflow=%d\n", path, c.overflowCount);
      }
    }
  }

  // Desk events at a telling moment each, the celebration, the alert.
  {
    const char* names[] = {"none", "bug", "plane", "stretch", "prop", "star", "badge"};
    const float at[] = {0, 0.3f, 0.5f, 0.5f, 0.5f, 0.4f, 0.4f};
    for (int k = 1; k < (int)DeskEvent::Count; k++) {
      for (uint32_t desk = 0; desk < (k == (int)DeskEvent::Prop ? 3u : 1u); desk++) {
        std::vector<uint16_t> px(W * H, rgb565(COLOR_BACKGROUND));
        Canvas c;
        c.buf = px.data();
        c.width = W;
        c.stripH = H;
        c.originX = LAYOUT_ORIGIN_X;
        c.originY = LAYOUT_GROUND_Y;
        c.scale = LAYOUT_SCALE;
        SceneState s;
        s.mode = Mode::Working;
        s.from = Mode::Working;
        s.since = 1000;
        s.deskSince = 1;
        s.seedSince = 4158375936u;
        s.seedDesk = desk * 977u + 3;
        s.pct = 30;
        drawScene(c, s, 9000);
        DeskEventNow e;
        e.kind = (DeskEvent)k;
        e.dur = deskEventDuration(e.kind);
        e.t = (uint32_t)(e.dur * at[k]);
        e.seed = 2;
        const Pen pen{c, 0, 0};
        drawDeskEvent(pen, e, s, 9000);
        char path[128];
        snprintf(path, sizeof path, "frames/event-%s-%u.ppm", names[k], (unsigned)desk);
        writePpm(path, px);
        printf("%s overflow=%d\n", path, c.overflowCount);
      }
    }
  }
  render("celebrate", Mode::Waiting, Mode::Working, 0, 700);
  {
    // Waiting on a permission prompt.
    std::vector<uint16_t> px(W * H, 0);
    Canvas c;
    c.buf = px.data();
    c.width = W;
    c.stripH = H;
    ScreenInput in;
    in.scene.mode = Mode::Waiting;
    in.scene.from = Mode::Working;
    in.scene.since = 1000;
    in.scene.deskSince = 1;
    in.scene.seedSince = 4158375936u;
    in.scene.ask = Ask::Permission;
    in.meter.hasPct = true;
    in.meter.pct = in.meter.prevPct = 48;
    in.meter.has5 = in.meter.has7 = in.meter.hasR5 = true;
    in.meter.u5 = 23;
    in.meter.u7 = 61;
    in.meter.reset5At = 999999;
    drawScreen(c, in, 5000);
    writePpm("frames/alert.ppm", px);
    // ...and a minute on, the face pleading, with the status line.
    std::fill(px.begin(), px.end(), 0);
    drawScreen(c, in, 1000 + FACE_AFTER_MS + 60000);
    writePpm("frames/alert-face.ppm", px);
  }

  // The face: sliding up, then each expression on its own.
  render("face-rising", Mode::Idle, Mode::Idle, 0, FACE_AFTER_MS + FACE_RISE_MS / 2);
  for (int a = 0; a < (int)Act::Count; a++) {
    std::vector<uint16_t> px(W * H, rgb565(COLOR_BODY));
    Canvas c;
    c.buf = px.data();
    c.width = W;
    c.stripH = H;
    FaceCtx ctx;
    ctx.now = 1000000;
    ctx.seed = 4158375936u;
    const uint32_t t = actDuration((Act)a) / 2;
    ctx.now += t;
    drawFaceParams(c, faceAct((Act)a, t, ctx), ctx.now);
    char path[128];
    snprintf(path, sizeof path, "frames/act-%02d-%s.ppm", a, actName((Act)a));
    writePpm(path, px);
    printf("%s overflow=%d\n", path, c.overflowCount);
  }
  return 0;
}
