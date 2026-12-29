#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <TFT_eSPI.h>
#include <Preferences.h>
#include <DHT.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>

#include "touch_input.h"
#include "hand_wave.h"
#include "claude_status.h"
#include "youtube.h"
#include "weather.h"
#include "channel.h"

// --- Board ---
const int touchPin = 21;

// --- Weather sensors (LDR + DHT22) — Pogo reacts to the room ---
#define DHTPIN 27
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);
const int ldrPin = 34;

const unsigned long dhtIntervalMs = 3000;
const unsigned long ldrIntervalMs = 200;
unsigned long lastDhtReadAt = 0;
unsigned long lastLdrReadAt = 0;
float lastKnownTemp = NAN;
float lastKnownHum = NAN;
float ldrSmoothed = -1.0f;
volatile uint32_t sDhtOkAt = 0;    // millis() of the last good temperature


// --- Network (network stays on for the web dashboard + sleepy zone clock) ---
#include "wifi_update.h"
const long gmtOffsetSec = 5 * 3600 + 45 * 60; // Kathmandu = UTC+5:45
const int daylightOffsetSec = 0;              // Nepal has no DST
const char* ntpServer = "pool.ntp.org";

#include "day.h"
#include "home.h"
#include "github_update.h"
#include "phone.h"

// --- Identity ---
const char* PET_NAME = "Pogo";
const int PET_BIRTH_MONTH = 9;   // 1-12
const int PET_BIRTH_DAY = 19;    // 1-31

// --- Display ---
TFT_eSPI tft = TFT_eSPI();

// --- Happiness — persistent stat (ESP32 NVS) ---
const char* HAPPY_NS = "mochi";
const float HAPPY_START = 60.0f;
const float HAPPY_MAX = 100.0f;
const float HAPPY_MIN = 0.0f;
const float HAPPY_DECAY_PER_SEC = 0.06f;   // ~1 pt / 17s
const float HAPPY_TAP_BOOST = 6.0f;
const float HAPPY_LONGPRESS_BOOST = 15.0f;
float happy = HAPPY_START;
unsigned long lastHappyTickAt = 0;
const unsigned long happyTickMs = 5000;

// --- Petting reactions (loop() shows them) ---
bool sPlayReaction = false;
bool sPlayLove = false;

// Clock availability + periodic WiFi/NTP retry (a failed boot sync must not
// trap Pogo in the sleepy loop forever, and the dashboard needs a link).
bool sClockValid = false;
unsigned long sLastClockRetry = 0;
const unsigned long kNetRetryMs = 30UL * 1000UL; // retry every 30s while unconnected/unsynced

void loadHappiness() {
  Preferences prefs;
  prefs.begin(HAPPY_NS, true);
  happy = prefs.getFloat("happy", HAPPY_START);
  prefs.end();
}

void saveHappiness() {
  Preferences prefs;
  prefs.begin(HAPPY_NS, false);
  prefs.putFloat("happy", happy);
  prefs.end();
}

void addHappiness(float amount) {
  happy += amount;
  if (happy > HAPPY_MAX) happy = HAPPY_MAX;
  if (happy < HAPPY_MIN) happy = HAPPY_MIN;
  saveHappiness();
}

void tickHappiness() {
  unsigned long now = millis();
  if (now - lastHappyTickAt < happyTickMs && lastHappyTickAt != 0) return;
  lastHappyTickAt = now;
  if (happy <= HAPPY_MIN) return;
  happy -= HAPPY_DECAY_PER_SEC * (happyTickMs / 1000.0f);
  if (happy < HAPPY_MIN) happy = HAPPY_MIN;
}

// --- Daily streak — persistent consecutive-days petting ritual (NVS) ---
const char* STREAK_NS = "streak";
int sPetStreak = 0;

uint32_t keyFor(time_t t) {
  struct tm ti;
  localtime_r(&t, &ti);
  return ((uint32_t)(ti.tm_year + 1900) * 10000) +
         ((uint32_t)(ti.tm_mon + 1) * 100) +
         (uint32_t)ti.tm_mday;
}

void loadStreak() {
  Preferences prefs;
  prefs.begin(STREAK_NS, true);
  sPetStreak = prefs.getInt("count", 0);
  prefs.end();
}

void recordPet() {
  if (!sClockValid) return; // need a real date before counting days
  time_t now = time(nullptr);
  uint32_t today = keyFor(now);
  uint32_t yest = keyFor(now - 86400);

  Preferences prefs;
  prefs.begin(STREAK_NS, false);
  uint32_t last = prefs.getULong("day", 0);
  int streak = prefs.getInt("count", 0);
  int best = prefs.getInt("best", 0);

  if (last == today) { prefs.end(); return; } // already petted today

  streak = (last == yest) ? streak + 1 : 1;
  if (streak > best) best = streak;

  prefs.putULong("day", today);
  prefs.putInt("count", streak);
  prefs.putInt("best", best);
  prefs.end();

  sPetStreak = streak;

  // Every 5th day Pogo gets extra affectionate.
  if (streak > 0 && streak % 5 == 0) {
    addHappiness(10);
    sPlayLove = true;
  }
}

// Small affection bonus that grows with the running streak, capped.
float streakBonus() {
  int n = sPetStreak > 10 ? 10 : sPetStreak;
  return n * 0.5f;
}


// --- Weather sensing ---

void roomTick(), roomBegin();   // in room_scenes.h

void readSensors() {
  unsigned long now = millis();
  if (lastDhtReadAt == 0 || now - lastDhtReadAt >= dhtIntervalMs) {
    lastDhtReadAt = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) { lastKnownTemp = t; sDhtOkAt = now; }
    if (!isnan(h)) lastKnownHum = h;
    if (!isnan(t) && !isnan(h)) roomTick();
  }
  if (lastLdrReadAt == 0 || now - lastLdrReadAt >= ldrIntervalMs) {
    lastLdrReadAt = now;
    int raw = analogRead(ldrPin);
    if (ldrSmoothed < 0) ldrSmoothed = raw;
    ldrSmoothed += (raw - ldrSmoothed) * 0.15f;
  }
}



uint16_t gScreenBg = TFT_BLACK;   // the Claude screens use their own colors
uint16_t gScreenText = TFT_WHITE;

void handleTouch();
bool cardIsDue();   // in cards.h
bool extraDue();    // in cards.h

// --- Claude screens: the Claude mascot, drawn by code ---

bool touchActionPending();
bool isSleepZone();

enum MascotColor : uint8_t { M_BG, M_ORANGE, M_DARK, M_GREY, M_LIGHT, M_YELLOW, M_GREEN, M_BLUE, M_RED, M_SIGN,
                             M_TEXT, M_WHITE, M_BROWN, M_PALE, M_BOX, M_GROUND };   // the last two: only weather and goal cards
enum MascotEyes : uint8_t { EYES_OPEN, EYES_BLINK, EYES_HAPPY, EYES_CROSS, EYES_TIRED };

// Draws in units of a 160 x 132 box, one box per job, scaled to fit the screen.
struct JobBox {
  TFT_eSprite& c;
  int ox, oy, k;                 // k = size in 64ths
  void rect(int x, int y, int w, int h, uint8_t color) const {
    int x1 = ox + x * k / 64, y1 = oy + y * k / 64;
    int x2 = ox + (x + w) * k / 64, y2 = oy + (y + h) * k / 64;
    c.fillRect(x1, y1, max(1, x2 - x1), max(1, y2 - y1), color);
  }
};

// The mascot is 128 x 80: body, two arms, four legs, two eyes.
void drawMascot(const JobBox& b, int x, int y, int armL, int armR, uint8_t color, MascotEyes eyes, int look = 0) {
  b.rect(x + 16, y, 96, 64, color);
  b.rect(x, y + 32 + armL, 16, 16, color);
  b.rect(x + 112, y + 32 + armR, 16, 16, color);
  static const uint8_t legs[] = {24, 40, 80, 96};
  for (uint8_t l : legs) b.rect(x + l, y + 64, 8, 16, color);

  for (int e = 0; e < 2; e++) {
    int ex = x + (e ? 84 : 32) + look;   // each eye sits in a 12 x 16 box
    int ey = y + 16;
    switch (eyes) {
      case EYES_OPEN:  b.rect(ex + 2, ey, 8, 16, M_DARK); break;
      case EYES_BLINK: b.rect(ex, ey + 8, 12, 4, M_DARK); break;
      case EYES_HAPPY:
        b.rect(ex, ey + 6, 4, 6, M_DARK);
        b.rect(ex + 4, ey + 2, 4, 4, M_DARK);
        b.rect(ex + 8, ey + 6, 4, 6, M_DARK);
        break;
      case EYES_TIRED:
        b.rect(ex, ey + 4, 12, 3, M_DARK);
        b.rect(ex + 2, ey + 7, 8, 7, M_DARK);
        break;
      case EYES_CROSS:
        for (int i = 0; i < 3; i++) {
          b.rect(ex + i * 4, ey + 2 + i * 4, 4, 4, M_DARK);
          b.rect(ex + 8 - i * 4, ey + 2 + i * 4, 4, 4, M_DARK);
        }
        break;
    }
  }
}

void drawJob(const JobBox& b, ClaudeState state, ClaudeKind kind, uint32_t now) {
  const int X = 16;
  const float t = now / 1000.0f;
  bool blink = now % 3400 < 140;

  MascotEyes look = blink ? EYES_BLINK : EYES_OPEN;
  if (state == CL_WORKING && kind == KIND_READ) {           // an open book
    static const int8_t looks[] = {-4, 0, 4};
    drawMascot(b, X, 32, 10, 10, M_ORANGE, look, looks[(now / 500) % 3]);
    b.rect(28, 82, 50, 36, M_WHITE);
    b.rect(82, 82, 50, 36, M_WHITE);
    b.rect(78, 80, 4, 40, M_BLUE);
    for (int i = 0; i < 3; i++) {
      b.rect(34, 90 + i * 8, 36, 2, M_GREY);
      b.rect(88, 90 + i * 8, 36, 2, M_GREY);
    }
  } else if (state == CL_WORKING && kind == KIND_SEARCH) {  // a magnifying glass
    int m = (int)(sinf(now / 400.0f) * 18);
    drawMascot(b, X, 32, 0, -10, M_ORANGE, look, m / 4);
    int x = 104 + m;
    b.rect(x, 34, 30, 5, M_DARK);
    b.rect(x, 59, 30, 5, M_DARK);
    b.rect(x - 2, 34, 5, 30, M_DARK);
    b.rect(x + 27, 34, 5, 30, M_DARK);
    b.rect(x + 3, 39, 24, 20, M_WHITE);
    b.rect(x + 27, 64, 7, 16, M_DARK);
  } else if (state == CL_WORKING && kind == KIND_DESIGN) {  // a brush and paint
    int h = (now / 250) % 2 * 8;
    drawMascot(b, X, 32, 8, -10 - h, M_ORANGE, look);
    b.rect(136, 30 - h, 6, 34, M_GREY);
    b.rect(134, 20 - h, 10, 12, M_BLUE);
    static const uint8_t paint[] = {M_RED, M_YELLOW, M_GREEN, M_BLUE};
    for (int i = 0; i < 4; i++) b.rect(30 + i * 26, 108 + 6, 20, 8, paint[i]);
  } else if (state == CL_WORKING) {       // typing on a laptop
    static const int8_t looks[] = {0, -4, 0, 4};
    int tap = (now / 130) % 2;
    drawMascot(b, X, 32 + (now / 260) % 2, tap ? 6 : 12, tap ? 12 : 6, M_ORANGE,
               look, looks[(now / 1100) % 4]);
    b.rect(36, 82, 88, 40, M_GREY);
    b.rect(26, 120, 108, 6, M_DARK);
    b.rect(74, 98, 12, 8, M_WHITE);
  } else if (state == CL_BACKGROUND) {    // watching a progress bar
    int pos = (now / 14) % 200;
    int seg = pos < 100 ? pos : 200 - pos;
    drawMascot(b, X, 22, 0, 0, M_ORANGE, blink ? EYES_BLINK : EYES_OPEN, seg / 10 - 5);
    b.rect(4, 112, 152, 16, M_LIGHT);
    b.rect(7 + seg, 115, 46, 10, M_ORANGE);
  } else if (state == CL_WAITING) {       // red, jumping and waving
    int jump = (int)(fabsf(sinf(t * 5)) * 16);
    int wave = (now / 180) % 2 ? -32 : -20;
    drawMascot(b, X, 48 - jump, 0, wave, M_RED, blink ? EYES_BLINK : EYES_OPEN);
    if (now % 700 < 480) {
      b.rect(74, 0, 12, 18, M_SIGN);
      b.rect(74, 22, 12, 8, M_SIGN);
    }
  } else if (state == CL_DONE) {          // green, arms up
    int hop = (int)(fabsf(sinf(t * 6)) * 12);
    drawMascot(b, X, 48 - hop, -28, -28, M_GREEN, EYES_HAPPY);
  } else {                                // grey and dizzy, with a sweat drop
    int shake = now % 1600 < 400 ? ((now / 60) % 2 ? 3 : -3) : 0;
    drawMascot(b, X + shake, 48, 14, 14, M_GREY, EYES_CROSS);
    b.rect(148, 34 + (now / 40) % 40, 6, 10, M_BLUE);
  }
}

bool claudeAllDone(const ClaudeView& v) { return v.state == CL_DONE; }

// One mascot per job, in rows: 1-2 in one row, 3-4 in two rows of 2, 5-6 in two
// rows of 3, 7-8 in three rows. Everything finished: one big party.
void drawJobs(TFT_eSprite& c, const ClaudeView& v, uint32_t now) {
  bool party = claudeAllDone(v);
  int n = party ? 1 : v.jobs;
  c.fillSprite(M_BG);
  if (party) {
    static const uint8_t colors[] = {M_YELLOW, M_ORANGE, M_BLUE, M_RED};
    for (int i = 0; i < 26; i++) {
      int y = (int)((now / (14 + i % 5 * 3) + i * 37) % (c.height() + 6)) - 6;
      c.fillRect((i * 53) % (c.width() - 6), y, 6, 6, colors[i % 4]);
    }
  }
  int cols = n < 3 ? n : n < 5 ? 2 : 3;
  int rows = (n + cols - 1) / cols;
  int w = c.width() / cols, h = c.height() / rows;
  int label = rows < 3 && !party ? 16 : 0;    // room for "coding", "reading"...
  int k = min(min((w - 6) * 64 / 160, (h - label - 4) * 64 / 132), 86);
  for (int i = 0; i < n; i++) {
    int row = i / cols;
    int inRow = min(cols, n - row * cols);
    int left = (c.width() - inRow * w) / 2;   // a short row sits in the middle
    int x = left + (i % cols) * w;
    JobBox b = { c, x + (w - 160 * k / 64) / 2, row * h + (h - label - 132 * k / 64) / 2, k };
    drawJob(b, party ? CL_DONE : v.job[i].state, v.job[i].kind, now + i * 370);
    if (!label || v.job[i].state != CL_WORKING) continue;
    c.setTextFont(2);
    c.setTextColor(M_TEXT);
    c.setTextDatum(MC_DATUM);
    c.drawString(kKindNames[v.job[i].kind], x + w / 2, (row + 1) * h - 9);
  }
}

// The one text line at the top.
void claudeText(const ClaudeView& v, uint32_t now, char* out, size_t n) {
  int busy = v.count[CL_WORKING], back = v.count[CL_BACKGROUND], run = busy + back;
  int done = v.count[CL_DONE], wait = v.count[CL_WAITING], bad = v.count[CL_ERROR];
  if (wait) {
    if (wait > 1) snprintf(out, n, "%d need you!", wait);
    else strlcpy(out, "Needs you!", n);
  } else if (bad) {
    if (bad > 1) snprintf(out, n, "%d problems", bad);
    else strlcpy(out, "Problem", n);
  } else if (claudeAllDone(v)) {
    strlcpy(out, "All done!", n);
  } else if (run == 1 && !done) {
    uint32_t sec = (now - v.job[0].since) / 1000;
    const char* word = busy ? "Working" : "Background";
    if (sec >= 3600) snprintf(out, n, "%s %u:%02u:%02u", word, sec / 3600, sec / 60 % 60, sec % 60);
    else snprintf(out, n, "%s %u:%02u", word, sec / 60, sec % 60);
  } else {
    const char* word = back ? "running" : "working";
    if (done) snprintf(out, n, "%d %s, %d done", run, word, done);
    else snprintf(out, n, "%d %s", run, word);
  }
}

// One limit as a thin bar: name, bar, percent.
void drawUsageBar(int x, int bx, const char* name, uint8_t percent, uint16_t empty, uint16_t fill) {
  const int y = 230, w = 60;
  tft.setTextFont(2);
  tft.setTextColor(gScreenText, gScreenBg);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(name, x, y);
  int on = w * min<int>(percent, 100) / 100;
  tft.fillRect(bx, y - 3, on, 6, percent >= 80 ? tft.color565(205, 60, 50) : fill);
  tft.fillRect(bx + on, y - 3, w - on, 6, empty);
  char p[8];
  snprintf(p, sizeof(p), "%d%%", percent);
  tft.setTextPadding(34);
  tft.drawString(p, bx + w + 5, y);
  tft.setTextPadding(0);
}

// The background color tells the status from across the room.
uint16_t claudeBackground(ClaudeState state, bool night) {
  switch (state) {
    case CL_WAITING: return night ? tft.color565(90, 31, 26) : tft.color565(246, 201, 194);
    case CL_DONE:    return night ? tft.color565(36, 64, 27) : tft.color565(207, 227, 191);
    case CL_ERROR:   return night ? tft.color565(58, 57, 54) : tft.color565(214, 212, 204);
    default:         return night ? tft.color565(38, 38, 36) : tft.color565(240, 238, 230);
  }
}

// Shows the mascots until all jobs are gone or somebody pets Pogo.
void showClaudeScreen() {
  const int W = 280, H = 188, TOP = 27;
  TFT_eSprite scene(&tft);
  scene.setColorDepth(4);
  if (!scene.createSprite(W, H)) { delay(100); return; }

  int paintedLook = -1, painted5 = -1, paintedWeek = -1, paintedMinute = -1;
  char painted[32] = "";
  while (!touchActionPending() && !cardIsDue() && !extraDue()) {
    handleTouch();
    tickHappiness();
    readSensors();
    ClaudeView v = claudeView();
    if (v.state == CL_IDLE) break;
    uint32_t now = millis();
    bool night = isSleepZone();           // softer for the eyes at night
    uint16_t empty = night ? tft.color565(80, 80, 76) : tft.color565(205, 202, 190);
    uint16_t orange = tft.color565(217, 119, 87);

    ClaudeState mood = v.state == CL_BACKGROUND ? CL_WORKING : v.state;
    int look = mood * 2 + night;
    if (look != paintedLook) {            // new background: paint everything again
      paintedLook = look;
      gScreenBg = claudeBackground(mood, night);
      gScreenText = night ? tft.color565(240, 238, 230) : tft.color565(20, 20, 19);
      uint16_t red = tft.color565(205, 60, 50);
      uint16_t palette[16] = {
        gScreenBg, orange, tft.color565(20, 20, 19), tft.color565(119, 117, 110),
        empty, tft.color565(240, 180, 40), tft.color565(94, 143, 69),
        tft.color565(90, 145, 205), red, night ? (uint16_t)TFT_WHITE : red,
        gScreenText, TFT_WHITE
      };
      scene.createPalette(palette, 16);
      tft.fillScreen(gScreenBg);
      painted5 = paintedWeek = paintedMinute = -1;
      painted[0] = 0;
    }

    drawJobs(scene, v, now);
    scene.pushSprite(0, TOP);

    char text[32];
    claudeText(v, now, text, sizeof(text));
    if (strcmp(text, painted) != 0) {
      strlcpy(painted, text, sizeof(painted));
      tft.setFreeFont(&FreeSansBold9pt7b);
      tft.setTextColor(gScreenText, gScreenBg);
      tft.setTextDatum(ML_DATUM);
      tft.setTextPadding(215);
      tft.drawString(text, 8, 13);
      tft.setTextPadding(0);
    }
    struct tm ti;
    if (sClockValid && getLocalTime(&ti, 0) && ti.tm_min != paintedMinute) {
      paintedMinute = ti.tm_min;
      char clock[8];
      snprintf(clock, sizeof(clock), "%02d:%02d", ti.tm_hour, ti.tm_min);
      tft.setTextFont(2);
      tft.setTextColor(gScreenText, gScreenBg);
      tft.setTextDatum(MR_DATUM);
      tft.drawString(clock, 272, 13);
    }
    ClaudeUsage u = usageNow();
    if (u.known && (u.hours5 != painted5 || u.week != paintedWeek)) {
      painted5 = u.hours5;
      paintedWeek = u.week;
      drawUsageBar(8, 30, "5h", u.hours5, empty, orange);
      drawUsageBar(140, 180, "Week", u.week, empty, orange);
    }
    delay(5);
  }

  scene.deleteSprite();
  tft.setTextFont(2);
  tft.setTextDatum(TL_DATUM);
}

#include "cards.h"

// Returns true when a Claude screen was shown.
bool showClaude() {
  if (claudeView().state == CL_IDLE) return false;
  showClaudeScreen();
  return true;
}

bool isSleepZone() {
  if (!sClockValid) return false; // clock not synced -> stay awake, retry in loop
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 0)) return false;
  return (timeinfo.tm_hour >= 22 || timeinfo.tm_hour < 7);
}

// --- Touch handling ---

const unsigned long minTapMs = 30;   // shorter than this is electrical noise
const unsigned long longPressMs = 700;
const unsigned long doubleTapMs = 400;
unsigned long pressStartAt = 0;
bool longPressFired = false;
int lastTouchRead = LOW;
unsigned long lastTapReleaseAt = 0;
int sTapCount = 0;

void fireLongPress() {
  longPressFired = true;
  addHappiness(HAPPY_LONGPRESS_BOOST + streakBonus());
  recordPet();
  sPlayLove = true;
}

void onTouchEdge(bool down, unsigned long at) {
  bool wasDown = lastTouchRead == HIGH;
  if (down == wasDown) return;
  lastTouchRead = down ? HIGH : LOW;

  if (down) {
    pressStartAt = at;
    longPressFired = false;
    return;
  }

  if (longPressFired) return;
  unsigned long held = at - pressStartAt;
  if (held >= longPressMs) {
    fireLongPress();
    return;
  }
  if (held < minTapMs) return;

  bool isDouble = lastTapReleaseAt != 0 && (at - lastTapReleaseAt) <= doubleTapMs;
  lastTapReleaseAt = at;
  if (isDouble) {
    sTapCount++;                 // a third tap starts the focus timer
    if (sTapCount == 3) { sTapCount = 0; lastTapReleaseAt = 0; focusToggle(); return; }
    sPlayReaction = false;
    sPlayLove = false;
    return;                      // two taps do nothing
  }
  sTapCount = 1;
  if (sCardTakesTap) { sCardTap = true; return; }   // tap = "seen it"
  if (claudeDismiss()) return;
  addHappiness(HAPPY_TAP_BOOST + streakBonus());
  recordPet();
  sPlayReaction = true;
}

// A wave of the hand, without touching: close a message, or go to the next screen.
void onWave() {
  if (sCardNow == CARD_FOG && sFogWipes < 3) { sFogWipes = sFogWipes + 1; return; }   // wipe the glass
  if (sCardTakesTap) { sCardTap = true; return; }
  if (demoOn()) { claudeDismiss(); return; }
  ClaudeState state = claudeView().state;
  if (!homeOn() && (state == CL_WAITING || state == CL_ERROR || state == CL_DONE)) { claudeDismiss(); return; }
  if (sFocusOn) return;                       // the focus timer stays
  if (sCardNow != CARD_NONE) sCardTap = true;
  else sExtraAt = millis() - EXTRA_EVERY_MS;  // Claude works: one of the other screens now
}

bool touchActionPending() { return sUpdating || sPlayLove || sPlayReaction; }

void handleTouch() {
  sScreenAt = max<uint32_t>(millis(), 1);
  TouchEdge edge;
  while (touchNext(edge)) onTouchEdge(edge.down, edge.at);
  if (handWaved()) onWave();
  if (handHeld() && !sCardTakesTap && !isSleepZone()) {
    addHappiness(HAPPY_TAP_BOOST + streakBonus());
    recordPet();
    sPlayReaction = true;
  }

  // Catch up with the pin in case an edge was dropped.
  onTouchEdge(digitalRead(touchPin) == HIGH, millis());

  if (lastTouchRead == HIGH && !longPressFired && millis() - pressStartAt >= longPressMs) {
    fireLongPress();
  }
}
// --- Network: get WiFi + the clock so sleepy zones work (bounded, never fatal) ---
// WiFi stays ON so the web dashboard stays reachable.

void ensureWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    // The last one that worked first, then the other one.
    static bool useNew = false;
    const bool haveNew = sKeys.wifi[1][0] != 0;
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    for (int tries = 0; tries < (haveNew ? 2 : 1) && WiFi.status() != WL_CONNECTED; tries++) {
      if (tries) { useNew = !useNew; WiFi.disconnect(); delay(100); }
      WiFi.begin(sKeys.wifi[useNew], sKeys.pass[useNew]);
      unsigned long t0 = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - t0 < 6000) {
        sScreenAt = millis();
        delay(50);
        yield();
      }
    }
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi connect failed (will retry in loop)");
      return;
    }
    WiFi.setSleep(false); // keep the radio awake so the web server stays snappy
    Serial.print("WiFi connected, IP: ");
    Serial.println(WiFi.localIP());
    MDNS.end();
    if (MDNS.begin("pogo")) MDNS.addService("http", "tcp", 80);
  }

  if (!sClockValid) {
    configTime(gmtOffsetSec, daylightOffsetSec, ntpServer, "time.google.com", "time.cloudflare.com");
    struct tm timeinfo;
    unsigned long t0 = millis();
    while (!getLocalTime(&timeinfo, 0) && millis() - t0 < 2500) delay(100);
    if (getLocalTime(&timeinfo, 0)) {
      sClockValid = true;
      Serial.printf("Clock synced (hour %d)\n", timeinfo.tm_hour);
    }
  }
}

// --- Web dashboard ---
// Dashboard page is served from a FreeRTOS task pinned to core 0, so it stays
// responsive while a screen blocks loop() on core 1. The task only reads
// stats and pokes single-word state; it never touches the TFT, so no locking
// is needed against the drawing code.

#include "webpage.h"
#include "sd_card.h"
#include "parts_check.h"

WebServer server(80);

void handleRoot() {
  server.send_P(200, "text/html", kWebPage);
}

void handleQr() {                               // opened by the QR code on the screen
  server.send_P(200, "text/html", kQrPage);
}

void handleStatsJSON() {
  struct tm timeinfo;
  bool haveTime = getLocalTime(&timeinfo, 0);

  JsonDocument doc;
  doc["happy"] = round(happy * 10.0f) / 10.0f;
  if (!isnan(lastKnownTemp)) doc["temp"] = lastKnownTemp;
  if (!isnan(lastKnownHum)) doc["hum"] = lastKnownHum;
  doc["ldr"] = ldrSmoothed;
  doc["streak"] = sPetStreak;
  doc["clock"] = sClockValid;
  doc["pc"] = pcOn();
  if (sPcSeenAt) doc["pcAgo"] = pcQuietSeconds();   // seconds, left out when no sign came yet
  doc["home"] = homeOn();
  doc["ts"] = haveTime ? (uint32_t)time(nullptr) : 0;
  doc["rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -127;

  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void handleRemotePet() {
  addHappiness(HAPPY_TAP_BOOST);
  recordPet();
  sPlayReaction = true;
  server.send(200, "text/plain", "Pogo appreciates the remote pet.");
}

// The PC script calls POST /claude?s=working&id=<chat>&t=<ms>[&k=<kind>][&new=1].
// GET /claude only reads. Every answer says what is on screen now.
void handleClaude() {
  if (server.method() == HTTP_POST) {
    ClaudeState state;
    String id = server.arg("id");
    bool idOk = id.length() >= 1 && id.length() <= 12;
    for (size_t i = 0; i < id.length(); i++) if (!isalnum((unsigned char)id[i])) idOk = false;
    if (!idOk || !claudeParse(server.arg("s"), state)) {
      server.send(400, "text/plain", "bad status");
      return;
    }
    pcSign();
    uint64_t stamp = strtoull(server.arg("t").c_str(), nullptr, 10);
    if (!sClockValid && stamp > 1700000000000ULL && stamp < 4000000000000ULL) {
      timeval tv = { (time_t)(stamp / 1000), 0 };   // the PC knows the time too
      settimeofday(&tv, nullptr);
    }
    int kind = -1;
    for (int i = 0; i <= KIND_DESIGN; i++) if (server.arg("k") == kKindNames[i]) kind = i;
    claudeUpdate(id.c_str(), state, stamp,
                 server.arg("new") == "1", kind);
    if (server.arg("new") == "1") noteWork(stamp);
    if (state == CL_DONE) dayAdd(1, 0, 0);
  }
  ClaudeView v = claudeView();
  JsonDocument doc;
  doc["show"] = claudeName(v.state);
  char text[32] = "";
  if (v.state != CL_IDLE) claudeText(v, millis(), text, sizeof(text));
  doc["text"] = text;
  JsonArray jobs = doc["jobs"].to<JsonArray>();
  for (int i = 0; i < v.jobs; i++) jobs.add(claudeName(v.job[i].state));
  JsonArray kinds = doc["kinds"].to<JsonArray>();
  for (int i = 0; i < v.jobs; i++) kinds.add(v.job[i].state == CL_WORKING ? kKindNames[v.job[i].kind] : "");
  JsonArray ids = doc["ids"].to<JsonArray>();
  for (int i = 0; i < v.jobs; i++) ids.add(String(v.job[i].id));
  doc["card"] = kCardNames[sCardNow];
  if (server.method() == HTTP_POST) doc["usage"] = usageWanted();
  doc["heap"] = ESP.getFreeHeap();
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// /show?card=sleep (or video, limits, low, break, goal) shows a screen for 10 seconds.
void handleShow() {
  for (int i = 1; i < kCardCount; i++) {
    if (server.arg("card") != kCardNames[i]) continue;
    sDemoAt = 0;
    sCardAsked = i;
    server.send(200, "text/plain", "ok");
    return;
  }
  server.send(400, "text/plain", "unknown card");
}

// Answers the web page's buttons. A link opened by hand goes to the page instead.
void answer(const String& text) {
  if (!server.hasArg("q")) { server.sendHeader("Location", "/"); server.send(303, "text/plain", text); }
  else server.send(200, "text/plain", text);
}

// /press?n=1 or long: the web page's touch pad.
void handlePress() {
  String n = server.arg("n");
  sDemoAt = n == "1" ? (uint32_t)sDemoAt : 0;
  if (n == "long") {
    addHappiness(HAPPY_LONGPRESS_BOOST);
    recordPet();
    sPlayLove = true;
    server.send(200, "text/plain", "Long press: hearts");
  } else if (n != "1") {
    server.send(400, "text/plain", "n = 1 or long");
  } else if (sCardTakesTap) {
    sCardTap = true;
    server.send(200, "text/plain", "Tap: screen closed");
  } else if (claudeDismiss()) {
    server.send(200, "text/plain", "Tap: cleared");
  } else {
    addHappiness(HAPPY_TAP_BOOST);
    recordPet();
    sPlayReaction = true;
    server.send(200, "text/plain", "Tap: Pogo wakes up");
  }
}

// /demo?s=working&k=coding&n=3: an example of a Claude screen.
void handleDemo() {
  ClaudeState state;
  if (!claudeParse(server.arg("s"), state) || state == CL_IDLE) {
    server.send(400, "text/plain", "unknown example");
    return;
  }
  int kind = 0;
  for (int i = 0; i <= KIND_DESIGN; i++) if (server.arg("k") == kKindNames[i]) kind = i;
  sCardAsked = CARD_NONE;
  demoStart(state, kind, constrain(server.arg("n").toInt(), 1, CLAUDE_MAX_JOBS));
  server.send(200, "text/plain", "ok");
}

// /clear = "seen it": the same as a tap, for when no touch pad is connected.
void handleClear() {
  if (sCardTakesTap) sCardTap = true;
  else claudeDismiss();
  answer("Cleared");
}

// /more.json: the numbers behind the extra screens.
void handleMore() {
  JsonDocument doc;
  YtWeek w = ytWeekNow();
  for (int i = 0; i < 7; i++) doc["week"][i] = w.gain[i];
  doc["subs"] = sChannel.subs;
  doc["subsGoal"] = sChannel.goal;
  doc["videos"] = sChannel.videos;
  doc["views"] = sYtViews;
  doc["likes"] = sYtLikes;
  Weather we = weatherNow();
  doc["temp"] = we.now;
  doc["sky"] = we.known ? weatherWord(we.code) : "unknown";
  doc["sunUp"] = we.sunUp;
  doc["sunDown"] = we.sunDown;
  doc["jobs"] = sAllJobs;
  doc["level"] = levelFor(sAllJobs);
  doc["app"] = appId();
  doc["version"] = POGO_VERSION;
  doc["slot"] = esp_ota_get_running_partition()->label;
  doc["trial"] = (bool)sOnTrial;
  doc["lastUpdate"] = sUpdateLast;
  doc["up"] = millis() / 1000;
  doc["reset"] = (int)esp_reset_reason();
  doc["weekJobs"] = weekNow().jobs;
  doc["weekMinutes"] = weekNow().minutes;
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// GET /update says how it stands. POST do=now looks on GitHub and installs, auto=0 or 1 is the switch.
void handleUpdate() {
  if (server.method() == HTTP_POST) {
    if (server.arg("do") == "now") sReleaseAsked = true;
    else if (server.arg("auto") == "0" || server.arg("auto") == "1") releaseSetAuto(server.arg("auto") == "1");
    else { server.send(400, "text/plain", "do=now, auto=0 or auto=1"); return; }
  }
  char state[sizeof(sReleaseState)], notes[sizeof(sReleaseNotes)];
  portENTER_CRITICAL(&sReleaseMux);
  strlcpy(state, sReleaseState, sizeof(state));
  strlcpy(notes, sReleaseNotes, sizeof(notes));
  portEXIT_CRITICAL(&sReleaseMux);
  JsonDocument doc;
  doc["version"] = POGO_VERSION;
  doc["newest"] = (uint32_t)sReleaseNewest;
  doc["notes"] = notes;
  doc["state"] = sReleaseAsked ? "Looking on GitHub..." : state;
  doc["auto"] = (bool)sReleaseAuto;
  doc["checked"] = (uint32_t)sReleaseAt;
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// /phone?e=mine (the button on the page), e=forget, or a signal from the app on the phone, see phone.h.
void handlePhone() {
  uint32_t ip = (uint32_t)server.client().remoteIP();
  String e = server.arg("e");
  if (e.length()) {
    String text;
    if (e == "mine" && server.method() == HTTP_POST) {
      text = phoneLearn(ip) ? "Pogo knows this phone now" : "Not found on the Wi-Fi, press again";
    } else if (e == "forget" && server.method() == HTTP_POST) {
      phoneForget();
      text = "Phone forgotten";
    } else {
      text = phoneEvent(e, server.arg("n"), server.arg("app"));
      if (text.length()) phoneHeard(ip);
    }
    server.send(text.length() ? 200 : 400, "text/plain", text.length() ? text : "unknown signal");
    return;
  }
  bool you = phoneHeard(ip);                    // the page is open on the phone
  uint32_t now = upSeconds();
  JsonDocument doc;
  doc["known"] = sPhone.ip != 0;
  doc["you"] = you;                             // asked by your phone itself
  doc["home"] = sPhoneHomeAt != 0;
  if (sPhoneSeenAt) doc["seenAgo"] = now - sPhoneSeenAt;
  doc["call"] = sPhoneCall;
  if (sPhoneBatteryAt) { doc["battery"] = sPhoneBattery; doc["batteryAgo"] = now - sPhoneBatteryAt; }
  if (sPhoneMessageAt) { doc["app"] = sPhoneApp; doc["messageAgo"] = now - sPhoneMessageAt; }
  doc["address"] = WiFi.localIP().toString();   // for the app, when it cannot find pogo.local
  doc["card"] = (bool)sSdIn;
  if (sSdIn) { doc["cardMb"] = (uint32_t)sSdMb; doc["cardFree"] = (uint32_t)sSdFreeMb; doc["cardDay"] = sSdSaved; }
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// GET /parts says what the parts check sees (0 = not found, 1 = found, 2 = works). POST on=1 or 0 is the switch.
String partsText() {
  Parts p = sParts;
  JsonDocument doc;
  doc["on"] = (bool)sPartsOn;
  doc["screen"] = PARTS_SCREEN;
  if (!sPartsOn) {
    // Each wire with Pogo's own weak pull up and pull down: 1 and 0 = nothing is holding it.
    doc["touchUp"] = partsPin(touchPin, INPUT_PULLUP);
    doc["touchDown"] = partsPin(touchPin, INPUT_PULLDOWN);
    doc["hand"] = digitalRead(HAND_PIN) == LOW;
    doc["waves"] = (uint32_t)sHandCount;
    doc["screenNow"] = kCardNames[sCardNow];
    int noise;
    doc["lightNow"] = partsLight(noise);
    doc["lightNoise"] = noise;
    doc["tempAgo"] = sDhtOkAt ? (int)((millis() - sDhtOkAt) / 1000) : -1;
    doc["card"] = (bool)sSdIn;
  }
  if (sPartsOn) {
    doc["temp"] = p.temp; doc["light"] = p.light; doc["touch"] = p.touch; doc["sd"] = p.sd; doc["hand"] = p.hand;
    doc["lightNow"] = p.lightNow; doc["lightLow"] = p.lightLow; doc["lightHigh"] = p.lightHigh; doc["lightNoise"] = p.lightNoise;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

void handleParts() {
  if (server.method() == HTTP_POST) partsSwitch(server.arg("on") == "1");
  server.send(200, "application/json", partsText());
}

// The same over the USB cable, for when the Wi-Fi is gone: send a p.
void partsSerial() {
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 's') sSdTest = true;
    if (c == 'w') sHandWave = true;                    // a pretend wave
    if (c == 'd') sPictureWanted = true;               // the card on screen as numbers
    if (c >= '1' && c <= '6') sCardAsked = CARD_ROOMOUT + (c - '1');
    if (c != 'p') continue;
    Serial.printf("PARTS %s wifi %d rssi %d temp %.1f\n", partsText().c_str(), WiFi.status(), WiFi.RSSI(), lastKnownTemp);
  }
}

// POST /pc: the PC script says every minute that the PC is on.
void handlePc() {
  pcSign();
  server.send(200, "text/plain", "ok");
}

// /home starts or stops a 4 minute test of Home mode.
void handleHome() {
  homeTestToggle();
  answer(homeTesting() ? "Home mode test: 4 minutes" : "Home mode test stopped");
}

// /focus starts or stops the focus timer.
void handleFocus() {
  focusToggle();
  answer(sFocusOn ? "Focus timer started" : "Focus timer stopped");
}

// /countdown?name=Client deadline&date=2027-01-15 (no date = back to New Year)
void handleCountdown() {
  Countdown c = {};
  int y, m, d;
  if (server.hasArg("date")) {
    if (sscanf(server.arg("date").c_str(), "%d-%d-%d", &y, &m, &d) != 3 || y < 2026 || y > 2100 ||
        m < 1 || m > 12 || d < 1 || d > 31 || !server.arg("name").length()) {
      server.send(400, "text/plain", "Use /countdown?name=Deadline&date=2027-01-15");
      return;
    }
    strlcpy(c.name, server.arg("name").c_str(), sizeof(c.name));
    for (char* p = c.name; *p; p++) if (*p < 32 || *p > 126) *p = '?';
    c.day = dayFromDate(y, m, d);
  }
  countSet(c);
  int days = 0;
  countNow(c, days);
  server.send(200, "text/plain", String(days) + " days until " + c.name);
}

// GET /youtube: the numbers Pogo has now.
void handleYoutube() {
  JsonDocument doc;
  JsonArray list = doc.to<JsonArray>();
  YtVideo v;
  for (int i = 0; ytGet(i, v); i++) {
    JsonObject o = list.add<JsonObject>();
    o["title"] = v.title;
    o["views"] = v.views;
    o["today"] = v.today;
    o["goal"] = v.goal;
  }
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// POST /usage?h5=26&h5r=<unix time>&wk=65&wkr=<unix time>
void handleUsage() {
  if (server.method() == HTTP_POST) {
    long h5 = server.hasArg("h5") ? server.arg("h5").toInt() : -1;
    long wk = server.hasArg("wk") ? server.arg("wk").toInt() : -1;
    if (h5 < 0 || h5 > 100 || wk < 0 || wk > 100) {
      server.send(400, "text/plain", "bad usage");
      return;
    }
    ClaudeUsage u = { true, (uint8_t)h5, (uint8_t)wk,
                      (uint32_t)strtoul(server.arg("h5r").c_str(), nullptr, 10),
                      (uint32_t)strtoul(server.arg("wkr").c_str(), nullptr, 10) };
    usageSet(u);
    usageSave(u);
    sUsageGotAt = millis();
  }
  ClaudeUsage u = usageNow();
  JsonDocument doc;
  doc["known"] = u.known;
  doc["h5"] = u.hours5;
  doc["h5r"] = u.hours5Reset;
  doc["wk"] = u.week;
  doc["wkr"] = u.weekReset;
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void webTask(void* arg) {
  bool restored = false;
  for (;;) {
    server.handleClient();
    trialCheck();
    updateLoop();
    phoneLoop();
    partsSerial();
    // The internet time can arrive late, also while a Claude screen is open.
    if (!sClockValid && time(nullptr) > 1700000000) sClockValid = true;
    if (!restored && sClockValid) {
      claudeRestore((uint64_t)time(nullptr) * 1000);
      usageRestore();
      restored = true;
    }
    if (restored) claudeSave();   // never overwrite the saved jobs before reading them
    delay(2);
  }
}

void startWebServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/stats.json", HTTP_GET, handleStatsJSON);
  server.on("/pet", HTTP_POST, handleRemotePet);
  server.on("/claude", HTTP_ANY, handleClaude);
  server.on("/usage", HTTP_ANY, handleUsage);
  server.on("/show", HTTP_ANY, handleShow);
  server.on("/focus", HTTP_ANY, handleFocus);
  server.on("/pc", HTTP_POST, handlePc);
  server.on("/home", HTTP_ANY, handleHome);
  server.on("/update", HTTP_ANY, handleUpdate);
  server.on("/phone", HTTP_ANY, handlePhone);
  server.on("/qr", HTTP_GET, handleQr);
  server.on("/parts", HTTP_ANY, handleParts);
  server.on("/more.json", HTTP_GET, handleMore);
  server.on("/clear", HTTP_ANY, handleClear);
  server.on("/press", HTTP_POST, handlePress);
  server.on("/demo", HTTP_ANY, handleDemo);
  server.on("/countdown", HTTP_ANY, handleCountdown);
  server.on("/youtube", HTTP_GET, handleYoutube);
  server.begin();
  xTaskCreatePinnedToCore(webTask, "web", 6144, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(ytTask, "internet", 12288, NULL, 1, NULL, 0);
}

void showIdentityCard();

void setup() {
  Serial.begin(115200);
  trialBegin();
  keysLoad();
  releaseLoad();
  phoneLoad();
  partsLoad();

  touchBegin(touchPin);
  handBegin();
  roomBegin();
  dht.begin();
  // Prime the DHT so Pogo and the web page have readings right away (first read is often NaN).
  for (int i = 0; i < 3 && isnan(lastKnownTemp); i++) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) lastKnownTemp = t;
    if (!isnan(h)) lastKnownHum = h;
    if (isnan(t) || isnan(h)) delay(300);
  }
  lastDhtReadAt = millis();
  analogSetPinAttenuation(ldrPin, ADC_11db);   // the whole range, 0 to 3.3 V

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  randomSeed(ESP.getEfuseMac());

  loadHappiness();
  loadStreak();
  dayLoad();
  channelLoad();
  ytLoad();
  onceLoad();
  countLoad();
  ensureWiFi();
  startWebServer();
  showIdentityCard();

  Serial.printf("Happiness: %.1f\n", happy);
}

void showIdentityCard() {
  struct tm timeinfo;
  bool haveNow = getLocalTime(&timeinfo, 0);
  bool isBirthday = haveNow &&
                    timeinfo.tm_mon + 1 == PET_BIRTH_MONTH &&
                    timeinfo.tm_mday == PET_BIRTH_DAY;

  const uint16_t cream = tft.color565(240, 238, 230), ink = tft.color565(20, 20, 19);
  tft.fillScreen(cream);
  tft.setTextColor(ink, cream);
  tft.setTextDatum(MC_DATUM);
  tft.setTextFont(2);

  String hi = String("Hi! I'm ") + PET_NAME;
  tft.drawString(hi, tft.width() / 2, tft.height() / 2 - 14);

  if (isBirthday) {
    tft.setTextColor(tft.color565(184, 84, 50), cream);
    tft.drawString("HAPPY BIRTHDAY!", tft.width() / 2, tft.height() / 2 + 12);
    Serial.printf("It's %s's birthday today!\n", PET_NAME);
  } else {
    char born[40];
    snprintf(born, sizeof(born), "Born %d/%d", PET_BIRTH_MONTH, PET_BIRTH_DAY);
    tft.setTextColor(ink, cream);
    tft.drawString(born, tft.width() / 2, tft.height() / 2 + 12);
  }

  if (sPetStreak >= 2) {
    char st[32];
    snprintf(st, sizeof(st), "Streak: %d days", sPetStreak);
    tft.setTextColor(ink, cream);
    tft.drawString(st, tft.width() / 2, tft.height() / 2 + 28);
  }

  delay(1500);
  tft.setTextDatum(TL_DATUM);
}

void loop() {
  unsigned long now = millis();
  handleTouch();
  tickHappiness();
  readSensors();
  if (sUpdating) { showUpdating(); return; }

  // Keep WiFi + the Kathmandu clock healthy (a failed boot sync must not
  // trap Pogo in sleepy mode all day, and the dashboard needs a link).
  if ((WiFi.status() != WL_CONNECTED || !sClockValid) &&
      now - sLastClockRetry >= kNetRetryMs) {
    sLastClockRetry = now;
    ensureWiFi();
  }
  if (showParts()) return;

  if (sPlayLove) {
    sPlayLove = false;
    showCard(CARD_LOVE, 5000, false);
  } else if (sPlayReaction) {
    sPlayReaction = false;
    showCard(CARD_PET, 3500, false);
  } else if (showDueCard() || showFocus() || showExtraWhileWorking() || showClaude()) {
    return;
  } else {
    showQuietCard();
  }
}
