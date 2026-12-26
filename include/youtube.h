// Views of the newest videos, read from the public YouTube feed (no key needed).
#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

const char* YT_NAME = "But Why, Rusty?";
const char* YT_FEED = "https://www.youtube.com/feeds/videos.xml?channel_id=UCEqiqrL1UilvPnJKkrao9FA";
const uint32_t YT_EVERY_MS = 15UL * 60000UL;
const int YT_VIDEOS = 3;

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
static int sYtParty = -1;        // video that just reached a goal
static uint32_t sYtPartyGoal = 0;
static portMUX_TYPE sYtMux = portMUX_INITIALIZER_UNLOCKED;

static uint32_t ytNextGoal(uint32_t views) {
  static const uint32_t goals[] = {100, 250, 500, 1000, 1500, 2000, 3000, 5000, 7500, 10000,
                                   15000, 20000, 30000, 50000, 75000, 100000};
  for (uint32_t g : goals) if (views < g) return g;
  return (views / 100000 + 1) * 100000;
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

  YtSaved saved[YT_VIDEOS] = {}, next[YT_VIDEOS] = {};
  YtVideo fresh[YT_VIDEOS] = {};
  Preferences prefs;
  prefs.begin("yt", false);
  if (prefs.getBytesLength("v1") == sizeof(saved)) prefs.getBytes("v1", saved, sizeof(saved));
  uint32_t day = (time(nullptr) + 5 * 3600 + 45 * 60) / 86400;   // Kathmandu day

  int n = 0, party = -1, at = 0;
  uint32_t partyGoal = 0;
  while (n < YT_VIDEOS && (at = xml.indexOf("<entry>", at)) >= 0) {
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
    if (s.day != day) { s.day = day; s.base = s.last; }
    if (v.views >= s.goal) {
      party = n;
      while (ytNextGoal(s.goal) <= v.views) s.goal = ytNextGoal(s.goal);
      partyGoal = s.goal;
      s.goal = ytNextGoal(v.views);
    }
    s.last = v.views;
    v.today = v.views - s.base;
    v.goal = s.goal;
    n++;
  }
  if (n && memcmp(saved, next, sizeof(saved)) != 0) prefs.putBytes("v1", next, sizeof(next));
  prefs.end();
  if (!n) return false;
  portENTER_CRITICAL(&sYtMux);
  memcpy(sYt, fresh, sizeof(sYt));
  sYtCount = n;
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

static void ytTask(void* arg) {
  for (;;) {
    bool ready = WiFi.status() == WL_CONNECTED && time(nullptr) > 1700000000;
    if (!ready) { delay(3000); continue; }
    delay(ytFetch() ? YT_EVERY_MS : 120000);
  }
}
