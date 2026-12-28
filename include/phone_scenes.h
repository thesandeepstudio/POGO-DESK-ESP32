// The four phone screens: welcome home, phone battery low, someone is calling, new message.
// What the phone says comes in through phone.h. Included by cards.h, after ideas.h.
#pragma once

bool isPhoneCard(Card card) { return card >= CARD_WELCOME && card <= CARD_MESSAGE; }

// --- When ---
// On hold (user, 28 December): the signals of the phone app do not come on screen.
// To bring them back: true here, and their three buttons in webpage.h.
const bool PHONE_SIGNALS = false;
const uint32_t PHONE_NEWS_SEC = 600;           // older news is not shown any more
const uint32_t MESSAGE_EVERY_MS = 120000;      // a busy chat must not fill the screen
uint32_t sMessageShownAt = 0;                  // millis()
uint32_t sCallShown = 0, sBatteryShown = 0, sMessageShown = 0;   // the signal that was on screen

bool phoneNews(uint32_t at, uint32_t shown) { return at && at != shown && upSeconds() - at < PHONE_NEWS_SEC; }

bool callDue() { return PHONE_SIGNALS && sPhoneCall && sPhoneCallAt != sCallShown; }

// Not at night, only the call may light up the room.
Card phoneDue() {
  int hour = hourNow();
  if (hour < 7) return CARD_NONE;
  if (phoneNews(sPhoneWelcomeAt, 0)) return CARD_WELCOME;     // until midnight
  if (!PHONE_SIGNALS || hour >= 22) return CARD_NONE;
  if (sPhoneBattery <= 15 && phoneNews(sPhoneBatteryAt, sBatteryShown)) return CARD_PHONELOW;
  if (phoneNews(sPhoneMessageAt, sMessageShown) &&
      (!sMessageShownAt || millis() - sMessageShownAt >= MESSAGE_EVERY_MS)) return CARD_MESSAGE;
  return CARD_NONE;
}

struct PhoneNow { uint32_t call, battery, message; };
PhoneNow phoneNow() { return { sPhoneCallAt, sPhoneBatteryAt, sPhoneMessageAt }; }

// A signal that came during the screen is not lost: only the one from before counts as seen.
void phoneDone(Card card, const PhoneNow& before) {
  if (card == CARD_WELCOME) sPhoneWelcomeAt = 0;
  else if (card == CARD_CALL) sCallShown = before.call;
  else if (card == CARD_PHONELOW) sBatteryShown = before.battery;
  else { sMessageShown = before.message; sMessageShownAt = max<uint32_t>(millis(), 1); }
}

uint32_t phoneCardMs(Card card) {
  return card == CARD_CALL ? 60000 : card == CARD_MESSAGE ? 6500 : 8500;
}

// --- Drawing ---
void phonePalette(Card card, uint16_t* palette) {
  auto paint = [&](uint8_t i, uint32_t rgb) { palette[i] = tft.color24to16(rgb); };
  paint(M_DARK, 0x141413);
  paint(M_TEXT, 0x141413);
  paint(M_GREY, 0x2B2F3F);                     // the phone's screen
  paint(M_LIGHT, 0xCDCABE);
  paint(M_RED, 0xCD3C32);
  if (card == CARD_WELCOME) {
    paint(M_BG, 0xF3D9B8);
    paint(M_GROUND, 0x7D4F2B);
    paint(M_BROWN, 0x8A5A33);
    paint(M_BOX, 0x8F3B2C);                    // door
    paint(M_SIGN, 0xA84D3B);
    paint(M_PALE, 0xE67F63);                   // the sky outside
    paint(M_YELLOW, 0xFFE08A);
    paint(M_GREY, 0x5A4668);
    paint(M_GREEN, 0x7FAE5E);
    paint(M_BLUE, 0x5F7891);
    paint(M_LIGHT, 0x95602F);                  // light on the floor
  } else if (card == CARD_PHONELOW) {
    paint(M_BG, 0xFDD9D6);
    paint(M_GROUND, 0xE9B0A6);
    paint(M_GREEN, 0x7FD05A);
    paint(M_PALE, 0xD0E3BF);                   // both grounds while it charges
    paint(M_BOX, 0x9CC07A);
    paint(M_BROWN, 0xA62E25);
    paint(M_SIGN, 0x72746C);
  } else if (card == CARD_CALL) {
    paint(M_BG, 0xD0E3BF);
    paint(M_PALE, 0xBFE3C4);
    paint(M_GREEN, 0x5A9040);
  } else {
    paint(M_BG, 0xDBE9D8);
    paint(M_GROUND, 0x9CC07A);
    paint(M_GREEN, 0x2C7A3F);
  }
}

float ease(float t, float a, float b) {
  float p = constrain((t - a) / (b - a), 0.0f, 1.0f);
  return p * p * (3 - 2 * p);
}
int between(float a, float b, float p) { return (int)roundf(a + (b - a) * p); }
int hopUp(float t, float speed, float high) { return (int)(fabsf(sinf(t * speed)) * high); }

void phonePogo(TFT_eSprite& c, int x, int feet, int k, int armL, int armR, MascotEyes eyes, int look = 0) {
  JobBox b = { c, x - k, feet - 80 * k / 64, k };
  drawMascot(b, 0, 0, armL, armR, M_ORANGE, eyes, look);
}

void phoneText(TFT_eSprite& c, const char* text, uint8_t color) {
  c.setFreeFont(&FreeSansBold12pt7b);
  cardText(c, text, 140, 217, c.textWidth(text) <= 268 ? &FreeSansBold12pt7b : &FreeSansBold9pt7b, MC_DATUM, color);
}

void phoneBody(TFT_eSprite& c, int x, int y, int w, int h, uint8_t screen) {
  c.fillRect(x + 3, y, w - 6, h, M_DARK);
  c.fillRect(x, y + 3, w, h - 6, M_DARK);
  c.fillRect(x + 4, y + 7, w - 8, h - 16, screen);
}

void phoneHeart(TFT_eSprite& c, int x, int y, uint8_t color) {
  static const uint8_t rows[] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};
  for (int r = 0; r < 6; r++) for (int i = 0; i < 7; i++)
    if (rows[r] >> i & 1) c.fillRect(x - 10 + i * 3, y - 9 + r * 3, 3, 3, color);
}

void drawWelcomeCard(TFT_eSprite& c, float t) {
  float open = ease(t, 1, 1.7f) * (1 - ease(t, 7.6f, 8.2f)), run = ease(t, 1.8f, 2.9f);
  bool here = t > 2.9f && t < 7.6f;
  c.fillRect(0, 190, 280, 50, M_GROUND);
  c.fillRect(22, 44, 54, 42, M_WHITE);                        // a picture on the wall
  c.fillRect(27, 49, 44, 32, M_GREEN);
  c.fillTriangle(27, 80, 45, 60, 62, 80, M_BLUE);
  c.fillTriangle(48, 80, 63, 64, 70, 80, M_BLUE);
  c.fillRect(184, 34, 82, 156, M_BROWN);
  c.fillRect(192, 42, 66, 148, M_PALE);                       // outside
  c.fillCircle(226, 102, 16, M_YELLOW);
  c.fillTriangle(192, 150, 214, 122, 236, 150, M_GREY);
  c.fillTriangle(222, 150, 246, 128, 257, 150, M_GREY);
  c.fillRect(192, 146, 66, 44, M_GREY);
  if (open > 0.05f) {
    int l = between(192, 120, open), r = between(258, 279, open);
    c.fillTriangle(192, 190, 257, 190, l, 239, M_LIGHT);
    c.fillTriangle(257, 190, l, 239, r, 239, M_LIGHT);
  }
  int door = between(66, 12, open);
  c.fillRect(192, 42, door, 148, M_BOX);
  if (door > 40) {
    c.fillRect(200, 54, door - 16, 54, M_SIGN);
    c.fillRect(200, 120, door - 16, 58, M_SIGN);
  }
  c.fillRect(192 + door - 9, 114, 5, 9, M_YELLOW);
  bool runs = t > 1.8f && t < 2.9f;
  int up = here ? hopUp(t, 5, 14) : runs ? hopUp(t, 14, 6) : 0;
  phonePogo(c, between(66, 118, run), 200 - up, 64, here ? -26 : 8, here ? -28 + (int)(sinf(t * 12) * 7) : 8,
            here ? EYES_HAPPY : t < 1 ? EYES_BLINK : EYES_OPEN, t > 1 && !here ? 6 : 0);
  if (here) for (int i = 0; i < 4; i++) {
    float p = fmodf(t * 0.45f + i / 4.0f, 1);
    phoneHeart(c, 60 + i * 36 + (int)(sinf(t * 2 + i) * 4), 120 - (int)(p * 96), i % 2 ? M_RED : M_ORANGE);
  }
  phoneText(c, here ? "Welcome home!" : t < 1 ? "zzz" : t > 7 ? "Good to see you" : "Someone is here!", M_WHITE);
}

void drawPhoneLowCard(TFT_eSprite& c, float t, int percent) {
  bool power = t > 4.2f;
  if (power) c.fillRect(0, 0, 280, 196, M_PALE);
  c.fillRect(0, 196, 280, 44, power ? M_BOX : M_GROUND);
  int b = power ? between(percent, 80, ease(t, 4.6f, 7.6f)) : percent;
  int shake = !power && fmodf(t, 1) < 0.4f ? (int)(sinf(t * 30) * 2) : 0;
  const int X = 180 + shake, Y = 45, mid = X + 35;             // the phone's screen, 70 wide
  phoneBody(c, 176 + shake, 38, 78, 142, M_GREY);
  c.fillRect(mid - 22, Y + 24, 44, 72, M_WHITE);
  c.fillRect(mid - 9, Y + 17, 18, 7, M_WHITE);
  c.fillRect(mid - 18, Y + 28, 36, 64, M_GREY);
  int full = max(2, 64 * b / 100);
  if (power || (int)(t * 3) % 2) c.fillRect(mid - 18, Y + 92 - full, 36, full, b > 40 ? M_GREEN : b > 20 ? M_YELLOW : M_RED);
  if (power) {
    c.fillTriangle(mid + 4, Y + 38, mid - 13, Y + 64, mid + 2, Y + 64, M_WHITE);
    c.fillTriangle(mid - 5, Y + 84, mid + 13, Y + 55, mid - 2, Y + 55, M_WHITE);
  }
  char text[8];
  snprintf(text, sizeof(text), "%d%%", b);
  cardText(c, text, mid, Y + 112, &FreeSansBold9pt7b, MC_DATUM, M_WHITE);

  int x = t < 1 ? -70 : between(-60, 92, ease(t, 1, 3));
  float in = ease(t, 3.2f, 4.1f);                             // the plug goes into the phone
  int px = t < 3.2f ? x + 62 : between(154, 215, in), py = t < 3.2f ? 168 : between(168, 186, in);
  if (t > 1) {
    int bend = max(0, px - 30);
    c.fillRect(0, 204, bend, 5, M_DARK);
    if (px > 30) thickLine(c, bend, 206, px, py + 12, 5, M_DARK);
    c.fillRect(px - 9, py, 18, 14, M_WHITE);
    c.fillRect(px - 9, py + 10, 18, 4, M_LIGHT);
    c.fillRect(px - 5, py - 7, 10, 8, M_SIGN);
  }
  int up = power ? hopUp(t, 5, 8) : t > 1 && t < 3 ? hopUp(t, 12, 5) : 0;
  if (t > 1) phonePogo(c, x, 204 - up, 58, power ? -24 : 8, t < 3.2f ? 6 : power ? -24 : 14, power ? EYES_HAPPY : EYES_OPEN, 5);
  if (t < 1) cardText(c, text, 84, 104, &FreeSansBold24pt7b, MC_DATUM, M_BROWN);
  if (power) cardText(c, "Yum, power!", 90, 58, &FreeSansBold12pt7b);
  else cardText(c, "Phone is hungry", 140, 224, &FreeSansBold12pt7b);
}

void drawCallCard(TFT_eSprite& c, float t) {
  bool ring = fmodf(t, 2) < 1.2f;
  if (ring) {
    c.fillSprite(M_PALE);
    for (int i = 0; i < 3; i++) {
      float q = fmodf(t * 1.6f + i / 3.0f, 1);
      int w = 56 + (int)(q * 110), h = 70 + (int)(q * 70), thick = q < 0.5f ? 5 : 2;
      for (int k = 0; k < thick; k++) c.drawRect(140 - w + k, 96 - h + k, 2 * (w - k), 2 * (h - k), M_WHITE);
    }
  }
  int s = ring ? (int)roundf(sinf(t * 46) * 4) : 0;
  phonePogo(c, 140 + s / 2, 196, 67, -30, -30, EYES_OPEN);
  int x = 106 + s, y = ring ? 12 : 15;
  phoneBody(c, x, y, 68, 100, M_GREY);
  c.fillRect(x + 12, y + 18, 44, 56, M_GREEN);
  static const uint16_t horn[] = {0x600, 0x700, 0x700, 0x300, 0x380, 0x1D8, 0x0FC, 0x03E, 0x00C};
  for (int r = 0; r < 9; r++) for (int i = 0; i < 11; i++)
    if (horn[r] >> (10 - i) & 1) c.fillRect(x + 14 + i * 4, y + 28 + r * 4, 4, 4, M_WHITE);
  phoneText(c, "Your phone is ringing!", M_TEXT);
}

void drawMessageCard(TFT_eSprite& c, float t, const char* app) {
  c.fillRect(0, 190, 280, 50, M_GROUND);
  bool got = t > 2.2f;
  float p = ease(t, 0.4f, 2.2f);
  int up = t > 1.9f && t < 2.4f ? (int)(sinf((t - 1.9f) / 0.5f * PI) * 18) : 0;
  phonePogo(c, got ? 74 : 100, 200 - up, got ? 54 : 64, got ? -10 : 8, got ? -26 : t > 1.2f ? -32 : 8,
            got ? EYES_HAPPY : EYES_OPEN, got ? 0 : 6);
  if (!got && t > 0.4f) {                                     // the letter flies in
    int x = between(300, 150, p), y = between(20, 92, p) + (int)(sinf(t * 5) * 10 * (1 - p));
    for (int i = 3; i < 7; i++) c.fillRect(x + i * 18, y - i * 7 + (int)(sinf((t - i * 0.08f) * 5) * 8), 7, 3, M_WHITE);
    int w = sinf(t * 24) > 0 ? -12 : 6;
    c.fillTriangle(x - 9, y - 18, x - 27, y - 26 + w, x - 38, y - 16 + w, M_WHITE);
    c.fillTriangle(x + 9, y - 18, x + 27, y - 26 + w, x + 38, y - 16 + w, M_WHITE);
    c.fillRect(x - 29, y - 20, 58, 40, M_WHITE);
    c.fillTriangle(x - 29, y - 20, x + 28, y - 20, x, y + 6, M_LIGHT);
    c.fillRect(x - 4, y - 2, 8, 7, M_RED);
  } else if (got) {
    float u = ease(t, 2.2f, 2.6f);
    int w = max(4, (int)(64 * u)), h = max(3, (int)(44 * u)), y = 100 + (int)(sinf(t * 2.4f) * 2);
    c.fillRect(196 - w, y - h, 2 * w, 2 * h, M_WHITE);
    if (t < 3.6f) {
      c.fillTriangle(196 - w, y - h, 195 + w, y - h, 196, y + h / 3, M_LIGHT);
      c.fillRect(187, y - 4, 18, 16, M_RED);
    } else {
      c.fillTriangle(132, y - 44, 259, y - 44, 196, y - 80, M_LIGHT);
      c.setFreeFont(&FreeSansBold12pt7b);
      const GFXfont* font = c.textWidth(app) <= 120 ? &FreeSansBold12pt7b : &FreeSansBold9pt7b;
      cardText(c, app, 196, y - 14, font, MC_DATUM, M_GREEN);
      cardText(c, "New message", 196, y + 14, nullptr);
    }
  }
  phoneText(c, got ? "You have mail!" : t > 0.4f ? "Oh! Catch it!" : "Quiet day", M_TEXT);
}

// e = ms since the screen started. A test shows the numbers of the approved pictures.
void drawPhoneCard(TFT_eSprite& c, Card card, uint32_t e) {
  float t = card == CARD_CALL ? e % 60000 / 1000.0f : min(e, phoneCardMs(card)) / 1000.0f;
  if (card == CARD_WELCOME) drawWelcomeCard(c, t);
  else if (card == CARD_PHONELOW) drawPhoneLowCard(c, t, sCardTest ? 15 : sPhoneBattery);
  else if (card == CARD_CALL) drawCallCard(c, t);
  else drawMessageCard(c, t, sCardTest ? "WhatsApp" : sPhoneApp[0] ? sPhoneApp : "Phone");
}
