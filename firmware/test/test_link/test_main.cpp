// Native tests for the link: anchoring the mod's times to the board clock,
// the silence timeout, parsing serial lines and demo mode.
// Run with `pio test -e native -f test_link`.
#include <unity.h>

#include <stdio.h>
#include <string.h>

#include "link/commands.h"
#include "link/desk.h"
#include "link/line_reader.h"
#include "link/ota.h"
#include "link/protocol.h"
#include "link/state.h"
#include "scene/face.h"
#include "scene/meter.h"

void setUp() {}
void tearDown() {}

static LinkUpdate updateOf(Mode mode, uint32_t sinceMs, uint32_t sinceAt, uint32_t deskMs, uint32_t deskAt,
                           int pct = 0) {
  LinkUpdate u;
  u.mode = mode;
  u.from = Mode::Idle;
  u.sinceMs = sinceMs;
  u.sinceAt = sinceAt;
  u.deskMs = deskMs;
  u.deskAt = deskAt;
  u.pct = pct;
  return u;
}

// ---- anchoring ----

void test_apply_anchors_from_boot() {
  // The board booted a second ago; the mode began five seconds ago.
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Working, 5000, 42, 9000, 41), 1000);
  TEST_ASSERT_EQUAL_UINT32(5000, 1000u - link.state().since);
  // The board had no desk on screen, so it drops in now (see below).
  TEST_ASSERT_EQUAL_UINT32(1000, link.state().deskSince);
  TEST_ASSERT_EQUAL_UINT32(42, link.state().seedSince);
  TEST_ASSERT_EQUAL_UINT32(41, link.state().seedDesk);
}

void test_apply_keeps_anchor_when_seed_same() {
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Working, 1000, 42, 1000, 41), 1000);
  const uint32_t since = link.state().since;
  const uint32_t deskSince = link.state().deskSince;
  // A refresh 500 ms later that arrived 200 ms late: same stretch, so no nudge.
  link.apply(updateOf(Mode::Working, 1700, 42, 1700, 41), 1500);
  TEST_ASSERT_EQUAL_UINT32(since, link.state().since);
  TEST_ASSERT_EQUAL_UINT32(deskSince, link.state().deskSince);
}

void test_apply_clamps_pct() {
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Working, 0, 1, 0, 1, 300), 10);
  TEST_ASSERT_EQUAL(100, link.state().pct);
  link.apply(updateOf(Mode::Working, 0, 1, 0, 1, -4), 20);
  TEST_ASSERT_EQUAL(0, link.state().pct);
}

void test_desk_absent_stays_absent() {
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Idle, 300, 5, 0, 0), 1000);
  TEST_ASSERT_EQUAL_UINT32(0, link.state().deskSince);
}

void test_from_is_what_the_board_showed() {
  // The board was idle; the mod says working began just now.
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Working, 0, 7, 0, 7), 100);
  TEST_ASSERT_EQUAL(Mode::Idle, link.state().from);
  link.apply(updateOf(Mode::Waiting, 0, 8, 100, 7), 200);
  TEST_ASSERT_EQUAL(Mode::Working, link.state().from);
}

void test_same_mode_reanchor_keeps_a_running_hop() {
  // Waiting, then working: he starts hopping from the peek spot to the stool.
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Waiting, 0, 7, 0, 7), 100);
  link.apply(updateOf(Mode::Working, 0, 8, 100, 7), 1000);
  TEST_ASSERT_EQUAL(Mode::Waiting, link.state().from);
  // Another session, also working, speaks mid-hop: the hop carries on.
  link.apply(updateOf(Mode::Working, 0, 9, 100, 7), 1000 + MOVE_MS / 2);
  TEST_ASSERT_EQUAL(Mode::Waiting, link.state().from);
  // Once he is on the stool, a re-anchor has nothing left to hop from.
  link.apply(updateOf(Mode::Working, 0, 10, 100, 7), 1000 + MOVE_MS * 4);
  TEST_ASSERT_EQUAL(Mode::Working, link.state().from);
}

// ---- silence ----

void test_silence_goes_idle_and_returns() {
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Working, 0, 3, 0, 3), 0);
  link.tick(SceneLink::SILENCE_MS - 1);
  TEST_ASSERT_EQUAL(Mode::Working, link.state().mode);
  TEST_ASSERT_FALSE(link.timedOut());

  link.tick(SceneLink::SILENCE_MS);
  TEST_ASSERT_EQUAL(Mode::Idle, link.state().mode);
  TEST_ASSERT_EQUAL_UINT32(0, link.state().deskSince);
  TEST_ASSERT_TRUE(link.timedOut());

  const uint32_t now = SceneLink::SILENCE_MS + 10;
  link.apply(updateOf(Mode::Working, 0, 3, 0, 7), now);
  TEST_ASSERT_EQUAL(Mode::Working, link.state().mode);
  TEST_ASSERT_EQUAL(Mode::Idle, link.state().from);
  TEST_ASSERT_EQUAL_UINT32(now, link.state().deskSince);
  TEST_ASSERT_EQUAL_UINT32(now, link.state().since);
  TEST_ASSERT_FALSE(link.timedOut());
}

void test_desk_drops_in_after_silence_with_real_numbers() {
  // The mod's deskMs is the time since the session's first turn: an hour.
  const uint32_t HOUR = 3600u * 1000u;
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Working, 0, 3, HOUR, 41), 0);
  link.tick(SceneLink::SILENCE_MS);
  TEST_ASSERT_EQUAL(Mode::Idle, link.state().mode);
  const uint32_t now = SceneLink::SILENCE_MS + 10;
  link.apply(updateOf(Mode::Working, 0, 4, HOUR + now, 41), now);
  // The board showed no desk, so it drops in, not pops in.
  TEST_ASSERT_TRUE(now - link.state().deskSince < DROP_MS);
  // Still the session's desk: the same prop as the band.
  TEST_ASSERT_EQUAL_UINT32(41, link.state().seedDesk);
}

void test_desk_drops_in_on_first_line_after_boot() {
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Waiting, 2000, 3, 3600000u, 41), 5000);
  TEST_ASSERT_EQUAL_UINT32(5000, link.state().deskSince);
}

void test_no_timeout_before_first_line() {
  SceneLink link;
  link.begin(0);
  link.tick(SceneLink::SILENCE_MS * 2);
  TEST_ASSERT_EQUAL(Mode::Idle, link.state().mode);
  TEST_ASSERT_EQUAL_UINT32(0, link.state().since);
}

// ---- parsing ----

void test_parse_state_line() {
  const LinkMessage m = parseLine(
      "{\"v\":1,\"mode\":\"working\",\"sinceMs\":1234,\"sinceAt\":1760800000000,\"from\":\"idle\","
      "\"deskMs\":56789,\"deskAt\":1760799944445,\"pct\":42,\"sid\":\"abc\"}");
  TEST_ASSERT_EQUAL(LineKind::State, m.kind);
  TEST_ASSERT_EQUAL(Mode::Working, m.update.mode);
  TEST_ASSERT_EQUAL_UINT32(1234, m.update.sinceMs);
  TEST_ASSERT_EQUAL_UINT32(4158375936u, m.update.sinceAt);  // 1760800000000 % 2^32
  TEST_ASSERT_EQUAL_UINT32(56789, m.update.deskMs);
  TEST_ASSERT_EQUAL_UINT32(4158320381u, m.update.deskAt);  // 1760799944445 % 2^32
  TEST_ASSERT_EQUAL(42, m.update.pct);
}

void test_parse_rejects() {
  const char* lines[] = {
      "I (123) boot: hello",
      "{\"v\":3,\"mode\":\"working\"}",
      "{\"v\":1,\"mode\":\"dancing\"}",
      "{\"v\":2,\"sid\":\"a\",\"agents\":1,\"kind\":\"dancing\"}",
      "{\"v\":2,\"sid\":\"a\",\"agents\":1}",
      "{\"v\":1,\"mode\":\"working\"",
      "{\"v\":1}",
      "",
  };
  for (const char* line : lines) TEST_ASSERT_EQUAL_MESSAGE(LineKind::Ignored, parseLine(line).kind, line);
}

void test_parse_missing_pct_defaults_to_zero() {
  const LinkMessage m = parseLine("{\"v\":1,\"mode\":\"waiting\",\"sinceMs\":5,\"sinceAt\":9}");
  TEST_ASSERT_EQUAL(LineKind::State, m.kind);
  TEST_ASSERT_EQUAL(0, m.update.pct);
  TEST_ASSERT_EQUAL_UINT32(0, m.update.deskAt);
}

void test_parse_commands() {
  TEST_ASSERT_EQUAL(LineKind::Demo, parseLine("demo").kind);
  TEST_ASSERT_EQUAL(LineKind::Demo, parseLine("demo\r").kind);
  TEST_ASSERT_EQUAL(LineKind::Info, parseLine("info").kind);
  const LinkMessage m = parseLine("mode waiting 75");
  TEST_ASSERT_EQUAL(LineKind::SetMode, m.kind);
  TEST_ASSERT_EQUAL(Mode::Waiting, m.update.mode);
  TEST_ASSERT_EQUAL(75, m.update.pct);
  TEST_ASSERT_EQUAL(LineKind::Ignored, parseLine("mode nope").kind);
  // Each mode command is a fresh stretch, so the variety reshuffles.
  TEST_ASSERT_NOT_EQUAL(parseLine("mode working").update.sinceAt, parseLine("mode working").update.sinceAt);
}

// ---- demo ----

// Ticks to `at` (board ms) and returns the state then.
static const SceneState& at(SceneLink& link, uint32_t t) {
  link.tick(t);
  return link.state();
}

void test_demo_steps() {
  SceneLink link;
  link.begin(0);
  link.startDemo(0);
  TEST_ASSERT_EQUAL(Mode::Idle, at(link, 1).mode);
  // The desk drops in, the meter fills in with sample numbers.
  uint32_t t = demoStepStart(1) + 1;
  TEST_ASSERT_EQUAL(Mode::Working, at(link, t).mode);
  TEST_ASSERT_TRUE(link.meter().has5);
  TEST_ASSERT_TRUE(link.meter().hasCost);
  TEST_ASSERT_EQUAL(95, at(link, demoStepStart(4) + 1).pct);
  TEST_ASSERT_EQUAL(Mode::Compacting, at(link, demoStepStart(5) + 1).mode);
  // Compacting freed context; then the turn is done: waiting, having worked.
  TEST_ASSERT_EQUAL(30, at(link, demoStepStart(6) + 1).pct);
  const SceneState& done = at(link, demoStepStart(7) + 1);
  TEST_ASSERT_EQUAL(Mode::Waiting, done.mode);
  TEST_ASSERT_EQUAL(Mode::Working, done.from);
  TEST_ASSERT_EQUAL(Ask::Permission, at(link, demoStepStart(8) + 1).ask);
  // The face: waiting long enough already.
  t = demoStepStart(9) + 1;
  const SceneState& face = at(link, t);
  TEST_ASSERT_EQUAL(Mode::Waiting, face.mode);
  TEST_ASSERT_EQUAL(Ask::None, face.ask);
  TEST_ASSERT_TRUE(t - face.since >= FACE_AFTER_MS);
  // Then back to idle, as at boot.
  TEST_ASSERT_EQUAL(Mode::Idle, at(link, demoStepStart(10) + 1).mode);
  TEST_ASSERT_FALSE(link.demoRunning());
  TEST_ASSERT_FALSE(link.timedOut());
}

void test_demo_clears_its_sample_numbers() {
  SceneLink link;
  link.begin(0);
  link.startDemo(0);
  link.tick(demoStepStart(1) + 1);
  TEST_ASSERT_TRUE(link.meter().has5);
  link.tick(demoStepStart(10) + 1);
  TEST_ASSERT_FALSE(link.demoRunning());
  TEST_ASSERT_FALSE(link.meter().has5);
  TEST_ASSERT_FALSE(link.meter().has7);
  TEST_ASSERT_FALSE(link.meter().hasCost);
  TEST_ASSERT_EQUAL_STRING("", link.meter().model);
  // Nor a made-up context reading: no panel at all on a board never told.
  TEST_ASSERT_FALSE(link.meter().hasPct);
}

void test_demo_keeps_real_meter_data() {
  SceneLink link;
  link.begin(0);
  LinkUpdate real = updateOf(Mode::Waiting, 0, 9, 0, 9, 30);
  real.has5 = real.hasR5 = true;
  real.u5 = 7;
  real.r5 = 100;
  link.apply(real, 10);
  link.startDemo(20);
  link.tick(demoStepStart(1) + 21);
  TEST_ASSERT_EQUAL_FLOAT(7, link.meter().u5);
}

void test_state_line_stops_demo() {
  SceneLink link;
  link.begin(0);
  link.startDemo(0);
  link.tick(8001);
  link.stopDemo();
  link.apply(updateOf(Mode::Waiting, 0, 99, 0, 99), 9000);
  link.tick(20000);
  TEST_ASSERT_EQUAL(Mode::Waiting, link.state().mode);
  TEST_ASSERT_FALSE(link.demoRunning());
  // Its made-up meter numbers went with it.
  TEST_ASSERT_FALSE(link.meter().has5);
}

// ---- line reader ----

// Feeds text; returns the last complete line, or "" if none.
static const char* feed(LineReader& r, const char* text) {
  const char* last = "";
  for (const char* p = text; *p; p++)
    if (r.push(*p)) last = r.line();
  return last;
}

void test_reader_reads_lines() {
  LineReader r;
  TEST_ASSERT_EQUAL_STRING("demo", feed(r, "demo\n"));
  TEST_ASSERT_EQUAL_STRING("{\"v\":1}", feed(r, "{\"v\":1}\n"));
}

void test_reader_recovers_from_a_cut_off_line() {
  // A line lost its tail (and its newline) in a full receive buffer; the
  // next line must still come through whole.
  LineReader r;
  TEST_ASSERT_EQUAL_STRING("", feed(r, "{\"v\":1,\"mode\":\"wor"));
  TEST_ASSERT_EQUAL_STRING("{\"v\":1,\"mode\":\"idle\"}", feed(r, "{\"v\":1,\"mode\":\"idle\"}\n"));
}

void test_reader_drops_an_overlong_line() {
  LineReader r;
  char big[LineReader::CAP + 50];
  for (size_t i = 0; i < sizeof big - 1; i++) big[i] = 'x';
  big[sizeof big - 1] = '\0';
  TEST_ASSERT_EQUAL_STRING("", feed(r, big));
  TEST_ASSERT_EQUAL_STRING("", feed(r, "\n"));
  TEST_ASSERT_EQUAL_STRING("info", feed(r, "info\n"));
}

// ---- meter data ----

void test_parse_meter_fields() {
  const LinkMessage m = parseLine(
      "{\"v\":1,\"mode\":\"waiting\",\"sinceMs\":5,\"sinceAt\":9,\"pct\":42,\"ask\":\"permission\","
      "\"u5\":23.5,\"r5\":3600,\"u7\":41,\"r7\":86400,\"cost\":1.23,\"model\":\"Opus 5.5\",\"tod\":41000}");
  TEST_ASSERT_EQUAL(LineKind::State, m.kind);
  TEST_ASSERT_EQUAL(Ask::Permission, m.update.ask);
  TEST_ASSERT_TRUE(m.update.has5);
  TEST_ASSERT_EQUAL_FLOAT(23.5f, m.update.u5);
  TEST_ASSERT_TRUE(m.update.hasR5);
  TEST_ASSERT_EQUAL_UINT32(3600, m.update.r5);
  TEST_ASSERT_TRUE(m.update.has7);
  TEST_ASSERT_EQUAL_UINT32(86400, m.update.r7);
  TEST_ASSERT_TRUE(m.update.hasCost);
  TEST_ASSERT_EQUAL_FLOAT(1.23f, m.update.cost);
  TEST_ASSERT_EQUAL_STRING("Opus 5.5", m.update.model);
  TEST_ASSERT_TRUE(m.update.hasTod);
  TEST_ASSERT_EQUAL_UINT32(41000, m.update.tod);
}

void test_parse_question_and_missing_meter_fields() {
  const LinkMessage m = parseLine("{\"v\":1,\"mode\":\"waiting\",\"sinceMs\":5,\"sinceAt\":9,\"ask\":\"question\"}");
  TEST_ASSERT_EQUAL(Ask::Question, m.update.ask);
  TEST_ASSERT_FALSE(m.update.has5);
  TEST_ASSERT_FALSE(m.update.has7);
  TEST_ASSERT_FALSE(m.update.hasCost);
  TEST_ASSERT_FALSE(m.update.hasTod);
  TEST_ASSERT_EQUAL_STRING("", m.update.model);
  // An over-long model name is cut, never overflows.
  const LinkMessage longName = parseLine(
      "{\"v\":1,\"mode\":\"idle\",\"model\":\"a-very-very-long-model-name-indeed\"}");
  TEST_ASSERT_TRUE(strlen(longName.update.model) < sizeof(longName.update.model));
}

void test_apply_meter_anchors_resets_and_ask() {
  SceneLink link;
  link.begin(0);
  LinkUpdate u = updateOf(Mode::Waiting, 0, 9, 0, 9, 42);
  u.ask = Ask::Permission;
  u.has5 = u.hasR5 = true;
  u.u5 = 23.5f;
  u.r5 = 3600;
  u.hasTod = true;
  u.tod = 41000;
  link.apply(u, 1000);
  TEST_ASSERT_EQUAL(Ask::Permission, link.state().ask);
  TEST_ASSERT_TRUE(link.meter().has5);
  TEST_ASSERT_EQUAL_UINT32(3601000, link.meter().reset5At);
  TEST_ASSERT_EQUAL(41000 / 60, meterTodMin(link.meter(), 1000));
  // An hour on, the clock moved an hour.
  TEST_ASSERT_EQUAL((41000 + 3600) / 60, meterTodMin(link.meter(), 3601000));
  // A later line without usage keeps what was known.
  link.apply(updateOf(Mode::Working, 0, 10, 0, 9, 50), 2000);
  TEST_ASSERT_TRUE(link.meter().has5);
  TEST_ASSERT_EQUAL(Ask::None, link.state().ask);
}

void test_context_change_tweens() {
  SceneLink link;
  link.begin(0);
  link.apply(updateOf(Mode::Working, 0, 9, 0, 9, 40), 1000);
  link.apply(updateOf(Mode::Working, 0, 9, 0, 9, 60), 5000);
  TEST_ASSERT_EQUAL(60, link.meter().pct);
  TEST_ASSERT_EQUAL(40, link.meter().prevPct);
  TEST_ASSERT_EQUAL_UINT32(5000, link.meter().pctAt);
  const float mid = meterShownPct(link.meter(), 5000 + METER_TWEEN_MS / 2);
  TEST_ASSERT_TRUE(mid > 40 && mid < 60);
  TEST_ASSERT_EQUAL_FLOAT(60, meterShownPct(link.meter(), 5000 + METER_TWEEN_MS));
}

void test_pending_ask_survives_the_silence() {
  // Claude blocked on a permission prompt sends nothing; the board must keep
  // asking for you, not go idle after 20 minutes.
  SceneLink link;
  link.begin(0);
  LinkUpdate u = updateOf(Mode::Waiting, 0, 9, 0, 9, 30);
  u.ask = Ask::Permission;
  link.apply(u, 0);
  link.tick(SceneLink::SILENCE_MS * 3);
  TEST_ASSERT_EQUAL(Mode::Waiting, link.state().mode);
  TEST_ASSERT_EQUAL(Ask::Permission, link.state().ask);
  // A day on, it gives up.
  link.tick(24u * 3600u * 1000u);
  TEST_ASSERT_EQUAL(Mode::Idle, link.state().mode);
}

// ---- several Claude Code threads: a desk of up to three ----

static LinkUpdate fromThread(const char* sid, Mode mode, uint32_t sinceAt, int pct, Ask ask = Ask::None,
                             const char* name = "") {
  LinkUpdate u = updateOf(mode, 1000, sinceAt, 5000, 77, pct);
  snprintf(u.sid, sizeof u.sid, "%s", sid);
  snprintf(u.name, sizeof u.name, "%s", name);
  u.ask = ask;
  return u;
}

void test_one_thread_is_one_clawd() {
  Desk desk;
  desk.begin(0);
  TEST_ASSERT_EQUAL(1, desk.count());
  desk.apply(fromThread("A", Mode::Working, 111, 75, Ask::None, "AIdeskCompanion"), 1000);
  TEST_ASSERT_EQUAL(1, desk.count());
  TEST_ASSERT_EQUAL(75, desk.thread(0).state().pct);
  TEST_ASSERT_EQUAL_STRING("AIdeskCompanion", desk.name(0));
}

void test_each_thread_gets_its_own_clawd() {
  Desk desk;
  desk.begin(0);
  desk.apply(fromThread("A", Mode::Working, 111, 75), 1000);
  desk.apply(fromThread("B", Mode::Working, 222, 17), 2000);
  desk.apply(fromThread("A", Mode::Working, 111, 76), 3000);
  TEST_ASSERT_EQUAL(2, desk.count());
  // In the order they arrived, each with its own context and stretch.
  TEST_ASSERT_EQUAL(76, desk.thread(0).state().pct);
  TEST_ASSERT_EQUAL_UINT32(111, desk.thread(0).state().seedSince);
  TEST_ASSERT_EQUAL(17, desk.thread(1).state().pct);
  TEST_ASSERT_EQUAL_UINT32(222, desk.thread(1).state().seedSince);
}

void test_a_fourth_thread_waits_for_a_quiet_one() {
  Desk desk;
  desk.begin(0);
  desk.apply(fromThread("A", Mode::Working, 1, 10), 1000);
  desk.apply(fromThread("B", Mode::Working, 2, 20), 1000);
  desk.apply(fromThread("C", Mode::Working, 3, 30), 1000);
  desk.apply(fromThread("D", Mode::Working, 4, 40), 30000);
  TEST_ASSERT_EQUAL(3, desk.count());
  // B and C keep talking; A has been quiet a minute: D takes A's place.
  desk.apply(fromThread("B", Mode::Working, 2, 21), 60000);
  desk.apply(fromThread("C", Mode::Working, 3, 31), 60000);
  desk.apply(fromThread("D", Mode::Working, 4, 41), 62000);
  TEST_ASSERT_EQUAL(3, desk.count());
  int pcts = 0;
  for (int i = 0; i < 3; i++) pcts += desk.thread(i).state().pct;
  TEST_ASSERT_EQUAL(21 + 31 + 41, pcts);
}

void test_a_quiet_thread_leaves_the_desk() {
  Desk desk;
  desk.begin(0);
  desk.apply(fromThread("A", Mode::Waiting, 1, 10), 1000);
  desk.apply(fromThread("B", Mode::Working, 2, 20), 1000);
  desk.tick(1000 + Desk::LEAVE_MS - 1000);
  TEST_ASSERT_EQUAL(2, desk.count());
  desk.apply(fromThread("B", Mode::Working, 2, 21), 1000 + Desk::LEAVE_MS - 500);
  desk.tick(1000 + Desk::LEAVE_MS + 1);
  TEST_ASSERT_EQUAL(1, desk.count());
  TEST_ASSERT_EQUAL(21, desk.thread(0).state().pct);
  // The last one never leaves.
  desk.tick(1000 + 10 * Desk::LEAVE_MS);
  TEST_ASSERT_EQUAL(1, desk.count());
}

void test_the_face_follows_the_thread_that_needs_you() {
  Desk desk;
  desk.begin(0);
  desk.apply(fromThread("A", Mode::Waiting, 1, 10), 1000);
  desk.apply(fromThread("B", Mode::Waiting, 2, 20, Ask::Question), 2000);
  desk.apply(fromThread("C", Mode::Waiting, 3, 30), 3000);
  TEST_ASSERT_EQUAL(1, desk.primary());
  // No one asking: the one that changed last.
  Desk quiet;
  quiet.begin(0);
  quiet.apply(fromThread("A", Mode::Waiting, 1, 10), 5000);
  quiet.apply(fromThread("B", Mode::Waiting, 2, 20), 1000);
  TEST_ASSERT_EQUAL(0, quiet.primary());
}

void test_the_demo_plays_alone() {
  Desk desk;
  desk.begin(0);
  desk.apply(fromThread("A", Mode::Working, 1, 10), 1000);
  desk.apply(fromThread("B", Mode::Working, 2, 20), 1000);
  desk.startDemo(2000);
  TEST_ASSERT_TRUE(desk.demoRunning());
  TEST_ASSERT_EQUAL(1, desk.count());
  // A state line stops it; the threads are back.
  desk.apply(fromThread("A", Mode::Working, 1, 11), 3000);
  TEST_ASSERT_FALSE(desk.demoRunning());
  TEST_ASSERT_EQUAL(2, desk.count());
}

void test_parse_history_command() { TEST_ASSERT_EQUAL(LineKind::History, parseLine("history").kind); }
void test_parse_restart_command() { TEST_ASSERT_EQUAL(LineKind::Restart, parseLine("restart").kind); }

void test_parse_reads_the_thread_and_its_name() {
  const LinkMessage msg = parseLine(
      "{\"v\":1,\"mode\":\"working\",\"sinceMs\":0,\"sinceAt\":5,\"from\":\"idle\",\"deskMs\":0,"
      "\"deskAt\":5,\"pct\":30,\"name\":\"AIdeskCompanion\",\"sid\":\"ab0fa4da-a8c1-497c-881e-9c075e4d06c6\"}");
  TEST_ASSERT_EQUAL_STRING("ab0fa4da-a8c1-497c-881e-9c075e4d06c6", msg.update.sid);
  TEST_ASSERT_EQUAL_STRING("AIdeskCompanion", msg.update.name);
}

// ---- Pixelings (protocol v2) ----

static const char* AGENT_LINE =
    "{\"v\":2,\"sid\":\"grokbot-28eafa4d-7e7a-430b-904f-d5b9f5822510\",\"kind\":\"ask\",\"ask\":\"question\","
    "\"sinceMs\":1500,\"sinceAt\":1760800000000,\"pct\":42,\"title\":\"Fix the login\",\"folder\":\"web\","
    "\"body\":\"5f9bf5\",\"species\":\"clawd\",\"place\":1,\"agents\":3,\"asking\":2}";

void test_parse_reads_an_agent_from_pixelings() {
  const LinkMessage m = parseLine(AGENT_LINE);
  TEST_ASSERT_EQUAL(LineKind::State, m.kind);
  TEST_ASSERT_TRUE(m.update.alone);
  TEST_ASSERT_EQUAL(Mode::Waiting, m.update.mode);
  TEST_ASSERT_EQUAL(Ask::Question, m.update.ask);
  TEST_ASSERT_EQUAL_UINT32(1500, m.update.sinceMs);
  TEST_ASSERT_EQUAL_UINT32(4158375936u, m.update.sinceAt);
  TEST_ASSERT_EQUAL(42, m.update.pct);
  TEST_ASSERT_EQUAL_STRING("grokbot-28eafa4d-7e7a-430b-904f-d5b9f5822510", m.update.sid);
  TEST_ASSERT_EQUAL_STRING("Fix the login", m.update.name);
  TEST_ASSERT_TRUE(m.update.hasBody);
  TEST_ASSERT_EQUAL_UINT8(0x5f, m.update.body.r);
  TEST_ASSERT_EQUAL_UINT8(0x9b, m.update.body.g);
  TEST_ASSERT_EQUAL_UINT8(0xf5, m.update.body.b);
  TEST_ASSERT_EQUAL(1, m.update.place);
  TEST_ASSERT_EQUAL(3, m.update.agents);
  TEST_ASSERT_EQUAL(2, m.update.asking);
  // His own desk, the same one every time.
  TEST_ASSERT_NOT_EQUAL(0, m.update.deskAt);
  TEST_ASSERT_EQUAL_UINT32(m.update.deskAt, parseLine(AGENT_LINE).update.deskAt);
}

void test_every_agent_kind_has_a_mode() {
  struct Case {
    const char* kind;
    Mode mode;
    Ask ask;
  };
  const Case cases[] = {
      {"working", Mode::Working, Ask::None},      {"ask", Mode::Waiting, Ask::Permission},
      {"done", Mode::Waiting, Ask::None},         {"waiting", Mode::Waiting, Ask::None},
      {"compacting", Mode::Compacting, Ask::None}, {"idle", Mode::Idle, Ask::None},
  };
  for (const Case& c : cases) {
    Mode mode;
    Ask ask;
    TEST_ASSERT_TRUE_MESSAGE(modeFromKind(c.kind, &mode, &ask), c.kind);
    TEST_ASSERT_EQUAL_MESSAGE(c.mode, mode, c.kind);
    TEST_ASSERT_EQUAL_MESSAGE(c.ask, ask, c.kind);
  }
  Mode mode;
  Ask ask;
  TEST_ASSERT_FALSE(modeFromKind("dancing", &mode, &ask));
}

void test_an_idle_agent_has_no_desk_and_the_folder_names_him_without_a_title() {
  const LinkMessage m =
      parseLine("{\"v\":2,\"sid\":\"s1\",\"kind\":\"idle\",\"sinceMs\":0,\"sinceAt\":7,\"folder\":\"web\",\"agents\":1}");
  TEST_ASSERT_EQUAL(Mode::Idle, m.update.mode);
  TEST_ASSERT_EQUAL_UINT32(0, m.update.deskAt);
  TEST_ASSERT_EQUAL_STRING("web", m.update.name);
  TEST_ASSERT_FALSE(m.update.hasBody);
}

void test_no_agents_is_clawd_alone_and_idle() {
  Desk desk;
  desk.begin(0);
  desk.apply(parseLine(AGENT_LINE).update, 1000);
  const LinkMessage m = parseLine("{\"v\":2,\"agents\":0}");
  TEST_ASSERT_EQUAL(LineKind::State, m.kind);
  desk.apply(m.update, 2000);
  TEST_ASSERT_EQUAL(1, desk.count());
  TEST_ASSERT_EQUAL(Mode::Idle, desk.thread(0).state().mode);
  TEST_ASSERT_EQUAL_STRING("", desk.sid());
  TEST_ASSERT_EQUAL_STRING("", desk.name(0));
  char out[128];
  TEST_ASSERT_FALSE(tapLine(desk, TapAsk::Open, out, sizeof out));
}

static LinkUpdate agent(const char* sid, Mode mode, uint32_t sinceAt) {
  LinkUpdate u = updateOf(mode, 0, sinceAt, 0, 9);
  u.alone = true;
  u.agents = 2;
  snprintf(u.sid, sizeof u.sid, "%s", sid);
  return u;
}

void test_the_agent_from_pixelings_is_alone_at_the_desk() {
  Desk desk;
  desk.begin(0);
  // Two threads of the old mod at the desk; then Pixelings' one.
  desk.apply(fromThread("A", Mode::Working, 1, 10), 1000);
  desk.apply(fromThread("B", Mode::Working, 2, 20), 1000);
  TEST_ASSERT_EQUAL(2, desk.count());
  desk.apply(agent("P", Mode::Working, 5), 2000);
  TEST_ASSERT_EQUAL(1, desk.count());
  TEST_ASSERT_EQUAL_STRING("P", desk.sid());
  TEST_ASSERT_EQUAL(2, desk.agents());
  // Another agent shown instead: still one at the desk.
  desk.apply(agent("Q", Mode::Waiting, 6), 3000);
  TEST_ASSERT_EQUAL(1, desk.count());
  TEST_ASSERT_EQUAL_STRING("Q", desk.sid());
  TEST_ASSERT_EQUAL(Mode::Waiting, desk.thread(0).state().mode);
}

void test_the_same_agent_again_keeps_his_clock() {
  Desk desk;
  desk.begin(0);
  desk.apply(agent("P", Mode::Working, 5), 1000);
  const uint32_t since = desk.thread(0).state().since;
  const uint32_t deskSince = desk.thread(0).state().deskSince;
  LinkUpdate again = agent("P", Mode::Working, 5);
  again.sinceMs = 1200;
  desk.apply(again, 2000);
  TEST_ASSERT_EQUAL_UINT32(since, desk.thread(0).state().since);
  TEST_ASSERT_EQUAL_UINT32(deskSince, desk.thread(0).state().deskSince);
}

void test_his_look_colours_him() {
  Desk desk;
  desk.begin(0);
  LinkUpdate u = agent("P", Mode::Working, 5);
  u.hasBody = true;
  u.body = Rgb{95, 155, 245};
  desk.apply(u, 1000);
  TEST_ASSERT_EQUAL_UINT8(95, desk.thread(0).state().body.r);
  TEST_ASSERT_EQUAL_UINT8(245, desk.thread(0).state().body.b);
}

void test_a_tap_line_names_the_agent_shown() {
  Desk desk;
  desk.begin(0);
  desk.apply(agent("P", Mode::Working, 5), 1000);
  char out[128];
  TEST_ASSERT_TRUE(tapLine(desk, TapAsk::Open, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("{\"v\":2,\"tap\":\"open\",\"sid\":\"P\"}", out);
  TEST_ASSERT_TRUE(tapLine(desk, TapAsk::Next, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("{\"v\":2,\"tap\":\"next\",\"sid\":\"P\"}", out);
}

void test_a_line_with_a_title_inside_reads_whole() {
  // The reader starts over at a "{" inside a line: Pixelings never sends
  // one (its line has no nested objects, and titles lose their braces).
  LineReader reader;
  const char* line = AGENT_LINE;
  bool done = false;
  for (const char* c = line; *c; c++) done = reader.push(*c);
  TEST_ASSERT_FALSE(done);
  TEST_ASSERT_TRUE(reader.push('\n'));
  TEST_ASSERT_EQUAL_STRING(line, reader.line());
}

void test_fill_names_the_one_clawd_and_his_place() {
  Desk desk;
  desk.begin(0);
  LinkUpdate u = agent("P", Mode::Working, 5);
  snprintf(u.name, sizeof u.name, "%s", "Fix the login");
  u.place = 1;
  u.asking = 1;
  desk.apply(u, 1000);
  ScreenInput in;
  desk.fill(in);
  TEST_ASSERT_EQUAL_STRING("Fix the login", in.title);
  TEST_ASSERT_EQUAL(2, in.agents);
  TEST_ASSERT_EQUAL(1, in.place);
  TEST_ASSERT_EQUAL(1, in.asking);
}

// ---- commands, from either link ----

static char replyBuf[512];
static int replies = 0;
static void capture(const char* s) {
  strncpy(replyBuf, s, sizeof replyBuf - 1);
  replies++;
}

void test_info_replies_on_the_link_it_came_from() {
  Desk link;
  link.begin(0);
  replies = 0;
  InfoExtra x;
  x.fps = 42;
  x.act = "wink";
  x.stalls = 3;
  x.worstMs = 812;
  x.worstPhase = "links";
  linkHandleLine(link, "info", 1000, x, capture);
  TEST_ASSERT_EQUAL(1, replies);
  TEST_ASSERT_EQUAL_STRING_LEN("{\"fw\":", replyBuf, 6);
  TEST_ASSERT_NOT_NULL(strstr(replyBuf, "\"fps\":42"));
  TEST_ASSERT_NOT_NULL(strstr(replyBuf, "\"act\":\"wink\""));
  // Stalls of the main loop: how many, and the worst with its phase.
  TEST_ASSERT_NOT_NULL(strstr(replyBuf, "\"stalls\":3"));
  TEST_ASSERT_NOT_NULL(strstr(replyBuf, "\"worst\":\"links 812ms\""));
}

void test_state_line_from_any_link_applies() {
  Desk link;
  link.begin(0);
  replies = 0;
  linkHandleLine(link,
                 "{\"v\":1,\"mode\":\"working\",\"sinceMs\":0,\"sinceAt\":5,\"from\":\"idle\",\"deskMs\":0,"
                 "\"deskAt\":5,\"pct\":30,\"sid\":\"s\"}",
                 1000, InfoExtra(), capture);
  TEST_ASSERT_EQUAL(Mode::Working, link.thread(0).state().mode);
  TEST_ASSERT_EQUAL(0, replies);
}

// ---- firmware updates over Bluetooth ----

static const char* const MD5 = "0123456789abcdef0123456789ABCDEF";
static const char* const SIG = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";

void test_update_begin_reads_size_md5_and_signature() {
  char line[256];
  snprintf(line, sizeof line, "begin 991808 %s %s", MD5, SIG);
  UpdateBegin b;
  TEST_ASSERT_TRUE(parseUpdateBegin(line, &b));
  TEST_ASSERT_EQUAL_UINT32(991808, b.size);
  TEST_ASSERT_EQUAL_STRING("0123456789abcdef0123456789abcdef", b.md5);
  TEST_ASSERT_EQUAL_HEX8(0x00, b.signature[0]);
  TEST_ASSERT_EQUAL_HEX8(0x11, b.signature[1]);
  TEST_ASSERT_EQUAL_HEX8(0xff, b.signature[63]);
}

void test_update_begin_rejects_bad_lines() {
  char line[256];
  UpdateBegin b;
  // No signature: an unsigned update is refused.
  snprintf(line, sizeof line, "begin 991808 %s", MD5);
  TEST_ASSERT_FALSE(parseUpdateBegin(line, &b));
  // A short signature.
  snprintf(line, sizeof line, "begin 991808 %s %.126s", MD5, SIG);
  TEST_ASSERT_FALSE(parseUpdateBegin(line, &b));
  snprintf(line, sizeof line, "begin 0 %s %s", MD5, SIG);
  TEST_ASSERT_FALSE(parseUpdateBegin(line, &b));
  snprintf(line, sizeof line, "begin 12 0123456789abcdef0123456789abcdeZ %s", SIG);
  TEST_ASSERT_FALSE(parseUpdateBegin(line, &b));
  snprintf(line, sizeof line, "start 12 %s %s", MD5, SIG);
  TEST_ASSERT_FALSE(parseUpdateBegin(line, &b));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_pending_ask_survives_the_silence);
  RUN_TEST(test_parse_meter_fields);
  RUN_TEST(test_parse_question_and_missing_meter_fields);
  RUN_TEST(test_apply_meter_anchors_resets_and_ask);
  RUN_TEST(test_context_change_tweens);
  RUN_TEST(test_reader_reads_lines);
  RUN_TEST(test_reader_recovers_from_a_cut_off_line);
  RUN_TEST(test_reader_drops_an_overlong_line);
  RUN_TEST(test_parse_state_line);
  RUN_TEST(test_parse_rejects);
  RUN_TEST(test_parse_missing_pct_defaults_to_zero);
  RUN_TEST(test_parse_commands);
  RUN_TEST(test_demo_steps);
  RUN_TEST(test_demo_keeps_real_meter_data);
  RUN_TEST(test_demo_clears_its_sample_numbers);
  RUN_TEST(test_state_line_stops_demo);
  RUN_TEST(test_apply_anchors_from_boot);
  RUN_TEST(test_apply_keeps_anchor_when_seed_same);
  RUN_TEST(test_apply_clamps_pct);
  RUN_TEST(test_desk_absent_stays_absent);
  RUN_TEST(test_from_is_what_the_board_showed);
  RUN_TEST(test_same_mode_reanchor_keeps_a_running_hop);
  RUN_TEST(test_silence_goes_idle_and_returns);
  RUN_TEST(test_desk_drops_in_after_silence_with_real_numbers);
  RUN_TEST(test_desk_drops_in_on_first_line_after_boot);
  RUN_TEST(test_no_timeout_before_first_line);
  RUN_TEST(test_one_thread_is_one_clawd);
  RUN_TEST(test_each_thread_gets_its_own_clawd);
  RUN_TEST(test_a_fourth_thread_waits_for_a_quiet_one);
  RUN_TEST(test_a_quiet_thread_leaves_the_desk);
  RUN_TEST(test_the_face_follows_the_thread_that_needs_you);
  RUN_TEST(test_the_demo_plays_alone);
  RUN_TEST(test_parse_reads_the_thread_and_its_name);
  RUN_TEST(test_parse_reads_an_agent_from_pixelings);
  RUN_TEST(test_every_agent_kind_has_a_mode);
  RUN_TEST(test_an_idle_agent_has_no_desk_and_the_folder_names_him_without_a_title);
  RUN_TEST(test_no_agents_is_clawd_alone_and_idle);
  RUN_TEST(test_the_agent_from_pixelings_is_alone_at_the_desk);
  RUN_TEST(test_the_same_agent_again_keeps_his_clock);
  RUN_TEST(test_his_look_colours_him);
  RUN_TEST(test_a_tap_line_names_the_agent_shown);
  RUN_TEST(test_a_line_with_a_title_inside_reads_whole);
  RUN_TEST(test_fill_names_the_one_clawd_and_his_place);
  RUN_TEST(test_parse_history_command);
  RUN_TEST(test_parse_restart_command);
  RUN_TEST(test_info_replies_on_the_link_it_came_from);
  RUN_TEST(test_state_line_from_any_link_applies);
  RUN_TEST(test_update_begin_reads_size_md5_and_signature);
  RUN_TEST(test_update_begin_rejects_bad_lines);
  return UNITY_END();
}
