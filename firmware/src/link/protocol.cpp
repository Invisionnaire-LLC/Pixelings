#include "protocol.h"

#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* modeName(Mode mode) {
  switch (mode) {
    case Mode::Working: return "working";
    case Mode::Waiting: return "waiting";
    case Mode::Compacting: return "compacting";
    case Mode::Idle:
    default: return "idle";
  }
}

bool modeFromName(const char* name, Mode* mode) {
  if (name == nullptr) return false;
  static const Mode modes[] = {Mode::Idle, Mode::Working, Mode::Waiting, Mode::Compacting};
  for (Mode m : modes) {
    if (strcmp(name, modeName(m)) == 0) {
      *mode = m;
      return true;
    }
  }
  return false;
}

// Epoch milliseconds (beyond 32 bits) folded to 32 bits, the way clawd.ts's
// random() folds its seed. Read as a double, exact for any epoch ms.
static uint32_t fold32(double v) {
  if (!(v > 0)) return 0;
  return (uint32_t)fmod(floor(v), 4294967296.0);
}

static uint32_t nonNegative(long v) { return v > 0 ? (uint32_t)v : 0; }

// FNV-1a of a string, never 0 (0 means "no desk"): the desk an agent gets
// from Pixelings, the same prop every time he is shown.
static uint32_t seedOf(const char* text) {
  uint32_t h = 2166136261u;
  for (const char* c = text; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
  return h == 0 ? 1 : h;
}

static uint8_t hexDigit(char c) {
  if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
  if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
  return 0xFF;
}

// "rrggbb" to a colour; false for anything else.
static bool colorFromHex(const char* hex, Rgb* out) {
  if (hex == nullptr || strlen(hex) != 6) return false;
  uint8_t v[6];
  for (int i = 0; i < 6; i++)
    if ((v[i] = hexDigit(hex[i])) == 0xFF) return false;
  *out = Rgb{(uint8_t)(v[0] << 4 | v[1]), (uint8_t)(v[2] << 4 | v[3]), (uint8_t)(v[4] << 4 | v[5])};
  return true;
}

// Pixelings' agent kinds as the board's modes: "done" (a turn just
// finished, your move) and "waiting" peek out from behind the laptop,
// "ask" too with the alert. False for an unknown kind.
bool modeFromKind(const char* kind, Mode* mode, Ask* ask) {
  if (kind == nullptr) return false;
  *ask = Ask::None;
  if (strcmp(kind, "ask") == 0) {
    *mode = Mode::Waiting;
    *ask = Ask::Permission;
    return true;
  }
  if (strcmp(kind, "done") == 0) {
    *mode = Mode::Waiting;
    return true;
  }
  return modeFromName(kind, mode);
}

// Protocol v2, from Pixelings: the one agent the board shows, or none.
//
//   {"v":2,"sid":"...","kind":"working","sinceMs":1234,"sinceAt":1760800000000,
//    "pct":42,"title":"Fix the login","folder":"web","body":"d97757",
//    "species":"clawd","place":0,"agents":3,"asking":1}
//   {"v":2,"agents":0}
static LinkMessage parseAgent(JsonDocument& doc) {
  LinkMessage msg;
  LinkUpdate& u = msg.update;
  u.alone = true;
  u.agents = doc["agents"] | 0;
  if (u.agents < 0) u.agents = 0;
  u.place = doc["place"] | 0;
  u.asking = doc["asking"] | 0;
  const char* sid = doc["sid"] | "";
  if (u.agents == 0 || sid[0] == '\0') {
    // Nobody to show: Clawd alone and idle, as at boot.
    u.agents = 0;
    msg.kind = LineKind::State;
    u.mode = Mode::Idle;
    return msg;
  }
  Mode mode;
  Ask ask;
  if (!modeFromKind(doc["kind"] | (const char*)nullptr, &mode, &ask)) return msg;
  const char* asks = doc["ask"] | "";
  if (mode == Mode::Waiting && strcmp(asks, "question") == 0) ask = Ask::Question;
  if (mode == Mode::Waiting && strcmp(asks, "permission") == 0) ask = Ask::Permission;

  msg.kind = LineKind::State;
  u.mode = mode;
  u.ask = ask;
  u.sinceMs = nonNegative(doc["sinceMs"] | 0L);
  u.sinceAt = fold32(doc["sinceAt"] | 0.0);
  // His own desk, the same every time he is shown; idle, he stands alone.
  u.deskMs = 0;
  u.deskAt = mode == Mode::Idle ? 0 : seedOf(sid);
  u.pct = doc["pct"] | 0;
  snprintf(u.sid, sizeof u.sid, "%s", sid);
  const char* title = doc["title"] | "";
  snprintf(u.name, sizeof u.name, "%s", title[0] != '\0' ? title : (doc["folder"] | ""));
  u.hasBody = colorFromHex(doc["body"] | (const char*)nullptr, &u.body);
  return msg;
}

static LinkMessage parseState(const char* line) {
  LinkMessage msg;
  JsonDocument doc;
  if (deserializeJson(doc, line) != DeserializationError::Ok) return msg;
  if ((doc["v"] | 0) == 2) return parseAgent(doc);
  if ((doc["v"] | 0) != 1) return msg;
  Mode mode;
  if (!modeFromName(doc["mode"] | (const char*)nullptr, &mode)) return msg;
  Mode from = Mode::Idle;
  modeFromName(doc["from"] | "idle", &from);

  msg.kind = LineKind::State;
  msg.update.mode = mode;
  msg.update.from = from;
  msg.update.sinceMs = nonNegative(doc["sinceMs"] | 0L);
  msg.update.sinceAt = fold32(doc["sinceAt"] | 0.0);
  msg.update.deskMs = nonNegative(doc["deskMs"] | 0L);
  msg.update.deskAt = fold32(doc["deskAt"] | 0.0);
  msg.update.pct = doc["pct"] | 0;

  snprintf(msg.update.sid, sizeof msg.update.sid, "%s", doc["sid"] | "");
  snprintf(msg.update.name, sizeof msg.update.name, "%s", doc["name"] | "");
  const char* ask = doc["ask"] | "";
  if (strcmp(ask, "permission") == 0) msg.update.ask = Ask::Permission;
  if (strcmp(ask, "question") == 0) msg.update.ask = Ask::Question;
  if (doc["u5"].is<float>()) {
    msg.update.has5 = true;
    msg.update.u5 = doc["u5"].as<float>();
  }
  if (doc["r5"].is<float>()) {
    msg.update.hasR5 = true;
    msg.update.r5 = nonNegative(doc["r5"].as<long>());
  }
  if (doc["u7"].is<float>()) {
    msg.update.has7 = true;
    msg.update.u7 = doc["u7"].as<float>();
  }
  if (doc["r7"].is<float>()) {
    msg.update.hasR7 = true;
    msg.update.r7 = nonNegative(doc["r7"].as<long>());
  }
  if (doc["cost"].is<float>()) {
    msg.update.hasCost = true;
    msg.update.cost = doc["cost"].as<float>();
  }
  const char* model = doc["model"] | "";
  strncpy(msg.update.model, model, sizeof msg.update.model - 1);
  msg.update.model[sizeof msg.update.model - 1] = '\0';
  if (doc["tod"].is<float>()) {
    msg.update.hasTod = true;
    msg.update.tod = nonNegative(doc["tod"].as<long>());
  }
  return msg;
}

LinkMessage parseLine(const char* raw) {
  LinkMessage msg;
  if (raw == nullptr) return msg;

  // Trim surrounding whitespace (and the \r of a CRLF).
  char line[96];
  while (*raw == ' ' || *raw == '\t') raw++;
  if (raw[0] == '{') return parseState(raw);
  strncpy(line, raw, sizeof line - 1);
  line[sizeof line - 1] = '\0';
  for (int i = (int)strlen(line) - 1; i >= 0 && (line[i] == '\r' || line[i] == '\n' || line[i] == ' '); i--)
    line[i] = '\0';

  if (strcmp(line, "demo") == 0) {
    msg.kind = LineKind::Demo;
  } else if (strcmp(line, "info") == 0) {
    msg.kind = LineKind::Info;
  } else if (strcmp(line, "history") == 0) {
    msg.kind = LineKind::History;
  } else if (strcmp(line, "restart") == 0) {
    msg.kind = LineKind::Restart;
  } else if (strncmp(line, "mode ", 5) == 0) {
    char name[16] = {0};
    int pct = 0;
    if (sscanf(line + 5, "%15s %d", name, &pct) < 1) return msg;
    Mode mode;
    if (!modeFromName(name, &mode)) return msg;
    // A fresh stretch per command, so the variety reshuffles each time.
    static uint32_t stretch = 0;
    msg.kind = LineKind::SetMode;
    msg.update.mode = mode;
    msg.update.sinceMs = 0;
    msg.update.sinceAt = ++stretch;
    msg.update.deskMs = 0;
    // One desk for every mode command after the first, so it drops in once.
    msg.update.deskAt = mode == Mode::Idle ? 0 : 1;
    msg.update.pct = pct;
  }
  return msg;
}
