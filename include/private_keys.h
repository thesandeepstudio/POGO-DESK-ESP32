// Wi-Fi details and the update password live in Pogo's own memory (NVS).
// A version built on the PC brings them along from the private files and saves them there.
// The version on GitHub is built with POGO_PUBLIC: it has none and reads the saved ones.
#pragma once

#include <Preferences.h>
#ifndef POGO_PUBLIC
#include "secrets.h"       // Wi-Fi name and password
#if __has_include("new_wifi.h")
#include "new_wifi.h"      // a second Wi-Fi, for the day the password changes
#endif
#if __has_include("ota_password.h")
#include "ota_password.h"
#endif
#endif
#ifndef NEW_WIFI_NAME
#define NEW_WIFI_NAME ""
#define NEW_WIFI_PASSWORD ""
#endif
#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""    // no password = no updates from the PC
#endif

struct PrivateKeys { char wifi[2][33]; char pass[2][65]; char update[65]; };
static PrivateKeys sKeys = {};

static void keysLoad() {                 // before Wi-Fi starts
  Preferences p;
  p.begin("keys", false);
  if (p.getBytesLength("all") == sizeof(sKeys)) p.getBytes("all", &sKeys, sizeof(sKeys));
#ifndef POGO_PUBLIC
  PrivateKeys built = {};
  strlcpy(built.wifi[0], ssid, sizeof(built.wifi[0]));
  strlcpy(built.pass[0], password, sizeof(built.pass[0]));
  strlcpy(built.wifi[1], NEW_WIFI_NAME, sizeof(built.wifi[1]));
  strlcpy(built.pass[1], NEW_WIFI_PASSWORD, sizeof(built.pass[1]));
  strlcpy(built.update, OTA_PASSWORD, sizeof(built.update));
  if (memcmp(&built, &sKeys, sizeof(built)) != 0) {
    sKeys = built;
    p.putBytes("all", &sKeys, sizeof(sKeys));
  }
#endif
  p.end();
}
