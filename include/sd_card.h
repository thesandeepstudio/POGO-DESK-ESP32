// SD card, for things that do not fit in Pogo's own memory. Everything works without it.
// Now: one small file a day with the day's numbers, /pogo/2026/2026-12-28.json, kept for years.
// Its own four pins, so it can never disturb the screen. Internet task only.
#pragma once

#include <ArduinoJson.h>
#define CARD_NONE SD_CARD_NONE                 // cards.h has its own CARD_NONE
#include <SD.h>
#undef CARD_NONE
#include <SPI.h>

const int SD_MISO = 32, SD_MOSI = 33, SD_SCK = 25, SD_CS = 26;
const uint32_t SD_LOOK_MS = 60000, SD_SAVE_MS = 3600000;

static SPIClass sSdBus(HSPI);
static volatile bool sSdIn = false;
static volatile uint32_t sSdMb = 0, sSdFreeMb = 0, sSdDays = 0;   // sSdDays = files written since the start
static char sSdSaved[11] = "";                 // the last day written

extern volatile bool sPartsOn;                 // the parts check looks every 3 seconds

const bool SD_SAVE = false;                    // the card has the user's own files on it: ask before writing

static bool sdNo(const char* what) {
  Serial.printf("SD card: %s did not work (errno %d)\n", what, errno);
  return false;
}

static bool sdOpen() {
  static bool bus = false;
  if (!bus) { sSdBus.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS); bus = true; }
  if (!SD.begin(SD_CS, sSdBus, 10000000)) { SD.end(); return false; }
  if (SD.cardType() == SD_CARD_NONE) { SD.end(); return false; }
  sSdMb = SD.cardSize() / 1048576;
  sSdFreeMb = (SD.totalBytes() - SD.usedBytes()) / 1048576;
  return true;
}

// Written new every hour. First into a second file: pulling the plug never costs the old one.
static bool sdSaveDay() {
  time_t t = time(nullptr);
  struct tm ti;
  localtime_r(&t, &ti);
  char dir[16], day[11], path[40];
  strftime(dir, sizeof(dir), "/pogo/%Y", &ti);
  strftime(day, sizeof(day), "%Y-%m-%d", &ti);
  snprintf(path, sizeof(path), "%s/%s.json", dir, day);
  JsonDocument doc;
  doc["day"] = day;
  DayStats d = dayNow();
  doc["jobs"] = d.jobs;
  doc["minutes"] = d.minutes;
  doc["allJobs"] = sAllJobs;
  if (sYtKnown) {
    doc["views"] = (uint32_t)sYtViews;
    doc["likes"] = (uint32_t)sYtLikes;
    int32_t today = ytWeekNow().gain[6];
    if (today >= 0) doc["viewsToday"] = today;
  }
  if (sChannel.goal) { doc["subs"] = sChannel.subs; doc["videos"] = sChannel.videos; }
  if (!isnan(lastKnownTemp)) doc["room"] = lroundf(lastKnownTemp * 10) / 10.0f;
  if (!isnan(lastKnownHum)) doc["humid"] = lroundf(lastKnownHum);
  Weather w = weatherNow();
  if (w.known) { doc["high"] = w.high[0]; doc["low"] = w.low[0]; doc["sky"] = weatherWord(w.dayCode[0]); }

  if (!SD.exists("/pogo") && !SD.mkdir("/pogo")) return sdNo("make /pogo");
  if (!SD.exists(dir) && !SD.mkdir(dir)) return sdNo("make the year folder");
  File f = SD.open("/pogo/new.tmp", FILE_WRITE);
  if (!f) return sdNo("open new.tmp");
  size_t want = measureJson(doc);
  bool ok = serializeJson(doc, f) == want;
  f.close();
  if (!ok) return sdNo("write new.tmp");
  SD.remove(path);
  if (!SD.rename("/pogo/new.tmp", path)) return sdNo("rename new.tmp");
  if (strcmp(sSdSaved, day) != 0) { strlcpy(sSdSaved, day, sizeof(sSdSaved)); sSdDays = sSdDays + 1; }
  return true;
}

// Wire test over the USB cable: send an s. Only asks the card questions, changes nothing on it.
static volatile bool sSdTest = false;

static uint8_t sdAsk(uint8_t cmd, uint32_t arg, uint8_t crc, uint8_t* more) {
  digitalWrite(SD_CS, LOW);
  sSdBus.transfer(0xFF);
  sSdBus.transfer(0x40 | cmd);
  for (int i = 24; i >= 0; i -= 8) sSdBus.transfer(arg >> i);
  sSdBus.transfer(crc);
  uint8_t r = 0xFF;
  for (int i = 0; i < 16 && (r & 0x80); i++) r = sSdBus.transfer(0xFF);
  for (int i = 0; i < 4; i++) more[i] = sSdBus.transfer(0xFF);
  digitalWrite(SD_CS, HIGH);
  sSdBus.transfer(0xFF);
  return r;
}

static void sdTest() {
  SD.end();
  sSdIn = false;
  sSdBus.end();
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  pinMode(SD_MISO, INPUT_PULLUP);
  delay(2);
  int up = digitalRead(SD_MISO);
  pinMode(SD_MISO, INPUT_PULLDOWN);
  delay(2);
  int down = digitalRead(SD_MISO);
  sSdBus.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  sSdBus.beginTransaction(SPISettings(250000, MSBFIRST, SPI_MODE0));
  for (int i = 0; i < 20; i++) sSdBus.transfer(0xFF);
  uint8_t m[4], n[4];
  uint8_t a = sdAsk(0, 0, 0x95, m), b = sdAsk(0, 0, 0x95, m), c = sdAsk(8, 0x1AA, 0x87, n);
  sSdBus.endTransaction();
  Serial.printf("SDTEST miso up %d down %d cmd0 %02X %02X cmd8 %02X %02X%02X%02X%02X\n", up, down, a, b, c, n[0], n[1], n[2], n[3]);
  for (uint32_t hz : {400000u, 4000000u, 10000000u}) {
    bool ok = SD.begin(SD_CS, sSdBus, hz);
    Serial.printf("SDTEST %u Hz open %d type %d size %u MB\n", (unsigned)hz, ok, ok ? (int)SD.cardType() : -1,
                  ok ? (unsigned)(SD.cardSize() / 1048576) : 0);
    if (ok && hz == 4000000u) {
      int files = 0, dirs = 0;
      File root = SD.open("/");
      for (File f = root.openNextFile(); f; f = root.openNextFile()) f.isDirectory() ? dirs++ : files++;
      Serial.printf("SDTEST files %d folders %d pogo %d\n", files, dirs, SD.exists("/pogo"));
      // The card's own data sheet (CSD): is it locked against writing?
      sSdBus.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
      digitalWrite(SD_CS, LOW);
      sSdBus.transfer(0xFF);
      const uint8_t ask[6] = {0x49, 0, 0, 0, 0, 0xAF};
      for (uint8_t x : ask) sSdBus.transfer(x);
      uint8_t r = 0xFF, csd[16];
      for (int i = 0; i < 16 && (r & 0x80); i++) r = sSdBus.transfer(0xFF);
      uint8_t start = 0xFF;
      for (int i = 0; i < 2000 && start != 0xFE; i++) start = sSdBus.transfer(0xFF);
      for (uint8_t& x : csd) x = sSdBus.transfer(0xFF);
      digitalWrite(SD_CS, HIGH);
      sSdBus.transfer(0xFF);
      sSdBus.endTransaction();
      Serial.printf("SDTEST csd %02X %02X locked for ever %d locked %d raw", r, start, (csd[14] >> 5) & 1, (csd[14] >> 4) & 1);
      for (uint8_t x : csd) Serial.printf(" %02X", x);
      Serial.println();
    }
    SD.end();
  }
}

static void sdLoop() {
  if (sSdTest) { sdTest(); sSdTest = false; }
  static uint32_t lookAt = millis() - SD_LOOK_MS, savedAt = 0;
  if (millis() - lookAt < (sPartsOn ? 3000 : SD_LOOK_MS)) return;
  lookAt = millis();
  if (!sSdIn) {
    uint32_t t0 = millis();
    if (!sdOpen()) return;
    sSdIn = true;
    Serial.printf("SD card: %u MB, %u MB free, opened in %u ms\n", (unsigned)sSdMb, (unsigned)sSdFreeMb, (unsigned)(millis() - t0));
    savedAt = 0;
  } else if (!SD.exists("/")) {                 // pulled out
    sdNo("look at /");
    SD.end();
    sSdIn = false;
    return;
  }
  if (!SD_SAVE || !sClockValid || (savedAt && millis() - savedAt < SD_SAVE_MS)) return;
  if (sdSaveDay()) savedAt = max<uint32_t>(millis(), 1);
  else { SD.end(); sSdIn = false; }
}
