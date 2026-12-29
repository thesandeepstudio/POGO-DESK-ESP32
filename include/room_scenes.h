// Six screens for the temperature and humidity sensor (DHT22): room and outside, what to
// wear, the thirsty plant, the foggy glass, the warmest moment of the week, window open.
// No mascot in them. Included by cards.h, after the drawing helpers.
#pragma once

bool isRoomCard(Card card) { return card >= CARD_ROOMOUT && card <= CARD_WINDOW; }

// --- When ---

const uint32_t ROOM_LONG_MS = 5 * 60000UL;           // dry or humid this long before Pogo says it
const uint32_t AIR_EVERY_MS = 2 * 3600000UL, WINDOW_EVERY_MS = 3600000UL;
const float AIR_DRY = 30, AIR_FOG = 80, WINDOW_DROP = 2;   // %, %, degrees within 10 minutes
const int WEAR_COAT = 18, WEAR_SHORTS = 27;

struct RoomDay { uint32_t day; int16_t warm10, minute; };   // the warmest moment of one day
RoomDay sRoomWeek[7] = {};                           // place = day number % 7
bool sRoomWeekNew = false;
uint32_t sDrySince = 0, sFogSince = 0, sDryAt = 0, sFogAt = 0, sWindowAt = 0;
bool sWindowDue = false;
float sRoomMinutes[10];                              // one temperature a minute
int sRoomMinuteCount = 0;
volatile uint8_t sFogWipes = 0;                      // waves of the hand on the foggy glass

bool roomFresh() { return sDhtOkAt && millis() - sDhtOkAt < 60000 && !isnan(lastKnownTemp) && !isnan(lastKnownHum); }

void roomBegin() {
  Preferences p;
  if (!p.begin("room", false)) return;
  if (p.getBytesLength("week") == sizeof(sRoomWeek)) p.getBytes("week", sRoomWeek, sizeof(sRoomWeek));
  p.end();
}

// After every good reading, about every 3 seconds.
void roomTick() {
  static uint32_t minuteAt = 0, savedAt = 0, lastAt = 0;
  static float before = NAN;
  uint32_t now = max<uint32_t>(millis(), 1);
  if (lastAt && now - lastAt > 60000) { sRoomMinuteCount = 0; before = NAN; sDrySince = sFogSince = 0; }   // the sensor was away
  lastAt = now;
  float t = lastKnownTemp, h = lastKnownHum;

  if (h >= AIR_DRY) sDrySince = 0; else if (!sDrySince) sDrySince = now;
  if (h <= AIR_FOG) sFogSince = 0; else if (!sFogSince) sFogSince = now;

  float sure = isnan(before) ? t : max(t, before);   // two readings, so one wrong one does nothing
  before = t;
  float warmest = -100;
  for (int i = 0; i < sRoomMinuteCount; i++) warmest = max(warmest, sRoomMinutes[i]);
  if (warmest - sure >= WINDOW_DROP && (!sWindowAt || now - sWindowAt >= WINDOW_EVERY_MS)) sWindowDue = true;
  if (sWindowDue && warmest - sure < WINDOW_DROP / 2) sWindowDue = false;
  if (!sRoomMinuteCount || now - minuteAt >= 60000) {
    minuteAt = now;
    if (sRoomMinuteCount == 10) memmove(sRoomMinutes, sRoomMinutes + 1, 9 * sizeof(float));
    else sRoomMinuteCount++;
    sRoomMinutes[sRoomMinuteCount - 1] = t;
  }

  uint32_t today = dayNumber();
  if (today) {
    RoomDay& d = sRoomWeek[today % 7];
    int warm10 = lroundf(t * 10);
    if (d.day != today || warm10 > d.warm10) { d = { today, (int16_t)warm10, (int16_t)minuteNow() }; sRoomWeekNew = true; }
  }
  if (sRoomWeekNew && now - savedAt >= 1800000UL) {
    savedAt = now;
    sRoomWeekNew = false;
    Preferences p;
    p.begin("room", false);
    p.putBytes("week", sRoomWeek, sizeof(sRoomWeek));
    p.end();
  }
}

// The last 7 days, today at the end. warm10 = -1000 when there is nothing for that day.
int roomWeek(RoomDay* out) {
  uint32_t today = dayNumber();
  int known = 0;
  for (int i = 0; i < 7; i++) {
    uint32_t day = today - 6 + i;
    out[i] = sRoomWeek[day % 7];
    if (!today || out[i].day != day) out[i] = { day, -1000, 0 };
    else known++;
  }
  return known;
}

Card airCard() {
  if (!roomFresh()) return CARD_NONE;
  uint32_t now = millis();
  if (sWindowDue) return CARD_WINDOW;
  if (sDrySince && now - sDrySince >= ROOM_LONG_MS && (!sDryAt || now - sDryAt >= AIR_EVERY_MS)) return CARD_DRY;
  if (sFogSince && now - sFogSince >= ROOM_LONG_MS && (!sFogAt || now - sFogAt >= AIR_EVERY_MS)) return CARD_FOG;
  return CARD_NONE;
}

void airDone(Card card) {
  uint32_t now = max<uint32_t>(millis(), 1);
  if (card == CARD_WINDOW) { sWindowAt = now; sWindowDue = false; sRoomMinuteCount = 0; }
  else if (card == CARD_DRY) sDryAt = now;
  else sFogAt = now;
}

bool roomCardReady(Card card) {
  RoomDay week[7];
  if (card == CARD_ROOMWEEK) return roomWeek(week) >= 2;
  return roomFresh() && (card != CARD_ROOMOUT || weatherNow().known);
}

// --- Drawing ---

// Every screen has its own colors at these places.
enum RoomColor : uint8_t { H1 = 3, H2, H3, H4, H5, H6, H7, H8 = 12, H9, H10, H11 };

void roomPalette(Card card, uint16_t* palette) {
  static const uint32_t colors[][12] = {   // background, H1 to H11
    {0xF7D3BF, 0xA9C9E8, 0x7F97B8, 0xC98A52, 0xDFE9F0, 0xCD3C32, 0xB5503F, 0x9C4334, 0xD0705C, 0x8A5A33, 0xFFF3B8, 0xF8B42C},   // sky, hill, floor, snow, lamp, sofa, arms, seat, wood, light, sun
    {0xCFE3F7, 0x8A5A33, 0x2F5D8A, 0x1D3F61, 0xF8B42C, 0xCD3C32, 0x5A91CD, 0x5A9040, 0xF7D3BF, 0xD0E3BF},                       // rail, coat, coat line, yellow, red, blue, green, hot background, fine background
    {0xEFD9A8, 0xC98A52, 0xF8B42C, 0xB5562F, 0xC96A40, 0xA58A3A, 0xA8604A},                                                     // floor, sun, pot, edge, leaves, flower
    {0x8FC3DD, 0xF8B42C, 0x6F8FB0, 0x6A9A6A, 0xDBE8EE, 0xE4EEF3, 0xA9C9D8, 0x2C4A5A},                                           // sun, hill, grass, fog, fog, drops, letters
    {0xCFE3F7, 0x7F97B8, 0xCD3C32, 0xF7EEE8},                                                                                   // hill, flag, floor
    {0xE4DCF0, 0xB98D6A, 0x9FD0EC, 0xCD3C32, 0xCDCABE, 0x5A9040, 0xF8B42C, 0xDD7552, 0xA62E25}                                  // floor, sky, curtain, sill, leaves, fold
  };
  static const uint8_t place[] = {M_BG, H1, H2, H3, H4, H5, H6, H7, H8, H9, H10, H11};
  const uint32_t* rgb = colors[card - CARD_ROOMOUT];
  for (int i = 0; i < 12; i++) palette[place[i]] = tft.color24to16(rgb[i]);
  palette[M_DARK] = palette[M_TEXT] = tft.color24to16(0x141413);
  palette[M_WHITE] = TFT_WHITE;
}

// A filled shape in steps of 4 pixels, like the rest of the drawing.
void roomShape(TFT_eSprite& c, std::initializer_list<float> list, uint8_t color) {
  const float* a = list.begin();
  int n = list.size() / 2;
  float top = 999, end = -999;
  for (int i = 0; i < n; i++) { top = min(top, a[i * 2 + 1]); end = max(end, a[i * 2 + 1]); }
  for (int y = floorf(top / 4) * 4; y < end; y += 4) {
    float m = y + 2, hit[8];
    int hits = 0;
    for (int i = 0; i < n && hits < 8; i++) {
      int j = (i + 1) % n;
      float y1 = a[i * 2 + 1], y2 = a[j * 2 + 1];
      if ((y1 <= m) != (y2 <= m)) hit[hits++] = a[i * 2] + (m - y1) / (y2 - y1) * (a[j * 2] - a[i * 2]);
    }
    std::sort(hit, hit + hits);
    for (int i = 0; i + 1 < hits; i += 2) {
      int from = lroundf(hit[i] / 4) * 4, to = lroundf(hit[i + 1] / 4) * 4;
      c.fillRect(from, y, max(4, to - from), 4, color);
    }
  }
}

void roomSun(TFT_eSprite& c, int x, int y, int r, float t, uint8_t color) {
  c.fillRect(x - r, y - r, r * 2, r * 2, color);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4, d = r + (i % 2 ? 6 : 10) + ((int)(t * 2) + i) % 2 * 3, k = i % 2 ? 1.12f : 1;
    c.fillRect(x + cosf(a) * d * k - 3, y + sinf(a) * d * k - 3, 6, 6, color);
  }
}

void roomCloud(TFT_eSprite& c, int x, int y, float k, uint8_t color) {
  c.fillRect(x - 24 * k, y, 48 * k, 12 * k, color);
  c.fillRect(x - 16 * k, y - 8 * k, 28 * k, 8 * k + 1, color);
  c.fillRect(x - 8 * k, y - 14 * k, 14 * k, 6 * k + 1, color);
}

void roomDegrees(TFT_eSprite& c, int degrees, int x, int y) {
  char b[12];
  snprintf(b, sizeof(b), "%d C", degrees);
  cardText(c, b, x, y, &FreeSansBold18pt7b);
}

void drawRoomOut(TFT_eSprite& c, float t, int room, int outside, int code, bool day) {
  c.fillRect(140, 0, 140, 240, H1);
  bool wet = weatherWet(code), snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  if (weatherSunny(code) && day) roomSun(c, 248, 66, 10, t, H11);
  else if (!weatherSunny(code)) { roomCloud(c, 176 + (int)(sinf(t * 0.4f) * 8), 64, 0.8f, M_WHITE); roomCloud(c, 246 - (int)(sinf(t * 0.4f) * 6), 76, 0.6f, M_WHITE); }
  roomShape(c, {140,152, 170,96, 190,124, 222,74, 256,120, 284,98, 284,190, 140,190}, H2);
  roomShape(c, {211,92, 222,74, 235,92}, M_WHITE);
  roomShape(c, {163,109, 170,96, 180,110}, M_WHITE);
  if (wet) for (int i = 0; i < 12; i++) {
    int y = 40 + (int)(t * (snow ? 34 : 130) + i * 31) % 132;
    c.fillRect(146 + i * 47 % 128, y, snow ? 4 : 2, snow ? 4 : 10, snow ? M_WHITE : H4);
  }
  c.fillRect(0, 176, 140, 64, H3);
  c.fillRect(140, 176, 140, 64, H4);
  int swing = (int)(sinf(t * 1.6f) * 2);
  c.fillRect(102, 0, 4, 48, M_DARK);
  roomShape(c, {94.0f + swing,48, 114.0f + swing,48, 124.0f + swing,68, 84.0f + swing,68}, H5);
  c.fillRect(98 + swing, 68, 12, 5, H10);
  c.fillRect(18, 128, 84, 30, H6);
  c.fillRect(24, 170, 8, 8, H9);
  c.fillRect(88, 170, 8, 8, H9);
  c.fillRect(24, 150, 72, 20, H8);
  c.fillRect(10, 140, 14, 36, H7);
  c.fillRect(96, 140, 14, 36, H7);
  c.fillRect(136, 0, 8, 240, H9);
  cardText(c, "Room", 46, 24, &FreeSansBold12pt7b);
  cardText(c, "Outside", 212, 24, &FreeSansBold12pt7b);
  roomDegrees(c, room, 68, 208);
  roomDegrees(c, outside, 212, 208);
}

void drawWear(TFT_eSprite& c, float t, int room) {
  int kind = room < WEAR_COAT ? 0 : room <= WEAR_SHORTS ? 1 : 2;
  if (kind) c.fillSprite(kind == 1 ? H9 : H8);
  int s = (int)roundf(sinf(t * 1.8f) * 2);            // the clothes swing a little
  c.fillRect(24, 40, 232, 10, H1);
  auto hook = [&](int x) { c.fillRect(x - 3, 50, 6, 14, M_DARK); };
  hook(140);
  if (kind == 0) {
    hook(56); hook(224);
    roomShape(c, {112.0f + s,76, 168.0f + s,76, 184.0f + s,96, 180.0f + s,172, 100.0f + s,172, 96.0f + s,96}, H2);
    c.fillRect(84 + s, 88, 18, 68, H2);
    c.fillRect(178 + s, 88, 18, 68, H2);
    c.fillRect(138 + s, 84, 4, 88, H3);
    for (int y = 100; y <= 156; y += 18) c.fillRect(128 + s, y, 6, 6, H4);
    c.fillRect(114 + s, 64, 52, 16, H5);
    c.fillRect(148 + s, 78, 16, 48, H5);
    for (int y = 86; y <= 114; y += 14) c.fillRect(148 + s, y, 16, 5, M_WHITE);
    c.fillRect(38 - s, 66, 36, 20, H6);
    c.fillRect(32 - s, 84, 48, 10, M_WHITE);
    c.fillRect(50 - s, 58, 12, 8, M_WHITE);
    for (int i = 0; i < 2; i++) {
      int x = 206 + i * 22 - s;
      c.fillRect(x, 64, 14, 24, H5);
      c.fillRect(i ? x + 14 : x - 5, 74, 5, 8, H5);
      c.fillRect(x - 1, 86, 16, 8, M_WHITE);
    }
  } else if (kind == 1) {
    roomShape(c, {108.0f + s,68, 172.0f + s,68, 208.0f + s,96, 192.0f + s,120, 176.0f + s,108, 176.0f + s,172, 104.0f + s,172, 104.0f + s,108, 88.0f + s,120, 72.0f + s,96}, H6);
    c.fillRect(126 + s, 66, 28, 8, H9);
    c.fillRect(132 + s, 74, 16, 5, H9);
    roomSun(c, 140 + s, 124, 9, t, H4);
  } else {
    c.fillRect(100 + s, 64, 80, 14, H4);
    c.fillRect(96 + s, 78, 88, 34, H4);
    c.fillRect(96 + s, 108, 38, 44, H4);
    c.fillRect(146 + s, 108, 38, 44, H4);
    for (int i = 0; i < 7; i++) c.fillRect(104 + i * 37 % 72 + s, 82 + i * 23 % 26, 6, 6, H5);
    for (int i = 0; i < 4; i++) c.fillRect((i % 2 ? 152 : 102) + i * 7 + s, 118 + i / 2 * 18, 6, 6, H5);
    c.fillRect(136 + s, 70, 3, 18, M_WHITE);
    c.fillRect(142 + s, 70, 3, 14, M_WHITE);
    hook(224);
    c.fillRect(200 - s, 64, 48, 5, M_DARK);          // sunglasses
    c.fillRect(200 - s, 66, 20, 16, M_DARK);
    c.fillRect(228 - s, 66, 20, 16, M_DARK);
    c.fillRect(203 - s, 69, 6, 4, M_WHITE);
    c.fillRect(231 - s, 69, 6, 4, M_WHITE);
  }
  roomDegrees(c, room, 70, 206);
  cardText(c, kind == 0 ? "Put on a coat" : kind == 1 ? "T-shirt is fine" : "Time for shorts", 194, 208,
           &FreeSansBold9pt7b);
}

void drawDry(TFT_eSprite& c, float t, int air) {
  c.fillRect(0, 186, 280, 54, H1);
  roomSun(c, 44, 48, 18, t, H2);
  float x = 140, y = 138, bend = 0.36f + sinf(t * 1.5f) * 0.012f;
  for (int k = 0; k < 9; k++) {
    float a = -PI / 2 + k * bend;
    x += cosf(a) * 11;
    y += sinf(a) * 11;
    c.fillRect((int)x - 3, (int)y - 5, 7, 11, H5);
    if (k == 1 || k == 3 || k == 5) {                  // leaves that hang down
      int side = k == 3 ? -1 : 1;
      for (int i = 0; i < 6; i++) c.fillRect((int)x + side * (4 + i * 3) - 3, (int)y + i * 5, 7, 8 - i / 2, H5);
    }
  }
  for (int i = 0; i < 5; i++) c.fillCircle(x + cosf(i * 1.257f + 0.3f) * 12, y + sinf(i * 1.257f + 0.3f) * 12, 8, H6);
  c.fillCircle(x, y, 7, H2);
  roomShape(c, {106,146, 174,146, 166,190, 114,190}, H3);
  c.fillRect(100, 134, 80, 12, H4);
  float fall = fmodf(t, 5) / 5;                        // one leaf falls
  c.fillRect(76 + (int)(sinf(fall * 9) * 10), 84 + (int)(fall * 98), 10, 5, H5);
  char b[16];
  snprintf(b, sizeof(b), "Air %d%%", air);
  cardText(c, b, 78, 212, &FreeSansBold18pt7b);
  cardText(c, "Too dry", 212, 213, &FreeSansBold12pt7b);
}

// Three waves wipe the glass, from the top to the bottom.
void drawFog(TFT_eSprite& c, float t, int air, int wipes) {
  roomSun(c, 206, 74, 18, t, H1);
  roomCloud(c, 70 + (int)(sinf(t * 0.3f) * 14), 62, 1, M_WHITE);
  roomShape(c, {0,178, 60,110, 110,160, 168,96, 230,160, 284,124, 284,240, 0,240}, H2);
  roomShape(c, {152,113, 168,96, 186,115}, M_WHITE);
  c.fillRect(0, 190, 280, 50, H3);
  for (int j = 0; j < 15; j++)
    for (int i = 0; i < 18; i++) {
      float wave = j * 16 + 8 - sinf(i * 16 / 34.0f) * 14;
      bool clear = wipes >= 3 || (wipes >= 1 && wave > 48 && wave < 112) || (wipes >= 2 && wave >= 112 && wave < 172);
      if (!clear) c.fillRect(i * 16, j * 16, 16, 16, (i + j) % 2 ? H4 : H5);
    }
  if (wipes < 3) for (int i = 0; i < 6; i++) c.fillRect(16 + i * 49, 176 + (int)(t * 12 + i * 37) % 60, 4, 14, H6);
  char b[16];
  snprintf(b, sizeof(b), "Air %d%%", air);
  cardText(c, b, 140, 26, &FreeSansBold18pt7b, MC_DATUM, H7);
  cardText(c, wipes >= 3 ? "All clear!" : "Wave to wipe the glass", 140, 218, wipes >= 3 ? &FreeSansBold12pt7b : &FreeSansBold9pt7b, MC_DATUM, wipes >= 3 ? M_TEXT : H7);
}

void drawRoomWeek(TFT_eSprite& c, float t, const RoomDay* week) {
  cardText(c, "Warmest this week", 140, 22, &FreeSansBold12pt7b);
  int low = 32000, high = -1000, best = 6;
  for (int i = 0; i < 7; i++) {
    if (week[i].warm10 == -1000) continue;
    low = min<int>(low, week[i].warm10);
    if (week[i].warm10 > high) { high = week[i].warm10; best = i; }
  }
  int range = max(high - low, 20);
  float x[9], y[9];
  for (int i = 0; i < 7; i++) {
    x[i + 1] = 22 + i * 39.4f;
    y[i + 1] = week[i].warm10 == -1000 ? 176 : 158 - 80.0f * (week[i].warm10 - low) / range;
  }
  x[0] = -6; y[0] = min(176.0f, y[1] + 14);
  x[8] = 286; y[8] = min(176.0f, y[7] + 14);
  for (int px = 0, k = 0; px < 280; px += 4) {
    while (k < 7 && x[k + 1] <= px) k++;
    int top = (int)((y[k] + (y[k + 1] - y[k]) * (px - x[k]) / (x[k + 1] - x[k])) / 4) * 4;
    c.fillRect(px, top, 4, 206 - top, H1);
    int snow = (int)(y[best + 1] + 16 + px / 4 % 3 * 4) - top;
    if (fabsf(px - x[best + 1]) < 24 && snow > 0) c.fillRect(px, top, 4, snow, M_WHITE);
  }
  int fx = (int)x[best + 1], fy = (int)y[best + 1];
  int w = (int)(sinf(t * 6) * 2), side = fx > 240 ? -1 : 1;
  c.fillRect(fx - 2, fy - 38, 4, 42, M_DARK);
  roomShape(c, {(float)fx + side * 2,(float)fy - 38, (float)fx + side * 30,(float)fy - 29 + w, (float)fx + side * 2,(float)fy - 20}, H2);
  static const char* const letters[] = {"T", "F", "S", "S", "M", "T", "W"};         // day 0 = Thursday, 1 January 1970
  static const char* const names[] = {"Thursday", "Friday", "Saturday", "Sunday", "Monday", "Tuesday", "Wednesday"};
  for (int i = 0; i < 7; i++) cardText(c, letters[week[i].day % 7], (int)x[i + 1], 194, nullptr);
  c.fillRect(0, 206, 280, 34, H3);
  char b[24];
  snprintf(b, sizeof(b), "%d C", (int)lroundf(high / 10.0f));
  cardText(c, b, 44, 222, &FreeSansBold12pt7b);
  snprintf(b, sizeof(b), "%s, %d:%02d", names[week[best].day % 7], week[best].minute / 60, week[best].minute % 60);
  cardText(c, b, 180, 222, &FreeSansBold9pt7b);
}

void drawWindow(TFT_eSprite& c, float t, int room) {
  c.fillRect(0, 186, 280, 54, H1);
  c.fillRect(68, 28, 128, 112, M_WHITE);
  c.fillRect(74, 34, 116, 100, H2);
  roomCloud(c, 106 + (int)(sinf(t * 0.5f) * 6), 66, 0.7f, M_WHITE);
  roomCloud(c, 160 - (int)(sinf(t * 0.5f) * 6), 108, 0.6f, M_WHITE);
  c.fillRect(130, 34, 4, 100, M_WHITE);
  c.fillRect(74, 82, 116, 4, M_WHITE);
  c.fillRect(62, 140, 140, 6, H4);
  float f = sinf(t * 3) * 8, g = sinf(t * 3 - 0.8f) * 8;   // the curtains fly
  roomShape(c, {62,24, 104,24, 136 + f,126, 94 + f,140}, H3);
  roomShape(c, {160,24, 204,24, 246 + g,128, 204 + g,146}, H3);
  roomShape(c, {82,24, 88,24, 118 + f,132, 110 + f,134}, H8);
  roomShape(c, {182,24, 188,24, 228 + g,136, 220 + g,138}, H8);
  for (int i = 0; i < 5; i++) {
    int x = 120 + (int)(t * 110 + i * 57) % 190;
    c.fillRect(x, 58 + i * 23, 28, 4, M_WHITE);
  }
  static const uint8_t leaf[] = {H5, H6, H7};
  for (int i = 0; i < 3; i++) {
    float p = fmodf(t * 0.5f + i / 3.0f, 1);
    c.fillRect(110 + (int)(p * 180), 74 + i * 34 + (int)(sinf(p * 12) * 12), 8, 6, leaf[i]);
  }
  roomDegrees(c, room, 60, 211);
  cardText(c, "Window open?", 196, 214, &FreeSansBold9pt7b);
}

// In a test (sCardTest) with example numbers where there is nothing real yet.
void drawRoomScene(TFT_eSprite& c, Card card, uint32_t e) {
  float t = e / 1000.0f;
  bool real = roomFresh();
  int room = lroundf(real ? lastKnownTemp : 19), air = lroundf(real ? lastKnownHum : 50);
  switch (card) {
    case CARD_ROOMOUT: {
      Weather w = weatherNow();
      drawRoomOut(c, t, room, w.known ? w.now : 8, w.known ? w.code : 0, !w.known || sunIsUp());
      break;
    }
    case CARD_WEAR:   drawWear(c, t, sCardTest ? (e / 3300 % 3 == 0 ? 12 : e / 3300 % 3 == 1 ? 21 : 30) : room); break;
    case CARD_DRY:    drawDry(c, t, sCardTest ? 26 : air); break;
    case CARD_FOG:    drawFog(c, t, sCardTest ? 84 : air, sFogWipes); break;
    case CARD_ROOMWEEK: {
      RoomDay week[7];
      if (roomWeek(week) < 2 && sCardTest) {
        static const int16_t warm[] = {192, 211, 204, 226, 219, 268, 240};
        for (int i = 0; i < 7; i++) { week[i].warm10 = warm[i]; week[i].minute = 910; }
      }
      drawRoomWeek(c, t, week);
      break;
    }
    default:          drawWindow(c, t, sCardTest ? 16 : room); break;
  }
}
