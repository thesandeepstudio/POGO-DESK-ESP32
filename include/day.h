// What happened today, the focus timer and the countdown.
#pragma once

#include <Preferences.h>

static uint32_t dayNumber() {            // Kathmandu day, 0 while the clock is unknown
  time_t t = time(nullptr);
  return t < 1700000000 ? 0 : (t + gmtOffsetSec) / 86400;
}

// --- Today with Claude (written by the web task) ---
struct DayStats { uint32_t day, jobs, minutes, longest; };
static DayStats sDay = {};
static uint64_t sDayRest = 0;            // ms not yet counted as a full minute

// --- This week, from Sunday: the garden and the building site ---
struct WeekStats { uint32_t week, jobs, minutes; };
static WeekStats sWeek = {};
constexpr uint32_t weekOf(uint32_t day) { return (day + 4) / 7; }      // day 0 was a Thursday
static_assert(weekOf(2) + 1 == weekOf(3) && weekOf(3) == weekOf(9) && weekOf(9) + 1 == weekOf(10), "Sunday");

// --- Pogo's level: grows with every finished Claude job ---
// Level 2 needs 10 jobs, level 3 needs 20 more, level 4 needs 30 more ...
constexpr uint32_t levelStart(uint32_t level) { return 5 * level * (level - 1); }
constexpr uint32_t levelFor(uint32_t jobs, uint32_t level = 1) {
  return jobs >= levelStart(level + 1) ? levelFor(jobs, level + 1) : level;
}
static_assert(levelFor(0) == 1 && levelFor(9) == 1 && levelFor(10) == 2 && levelFor(29) == 2 &&
              levelFor(30) == 3 && levelFor(60) == 4, "levels");
static uint32_t sAllJobs = 0;
static volatile bool sLevelUp = false;

static void dayLoad() {
  Preferences p;
  if (!p.begin("day", true)) return;
  if (p.getBytesLength("today") == sizeof(sDay)) p.getBytes("today", &sDay, sizeof(sDay));
  sAllJobs = p.getULong("jobs", sDay.jobs);
  if (p.getBytesLength("weekly") == sizeof(sWeek)) p.getBytes("weekly", &sWeek, sizeof(sWeek));
  else if (sDay.day) sWeek = { weekOf(sDay.day), sDay.jobs, sDay.minutes };   // the first time
  p.end();
}

static void dayAdd(uint32_t jobs, uint64_t workMs, uint32_t streakMinutes) {
  uint32_t today = dayNumber();
  if (!today) return;
  if (sDay.day != today) { sDay = { today, 0, 0, 0 }; sDayRest = 0; }
  sDay.jobs += jobs;
  if (levelFor(sAllJobs + jobs) > levelFor(sAllJobs)) sLevelUp = true;
  sAllJobs += jobs;
  sDayRest += workMs;
  sDay.minutes += sDayRest / 60000;
  if (sWeek.week != weekOf(today)) sWeek = { weekOf(today), 0, 0 };
  sWeek.jobs += jobs;
  sWeek.minutes += sDayRest / 60000;
  sDayRest %= 60000;
  if (streakMinutes > sDay.longest) sDay.longest = streakMinutes;
  Preferences p;
  p.begin("day", false);
  p.putBytes("today", &sDay, sizeof(sDay));
  p.putBytes("weekly", &sWeek, sizeof(sWeek));
  if (jobs) p.putULong("jobs", sAllJobs);
  p.end();
}

static WeekStats weekNow() {
  WeekStats w = sWeek;
  if (w.week != weekOf(dayNumber())) w = {};
  return w;
}

static DayStats dayNow() {
  DayStats d = sDay;
  if (d.day != dayNumber()) d = {};
  return d;
}

// --- Things that come once a day: good morning and your day ---
static uint32_t sMorningDay = 0, sEveningDay = 0;
static bool sOnceLoaded = false;
static uint32_t sNewYearDay = 0;       // the day the New Year party was shown
static uint32_t sUmbrellaDay = 0, sSunsetDay = 0;

static void onceLoad() {
  Preferences p;
  if (p.begin("day", true)) {
    sMorningDay = p.getULong("morning", 0);
    sEveningDay = p.getULong("evening", 0);
    sNewYearDay = p.getULong("newyear", 0);
    sUmbrellaDay = p.getULong("umbrella", 0);
    sSunsetDay = p.getULong("sunset", 0);
    p.end();
  }
  sOnceLoaded = true;
}

static void onceDone(bool morning) {
  (morning ? sMorningDay : sEveningDay) = dayNumber();
  Preferences p;
  p.begin("day", false);
  p.putULong(morning ? "morning" : "evening", dayNumber());
  p.end();
}

// Shown today: remember it, also over a restart.
static void dayDone(const char* key, uint32_t& day) {
  day = dayNumber();
  Preferences p;
  p.begin("day", false);
  p.putULong(key, day);
  p.end();
}

static bool isNewYear() {
  if (!dayNumber()) return false;
  time_t t = time(nullptr);
  struct tm ti;
  localtime_r(&t, &ti);
  return ti.tm_yday == 0;
}

static void newYearDone() {
  sNewYearDay = dayNumber();
  Preferences p;
  p.begin("day", false);
  p.putULong("newyear", sNewYearDay);
  p.end();
}

// --- Focus timer: 4 rounds of 25 minutes with 5 minute breaks ---
const uint32_t FOCUS_MS = 25UL * 60000UL, FOCUS_BLOCK_MS = 30UL * 60000UL;
const int FOCUS_ROUNDS = 4;
static volatile bool sFocusOn = false;
static volatile uint32_t sFocusStart = 0;

struct Focus { bool rest, over; int round; uint32_t left; };

static Focus focusNow() {
  uint32_t t = millis() - sFocusStart;
  Focus f = {};
  f.round = t / FOCUS_BLOCK_MS;
  uint32_t in = t % FOCUS_BLOCK_MS;
  f.rest = in >= FOCUS_MS;
  f.over = f.round >= FOCUS_ROUNDS || (f.round == FOCUS_ROUNDS - 1 && f.rest);
  f.left = ((f.rest ? FOCUS_BLOCK_MS : FOCUS_MS) - in) / 1000;
  return f;
}

static void focusToggle() {
  if (!sFocusOn) sFocusStart = millis();
  sFocusOn = !sFocusOn;
}

// --- Countdown: New Year, or your own date ---
struct Countdown { char name[28]; uint32_t day; };
static Countdown sCount = {};

static uint32_t dayFromDate(int y, int m, int d) {   // days since 1970
  y -= m <= 2;
  int era = y / 400, yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

static void countLoad() {
  Preferences p;
  if (!p.begin("day", true)) return;
  if (p.getBytesLength("count") == sizeof(sCount)) p.getBytes("count", &sCount, sizeof(sCount));
  p.end();
}

static void countSet(const Countdown& c) {
  sCount = c;
  Preferences p;
  p.begin("day", false);
  p.putBytes("count", &c, sizeof(c));
  p.end();
}

static bool countNow(Countdown& c, int& days) {
  uint32_t today = dayNumber();
  if (!today) return false;
  c = sCount;
  if (!c.name[0] || c.day < today) {
    time_t t = time(nullptr);
    struct tm ti;
    localtime_r(&t, &ti);
    int year = ti.tm_year + 1900;
    c.day = today;
    if (ti.tm_yday != 0) c.day = dayFromDate(++year, 1, 1);
    snprintf(c.name, sizeof(c.name), "New Year %d", year);
  }
  days = c.day - today;
  return true;
}
