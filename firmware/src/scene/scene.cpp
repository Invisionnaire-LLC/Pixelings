// The scenes: clawd.ts's clawdSvg(), idleScene() and deskScene().
#include "scene.h"

#include <math.h>

#include "clawd.h"
#include "events.h"
#include "effects.h"
#include "furniture.h"
#include "pen.h"
#include "senses.h"

int heat(int pct) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct >= 90 ? 4 : pct >= 80 ? 3 : pct >= 70 ? 2 : pct >= 60 ? 1 : 0;
}

const Spot& spotOf(Mode mode, bool station) {
  switch (mode) {
    case Mode::Working: return SPOT_TYPING;
    case Mode::Waiting: return SPOT_PEEK;
    case Mode::Compacting: return station ? SPOT_STATION_SPRAY : SPOT_SPRAY;
    case Mode::Idle:
    default: return SPOT_IDLE;
  }
}

// Clawd at his spot.
static Pen place(const Pen& pen, const Spot& spot) { return pen.at(spot.x, -spot.top * U); }

// Before the first turn: his idle routine, then drowsy, then asleep sitting
// on the floor.
// How he reacts to the board's senses: a hop when tapped, stars circling his
// hat when shaken. Returns where to draw him.
static constexpr uint32_t TAP_HOP_MS = 600;
static constexpr uint32_t SHAKE_STARS_MS = 2500;

static Pen reacting(const Pen& at, const Senses* senses, uint32_t now) {
  if (senses == nullptr) return at;
  Vec off{0, 0};
  if (senses->tapped && now - senses->tapAt < TAP_HOP_MS) {
    static const float keys[] = {0, 0.35f, 0.7f, 1};
    static const Vec hop[] = {{0, 0}, {0, -9}, {0, 0}, {0, 0}};
    off = keyedVec(oncePos(now - senses->tapAt, TAP_HOP_MS), keys, hop, 4);
  }
  if (senses->shaken && now - senses->shakeAt < SHAKE_STARS_MS) off.x += loopPhase(now, 160) < 0.5f ? -1 : 1;
  return at.at(off);
}

static void senseExtras(const Pen& at, const Senses* senses, uint32_t now) {
  if (senses == nullptr) return;
  if (senses->tapped && now - senses->tapAt < TAP_HOP_MS + 400) {
    const float q = oncePos(now - senses->tapAt, TAP_HOP_MS + 400);
    static const char* const HEART[] = {"X.X", "XXX", ".X."};
    static const Rgb RED[] = {{215, 50, 80}};
    const Palette pal{"X", RED, 1};
    at.faded(1 - q).sprite(HEART, 3, pal, 14, -18 - 10 * q, 1);
  }
  if (senses->shaken && now - senses->shakeAt < SHAKE_STARS_MS) {
    for (int i = 0; i < 3; i++) {
      const float a = now / 180.0f + i * 2.094f;
      at.rect(15 + cosf(a) * 12, -16 + sinf(a) * 3, 2, 2, Rgb{255, 230, 90});
    }
  }
}

static void idleScene(const Pen& pen, uint32_t ago, uint32_t now, const Senses* senses) {
  const Pen at = reacting(place(pen, SPOT_IDLE), senses, now);
  switch (dozeStage(ago)) {
    case Doze::Awake: idling(at, now); break;
    case Doze::Drowsy: drowsy(at, now); break;
    case Doze::Asleep: sleeping(at.at(0, 2 * U), now); break;
  }
  senseExtras(at, senses, now);
}

// From the first turn on: the desk, the laptop, Clawd at one of his spots and
// whatever the heat has set burning.
static void deskScene(const Pen& pen, const SceneState& s, uint32_t ago, uint32_t now, const Senses* senses,
                      bool station) {
  const int level = heat(s.pct);
  // The random picks, in clawd.ts's order: the pose's, then the code's.
  Random rand(s.seedSince);
  int glanceAt = 0, ideaAt = 0;
  Gesture gesture = Gesture::Wave;
  if (s.mode == Mode::Working) {
    glanceAt = 3 + (int)(rand.next() * 10);
    ideaAt = 16 + (int)(rand.next() * 10);
  } else if (s.mode == Mode::Waiting) {
    static const Gesture gestures[] = {Gesture::Wave, Gesture::Question, Gesture::Dots};
    gesture = pick(rand, gestures, 3);
    // A turn just finished: he waves. Something waits on you: the alert.
    if (celebrating(s, now)) gesture = Gesture::Wave;
    if (s.ask != Ask::None) gesture = Gesture::Alert;
  }
  const DeskEventNow event = deskEventAt(s, now);

  const uint32_t deskAgo = now - s.deskSince;
  const Spot& spot = spotOf(s.mode, station);
  const uint32_t delay = s.from == Mode::Idle ? DROP_MS : 0;
  const Pen at = reacting(place(pen, spot).at(moveFrom(spotOf(s.from, station), spot, ago, delay)), senses, now);

  // Where Clawd is drawn from `at`, for the context bar over his hat.
  Vec clawdOff{0, 0};
  switch (s.mode) {
    case Mode::Working:
      typing(at, now, level, glanceAt, ideaAt, event.kind == DeskEvent::Stretch,
             event.kind == DeskEvent::Bug && event.t < event.dur * 6 / 10);
      break;
    // Drawn after the desk, below: he stands at its end, in front of it.
    case Mode::Compacting: break;
    case Mode::Waiting:
    default:
      switch (dozeStage(ago)) {
        case Doze::Awake: peeking(at, now, level, gesture, ago >= delay + MOVE_MS); break;
        case Doze::Drowsy: drowsy(at, now); break;
        case Doze::Asleep: {
          // He shuffles back behind the laptop and nods off on it.
          const float p = oncePos(ago - SLEEP_MS, MOVE_MS);
          const Vec stool{(SPOT_TYPING.x - SPOT_PEEK.x) * p, (float)(SPOT_PEEK.top - SPOT_TYPING.top) * U * p};
          clawdOff = stool;
          sleeping(at.at(stool), now);
          break;
        }
      }
      break;
  }

  // The desk drops in when it first appears.
  static const float dropKeys[] = {0, 0.6f, 0.8f, 1};
  static const Vec drop[] = {{0, -60}, {0, 0}, {0, -4}, {0, 0}};
  const Pen furniture = pen.at(keyedVec(oncePos(deskAgo, DROP_MS), dropKeys, drop, 4));
  if (!station) desk(furniture);
  laptop(furniture, now);
  prop(furniture, s.seedDesk ? s.seedDesk : s.seedSince, now);
  fire(furniture, level, now, s.mode == Mode::Compacting, ago, station);

  // Picked even when not shown, so the order of picks matches clawd.ts.
  if (s.mode == Mode::Working) {
    // Code only flies once he has hopped onto the stool.
    const int64_t arrives = (int64_t)delay + MOVE_MS - (int64_t)ago;
    if (arrives <= 0) code(pen, now, rand);
  }
  if (s.mode == Mode::Compacting) {
    spraying(at, now);
    spray(pen, now, spot.x);
    foam(pen, ago);
  }
  drawDeskEvent(pen, event, s, now);
  if (celebrating(s, now)) drawCelebration(pen, ago, now);
  senseExtras(at, senses, now);
  contextBar(at.at(clawdOff), s.pct, now);
}

float cameraX(const SceneState& state, uint32_t now, bool station) {
  if (station) return 0;
  const float p = oncePos(now - state.since, MOVE_MS);
  const float eased = p * p * (3 - 2 * p);
  if (state.mode == Mode::Compacting) return CAMERA_SPRAY_X * eased;
  if (state.from == Mode::Compacting) return CAMERA_SPRAY_X * (1 - eased);
  return 0;
}

void drawScene(Canvas& canvas, const SceneState& state, uint32_t now, const Senses* senses, bool station) {
  setClawdBody(state.body);
  const Pen pen{canvas, cameraX(state, now, station), 0};
  const uint32_t ago = now - state.since;
  if (state.mode == Mode::Idle) {
    idleScene(pen, ago, now, senses);
  } else {
    SceneState s = state;
    if (s.deskSince == 0) s.deskSince = s.since;
    deskScene(pen, s, ago, now, senses, station);
  }
}
