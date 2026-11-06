// Clawd's face: when nothing has happened for a while the screen becomes his
// orange body up close, just his eyes (and a mouth when he needs one),
// alive and pulling faces.
//
// Three layers, all pure functions of time so every frame is reproducible:
//
// - FaceParams: what the face looks like right now (eye shapes, gaze, lids,
//   mouth, extras such as tears or sunglasses). drawFaceParams() draws it in
//   device pixels on a 12 px grid, the 4x scene's sprite pixel.
// - Acts: short performances (a sneeze, heart eyes, chasing a fly) that set
//   FaceParams over their duration; the life layer (blinks, glances,
//   breathing) plays on top unless an act owns the eyes.
// - The director: which act plays when. Calm look-around between acts,
//   with quirks (a smirk, a raised brow) coming and going in it; acts
//   drawn by mood from a shuffled bag so none repeats within eight;
//   interrupts for a boop, a shake, a pending question and sleep.
#pragma once

#include <stdint.h>

#include "canvas.h"
#include "scene.h"
#include "senses.h"

// ---- Timing ----

// After this long with Claude not working, the face comes up.
constexpr uint32_t FACE_AFTER_MS = 30000;
// How long it takes to slide up from the bottom.
constexpr uint32_t FACE_RISE_MS = 500;
// One beat of the director: calm look-around, then an act at its end.
constexpr uint32_t FACE_BEAT_MS = 9000;
// Acts drawn per shuffled bag: none repeats within this many.
constexpr int FACE_BAG = 8;
// Left alone this long he falls asleep (night: FACE_SLEEP_NIGHT_MS).
constexpr uint32_t FACE_SLEEP_MS = 30u * 60u * 1000u;
constexpr uint32_t FACE_SLEEP_NIGHT_MS = 10u * 60u * 1000u;
// Asleep this much longer, the orange goes dark too (AMOLED care).
constexpr uint32_t FACE_DEEP_SLEEP_MS = 60u * 60u * 1000u;
// How long a boop and a shake hold the face.
constexpr uint32_t FACE_BOOP_MS = 1600;
constexpr uint32_t FACE_DIZZY_MS = 3000;

// ---- Layout (device pixels) ----

constexpr int FACE_EYE_LEFT_X = 156;
constexpr int FACE_EYE_RIGHT_X = 324;
constexpr int FACE_EYE_Y = 216;
constexpr int FACE_MOUTH_Y = 306;

// ---- The face itself ----

enum class EyeShape : uint8_t {
  Block,   // Clawd's own: a dark upright block
  Hidden,  // not drawn
  Caret,   // happy ^
  Smile,   // closed and content, a downward curve
  Heart,
  Star,
  Spiral,
  Cross,   // x
  Line,    // shut
  Dot,
  Wide,    // big, with a glint
  Dollar,
  Squint,  // > on the left, < on the right
};

enum class Mouth : uint8_t {
  None, Smile, Grin, O, Flat, Wavy, Tongue, SideTongue, Frown, Teeth, Whistle, Cat, Laugh, Pucker,
};

// Extras, as bits.
enum : uint32_t {
  X_BLUSH = 1u << 0,
  X_SWEAT = 1u << 1,
  X_TEARS = 1u << 2,
  X_ZZZ = 1u << 3,
  X_SNOT = 1u << 4,
  X_HEARTS = 1u << 5,
  X_SPARKLES = 1u << 6,
  X_QUESTION = 1u << 7,
  X_EXCLAIM = 1u << 8,
  X_NOTES = 1u << 9,
  X_SHADES = 1u << 10,
  X_MUSTACHE = 1u << 11,
  X_VEIN = 1u << 12,
  X_FLY = 1u << 13,
  X_STEAM = 1u << 14,
  X_CONFETTI = 1u << 15,
  X_THOUGHT = 1u << 16,
  X_ORBIT = 1u << 17,  // little stars circling (dizzy)
  X_DROPLETS = 1u << 18,
};

struct Eye {
  EyeShape shape = EyeShape::Block;
  // Offset of its centre from its resting place, device pixels.
  float x = 0, y = 0;
  float w = 48, h = 72;
  // 0 shut .. 1 open: a lid coming down from the top (Block and Wide).
  float open = 1;
  // + angry (inner corner pressed down), - sad (outer corner down).
  float slant = 0;
  // Size of sprite shapes (a pulsing heart).
  float scale = 1;
};

struct FaceParams {
  Eye left, right;
  Mouth mouth = Mouth::None;
  float mouthX = 0, mouthY = 0;
  // How open an O or a laugh is, 0..1.5.
  float mouthOpen = 1;
  // The whole face's offset (a hop, a wobble).
  float faceX = 0, faceY = 0;
  uint32_t extras = 0;
  // 0..1 through the act, for extras that grow (tears, the snot bubble).
  float t = 0;
  float flyX = 240, flyY = 120;
  // Sunglasses: 0 above the screen, 1 on.
  float shades = 0;
  // Pixel glitch strength, 0 none.
  uint8_t glitch = 0;
  // A caption under the face (nullptr none).
  const char* text = nullptr;
  // The life layer leaves blinks / gaze alone when false.
  bool lifeBlink = true;
  bool lifeGaze = true;
};

// Draws `f` on a canvas whose origin is the face's top-left (device pixels,
// scale 1). The orange is the caller's.
void drawFaceParams(Canvas& c, const FaceParams& f, uint32_t now);

// Tears horizontal bands of an already drawn strip sideways and tints them,
// `strength` 1..4: a glitch. Works strip by strip (rows are independent).
void glitchRows(Canvas& c, uint8_t strength, uint32_t now, uint32_t seed);

// ---- Acts ----

enum class Act : uint8_t {
  LookAround,
  // The pool the director draws from.
  Tongue, Wink, Surprised, Derp, Suspicious, HeartEyes, StarStruck, Dizzy, Yawn, Sneeze, Whistle, Cool, Laugh,
  Angry, Pout, FlyChase, Peekaboo, Thinking, Disguise, Kiss, MoneyEyes, Glitch, Nervous, Dozing, Proud, Confused,
  Bounce,
  // Interrupts only.
  Boop, Attention, Sleep,
  Count,
};
constexpr int ACT_POOL_FIRST = (int)Act::Tongue;
constexpr int ACT_POOL_LAST = (int)Act::Bounce;

const char* actName(Act act);
uint32_t actDuration(Act act);

// What the director and the acts know.
struct FaceCtx {
  uint32_t now = 0;
  // Since the face came up.
  uint32_t faceAgo = 0;
  uint32_t seed = 0;
  int pct = 0;
  // The mode before this quiet stretch (a turn just finished: Working).
  Mode from = Mode::Idle;
  Ask ask = Ask::None;
  // Local time of day in minutes, -1 when unknown.
  int todMin = -1;
  // Session cost text ("$1.23"), or nullptr.
  const char* costText = nullptr;
  Senses senses;
};

struct FaceBeat {
  Act act = Act::LookAround;
  // How far into it, ms.
  uint32_t t = 0;
};

// Which act plays now, and how far in.
FaceBeat faceDirector(const FaceCtx& ctx);

// ---- Quirks ----

// Small faces that come and go in the calm between acts, so the calm is
// never the same twice: a raised brow, a smirk, side-eye. Two a beat, each
// with its own side, size and timing; they run through shuffled cycles of
// all of them, so none comes back until the others have had a turn.
enum class Quirk : uint8_t {
  None,
  BrowRaise, Unimpressed, Smirk, LookUp, Puff, Squish, Lean, BigEyes, Hum, Awkward, Sparkle, Wobble, CrossEyed,
  Sniff, Blank, Hop,
  Count,
};
const char* quirkName(Quirk q);

struct QuirkBeat {
  Quirk quirk = Quirk::None;
  // How far into it, and how long it lasts, ms.
  uint32_t t = 0, dur = 0;
  // Which side (a smirk to the left or the right), and how strong.
  bool flip = false;
  float amount = 1;
};

// The quirk on the face now (Quirk::None during acts, interrupts and the
// face's first moments).
QuirkBeat faceQuirk(const FaceCtx& ctx);
// The calm face with quirk `q` on it (life layer included), for previews.
FaceParams faceWithQuirk(const QuirkBeat& q, const FaceCtx& ctx);
// The acts the director's bag `bag` deals, in order. No act comes back
// within FACE_BAG of itself, across bags too.
void faceBag(const FaceCtx& ctx, uint32_t bag, Act out[FACE_BAG]);
// He has been left alone long enough to sleep.
bool faceAsleep(const FaceCtx& ctx);
// ...and FACE_DEEP_SLEEP_MS more: the screen goes dark.
bool faceDeepAsleep(const FaceCtx& ctx);

// The face for this frame: the director's act, the life layer, tilt.
FaceParams faceFrame(const FaceCtx& ctx);
// One act on its own, `t` ms in (life layer included).
FaceParams faceAct(Act act, uint32_t t, const FaceCtx& ctx);
