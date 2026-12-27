// Claude status: the PC tells Pogo what each Claude chat is doing.
// The web task (core 0) writes the slots, loop() (core 1) reads them.
#pragma once

#include <Arduino.h>
#include <algorithm>
#include <Preferences.h>
#include "home.h"

enum ClaudeState : uint8_t { CL_IDLE, CL_WORKING, CL_BACKGROUND, CL_DONE, CL_ERROR, CL_WAITING };

// What a working chat is doing, so its mascot can hold the right thing.
enum ClaudeKind : uint8_t { KIND_CODE, KIND_READ, KIND_SEARCH, KIND_DESIGN };
const char* const kKindNames[] = {"coding", "reading", "searching", "designing"};

struct ClaudeSlot {
  char id[13];
  ClaudeKind kind;
  ClaudeState state;
  uint64_t stamp;    // PC time in ms: a late message must not undo a newer one
  uint32_t at;       // millis() of the last message
  uint32_t since;    // millis() when this piece of work started
};

const int CLAUDE_MAX_JOBS = 8;   // this many mascots fit on the screen

struct ClaudeJob {
  char id[13];
  ClaudeState state;
  ClaudeKind kind;
  uint32_t since;
};

struct ClaudeView {
  ClaudeState state;             // the most important one, CL_IDLE when nothing is on
  int jobs;                      // mascots to draw
  ClaudeJob job[CLAUDE_MAX_JOBS];
  int count[CL_WAITING + 1];     // how many chats are in each state
};

const int CLAUDE_SLOTS = 8;
static ClaudeSlot sClaude[CLAUDE_SLOTS] = {};
static volatile bool sClaudeDirty = false;   // jobs changed, not saved yet
static portMUX_TYPE sClaudeMux = portMUX_INITIALIZER_UNLOCKED;

// How long a state stays on screen without news.
static uint32_t claudeLifeMs(ClaudeState s) {
  switch (s) {
    case CL_WORKING: return 15UL * 60000UL;   // one command can take 10 minutes
    case CL_BACKGROUND: return 180UL * 60000UL;
    case CL_WAITING: return 60UL * 60000UL;
    case CL_ERROR:   return 10UL * 60000UL;
    case CL_DONE:    return 30000UL;
    default:         return 0;
  }
}

static const char* claudeName(ClaudeState s) {
  switch (s) {
    case CL_WORKING: return "working";
    case CL_BACKGROUND: return "background";
    case CL_WAITING: return "waiting";
    case CL_ERROR:   return "error";
    case CL_DONE:    return "done";
    default:         return "idle";
  }
}

static bool claudeParse(const String& word, ClaudeState& out) {
  for (int i = CL_IDLE; i <= CL_WAITING; i++) {
    if (word == claudeName((ClaudeState)i)) { out = (ClaudeState)i; return true; }
  }
  return false;
}

static void claudeUpdate(const char* id, ClaudeState state, uint64_t stamp, bool fresh,
                         int kind) {
  uint32_t now = millis();
  portENTER_CRITICAL(&sClaudeMux);
  ClaudeSlot* slot = nullptr;
  ClaudeSlot* oldest = &sClaude[0];
  for (int i = 0; i < CLAUDE_SLOTS; i++) {
    if (sClaude[i].id[0] && strcmp(sClaude[i].id, id) == 0) { slot = &sClaude[i]; break; }
    if (!sClaude[i].id[0]) {
      oldest = &sClaude[i];
    } else if (oldest->id[0] && now - sClaude[i].at > now - oldest->at) {
      oldest = &sClaude[i];
    }
  }
  if (!slot) {
    slot = oldest;
    memset(slot, 0, sizeof(*slot));
    strlcpy(slot->id, id, sizeof(slot->id));
  }
  if (stamp >= slot->stamp) {
    bool wasBusy = slot->state == CL_WORKING || slot->state == CL_WAITING ||
                   slot->state == CL_BACKGROUND;
    if (fresh || !wasBusy) slot->since = now;
    // Save real changes, and a sign of life every 3 minutes. Not every message.
    static uint64_t savedStamp = 0;
    if (fresh || slot->state != state || stamp > savedStamp + 180000) {
      sClaudeDirty = true;
      savedStamp = stamp;
    }
    if (fresh) slot->kind = KIND_CODE;
    if (kind >= 0) slot->kind = (ClaudeKind)kind;
    slot->state = state;
    slot->stamp = stamp;
    slot->at = now;
  }
  portEXIT_CRITICAL(&sClaudeMux);
}

// Most important first: needs you, problem, working, background, done.
static int claudeRank(ClaudeState s) {
  switch (s) {
    case CL_WAITING:    return 5;
    case CL_ERROR:      return 4;
    case CL_WORKING:    return 3;
    case CL_BACKGROUND: return 2;
    case CL_DONE:       return 1;
    default:            return 0;
  }
}

// An example for the web page: shown for a moment, the real jobs stay as they are.
const uint32_t DEMO_MS = 12000;
static volatile uint32_t sDemoAt = 0;    // 0 = no example
static volatile uint8_t sDemoState = CL_IDLE, sDemoKind = KIND_CODE, sDemoJobs = 1;

static bool demoOn() { return sDemoAt && millis() - sDemoAt < DEMO_MS; }

static void demoStart(ClaudeState state, int kind, int jobs) {
  sDemoAt = 0;
  sDemoState = state;
  sDemoKind = kind;
  sDemoJobs = jobs;
  sDemoAt = millis();
}

static ClaudeView claudeView() {
  ClaudeView v = {};
  if (demoOn()) {
    v.state = (ClaudeState)sDemoState;
    v.jobs = sDemoJobs;
    v.count[v.state] = v.jobs;
    for (int i = 0; i < v.jobs; i++) {
      snprintf(v.job[i].id, sizeof(v.job[i].id), "demo%d", i);
      v.job[i].state = v.state;
      v.job[i].kind = (ClaudeKind)((sDemoKind + i) % 4);
      v.job[i].since = sDemoAt;
    }
    return v;
  }
  if (homeOn()) return v;        // the PC is off: its jobs are old news
  ClaudeJob all[CLAUDE_SLOTS];
  int n = 0;
  portENTER_CRITICAL(&sClaudeMux);
  uint32_t now = millis();
  for (int i = 0; i < CLAUDE_SLOTS; i++) {
    const ClaudeSlot& s = sClaude[i];
    if (s.state == CL_IDLE || now - s.at >= claudeLifeMs(s.state)) continue;
    memcpy(all[n].id, s.id, sizeof(s.id));
    all[n].state = s.state;
    all[n].kind = s.kind;
    all[n++].since = s.since;
  }
  portEXIT_CRITICAL(&sClaudeMux);

  for (int i = 0; i < n; i++) v.count[all[i].state]++;
  // Choose the most important jobs, the longest running first.
  auto older = [now](const ClaudeJob& a, const ClaudeJob& b) { return now - a.since > now - b.since; };
  std::stable_sort(all, all + n, [&](const ClaudeJob& a, const ClaudeJob& b) {
    int ra = claudeRank(a.state), rb = claudeRank(b.state);
    return ra != rb ? ra > rb : older(a, b);
  });
  if (n) v.state = all[0].state;
  v.jobs = n < CLAUDE_MAX_JOBS ? n : CLAUDE_MAX_JOBS;
  // On screen a mascot keeps its place, only "needs you" and "problem" go to the front.
  auto front = [](const ClaudeJob& j) { return j.state == CL_WAITING ? 2 : j.state == CL_ERROR ? 1 : 0; };
  std::stable_sort(all, all + v.jobs, [&](const ClaudeJob& a, const ClaudeJob& b) {
    int fa = front(a), fb = front(b);
    return fa != fb ? fa > fb : older(a, b);
  });
  for (int i = 0; i < v.jobs; i++) v.job[i] = all[i];
  return v;
}

// A tap means "seen it": clears needs you, problem and done. When there is
// only background work, it clears that. Working always stays.
static bool claudeDismiss() {
  if (demoOn()) { sDemoAt = 0; return true; }
  if (homeOn()) return false;    // nothing of Claude is on screen
  bool cleared = false;
  portENTER_CRITICAL(&sClaudeMux);
  uint32_t now = millis();
  bool busy = false;
  for (int i = 0; i < CLAUDE_SLOTS; i++) {
    ClaudeSlot& s = sClaude[i];
    if (s.state == CL_IDLE || now - s.at >= claudeLifeMs(s.state)) continue;
    if (s.state == CL_WORKING) busy = true;
    if (s.state == CL_WAITING || s.state == CL_ERROR || s.state == CL_DONE) {
      s.state = CL_IDLE;
      cleared = true;
    }
  }
  bool backgroundToo = !cleared && !busy;
  for (int i = 0; backgroundToo && i < CLAUDE_SLOTS; i++) {
    ClaudeSlot& s = sClaude[i];
    if (s.state == CL_BACKGROUND && now - s.at < claudeLifeMs(s.state)) {
      s.state = CL_IDLE;
      cleared = true;
    }
  }
  if (cleared) sClaudeDirty = true;
  portEXIT_CRITICAL(&sClaudeMux);
  return cleared;
}

// --- Jobs survive a restart ---

struct ClaudeSaved {
  char id[13];
  uint8_t state, kind;
  uint64_t stamp, since;   // PC time in ms
};

// Only the web task calls these two.
static void claudeSave() {
  if (!sClaudeDirty) return;
  ClaudeSaved out[CLAUDE_SLOTS] = {};
  portENTER_CRITICAL(&sClaudeMux);
  sClaudeDirty = false;
  for (int i = 0; i < CLAUDE_SLOTS; i++) {
    const ClaudeSlot& s = sClaude[i];
    memcpy(out[i].id, s.id, sizeof(s.id));
    out[i].state = s.state;
    out[i].kind = s.kind;
    out[i].stamp = s.stamp;
    out[i].since = s.stamp - (uint32_t)(s.at - s.since);
  }
  portEXIT_CRITICAL(&sClaudeMux);
  Preferences prefs;
  bool ok = prefs.begin("claude", false);
  size_t wrote = prefs.putBytes("jobs", out, sizeof(out));
  if (wrote != sizeof(out)) Serial.printf("Claude jobs not saved (%d, %u)\n", ok, (unsigned)wrote);
  prefs.end();
}

// Needs the real time, to leave out jobs that are too old. A chat that already
// sent something after the restart keeps its new state.
static void claudeRestore(uint64_t nowMs) {
  ClaudeSaved in[CLAUDE_SLOTS] = {};
  Preferences prefs;
  if (!prefs.begin("claude", true)) return;
  size_t got = prefs.getBytesLength("jobs") == sizeof(in) ? prefs.getBytes("jobs", in, sizeof(in)) : 0;
  prefs.end();
  Serial.printf("Claude jobs read: %u bytes\n", (unsigned)got);
  if (got != sizeof(in)) return;
  portENTER_CRITICAL(&sClaudeMux);
  uint32_t now = millis();
  for (const ClaudeSaved& j : in) {
    if (!j.id[0] || j.state == CL_IDLE || j.state > CL_WAITING) continue;
    uint64_t age = nowMs > j.stamp ? nowMs - j.stamp : 0;
    if (age >= claudeLifeMs((ClaudeState)j.state)) continue;
    ClaudeSlot* spot = nullptr;
    bool known = false;
    for (int i = 0; i < CLAUDE_SLOTS; i++) {
      if (strncmp(sClaude[i].id, j.id, sizeof(j.id)) == 0) known = true;
      if (!sClaude[i].id[0] && !spot) spot = &sClaude[i];
    }
    if (known || !spot) continue;
    memcpy(spot->id, j.id, sizeof(spot->id));
    spot->id[sizeof(spot->id) - 1] = 0;
    spot->state = (ClaudeState)j.state;
    spot->kind = j.kind <= KIND_DESIGN ? (ClaudeKind)j.kind : KIND_CODE;
    spot->stamp = j.stamp;
    spot->at = now - (uint32_t)age;
    spot->since = spot->at - (uint32_t)(j.stamp > j.since ? j.stamp - j.since : 0);
  }
  portEXIT_CRITICAL(&sClaudeMux);
}

// --- Usage limits, sent by the PC script ---

struct ClaudeUsage {
  bool known;
  uint8_t hours5, week;          // percent used
  uint32_t hours5Reset, weekReset;  // Unix time
};
static ClaudeUsage sUsage = {};
static uint32_t sUsageAskedAt = 0;
static uint32_t sUsageGotAt = 0;   // millis() of the last numbers from the PC
const uint32_t USAGE_EVERY_MS = 5UL * 60000UL;

static void usageSet(const ClaudeUsage& u) {
  portENTER_CRITICAL(&sClaudeMux);
  sUsage = u;
  portEXIT_CRITICAL(&sClaudeMux);
}

// The limits survive a restart too. Only the web task calls these two.
static void usageSave(const ClaudeUsage& u) {
  Preferences prefs;
  prefs.begin("claude", false);
  prefs.putBytes("usage", &u, sizeof(u));
  prefs.end();
}

static void usageRestore() {
  ClaudeUsage u = {};
  Preferences prefs;
  if (!prefs.begin("claude", true)) return;
  bool ok = prefs.getBytesLength("usage") == sizeof(u) && prefs.getBytes("usage", &u, sizeof(u)) == sizeof(u);
  prefs.end();
  if (ok && u.known && !sUsage.known) usageSet(u);
}

// After a reset time has passed, that limit starts again at 0.
static ClaudeUsage usageNow() {
  portENTER_CRITICAL(&sClaudeMux);
  ClaudeUsage u = sUsage;
  portEXIT_CRITICAL(&sClaudeMux);
  uint32_t t = (uint32_t)time(nullptr);
  if (u.hours5Reset && t >= u.hours5Reset) { u.hours5 = 0; u.hours5Reset = 0; }
  if (u.weekReset && t >= u.weekReset) { u.week = 0; u.weekReset = 0; }
  return u;
}

// Only one PC script gets a "yes" every 5 minutes.
static bool usageWanted() {
  uint32_t now = millis();
  // False until new numbers came in after the last "yes".
  bool fresh = (int32_t)(sUsageGotAt - sUsageAskedAt) >= 0 && sUsageGotAt != 0;
  uint32_t wait = fresh ? USAGE_EVERY_MS : 45000;   // no answer: ask again soon
  if (sUsageAskedAt != 0 && now - sUsageAskedAt < wait) return false;
  sUsageAskedAt = now ? now : 1;
  return true;
}
