// Subscribers and video count, read from the public YouTube channel page.
// The page is about 1 MB, so it is searched while it streams in.
#pragma once

const char* CHANNEL_URL = "https://www.youtube.com/channel/UCEqiqrL1UilvPnJKkrao9FA/about?hl=en";

struct Channel { uint32_t subs, videos, goal; };   // goal 0 = nothing read yet
static Channel sChannel = {};
static volatile bool sSubsParty = false;
static volatile uint32_t sSubsNew = 0;             // new subscribers not shown yet
static volatile uint32_t sSubsPartyGoal = 0;

static uint32_t subsNextGoal(uint32_t n) {
  static const uint32_t goals[] = {10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000, 25000, 50000, 100000};
  for (uint32_t g : goals) if (n < g) return g;
  return (n / 100000 + 1) * 100000;
}

// "3 subscribers", "1,158 videos", "1.2K subscribers", "No videos"
static uint32_t channelNumber(const char* s) {
  double n = 0, step = 0;
  for (; *s && *s != ' '; s++) {
    if (isdigit((unsigned char)*s)) {
      if (step) { n += (*s - '0') * step; step /= 10; } else n = n * 10 + (*s - '0');
    } else if (*s == '.') step = 0.1;
    else if (*s == 'K') n *= 1000;
    else if (*s == 'M') n *= 1000000;
  }
  return (uint32_t)(n + 0.5);
}

static void channelLoad() {
  Preferences p;
  if (!p.begin("yt", true)) return;
  if (p.getBytesLength("channel") == sizeof(sChannel)) p.getBytes("channel", &sChannel, sizeof(sChannel));
  p.end();
}

static bool channelFetch() {
  WiFiClientSecure client;
  client.setInsecure();          // public numbers only, nothing private is sent
  client.setTimeout(10);
  HTTPClient http;
  http.setTimeout(10000);
  http.useHTTP10(true);          // plain stream, no chunk marks in the text
  http.setUserAgent("Mozilla/5.0");
  if (!http.begin(client, CHANNEL_URL)) return false;
  http.addHeader("Accept-Language", "en-US,en");
  int code = http.GET();
  if (code != 200) { Serial.printf("Channel: %d\n", code); http.end(); return false; }

  static char buf[1400];
  const size_t KEEP = 160;       // a text cut in two is found in the next round
  size_t have = 0;
  int subs = -1, videos = -1;
  auto find = [&](const char* name, int& out) {
    if (out >= 0) return;
    char* at = strstr(buf, name);
    if (!at) return;
    at += strlen(name);
    char* end = strchr(at, '"');
    if (!end) return;
    char last = *end;
    *end = 0;
    out = channelNumber(at);
    *end = last;
  };
  WiFiClient* in = http.getStreamPtr();
  uint32_t start = millis(), heard = start;
  while ((subs < 0 || videos < 0) && millis() - start < 60000 && millis() - heard < 8000) {
    int ready = in->available();
    if (ready <= 0) { if (!in->connected()) break; delay(5); continue; }
    int got = in->read((uint8_t*)buf + have, min((size_t)ready, sizeof(buf) - 1 - have));
    if (got <= 0) { delay(5); continue; }
    heard = millis();
    for (int i = 0; i < got; i++) if (!buf[have + i]) buf[have + i] = ' ';
    have += got;
    buf[have] = 0;
    find("\"subscriberCountText\":\"", subs);
    find("\"videoCountText\":\"", videos);
    if (have > KEEP) { memmove(buf, buf + have - KEEP, KEEP); have = KEEP; }
    delay(1);                    // let the web page breathe
  }
  http.end();
  Serial.printf("Channel: %d subscribers, %d videos, %lu ms\n", subs, videos, (unsigned long)(millis() - start));
  if (subs < 0) return false;
  if (subs == 0 && sChannel.subs) return false;      // a bad answer, keep the last real count
  if (sChannel.goal && (uint32_t)subs > sChannel.subs) sSubsNew = sSubsNew + (subs - sChannel.subs);

  Channel c = sChannel;
  c.subs = subs;
  if (videos >= 0) c.videos = videos;
  if (c.goal && c.subs >= c.goal) {
    while (subsNextGoal(c.goal) <= c.subs) c.goal = subsNextGoal(c.goal);
    sSubsPartyGoal = c.goal;
    sSubsParty = true;
    c.goal = 0;
  }
  if (!c.goal) c.goal = subsNextGoal(c.subs);
  if (memcmp(&c, &sChannel, sizeof(c)) != 0) {
    sChannel = c;
    Preferences p;
    p.begin("yt", false);
    p.putBytes("channel", &c, sizeof(c));
    p.end();
  }
  return true;
}
