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

  if (!SD.exists("/pogo") && !SD.mkdir("/pogo")) return false;
  if (!SD.exists(dir) && !SD.mkdir(dir)) return false;
  File f = SD.open("/pogo/new.tmp", FILE_WRITE);
  if (!f) return false;
  size_t want = measureJson(doc);
  bool ok = serializeJson(doc, f) == want;
  f.close();
  if (!ok) return false;
  SD.remove(path);
  if (!SD.rename("/pogo/new.tmp", path)) return false;
  if (strcmp(sSdSaved, day) != 0) { strlcpy(sSdSaved, day, sizeof(sSdSaved)); sSdDays = sSdDays + 1; }
  return true;
}

static void sdLoop() {
  static uint32_t lookAt = millis() - SD_LOOK_MS, savedAt = 0;
  if (millis() - lookAt < SD_LOOK_MS) return;
  lookAt = millis();
  if (!sSdIn) {
    if (!sdOpen()) return;
    sSdIn = true;
    savedAt = 0;
  } else if (!SD.exists("/")) {                 // pulled out
    SD.end();
    sSdIn = false;
    return;
  }
  if (!sClockValid || (savedAt && millis() - savedAt < SD_SAVE_MS)) return;
  if (sdSaveDay()) savedAt = max<uint32_t>(millis(), 1);
  else { SD.end(); sSdIn = false; }
}
