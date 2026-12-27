// Ten screens for the mix: funny moments, the garden, fish, the building site, the view
// counter, the stadium, the season tree, the cat, the trip to the Moon and the bird.
// All numbers are real. Included by cards.h, after the drawing helpers.
#pragma once

bool isIdea(Card card) { return card >= CARD_FUNNY && card <= CARD_BIRD; }

// --- When ---

const uint32_t CAT_EVERY_MS = 2 * 3600000UL;
const uint32_t BRICK_MINUTES = 10, HOUSE_BRICKS = 24;
uint32_t sCatAt = 0;                     // the last visit, 0 = none since the start

int seasonNow() {                        // 0 spring, 1 summer, 2 autumn, 3 winter, -1 = no clock
  struct tm ti;
  if (!sClockValid || !getLocalTime(&ti, 0)) return -1;
  return (ti.tm_mon + 10) % 12 / 3;      // March starts the spring
}

bool ideaReady(Card card) {
  int hour = hourNow();
  switch (card) {
    case CARD_GARDEN:   return weekNow().jobs > 0;
    case CARD_BUILDING: return weekNow().minutes >= BRICK_MINUTES;
    case CARD_FISH:
    case CARD_STADIUM:  return sChannel.goal && sChannel.subs;
    case CARD_COUNTER:
    case CARD_MOON:     return sYtViews;
    case CARD_TREE:     return seasonNow() >= 0;
    case CARD_CAT:      return !sCatAt || millis() - sCatAt >= CAT_EVERY_MS;
    case CARD_BIRD:     return hour >= 7 && hour < 11;
    default:            return true;
  }
}

// --- Drawing ---

// The free places in the palette, every screen has its own colors there.
enum IdeaColor : uint8_t { Q1 = 3, Q2, Q3, Q4, Q5, Q6, Q7, Q8 = 12 };

void ideaPalette(Card card, uint16_t* palette) {
  static const uint32_t colors[][10] = {   // background, text, Q1 to Q8
    {0xE4EFD9, 0x2B2522, 0x8FBB78, 0x5B8DEF, 0x7A3FA0, 0xD8453C},                                 // grass, butterfly, notes
    {0xBFE3F2, 0x2B2522, 0x7FB069, 0xFFC247, 0x3F7A3A, 0xE86A8A, 0x8C6BB1, 0xF59A23},             // grass, sun, stem, flowers
    {0x2F7FB0, 0xFFFFFF, 0xD9C08A, 0x4F9E6B, 0xF59A23, 0xFFD54A, 0xE86A8A, 0xBFE3F2},             // sand, weed, fish, bubbles
    {0xCFE6F5, 0x2B2522, 0xB98D5A, 0xC8643F, 0x7A3F30, 0x5B3A22, 0xFFE9A3, 0xFFC247},             // ground, brick, roof, door, window, helmet
    {0x2B2522, 0xFFFFFF, 0xF6EEE3},                                                               // digit boxes
    {0xA9D8EF, 0x2B2522, 0x8A8F9C, 0x6FAE5A, 0xC3C8D4},                                           // stands, grass, free seat
    {0xDBE6F2, 0x2B2522, 0xFFFFFF, 0x6B4A2C, 0xFFFFFF},                                           // winter: ground, wood, leaves
    {0xEFE0CC, 0x2B2522, 0xB98D6A, 0x6F6A72},                                                     // floor, cat
    {0x141A33, 0xFFFFFF, 0x3B8FD1, 0x6FAE5A, 0xF4EFD5, 0xD9D2B0, 0x4A5688, 0xEEEEEE, 0x6CB6E8, 0xFFC247},   // Earth, land, Moon, crater, path, rocket, window, flame
    {0xFDECCB, 0x2B2522, 0xFFC247, 0x3B8FD1, 0xF59A23, 0x2B6EA6}                                  // sun, bird, beak, wing
  };
  static const uint8_t place[] = {M_BG, M_TEXT, Q1, Q2, Q3, Q4, Q5, Q6, Q7, Q8};
  const uint32_t* rgb = colors[card - CARD_FUNNY];
  for (int i = 0; i < 10; i++) palette[place[i]] = tft.color24to16(rgb[i]);
  palette[M_DARK] = tft.color24to16(0x2B2522);
  int season = seasonNow();
  if (card == CARD_TREE && season >= 0 && season < 3) {
    static const uint32_t seasons[][3] = {{0xDFF1E4, 0x8FC47A, 0xF4A6C0}, {0xBFE6F5, 0x6FAE5A, 0x4F9E4B}, {0xF7E2C4, 0xC99A5A, 0xD9782D}};
    palette[M_BG] = tft.color24to16(seasons[season][0]);
    palette[Q1] = tft.color24to16(seasons[season][1]);
    palette[Q3] = tft.color24to16(seasons[season][2]);
  }
}

// The biggest letters that fit on one line.
void ideaTitle(TFT_eSprite& c, const char* text, int y = 28) {
  c.setFreeFont(&FreeSansBold12pt7b);
  cardText(c, text, 140, y, c.textWidth(text) <= 268 ? &FreeSansBold12pt7b : &FreeSansBold9pt7b);
}

void ideaMascot(TFT_eSprite& c, int x, int feet, float scale, MascotEyes eyes, bool up = false) {
  momentMascot(c, x, feet, (int)(scale * 40), up ? -28 : 8, eyes);
}

void ideaNote(TFT_eSprite& c, int x, int y, uint8_t color) {
  c.fillRect(x, y, 3, 18, color);
  c.fillEllipse(x - 2, y + 18, 6, 4, color);
  c.fillRect(x, y, 11, 4, color);
}

void drawFunny(TFT_eSprite& c, float t, int which) {
  c.fillRect(0, 200, 280, 40, Q1);
  if (which == 0) {
    ideaMascot(c, 120, 200, 1.2f, EYES_OPEN);
    c.fillRect(178, 150, 26, 28, M_WHITE);
    c.fillRect(204, 156, 8, 14, M_WHITE);
    for (int i = 0; i < 3; i++) thickLine(c, 184 + i * 7, 142, 184 + i * 7 + sinf(t * 5 + i) * 4, 125, 2, M_WHITE);
    ideaTitle(c, "Coffee break");
  } else if (which == 1) {               // once across the screen in 14 seconds
    float x = -120 + fmodf(t, 14) * 35;
    ideaMascot(c, (int)x, 200 - (int)(fabsf(sinf(t * 7)) * 4), 1.1f, EYES_OPEN);
    int bx = (int)x + 70, by = 110 + (int)(sinf(t * 6) * 14), w = 6 + (int)(fabsf(sinf(t * 16)) * 9);
    c.fillEllipse(bx - w, by, w, 12, Q2);
    c.fillEllipse(bx + w, by, w, 12, Q2);
    c.fillRect(bx - 1, by - 10, 3, 20, M_DARK);
    ideaTitle(c, "Butterfly!");
  } else {
    ideaMascot(c, 140 + (int)(sinf(t * 7) * 22), 200, 1.2f, EYES_HAPPY, sinf(t * 7) > 0);
    ideaNote(c, 56, 92 + (int)(sinf(t * 6) * 8), Q3);
    ideaNote(c, 216, 82 - (int)(sinf(t * 6) * 8), Q4);
    ideaTitle(c, "Dance time");
  }
}

void drawGarden(TFT_eSprite& c, float t, uint32_t jobs) {
  c.fillRect(0, 175, 280, 65, Q1);
  c.fillCircle(240, 62, 20, Q2);
  ideaMascot(c, 140, 178, 0.9f, EYES_HAPPY);
  static const uint8_t petals[] = {Q4, Q2, Q5, M_WHITE};
  int n = min<uint32_t>(jobs, 16);
  for (int i = 0; i < n; i++) {
    float g = constrain(t * 1.5f - i * 0.25f, 0.0f, 1.0f);   // they grow once
    if (g <= 0) continue;
    int col = i % 8, x = 25 + col * 33, y = (i < 8 ? 234 : 206) - col % 2 * 8;
    int top = y - (int)(22 * g);
    c.fillRect(x - 1, top, 3, y - top, Q3);
    for (int j = 0; j < 5; j++)
      c.fillCircle(x + (int)roundf(cosf(j * 1.257f) * 6 * g), top + (int)roundf(sinf(j * 1.257f) * 6 * g), (int)(4 * g), petals[i % 4]);
    c.fillCircle(x, top, (int)(3 * g), Q6);
  }
  char b[40];
  if (jobs == 1) strlcpy(b, "1 job, 1 flower", sizeof(b));
  else if (jobs <= 16) snprintf(b, sizeof(b), "%lu jobs, %lu flowers", (unsigned long)jobs, (unsigned long)jobs);
  else snprintf(b, sizeof(b), "%lu jobs this week", (unsigned long)jobs);
  ideaTitle(c, b);
}

void drawFish(TFT_eSprite& c, float t, uint32_t subs) {
  c.fillRect(0, 205, 280, 35, Q1);
  for (int i = 0; i < 5; i++) thickLine(c, 20 + i * 60, 205, 20 + i * 60 + sinf(t * 2 + i) * 8, 165, 5, Q2);
  static const uint8_t colors[] = {Q3, Q4, Q5};
  int n = min<uint32_t>(subs, 12);
  for (int i = 0; i < n; i++) {
    int lane = i % 4, d = lane % 2 ? -1 : 1;
    float q = part(t / 9 + (n <= 4 ? i * 0.33f : i / 4 / 3.0f + lane * 0.13f));
    int x = d > 0 ? (int)(q * 340) - 30 : 310 - (int)(q * 340);
    int y = 66 + lane * 34 + (int)(sinf(t * 3 + i) * 4);
    uint8_t color = colors[(i + i / 4) % 3];
    c.fillEllipse(x, y, 20, 12, color);
    c.fillTriangle(x - d * 16, y, x - d * 32, y - 11, x - d * 32, y + 11, color);
    c.fillCircle(x + d * 10, y - 3, 3, M_DARK);
  }
  for (int i = 0; i < 6; i++) c.fillCircle(30 + i * 45, 200 - (int)(t * 35 + i * 40) % 160, 3, Q6);
  char b[40], count[16];
  cardNumber(subs, count, sizeof(count));
  if (subs == 1) strlcpy(b, "1 subscriber, 1 fish", sizeof(b));
  else if (subs <= 12) snprintf(b, sizeof(b), "%s subscribers, %s fish", count, count);
  else snprintf(b, sizeof(b), "%s subscribers", count);
  ideaTitle(c, b);
}

void drawBuilding(TFT_eSprite& c, float t, uint32_t minutes) {
  c.fillRect(0, 200, 280, 40, Q1);
  uint32_t bricks = min(minutes / BRICK_MINUTES, HOUSE_BRICKS);
  bool finished = bricks == HOUSE_BRICKS;
  int n = min<int>(bricks, (int)(t * 12));                   // one short build-up
  for (int i = 0; i < n; i++) c.fillRect(130 + i % 6 * 20, 186 - i / 6 * 15, 18, 13, Q2);
  finished = finished && t > 2.2f;
  if (finished) {
    c.fillTriangle(122, 140, 256, 140, 189, 88, Q3);
    c.fillRect(178, 165, 24, 35, Q4);
    c.fillRect(140, 152, 20, 18, Q5);
  }
  ideaMascot(c, 70, 200, 1, finished ? EYES_HAPPY : EYES_OPEN, sinf(t * 8) > 0);
  c.fillRect(44, 141, 52, 8, Q6);                            // the helmet
  c.fillRect(54, 129, 32, 13, Q6);
  ideaTitle(c, finished ? "House finished!" : "1 brick = 10 minutes");
}

// Like the counter in an old car: a digit moves on when all digits below pass 9.
void drawCounter(TFT_eSprite& c, float t, uint32_t views) {
  int n = 1;
  for (uint32_t v = views; v >= 10; v /= 10) n++;
  float left = 1 - min(1.0f, t / 3);
  double value = views * (1.0 - (double)left * left * left);
  int step = n <= 4 ? 56 : 264 / n, wide = step - (n <= 4 ? 8 : 5), from = 140 - (n * step - (step - wide)) / 2;
  const GFXfont* font = n <= 6 ? &NightClock : &FreeSansBold18pt7b;
  uint32_t whole = (uint32_t)value;
  double moving = value - whole;
  uint32_t power = 1;
  bool turns = true;
  for (int i = n - 1; i >= 0; i--) {
    int x = from + i * step, digit = whole / power % 10, up = turns ? (int)(moving * 70) : 0;
    c.fillRect(x, 75, wide, 70, Q1);
    char b[2] = { (char)('0' + digit), 0 };
    cardText(c, b, x + wide / 2, 110 - up, font, MC_DATUM, M_DARK);
    if (up) {
      b[0] = '0' + (digit + 1) % 10;
      cardText(c, b, x + wide / 2, 180 - up, font, MC_DATUM, M_DARK);
    }
    turns = turns && digit == 9;
    power *= 10;
  }
  c.fillRect(0, 0, 280, 75, M_BG);
  c.fillRect(0, 145, 280, 95, M_BG);
  ideaMascot(c, 140, 222, 0.9f, EYES_HAPPY);
  ideaTitle(c, "All your views", 38);
}

void drawStadium(TFT_eSprite& c, uint32_t subs) {
  c.fillEllipse(140, 136, 132, 86, Q1);
  c.fillEllipse(140, 136, 80, 42, Q2);
  c.drawEllipse(140, 136, 66, 32, M_WHITE);
  c.drawEllipse(140, 136, 65, 31, M_WHITE);
  for (int i = 0; i < 100; i++) {
    float a = i / 2 * 0.12566f + 1.571f, r = i % 2 ? 0.82f : 1;
    c.fillCircle(140 + (int)roundf(cosf(a) * 118 * r), 136 + (int)roundf(sinf(a) * 74 * r), i % 2 ? 3 : 4, (uint32_t)i < subs ? M_ORANGE : Q3);
  }
  ideaMascot(c, 140, 151, 0.6f, EYES_HAPPY, true);
  char b[32], n[16];
  cardNumber(subs, n, sizeof(n));
  snprintf(b, sizeof(b), subs < 100 ? "%s of 100 seats" : "Full! %s fans", n);
  ideaTitle(c, b);
}

void drawTree(TFT_eSprite& c, float t) {
  static const char* const names[] = {"Spring", "Summer", "Autumn", "Winter"};
  int season = seasonNow();
  if (season < 0) season = 3;
  c.fillRect(0, 200, 280, 40, Q1);
  c.fillRect(172, 120, 16, 82, Q2);
  thickLine(c, 180, 140, 145, 105, 7, Q2);
  thickLine(c, 180, 130, 215, 95, 7, Q2);
  if (season < 3) for (int i = 0; i < 14; i++) c.fillCircle(135 + i * 31 % 95, 60 + i * 23 % 65, 17, Q3);
  if (season == 2) for (int i = 0; i < 6; i++) c.fillRect(120 + i * 24, 110 + (int)(t * 40 + i * 30) % 95, 7, 5, Q3);
  if (season == 3) for (int i = 0; i < 20; i++) c.fillCircle(i * 47 % 280, (int)(i * 31 + t * 30) % 200, 3, M_WHITE);
  ideaMascot(c, 70, 205, 1, EYES_HAPPY);
  ideaTitle(c, names[season]);
}

void drawCat(TFT_eSprite& c, float t) {
  c.fillRect(0, 195, 280, 45, Q1);
  ideaMascot(c, 85, 205, 1.2f, EYES_HAPPY);
  int b = (int)roundf(sinf(t * 2) * 2);
  thickLine(c, 230, 195, 252, 178 + sinf(t * 3) * 8, 8, Q2);
  c.fillEllipse(195, 190 - b, 40, 22 + b, Q2);
  c.fillCircle(165, 180, 17, Q2);
  dayQuad(c, 151, 172, 153, 152, 163, 166, 160, 176, Q2);
  dayQuad(c, 167, 166, 177, 152, 179, 172, 170, 176, Q2);
  c.fillRect(157, 180, 6, 2, M_DARK);
  c.fillRect(169, 180, 6, 2, M_DARK);
  for (int i = 0; i < 3; i++)
    cardText(c, "z", 185 + i * 13, 140 - i * 15 - (int)(sinf(t * 2 + i) * 3), i ? &FreeSansBold12pt7b : &FreeSansBold9pt7b);
  ideaTitle(c, "A cat is here");
}

void drawMoonTrip(TFT_eSprite& c, float t, uint32_t views) {
  for (int i = 0; i < 22; i++) if (sinf(t * 2 + i * 1.7f) > -0.6f) c.fillRect(i * 73 % 280, i * 47 % 150, 2, 2, M_WHITE);
  c.fillCircle(20, 215, 55, Q1);
  c.fillCircle(5, 200, 20, Q2);
  c.fillCircle(245, 50, 30, Q3);
  c.fillCircle(238, 42, 5, Q4);
  thickLine(c, 60, 190, 220, 68, 2, Q5);
  float s = fmodf(t, 5), x = 70 + s * 20, y = 182 - s * 15;
  const float si = sinf(0.9f), co = cosf(0.9f);
  auto px = [&](float a, float b) { return (int)roundf(x + a * co - b * si); };
  auto py = [&](float a, float b) { return (int)roundf(y + a * si + b * co); };
  float fire = 34 + sinf(t * 30) * 5;
  c.fillTriangle(px(-8, 20), py(-8, 20), px(8, 20), py(8, 20), px(0, fire), py(0, fire), Q8);
  dayQuad(c, px(-12, -10), py(-12, -10), px(12, -10), py(12, -10), px(12, 20), py(12, 20), px(-12, 20), py(-12, 20), Q6);
  c.fillTriangle(px(-12, -10), py(-12, -10), px(12, -10), py(12, -10), px(0, -34), py(0, -34), M_ORANGE);
  c.fillCircle(px(0, 2), py(0, 2), 7, Q7);
  char b[24], n[16];
  cardNumber(views, n, sizeof(n));
  snprintf(b, sizeof(b), "%s km", n);
  cardText(c, b, 185, 184, &FreeSansBold12pt7b);
  cardText(c, views < 384400 ? "of 384,400 km" : "The Moon is reached!", 185, 208, nullptr);
}

void drawBird(TFT_eSprite& c, float t) {
  c.fillCircle(240, 62, 20, Q1);
  ideaMascot(c, 110, 210, 1.3f, EYES_HAPPY);
  float q = min(1.0f, t / 2);                                // it lands once and stays
  int x = 270 - (int)(q * 160), y = 60 + (int)(q * 74) - (q < 1 ? 0 : (int)(fabsf(sinf(t * 6)) * 4));
  c.fillEllipse(x, y, 16, 11, Q2);
  c.fillCircle(x - 12, y - 8, 8, Q2);
  c.fillTriangle(x - 19, y - 9, x - 29, y - 6, x - 19, y - 4, Q3);
  c.fillCircle(x - 14, y - 10, 2, M_DARK);
  c.fillTriangle(x + 12, y, x + 30, y - 6, x + 28, y + 5, Q4);
  if (q < 1) c.fillTriangle(x - 4, y, x + 12, y, x + 8, y - (int)(22 * sinf(t * 20)), Q4);
  ideaTitle(c, "Good morning!");
}

// e = ms since the screen opened.
void drawIdea(TFT_eSprite& c, Card card, uint32_t e) {
  static uint32_t before = 0;
  static uint8_t funny = 0;
  if (card == CARD_FUNNY) {
    if (e < before) funny = (funny + 1 + random(2)) % 3;     // never the same one again
    before = e;
  }
  float t = e / 1000.0f;
  switch (card) {
    case CARD_FUNNY:    drawFunny(c, t, funny); break;
    case CARD_GARDEN:   drawGarden(c, t, weekNow().jobs); break;
    case CARD_FISH:     drawFish(c, t, sChannel.subs); break;
    case CARD_BUILDING: drawBuilding(c, t, weekNow().minutes); break;
    case CARD_COUNTER:  drawCounter(c, t, sYtViews); break;
    case CARD_STADIUM:  drawStadium(c, sChannel.subs); break;
    case CARD_TREE:     drawTree(c, t); break;
    case CARD_CAT:      drawCat(c, t); break;
    case CARD_MOON:     drawMoonTrip(c, t, sYtViews); break;
    default:            drawBird(c, t); break;
  }
}
