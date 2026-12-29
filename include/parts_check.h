// "Parts check": Pogo's screen says for each part if it is connected. Switched on and off on the page,
// and kept over a restart, because the plug is pulled before each new wire.
// Found by itself: temperature, SD card, and that a touch pad or a hand sensor is there.
// Needs your help: light on the light sensor, a touch, a hand in front of the hand sensor.
#pragma once

#include <Preferences.h>

const bool PARTS_SCREEN = false;               // true when the user has approved the picture
const uint32_t PARTS_OVER_MS = 60000;          // all parts work: this long, then Pogo goes on by itself
enum PartState : uint8_t { PART_NONE, PART_FOUND, PART_OK };

volatile bool sPartsOn = false;
struct Parts { PartState temp, light, touch, sd, hand; int lightNow, lightLow, lightHigh, lightNoise; };
static Parts sParts = {};                      // written by the screen, read by the page

void partsLoad() {
  Preferences p;
  if (!p.begin("parts", true)) return;
  sPartsOn = PARTS_SCREEN && p.getBool("on", false);
  p.end();
}

void partsSwitch(bool on) {
  if (!PARTS_SCREEN) return;
  Preferences p;
  p.begin("parts", false);
  p.putBool("on", on);
  p.end();
  sPartsOn = on;
}

// Light: the average of 20 ms, so the flicker of lamps and the hum in a loose wire cancel out.
static int partsLight(int& noise) {
  uint32_t sum = 0, n = 0, start = micros();
  int low = 4095, high = 0;
  while (micros() - start < 20000) {
    int v = analogRead(ldrPin);
    sum += v; n++;
    low = min(low, v); high = max(high, v);
  }
  noise = high - low;
  return sum / max<uint32_t>(n, 1);
}

// Is something holding this pin at the level it does not take by itself?
static bool partsPin(int pin, uint8_t mode) {
  pinMode(pin, mode);
  delayMicroseconds(200);
  return digitalRead(pin) == HIGH;
}

static void partsLook(Parts& p, bool& touchWasLow) {
  uint32_t now = millis();
  p.temp = sDhtOkAt && now - sDhtOkAt < 10000 ? PART_OK : PART_NONE;
  p.sd = sSdIn ? PART_OK : PART_NONE;

  int noise, v = partsLight(noise);
  p.lightNow = v; p.lightNoise = noise;
  if (noise < 600) {                           // a loose wire jumps up and down much more
    p.lightLow = min(p.lightLow, v);
    p.lightHigh = max(p.lightHigh, v);
    if (p.lightHigh - p.lightLow > 500) p.light = PART_OK;
  }

  // The touch pad holds its wire LOW until you touch it.
  bool up = partsPin(touchPin, INPUT_PULLUP), down = partsPin(touchPin, INPUT_PULLDOWN);
  if (!up) touchWasLow = true;
  if (down && touchWasLow) p.touch = PART_OK;
  if (p.touch != PART_OK) p.touch = !up ? PART_FOUND : PART_NONE;

  // The hand sensor holds its wire HIGH until it sees something.
  static bool wasHigh = false;
  bool high = partsPin(HAND_PIN, INPUT_PULLDOWN), low = !partsPin(HAND_PIN, INPUT_PULLUP);
  if (high) wasHigh = true;
  if (low && wasHigh) p.hand = PART_OK;
  if (p.hand != PART_OK) p.hand = high || low ? PART_FOUND : PART_NONE;
}

static void partsRow(TFT_eSprite& c, int i, const char* name, PartState state, const char* text) {
  int y = 34 + i * 36, m = y + 16;
  c.fillRoundRect(6, y, 268, 33, 6, state == PART_OK ? M_PALE : state == PART_FOUND ? M_YELLOW : M_WHITE);
  c.fillCircle(22, m, 10, state == PART_OK ? M_GREEN : state == PART_FOUND ? M_ORANGE : M_GREY);
  if (state == PART_OK) {
    thickLine(c, 17, m, 20.5f, m + 4, 3, M_WHITE);
    thickLine(c, 20, m + 4, 27, m - 4, 3, M_WHITE);
  } else if (state == PART_FOUND) {
    c.fillRect(21, m - 6, 3, 8, M_WHITE);
    c.fillRect(21, m + 4, 3, 3, M_WHITE);
  } else c.fillCircle(22, m, 7, M_WHITE);
  cardText(c, name, 40, m, &FreeSansBold9pt7b, ML_DATUM);
  cardText(c, text, 266, m, &FreeSans9pt7b, MR_DATUM);
}

void drawParts(TFT_eSprite& c, const Parts& p) {
  const PartState all[] = {p.temp, p.light, p.touch, p.sd, p.hand};
  int good = 0;
  for (PartState s : all) good += s == PART_OK;
  char b[24];
  c.fillSprite(M_BG);
  cardText(c, "Parts check", 8, 16, &FreeSansBold12pt7b, ML_DATUM);
  snprintf(b, sizeof(b), "%d of 5", good);
  cardText(c, b, 272, 16, &FreeSansBold9pt7b, MR_DATUM);
  snprintf(b, sizeof(b), "%.1f C, %.0f%%", lastKnownTemp, lastKnownHum);
  partsRow(c, 0, "Temperature", p.temp, p.temp == PART_OK ? b : "Not found");
  partsRow(c, 1, "Light", p.light, p.light == PART_OK ? "Works" : "Shine a light on it");
  partsRow(c, 2, "Touch pad", p.touch, p.touch == PART_OK ? "Works" : p.touch == PART_FOUND ? "Found. Touch it" : "Not found");
  uint32_t mb = sSdMb;
  if (mb >= 1000) snprintf(b, sizeof(b), "Works, %lu GB", (unsigned long)(mb + 512) / 1024);
  else snprintf(b, sizeof(b), "Works, %lu MB", (unsigned long)mb);
  partsRow(c, 3, "SD card", p.sd, p.sd == PART_OK ? b : "Not found");
  partsRow(c, 4, "Hand sensor", p.hand, p.hand == PART_OK ? "Works" : p.hand == PART_FOUND ? "Found. Wave" : "Not found");
  cardText(c, good == 5 ? "All parts work!" : "Unplug before you move a wire", 140, 226, &FreeSans9pt7b, MC_DATUM, M_BROWN);
}

bool showParts() {
  if (!sPartsOn) return false;
  TFT_eSprite c(&tft);
  c.setColorDepth(4);
  if (!c.createSprite(280, 240)) return false;
  uint16_t palette[16] = {};
  auto paint = [&](uint8_t i, uint32_t rgb) { palette[i] = tft.color24to16(rgb); };
  paint(M_BG, 0xF0EEE6);
  paint(M_TEXT, 0x141413);
  paint(M_WHITE, 0xFAF9F5);
  paint(M_PALE, 0xD0E3BF);
  paint(M_GREEN, 0x4E8436);
  paint(M_YELLOW, 0xFFE4A8);
  paint(M_ORANGE, 0xD97706);
  paint(M_GREY, 0xA9A69B);
  paint(M_BROWN, 0x55524A);
  c.createPalette(palette, 16);

  detachInterrupt(digitalPinToInterrupt(HAND_PIN));
  detachInterrupt(digitalPinToInterrupt(touchPin));   // a touch is a test now, not a petting
  static Parts p;                                     // kept while Pogo looks for the Wi-Fi in between
  static bool touchWasLow, going = false;
  if (!going) { p = {}; p.lightLow = 4095; touchWasLow = false; }
  uint32_t doneAt = 0;
  while (sPartsOn && !sUpdating && (WiFi.status() == WL_CONNECTED || millis() - sLastClockRetry < kNetRetryMs)) {
    tickHappiness();
    readSensors();
    partsLook(p, touchWasLow);
    sParts = p;
    drawParts(c, p);
    c.pushSprite(0, 0);
    bool all = p.temp == PART_OK && p.light == PART_OK && p.touch == PART_OK && p.sd == PART_OK && p.hand == PART_OK;
    if (!all) doneAt = 0;
    else if (!doneAt) doneAt = max<uint32_t>(millis(), 1);
    else if (millis() - doneAt > PARTS_OVER_MS) partsSwitch(false);
    delay(30);
  }
  going = sPartsOn;
  c.deleteSprite();
  handBegin();
  ldrSmoothed = -1;
  touchBegin(touchPin);
  return true;
}
