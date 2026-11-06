// Native tests for the scene module: drawing primitives, timing, the
// character and the scenes. Run with `pio test -e native -f test_scene`.
#include <unity.h>

#include <stdio.h>
#include <string.h>
#include <vector>

#include "scene/canvas.h"
#include "scene/clawd.h"
#include "scene/color.h"
#include "scene/face.h"
#include "scene/events.h"
#include "scene/font.h"
#include "scene/meter.h"
#include "scene/pen.h"
#include "scene/scene.h"
#include "scene/screen.h"
#include "scene/sprite.h"
#include "scene/timing.h"

void setUp() {}
void tearDown() {}

// A canvas over a zeroed buffer of `width` x `stripH` pixels.
struct TestCanvas {
  std::vector<uint16_t> px;
  Canvas canvas;
  TestCanvas(int width, int stripY0, int stripH, int originX, int originY, float scale)
      : px(width * stripH, 0) {
    canvas.buf = px.data();
    canvas.width = width;
    canvas.stripY0 = stripY0;
    canvas.stripH = stripH;
    canvas.originX = originX;
    canvas.originY = originY;
    canvas.scale = scale;
  }
  uint16_t at(int x, int y) const { return px[(y - canvas.stripY0) * canvas.width + x]; }
};

// ---- canvas ----

void test_fillRect_scales_and_offsets() {
  TestCanvas t(480, 0, 480, 0, 400, 3);
  const Rgb red{255, 0, 0};
  t.canvas.fillRect(10, -2, 1, 1, red);
  for (int x = 30; x <= 32; x++)
    for (int y = 394; y <= 396; y++) TEST_ASSERT_EQUAL_HEX16(rgb565(red), t.at(x, y));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(29, 394));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(33, 394));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(30, 393));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(30, 397));
}

void test_fillRect_clips_to_strip() {
  TestCanvas t(480, 100, 40, 0, 400, 3);
  t.canvas.fillRect(0, -100, 480, 100, Rgb{255, 255, 255});
  for (int y = 100; y < 140; y++) {
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(0, y));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(479, y));
  }
  // Nothing was written outside the buffer: the vector is exactly the strip.
  TEST_ASSERT_EQUAL(480 * 40, (int)t.px.size());
}

void test_blend_half_alpha() {
  const uint16_t out = blend565(rgb565(Rgb{0, 0, 0}), Rgb{255, 255, 255}, 128);
  const Rgb got = unpack565(out);
  const Rgb want = unpack565(rgb565(Rgb{128, 128, 128}));
  TEST_ASSERT_INT_WITHIN(1 << 3, want.r, got.r);
  TEST_ASSERT_INT_WITHIN(1 << 2, want.g, got.g);
  TEST_ASSERT_INT_WITHIN(1 << 3, want.b, got.b);
}

void test_fillRect_alpha_blends_over_background() {
  TestCanvas t(10, 0, 10, 0, 0, 1);
  t.canvas.fillRect(0, 0, 10, 10, Rgb{0, 0, 0});
  t.canvas.fillRect(2, 2, 1, 1, Rgb{255, 255, 255}, 128);
  const Rgb got = unpack565(t.at(2, 2));
  TEST_ASSERT_INT_WITHIN(1 << 3, 128, got.r);
  TEST_ASSERT_EQUAL_HEX16(0, t.at(3, 3));
}

// ---- sprite ----

void test_sprite_runs() {
  TestCanvas t(4, 0, 4, 0, 0, 1);
  static const char* const rows[] = {"X.X", ".XX"};
  static const Rgb colors[] = {{255, 255, 255}};
  const Palette pal{"X", colors, 1};
  drawSprite(t.canvas, rows, 2, pal, 0, 0, 1);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(0, 0));
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(2, 0));
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(1, 1));
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(2, 1));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(1, 0));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(0, 1));
}

// ---- font ----

void test_text_width() {
  TestCanvas t(40, 0, 10, 0, 0, 1);
  drawText(t.canvas, 0, 7, "{ }", 7, Rgb{255, 255, 255});
  bool lit[40] = {false};
  for (int x = 0; x < 40; x++)
    for (int y = 0; y < 10; y++)
      if (t.at(x, y) != 0) lit[x] = true;
  // Three 6-unit cells: something lit inside 0..17, nothing from 18 on.
  bool any = false;
  for (int x = 0; x < 18; x++) any = any || lit[x];
  TEST_ASSERT_TRUE(any);
  for (int x = 18; x < 40; x++) TEST_ASSERT_FALSE(lit[x]);
}

// ---- timing ----

void test_random_matches_ts() {
  // Expected values printed by clawd.ts's random() run under Node 24.
  struct Case {
    uint32_t seed;
    float want[4];
  };
  static const Case cases[] = {
      {1u, {0.029420545f, 0.346270124f, 0.037014896f, 0.573823878f}},
      // 1760800000000 % 2^32
      {4158375936u, {0.306592728f, 0.876182740f, 0.912889935f, 0.540044944f}},
      {4294967295u, {0.577342493f, 0.526053104f, 0.694220346f, 0.473319914f}},
  };
  for (const Case& c : cases) {
    Random r(c.seed);
    for (int i = 0; i < 4; i++) TEST_ASSERT_FLOAT_WITHIN(1e-7f, c.want[i], r.next());
  }
}

void test_loopPhase_wraps() {
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, loopPhase(16, 100), loopPhase(0xFFFFFFF0u + 32u, 100));
}

void test_heat_levels() {
  TEST_ASSERT_EQUAL(0, heat(59));
  TEST_ASSERT_EQUAL(1, heat(60));
  TEST_ASSERT_EQUAL(2, heat(70));
  TEST_ASSERT_EQUAL(3, heat(80));
  TEST_ASSERT_EQUAL(4, heat(90));
  TEST_ASSERT_EQUAL(4, heat(100));
  TEST_ASSERT_EQUAL(0, heat(-5));
  TEST_ASSERT_EQUAL(4, heat(250));
}

void test_flipOn_slots() {
  static const bool shown[] = {false, false, true, true, true, true, false, false};
  TEST_ASSERT_FALSE(flipOn(shown, 8, 4000, 0));
  TEST_ASSERT_TRUE(flipOn(shown, 8, 4000, 1000));
  TEST_ASSERT_FALSE(flipOn(shown, 8, 4000, 3500));
}

// ---- Clawd ----

void test_clawd_hat_above_body() {
  TestCanvas t(60, 0, 60, 0, 48, 1);
  Pen pen{t.canvas, 0, 0};
  drawClawd(pen, Pose{Eyes::Open, true, 0, 0, 0, true});
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_HAT), t.at(3 * U, 48 - 4 * U));
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BODY), t.at(0, 48 + 3 * U));
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_EYE), t.at(3 * U, 48 + 2 * U));
}

// ---- scenes ----

// A whole 480x480 frame the way the board lays it out (scene.h's LAYOUT_*).
struct Frame : TestCanvas {
  Frame() : TestCanvas(480, 0, 480, LAYOUT_ORIGIN_X, LAYOUT_GROUND_Y, LAYOUT_SCALE) {}
  // The device pixel of a scene point.
  static int dx(float x) { return LAYOUT_ORIGIN_X + (int)(x * LAYOUT_SCALE); }
  static int dy(float y) { return LAYOUT_GROUND_Y + (int)(y * LAYOUT_SCALE); }
  bool any(uint16_t color) const {
    for (uint16_t p : px)
      if (p == color) return true;
    return false;
  }
};

static SceneState sceneOf(Mode mode, int pct, uint32_t since, uint32_t deskSince, Mode from) {
  SceneState s;
  s.mode = mode;
  s.from = from;
  s.since = since;
  s.deskSince = deskSince;
  s.seedSince = 4158375936u;
  s.seedDesk = 4158375937u;
  s.pct = pct;
  return s;
}

void test_pct_out_of_range_draws() {
  // Out-of-range percents draw exactly what the nearest valid one does.
  const int pairs[][2] = {{999, 100}, {-1, 0}};
  for (const auto& pair : pairs) {
    Frame got, want;
    drawScene(got.canvas, sceneOf(Mode::Working, pair[0], 0, 1, Mode::Working), 3000);
    drawScene(want.canvas, sceneOf(Mode::Working, pair[1], 0, 1, Mode::Working), 3000);
    TEST_ASSERT_TRUE(got.px == want.px);
    bool drawn = false;
    for (uint16_t p : got.px) drawn = drawn || p != 0;
    TEST_ASSERT_TRUE(drawn);
  }
}

void test_idle_fits_panel() {
  const uint32_t times[] = {8800, 160000};
  for (uint32_t now : times) {
    Frame f;
    drawScene(f.canvas, sceneOf(Mode::Idle, 0, 0, 0, Mode::Idle), now);
    TEST_ASSERT_TRUE(f.any(rgb565(COLOR_BODY)));
    TEST_ASSERT_EQUAL(0, f.canvas.overflowCount);
  }
}

void test_desk_scene_fits_panel() {
  Frame working;
  drawScene(working.canvas, sceneOf(Mode::Working, 95, 0, 1, Mode::Working), 3000);
  TEST_ASSERT_EQUAL(0, working.canvas.overflowCount);
  // Through the camera's pan and every phase of his shake.
  for (uint32_t now = 0; now < 2000; now += 30) {
    Frame compacting;
    drawScene(compacting.canvas, sceneOf(Mode::Compacting, 95, 0, 1, Mode::Working), now);
    TEST_ASSERT_TRUE(compacting.any(rgb565(COLOR_BODY)));
    TEST_ASSERT_EQUAL(0, compacting.canvas.overflowCount);
  }
}

void test_sleep_after_150s_in_waiting() {
  // Asleep, he has shuffled behind the laptop (the typing spot) with his
  // eyes shut: where an open eye's top row would be is body colour.
  Frame f;
  drawScene(f.canvas, sceneOf(Mode::Waiting, 0, 0, 1, Mode::Waiting), 151000);
  const int x = Frame::dx(SPOT_TYPING.x + 3 * U + 1.5f);
  const int y = Frame::dy(-SPOT_TYPING.top * U + 2 * U + 0.5f + 0.67f);
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BODY), f.at(x, y));
  // And awake at the start of the wait, the same pixel is not an eye (he
  // is at the peek spot then, so nothing of him is there at all).
  Frame awake;
  drawScene(awake.canvas, sceneOf(Mode::Waiting, 0, 0, 1, Mode::Waiting), 1000);
  TEST_ASSERT_NOT_EQUAL(rgb565(COLOR_BODY), awake.at(x, y));
}

void test_extinguisher_in_front_of_desk() {
  // Spraying right next to the desk, he holds the extinguisher in front of
  // it: where its red body crosses the desk top, the pixel is red, not wood.
  Frame f;
  const SceneState s = sceneOf(Mode::Compacting, 95, 0, 1, Mode::Working);
  drawScene(f.canvas, s, 1000);
  const Rgb red{220, 40, 40};
  TEST_ASSERT_EQUAL_HEX16(rgb565(red), f.at(Frame::dx(cameraX(s, 1000) + SPOT_SPRAY.x - 5), Frame::dy(-10.5f)));
}

void test_scene_is_at_least_4x() {
  // Big on the glass: every sprite pixel at least 12 device pixels square.
  TEST_ASSERT_TRUE(LAYOUT_SCALE * U >= 12);
}

void test_scene_stands_on_the_bottom() {
  // The ground line near the bottom of the screen, so the desk does not look
  // like it floats, with the breathing room under it still on the panel.
  TEST_ASSERT_TRUE(LAYOUT_GROUND_Y >= 430);
  TEST_ASSERT_TRUE(LAYOUT_GROUND_Y + 2 * LAYOUT_SCALE <= 480);
  // And the desk's drop-in still starts on screen.
  TEST_ASSERT_TRUE(LAYOUT_GROUND_Y - 84 * LAYOUT_SCALE >= 0);
}

void test_desk_and_idle_clawd_centred() {
  // The desk (CSS 15..105) and idle Clawd (33 CSS wide) sit in the middle of
  // the 480-pixel screen.
  TEST_ASSERT_EQUAL(240, LAYOUT_ORIGIN_X + 60 * LAYOUT_SCALE);
  const float idleCentre = LAYOUT_ORIGIN_X + (SPOT_IDLE.x + 16.5f) * LAYOUT_SCALE;
  TEST_ASSERT_FLOAT_WITHIN(4, 240, idleCentre);
}

void test_camera_pans_for_the_extinguisher() {
  // Only while he sprays from the desk's end does the view slide over, over
  // MOVE_MS, and it slides back when he leaves.
  const SceneState working = sceneOf(Mode::Working, 0, 0, 1, Mode::Waiting);
  TEST_ASSERT_EQUAL_FLOAT(0, cameraX(working, 5000));
  const SceneState spraying = sceneOf(Mode::Compacting, 95, 0, 1, Mode::Working);
  TEST_ASSERT_EQUAL_FLOAT(0, cameraX(spraying, 0));
  const float half = cameraX(spraying, MOVE_MS / 2);
  TEST_ASSERT_TRUE(half < 0 && half > -13);
  TEST_ASSERT_EQUAL_FLOAT(-13, cameraX(spraying, MOVE_MS));
  const SceneState after = sceneOf(Mode::Waiting, 0, 0, 1, Mode::Compacting);
  TEST_ASSERT_EQUAL_FLOAT(-13, cameraX(after, 0));
  TEST_ASSERT_EQUAL_FLOAT(0, cameraX(after, MOVE_MS));
}

void test_leaving_compacting_fits_panel() {
  // Whatever the wall clock (his "?" and "..." follow it) and whichever
  // gesture the seed picks, hopping back from the extinguisher stays on screen.
  for (uint32_t seed = 0; seed < 12; seed++) {
    for (uint32_t since = 0; since < 4000; since += 500) {
      for (uint32_t t = 0; t < 600; t += 30) {
        Frame f;
        SceneState s = sceneOf(Mode::Waiting, 0, since, 1, Mode::Compacting);
        s.seedSince = 4158375936u + seed * 7919u;
        drawScene(f.canvas, s, since + t);
        TEST_ASSERT_EQUAL(0, f.canvas.overflowCount);
      }
    }
  }
}

// ---- the face ----

// The whole screen as the board draws it (scene, then the face over it).
struct Screen : TestCanvas {
  explicit Screen(const SceneState& s, uint32_t now) : TestCanvas(480, 0, 480, 0, 0, 1) {
    drawScreen(canvas, s, now);
  }
};

void test_face_after_30s_of_nothing() {
  const SceneState idle = sceneOf(Mode::Idle, 0, 0, 0, Mode::Idle);
  TEST_ASSERT_FALSE(faceShowing(idle, FACE_AFTER_MS - 1));
  TEST_ASSERT_TRUE(faceShowing(idle, FACE_AFTER_MS));
  const SceneState waiting = sceneOf(Mode::Waiting, 0, 0, 1, Mode::Working);
  TEST_ASSERT_TRUE(faceShowing(waiting, FACE_AFTER_MS + 5000));
  // While Claude works or compacts, something is happening: no face.
  TEST_ASSERT_FALSE(faceShowing(sceneOf(Mode::Working, 0, 0, 1, Mode::Idle), 10 * FACE_AFTER_MS));
  TEST_ASSERT_FALSE(faceShowing(sceneOf(Mode::Compacting, 0, 0, 1, Mode::Working), 10 * FACE_AFTER_MS));
}

void test_face_fills_screen_orange_with_two_eyes() {
  Screen f(sceneOf(Mode::Idle, 0, 0, 0, Mode::Idle), FACE_AFTER_MS + FACE_RISE_MS + 100);
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BODY), f.at(0, 0));
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BODY), f.at(479, 479));
  // Each eye is somewhere around its resting place (he glances, he blinks).
  auto eyeNear = [&](int cx) {
    for (int y = FACE_EYE_Y - 60; y < FACE_EYE_Y + 60; y++)
      for (int x = cx - 60; x < cx + 60; x++)
        if (f.at(x, y) == rgb565(COLOR_EYE)) return true;
    return false;
  };
  TEST_ASSERT_TRUE(eyeNear(FACE_EYE_LEFT_X));
  TEST_ASSERT_TRUE(eyeNear(FACE_EYE_RIGHT_X));
}

void test_face_rises_from_the_bottom() {
  Screen f(sceneOf(Mode::Idle, 0, 0, 0, Mode::Idle), FACE_AFTER_MS + FACE_RISE_MS / 2);
  TEST_ASSERT_NOT_EQUAL(rgb565(COLOR_BODY), f.at(0, 0));
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BODY), f.at(0, 479));
}

void test_face_gone_when_work_starts() {
  Screen f(sceneOf(Mode::Working, 0, 0, 1, Mode::Waiting), 5000);
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BACKGROUND), f.at(0, 0));
}

static FaceCtx faceCtx(uint32_t faceAgo, uint32_t seed = 4158375936u) {
  FaceCtx c;
  c.faceAgo = faceAgo;
  c.now = 1000000 + faceAgo;
  c.seed = seed;
  return c;
}

static bool inPool(Act a) { return (int)a >= ACT_POOL_FIRST && (int)a <= ACT_POOL_LAST; }

void test_director_bags_never_repeat() {
  for (uint32_t seed = 1; seed < 40; seed++) {
    Act prevLast = Act::Count;
    for (uint32_t bag = 0; bag < 12; bag++) {
      Act acts[FACE_BAG];
      faceBag(faceCtx(0, seed), bag, acts);
      for (int i = 0; i < FACE_BAG; i++) {
        TEST_ASSERT_TRUE(inPool(acts[i]));
        for (int j = 0; j < i; j++) TEST_ASSERT_NOT_EQUAL((int)acts[j], (int)acts[i]);
      }
      TEST_ASSERT_NOT_EQUAL((int)prevLast, (int)acts[0]);
      prevLast = acts[FACE_BAG - 1];
    }
  }
}

void test_director_calm_then_act_each_beat() {
  for (uint32_t beat = 0; beat < 20; beat++) {
    const FaceBeat start = faceDirector(faceCtx(beat * FACE_BEAT_MS + 10));
    TEST_ASSERT_EQUAL(Act::LookAround, start.act);
    const FaceBeat end = faceDirector(faceCtx((beat + 1) * FACE_BEAT_MS - 10));
    TEST_ASSERT_TRUE(inPool(end.act));
    TEST_ASSERT_TRUE(end.t < actDuration(end.act));
  }
}

// ---- Quirks: small faces in the calm between acts ----

static bool sameFace(const FaceParams& a, const FaceParams& b) {
  return a.left.shape == b.left.shape && a.right.shape == b.right.shape && a.mouth == b.mouth &&
         a.extras == b.extras && fabsf(a.left.x - b.left.x) < 1 && fabsf(a.left.y - b.left.y) < 1 &&
         fabsf(a.right.x - b.right.x) < 1 && fabsf(a.right.y - b.right.y) < 1 &&
         fabsf(a.left.open - b.left.open) < 0.05f && fabsf(a.right.open - b.right.open) < 0.05f &&
         fabsf(a.left.h - b.left.h) < 1 && fabsf(a.left.w - b.left.w) < 1 && fabsf(a.faceX - b.faceX) < 1 &&
         fabsf(a.faceY - b.faceY) < 1 && fabsf(a.left.slant - b.left.slant) < 0.05f &&
         fabsf(a.right.slant - b.right.slant) < 0.05f && fabsf(a.mouthX - b.mouthX) < 1;
}

void test_quirks_only_in_the_calm() {
  for (uint32_t ms = 0; ms < 40 * FACE_BEAT_MS; ms += 100) {
    const FaceCtx c = faceCtx(ms);
    const QuirkBeat q = faceQuirk(c);
    if (faceDirector(c).act != Act::LookAround || ms < 1500) TEST_ASSERT_EQUAL(Quirk::None, q.quirk);
    if (q.quirk != Quirk::None) TEST_ASSERT_TRUE(q.t < q.dur);
  }
  FaceCtx tapped = faceCtx(5 * FACE_BEAT_MS + 2000);
  tapped.senses.tapped = true;
  tapped.senses.tapAt = tapped.now - 200;
  TEST_ASSERT_EQUAL(Quirk::None, faceQuirk(tapped).quirk);
}

void test_quirks_fill_the_calm() {
  int calm = 0, quirky = 0;
  for (uint32_t ms = FACE_BEAT_MS; ms < 60 * FACE_BEAT_MS; ms += 100) {
    const FaceCtx c = faceCtx(ms);
    if (faceDirector(c).act != Act::LookAround) continue;
    calm++;
    quirky += faceQuirk(c).quirk != Quirk::None;
  }
  TEST_ASSERT_TRUE(quirky * 100 >= calm * 35);
}

void test_quirks_many_and_never_back_to_back() {
  for (uint32_t seed = 1; seed < 6; seed++) {
    bool seen[(int)Quirk::Count] = {false};
    Quirk last = Quirk::None, current = Quirk::None;
    int episodes = 0;
    for (uint32_t ms = 0; ms < 60 * FACE_BEAT_MS; ms += 50) {
      const Quirk q = faceQuirk(faceCtx(ms, seed)).quirk;
      if (q == current) continue;
      current = q;
      if (q == Quirk::None) continue;
      TEST_ASSERT_NOT_EQUAL((int)last, (int)q);
      last = q;
      seen[(int)q] = true;
      episodes++;
    }
    int distinct = 0;
    for (int i = 1; i < (int)Quirk::Count; i++) distinct += seen[i];
    TEST_ASSERT_TRUE(episodes >= 50);
    TEST_ASSERT_TRUE(distinct >= 14);
  }
}

void test_every_quirk_changes_the_face() {
  bool checked[(int)Quirk::Count] = {false};
  for (uint32_t seed = 1; seed < 12; seed++)
    for (uint32_t ms = 0; ms < 40 * FACE_BEAT_MS; ms += 50) {
      const FaceCtx c = faceCtx(ms, seed);
      const QuirkBeat q = faceQuirk(c);
      if (q.quirk == Quirk::None || checked[(int)q.quirk] || q.t < q.dur * 4 / 10 || q.t > q.dur * 6 / 10) continue;
      checked[(int)q.quirk] = true;
      TEST_ASSERT_FALSE_MESSAGE(sameFace(faceFrame(c), faceAct(Act::LookAround, ms, c)), quirkName(q.quirk));
    }
  for (int i = 1; i < (int)Quirk::Count; i++) TEST_ASSERT_TRUE_MESSAGE(checked[i], quirkName((Quirk)i));
}

void test_director_many_different_acts() {
  bool seen[(int)Act::Count] = {false};
  for (uint32_t beat = 0; beat < 60; beat++) seen[(int)faceDirector(faceCtx((beat + 1) * FACE_BEAT_MS - 10)).act] = true;
  int distinct = 0;
  for (bool b : seen) distinct += b;
  TEST_ASSERT_TRUE(distinct >= 20);
}

void test_interrupts_take_priority() {
  FaceCtx c = faceCtx(FACE_BEAT_MS - 10);
  c.senses.tapped = true;
  c.senses.tapAt = c.now - 500;
  TEST_ASSERT_EQUAL(Act::Boop, faceDirector(c).act);
  c.senses.shaken = true;
  c.senses.shakeAt = c.now - 1000;
  TEST_ASSERT_EQUAL(Act::Dizzy, faceDirector(c).act);
  c.ask = Ask::Permission;
  TEST_ASSERT_EQUAL(Act::Attention, faceDirector(c).act);
  // A boop long ago is over.
  FaceCtx later = faceCtx(FACE_BEAT_MS + 10);
  later.senses.tapped = true;
  later.senses.tapAt = later.now - FACE_BOOP_MS - 1;
  TEST_ASSERT_EQUAL(Act::LookAround, faceDirector(later).act);
}

void test_falls_asleep_left_alone_and_sooner_at_night() {
  const uint32_t day = FACE_SLEEP_MS - FACE_AFTER_MS;
  TEST_ASSERT_NOT_EQUAL(Act::Sleep, faceDirector(faceCtx(day - 1000)).act);
  TEST_ASSERT_EQUAL(Act::Sleep, faceDirector(faceCtx(day + 1000)).act);
  FaceCtx night = faceCtx(FACE_SLEEP_NIGHT_MS - FACE_AFTER_MS + 1000);
  night.todMin = 23 * 60 + 30;
  TEST_ASSERT_EQUAL(Act::Sleep, faceDirector(night).act);
  FaceCtx noon = night;
  noon.todMin = 12 * 60;
  TEST_ASSERT_NOT_EQUAL(Act::Sleep, faceDirector(noon).act);
}

static int countActs(const FaceCtx& base, const Act* which, int n) {
  int count = 0;
  for (uint32_t bag = 0; bag < 40; bag++) {
    Act acts[FACE_BAG];
    faceBag(base, bag, acts);
    for (Act a : acts)
      for (int i = 0; i < n; i++) count += a == which[i];
  }
  return count;
}

void test_moods_shift_the_acts() {
  // Bags are dealt per mood, so compare the first bag's mood across seeds.
  static const Act nervous[] = {Act::Nervous, Act::Angry};
  int calm = 0, anxious = 0;
  for (uint32_t seed = 1; seed < 60; seed++) {
    FaceCtx c = faceCtx(0, seed);
    Act acts[FACE_BAG];
    faceBag(c, 0, acts);
    for (Act a : acts) calm += (a == nervous[0] || a == nervous[1]);
    c.pct = 95;
    faceBag(c, 0, acts);
    for (Act a : acts) anxious += (a == nervous[0] || a == nervous[1]);
  }
  TEST_ASSERT_TRUE(anxious > calm * 2);
  (void)countActs;
}

void test_every_act_stays_on_screen() {
  for (int a = 0; a < (int)Act::Count; a++) {
    const uint32_t dur = actDuration((Act)a);
    TEST_ASSERT_TRUE_MESSAGE(dur >= 1000, actName((Act)a));
    for (uint32_t t = 0; t < dur; t += 50) {
      TestCanvas c(480, 0, 480, 0, 0, 1);
      FaceCtx ctx = faceCtx(5000);
      ctx.now += t;
      const FaceParams f = faceAct((Act)a, t, ctx);
      drawFaceParams(c.canvas, f, ctx.now);
      TEST_ASSERT_EQUAL_MESSAGE(0, c.canvas.overflowCount, actName((Act)a));
    }
  }
}

void test_block_eye_has_no_gaps_at_any_width() {
  const uint16_t eye = rgb565(COLOR_EYE);
  for (int w = 40; w <= 84; w++) {
    TestCanvas c(480, 0, 480, 0, 0, 1);
    FaceParams f;
    f.left.w = f.right.w = (float)w;
    drawFaceParams(c.canvas, f, 5000);
    int runs = 0;
    bool in = false;
    for (int x = 0; x < 240; x++) {
      const bool dark = c.at(x, FACE_EYE_Y) == eye;
      if (dark && !in) runs++;
      in = dark;
    }
    TEST_ASSERT_EQUAL_MESSAGE(1, runs, "left eye split into pieces");
  }
}

void test_every_quirk_stays_on_screen() {
  for (int k = 1; k < (int)Quirk::Count; k++)
    for (int flip = 0; flip < 2; flip++)
      for (uint32_t t = 0; t < 1700; t += 50) {
        QuirkBeat q;
        q.quirk = (Quirk)k;
        q.dur = 1700;
        q.t = t;
        q.flip = flip;
        q.amount = 1.25f;
        TestCanvas c(480, 0, 480, 0, 0, 1);
        FaceCtx ctx = faceCtx(5000);
        ctx.now += t;
        drawFaceParams(c.canvas, faceWithQuirk(q, ctx), ctx.now);
        TEST_ASSERT_EQUAL_MESSAGE(0, c.canvas.overflowCount, quirkName((Quirk)k));
      }
}

void test_life_blinks_at_random() {
  // A minute of looking around: blinks come every few seconds, irregularly.
  int blinks = 0;
  bool wasShut = false;
  uint32_t last = 0, firstGap = 0;
  bool irregular = false;
  for (uint32_t t = 0; t < 60000; t += 20) {
    FaceCtx c = faceCtx(10);
    c.now = 5000000 + t;
    const bool shut = faceAct(Act::LookAround, 10, c).left.open < 0.5f;
    if (shut && !wasShut) {
      if (blinks == 1) firstGap = t - last;
      else if (blinks > 1 && (t - last > firstGap + 300 || t - last + 300 < firstGap)) irregular = true;
      last = t;
      blinks++;
    }
    wasShut = shut;
  }
  TEST_ASSERT_TRUE(blinks >= 8 && blinks <= 35);
  TEST_ASSERT_TRUE(irregular);
}

void test_tilt_moves_the_gaze() {
  FaceCtx c = faceCtx(10);
  const float rest = faceAct(Act::LookAround, 10, c).left.x;
  c.senses.tiltX = 1;
  TEST_ASSERT_TRUE(faceAct(Act::LookAround, 10, c).left.x > rest + 10);
}

// ---- v2 primitives ----

static int litPixels(const TestCanvas& t) {
  int n = 0;
  for (uint16_t p : t.px) n += p != 0;
  return n;
}

void test_font_has_every_letter_digit_and_meter_symbol() {
  const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%$:.-/!?'+*#";
  for (const char* p = chars; *p; p++) {
    TestCanvas t(20, 0, 20, 0, 0, 1);
    const char one[2] = {*p, 0};
    drawText(t.canvas, 0, 7, one, 7, Rgb{255, 255, 255});
    TEST_ASSERT_TRUE_MESSAGE(litPixels(t) > 0, one);
  }
}

void test_text_width_for_centring() {
  TEST_ASSERT_EQUAL_FLOAT(18, textWidth("ABC", 7));
  TEST_ASSERT_EQUAL_FLOAT(0, textWidth("", 7));
}

void test_fill_ellipse() {
  TestCanvas t(40, 0, 40, 0, 0, 1);
  t.canvas.fillEllipse(20, 20, 10, 5, Rgb{255, 255, 255});
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(20, 20));
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(28, 20));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(20, 27));
  TEST_ASSERT_EQUAL_HEX16(0, t.at(31, 20));
}

void test_sprite_rotated_quarter_turn() {
  // "X." over ".." turned a quarter clockwise puts the pixel top-right.
  TestCanvas t(4, 0, 4, 0, 0, 1);
  static const char* const rows[] = {"X.", ".."};
  static const Rgb colors[] = {{255, 255, 255}};
  const Palette pal{"X", colors, 1};
  drawSpriteRotated(t.canvas, rows, 2, pal, 0, 0, 1, 1);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, t.at(1, 0));
  TEST_ASSERT_EQUAL(1, litPixels(t));
}

void test_glitch_tears_rows_apart() {
  // The same face with and without glitch: some rows are shifted.
  TestCanvas plain(480, 0, 480, 0, 0, 1), torn(480, 0, 480, 0, 0, 1);
  FaceParams f;
  f.mouth = Mouth::Grin;
  plain.canvas.fillRect(0, 0, 480, 480, COLOR_BODY);
  drawFaceParams(plain.canvas, f, 5000);
  torn.canvas.fillRect(0, 0, 480, 480, COLOR_BODY);
  drawFaceParams(torn.canvas, f, 5000);
  glitchRows(torn.canvas, 3, 5000, 7);
  int changed = 0;
  for (size_t i = 0; i < plain.px.size(); i++) changed += plain.px[i] != torn.px[i];
  TEST_ASSERT_TRUE(changed > 500);
}

// ---- meter ----

static MeterData meterOf(int pct) {
  MeterData m;
  m.hasPct = true;
  m.pct = m.prevPct = pct;
  m.pctAt = 0;
  return m;
}

static int litIn(const TestCanvas& t, int y0, int y1) {
  int n = 0;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < 480; x++) n += t.at(x, y) != 0;
  return n;
}

static bool hasColor(const TestCanvas& t, Rgb c) {
  for (uint16_t p : t.px)
    if (p == rgb565(c)) return true;
  return false;
}

// ---- desk events ----

void test_desk_events_while_working_only() {
  bool kinds[(int)DeskEvent::Count] = {false};
  int events = 0;
  for (uint32_t seed = 1; seed < 6; seed++) {
    SceneState s = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
    s.seedSince = seed * 7919u;
    // Quiet for the first slot.
    for (uint32_t t = 0; t < DESK_EVENT_SLOT_MS; t += 500) TEST_ASSERT_EQUAL(DeskEvent::None, deskEventAt(s, t).kind);
    for (uint32_t t = DESK_EVENT_SLOT_MS; t < 40 * DESK_EVENT_SLOT_MS; t += 500) {
      const DeskEventNow e = deskEventAt(s, t);
      if (e.kind != DeskEvent::None) {
        kinds[(int)e.kind] = true;
        events++;
        TEST_ASSERT_TRUE(e.t < e.dur);
      }
    }
  }
  int distinct = 0;
  for (bool k : kinds) distinct += k;
  TEST_ASSERT_TRUE(distinct >= 4);
  TEST_ASSERT_TRUE(events > 0);
  // Not while waiting or compacting.
  for (uint32_t t = 0; t < 40 * DESK_EVENT_SLOT_MS; t += 1000) {
    TEST_ASSERT_EQUAL(DeskEvent::None, deskEventAt(sceneOf(Mode::Compacting, 0, 0, 1, Mode::Working), t).kind);
  }
}

void test_desk_events_stay_on_screen() {
  for (int k = 1; k < (int)DeskEvent::Count; k++) {
    for (uint32_t desk = 0; desk < 3; desk++) {
      for (uint32_t t = 0; t < 8000; t += 100) {
        Frame f;
        SceneState s = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
        s.seedDesk = desk * 977u;
        DeskEventNow e;
        e.kind = (DeskEvent)k;
        e.dur = deskEventDuration((DeskEvent)k);
        if (t >= e.dur) break;
        e.t = t;
        e.seed = 5;
        const Pen pen{f.canvas, 0, 0};
        drawDeskEvent(pen, e, s, 100000 + t);
        TEST_ASSERT_EQUAL(0, f.canvas.overflowCount);
      }
    }
  }
}

void test_turn_done_celebrates() {
  const SceneState done = sceneOf(Mode::Waiting, 0, 0, 1, Mode::Working);
  TEST_ASSERT_TRUE(celebrating(done, 1000));
  TEST_ASSERT_FALSE(celebrating(done, CELEBRATE_MS + 10));
  TEST_ASSERT_FALSE(celebrating(sceneOf(Mode::Waiting, 0, 0, 1, Mode::Compacting), 1000));
  Frame plain, party;
  drawScene(plain.canvas, sceneOf(Mode::Waiting, 0, 0, 1, Mode::Waiting), 1200);
  drawScene(party.canvas, done, 1200);
  TEST_ASSERT_TRUE(plain.px != party.px);
}

void test_pending_ask_raises_the_alert() {
  SceneState calm = sceneOf(Mode::Waiting, 0, 0, 1, Mode::Waiting);
  SceneState ask = calm;
  ask.ask = Ask::Permission;
  int differ = 0;
  for (uint32_t now = 2000; now < 6000; now += 250) {
    Frame a, b;
    drawScene(a.canvas, calm, now);
    drawScene(b.canvas, ask, now);
    differ += a.px != b.px;
    TEST_ASSERT_EQUAL(0, b.canvas.overflowCount);
  }
  TEST_ASSERT_TRUE(differ > 10);
}

void test_tap_makes_him_hop() {
  const SceneState s = sceneOf(Mode::Working, 0, 0, 1, Mode::Working);
  Senses tapped;
  tapped.tapped = true;
  tapped.tapAt = 5000;
  Frame still, hop;
  drawScene(still.canvas, s, 5200);
  drawScene(hop.canvas, s, 5200, &tapped);
  TEST_ASSERT_TRUE(still.px != hop.px);
  TEST_ASSERT_EQUAL(0, hop.canvas.overflowCount);
}

// ---- record and replay ----

// Draws `in` at `now` the board's way (record once, replay per 40-row strip)
// and directly; the pixels must match exactly.
static void expectReplayMatches(const ScreenInput& in, uint32_t now) {
  TestCanvas direct(480, 0, 480, 0, 0, 1);
  drawScreen(direct.canvas, in, now);

  static DrawCmd cmds[4000];
  static float params[2000];
  DrawList list;
  list.cmds = cmds;
  list.cap = 4000;
  list.params = params;
  list.paramCap = 2000;
  Canvas rec;
  rec.width = 480;
  rec.stripY0 = 0;
  rec.stripH = 480;
  rec.record = &list;
  drawScreen(rec, in, now);
  TEST_ASSERT_FALSE(list.overflowed);
  TEST_ASSERT_EQUAL(direct.canvas.overflowCount, rec.overflowCount);

  std::vector<uint16_t> replayed(480 * 480, 0);
  for (int y = 0; y < 480; y += 40) {
    Canvas strip;
    strip.buf = replayed.data() + y * 480;
    strip.width = 480;
    strip.stripY0 = y;
    strip.stripH = 40;
    replay(list, strip);
  }
  int differ = 0;
  for (size_t i = 0; i < replayed.size(); i++) differ += replayed[i] != direct.px[i];
  TEST_ASSERT_EQUAL(0, differ);
}

void test_record_replay_matches_direct_drawing() {
  ScreenInput in;
  in.scene = sceneOf(Mode::Working, 95, 0, 1, Mode::Working);
  in.meter.hasPct = true;
  in.meter.pct = in.meter.prevPct = 95;
  in.meter.has5 = in.meter.hasR5 = true;
  in.meter.u5 = 40;
  in.meter.reset5At = 999999;
  for (uint32_t now = 1000; now < 9000; now += 1300) expectReplayMatches(in, now);
  in.scene = sceneOf(Mode::Compacting, 95, 0, 1, Mode::Working);
  expectReplayMatches(in, 1500);
  // The face, through a few acts (with its snot bubble and glows).
  in.scene = sceneOf(Mode::Idle, 0, 0, 0, Mode::Idle);
  for (uint32_t now = FACE_AFTER_MS + 100; now < FACE_AFTER_MS + 60000; now += 2900) expectReplayMatches(in, now);
}

// ---- final review fixes ----

void test_context_bar_floats_above_clawd() {
  // Typing, 10 s in (before any desk event): at 65% the bar is in the warm
  // colour, filled about 65% of its 108 px, all of it above his hat.
  Frame f;
  drawScene(f.canvas, sceneOf(Mode::Working, 65, 1, 1, Mode::Working), 10000);
  const uint16_t warm = rgb565(METER_WARM), hat = rgb565(COLOR_HAT);
  int x0 = 480, x1 = -1, barBottom = -1, hatTop = 480;
  for (int y = 0; y < 480; y++)
    for (int x = 0; x < 480; x++) {
      if (f.at(x, y) == warm) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y > barBottom) barBottom = y;
      }
      if (f.at(x, y) == hat && y < hatTop) hatTop = y;
    }
  TEST_ASSERT_TRUE_MESSAGE(x1 >= 0, "a warm bar is drawn");
  TEST_ASSERT_INT_WITHIN(10, 70, x1 - x0 + 1);
  TEST_ASSERT_TRUE_MESSAGE(barBottom < hatTop, "the bar is above his hat");
  // Ablaze it turns red.
  Frame hot;
  drawScene(hot.canvas, sceneOf(Mode::Working, 95, 1, 1, Mode::Working), 10000);
  TEST_ASSERT_TRUE(hasColor(hot, METER_BLAZE));
}

static MeterData fullMeter() {
  MeterData m = meterOf(30);
  m.has5 = m.hasR5 = m.has7 = m.hasR7 = m.hasCost = m.hasTod = true;
  m.u5 = 23;
  m.reset5At = 8040u * 1000;
  m.u7 = 61;
  m.reset7At = 3u * 86400 * 1000;
  return m;
}

void test_nothing_across_the_top_of_the_screen() {
  // No meter panel and no banner, whatever the meter data or a pending ask:
  // the top of the screen is the background.
  ScreenInput in;
  in.scene = sceneOf(Mode::Working, 30, 1, 1, Mode::Working);
  in.scene.ask = Ask::Permission;
  in.meter = fullMeter();
  TestCanvas t(480, 0, 480, 0, 0, 1);
  drawScreen(t.canvas, in, 10000);
  int lit = 0;
  for (int y = 0; y < 150; y++)
    for (int x = 0; x < 480; x++) lit += t.at(x, y) != rgb565(COLOR_BACKGROUND);
  TEST_ASSERT_EQUAL(0, lit);
}

void test_face_has_no_status_line() {
  // The face looks the same with or without meter data.
  ScreenInput with;
  with.scene = sceneOf(Mode::Waiting, 30, 0, 1, Mode::Working);
  with.meter = fullMeter();
  ScreenInput without = with;
  without.meter = MeterData{};
  without.meter.hasTod = true;
  without.meter.todSec = with.meter.todSec;
  without.meter.todAt = with.meter.todAt;
  const uint32_t now = FACE_AFTER_MS + 5000;
  TestCanvas a(480, 0, 480, 0, 0, 1), b(480, 0, 480, 0, 0, 1);
  drawScreen(a.canvas, with, now);
  drawScreen(b.canvas, without, now);
  int differ = 0;
  for (size_t i = 0; i < a.px.size(); i++) differ += a.px[i] != b.px[i];
  TEST_ASSERT_EQUAL(0, differ);
}

// ---- one Clawd per thread ----

// The rows [y0, y1) holding his hat's colour.
static void hatRows(const TestCanvas& t, int* top, int* bottom) {
  *top = 480;
  *bottom = -1;
  for (int y = 0; y < 480; y++)
    for (int x = 0; x < 480; x++)
      if (t.at(x, y) == rgb565(COLOR_HAT)) {
        if (y < *top) *top = y;
        if (y > *bottom) *bottom = y;
      }
}

static ScreenInput deskOf(int n) {
  ScreenInput in;
  in.threads = n;
  const int pcts[] = {75, 17, 40};
  for (int i = 0; i < n; i++) in.desk[i] = sceneOf(Mode::Working, pcts[i], 1, 1, Mode::Working);
  in.scene = in.desk[0];
  return in;
}

static bool hatBetween(const TestCanvas& t, int y0, int y1) {
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < 480; x++)
      if (t.at(x, y) == rgb565(COLOR_HAT)) return true;
  return false;
}

// The columns holding his hat's colour in rows [y0, y1): leftmost, rightmost
// and how many separate runs (one per Clawd).
static int hatRuns(const TestCanvas& t, int y0, int y1, int* left, int* right) {
  bool col[480] = {false};
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < 480; x++)
      if (t.at(x, y) == rgb565(COLOR_HAT)) col[x] = true;
  int runs = 0;
  *left = 480;
  *right = -1;
  for (int x = 0; x < 480; x++) {
    if (col[x] && (x == 0 || !col[x - 1])) runs++;
    if (col[x] && x < *left) *left = x;
    if (col[x]) *right = x;
  }
  return runs;
}

void test_a_station_has_no_desk_of_its_own() {
  Frame f;
  drawScene(f.canvas, sceneOf(Mode::Working, 30, 1, 1, Mode::Working), 10000, nullptr, true);
  TEST_ASSERT_FALSE(f.any(rgb565(COLOR_WOOD)));
  TEST_ASSERT_TRUE(f.any(rgb565(COLOR_HAT)));
}

void test_a_station_sprays_beside_its_laptop() {
  // Compacting at a station: no camera pan, and he stays within it.
  const SceneState s = sceneOf(Mode::Compacting, 30, 0, 1, Mode::Working);
  TEST_ASSERT_EQUAL_FLOAT(0, cameraX(s, MOVE_MS * 2, true));
  Frame f;
  drawScene(f.canvas, s, MOVE_MS * 2, nullptr, true);
  int left, right;
  TEST_ASSERT_EQUAL(1, hatRuns(f, 0, 480, &left, &right));
  TEST_ASSERT_TRUE(left >= Frame::dx(STATION_X0) && right < Frame::dx(STATION_X1));
}

void test_threads_share_one_table() {
  for (int n = 2; n <= 3; n++) {
    TestCanvas t(480, 0, 480, 0, 0, 1);
    drawScreen(t.canvas, deskOf(n), 10000);
    // One wooden top, unbroken across nearly the whole screen.
    int widest = 0;
    for (int y = 300; y < 440; y++) {
      int run = 0, best = 0;
      for (int x = 0; x < 480; x++) {
        run = t.at(x, y) == rgb565(COLOR_WOOD) ? run + 1 : 0;
        if (run > best) best = run;
      }
      if (best > widest) widest = best;
    }
    TEST_ASSERT_TRUE_MESSAGE(widest > 440, "one table across the screen");
    // n hats side by side, all at the table.
    int left, right;
    TEST_ASSERT_EQUAL(n, hatRuns(t, 0, 480, &left, &right));
    TEST_ASSERT_EQUAL(0, t.canvas.overflowCount);
  }
}

void test_more_at_the_table_are_smaller() {
  // His hat (4 sprite rows): 48 px alone, 36 with two at the table (3x),
  // 24 with three (2x).
  const int heights[] = {0, 48, 36, 24};
  for (int n = 1; n <= 3; n++) {
    TestCanvas t(480, 0, 480, 0, 0, 1);
    drawScreen(t.canvas, deskOf(n), 10000);
    int top, bottom;
    hatRows(t, &top, &bottom);
    TEST_ASSERT_EQUAL(heights[n], bottom - top + 1);
  }
}

void test_names_under_the_table() {
  ScreenInput named = deskOf(2);
  snprintf(named.names[0], sizeof named.names[0], "%s", "AIDESK");
  snprintf(named.names[1], sizeof named.names[1], "%s", "OTHER");
  TestCanvas a(480, 0, 480, 0, 0, 1), b(480, 0, 480, 0, 0, 1);
  drawScreen(a.canvas, named, 10000);
  drawScreen(b.canvas, deskOf(2), 10000);
  int left = 0, right = 0;
  for (int y = 440; y < 480; y++)
    for (int x = 0; x < 480; x++) (x < 240 ? left : right) += a.at(x, y) != b.at(x, y);
  TEST_ASSERT_TRUE(left > 20);
  TEST_ASSERT_TRUE(right > 20);
}

void test_the_face_waits_for_every_thread() {
  ScreenInput in = deskOf(2);
  const uint32_t now = FACE_AFTER_MS + 60000;
  in.desk[0] = sceneOf(Mode::Waiting, 75, 0, 1, Mode::Working);
  in.desk[1] = sceneOf(Mode::Working, 17, 1, 1, Mode::Working);
  in.scene = in.desk[0];
  TEST_ASSERT_FALSE(faceUp(in, now));
  in.desk[1] = sceneOf(Mode::Waiting, 17, now - FACE_AFTER_MS + 5000, 1, Mode::Working);
  TEST_ASSERT_FALSE(faceUp(in, now));
  TEST_ASSERT_TRUE(faceUp(in, now + 5000));
}

void test_canvas_clips_to_its_columns() {
  // Drawn directly and recorded then replayed: nothing outside x 100..200.
  for (int recorded = 0; recorded < 2; recorded++) {
    TestCanvas t(480, 0, 480, 0, 0, 1);
    static DrawCmd cmds[64];
    static float params[256];
    DrawList list;
    list.cmds = cmds;
    list.cap = 64;
    list.params = params;
    list.paramCap = 256;
    Canvas c = t.canvas;
    if (recorded) c.record = &list;
    c.clipX0 = 100;
    c.clipX1 = 200;
    c.fillRect(0, 10, 480, 10, Rgb{255, 0, 0});
    c.fillEllipse(150, 100, 120, 30, Rgb{0, 255, 0});
    const float rx[] = {120, 60}, ry[] = {40, 20};
    c.glowEllipses(150, 200, rx, ry, 2, Rgb{0, 0, 255}, 0.5f);
    if (recorded) replay(list, t.canvas);
    int outside = 0, inside = 0;
    for (int y = 0; y < 480; y++)
      for (int x = 0; x < 480; x++) {
        const bool lit = t.at(x, y) != 0;
        if (lit && (x < 100 || x >= 200)) outside++;
        if (lit && x >= 100 && x < 200) inside++;
      }
    TEST_ASSERT_EQUAL_MESSAGE(0, outside, recorded ? "recorded" : "direct");
    TEST_ASSERT_TRUE(inside > 1000);
  }
}

void test_update_screen_shows_progress() {
  ScreenInput in;
  in.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  in.updating = 50;
  TestCanvas t(480, 0, 480, 0, 0, 1);
  drawScreen(t.canvas, in, 5000);
  const uint16_t cool = rgb565(METER_COOL);
  // The bar runs from x 80 to 400 at y 240..264: half of it lit.
  TEST_ASSERT_EQUAL_HEX16(cool, t.at(100, 252));
  TEST_ASSERT_NOT_EQUAL(cool, t.at(380, 252));
  in.updating = 100;
  TestCanvas done(480, 0, 480, 0, 0, 1);
  drawScreen(done.canvas, in, 5000);
  TEST_ASSERT_EQUAL_HEX16(cool, done.at(380, 252));
  // No desk under it.
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BACKGROUND), done.at(240, 420));
  // The title shows, in Clawd's orange.
  int title = 0;
  for (int y = 186; y < 218; y++)
    for (int x = 0; x < 480; x++) title += done.at(x, y) == rgb565(COLOR_BODY);
  TEST_ASSERT_TRUE(title > 100);
}

void test_face_never_shows_the_cost() {
  ScreenInput in;
  in.scene = sceneOf(Mode::Waiting, 30, 0, 1, Mode::Working);
  in.meter = meterOf(30);
  in.meter.hasCost = true;
  in.meter.cost = 3.87f;
  TEST_ASSERT_NULL(faceContext(in, FACE_AFTER_MS + 5000).costText);
}

void test_attention_dims_at_night_after_a_while() {
  ScreenInput in;
  in.scene = sceneOf(Mode::Waiting, 0, 0, 1, Mode::Working);
  in.scene.ask = Ask::Permission;
  in.meter.hasTod = true;
  in.meter.todSec = 3 * 3600;  // 3 a.m.
  in.meter.todAt = 0;
  TEST_ASSERT_TRUE(screenBrightness(in, FACE_AFTER_MS + 1000) > 100);
  TEST_ASSERT_TRUE(screenBrightness(in, FACE_AFTER_MS + 3 * 60000) < 100);
  // By day it stays bright.
  in.meter.todSec = 15 * 3600;
  TEST_ASSERT_TRUE(screenBrightness(in, FACE_AFTER_MS + 3 * 60000) > 100);
}

void test_wide_eye_glint_stays_inside_the_eye() {
  // Attention: wide eyes with sad lids; no white above the lid.
  FaceCtx c = faceCtx(1000);
  c.ask = Ask::Permission;
  const FaceParams f = faceAct(Act::Attention, 100, c);
  TestCanvas t(480, 0, 480, 0, 0, 1);
  t.canvas.fillRect(0, 0, 480, 480, COLOR_BODY);
  drawFaceParams(t.canvas, f, c.now);
  const uint16_t white = rgb565(Rgb{245, 245, 240});
  for (int y = 0; y < 480; y++)
    for (int x = 0; x < 480; x++) {
      if (t.at(x, y) != white) continue;
      // A glint pixel: the eye's dark must be directly above it (it sits in the eye).
      bool darkAbove = false;
      for (int dy = 1; dy <= 12 && y - dy >= 0; dy++) darkAbove = darkAbove || t.at(x, y - dy) == rgb565(COLOR_EYE);
      TEST_ASSERT_TRUE(darkAbove);
    }
}

void test_a_tap_wakes_him_with_a_start() {
  // Asleep after 30 minutes alone.
  const uint32_t asleepAt = FACE_SLEEP_MS - FACE_AFTER_MS + 5000;
  FaceCtx c = faceCtx(asleepAt);
  TEST_ASSERT_EQUAL(Act::Sleep, faceDirector(c).act);
  // Tapped: a start, not a boop.
  c.senses.tapped = true;
  c.senses.tapAt = c.now;
  FaceCtx after = c;
  after.faceAgo += 300;
  after.now += 300;
  TEST_ASSERT_EQUAL(Act::Surprised, faceDirector(after).act);
  // Then awake: not back to sleep a few seconds later...
  after.faceAgo += 5000;
  after.now += 5000;
  TEST_ASSERT_NOT_EQUAL(Act::Sleep, faceDirector(after).act);
  TEST_ASSERT_FALSE(faceAsleep(after));
  // ...until he has been left alone long enough again.
  after.faceAgo += FACE_SLEEP_MS;
  after.now += FACE_SLEEP_MS;
  TEST_ASSERT_EQUAL(Act::Sleep, faceDirector(after).act);
  // A shake wakes him the same way.
  FaceCtx shaken = faceCtx(asleepAt);
  shaken.senses.shaken = true;
  shaken.senses.shakeAt = shaken.now - 200;
  TEST_ASSERT_EQUAL(Act::Surprised, faceDirector(shaken).act);
}

void test_no_act_repeats_within_eight_even_across_bags() {
  for (uint32_t seed = 1; seed < 40; seed++) {
    std::vector<Act> seq;
    for (uint32_t bag = 0; bag < 12; bag++) {
      Act acts[FACE_BAG];
      faceBag(faceCtx(0, seed), bag, acts);
      for (Act a : acts) seq.push_back(a);
    }
    for (size_t i = 0; i < seq.size(); i++)
      for (size_t j = i + 1; j < seq.size() && j < i + FACE_BAG; j++)
        TEST_ASSERT_NOT_EQUAL((int)seq[i], (int)seq[j]);
  }
}

void test_desk_drifts_a_few_pixels_against_burn_in() {
  int distinct = 0;
  Vec last{99, 99};
  for (uint32_t t = 0; t < 3600000; t += BURN_IN_STEP_MS) {
    const Vec v = burnInShift(t);
    TEST_ASSERT_TRUE(v.x >= -2 && v.x <= 2 && v.y >= -2 && v.y <= 2);
    if (v.x != last.x || v.y != last.y) distinct++;
    last = v;
  }
  TEST_ASSERT_TRUE(distinct >= 5);
  // The desk actually moves with it.
  ScreenInput in;
  in.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  uint32_t a = 0, b = BURN_IN_STEP_MS;
  while (burnInShift(a).x == burnInShift(b).x && burnInShift(a).y == burnInShift(b).y) b += BURN_IN_STEP_MS;
  TestCanvas fa(480, 0, 480, 0, 0, 1), fb(480, 0, 480, 0, 0, 1);
  drawScreen(fa.canvas, in, a);
  drawScreen(fb.canvas, in, b);
  int differ = 0;
  // The desk's wooden top, which only moves with the drift.
  for (int y = 0; y < 480; y++)
    for (int x = 0; x < 480; x++)
      differ += (fa.at(x, y) == rgb565(COLOR_WOOD)) != (fb.at(x, y) == rgb565(COLOR_WOOD));
  TEST_ASSERT_TRUE(differ > 50);
}

void test_long_sleep_goes_dark() {
  ScreenInput in;
  in.scene = sceneOf(Mode::Idle, 0, 0, 0, Mode::Idle);
  const uint32_t deep = FACE_SLEEP_MS + FACE_DEEP_SLEEP_MS + 60000;
  TestCanvas f(480, 0, 480, 0, 0, 1);
  drawScreen(f.canvas, in, deep);
  // Mostly black now, not his orange; a small dim z still drifts about.
  int orange = 0, lit = 0;
  for (uint16_t p : f.px) {
    orange += p == rgb565(COLOR_BODY);
    lit += p != 0;
  }
  TEST_ASSERT_EQUAL(0, orange);
  TEST_ASSERT_TRUE(lit > 20 && lit < 4000);
  TEST_ASSERT_TRUE(screenBrightness(in, deep) <= 40);
  // An hour asleep is not yet deep.
  TestCanvas g(480, 0, 480, 0, 0, 1);
  drawScreen(g.canvas, in, FACE_SLEEP_MS + 60000);
  TEST_ASSERT_TRUE(g.at(0, 479) == rgb565(COLOR_BODY));
}

void test_key_swaps_face_and_desk_for_a_while() {
  // Face up: KEY lowers it to show the meter and the desk.
  ScreenInput in;
  in.scene = sceneOf(Mode::Waiting, 30, 0, 1, Mode::Working);
  in.meter = meterOf(30);
  const uint32_t now = FACE_AFTER_MS + 60000;
  TEST_ASSERT_TRUE(faceUp(in, now));
  in.senses.keyed = true;
  in.senses.keyAt = now;
  TEST_ASSERT_FALSE(faceUp(in, now + 1000));
  TEST_ASSERT_TRUE(faceUp(in, now + PEEK_MS + 10));
  // At the desk while Claude works: KEY brings his face up.
  ScreenInput work;
  work.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  work.senses.keyed = true;
  work.senses.keyAt = 5000;
  TEST_ASSERT_TRUE(faceUp(work, 6000));
  TEST_ASSERT_FALSE(faceUp(work, 5000 + PEEK_MS + 10));
  TestCanvas f(480, 0, 480, 0, 0, 1);
  drawScreen(f.canvas, work, 5000 + FACE_RISE_MS + 500);
  TEST_ASSERT_EQUAL_HEX16(rgb565(COLOR_BODY), f.at(0, 479));
}

// ---- Pixelings' agent on the board ----

void test_a_tap_on_him_is_on_him_and_around_him_is_not() {
  ScreenInput in;
  in.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  const uint32_t t = 5000;
  // Behind the laptop, on his stool: CSS x 36..69, his hat from 15 sprite
  // pixels over the ground.
  TEST_ASSERT_TRUE(tapOnClawd(in, t, 36 * 4 + 60, 400));
  TEST_ASSERT_TRUE(tapOnClawd(in, t, 36 * 4 + 60, 440 - 15 * 3 * 4 + 10));
  // The empty screen over him, and its far corners.
  TEST_ASSERT_FALSE(tapOnClawd(in, t, 240, 30));
  TEST_ASSERT_FALSE(tapOnClawd(in, t, 460, 460));
  TEST_ASSERT_FALSE(tapOnClawd(in, t, 5, 200));
  // His face, risen, is all of him.
  ScreenInput quiet;
  quiet.scene = sceneOf(Mode::Waiting, 30, 0, 1, Mode::Working);
  TEST_ASSERT_TRUE(tapOnClawd(quiet, FACE_AFTER_MS + 1000, 460, 20));
}

void test_his_look_colours_his_body_and_his_face() {
  const Rgb blue{95, 155, 245};
  ScreenInput work;
  work.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  work.scene.body = blue;
  work.senses.keyed = true;
  work.senses.keyAt = 5000;
  TestCanvas f(480, 0, 480, 0, 0, 1);
  drawScreen(f.canvas, work, 5000 + FACE_RISE_MS + 500);
  TEST_ASSERT_EQUAL_HEX16(rgb565(blue), f.at(0, 479));
  // At the desk, some of him is blue and none of him orange.
  ScreenInput desk;
  desk.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  desk.scene.body = blue;
  TestCanvas d(480, 0, 480, 0, 0, 1);
  drawScreen(d.canvas, desk, 5000);
  int blues = 0;
  for (int y = 0; y < 480; y++)
    for (int x = 0; x < 480; x++) blues += d.at(x, y) == rgb565(blue);
  TEST_ASSERT_TRUE(blues > 100);
  setClawdBody(COLOR_BODY);
}

void test_his_title_and_place_show_over_the_desk() {
  ScreenInput plain;
  plain.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  ScreenInput named = plain;
  snprintf(named.title, sizeof named.title, "%s", "Fix the login");
  named.agents = 3;
  named.place = 1;
  named.asking = 1;
  TestCanvas a(480, 0, 480, 0, 0, 1), b(480, 0, 480, 0, 0, 1);
  drawScreen(a.canvas, named, 5000);
  drawScreen(b.canvas, plain, 5000);
  int title = 0, place = 0, red = 0;
  for (int y = 0; y < 110; y++)
    for (int x = 0; x < 480; x++) {
      if (a.at(x, y) == b.at(x, y)) continue;
      (y < 70 ? title : place)++;
      red += a.at(x, y) == rgb565(Rgb{235, 70, 60});
    }
  TEST_ASSERT_TRUE(title > 50);
  TEST_ASSERT_TRUE(place > 10);
  // Someone else asks: a red "!".
  TEST_ASSERT_TRUE(red > 0);
}

void test_power_holds_the_face_while_claude_works() {
  ScreenInput work;
  work.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  work.meter = meterOf(30);
  TEST_ASSERT_FALSE(faceUp(work, 6000));
  work.senses.faceHeld = true;
  work.senses.faceHeldAt = 5000;
  TEST_ASSERT_TRUE(faceUp(work, 6000));
  TEST_ASSERT_TRUE(faceUp(work, 5000 + 20u * 60u * 1000u));
  // The face starts fresh from the press.
  TEST_ASSERT_EQUAL_UINT32(1000, faceContext(work, 6000).faceAgo);
  // KEY still shows the desk for a while, then the face comes back.
  work.senses.keyed = true;
  work.senses.keyAt = 10000;
  TEST_ASSERT_FALSE(faceUp(work, 11000));
  TEST_ASSERT_TRUE(faceUp(work, 10000 + PEEK_MS + 10));
  // Pressed again: back to the desk.
  work.senses.faceHeld = false;
  TEST_ASSERT_FALSE(faceUp(work, 60000));
}

void test_brightness_follows_the_chosen_level() {
  ScreenInput in;
  in.scene = sceneOf(Mode::Working, 30, 0, 1, Mode::Working);
  const uint8_t full = screenBrightness(in, 1000);
  in.senses.brightness = 1;
  const uint8_t mid = screenBrightness(in, 1000);
  in.senses.brightness = 2;
  const uint8_t low = screenBrightness(in, 1000);
  TEST_ASSERT_TRUE(full > mid && mid > low && low > 0);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_key_swaps_face_and_desk_for_a_while);
  RUN_TEST(test_power_holds_the_face_while_claude_works);
  RUN_TEST(test_brightness_follows_the_chosen_level);
  RUN_TEST(test_desk_drifts_a_few_pixels_against_burn_in);
  RUN_TEST(test_long_sleep_goes_dark);
  RUN_TEST(test_no_act_repeats_within_eight_even_across_bags);
  RUN_TEST(test_a_tap_wakes_him_with_a_start);
  RUN_TEST(test_face_never_shows_the_cost);
  RUN_TEST(test_update_screen_shows_progress);
  RUN_TEST(test_canvas_clips_to_its_columns);
  RUN_TEST(test_the_face_waits_for_every_thread);
  RUN_TEST(test_a_station_has_no_desk_of_its_own);
  RUN_TEST(test_a_station_sprays_beside_its_laptop);
  RUN_TEST(test_threads_share_one_table);
  RUN_TEST(test_more_at_the_table_are_smaller);
  RUN_TEST(test_names_under_the_table);
  RUN_TEST(test_nothing_across_the_top_of_the_screen);
  RUN_TEST(test_face_has_no_status_line);
  RUN_TEST(test_context_bar_floats_above_clawd);
  RUN_TEST(test_attention_dims_at_night_after_a_while);
  RUN_TEST(test_wide_eye_glint_stays_inside_the_eye);
  RUN_TEST(test_record_replay_matches_direct_drawing);
  RUN_TEST(test_desk_events_while_working_only);
  RUN_TEST(test_desk_events_stay_on_screen);
  RUN_TEST(test_turn_done_celebrates);
  RUN_TEST(test_pending_ask_raises_the_alert);
  RUN_TEST(test_tap_makes_him_hop);
  RUN_TEST(test_glitch_tears_rows_apart);
  RUN_TEST(test_font_has_every_letter_digit_and_meter_symbol);
  RUN_TEST(test_text_width_for_centring);
  RUN_TEST(test_fill_ellipse);
  RUN_TEST(test_sprite_rotated_quarter_turn);
  RUN_TEST(test_face_after_30s_of_nothing);
  RUN_TEST(test_face_fills_screen_orange_with_two_eyes);
  RUN_TEST(test_face_rises_from_the_bottom);
  RUN_TEST(test_face_gone_when_work_starts);
  RUN_TEST(test_director_bags_never_repeat);
  RUN_TEST(test_director_calm_then_act_each_beat);
  RUN_TEST(test_director_many_different_acts);
  RUN_TEST(test_quirks_only_in_the_calm);
  RUN_TEST(test_quirks_fill_the_calm);
  RUN_TEST(test_quirks_many_and_never_back_to_back);
  RUN_TEST(test_every_quirk_changes_the_face);
  RUN_TEST(test_block_eye_has_no_gaps_at_any_width);
  RUN_TEST(test_every_quirk_stays_on_screen);
  RUN_TEST(test_interrupts_take_priority);
  RUN_TEST(test_falls_asleep_left_alone_and_sooner_at_night);
  RUN_TEST(test_moods_shift_the_acts);
  RUN_TEST(test_every_act_stays_on_screen);
  RUN_TEST(test_life_blinks_at_random);
  RUN_TEST(test_tilt_moves_the_gaze);
  RUN_TEST(test_desk_and_idle_clawd_centred);
  RUN_TEST(test_camera_pans_for_the_extinguisher);
  RUN_TEST(test_leaving_compacting_fits_panel);
  RUN_TEST(test_scene_stands_on_the_bottom);
  RUN_TEST(test_extinguisher_in_front_of_desk);
  RUN_TEST(test_scene_is_at_least_4x);
  RUN_TEST(test_pct_out_of_range_draws);
  RUN_TEST(test_idle_fits_panel);
  RUN_TEST(test_desk_scene_fits_panel);
  RUN_TEST(test_sleep_after_150s_in_waiting);
  RUN_TEST(test_random_matches_ts);
  RUN_TEST(test_loopPhase_wraps);
  RUN_TEST(test_heat_levels);
  RUN_TEST(test_flipOn_slots);
  RUN_TEST(test_clawd_hat_above_body);
  RUN_TEST(test_fillRect_scales_and_offsets);
  RUN_TEST(test_fillRect_clips_to_strip);
  RUN_TEST(test_blend_half_alpha);
  RUN_TEST(test_fillRect_alpha_blends_over_background);
  RUN_TEST(test_sprite_runs);
  RUN_TEST(test_text_width);
  RUN_TEST(test_a_tap_on_him_is_on_him_and_around_him_is_not);
  RUN_TEST(test_his_look_colours_his_body_and_his_face);
  RUN_TEST(test_his_title_and_place_show_over_the_desk);
  return UNITY_END();
}
