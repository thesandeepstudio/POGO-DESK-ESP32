// Night scenes, 22:00 to 7:00: evening sky, dreams, fireflies, morning is near,
// and "It is late." for somebody who still works after midnight.
// Included by cards.h, after the drawing helpers.
#pragma once

#include "night_clock_font.h"

// The night scenes use the 16 colors in their own way. M_ORANGE, M_DARK, M_TEXT
// (the clock), M_WHITE and M_GROUND keep their meaning.
enum NightColor : uint8_t { N_STAR = 3, N_DIM, N_SUN, N_SHADE, N_BLUE, N_Z, N_CLOUD, N_PINK = 12, N_GLOW, N_PLATE };

volatile uint32_t sMessageAt = 0;        // millis() of the last message to Claude
uint32_t sLateShownAt = 0;

bool isNightScene(Card card) { return card >= CARD_EVENING && card <= CARD_LATE; }

// The scene for this hour, instead of the sleeping card.
Card nightCard() {
  int hour = hourNow();
  if (!isSleepZone() || hour < 0) return CARD_SLEEP;
  return hour >= 22 ? CARD_EVENING : hour < 4 ? CARD_DREAMS : hour < 5 ? CARD_FIREFLIES : CARD_DAWN;
}

// Somebody still works between midnight and 5:00: say it once an hour.
bool lateDue() {
  int hour = hourNow();
  if (hour < 0 || hour >= 5 || homeOn()) return false;
  if (sLateShownAt && millis() - sLateShownAt < 3600000UL) return false;
  uint32_t message = sMessageAt;
  return claudeView().count[CL_WORKING] > 0 || (message && millis() - message < 600000UL);
}

// Seconds after midnight. In a test an example, e = ms since the scene started.
uint32_t nightSeconds(Card card, uint32_t e) {
  if (sCardTest) switch (card) {
    case CARD_EVENING:   return 22 * 3600 + 48 * 60 + e / 1000;
    case CARD_DREAMS:    return 2 * 3600 + e / 3400 * 300 + e / 1000 % 4;    // all three dreams
    case CARD_FIREFLIES: return 4 * 3600 + 20 * 60 + e / 1000;
    case CARD_DAWN:      return 5 * 3600 + (e < 7500 ? e * 88 / 100 : 6600 + min<uint32_t>((e - 7500) / 4, 599));   // two hours in 10 s
    default:             return 1 * 3600 + 24 * 60 + e / 1000;
  }
  struct tm ti;
  if (!getLocalTime(&ti, 0)) return 0;
  return ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
}

void nightPalette(Card card, uint16_t* palette) {
  auto paint = [&](uint8_t i, uint32_t rgb) { palette[i] = tft.color24to16(rgb); };
  paint(M_BG, 0x141A33);
  paint(M_TEXT, 0xF0EEE6);
  paint(M_GROUND, 0x232B4D);
  paint(N_STAR, 0xDFE5F7);
  paint(N_DIM, 0x59628A);
  paint(N_SUN, 0xF4EFD5);                // the moon
  paint(N_SHADE, 0xD9D2B0);              // its craters
  paint(N_BLUE, 0x5A91CD);
  paint(N_Z, 0xAAB4DD);
  paint(N_CLOUD, 0xDFE5F7);
  paint(N_PINK, 0xE58FA5);
  paint(N_PLATE, 0x8A93B8);
  if (card == CARD_FIREFLIES) {
    paint(M_BG, 0x0D1F1B);
    paint(M_ORANGE, 0xA85C44);
    paint(M_TEXT, 0xCFE0C8);
    paint(M_GROUND, 0x0A1714);
    paint(N_SUN, 0xE8EC7A);              // a firefly
    paint(N_GLOW, 0x4A5A2C);
    paint(N_SHADE, 0x1F4A3A);            // grass
  } else if (card == CARD_DAWN || card == CARD_LATE) {
    paint(N_SUN, 0xF0B428);
  }
}

void nightClock(TFT_eSprite& c, uint32_t sec) {
  char b[8];
  snprintf(b, sizeof(b), "%02lu:%02lu", (unsigned long)(sec / 3600 % 24), (unsigned long)(sec / 60 % 60));
  cardText(c, b, 140, 64, &NightClock, C_BASELINE);
}

// Twinkling stars, none behind the clock and the text at the side.
void nightStars(TFT_eSprite& c, uint32_t t, int count, bool sideText) {
  for (int i = 0; count > 0; i++) {
    int x = (i * 97 + 13) % 276, y = (i * 61 + 9) % 196;
    if (x > 58 && x < 220 && y > 14 && y < 70) continue;
    if (sideText && x > 156 && y > 130 && y < 182) continue;
    c.fillRect(x, y, 2, 2, (t / 300 + i * 7) % 16 < 4 ? N_DIM : N_STAR);
    count--;
  }
}

void nightZ(TFT_eSprite& c, int x, int y, uint32_t t) {
  for (int i = 0; i < 3; i++) {
    int p = (t / 32 + i * 33) % 100;
    cardText(c, "z", x + p / 3, y - p / 2, p < 33 ? nullptr : p < 66 ? &FreeSansBold9pt7b : &FreeSansBold12pt7b, MC_DATUM, N_Z);
  }
}

void nightSleeper(TFT_eSprite& c, int x, int y, int k, uint32_t t) {
  JobBox m = { c, x, y + (sinf(t % 5655 / 900.0f) > 0 ? 1 : 0), k };      // breathing
  drawMascot(m, 0, 0, 14, 14, M_ORANGE, EYES_BLINK);
}

void drawEveningScene(TFT_eSprite& c, uint32_t t, uint32_t sec) {
  nightStars(c, t, 26, false);
  float p = sec < 22 * 3600 ? 1.0f : (sec - 22 * 3600) / 7200.0f;         // after midnight it is over
  int x = 20 + (int)(p * 240), y = 104 - (int)(sinf(p * PI) * 22);
  c.fillCircle(x, y, 13, N_SUN);
  c.fillCircle(x + 4, y - 4, 3, N_SHADE);
  c.fillCircle(x - 5, y + 4, 2, N_SHADE);
  c.fillRect(0, 206, 280, 34, M_GROUND);
  nightSleeper(c, 89, 142, 51, t);
  nightZ(c, 196, 160, t);
}

void drawDreamsScene(TFT_eSprite& c, uint32_t t, uint32_t sec) {
  nightStars(c, t, 14, false);
  c.fillRect(0, 206, 280, 34, M_GROUND);
  nightSleeper(c, 26, 152, 44, t);
  if (sec % 300 >= 60) { nightZ(c, 122, 160, t); return; }                // a dream for 1 minute in 5
  c.fillCircle(118, 150, 4, N_CLOUD);
  c.fillCircle(130, 138, 7, N_CLOUD);
  c.fillEllipse(202, 132, 68, 46, N_CLOUD);
  switch (sec / 300 % 3) {
    case 0: {                                                             // flying
      int y = 112 + (int)(sinf(t % 2513 / 400.0f) * 4), flap = (t / 200) % 2 ? 6 : 0;
      c.fillTriangle(182, y + 16, 156, y - 2 + flap, 160, y + 22, M_WHITE);
      c.fillTriangle(224, y + 16, 250, y - 2 + flap, 246, y + 22, M_WHITE);
      JobBox m = { c, 174, y, 29 };
      drawMascot(m, 0, 0, 0, 0, M_ORANGE, EYES_HAPPY);
      break;
    }
    case 1:
      cardText(c, "1,000,000", 202, 122, &FreeSansBold12pt7b, MC_DATUM, M_DARK);
      cardText(c, "views", 202, 146, &FreeSansBold9pt7b, MC_DATUM, M_DARK);
      break;
    default: {                                                            // walking to a cake
      int step = min<int>((t / 90) % 50, 26);
      JobBox m = { c, 146 + step, 124 - (step < 26 ? (int)(t / 180) % 2 : 0), 26 };
      drawMascot(m, 0, 0, 0, step < 26 ? 0 : -20, M_ORANGE, EYES_HAPPY);
      c.fillRect(226, 154, 32, 3, N_PLATE);
      c.fillRect(230, 142, 24, 12, N_PINK);
      c.fillRect(230, 137, 24, 5, M_WHITE);
    }
  }
}

void drawFirefliesScene(TFT_eSprite& c, uint32_t t) {
  t &= 0xFFFFFF;                         // small enough for a float
  for (int i = 0; i < 35; i++) {
    int x = i * 8 + i * 5 % 5, lean = i % 3 - 1, high = 8 + i * 7 % 10;
    c.fillTriangle(x, 206, x + 4, 206, x + 2 + lean * 3, 206 - high, N_SHADE);
  }
  for (int i = 0; i < 16; i++) {
    int x = (i * 71 + 19) % 256 + 12 + (int)(sinf(t / 2600.0f + i * 1.7f) * 11);
    int y = 82 + i * 43 % 108 + (int)(cosf(t / 3100.0f + i * 2.3f) * 8);
    float glow = sinf(t / 700.0f + i * 1.3f);
    c.fillCircle(x, y, glow > 0.3f ? 5 : glow > -0.4f ? 4 : 2, N_GLOW);
    if (glow > -0.4f) c.fillCircle(x, y, glow > 0.3f ? 2 : 1, N_SUN);
  }
  c.fillRect(0, 206, 280, 34, M_GROUND);
  nightSleeper(c, 89, 142, 51, t);
}

void drawDawnScene(TFT_eSprite& c, uint32_t t, uint32_t sec) {
  int late = constrain((int)sec - 5 * 3600, 0, 7200);
  auto mix = [&](uint8_t i, uint32_t from, uint32_t to) {                 // slowly from night to morning
    auto part = [&](int shift) {
      int a = from >> shift & 255, b = to >> shift & 255;
      return (uint8_t)(a + (b - a) * late / 7200);
    };
    c.setPaletteColor(i, tft.color565(part(16), part(8), part(0)));
  };
  mix(M_BG, 0x181E3A, 0xF4BE96);
  mix(N_CLOUD, 0x2C2C4E, 0xFAD4A0);      // the lower sky
  mix(N_SHADE, 0x1A2230, 0x688C60);      // hills
  mix(M_GROUND, 0x141C26, 0x54784E);
  bool light = late > 3600;
  c.setPaletteColor(M_TEXT, light ? tft.color565(20, 20, 19) : tft.color565(240, 238, 230));
  c.setPaletteColor(N_Z, light ? tft.color565(20, 20, 19) : tft.color565(170, 180, 221));

  c.fillRect(0, 110, 280, 96, N_CLOUD);   // down to the ground, the hills cover the rest
  c.fillCircle(228, 196 - 54 * late / 7200, 20, N_SUN);
  static const int16_t hills[][2] = {{0, 172}, {60, 150}, {130, 182}, {210, 158}, {280, 178}};
  for (int i = 0; i < 4; i++) {
    const int16_t *a = hills[i], *b = hills[i + 1];
    c.fillTriangle(a[0], a[1], b[0], b[1], a[0], 206, N_SHADE);
    c.fillTriangle(b[0], b[1], b[0], 206, a[0], 206, N_SHADE);
  }
  c.fillRect(0, 206, 280, 34, M_GROUND);
  if (late < 6600) {
    nightSleeper(c, 89, 142, 51, t);
    nightZ(c, 196, 160, t);
  } else {                               // the last 10 minutes: awake
    JobBox m = { c, 89, 142 - (int)(fabsf(sinf(t % 6283 / 200.0f)) * 6), 51 };
    drawMascot(m, 0, 0, -24, -24, M_ORANGE, EYES_HAPPY);
  }
}

void drawLateScene(TFT_eSprite& c, uint32_t t) {
  nightStars(c, t, 26, true);
  c.fillRect(0, 200, 280, 40, M_GROUND);
  JobBox m = { c, 26, 120, 64 };
  drawMascot(m, 0, 0, 8, 8, M_ORANGE, t % 2600 < 800 ? EYES_BLINK : EYES_TIRED);
  c.fillTriangle(40, 120, 140, 120, 166, 88, N_BLUE);                     // night cap
  c.fillRect(40, 114, 100, 8, M_WHITE);
  c.fillCircle(166, 88, 6, M_WHITE);
  cardText(c, "It is late.", 216, 144, &FreeSansBold9pt7b, MC_DATUM, M_WHITE);
  cardText(c, "Sleep soon?", 216, 168, &FreeSansBold9pt7b, MC_DATUM, N_SUN);
}

// t = millis(), e = ms since the scene started.
void drawNightScene(TFT_eSprite& c, Card card, uint32_t t, uint32_t e) {
  uint32_t sec = nightSeconds(card, e);
  switch (card) {
    case CARD_EVENING:   drawEveningScene(c, t, sec); break;
    case CARD_DREAMS:    drawDreamsScene(c, t, sec); break;
    case CARD_FIREFLIES: drawFirefliesScene(c, t); break;
    case CARD_DAWN:      drawDawnScene(c, t, sec); break;
    default:             drawLateScene(c, t); break;
  }
  nightClock(c, sec);
}
