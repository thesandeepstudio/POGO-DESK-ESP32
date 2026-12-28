// Views of the newest videos, read from the public YouTube feed (no key needed).
#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "wifi_update.h"

const char* YT_NAME = "But Why, Rusty?";
const char* YT_FEED = "https://www.youtube.com/feeds/videos.xml?channel_id=UCEqiqrL1UilvPnJKkrao9FA";
const uint32_t YT_EVERY_MS = 15UL * 60000UL;
const int YT_VIDEOS = 3;         // shown one by one
const int YT_TRACK = 15;         // counted for the channel, the feed has no more

struct YtVideo {
  char id[12];
  char title[56];
  uint32_t views, today, goal;   // goal = the next one to reach
};

// Kept in flash memory: where today's count started and the goal we wait for.
struct YtSaved {
  char id[12];
  uint32_t day, base, last, goal;
};

static YtVideo sYt[YT_VIDEOS] = {};
static int sYtCount = 0;
static int sYtYesterday = -1;     // views gained yesterday, -1 = not known yet
// Views gained per day, [6] = today, -1 = not counted.
struct YtWeek { uint32_t day; int32_t gain[7]; };
static YtWeek sYtWeek = { 0, {-1, -1, -1, -1, -1, -1, -1} };
static volatile uint32_t sYtViews = 0, sYtLikes = 0;   // all videos together
static int sYtParty = -1;        // video that just reached a goal
static uint32_t sYtPartyGoal = 0;
static portMUX_TYPE sYtMux = portMUX_INITIALIZER_UNLOCKED;

static uint32_t ytNextGoal(uint32_t views) {
  static const uint32_t goals[] = {100, 250, 500, 1000, 1500, 2000, 3000, 5000, 7500, 10000,
                                   15000, 20000, 30000, 50000, 75000, 100000};
  for (uint32_t g : goals) if (views < g) return g;
  return (views / 100000 + 1) * 100000;
}

// The last real numbers, so the screens are not empty after a restart while the feed fails.
struct YtTotals { uint32_t views, likes; };
static YtTotals sYtKept = {};
static volatile bool sYtKnown = false;   // views and likes are real, now or from before

static void ytLoad() {
  Preferences p;
  if (!p.begin("yt", true)) return;
  if (p.getBytesLength("totals") == sizeof(sYtKept)) p.getBytes("totals", &sYtKept, sizeof(sYtKept));
  if (p.getBytesLength("week") == sizeof(sYtWeek)) p.getBytes("week", &sYtWeek, sizeof(sYtWeek));
  if (!sYtKept.views) {                  // the first time: the last views of every video
    static YtSaved videos[YT_TRACK];
    size_t kept = p.getBytesLength("v1");
    if (kept && kept <= sizeof(videos) && kept % sizeof(YtSaved) == 0) p.getBytes("v1", videos, kept);
    for (const YtSaved& v : videos) sYtViews = sYtViews + v.last;
    p.end();
    return;
  }
  p.end();
  sYtKnown = true;
  sYtViews = sYtKept.views;
  sYtLikes = sYtKept.likes;
}

// Only when they changed, and at most once an hour.
static void ytKeep(uint32_t views, uint32_t likes) {
  static uint32_t keptAt = 0;
  if (!views || (views == sYtKept.views && likes == sYtKept.likes)) return;
  if (keptAt && millis() - keptAt < 3600000UL) return;
  keptAt = max<uint32_t>(millis(), 1);
  sYtKept = { views, likes };
  Preferences p;
  p.begin("yt", false);
  p.putBytes("totals", &sYtKept, sizeof(sYtKept));
  p.end();
}

static String ytBetween(const String& s, const char* a, const char* b) {
  int i = s.indexOf(a);
  if (i < 0) return "";
  i += strlen(a);
  int j = s.indexOf(b, i);
  return j < 0 ? "" : s.substring(i, j);
}

// Pogo's font has only plain letters: drop hashtags and emojis.
static String ytCleanTitle(String t) {
  t.replace("&amp;", "&"); t.replace("&#39;", "'"); t.replace("&quot;", "\"");
  t.replace("&lt;", "<"); t.replace("&gt;", ">");
  int tag = t.indexOf(" #");
  if (tag > 0) t = t.substring(0, tag);
  String out;
  for (size_t i = 0; i < t.length(); i++) if (t[i] >= 32 && t[i] < 127) out += t[i];
  out.trim();
  return out;
}

static bool ytFetch() {
  WiFiClientSecure client;
  client.setInsecure();          // public numbers only, nothing private is sent
  client.setTimeout(10);
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, YT_FEED)) return false;
  int code = http.GET();
  String xml = code == 200 ? http.getString() : String();
  http.end();
  if (code != 200) { Serial.printf("YouTube: %d\n", code); return false; }

  static YtSaved saved[YT_TRACK], next[YT_TRACK];   // static: too big for the task's stack
  static YtVideo fresh[YT_TRACK];
  memset(saved, 0, sizeof(saved));
  memset(next, 0, sizeof(next));
  memset(fresh, 0, sizeof(fresh));
  Preferences prefs;
  prefs.begin("yt", false);
  size_t kept = prefs.getBytesLength("v1");
  if (kept && kept <= sizeof(saved) && kept % sizeof(YtSaved) == 0) prefs.getBytes("v1", saved, kept);
  uint32_t day = (time(nullptr) + 5 * 3600 + 45 * 60) / 86400;   // Kathmandu day

  int n = 0, party = -1, at = 0, gained = 0;
  bool newDay = false;
  uint32_t partyGoal = 0, allViews = 0, allLikes = 0;
  while (n < YT_TRACK && (at = xml.indexOf("<entry>", at)) >= 0) {
    int end = xml.indexOf("</entry>", at);
    if (end < 0) break;
    String e = xml.substring(at, end);
    at = end;
    String id = ytBetween(e, "<yt:videoId>", "<");
    String views = ytBetween(e, "views=\"", "\"");
    if (!id.length() || !views.length()) continue;
    YtVideo& v = fresh[n];
    strlcpy(v.id, id.c_str(), sizeof(v.id));
    strlcpy(v.title, ytCleanTitle(ytBetween(e, "<title>", "</title>")).c_str(), sizeof(v.title));
    v.views = strtoul(views.c_str(), nullptr, 10);

    YtSaved& s = next[n];
    for (const YtSaved& old : saved) if (strcmp(old.id, v.id) == 0) s = old;
    if (!s.id[0]) {
      strlcpy(s.id, v.id, sizeof(s.id));
      s.day = day; s.base = v.views; s.goal = ytNextGoal(v.views);
    }
    if (v.views < s.last) v.views = s.last;   // the feed sometimes steps back
    if (s.day != day) {
      if (s.day == day - 1) { gained += v.views - s.base; newDay = true; }
      s.day = day; s.base = v.views;
    }
    if (v.views >= s.goal) {
      if (n < YT_VIDEOS) party = n;
      while (ytNextGoal(s.goal) <= v.views) s.goal = ytNextGoal(s.goal);
      partyGoal = s.goal;
      s.goal = ytNextGoal(v.views);
    }
    s.last = v.views;
    v.today = v.views - s.base;
    v.goal = s.goal;
    allViews += v.views;
    allLikes += strtoul(ytBetween(e, "starRating count=\"", "\"").c_str(), nullptr, 10);
    n++;
  }
  if (n && memcmp(saved, next, sizeof(saved)) != 0) prefs.putBytes("v1", next, sizeof(next));
  if (newDay) { prefs.putInt("gain", gained); prefs.putULong("gainDay", day); }
  int yesterday = prefs.getULong("gainDay", 0) == day ? prefs.getInt("gain", -1) : -1;
  YtWeek week = { 0, {-1, -1, -1, -1, -1, -1, -1} }, old;
  if (prefs.getBytesLength("week") == sizeof(week)) prefs.getBytes("week", &week, sizeof(week));
  old = week;
  if (n) {
    int moved = week.day && day >= week.day && day - week.day < 7 ? day - week.day : 7;
    for (int i = 0; i < 7; i++) week.gain[i] = i + moved < 7 ? week.gain[i + moved] : -1;
    week.day = day;
    if (yesterday >= 0) week.gain[5] = max(week.gain[5], (int32_t)yesterday);
    int32_t today = 0;
    for (int i = 0; i < n; i++) today += fresh[i].today;
    week.gain[6] = max(week.gain[6], today);
    if (memcmp(&old, &week, sizeof(week)) != 0) prefs.putBytes("week", &week, sizeof(week));
  }
  prefs.end();
  if (!n) return false;
  sYtYesterday = yesterday;
  if (allViews) {
    sYtViews = allViews;
    sYtLikes = allLikes;
    sYtKnown = true;
    ytKeep(allViews, allLikes);
  }
  portENTER_CRITICAL(&sYtMux);
  memcpy(sYt, fresh, sizeof(sYt));
  sYtCount = min(n, YT_VIDEOS);
  sYtWeek = week;
  if (party >= 0) { sYtParty = party; sYtPartyGoal = partyGoal; }
  portEXIT_CRITICAL(&sYtMux);
  Serial.printf("YouTube: %d videos, newest %lu views\n", n, (unsigned long)fresh[0].views);
  return true;
}

static bool ytGet(int i, YtVideo& out) {
  portENTER_CRITICAL(&sYtMux);
  bool ok = i >= 0 && i < sYtCount;
  if (ok) out = sYt[i];
  portEXIT_CRITICAL(&sYtMux);
  return ok;
}

static YtWeek ytWeekNow() {
  portENTER_CRITICAL(&sYtMux);
  YtWeek w = sYtWeek;
  portEXIT_CRITICAL(&sYtMux);
  uint32_t day = (time(nullptr) + 5 * 3600 + 45 * 60) / 86400;   // saved numbers can be from an older day
  if (w.day && day > w.day && day > 19000) {
    uint32_t moved = min<uint32_t>(day - w.day, 7);
    for (uint32_t i = 0; i < 7; i++) w.gain[i] = i + moved < 7 ? w.gain[i + moved] : -1;
    w.day = day;
  }
  return w;
}

static bool weatherFetch();      // in weather.h
static bool channelFetch();      // in channel.h
static void releaseLoop();       // in github_update.h
static void sdLoop();            // in sd_card.h

// Reads the videos every 15 minutes the weather every 30
// and the channel page every hour.
static void ytTask(void* arg) {
  uint32_t videoAt = millis(), weatherAt = millis(), channelAt = millis();
  for (;;) {
    bool ready = WiFi.status() == WL_CONNECTED && time(nullptr) > 1700000000;
    if (!ready || sUpdating) { delay(3000); continue; }
    if ((int32_t)(millis() - videoAt) >= 0) videoAt = millis() + (ytFetch() ? YT_EVERY_MS : 120000);
    if ((int32_t)(millis() - weatherAt) >= 0) weatherAt = millis() + (weatherFetch() ? 30UL * 60000UL : 120000);
    if ((int32_t)(millis() - channelAt) >= 0) channelAt = millis() + (channelFetch() ? 3600000UL : 600000UL);
    releaseLoop();
    sdLoop();
    delay(2000);
  }
}
