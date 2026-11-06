// Native tests for turning raw sensor readings into Senses: tilt, shake, tap.
// Run with `pio test -e native -f test_sense`.
#include <unity.h>

#include "scene/senses.h"
#include "sense/motion.h"

void setUp() {}
void tearDown() {}

// Upright on its stand the accelerometer reads gravity on +Y.
void test_upright_is_level() {
  MotionSense m;
  Senses s;
  for (uint32_t t = 0; t < 2000; t += 20) m.accel(0, 1, 0, t, s);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, s.tiltX);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, s.tiltY);
  TEST_ASSERT_FALSE(s.shaken);
}

void test_tilt_is_smoothed_and_clamped() {
  MotionSense m;
  Senses s;
  // Rests upright first (it learns how it rests in its first seconds).
  for (uint32_t t = 0; t < 2500; t += 20) m.accel(0, 1, 0, t, s);
  // Leaned well over to one side: x reads 0.7 g.
  m.accel(0.7f, 0.7f, 0, 2520, s);
  const float first = s.tiltX;
  TEST_ASSERT_TRUE(first != 0);
  TEST_ASSERT_TRUE(first > -1 && first < 1);
  for (uint32_t t = 2540; t < 3700; t += 20) m.accel(0.7f, 0.7f, 0, t, s);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 1, s.tiltX < 0 ? -s.tiltX : s.tiltX);
  TEST_ASSERT_TRUE(s.tiltX * first > 0);
  // Tipped back: z reads 0.3 g.
  MotionSense back;
  Senses b;
  for (uint32_t t = 0; t < 2500; t += 20) back.accel(0, 1, 0, t, b);
  for (uint32_t t = 2500; t < 4000; t += 20) back.accel(0, 0.95f, 0.3f, t, b);
  TEST_ASSERT_TRUE(b.tiltY > 0.4f || b.tiltY < -0.4f);
}

void test_shake_detected_once_typing_is_not() {
  MotionSense m;
  Senses s;
  // Typing on the desk: tiny jitters.
  for (uint32_t t = 0; t < 3000; t += 20) m.accel(0.02f * ((t / 20) % 2), 1.03f, 0, t, s);
  TEST_ASSERT_FALSE(s.shaken);
  // A real shake: big swings for half a second.
  for (uint32_t t = 3000; t < 3500; t += 20) m.accel(((t / 20) % 2) ? 1.6f : -1.4f, 1, 0.4f, t, s);
  TEST_ASSERT_TRUE(s.shaken);
  const uint32_t at = s.shakeAt;
  TEST_ASSERT_TRUE(at >= 3000 && at < 3500);
  // Keeping on shaking does not restart it every sample.
  for (uint32_t t = 3500; t < 3800; t += 20) m.accel(((t / 20) % 2) ? 1.6f : -1.4f, 1, 0.4f, t, s);
  TEST_ASSERT_EQUAL_UINT32(at, s.shakeAt);
}

void test_short_press_is_a_tap() {
  TouchSense t;
  Senses s;
  t.sample(false, 0, 0, 0, s);
  t.sample(true, 200, 220, 100, s);
  t.sample(true, 204, 222, 180, s);
  TEST_ASSERT_FALSE(s.tapped);
  t.sample(false, 0, 0, 260, s);
  TEST_ASSERT_TRUE(s.tapped);
  TEST_ASSERT_EQUAL_UINT32(260, s.tapAt);
  TEST_ASSERT_EQUAL(200, s.tapX);
  TEST_ASSERT_EQUAL(220, s.tapY);
}

void test_long_press_or_drag_is_not_a_tap() {
  TouchSense t;
  Senses s;
  t.sample(true, 100, 100, 0, s);
  t.sample(false, 0, 0, 900, s);
  TEST_ASSERT_FALSE(s.tapped);
  t.sample(true, 100, 100, 1000, s);
  t.sample(true, 220, 100, 1100, s);
  t.sample(false, 0, 0, 1150, s);
  TEST_ASSERT_FALSE(s.tapped);
}

void test_resting_lean_reads_level() {
  // On its stand the board leans back a little (measured: -0.05, 0.94, -0.11).
  MotionSense m;
  Senses s;
  for (uint32_t t = 0; t < 3000; t += 20) m.accel(-0.05f, 0.94f, -0.11f, t, s);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, s.tiltX);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, s.tiltY);
  // Leaning it from there still reads.
  for (uint32_t t = 3000; t < 4000; t += 20) m.accel(0.45f, 0.82f, -0.11f, t, s);
  TEST_ASSERT_TRUE(s.tiltX > 0.8f || s.tiltX < -0.8f);
}

void test_startup_junk_is_not_learned_as_rest() {
  // The sensor's first readings after power-up can be zeros.
  MotionSense m;
  Senses s;
  for (uint32_t t = 0; t < 200; t += 20) m.accel(0, 0, 0, t, s);
  // ...then skewed while its filter settles.
  for (uint32_t t = 200; t < 700; t += 20) m.accel(-0.4f, 0.85f, -0.5f, t, s);
  for (uint32_t t = 700; t < 4000; t += 20) m.accel(-0.05f, 0.94f, -0.11f, t, s);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, s.tiltX);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, s.tiltY);
}

void test_a_tap_between_polls_still_counts() {
  // The panel interrupted, but by the next read the finger was gone.
  TouchSense t;
  Senses s;
  t.sample(false, 0, 0, 0, s);
  t.irq(40);
  t.sample(false, 0, 0, 60, s);
  TEST_ASSERT_TRUE(s.tapped);
  TEST_ASSERT_EQUAL_UINT32(60, s.tapAt);
  // An interrupt for a press that is then seen makes one tap, not two.
  TouchSense u;
  Senses v;
  u.irq(100);
  u.sample(true, 200, 200, 110, v);
  u.sample(false, 0, 0, 200, v);
  TEST_ASSERT_TRUE(v.tapped);
  const uint32_t first = v.tapAt;
  u.sample(false, 0, 0, 260, v);
  TEST_ASSERT_EQUAL_UINT32(first, v.tapAt);
  // A trailing interrupt just after the release is not another tap.
  u.irq(280);
  u.sample(false, 0, 0, 300, v);
  TEST_ASSERT_EQUAL_UINT32(first, v.tapAt);
}

void test_buttons_debounce_and_count_presses() {
  ButtonSense b;
  Senses s;
  // Contact bounce: a few ms low is not a press.
  b.sample(true, false, 0, s);
  b.sample(false, false, 8, s);
  TEST_ASSERT_FALSE(s.keyed);
  TEST_ASSERT_EQUAL(0, s.brightness);
  // BOOT held down: one press, however long it is held.
  for (uint32_t t = 100; t < 600; t += 10) b.sample(true, false, t, s);
  for (uint32_t t = 600; t < 660; t += 10) b.sample(false, false, t, s);
  TEST_ASSERT_EQUAL(1, s.brightness);
  // Three presses come back round to full brightness.
  for (int i = 0; i < 2; i++) {
    for (uint32_t t = 1000 + i * 500; t < 1100 + i * 500; t += 10) b.sample(true, false, t, s);
    for (uint32_t t = 1100 + i * 500; t < 1160 + i * 500; t += 10) b.sample(false, false, t, s);
  }
  TEST_ASSERT_EQUAL(0, s.brightness);
  // KEY: a press records when.
  for (uint32_t t = 3000; t < 3100; t += 10) b.sample(false, true, t, s);
  TEST_ASSERT_TRUE(s.keyed);
  TEST_ASSERT_TRUE(s.keyAt >= 3000 && s.keyAt < 3100);
}

void test_power_press_toggles_the_held_face() {
  ButtonSense b;
  Senses s;
  TEST_ASSERT_FALSE(s.faceHeld);
  b.powerPressed(1000, s);
  TEST_ASSERT_TRUE(s.faceHeld);
  TEST_ASSERT_EQUAL_UINT32(1000, s.faceHeldAt);
  b.powerPressed(5000, s);
  TEST_ASSERT_FALSE(s.faceHeld);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_buttons_debounce_and_count_presses);
  RUN_TEST(test_power_press_toggles_the_held_face);
  RUN_TEST(test_a_tap_between_polls_still_counts);
  RUN_TEST(test_upright_is_level);
  RUN_TEST(test_resting_lean_reads_level);
  RUN_TEST(test_startup_junk_is_not_learned_as_rest);
  RUN_TEST(test_tilt_is_smoothed_and_clamped);
  RUN_TEST(test_shake_detected_once_typing_is_not);
  RUN_TEST(test_short_press_is_a_tap);
  RUN_TEST(test_long_press_or_drag_is_not_a_tap);
  return UNITY_END();
}
