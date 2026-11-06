// Clawd himself, in his top hat, and the poses he strikes in each scene.
#pragma once

#include <stdint.h>

#include "pen.h"
#include "scene.h"

enum class Eyes { Open, Down, Up, Left, Half, Closed };

struct Pose {
  Eyes eyes = Eyes::Open;
  // False while he blinks: the eye pixels show the body underneath.
  bool eyesVisible = true;
  // Arms raised by this much (negative is up), each.
  float leftArmDy = 0;
  float rightArmDy = 0;
  // His eyes shifted sideways (a glance).
  float lookDx = 0;
  bool feet = true;
};

// The colour his body is drawn in from now on (his look in Pixelings), and
// what it is: the face is filled with it too.
void setClawdBody(Rgb body);
Rgb clawdBody();

// Clawd with the top-left of his body at the pen, the hat above it.
void drawClawd(const Pen& pen, const Pose& pose);

// Awake, drowsy after DROWSY_MS, asleep after SLEEP_MS of `ago`.
enum class Doze { Awake, Drowsy, Asleep };
Doze dozeStage(uint32_t ago);

// The poses. Each draws at the pen as clawd.ts's place() leaves it.
void idling(const Pen& pen, uint32_t now);
// glanceAt / ideaAt: the beats he looks up at you / gets an idea, picked per
// stretch (clawd.ts typing()).
// `stretch`: he pauses with his arms up; `lookAside`: he watches something
// on the desk to his right (a bug).
void typing(const Pen& pen, uint32_t now, int level, int glanceAt, int ideaAt, bool stretch = false,
            bool lookAside = false);
// Alert: a pending permission or question; a pulsing "!" and both arms going.
enum class Gesture { Wave, Question, Dots, Alert };
// `landed`: false while he is still hopping over; the "?" or "..." waits.
void peeking(const Pen& pen, uint32_t now, int level, Gesture gesture, bool landed = true);
void drowsy(const Pen& pen, uint32_t now);
// No legs: sitting or slumped; the caller puts him low enough.
void sleeping(const Pen& pen, uint32_t now);
void spraying(const Pen& pen, uint32_t now);
void sweat(const Pen& pen, int level, uint32_t now);
// The context window as a bar over his hat, a game's health bar: filled to
// `pct` in the fire's colours, flickering once it is ablaze.
void contextBar(const Pen& pen, int pct, uint32_t now);

// The hop from one spot to another, `delay` ms after `ago` began: the offset
// to add to the destination spot. Zero once over or when the spots match.
Vec moveFrom(const Spot& from, const Spot& to, uint32_t ago, uint32_t delay);
