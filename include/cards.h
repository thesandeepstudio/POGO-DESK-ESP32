// Extra screens with the mascot: sleeping clock, video views, limits, break.
// Included by main.cpp after the mascot drawing code.
#pragma once

enum Card : uint8_t { CARD_NONE, CARD_SLEEP, CARD_VIDEO, CARD_LIMITS, CARD_LOW, CARD_BREAK, CARD_GOAL, CARD_PET, CARD_LOVE };
const char* const kCardNames[] = {"none", "sleep", "video", "limits", "low", "break", "goal", "pet", "love"};
const int kCardCount = 9;

volatile uint8_t sCardAsked = CARD_NONE;   // /show?card=... asks for one
volatile uint8_t sCardNow = CARD_NONE;     // on screen now, for the web page
bool sCardTap = false, sCardTakesTap = false;
int sCardVideo = 0;

// --- Break reminder: counts from the messages you send to Claude ---
const uint64_t BREAK_AFTER_MS = 90ULL * 60000ULL;
const uint64_t BREAK_GAP_MS = 25ULL * 60000ULL;   // a pause this long is a break
static uint64_t sWorkStart = 0, sWorkLast = 0;
static volatile uint32_t sBreakMinutes = 0;       // not 0 = a reminder is due

void noteWork(uint64_t stamp) {
  if (stamp <= sWorkLast) return;
  if (stamp - sWorkLast > BREAK_GAP_MS) sWorkStart = stamp;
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

// A card that should come up by itself, also while Claude works.
Card cardDue() {
  if (sCardAsked != CARD_NONE) return (Card)sCardAsked;
  if (claudeView().state == CL_WAITING) return CARD_NONE;   // that is more important
  LowLimit l = lowLimit();
  if (l.low && lowKey(l) != sLowWarned) return CARD_LOW;
  if (sBreakMinutes) return CARD_BREAK;
  if (sYtParty >= 0) return CARD_GOAL;
  return CARD_NONE;
}

bool cardIsDue() { return cardDue() != CARD_NONE; }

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

void drawVideoCard(TFT_eSprite& c, uint32_t t) {
  cardTop(c, YT_NAME);
  YtVideo v;
  if (!ytGet(sCardVideo, v)) { cardText(c, "No numbers yet", 140, 120, &FreeSansBold9pt7b); return; }
  JobBox m = { c, 14, 52, 46 };
  drawMascot(m, 0, 30 - (int)(fabsf(sinf(t / 200.0f)) * 8), -20, -20, M_ORANGE, EYES_HAPPY);
  char n[16], b[40];
  cardWrap(c, v.title, 126, 48, 146);
  cardNumber(v.views, n, sizeof(n));
  cardText(c, n, 126, 98, &FreeSansBold18pt7b, ML_DATUM);
  cardNumber(v.today, n, sizeof(n));
  snprintf(b, sizeof(b), "views    today: +%s", n);
  cardText(c, b, 126, 130, nullptr, ML_DATUM);
  cardNumber(v.goal, n, sizeof(n));
  snprintf(b, sizeof(b), "Next goal: %s", n);
  cardText(c, b, 14, 184, nullptr, ML_DATUM);
  c.fillRect(14, 200, 252, 14, M_LIGHT);
  c.fillRect(14, 200, (int)(252.0f * v.views / v.goal), 14, M_ORANGE);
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

void showCard(Card card, uint32_t howLong, bool urgent) {
  TFT_eSprite c(&tft);
  c.setColorDepth(4);
  if (!c.createSprite(280, 240)) { delay(100); return; }

  bool dark = card == CARD_SLEEP || isSleepZone();
  auto rgb = [](int r, int g, int b) { return tft.color565(r, g, b); };
  uint16_t bg = rgb(240, 238, 230);
  if (dark) bg = rgb(38, 38, 36);
  else if (card == CARD_LOW) bg = rgb(248, 228, 196);
  else if (card == CARD_BREAK) bg = rgb(207, 224, 240);
  else if (card == CARD_GOAL) bg = rgb(207, 227, 191);
  else if (card == CARD_PET || card == CARD_LOVE) bg = rgb(250, 221, 216);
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
  bool alsoWhileWorking = urgent || petted;
  sCardNow = card;
  sCardTakesTap = urgent;
  sCardTap = false;
  uint32_t start = millis();
  while (millis() - start < howLong && !touchActionPending() && !sCardTap) {
    handleTouch();
    tickHappiness();
    readSensors();
    ClaudeState state = claudeView().state;
    if (alsoWhileWorking ? state == CL_WAITING && before != CL_WAITING : state != CL_IDLE) break;
    if (sCardAsked != CARD_NONE) break;
    if (!alsoWhileWorking && cardDue() != CARD_NONE) break;
    uint32_t t = millis();
    c.fillSprite(M_BG);
    switch (card) {
      case CARD_SLEEP:  drawSleepCard(c, t); break;
      case CARD_VIDEO:  drawVideoCard(c, t); break;
      case CARD_LIMITS: drawLimitsCard(c); break;
      case CARD_LOW:    drawLowCard(c, t); break;
      case CARD_BREAK:  drawBreakCard(c, t, minutes); break;
      case CARD_GOAL:   drawGoalCard(c, t, goalVideo, goal); break;
      case CARD_PET:    drawPetCard(c, t, false); break;
      case CARD_LOVE:   drawPetCard(c, t, true); break;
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
  showCard(card, asked ? 10000 : card == CARD_BREAK ? 30000 : 15000, true);
  // Only now it counts as seen. A chat that needs you may have cut it short.
  if (asked) return true;
  if (card == CARD_LOW) sLowWarned = lowKey(lowLimit());
  else if (card == CARD_BREAK) sBreakMinutes = 0;
  else if (card == CARD_GOAL) sYtParty = -1;
  return true;
}

// While nothing runs the mascot sleeps next to a big clock. In the daytime the
// video numbers and the limits come by for a moment.
void showQuietCard() {
  static uint8_t turn = 0;
  YtVideo v;
  uint8_t now = turn++ % 4;
  if (!isSleepZone()) {
    if (now == 1 && ytGet(0, v)) {
      sCardVideo = (sCardVideo + 1) % sYtCount;
      showCard(CARD_VIDEO, 12000, false);
      return;
    }
    if (now == 3 && usageNow().known) {
      showCard(lowLimit().low ? CARD_LOW : CARD_LIMITS, 10000, false);
      return;
    }
  }
  showCard(CARD_SLEEP, 60000, false);
}
