// Five short screens that come by themselves: the limit is full again, a new
// subscriber, umbrella tomorrow, Wi-Fi is gone, sunset soon.
// Included by cards.h, after the drawing helpers.
#pragma once

bool isMoment(Card card) { return card >= CARD_LIMITFULL && card <= CARD_SUNSET; }

// --- When ---

// A limit that was 80% used or more, and its reset time has passed since. Only with
// numbers the PC sent after the start, so a restart shows nothing.
struct LimitWatch { uint32_t armed, done; bool due; };
LimitWatch sWatch5 = {}, sWatchWeek = {};

void limitWatch(LimitWatch& w, uint8_t used, uint32_t reset, uint8_t other) {
  uint32_t now = (uint32_t)time(nullptr);
  // The PC's reset time can move a little: the same reset must not count twice.
  if (used >= 80 && reset > now && (!w.done || reset > w.done + 1800)) w.armed = reset;
  if (w.armed && now >= w.armed) { w.done = w.armed; w.armed = 0; w.due = true; }
  // Old news after an hour, or when there is nothing to be happy about.
  if (w.due && (now > w.done + 3600 || used >= 80 || other >= 100)) w.due = false;
}

bool limitFullDue() {
  if (!sUsageGotAt || !sClockValid) return false;
  ClaudeUsage u = usageNow();
  limitWatch(sWatch5, u.hours5, u.hours5Reset, u.week);
  limitWatch(sWatchWeek, u.week, u.weekReset, u.hours5);
  return (sWatch5.due || sWatchWeek.due) && !homeOn();
}

bool umbrellaDue() {
  Weather w = weatherNow();
  return hourNow() >= 18 && sUmbrellaDay != dayNumber() && w.known &&
         millis() - sWeatherAt < 2 * 3600000UL && weatherWet(w.dayCode[1]);
}

int sunsetMinutes() { return weatherNow().sunDown - minuteNow(); }

bool sunsetDue() {
  int left = sunsetMinutes();
  return weatherNow().sunDown && minuteNow() >= 0 && sSunsetDay != dayNumber() && left >= 1 && left <= 5;
}

const uint32_t WIFI_GONE_MS = 3 * 60000UL;
uint32_t sWifiLostAt = 0;                // 0 = connected

bool wifiGone() {
  if (WiFi.status() == WL_CONNECTED) sWifiLostAt = 0;
  else if (!sWifiLostAt) sWifiLostAt = max<uint32_t>(millis(), 1);
  return sWifiLostAt && millis() - sWifiLostAt >= WIFI_GONE_MS;
}

// --- Drawing ---

void momentPalette(Card card, uint16_t* palette) {
  auto paint = [&](uint8_t i, uint32_t rgb) { palette[i] = tft.color24to16(rgb); };
  paint(M_TEXT, 0x2B2522);
  paint(M_RED, 0xD8453C);
  paint(M_YELLOW, 0xFFC247);             // confetti
  paint(M_BLUE, 0x5B8DEF);
  paint(M_GREEN, 0x6FD08C);
  paint(M_PALE, 0xE86A8A);
  if (card == CARD_LIMITFULL) {
    paint(M_BG, 0x23304F);
    paint(M_LIGHT, 0x3A4870);
  } else if (card == CARD_NEWSUB) {
    paint(M_BG, 0xFDE2DD);
  } else if (card == CARD_UMBRELLA) {
    paint(M_BG, 0x5F7891);
    paint(M_BLUE, 0x8FC1E8);             // rain
  } else if (card == CARD_NOWIFI) {
    paint(M_BG, 0xDFE2EA);
    paint(M_GREY, 0x8A8F9C);
    paint(M_LIGHT, 0xC3C8D4);
  } else {
    paint(M_BG, 0xF59A5A);
    paint(M_RED, 0xC9637A);              // the sky, top
    paint(M_PALE, 0xE67F63);             // the sky, below
    paint(M_YELLOW, 0xFFE08A);
    paint(M_GREY, 0x5A4668);             // hills
    paint(M_GROUND, 0x3B2F4A);
  }
}

// x = center, feet = the ground, k = size in 64ths.
void momentMascot(TFT_eSprite& c, int x, int feet, int k, int arms, MascotEyes eyes) {
  JobBox m = { c, x - k, feet - 80 * k / 64, k };
  drawMascot(m, 0, 0, arms, arms, M_ORANGE, eyes);
}

void momentConfetti(TFT_eSprite& c, uint32_t e) {
  static const uint8_t colors[] = {M_YELLOW, M_BLUE, M_GREEN, M_PALE};
  for (int i = 0; i < 26; i++) c.fillRect(i * 61 % 280, (i * 37 + e * 60 / 1000) % 240, 6, 6, colors[i % 4]);
}

void thickLine(TFT_eSprite& c, float x1, float y1, float x2, float y2, float width, uint8_t color) {
  float len = sqrtf((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1));
  float dx = -(y2 - y1) / len * width / 2, dy = (x2 - x1) / len * width / 2;
  c.fillTriangle(roundf(x1 + dx), roundf(y1 + dy), roundf(x1 - dx), roundf(y1 - dy), roundf(x2 + dx), roundf(y2 + dy), color);
  c.fillTriangle(roundf(x1 - dx), roundf(y1 - dy), roundf(x2 - dx), roundf(y2 - dy), roundf(x2 + dx), roundf(y2 + dy), color);
}

void topHalf(TFT_eSprite& c, int x, int y, int r, uint8_t color) {
  for (int i = 0; i < r; i++) {
    int w = (int)sqrtf(r * r - i * i);
    c.drawFastHLine(x - w, y - i - 1, 2 * w, color);
  }
}

void drawLimitFullCard(TFT_eSprite& c, uint32_t e) {
  uint32_t t = e % 4000;
  int percent = min<uint32_t>(t / 20, 100);
  momentConfetti(c, e);
  c.fillRect(50, 60, 180, 30, M_LIGHT);
  c.fillRect(54, 64, 172 * percent / 100, 22, M_GREEN);
  momentMascot(c, 140, 195 - (int)(fabsf(sinf(t / 200.0f)) * 14), 70, -28, EYES_HAPPY);
  cardText(c, "Limit is full again!", 140, 40, &FreeSansBold12pt7b, MC_DATUM, M_WHITE);
  char b[8];
  snprintf(b, sizeof(b), "%d%%", percent);
  cardText(c, b, 140, 75, &FreeSansBold9pt7b, MC_DATUM, M_WHITE);
}

void drawNewSubCard(TFT_eSprite& c, uint32_t e, uint32_t more, uint32_t total) {
  momentConfetti(c, e);
  int y = 120 + (int)(sinf(e % 6283 / 250.0f) * 6);
  char b[32], n[16];
  if (more < 100) {                      // the big clock digits have no plus: two bars
    snprintf(b, sizeof(b), "%lu", (unsigned long)more);
    c.setFreeFont(&NightClock);
    int w = c.textWidth(b), x = max(195 - (w + 32) / 2, 154);   // right of the raised arm
    c.fillRect(x, y - 1, 28, 8, M_RED);
    c.fillRect(x + 10, y - 11, 8, 28, M_RED);
    cardText(c, b, x + 32, y + 21, &NightClock, L_BASELINE, M_RED);
  } else {
    cardShort(more, n, sizeof(n));
    snprintf(b, sizeof(b), "+%s", n);
    cardText(c, b, 200, y, &FreeSansBold18pt7b, MC_DATUM, M_RED);
  }
  momentMascot(c, 80, 195, 70, -28, EYES_HAPPY);
  cardText(c, more == 1 ? "New subscriber!" : "New subscribers!", 140, 38, &FreeSansBold12pt7b);
  cardShort(total, n, sizeof(n));
  snprintf(b, sizeof(b), "%s in total", n);
  c.setFreeFont(&FreeSansBold12pt7b);
  cardText(c, b, 200, 165, c.textWidth(b) <= 124 ? &FreeSansBold12pt7b : &FreeSansBold9pt7b);
}

void drawUmbrellaCard(TFT_eSprite& c, uint32_t e) {
  for (int i = 0; i < 30; i++) {
    int x = i * 41 % 280, y = (i * 53 + e * 190 / 1000) % 240;
    c.drawLine(x, y, x - 4, y + 11, M_BLUE);
    c.drawLine(x + 1, y, x - 3, y + 11, M_BLUE);
  }
  momentMascot(c, 140, 212, 77, 0, EYES_HAPPY);
  c.fillRect(186, 95, 4, 80, M_TEXT);
  topHalf(c, 150, 112, 84, M_RED);
  for (int i = 0; i < 4; i++) topHalf(c, 87 + i * 42, 112, 21, M_BG);
  cardText(c, "Rain tomorrow", 140, 24, &FreeSansBold12pt7b, MC_DATUM, M_WHITE);
}

void drawNoWifiCard(TFT_eSprite& c, uint32_t e, uint32_t minutes) {
  for (int i = 0; i < 3; i++) {          // the three waves, 10 wide
    int r = 22 + i * 20;
    uint8_t color = (int)(e / 500 % 4) > i ? M_GREY : M_LIGHT;
    const int parts = 10;
    for (int p = 0; p < parts; p++) {
      float a = 3.95f + 1.52f * p / parts, b = 3.95f + 1.52f * (p + 1) / parts;
      auto x = [&](float q, int radius) { return (int)roundf(195 + cosf(q) * radius); };
      auto y = [&](float q, int radius) { return (int)roundf(130 + sinf(q) * radius); };
      c.fillTriangle(x(a, r - 5), y(a, r - 5), x(a, r + 5), y(a, r + 5), x(b, r - 5), y(b, r - 5), color);
      c.fillTriangle(x(a, r + 5), y(a, r + 5), x(b, r + 5), y(b, r + 5), x(b, r - 5), y(b, r - 5), color);
    }
  }
  c.fillCircle(195, 125, 8, M_GREY);
  thickLine(c, 155, 60, 235, 140, 7, M_RED);
  momentMascot(c, 75, 200, 70, 0, EYES_OPEN);
  cardText(c, "Wi-Fi is gone", 140, 36, &FreeSansBold12pt7b);
  char b[32];
  if (minutes < 120) snprintf(b, sizeof(b), "for %lu minutes", (unsigned long)minutes);
  else snprintf(b, sizeof(b), "for %lu hours", (unsigned long)(minutes / 60));
  cardText(c, b, 207, 175, &FreeSansBold9pt7b);
}

void drawSunsetCard(TFT_eSprite& c, uint32_t e, int minutes) {
  c.fillRect(0, 0, 280, 60, M_RED);
  c.fillRect(0, 60, 280, 45, M_PALE);
  c.fillCircle(185, 95 + e % 5000 * 12 / 1000, 32, M_YELLOW);
  static const int16_t hills[][2] = {{0, 180}, {60, 150}, {120, 185}, {190, 140}, {280, 180}};
  for (int i = 0; i < 4; i++) {
    const int16_t *a = hills[i], *b = hills[i + 1];
    c.fillTriangle(a[0], a[1], b[0], b[1], a[0], 195, M_GREY);
    c.fillTriangle(b[0], b[1], b[0], 195, a[0], 195, M_GREY);
  }
  c.fillRect(0, 195, 280, 45, M_GROUND);
  momentMascot(c, 65, 205, 64, 0, EYES_HAPPY);
  char b[32];
  if (minutes < 1) strlcpy(b, "Sunset is now", sizeof(b));
  else snprintf(b, sizeof(b), minutes == 1 ? "Sunset in %d minute" : "Sunset in %d minutes", minutes);
  cardText(c, b, 140, 34, &FreeSansBold12pt7b, MC_DATUM, M_WHITE);
  cardText(c, "Look outside!", 185, 226, &FreeSansBold9pt7b, MC_DATUM, M_WHITE);
}

// e = ms since the screen started. A test shows the numbers of the approved pictures.
void drawMoment(TFT_eSprite& c, Card card, uint32_t e) {
  switch (card) {
    case CARD_LIMITFULL: drawLimitFullCard(c, e); break;
    case CARD_NEWSUB:    drawNewSubCard(c, e, sCardTest ? 1 : (uint32_t)sSubsNew, sCardTest ? 4 : sChannel.subs); break;
    case CARD_UMBRELLA:  drawUmbrellaCard(c, e); break;
    case CARD_NOWIFI:    drawNoWifiCard(c, e, sCardTest ? 3 : (millis() - sWifiLostAt) / 60000); break;
    default:             drawSunsetCard(c, e, sCardTest ? 5 : sunsetMinutes()); break;
  }
}
