// AIdeskCompanion: Clawd's scenes on the desk board, now a display of
// Pixelings (host/deck/board.js), which sends the agent to show and hears
// back about taps.
//
// Each frame draws the whole screen in 40-row strips (meter, scene, face):
// each strip is drawn whole (the canvas clips to it), hashed, and pushed to
// the panel only when it changed since the last frame, so a mostly still
// screen costs little. The board has no PSRAM, so a full 480x480 frame never
// exists, only one strip.
#ifndef NATIVE_BUILD

#include <Arduino.h>

#include "board/board.h"
#include "board/display.h"
#include "board/power.h"
#include "board/sensors.h"
#include "link/ble.h"
#include "link/desk.h"
#include "link/serial.h"
#include "link/state.h"
#include "scene/screen.h"

static const int STRIP_H = 40;
static const int STRIPS = LCD_HEIGHT / STRIP_H;
// Each strip is hashed in column blocks; only the span of blocks that
// changed is pushed (the fire on the left need not resend the clock).
static const int BLOCK_W = 32;
static const int BLOCKS = LCD_WIDTH / BLOCK_W;

// 4-byte aligned: fills and hashes go two pixels at a time.
alignas(4) static uint16_t strip[LCD_WIDTH * STRIP_H];
// The frame, recorded once in device pixels and replayed into each strip.
static DrawCmd cmds[3000];
static float params[1024];
static DrawList frameList;
alignas(4) static uint16_t span[LCD_WIDTH * STRIP_H];
static uint32_t blockHash[STRIPS][BLOCKS];
static Desk desk;
static Senses senses;

static uint32_t framesSinceLog = 0;
static uint32_t lastLogAt = 0;
static uint32_t fps = 0;
static uint8_t brightness = 0;
static uint32_t usDraw = 0, usHash = 0, usPush = 0, pushes = 0, usRec = 0;

// FNV-1a over one column block of a strip, 32-bit words.
static uint32_t hashBlock(const uint16_t* px, int block) {
  uint32_t h = 2166136261u;
  for (int row = 0; row < STRIP_H; row++) {
    const uint32_t* w = (const uint32_t*)(px + row * LCD_WIDTH + block * BLOCK_W);
    for (int i = 0; i < BLOCK_W / 2; i++) h = (h ^ w[i]) * 16777619u;
  }
  return h;
}

static ScreenInput input() {
  ScreenInput in;
  desk.fill(in);
  in.senses = senses;
  in.updating = (int8_t)ble_link_updating();
  return in;
}

static void drawFrame(uint32_t now) {
  const ScreenInput in = input();
  uint32_t tr = micros();
  frameList.cmds = cmds;
  frameList.cap = sizeof cmds / sizeof cmds[0];
  frameList.params = params;
  frameList.paramCap = sizeof params / sizeof params[0];
  frameList.clear();
  Canvas rec;
  rec.width = LCD_WIDTH;
  rec.stripY0 = 0;
  rec.stripH = LCD_HEIGHT;
  rec.record = &frameList;
  drawScreen(rec, in, now);
  usRec += micros() - tr;
  for (int i = 0; i < STRIPS; i++) {
    const int y = i * STRIP_H;
    Canvas canvas;
    canvas.buf = strip;
    canvas.width = LCD_WIDTH;
    canvas.stripY0 = y;
    canvas.stripH = STRIP_H;
    uint32_t t0 = micros();
    if (frameList.overflowed) {
      drawScreen(canvas, in, now);
    } else {
      replay(frameList, canvas);
    }
    uint32_t t1 = micros();
    usDraw += t1 - t0;
    int first = BLOCKS, last = -1;
    for (int b = 0; b < BLOCKS; b++) {
      const uint32_t h = hashBlock(strip, b);
      if (h == blockHash[i][b]) continue;
      blockHash[i][b] = h;
      if (b < first) first = b;
      last = b;
    }
    uint32_t t2 = micros();
    usHash += t2 - t1;
    if (last < 0) continue;
    pushes++;
    if (first == 0 && last == BLOCKS - 1) {
      display_push(0, y, LCD_WIDTH, STRIP_H, strip);
      usPush += micros() - t2;
      continue;
    }
    const int x0 = first * BLOCK_W, w = (last - first + 1) * BLOCK_W;
    for (int row = 0; row < STRIP_H; row++)
      for (int x = 0; x < w; x++) span[row * w + x] = strip[row * LCD_WIDTH + x0 + x];
    display_push(x0, y, w, STRIP_H, span);
    usPush += micros() - t2;
  }
  const uint8_t want = screenBrightness(in, now);
  if (want != brightness) {
    brightness = want;
    display_set_brightness(brightness);
  }
}

void setup() {
  // The core's default 256-byte receive queue drops the tail of a second
  // ~170-byte line arriving within one frame; this holds many.
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);
  // Logging must never stall the frame loop when nothing reads the port.
  Serial.setTxTimeoutMs(0);
  Serial.printf("AIdeskCompanion %s\n", CLAWD_VERSION);

  board_power_init();
  if (!display_init()) return;
  display_fill(BG_565);
  for (int i = 0; i < STRIPS; i++)
    for (int b = 0; b < BLOCKS; b++) blockHash[i][b] = 0;
  sensors_init();

  ble_link_init();

  desk.begin(millis());
  lastLogAt = millis();
  Serial.println("scene ready");
}

// Why the board last started, for info.
static const char* bootReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "watchdog-interrupt";
    case ESP_RST_TASK_WDT: return "watchdog-task";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_DEEPSLEEP: return "deepsleep";
    case ESP_RST_USB: return "usb";
    case ESP_RST_JTAG: return "jtag";
    default: return "other";
  }
}

// The last minute, second by second, for catching what Clawd does when he
// seems to freeze: frames drawn, strips pushed to the panel, the longest
// gap between two frames (all of it: the loop's own work and whatever else
// held the core, the Bluetooth host, USB), state lines taken over USB and
// over Bluetooth, and what was shown (the primary thread's mode: i w p c for
// idle, working, waiting on you, compacting; upper case while the face was
// up). `history` replies with it.
struct Second {
  uint16_t frames = 0, pushes = 0, gapMs = 0, usb = 0, ble = 0;
  char shown = '.';
};
static Second seconds[60];
static int secondAt = 0;
static Second current;
static uint32_t secondStart = 0, usbAtSecond = 0, bleAtSecond = 0, lastFrameAt = 0;

// 0-9 then a-z: one character for a count, scaled down by `per`.
static char digit36(uint32_t v, uint32_t per) {
  v /= per;
  if (v > 35) v = 35;
  return (char)(v < 10 ? '0' + v : 'a' + v - 10);
}

static void replyHistory(LinkReply reply) {
  // Oldest first. Three lines, each inside one Bluetooth notification.
  char a[61], b[61], c[61];
  char out[240];
  for (int part = 0; part < 3; part++) {
    for (int i = 0; i < 60; i++) {
      const Second& sec = seconds[(secondAt + i) % 60];
      if (part == 0) {
        a[i] = digit36(sec.frames, 2);
        b[i] = digit36(sec.pushes, 8);
      } else if (part == 1) {
        a[i] = digit36(sec.gapMs, 20);
        b[i] = digit36(sec.usb, 1);
        c[i] = digit36(sec.ble, 1);
      } else {
        a[i] = sec.shown;
      }
    }
    a[60] = b[60] = c[60] = '\0';
    if (part == 0) snprintf(out, sizeof out, "{\"hist\":1,\"fps/2\":\"%s\",\"push/8\":\"%s\"}", a, b);
    if (part == 1) snprintf(out, sizeof out, "{\"hist\":2,\"gap/20ms\":\"%s\",\"usb\":\"%s\",\"ble\":\"%s\"}", a, b, c);
    if (part == 2) snprintf(out, sizeof out, "{\"hist\":3,\"shown\":\"%s\"}", a);
    reply(out);
  }
}

static void noteSecond(const ScreenInput& in, uint32_t now, uint32_t framePushes) {
  current.frames++;
  current.pushes += framePushes;
  const uint32_t gap = lastFrameAt == 0 ? 0 : now - lastFrameAt;
  lastFrameAt = now;
  if (gap > current.gapMs) current.gapMs = gap > 0xFFFF ? 0xFFFF : gap;
  static const char MODES[] = {'i', 'w', 'p', 'c'};
  const int mode = (int)in.scene.mode;
  current.shown = mode >= 0 && mode < 4 ? MODES[mode] : '?';
  if (faceUp(in, now)) current.shown = (char)(current.shown - 32);
  if (now - secondStart < 1000) return;
  current.usb = serial_link_lines() - usbAtSecond;
  current.ble = ble_link_lines() - bleAtSecond;
  usbAtSecond = serial_link_lines();
  bleAtSecond = ble_link_lines();
  seconds[secondAt] = current;
  secondAt = (secondAt + 1) % 60;
  current = Second{};
  secondStart = now;
}

// A pass of the loop slower than this is a stall: Clawd visibly freezes.
// Counted, the worst kept with the part of the loop that took it, and each
// logged as it happens.
static constexpr uint32_t STALL_MS = 150;
static uint32_t stalls = 0, worstStallMs = 0;
static const char* worstStallPhase = "";

static void noteStall(uint32_t ms, const char* phase, uint32_t sensorsMs, uint32_t linksMs, uint32_t drawMs) {
  stalls++;
  if (ms > worstStallMs) {
    worstStallMs = ms;
    worstStallPhase = phase;
  }
  Serial.printf("stall %lu ms: sensors %lu, links %lu, draw %lu\n", (unsigned long)ms, (unsigned long)sensorsMs,
                (unsigned long)linksMs, (unsigned long)drawMs);
}

// A new tap goes to Pixelings over both links: on Clawd it opens his
// agent's session, around him it shows the next agent (desk.h).
static bool tapSeen = false;
static uint32_t lastTapAt = 0;

static void sendTap(uint32_t now) {
  if (!senses.tapped || (tapSeen && senses.tapAt == lastTapAt)) return;
  tapSeen = true;
  lastTapAt = senses.tapAt;
  const ScreenInput in = input();
  const TapAsk ask = tapOnClawd(in, now, senses.tapX, senses.tapY) ? TapAsk::Open : TapAsk::Next;
  char out[128];
  if (!tapLine(desk, ask, out, sizeof out)) return;
  Serial.println(out);
  ble_link_send(out);
}

void loop() {
  const uint32_t now = millis();
  sensors_poll(now, senses);
  sendTap(now);
  const uint32_t afterSensors = millis();

  const ScreenInput in = input();
  InfoExtra extra;
  extra.fps = fps;
  extra.act = faceUp(in, now) ? actName(faceDirector(faceContext(in, now)).act) : "";
  extra.tiltX = senses.tiltX;
  extra.tiltY = senses.tiltY;
  const SensorStatus& st = sensors_status();
  extra.imu = st.imu;
  extra.touch = st.touch;
  extra.ax = st.ax;
  extra.ay = st.ay;
  extra.az = st.az;
  extra.ble = ble_link_connected();
  extra.stalls = stalls;
  extra.worstMs = worstStallMs;
  extra.worstPhase = worstStallPhase;
  extra.history = replyHistory;
  extra.restart = ble_link_restart;
  extra.upSec = now / 1000;
  extra.boot = bootReason();
  serial_link_poll(desk, now, extra);
  ble_link_poll(desk, now, extra);
  const uint32_t afterLinks = millis();

  desk.tick(now);
  const uint32_t pushesBefore = pushes;
  drawFrame(now);
  const uint32_t end = millis();
  noteSecond(input(), end, pushes - pushesBefore);

  if (end - now >= STALL_MS) {
    const uint32_t s = afterSensors - now, l = afterLinks - afterSensors, d = end - afterLinks;
    noteStall(end - now, s >= l && s >= d ? "sensors" : l >= d ? "links" : "draw", s, l, d);
  }

  framesSinceLog++;
  if (now - lastLogAt >= 5000) {
    fps = framesSinceLog * 1000 / (now - lastLogAt);
    Serial.printf("fps=%lu draw=%lu hash=%lu push=%lu pushes=%lu cmds=%d rec=%lu (us/frame)\n", (unsigned long)fps,
                  (unsigned long)(usDraw / framesSinceLog), (unsigned long)(usHash / framesSinceLog),
                  (unsigned long)(usPush / framesSinceLog), (unsigned long)(pushes / framesSinceLog), frameList.n,
                  (unsigned long)(usRec / framesSinceLog));
    usDraw = usHash = usPush = pushes = usRec = 0;
    framesSinceLog = 0;
    lastLogAt = now;
  }
}

#endif
