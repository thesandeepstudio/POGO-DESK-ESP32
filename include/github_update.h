// Pogo gets its own new versions from GitHub, branch "pogo-release":
// pogo.json says which version is the newest, pogo-<number>.bin is the program.
// pogo.json is signed with a key that is only on the PC. Pogo takes nothing without a
// good signature, no older version, and only the exact file that was signed.
#pragma once

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include "sign_key.h"
#include "version.h"

#ifndef RELEASE_URL
#define RELEASE_URL "https://raw.githubusercontent.com/thesandeepstudio/POGO-DESK-ESP32/pogo-release/"
#endif
const uint32_t RELEASE_EVERY_MS = 6UL * 3600000UL;

static volatile bool sReleaseAuto = true;    // install by itself
static volatile bool sReleaseAsked = false;  // the button on the page
static volatile uint32_t sReleaseNewest = 0; // 0 = not known yet
static volatile uint32_t sReleaseAt = 0;     // unix time of the last good look
static uint32_t sReleaseTried = 0;           // installed once already: do not try again by itself
static char sReleaseState[64] = "Not checked yet";
static char sReleaseNotes[121] = "";
static portMUX_TYPE sReleaseMux = portMUX_INITIALIZER_UNLOCKED;

static void releaseSay(const char* text) {
  portENTER_CRITICAL(&sReleaseMux);
  strlcpy(sReleaseState, text, sizeof(sReleaseState));
  portEXIT_CRITICAL(&sReleaseMux);
}

static void releaseLoad() {
  Preferences p;
  if (!p.begin("release", true)) return;
  sReleaseAuto = p.getBool("auto", true);
  sReleaseTried = p.getULong("tried", 0);
  p.end();
}

static void releaseSetAuto(bool on) {
  sReleaseAuto = on;
  Preferences p;
  p.begin("release", false);
  p.putBool("auto", on);
  p.end();
}

static bool releaseSigned(const String& text, const char* sig64) {
  uint8_t hash[32], sig[80];
  size_t n = 0;
  if (mbedtls_base64_decode(sig, sizeof(sig), &n, (const uint8_t*)sig64, strlen(sig64)) != 0 || !n) return false;
  mbedtls_sha256_ret((const uint8_t*)text.c_str(), text.length(), hash, 0);
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  bool ok = mbedtls_pk_parse_public_key(&key, (const uint8_t*)kSignKey, sizeof(kSignKey)) == 0 &&
            mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, hash, sizeof(hash), sig, n) == 0;
  mbedtls_pk_free(&key);
  return ok;
}

struct Release { uint32_t version, size; char sha[65]; };

static bool releaseRead(Release& r) {
  WiFiClientSecure client;
  client.setInsecure();          // the signature proves who made it, not the connection
  client.setTimeout(10);
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, RELEASE_URL "pogo.json")) { releaseSay("No connection to GitHub"); return false; }
  int code = http.GET();
  String body = code == 200 && http.getSize() < 2000 ? http.getString() : String();
  http.end();
  if (code == 404) { releaseSay("Nothing on GitHub yet"); return true; }
  JsonDocument doc;
  if (code != 200 || deserializeJson(doc, body)) { releaseSay("GitHub did not answer"); return false; }
  const char* sha = doc["sha256"] | "";
  const char* notes = doc["notes"] | "";
  r.version = doc["version"] | 0;
  r.size = doc["size"] | 0;
  String text = "pogo " + String(r.version) + " " + String(r.size) + " " + sha + " " + notes;
  if (strlen(sha) != 64 || !r.version || !r.size || !releaseSigned(text, doc["sig"] | "")) {
    r = {};
    releaseSay("Refused: not signed by you");
    return false;
  }
  strlcpy(r.sha, sha, sizeof(r.sha));
  portENTER_CRITICAL(&sReleaseMux);
  strlcpy(sReleaseNotes, notes, sizeof(sReleaseNotes));
  portEXIT_CRITICAL(&sReleaseMux);
  sReleaseNewest = r.version;
  sReleaseAt = time(nullptr);
  return true;
}

static const char* releaseInstall(const Release& r) {
  WiFiClientSecure client;
  client.setInsecure();          // the SHA-256 comes from the signed file
  client.setTimeout(10);
  HTTPClient http;
  http.setTimeout(10000);
  http.useHTTP10(true);          // plain stream
  if (!http.begin(client, String(RELEASE_URL "pogo-") + r.version + ".bin")) return "No connection to GitHub";
  int code = http.GET();
  if (code != 200 || http.getSize() != (int)r.size) { http.end(); return "The file is not on GitHub yet"; }
  const char* why = updateOpen(r.size);
  if (why) { http.end(); return why; }
  static uint8_t buf[1024];
  WiFiClient* in = http.getStreamPtr();
  uint32_t heard = millis();
  bool ok = true;
  while (ok && sUpdateGot < r.size) {
    int n = in->available() > 0 ? in->read(buf, min<uint32_t>(sizeof(buf), r.size - sUpdateGot)) : 0;
    if (n > 0) { ok = updateAdd(buf, n); heard = millis(); }
    else if (millis() - heard > 15000 || !in->connected()) ok = false;
    delay(1);                    // let the web page breathe
  }
  http.end();
  why = updateClose(ok, r.sha);
  if (why) return why;
  Preferences p;                 // if it does not work, Pogo comes back here and must not loop
  p.begin("release", false);
  p.putULong("tried", r.version);
  p.end();
  delay(500);
  ESP.restart();
  return nullptr;
}

// Internet task. Asked with the button, or by itself every 6 hours.
static void releaseLoop() {
  static uint32_t next = millis() + 60000;   // a minute after the start
  bool asked = sReleaseAsked;
  if (!asked && (!sReleaseAuto || (int32_t)(millis() - next) < 0)) return;
  if (sOnTrial) return;                      // the button waits until the trial is over
  sReleaseAsked = false;
  releaseSay("Looking on GitHub...");
  Release r = {};
  bool ok = releaseRead(r);
  next = millis() + (ok ? RELEASE_EVERY_MS : 30UL * 60000UL);
  if (!ok || !r.version) return;
  if (r.version <= POGO_VERSION) { releaseSay("This is the newest version"); return; }
  if (!asked && r.version == sReleaseTried) { releaseSay("The new version did not work, kept this one"); return; }
  if (!asked && sFocusOn) { next = millis() + 10UL * 60000UL; releaseSay("Waiting for the focus timer"); return; }
  releaseSay("Installing...");
  const char* why = releaseInstall(r);
  if (why) { releaseSay(why); next = millis() + 30UL * 60000UL; }
}
