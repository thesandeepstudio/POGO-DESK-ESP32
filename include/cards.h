// Extra screens with the mascot: sleeping clock, video views, limits, break.
// Included by main.cpp after the mascot drawing code.
#pragma once

enum Card : uint8_t { CARD_NONE, CARD_SLEEP, CARD_CHANNEL, CARD_LIMITS, CARD_LOW, CARD_BREAK, CARD_GOAL, CARD_PET, CARD_LOVE,
                      CARD_WEATHER, CARD_MORNING, CARD_FOCUS, CARD_DAY, CARD_COLD, CARD_HOT, CARD_COUNT,
                      CARD_SUBS, CARD_SUBSPARTY, CARD_QUESTION, CARD_SUN, CARD_LEVEL, CARD_LEVELUP };
const char* const kCardNames[] = {"none", "sleep", "channel", "limits", "low", "break", "goal", "pet", "love",
                                  "weather", "morning", "focus", "day", "cold", "hot", "countdown",
                                  "subs", "subsparty", "question", "sun", "level", "levelup"};
const int kCardCount = 22;

volatile uint8_t sCardAsked = CARD_NONE;   // /show?card=... asks for one
volatile uint8_t sCardNow = CARD_NONE;     // on screen now, for the web page
bool sCardTap = false, sCardTakesTap = false;

// --- Break reminder: counts from the messages you send to Claude ---
const uint64_t BREAK_AFTER_MS = 90ULL * 60000ULL;
const uint64_t BREAK_GAP_MS = 25ULL * 60000ULL;   // a pause this long is a break
static uint64_t sWorkStart = 0, sWorkLast = 0;
static volatile uint32_t sBreakMinutes = 0;       // not 0 = a reminder is due

void noteWork(uint64_t stamp) {
  if (stamp <= sWorkLast) return;
  static uint64_t streakStart = 0;
  if (stamp - sWorkLast > BREAK_GAP_MS) sWorkStart = streakStart = stamp;
  else dayAdd(0, stamp - sWorkLast, (stamp - streakStart) / 60000);
  sWorkLast = stamp;
  if (stamp - sWorkStart >= BREAK_AFTER_MS) {
    sBreakMinutes = (stamp - sWorkStart) / 60000;
    sWorkStart = stamp;
  }
}

// --- Limits ---
struct LowLimit { bool low, weekly; uint8_t used; uint32_t reset; };

LowLimit lowLimit() {
  ClaudeUsage u = usageNow();
  bool weekly = u.week > u.hours5;
  uint8_t used = weekly ? u.week : u.hours5;
  return { u.known && used >= 80, weekly, used, weekly ? u.weekReset : u.hours5Reset };
}

uint32_t sLowWarned = 0;                 // warn once at 80% and once at 95%
uint32_t lowKey(const LowLimit& l) { return l.reset * 4 + (l.used >= 95 ? 2 : 0) + (l.weekly ? 1 : 0) + 1; }

// --- Room, with Pogo's own sensor: once an hour while it is uncomfortable ---
uint32_t sRoomShownAt = 0;
Card roomCard() {
  if (isnan(lastKnownTemp) || (sRoomShownAt && millis() - sRoomShownAt < 3600000UL)) return CARD_NONE;
  if (lastKnownTemp <= 12.0f) return CARD_COLD;
  if (lastKnownTemp >= 30.0f) return CARD_HOT;
  return CARD_NONE;
}

int hourNow() {
  struct tm ti;
  return sClockValid && getLocalTime(&ti, 0) ? ti.tm_hour : -1;
}

// A card that should come up by itself, also while Claude works.
Card cardDue() {
  if (sCardAsked != CARD_NONE) return (Card)sCardAsked;
  if (demoOn()) return CARD_NONE;
  if (claudeView().state == CL_WAITING) return CARD_NONE;   // that is more important
  if (sFocusOn) return CARD_NONE;
  LowLimit l = lowLimit();
  if (l.low && lowKey(l) != sLowWarned) return CARD_LOW;
  if (sBreakMinutes) return CARD_BREAK;
  int hour = hourNow();
  if (hour >= 7 && hour < 22) {
    if (sYtParty >= 0) return CARD_GOAL;
    if (sSubsParty) return CARD_SUBSPARTY;
    if (sLevelUp) return CARD_LEVELUP;
    if (hour < 11 && sMorningDay != dayNumber() && claudeView().state == CL_IDLE) return CARD_MORNING;
    if (hour == 21 && sEveningDay != dayNumber() && claudeView().state == CL_IDLE) return CARD_DAY;
    return roomCard();
  }
  return CARD_NONE;
}

bool cardIsDue() { return cardDue() != CARD_NONE || (sFocusOn && !demoOn() && claudeView().state != CL_WAITING); }

// While Claude works the other screens come by for a moment every 2 minutes.
const uint32_t EXTRA_EVERY_MS = 120000;
uint32_t sExtraAt = 0;
bool sExtraNow = false;

bool calm(ClaudeState s) { return s == CL_WORKING || s == CL_BACKGROUND; }

bool extraDue() { return millis() - sExtraAt >= EXTRA_EVERY_MS && !demoOn() && calm(claudeView().state); }

// --- Drawing ---
void cardText(TFT_eSprite& c, const char* s, int x, int y, const GFXfont* f, uint8_t datum = MC_DATUM, uint8_t color = M_TEXT) {
  if (f) c.setFreeFont(f); else c.setTextFont(2);
  c.setTextColor(color);
  c.setTextDatum(datum);
  c.drawString(s, x, y);
}

void cardNumber(uint32_t v, char* out, size_t n) {
  if (v >= 1000000) snprintf(out, n, "%lu,%03lu,%03lu", (unsigned long)(v / 1000000), (unsigned long)(v / 1000 % 1000), (unsigned long)(v % 1000));
  else if (v >= 1000) snprintf(out, n, "%lu,%03lu", (unsigned long)(v / 1000), (unsigned long)(v % 1000));
  else snprintf(out, n, "%lu", (unsigned long)v);
}

void cardTop(TFT_eSprite& c, const char* title) {
  cardText(c, title, 8, 13, &FreeSansBold9pt7b, ML_DATUM);
  struct tm ti;
  if (!sClockValid || !getLocalTime(&ti, 0)) return;
  char b[8];
  strftime(b, sizeof(b), "%H:%M", &ti);
  cardText(c, b, 272, 13, nullptr, MR_DATUM);
}

// Text in at most two lines.
void cardWrap(TFT_eSprite& c, const char* text, int x, int y, int width) {
  c.setTextFont(2);
  String rest = text;
  for (int line = 0; line < 2 && rest.length(); line++) {
    String now = rest;
    while (c.textWidth(now) > width) {
      int cut = now.lastIndexOf(' ');
      if (cut <= 0) { now = now.substring(0, now.length() - 1); continue; }
      now = now.substring(0, cut);
    }
    rest = rest.substring(now.length());
    rest.trim();
    if (line == 1 && rest.length()) now += "...";
    cardText(c, now.c_str(), x, y + line * 17, nullptr, ML_DATUM);
  }
}

void drawSleepCard(TFT_eSprite& c, uint32_t t) {
  struct tm ti;
  char b[32];
  if (sClockValid && getLocalTime(&ti, 0)) {
    strftime(b, sizeof(b), "%H:%M", &ti);
    cardText(c, b, 140, 50, &FreeSansBold24pt7b);
    strftime(b, sizeof(b), "%a %d %b", &ti);
    if (!isnan(lastKnownTemp)) {
      size_t n = strlen(b);
      snprintf(b + n, sizeof(b) - n, "    %.0f C", lastKnownTemp);
    }
    cardText(c, b, 140, 86, nullptr);
  }
  JobBox m = { c, 70, 112, 54 };
  m.rect(-10, 96, 180, 8, M_LIGHT);
  drawMascot(m, 16, 18 + (int)(sinf(t / 900.0f) * 2), 14, 14, M_ORANGE, EYES_BLINK);
  for (int i = 0; i < 3; i++) {
    int p = (t / 11 + i * 33) % 100;
    const GFXfont* f = p < 33 ? nullptr : p < 66 ? &FreeSansBold9pt7b : &FreeSansBold12pt7b;
    cardText(c, "z", 198 + p / 4, 132 - p / 3, f);
  }
}


void drawLimitRow(TFT_eSprite& c, int y, const char* name, uint8_t used, uint32_t reset, bool withDay) {
  char b[32];
  cardText(c, name, 20, y, &FreeSansBold9pt7b, ML_DATUM);
  snprintf(b, sizeof(b), "%d%%", used);
  cardText(c, b, 260, y, &FreeSansBold9pt7b, MR_DATUM);
  c.fillRect(20, y + 16, 240, 16, M_LIGHT);
  c.fillRect(20, y + 16, 240 * min<int>(used, 100) / 100, 16, used >= 80 ? M_RED : M_ORANGE);
  if (!reset) return;
  time_t at = reset;
  struct tm ti;
  localtime_r(&at, &ti);
  strftime(b, sizeof(b), withDay ? "resets %a %H:%M" : "resets %H:%M", &ti);
  cardText(c, b, 20, y + 46, nullptr, ML_DATUM);
}

void drawLimitsCard(TFT_eSprite& c) {
  ClaudeUsage u = usageNow();
  cardTop(c, "Claude limits");
  drawLimitRow(c, 62, "5-hour limit", u.hours5, u.hours5Reset, false);
  drawLimitRow(c, 150, "Weekly limit", u.week, u.weekReset, true);
}

void drawLowCard(TFT_eSprite& c, uint32_t t) {
  LowLimit l = lowLimit();
  int left = 100 - min<int>(l.used, 100);
  cardTop(c, left ? "Limit almost used up" : "Limit used up");
  JobBox m = { c, 14, 56, 50 };
  drawMascot(m, 0, 26 + (int)(sinf(t / 500.0f) * 2), 16, 16, M_ORANGE, EYES_TIRED);
  m.rect(132, 20 + (t / 35) % 46, 6, 10, M_BLUE);
  c.fillRect(144, 66, 110, 52, M_TEXT);
  c.fillRect(254, 82, 8, 20, M_TEXT);
  c.fillRect(150, 72, 98, 40, M_PALE);
  if (t % 900 < 600) c.fillRect(150, 72, max(3, 98 * left / 100), 40, M_RED);
  char b[40];
  snprintf(b, sizeof(b), "%d%% left", left);
  cardText(c, b, 199, 142, &FreeSansBold12pt7b);
  if (!l.reset) return;
  cardText(c, l.weekly ? "Weekly limit is full again" : "5-hour limit is full again at", 140, 186, nullptr);
  time_t at = l.reset;
  struct tm ti;
  localtime_r(&at, &ti);
  strftime(b, sizeof(b), l.weekly ? "%a %H:%M" : "%H:%M", &ti);
  cardText(c, b, 140, 211, &FreeSansBold12pt7b);
}

void drawBreakCard(TFT_eSprite& c, uint32_t t, uint32_t minutes) {
  cardTop(c, "Take a break");
  bool sip = t % 4000 < 1300;
  JobBox m = { c, 62, 40, 61 };
  drawMascot(m, 10, 32, 10, sip ? -18 : 8, M_ORANGE, sip ? EYES_HAPPY : t % 3400 < 140 ? EYES_BLINK : EYES_OPEN);
  int x = sip ? 92 : 118, y = sip ? 46 : 72;
  m.rect(x, y, 30, 26, M_WHITE);
  m.rect(x + 30, y + 6, 8, 14, M_WHITE);
  m.rect(x + 3, y + 3, 24, 5, M_BROWN);
  for (int i = 0; i < 3; i++) m.rect(x + 6 + i * 8, y - 8 - (int)((t / 30 + i * 14) % 40) / 2, 3, 6, M_GREY);
  char b[40];
  if (minutes >= 60) snprintf(b, sizeof(b), "You worked %lu h %02lu min", (unsigned long)(minutes / 60), (unsigned long)(minutes % 60));
  else snprintf(b, sizeof(b), "You worked %lu min", (unsigned long)minutes);
  cardText(c, b, 140, 180, &FreeSansBold9pt7b);
  cardText(c, "drink some water, look far away", 140, 206, nullptr);
}

void drawConfetti(TFT_eSprite& c, uint32_t now) {
  static const uint8_t colors[] = {M_YELLOW, M_ORANGE, M_BLUE, M_RED};
  for (int i = 0; i < 26; i++) {
    int y = (int)((now / (14 + i % 5 * 3) + i * 37) % (c.height() + 6)) - 6;
    c.fillRect((i * 53) % (c.width() - 6), y, 6, 6, colors[i % 4]);
  }
}

void drawGoalCard(TFT_eSprite& c, uint32_t t, const YtVideo& v, uint32_t goal) {
  drawConfetti(c, t);
  cardTop(c, "New goal reached!");
  JobBox m = { c, 60, 30, 64 };
  drawMascot(m, 16, 48 - (int)(fabsf(sinf(t / 167.0f)) * 12), -28, -28, M_GREEN, EYES_HAPPY);
  char n[16], b[32];
  cardNumber(goal, n, sizeof(n));
  snprintf(b, sizeof(b), "%s views!", n);
  cardText(c, b, 140, 188, &FreeSansBold18pt7b);
  cardText(c, v.title, 140, 220, nullptr);
}

void drawHeart(TFT_eSprite& c, int x, int y, int u, uint8_t color) {
  c.fillRect(x + u, y, 2 * u, u, color);
  c.fillRect(x + 4 * u, y, 2 * u, u, color);
  c.fillRect(x, y + u, 7 * u, 2 * u, color);
  c.fillRect(x + u, y + 3 * u, 5 * u, u, color);
  c.fillRect(x + 2 * u, y + 4 * u, 3 * u, u, color);
  c.fillRect(x + 3 * u, y + 5 * u, u, u, color);
}

// Petting: the mascot wakes up. A long press brings many more hearts.
void drawPetCard(TFT_eSprite& c, uint32_t t, bool love) {
  int hearts = love ? 9 : 4;
  for (int i = 0; i < hearts; i++) {
    int up = (t / (12 + i % 3 * 4) + i * 61) % 260;
    int x = (love ? 10 + i * 29 : 40 + i * 56) + (int)(sinf(t / 300.0f + i) * 5);
    drawHeart(c, x, 240 - up, i % 2 ? 3 : 4, i % 3 == 1 ? M_ORANGE : M_RED);
  }
  JobBox m = { c, 50, 58, 72 };
  int hop = (int)(fabsf(sinf(t / (love ? 150.0f : 200.0f))) * 14);
  drawMascot(m, 16, 48 - hop, love ? -28 : -10, love ? -28 : (t / 180) % 2 ? -30 : -18, M_ORANGE, EYES_HAPPY);
}

void drawSun(TFT_eSprite& c, int x, int y, int s, uint32_t t) {
  int q = s + 8 + (t / 500) % 2 * 2, d = s + 4;
  c.fillRect(x - s, y - s, 2 * s, 2 * s, M_YELLOW);
  c.fillRect(x - 3, y - q - 3, 6, 6, M_YELLOW); c.fillRect(x - 3, y + q - 3, 6, 6, M_YELLOW);
  c.fillRect(x - q - 3, y - 3, 6, 6, M_YELLOW); c.fillRect(x + q - 3, y - 3, 6, 6, M_YELLOW);
  for (int i = 0; i < 4; i++) c.fillRect(x + (i & 1 ? d : -d) - 2, y + (i & 2 ? d : -d) - 2, 5, 5, M_YELLOW);
}

void drawWeatherCard(TFT_eSprite& c, uint32_t t) {
  Weather w = weatherNow();
  if (!w.known) { cardTop(c, WEATHER_PLACE); cardText(c, "No weather yet", 140, 120, &FreeSansBold9pt7b); return; }
  bool wet = weatherWet(w.code);
  if (wet) for (int i = 0; i < 16; i++) c.fillRect((i * 37) % 130 + 4, 30 + (t / 6 + i * 53) % 122, 3, 9, M_BLUE);
  else if (weatherSunny(w.code)) drawSun(c, 36, 58, 11, t);
  else { c.fillRect(20, 52, 44, 14, M_GREY); c.fillRect(30, 44, 24, 10, M_GREY); }
  cardTop(c, WEATHER_PLACE);
  MascotEyes eyes = wet ? (t % 3400 < 140 ? EYES_BLINK : EYES_OPEN) : EYES_HAPPY;
  JobBox m = { c, 12, 60, 46 };
  drawMascot(m, 16, 46, 0, wet ? -22 : (t / 250) % 2 ? -22 : -12, M_ORANGE, eyes);
  if (wet) {
    m.rect(133, 6, 4, 56, M_DARK);
    m.rect(66, -2, 100, 12, M_RED); m.rect(80, -14, 72, 12, M_RED); m.rect(100, -22, 32, 8, M_RED);
  }
  char b[32];
  snprintf(b, sizeof(b), "%d C", w.now);
  cardText(c, b, 270, 66, &FreeSansBold24pt7b, MR_DATUM);
  cardText(c, weatherWord(w.code), 270, 100, &FreeSansBold9pt7b, MR_DATUM);
  snprintf(b, sizeof(b), "low %d   high %d", w.low[0], w.high[0]);
  cardText(c, b, 270, 122, nullptr, MR_DATUM);
  for (int i = 1; i < 4; i++) {
    int x = 50 + (i - 1) * 90;
    time_t at = time(nullptr) + i * 86400;
    struct tm ti;
    localtime_r(&at, &ti);
    strftime(b, sizeof(b), "%a", &ti);
    cardText(c, b, x, 172, nullptr);
    if (weatherSunny(w.dayCode[i])) drawSun(c, x - 16, 204, 7, t);
    else {
      c.fillRect(x - 28, 198, 24, 10, M_GREY); c.fillRect(x - 23, 193, 14, 6, M_GREY);
      if (weatherWet(w.dayCode[i])) { c.fillRect(x - 24, 211, 3, 6, M_BLUE); c.fillRect(x - 14, 211, 3, 6, M_BLUE); }
    }
    snprintf(b, sizeof(b), "%d", w.high[i]);
    cardText(c, b, x + 14, 204, &FreeSansBold9pt7b);
  }
}

void drawMorningCard(TFT_eSprite& c, uint32_t t) {
  cardText(c, "Good morning!", 140, 26, &FreeSansBold18pt7b);
  drawSun(c, 222, 92, 17, t);
  c.fillRect(0, 144, 280, 3, M_BROWN);
  bool stretch = t % 4200 < 1800;
  JobBox m = { c, 40, 56, 54 };
  drawMascot(m, 10, 24, stretch ? -34 : 6, stretch ? -34 : 6, M_ORANGE, stretch ? EYES_BLINK : EYES_HAPPY);
  char b[48];
  struct tm ti;
  if (sClockValid && getLocalTime(&ti, 0)) {
    strftime(b, sizeof(b), "%A %d %b", &ti);
    cardText(c, b, 140, 164, &FreeSansBold9pt7b);
  }
  Weather w = weatherNow();
  if (w.known) {
    snprintf(b, sizeof(b), "Today: %s, up to %d C", weatherWord(w.dayCode[0]), w.high[0]);
    cardText(c, b, 140, 188, nullptr);
  }
  if (sYtYesterday >= 0) {
    snprintf(b, sizeof(b), "yesterday: +%d video views", sYtYesterday);
    cardText(c, b, 140, 212, nullptr);
  }
}

void drawFocusCard(TFT_eSprite& c, uint32_t t) {
  Focus f = { false, false, 1, 1122 - (t / 1000) % 60 };      // example for /show
  if (sFocusOn) f = focusNow();
  cardTop(c, f.rest ? "Break" : "Focus");
  JobBox m = { c, 14, 58, 44 };
  if (f.rest) drawMascot(m, 0, 26 - (int)(fabsf(sinf(t / 200.0f)) * 10), -24, -24, M_GREEN, EYES_HAPPY);
  else {
    drawMascot(m, 0, 26, 10, 10, M_ORANGE, t % 3400 < 140 ? EYES_BLINK : EYES_OPEN, 2);
    m.rect(8, 18, 112, 10, M_TEXT);      // headphones
    m.rect(2, 34, 14, 26, M_TEXT);
    m.rect(112, 34, 14, 26, M_TEXT);
  }
  char b[32];
  snprintf(b, sizeof(b), "%lu:%02lu", (unsigned long)(f.left / 60), (unsigned long)(f.left % 60));
  cardText(c, b, 196, 88, &FreeSansBold24pt7b);
  snprintf(b, sizeof(b), "round %d of %d", f.round + 1, FOCUS_ROUNDS);
  cardText(c, b, 196, 124, nullptr);
  int total = f.rest ? 5 : 25, gone = total - (int)((f.left + 59) / 60), w = 250 / total;
  for (int i = 0; i < total; i++) {
    bool on = i < gone || (i == gone && t % 1000 < 500);
    c.fillRect(15 + i * w, 166, w - 2, 22, on ? (f.rest ? M_GREEN : M_ORANGE) : M_LIGHT);
  }
  cardText(c, f.rest ? "stand up and stretch" : f.round == FOCUS_ROUNDS - 1 ? "the last round" : "then a 5 minute break", 140, 212, nullptr);
}

void drawDayCard(TFT_eSprite& c, uint32_t t) {
  cardTop(c, "Your day");
  JobBox m = { c, 8, 64, 40 };
  drawMascot(m, 0, 26 - (int)(fabsf(sinf(t / 300.0f)) * 6), -22, -22, M_GREEN, EYES_HAPPY);
  DayStats d = dayNow();
  YtWeek week = ytWeekNow();
  uint32_t views = week.day == dayNumber() ? max(week.gain[6], (int32_t)0) : 0;
  char b[24];
  auto row = [&](int i, uint8_t color, const char* name, const char* value) {
    int y = 52 + i * 42;
    c.fillRect(108, y - 14, 5, 32, color);
    cardText(c, name, 120, y - 8, nullptr, ML_DATUM);
    cardText(c, value, 120, y + 11, &FreeSansBold12pt7b, ML_DATUM);
  };
  auto span = [&](uint32_t minutes) {
    if (minutes >= 60) snprintf(b, sizeof(b), "%lu h %02lu", (unsigned long)(minutes / 60), (unsigned long)(minutes % 60));
    else snprintf(b, sizeof(b), "%lu min", (unsigned long)minutes);
  };
  snprintf(b, sizeof(b), "%lu", (unsigned long)d.jobs);
  row(0, M_ORANGE, "Claude jobs done", b);
  span(d.minutes);
  row(1, M_BLUE, "Time with Claude", b);
  snprintf(b, sizeof(b), "+%lu", (unsigned long)views);
  row(2, M_RED, "Video views", b);
  span(d.longest);
  row(3, M_GREEN, "Longest without a break", b);
  cardText(c, "Good work! Time to rest.", 140, 224, nullptr);
}

void drawRoomCard(TFT_eSprite& c, uint32_t t, bool hot) {
  if (!hot) for (int i = 0; i < 12; i++) c.fillRect((i * 47) % 274, 28 + (t / 22 + i * 41) % 120, 4, 4, M_WHITE);
  cardTop(c, hot ? "It is hot in here" : "It is cold in here");
  int shiver = hot ? 0 : (t / 60) % 2 ? 1 : -1;
  JobBox m = { c, 60 + shiver, 44, 61 };
  if (hot) {
    drawMascot(m, 16, 30, 14, 14, M_ORANGE, EYES_TIRED);
    m.rect(136, 20 + (t / 35) % 50, 6, 10, M_BLUE);
    m.rect(6, 34 + (t / 45) % 46, 6, 10, M_BLUE);
    m.rect(150, 60, 4, 44, M_DARK);
    if ((t / 120) % 2) m.rect(138, 40, 28, 8, M_GREY); else m.rect(148, 30, 8, 28, M_GREY);
  } else {
    drawMascot(m, 16, 30, 8, 8, M_ORANGE, t % 3400 < 140 ? EYES_BLINK : EYES_OPEN);
    m.rect(30, 78, 100, 14, M_RED);
    m.rect(108, 92, 16, 24, M_RED);
    for (int i = 0; i < 3; i++) m.rect(36 + i * 24, 82, 8, 6, M_WHITE);
  }
  char b[16];
  snprintf(b, sizeof(b), "%.0f C", isnan(lastKnownTemp) ? 0.0f : lastKnownTemp);
  cardText(c, b, 140, 176, &FreeSansBold24pt7b);
  cardText(c, hot ? "open a window, drink water" : "close the window, get a jacket", 140, 212, nullptr);
}

void drawCountCard(TFT_eSprite& c, uint32_t t) {
  static const uint8_t colors[] = {M_YELLOW, M_RED, M_BLUE};
  static const int16_t xs[] = {46, 140, 232}, ys[] = {74, 46, 82};
  for (int i = 0; i < 3; i++) {
    int p = (t / 16 + i * 33) % 100;
    if (p > 75) continue;
    for (int a = 0; a < 12; a++) {
      float q = a * PI / 6;
      int s = p < 45 ? 5 : 3;
      c.fillRect(xs[i] + (int)(cosf(q) * p * 0.46f) - 2, ys[i] + (int)(sinf(q) * p * 0.46f) - 2, s, s, colors[i]);
    }
  }
  int hop = (int)(fabsf(sinf(t / 260.0f)) * 8);
  JobBox m = { c, 76, 66, 51 };
  drawMascot(m, 16, 26 - hop, -26, -26, M_ORANGE, EYES_HAPPY);
  m.rect(64, -hop, 32, 26, M_YELLOW);
  m.rect(72, -14 - hop, 16, 14, M_RED);
  Countdown n;
  int days = 0;
  if (!countNow(n, days)) return;
  char b[48];
  if (days) snprintf(b, sizeof(b), days == 1 ? "%d day" : "%d days", days); else strlcpy(b, "Today!", sizeof(b));
  cardText(c, b, 140, 176, &FreeSansBold24pt7b);
  if (days) snprintf(b, sizeof(b), "until %s", n.name); else strlcpy(b, n.name, sizeof(b));
  cardText(c, b, 140, 212, &FreeSansBold9pt7b);
}

// Short numbers for the small boxes: 1,158  12.3K  1.2M
void cardShort(uint32_t v, char* out, size_t n) {
  if (v < 10000) cardNumber(v, out, n);
  else if (v < 1000000) snprintf(out, n, "%.1fK", v / 100 / 10.0f);
  else snprintf(out, n, "%.1fM", v / 100000 / 10.0f);
}

void drawChannelCard(TFT_eSprite& c, uint32_t t) {
  cardTop(c, YT_NAME);
  JobBox m = { c, 8, 40, 36 };
  drawMascot(m, 0, 18 - (int)(fabsf(sinf(t / 350.0f)) * 5), -10, -22, M_ORANGE, t % 3400 < 140 ? EYES_BLINK : EYES_OPEN);
  m.rect(116, -4, 43, 31, M_RED);                       // play button
  for (int i = 0; i < 5; i++) m.rect(133 + i * 2, 4 + i, 3, 15 - i * 2, M_WHITE);
  char b[48], n[16], w[16];
  cardShort(sChannel.subs, n, sizeof(n));
  cardText(c, sChannel.goal ? n : "...", 196, 64, &FreeSansBold24pt7b);
  cardText(c, sChannel.subs == 1 ? "subscriber" : "subscribers", 196, 98, nullptr);
  const uint32_t values[] = {sYtViews, sChannel.videos, sYtLikes};
  const char* const names[] = {"views", "videos", "likes"};
  const uint8_t colors[] = {M_BLUE, M_ORANGE, M_RED};
  for (int i = 0; i < 3; i++) {
    int x = 8 + i * 90;
    c.fillRect(x, 122, 84, 64, M_WHITE);
    c.fillRect(x, 122, 84, 5, colors[i]);
    cardShort(values[i], n, sizeof(n));
    cardText(c, n, x + 42, 146, &FreeSansBold12pt7b, MC_DATUM, M_DARK);
    cardText(c, names[i], x + 42, 172, nullptr, MC_DATUM, M_DARK);
  }
  YtWeek week = ytWeekNow();
  uint32_t sum = 0;
  for (int32_t g : week.gain) if (g > 0) sum += g;
  cardShort(week.gain[6] > 0 ? week.gain[6] : 0, n, sizeof(n));
  cardShort(sum, w, sizeof(w));
  snprintf(b, sizeof(b), "views today: +%s   7 days: +%s", n, w);
  cardText(c, b, 140, 212, nullptr);
}

// The mascot walks from 0 to the next subscriber goal.
void drawSubsCard(TFT_eSprite& c, uint32_t t, bool party) {
  uint32_t subs = sChannel.subs, goal = sChannel.goal ? sChannel.goal : 10;
  if (party) subs = goal = sSubsPartyGoal ? (uint32_t)sSubsPartyGoal : goal;
  if (party) drawConfetti(c, t);
  char b[48], n[16];
  cardShort(goal, n, sizeof(n));
  snprintf(b, sizeof(b), party ? "%s subscribers!" : "Road to %s subscribers", n);
  cardTop(c, b);
  int done = 240 * min(subs, goal) / goal;
  c.fillRect(20, 140, 240, 10, M_LIGHT);
  c.fillRect(20, 140, done, 10, M_GREEN);
  for (int i = 0; i <= 10; i++) c.fillRect(19 + i * 24, 136, 3, 18, i * 24 <= done ? M_GREEN : M_GREY);
  c.fillRect(258, 78, 3, 62, M_TEXT);                    // the flag
  c.fillRect(228, 78, 30, 20, (t / 400) % 2 ? M_RED : M_YELLOW);
  JobBox m = { c, constrain(20 + done - 32, 4, 190), 88 - (int)(fabsf(sinf(t / 200.0f)) * (party ? 16 : 6)), 32 };
  drawMascot(m, 0, 24, party ? -26 : -14, party ? -26 : -14, M_ORANGE, EYES_HAPPY);
  cardShort(subs, n, sizeof(n));
  cardText(c, n, party ? 140 : done < 110 ? 150 : 60, 62, &FreeSansBold24pt7b);
  uint32_t left = goal - min(subs, goal);
  if (party) strlcpy(b, "You did it!", sizeof(b));
  else { cardNumber(left, n, sizeof(n)); snprintf(b, sizeof(b), "%s more to go", n); }
  cardText(c, b, 140, 182, &FreeSansBold12pt7b);
  cardShort(sYtViews, n, sizeof(n));
  snprintf(b, sizeof(b), "%s views from %lu videos", n, (unsigned long)sChannel.videos);
  cardText(c, b, 140, 212, nullptr);
}

void drawQuestionCard(TFT_eSprite& c, uint32_t t) {
  cardTop(c, "But why?");
  JobBox m = { c, 8, 62, 42 };
  drawMascot(m, 0, 24, 0, -26, M_ORANGE, t % 3400 < 140 ? EYES_BLINK : EYES_OPEN, 4);
  cardText(c, "?", 104, 58 - (int)(fabsf(sinf(t / 400.0f)) * 5), &FreeSansBold24pt7b, MC_DATUM, M_BLUE);
  c.fillRect(120, 40, 152, 112, M_WHITE);
  c.fillRect(110, 98, 12, 10, M_WHITE);
  // The question in up to 4 lines, centered in the bubble.
  c.setFreeFont(&FreeSansBold9pt7b);
  String rest = questionToday(), line[4];
  int n = 0;
  while (rest.length() && n < 4) {
    String now = rest;
    while (c.textWidth(now) > 142 && now.lastIndexOf(' ') > 0) now = now.substring(0, now.lastIndexOf(' '));
    rest = rest.substring(now.length());
    rest.trim();
    line[n++] = now;
  }
  for (int i = 0; i < n; i++) cardText(c, line[i].c_str(), 196, 96 - (n - 1) * 12 + i * 24, &FreeSansBold9pt7b, MC_DATUM, M_DARK);
  cardText(c, "an idea for your next video", 140, 180, nullptr);
  c.fillRect(40, 198, 200, 2, M_LIGHT);
  cardText(c, "a new question every day", 140, 216, nullptr);
}

int minuteNow() {
  struct tm ti;
  return sClockValid && getLocalTime(&ti, 0) ? ti.tm_hour * 60 + ti.tm_min : -1;
}

bool sunIsUp() {
  Weather w = weatherNow();
  int m = minuteNow();
  return w.sunDown > w.sunUp && m >= w.sunUp && m < w.sunDown;
}

void drawSunCard(TFT_eSprite& c, uint32_t t) {
  cardTop(c, "Sun and moon");
  Weather w = weatherNow();
  int m = minuteNow();
  if (w.sunDown <= w.sunUp || m < 0) { cardText(c, "No sun times yet", 140, 120, &FreeSansBold9pt7b); return; }
  bool day = m >= w.sunUp && m < w.sunDown;
  int night = 1440 - (w.sunDown - w.sunUp);
  float q = day ? (float)(m - w.sunUp) / (w.sunDown - w.sunUp)
                : (float)((m - w.sunDown + 1440) % 1440) / night;
  auto at = [](float p, int& x, int& y) {
    float a = PI * (1 - p);
    x = 140 + (int)(cosf(a) * 112);
    y = 146 - (int)(sinf(a) * 98);
  };
  int x, y;
  if (!day) for (int i = 0; i < 12; i++) c.fillRect((i * 71) % 270 + 4, 34 + (i * 43) % 84, 2, 2, M_TEXT);
  for (int i = 0; i <= 16; i++) { at(i / 16.0f, x, y); c.fillRect(x - 1, y - 1, 3, 3, M_GREY); }
  at(q, x, y);
  if (day) {
    c.fillRect(x - 11, y - 11, 22, 22, M_YELLOW);
    c.fillRect(x - 3, y - 20, 6, 6, M_YELLOW); c.fillRect(x - 3, y + 14, 6, 6, M_YELLOW);
    c.fillRect(x - 20, y - 3, 6, 6, M_YELLOW); c.fillRect(x + 14, y - 3, 6, 6, M_YELLOW);
  } else {
    c.fillRect(x - 10, y - 10, 20, 20, M_WHITE);
    c.fillRect(x - 5, y - 6, 5, 5, M_LIGHT);
    c.fillRect(x + 3, y + 2, 4, 4, M_LIGHT);
  }
  c.fillRect(0, 158, 280, 4, M_GREEN);
  JobBox b = { c, 96, 108, 40 };
  drawMascot(b, 6, 0, 8, 8, M_ORANGE, day && t % 3400 >= 140 ? EYES_OPEN : EYES_BLINK, (x - 140) / 28);
  char s[40];
  snprintf(s, sizeof(s), "up %02d:%02d", w.sunUp / 60, w.sunUp % 60);
  cardText(c, s, 12, 184, &FreeSansBold9pt7b, ML_DATUM);
  snprintf(s, sizeof(s), "down %02d:%02d", w.sunDown / 60, w.sunDown % 60);
  cardText(c, s, 268, 184, &FreeSansBold9pt7b, MR_DATUM);
  int left = 22 * 60 - m;                 // Pogo sleeps from 22:00
  if (left <= 0 || m < 7 * 60) strlcpy(s, "time to sleep", sizeof(s));
  else if (left < 60) snprintf(s, sizeof(s), "%d min left until sleep time", left);
  else snprintf(s, sizeof(s), "%d h left until sleep time", left / 60);
  cardText(c, s, 140, 216, nullptr);
}

void drawLevelCard(TFT_eSprite& c, uint32_t t, bool up) {
  static const uint8_t colors[] = {M_YELLOW, M_ORANGE, M_BLUE};
  if (up) for (int i = 0; i < 14; i++) c.fillRect((i * 59) % 270, 170 - (int)((t / 18 + i * 31) % 150), 5, 5, colors[i % 3]);
  cardTop(c, up ? "Level up!" : PET_NAME);
  uint32_t jobs = sAllJobs, level = levelFor(jobs), from = levelStart(level), to = levelStart(level + 1);
  int hop = up ? (int)(fabsf(sinf(t / 230.0f)) * 10) : 0;
  JobBox m = { c, 60, 46, 61 };
  drawMascot(m, 16, 30 - hop, up ? -24 : 4, up ? -24 : (t / 250) % 2 ? -20 : -12, M_ORANGE, EYES_HAPPY);
  m.rect(48, 14 - hop, 64, 12, M_YELLOW);
  for (int x : {48, 74, 100}) m.rect(x, 2 - hop, 12, 14, M_YELLOW);
  char b[48];
  snprintf(b, sizeof(b), "Level %lu", (unsigned long)level);
  cardText(c, b, 140, 160, &FreeSansBold18pt7b);
  c.fillRect(30, 190, 220, 12, M_LIGHT);
  c.fillRect(30, 190, 220 * (jobs - from) / (to - from), 12, M_GREEN);
  uint32_t left = to - jobs;
  snprintf(b, sizeof(b), "%lu more %s to level %lu", (unsigned long)left, left == 1 ? "job" : "jobs", (unsigned long)(level + 1));
  cardText(c, b, 140, 220, nullptr);
}

void showCard(Card card, uint32_t howLong, bool urgent) {
  TFT_eSprite c(&tft);
  c.setColorDepth(4);
  if (!c.createSprite(280, 240)) { delay(100); return; }

  bool dark = card == CARD_SLEEP || (card == CARD_SUN && !sunIsUp()) || card == CARD_COUNT || isSleepZone();
  auto rgb = [](int r, int g, int b) { return tft.color565(r, g, b); };
  uint16_t bg = rgb(240, 238, 230);
  if (dark) bg = rgb(38, 38, 36);
  else if (card == CARD_LOW) bg = rgb(248, 228, 196);
  else if (card == CARD_BREAK) bg = rgb(207, 224, 240);
  else if (card == CARD_GOAL || card == CARD_SUBSPARTY) bg = rgb(207, 227, 191);
  else if (card == CARD_PET || card == CARD_LOVE) bg = rgb(250, 221, 216);
  else if (card == CARD_WEATHER) bg = rgb(214, 227, 236);
  else if (card == CARD_MORNING) bg = rgb(251, 233, 192);
  else if (card == CARD_COLD) bg = rgb(211, 228, 243);
  else if (card == CARD_HOT) bg = rgb(246, 211, 184);
  else if (card == CARD_QUESTION) bg = rgb(249, 223, 160);
  else if (card == CARD_SUN) bg = rgb(207, 224, 240);
  else if (card == CARD_LEVEL || card == CARD_LEVELUP) bg = rgb(207, 227, 191);
  uint16_t palette[16] = {
    bg, rgb(217, 119, 87), rgb(20, 20, 19), rgb(119, 117, 110), dark ? rgb(80, 80, 76) : rgb(205, 202, 190),
    rgb(240, 180, 40), rgb(94, 143, 69), rgb(90, 145, 205), rgb(205, 60, 50), rgb(205, 60, 50),
    dark ? rgb(240, 238, 230) : rgb(20, 20, 19), TFT_WHITE, rgb(138, 90, 51), dark ? rgb(60, 60, 57) : rgb(251, 233, 192)
  };
  c.createPalette(palette, 16);

  uint32_t minutes = sBreakMinutes ? sBreakMinutes : 90;
  YtVideo goalVideo = {};
  uint32_t goal = sYtParty >= 0 ? sYtPartyGoal : 1000;
  ytGet(sYtParty >= 0 ? sYtParty : 0, goalVideo);
  ClaudeState before = claudeView().state;
  bool petted = card == CARD_PET || card == CARD_LOVE;
  bool asked = urgent;
  bool once = card == CARD_MORNING || card == CARD_DAY;
  bool extra = sExtraNow;
  bool alsoWhileWorking = (urgent && !(once && before == CL_IDLE)) || petted || card == CARD_FOCUS;
  sCardNow = card;
  sCardTakesTap = urgent;
  sCardTap = false;
  uint32_t start = millis(), demo = sDemoAt;
  while (millis() - start < howLong && !touchActionPending() && !sCardTap) {
    handleTouch();
    tickHappiness();
    readSensors();
    ClaudeState state = claudeView().state;
    if (alsoWhileWorking ? state == CL_WAITING && before != CL_WAITING
                         : state != CL_IDLE && !(extra && calm(state))) break;
    if (sCardAsked != CARD_NONE || (demoOn() && sDemoAt != demo)) break;
    if (!alsoWhileWorking && !once && cardIsDue()) break;
    if (card == CARD_FOCUS && !asked && !sFocusOn) break;
    uint32_t t = millis();
    c.fillSprite(M_BG);
    switch (card) {
      case CARD_SLEEP:  drawSleepCard(c, t); break;
      case CARD_CHANNEL: drawChannelCard(c, t); break;
      case CARD_LIMITS: drawLimitsCard(c); break;
      case CARD_LOW:    drawLowCard(c, t); break;
      case CARD_BREAK:  drawBreakCard(c, t, minutes); break;
      case CARD_GOAL:   drawGoalCard(c, t, goalVideo, goal); break;
      case CARD_PET:    drawPetCard(c, t, false); break;
      case CARD_LOVE:   drawPetCard(c, t, true); break;
      case CARD_WEATHER: drawWeatherCard(c, t); break;
      case CARD_MORNING: drawMorningCard(c, t); break;
      case CARD_FOCUS:  drawFocusCard(c, t); break;
      case CARD_DAY:    drawDayCard(c, t); break;
      case CARD_COLD:   drawRoomCard(c, t, false); break;
      case CARD_HOT:    drawRoomCard(c, t, true); break;
      case CARD_COUNT:  drawCountCard(c, t); break;
      case CARD_SUBS:   drawSubsCard(c, t, false); break;
      case CARD_SUBSPARTY: drawSubsCard(c, t, true); break;
      case CARD_QUESTION: drawQuestionCard(c, t); break;
      case CARD_SUN:    drawSunCard(c, t); break;
      case CARD_LEVEL:  drawLevelCard(c, t, false); break;
      case CARD_LEVELUP: drawLevelCard(c, t, true); break;
      default: break;
    }
    c.pushSprite(0, 0);
    delay(5);
  }
  c.deleteSprite();
  sCardTakesTap = false;
  sCardNow = CARD_NONE;
}

bool showDueCard() {
  Card card = cardDue();
  if (card == CARD_NONE) return false;
  bool asked = sCardAsked != CARD_NONE;
  sCardAsked = CARD_NONE;        // a new wish during this card is kept
  bool once = card == CARD_MORNING || card == CARD_DAY;
  showCard(card, asked ? 10000 : once ? 300000 : card == CARD_BREAK ? 30000 : 15000, true);
  // Only now it counts as seen. A chat that needs you may have cut it short.
  if (asked) return true;
  if (card == CARD_LOW) sLowWarned = lowKey(lowLimit());
  else if (card == CARD_BREAK) sBreakMinutes = 0;
  else if (card == CARD_GOAL) sYtParty = -1;
  else if (card == CARD_SUBSPARTY) sSubsParty = false;
  else if (card == CARD_LEVELUP) sLevelUp = false;
  else if (once) onceDone(card == CARD_MORNING);
  else sRoomShownAt = millis();
  return true;
}

// The focus timer stays on screen, only a chat that needs you comes first.
bool showFocus() {
  if (!sFocusOn || demoOn() || claudeView().state == CL_WAITING) return false;
  if (focusNow().over) {
    sFocusOn = false;
    sBreakMinutes = FOCUS_ROUNDS * 25;
    return true;
  }
  showCard(CARD_FOCUS, 60000, false);
  return true;
}

// The extra screens take turns. Returns false when none has anything to show.
bool showExtraCard() {
  static const uint8_t turns[] = {CARD_SUN, CARD_CHANNEL, CARD_WEATHER, CARD_LEVEL, CARD_SUBS, CARD_QUESTION, CARD_LIMITS, CARD_COUNT};
  static uint8_t turn = 0;
  bool working = claudeView().state != CL_IDLE;
  YtVideo v;
  Countdown count;
  int days;
  for (size_t tries = 0; tries < sizeof(turns); tries++) {
    Card card = (Card)turns[turn++ % sizeof(turns)];
    if (card == CARD_CHANNEL && (!sChannel.goal || !ytGet(0, v))) continue;
    if (card == CARD_SUBS && !sChannel.goal) continue;
    if (card == CARD_WEATHER && !weatherNow().known) continue;
    if (card == CARD_SUN && !weatherNow().sunUp) continue;
    if (card == CARD_QUESTION && !dayNumber()) continue;
    if (card == CARD_COUNT && !countNow(count, days)) continue;
    if (card == CARD_LIMITS) {
      if (working || !usageNow().known) continue;   // the Claude screen has the bars already
      if (lowLimit().low) card = CARD_LOW;
    }
    showCard(card, 12000, false);
    return true;
  }
  return false;
}

bool showExtraWhileWorking() {
  if (!extraDue()) return false;
  sExtraNow = true;
  bool shown = showExtraCard();
  sExtraNow = false;
  sExtraAt = millis();
  return shown;
}

// While nothing runs the mascot sleeps next to a big clock. In the daytime an
// extra screen comes by every minute.
void showQuietCard() {
  static bool extra = true;
  extra = !extra;
  if (extra && !isSleepZone() && showExtraCard()) return;
  showCard(CARD_SLEEP, 60000, false);
}
