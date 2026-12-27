// Day scenes, 7:00 to 22:00, while nothing runs: tea, the plant, momo, the butterfly,
// music and a book before bed. Included by cards.h after night.h (it shares the clock).
#pragma once

bool isDayScene(Card card) { return card >= CARD_TEA && card <= CARD_BOOK; }

// Which scenes fit this hour. Several share the same hours.
bool dayFits(Card card, int hour) {
  switch (card) {
    case CARD_TEA:       return hour >= 7 && hour < 12;
    case CARD_PLANT:     return hour >= 7 && hour < 17;
    case CARD_MOMO:      return hour >= 11 && hour < 15;
    case CARD_BUTTERFLY: return hour >= 9 && hour < 17;
    case CARD_MUSIC:     return hour >= 15 && hour < 20;
    case CARD_BOOK:      return hour >= 19 && hour < 22;
    default:             return false;
  }
}

// The free places in the palette, every scene has its own colors there.
enum DayColor : uint8_t { P1 = 3, P2, P3, P4, P5, P6, P7, P8 = 12 };

void dayPalette(Card card, uint16_t* palette) {
  static const uint32_t colors[][10] = {   // background, clock, P1 to P8
    {0xFBDCAE, 0x141413, 0xF0B428, 0xE0A878, 0x8A5A33, 0xCD3C32, 0xFFF4DF},                       // sun, hills, table, red, steam
    {0xD5E8F5, 0x141413, 0x5E8F45, 0x5A91CD, 0x3D73B0, 0xB5562F, 0x3F6A2D, 0xE86A8A, 0xF0B428},   // grass, can, water, pot, leaf, flower
    {0xF6D6C4, 0x141413, 0x8A5A33, 0xCDCABE, 0xFAF0DA, 0xC9A978},                                 // table, plate, momo, folds
    {0xBFE0EE, 0x141413, 0x7FAE5E, 0x3F6A2D, 0xF0B428, 0x9A4FB0},                                 // grass, stem, flower, wings
    {0xE88A58, 0x141413, 0xF2AB6C, 0xFFE08A, 0x7A4A68, 0x3B2F4A},                                 // low sky, sun, hills, ground
    {0x2F3354, 0xF0EEE6, 0x6A6258, 0xC9B48A, 0xF0B428, 0x5A3420, 0xFAF9F5, 0xE6E2D4, 0xCD3C32, 0xB3B0A6}   // light, pole, lamp, floor, pages, red, lines
  };
  const uint32_t* rgb = colors[card - CARD_TEA];
  static const uint8_t place[] = {M_BG, M_TEXT, P1, P2, P3, P4, P5, P6, P7, P8};
  for (int i = 0; i < 10; i++) palette[place[i]] = tft.color24to16(rgb[i]);
}

void dayMascot(TFT_eSprite& c, int x, int y, MascotEyes eyes, int left, int right, int look = 0) {
  JobBox m = { c, x, y, 51 };
  drawMascot(m, 0, 0, left, right, M_ORANGE, eyes, look);
}

void dayQuad(TFT_eSprite& c, int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, uint8_t color) {
  c.fillTriangle(x1, y1, x2, y2, x3, y3, color);
  c.fillTriangle(x1, y1, x3, y3, x4, y4, color);
}

void dayHills(TFT_eSprite& c, const int16_t (*p)[2], int count, uint8_t color) {
  for (int i = 0; i + 1 < count; i++)
    dayQuad(c, p[i][0], p[i][1], p[i + 1][0], p[i + 1][1], p[i + 1][0], 206, p[i][0], 206, color);
}

float part(float v) { return v - floorf(v); }     // what is behind the point

void drawTeaScene(TFT_eSprite& c, float t, uint32_t sec) {
  t = fmodf(t, 12);
  c.fillCircle(232, 176 - (int)(t / 12 * 56), 24, P1);
  static const int16_t hills[][2] = {{0, 176}, {50, 140}, {96, 178}, {150, 146}, {204, 184}, {250, 158}, {280, 176}};
  dayHills(c, hills, 7, P2);
  nightClock(c, sec);
  c.fillRect(0, 206, 280, 34, P3);
  bool sip = fmodf(t, 6) > 3.4f && fmodf(t, 6) < 5;
  dayMascot(c, 70, 142, sip ? EYES_HAPPY : EYES_OPEN, 12, sip ? -12 : 6);
  int y = sip ? 158 : 178;
  c.fillRect(172, y, 24, 20, M_WHITE);
  c.fillRect(196, y + 5, 6, 10, M_WHITE);
  c.fillRect(172, y + 5, 24, 4, P4);
  for (int i = 0; i < 3; i++) c.fillRect(178 + i * 5 + (int)(sinf(t * 3 + i) * 2), y - 6 - (int)(part(t * 0.5f + i / 3.0f) * 18), 3, 6, P5);
}

void drawPlantScene(TFT_eSprite& c, float t, uint32_t sec) {
  t = fmodf(t, 8);
  float grown = min(1.0f, t / 5);
  bool water = t < 5;
  nightClock(c, sec);
  c.fillRect(0, 206, 280, 34, P1);
  dayMascot(c, 30, 142 + (int)(fabsf(sinf(t * 2)) * 2), water ? EYES_OPEN : EYES_HAPPY, 10, water ? -4 : 8, 3);
  if (water) {
    c.fillRect(132, 154, 30, 20, P2);
    dayQuad(c, 160, 166, 182, 152, 186, 157, 162, 174, P2);
    for (int i = 0; i < 5; i++) {
      float q = part(t * 1.3f + i / 5.0f);
      c.fillRect(186 + (int)(q * 14), 158 + (int)(q * 26), 3, 6, P3);
    }
  } else {
    c.fillRect(132, 186, 30, 20, P2);
    dayQuad(c, 160, 198, 182, 184, 186, 189, 162, 206, P2);
  }
  int high = 14 + (int)(grown * 34);
  dayQuad(c, 194, 188, 238, 188, 232, 210, 200, 210, P4);
  c.fillRect(214, 188 - high, 5, high, P5);
  for (int i = 0; i < 3; i++) if (grown > i * 0.28f) {
    c.fillEllipse(208, 182 - i * 13, 9, 5, P5);
    c.fillEllipse(225, 177 - i * 13, 9, 5, P5);
  }
  if (grown > 0.9f) {
    for (int i = 0; i < 5; i++) c.fillCircle(216 + (int)roundf(cosf(i * 1.257f) * 9), 184 - high + (int)roundf(sinf(i * 1.257f) * 9), 6, P6);
    c.fillCircle(216, 184 - high, 5, P7);
  }
}

void drawMomoScene(TFT_eSprite& c, float t, uint32_t sec) {
  t = fmodf(t, 9);
  int eaten = (int)(t / 1.6f);
  bool chew = fmodf(t, 1.6f) < 0.8f && eaten < 5;
  nightClock(c, sec);
  dayMascot(c, 20, 142, eaten >= 5 ? EYES_HAPPY : EYES_OPEN, 10, chew && fmodf(t, 0.4f) < 0.2f ? -6 : 4, 3);
  c.fillRect(0, 206, 280, 34, P1);
  c.fillEllipse(200, 204, 58, 10, M_WHITE);
  c.fillEllipse(200, 202, 46, 6, P2);
  static const int16_t momos[][2] = {{170, 194}, {190, 194}, {210, 194}, {230, 194}, {200, 180}};
  for (int i = 0; i < 5 - eaten; i++) {
    int x = momos[i][0], y = momos[i][1];
    c.fillEllipse(x, y, 13, 10, P3);
    for (int k = -5; k <= 5; k += 5) c.fillRect(x + k - 1, y - 8, 2, 7, P4);
  }
  if (eaten >= 5) cardText(c, "Yum!", 200, 176, &FreeSansBold12pt7b);
  else for (int i = 0; i < 3; i++)
    c.fillRect(182 + i * 16 + (int)(sinf(t * 3 + i) * 2), 166 - (int)(part(t * 0.5f + i / 3.0f) * 22), 3, 7, M_WHITE);
}

void drawButterflyScene(TFT_eSprite& c, float t, uint32_t sec) {
  t = fmodf(t, 10);
  for (int i = 0; i < 2; i++) {
    int x = (int)(t * 8 + i * 170) % 350 - 40;
    c.fillEllipse(x, 92 + i * 18, 26, 8, M_WHITE);
    c.fillEllipse(x + 12, 86 + i * 18, 14, 9, M_WHITE);
  }
  nightClock(c, sec);
  c.fillRect(0, 206, 280, 34, P1);
  static const int16_t flowers[][2] = {{24, 200}, {58, 204}, {232, 202}, {260, 198}};
  for (int i = 0; i < 4; i++) {
    c.fillRect(flowers[i][0] - 1, flowers[i][1], 3, 12, P2);
    c.fillCircle(flowers[i][0], flowers[i][1], 5, i % 2 ? P3 : M_WHITE);
  }
  bool sits = t > 6;
  float p = min(1.0f, t / 6);
  int x = sits ? 140 : (int)(266 - p * 126 + sinf(t * 4) * 14 * (1 - p));
  int y = sits ? 138 : (int)(110 + sinf(t * 3) * 24 * (1 - p) + p * 28);
  dayMascot(c, 89, 142, sits ? EYES_HAPPY : EYES_OPEN, sits ? 8 : 0, sits ? 8 : -8, !sits && x > 150 ? 3 : 0);
  float w = sits ? 4 + fabsf(sinf(t * 2)) * 7 : 3 + fabsf(sinf(t * 12)) * 9;
  c.fillEllipse(x - (int)(w * 0.8f), y - 5, (int)w, 8, P4);
  c.fillEllipse(x + (int)(w * 0.8f), y - 5, (int)w, 8, P4);
  c.fillRect(x - 1, y - 11, 3, 14, M_DARK);
}

void drawMusicScene(TFT_eSprite& c, float t, uint32_t sec) {
  c.fillRect(0, 150, 280, 56, P1);
  c.fillCircle(230, 150, 30, P2);
  static const int16_t hills[][2] = {{0, 180}, {60, 150}, {120, 184}, {190, 156}, {240, 186}, {280, 170}};
  dayHills(c, hills, 6, P3);
  nightClock(c, sec);
  c.fillRect(0, 206, 280, 34, P4);
  float beat = sinf(t * 4);
  int hop = (int)(fabsf(beat) * 6), x = beat > 0 ? 94 : 84;
  dayMascot(c, x, 142 - hop, EYES_HAPPY, beat > 0 ? -14 : 8, beat > 0 ? 8 : -14);
  c.fillRect(x + 10, 134 - hop, 83, 6, M_DARK);           // headphones
  c.fillRect(x + 4, 140 - hop, 12, 26, M_DARK);
  c.fillRect(x + 87, 140 - hop, 12, 26, M_DARK);
  for (int i = 0; i < 4; i++) {                           // notes
    float p = part(t * 0.4f + i / 4.0f);
    int nx = (i % 2 ? 212 : 52) + (int)(sinf(p * 6 + i) * 8), ny = 196 - (int)(p * 92);
    c.fillRect(nx, ny, 3, 16, M_WHITE);
    c.fillEllipse(nx - 2, ny + 16, 5, 4, M_WHITE);
    c.fillRect(nx, ny, 9, 4, M_WHITE);
  }
}

void drawBookScene(TFT_eSprite& c, float t, uint32_t sec) {
  t = fmodf(t, 9);
  bool tired = t > 6;
  dayQuad(c, 206, 112, 246, 112, 272, 206, 180, 206, P1); // the light of the lamp
  c.fillRect(224, 112, 4, 94, P2);
  dayQuad(c, 212, 92, 240, 92, 252, 116, 200, 116, P3);
  nightClock(c, sec);
  c.fillRect(0, 206, 280, 34, P4);
  int nod = tired ? (int)(fabsf(sinf(t * 2.2f)) * 4) : 0;
  dayMascot(c, 64, 142 + nod, tired ? EYES_BLINK : EYES_OPEN, 12, 12, tired ? 0 : (int)(t * 2) % 3 - 1);
  dayQuad(c, 115, 176 + nod, 115, 200 + nod, 72, 194 + nod, 72, 170 + nod, P5);
  dayQuad(c, 115, 176 + nod, 115, 200 + nod, 158, 194 + nod, 158, 170 + nod, P6);
  c.fillRect(113, 175 + nod, 4, 26, P7);
  for (int i = 0; i < 3; i++) {
    c.fillRect(80, 177 + i * 6 + nod, 28, 2, P8);
    c.fillRect(122, 177 + i * 6 + nod, 28, 2, P8);
  }
  float turn = fmodf(t, 2);
  if (!tired && turn > 1.6f) {                            // a page turns
    int x = 115 + (int)((1.8f - turn) * 180);
    dayQuad(c, 115, 176, 115, 200, x, 186, x, 164, M_WHITE);
  }
}

// e = ms since the scene started. A test shows the time of the approved picture.
void drawDayScene(TFT_eSprite& c, Card card, uint32_t e) {
  static const uint16_t examples[] = {8 * 60 + 15, 10 * 60 + 30, 12 * 60 + 45, 14 * 60 + 30, 18 * 60 + 20, 21 * 60 + 10};
  uint32_t sec = sCardTest ? examples[card - CARD_TEA] * 60 : nightSeconds(card, e);
  float t = e / 1000.0f;
  switch (card) {
    case CARD_TEA:       drawTeaScene(c, t, sec); break;
    case CARD_PLANT:     drawPlantScene(c, t, sec); break;
    case CARD_MOMO:      drawMomoScene(c, t, sec); break;
    case CARD_BUTTERFLY: drawButterflyScene(c, t, sec); break;
    case CARD_MUSIC:     drawMusicScene(c, t, sec); break;
    default:             drawBookScene(c, t, sec); break;
  }
}
