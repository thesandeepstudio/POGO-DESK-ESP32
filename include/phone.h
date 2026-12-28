// Pogo knows your phone, in two ways:
// 1. Is it home? You press "This is my phone" once on the page. Then Pogo asks the home
//    Wi-Fi every 30 seconds if that phone is there. Nothing is installed on the phone.
// 2. Battery low, a call, a new message: an app on the phone (MacroDroid) opens
//    /phone?e=battery&n=15, /phone?e=call, /phone?e=callend or /phone?e=message&app=WhatsApp.
//    Never names, numbers or texts: only the app's name.
// shortcut: Pogo looks at the address the phone had last. Routers give a phone the same one
// again. If it changes, opening the page or any signal from the app teaches the new one.
#pragma once

#include <Preferences.h>
#include <lwip/etharp.h>
#include <lwip/tcpip.h>

const uint32_t PHONE_LOOK_MS = 30000;
const uint32_t PHONE_WELCOME_SEC = 3600;       // away this long = "Welcome home!"
const uint32_t PHONE_AWAY_SEC = 15 * 60;       // a sleeping phone can be quiet for some minutes

struct PhoneSaved { uint32_t ip; uint8_t mac[6]; };
static PhoneSaved sPhone = {};                 // ip 0 = no phone yet
static volatile uint32_t sPhoneSeenAt = 0;     // upSeconds(), 0 = not seen since the start
static volatile uint32_t sPhoneWelcomeAt = 0;  // came home after an hour or more, 0 = said already
static volatile uint32_t sPhoneLearnedAt = 0;  // millis(), the button was pressed: "Connected!"
static volatile uint32_t sPhoneHomeAt = 0;     // when it came home, 0 = away or not known
static volatile int sPhoneBattery = -1;                 // the last low battery signal
static volatile bool sPhoneCall = false;
static volatile uint32_t sPhoneCallAt = 0, sPhoneBatteryAt = 0, sPhoneMessageAt = 0;
static char sPhoneApp[21] = "";

constexpr bool phoneAway(uint32_t now, uint32_t seen) { return !seen || now - seen >= PHONE_AWAY_SEC; }
static_assert(phoneAway(50, 0) && !phoneAway(1000, 999) && !phoneAway(1899, 1000) && phoneAway(1900, 1000), "phone");

static void phoneLoad() {
  Preferences p;
  if (!p.begin("phone", true)) return;
  if (p.getBytesLength("mine") == sizeof(sPhone)) p.getBytes("mine", &sPhone, sizeof(sPhone));
  p.end();
}

static void phoneSave() {
  Preferences p;
  p.begin("phone", false);
  p.putBytes("mine", &sPhone, sizeof(sPhone));
  p.end();
}

static void phoneSeen() {
  uint32_t now = max<uint32_t>(upSeconds(), 1);
  if (phoneAway(now, sPhoneSeenAt)) sPhoneHomeAt = now;
  if (now - sPhoneSeenAt >= PHONE_WELCOME_SEC) sPhoneWelcomeAt = now;   // never seen = away since the start
  sPhoneSeenAt = now;
}

// Who has this address? Only the network task may look, so the question is handed over.
struct PhoneAsk { uint32_t ip; uint8_t mac[6]; bool request; volatile bool found, done; };

static void phoneArp(void* arg) {              // network task
  PhoneAsk* a = (PhoneAsk*)arg;
  ip4_addr_t ip;
  ip.addr = a->ip;
  for (netif* n = netif_list; n; n = n->next) {
    if (!netif_is_up(n) || !(n->flags & NETIF_FLAG_ETHARP) || !ip4_addr_netcmp(&ip, netif_ip4_addr(n), netif_ip4_netmask(n))) continue;
    eth_addr* mac = nullptr;
    const ip4_addr_t* known = nullptr;
    if (etharp_find_addr(n, &ip, &mac, &known) >= 0 && mac) {
      memcpy(a->mac, mac->addr, 6);
      a->found = true;
    }
    if (a->request) etharp_request(n, &ip);
  }
  a->done = true;
}

static bool phoneFind(uint32_t ip, uint8_t* mac, bool request) {
  static PhoneAsk a;                           // web task only
  a.ip = ip; a.request = request; a.found = false; a.done = false;
  if (tcpip_callback(phoneArp, &a) != ERR_OK) return false;
  while (!a.done) delay(1);
  if (a.found) memcpy(mac, a.mac, 6);
  return a.found;
}

// "This is my phone": the device that opened the page.
static bool phoneLearn(uint32_t ip) {
  PhoneSaved p = {};
  p.ip = ip;
  if (!phoneFind(ip, p.mac, false)) return false;
  sPhone = p;
  phoneSave();
  sPhoneSeenAt = max<uint32_t>(upSeconds(), 1);  // you are here already, no "Welcome home!"
  sPhoneHomeAt = sPhoneSeenAt;
  sPhoneLearnedAt = max<uint32_t>(millis(), 1);
  return true;
}

static void phoneForget() {
  sPhone = {};
  sPhoneSeenAt = sPhoneHomeAt = 0;
  phoneSave();
}

// Every message from the phone: it is home, and maybe it has a new address.
// true = it was your phone.
static bool phoneHeard(uint32_t ip) {
  uint8_t mac[6];
  if (!sPhone.ip || !phoneFind(ip, mac, false) || memcmp(mac, sPhone.mac, 6) != 0) return false;
  if (ip != sPhone.ip) { sPhone.ip = ip; phoneSave(); }
  phoneSeen();
  return true;
}

static void phoneLoop() {                      // web task
  static uint32_t lookAt = 0;
  if (!sPhone.ip) return;
  if (WiFi.status() != WL_CONNECTED) {         // Pogo cannot look now: that is not "away"
    if (sPhoneHomeAt) sPhoneSeenAt = max<uint32_t>(upSeconds(), 1);
    return;
  }
  if (millis() - lookAt >= PHONE_LOOK_MS) {
    lookAt = millis();
    uint8_t mac[6];
    if (phoneFind(sPhone.ip, mac, true) && memcmp(mac, sPhone.mac, 6) == 0) phoneSeen();
  }
  if (sPhoneHomeAt && phoneAway(upSeconds(), sPhoneSeenAt)) sPhoneHomeAt = 0;
  if (sPhoneCall && upSeconds() - sPhoneCallAt > 90) sPhoneCall = false;   // "callend" got lost
}

// The answer for the page or the app, "" = not understood.
static String phoneEvent(const String& e, const String& n, const String& app) {
  uint32_t now = max<uint32_t>(upSeconds(), 1);
  if (e == "home") { phoneSeen(); return "Phone is home"; }
  if (e == "battery") {
    int b = n.toInt();
    if (!n.length() || !isDigit(n[0]) || b > 100) return "";
    sPhoneBattery = b;
    sPhoneBatteryAt = now;
    return "Phone battery " + String(b) + "%";
  }
  if (e == "call" || e == "callend") {
    sPhoneCall = e == "call";
    sPhoneCallAt = now;
    return sPhoneCall ? "Someone is calling" : "Call is over";
  }
  if (e == "message") {
    size_t k = 0;
    for (size_t i = 0; i < app.length() && k < sizeof(sPhoneApp) - 1; i++)
      if (app[i] >= 32 && app[i] < 127) sPhoneApp[k++] = app[i];
    sPhoneApp[k] = 0;
    sPhoneMessageAt = now;
    return String("New message: ") + (k ? sPhoneApp : "phone");
  }
  return "";
}
