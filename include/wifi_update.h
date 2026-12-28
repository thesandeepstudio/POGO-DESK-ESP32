// New versions over Wi-Fi, sent by tools/pogo_update.py to port 3232.
// Pogo sends a one-time number, the PC answers with size, SHA-256 of the file and a proof
// made with the password (HMAC). Only then Pogo reads the file, and only that exact file counts.
// The new version goes into the free slot. It is on trial until it has been on Wi-Fi for
// 20 seconds with the screen running. If that does not happen in 4 minutes, or if it
// restarts before, Pogo goes back to the version before.
#pragma once

#include <Update.h>
#include <WiFi.h>
#include <lwip/sockets.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include "private_keys.h"
#ifndef TRIAL_MS
#define TRIAL_MS (4 * 60000UL)
#endif

const uint32_t TRIAL_GOOD_MS = 20000;

static volatile bool sUpdating = false;
static volatile uint32_t sUpdateGot = 0, sUpdateSize = 0;
static volatile uint32_t sScreenAt = 0;  // the drawing loop is alive, set by handleTouch()
static volatile bool sOnTrial = false;

// The Arduino core would call every new version good right at the start.
extern "C" bool verifyRollbackLater() { return true; }

static void trialOver(void*) {
  if (sOnTrial && !sUpdating) esp_ota_mark_app_invalid_rollback_and_reboot();
}

static void trialBegin() {               // first thing in setup()
  esp_ota_img_states_t state;
  sOnTrial = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
             state == ESP_OTA_IMG_PENDING_VERIFY;
  if (!sOnTrial) return;
  esp_timer_create_args_t args = {};
  args.callback = trialOver;
  args.name = "trial";
  esp_timer_handle_t timer;
  if (esp_timer_create(&args, &timer) == ESP_OK) esp_timer_start_once(timer, (uint64_t)TRIAL_MS * 1000);
}

static void trialCheck() {               // web task: this one can receive the next update
  static uint32_t since = 0;
  if (!sOnTrial) return;
  uint32_t now = millis();
  bool good = WiFi.status() == WL_CONNECTED && sScreenAt && now - sScreenAt < 2000;
  if (!good) { since = 0; return; }
  if (!since) since = now;
  if (now - since < TRIAL_GOOD_MS) return;
  if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) sOnTrial = false;
}

static WiFiServer sUpdateServer(3232);

static char sUpdateLast[48] = "";       // how the last try ended, in /more.json

// Reads straight from the socket: WiFiClient::connected() can see an old error as "closed".
static bool updateRead(WiFiClient& c, uint8_t* to, size_t size, uint32_t limitMs) {
  uint32_t start = millis();
  while (size) {
    int n = recv(c.fd(), to, size, MSG_DONTWAIT);
    if (n > 0) { to += n; size -= n; start = millis(); continue; }
    int why = n == 0 ? 0 : errno;
    bool waiting = n < 0 && (why == EWOULDBLOCK || why == EAGAIN || why == EINTR);
    if (!waiting || millis() - start > limitMs) {
      snprintf(sUpdateLast, sizeof(sUpdateLast), "%s, error %d, at %u", waiting ? "too slow" : "cut off", why, (unsigned)sUpdateGot);
      return false;
    }
    delay(2);
  }
  return true;
}

static void updateHex(const uint8_t* in, size_t n, char* out) {
  for (size_t i = 0; i < n; i++) snprintf(out + i * 2, 3, "%02x", in[i]);
}

// --- Writing a new version into the free slot, for both ways: from the PC and from GitHub ---
static mbedtls_sha256_context sUpdateSha;
static portMUX_TYPE sUpdateMux = portMUX_INITIALIZER_UNLOCKED;

// Every step answers nullptr or the reason why not.
static const char* updateOpen(uint32_t size) {
  portENTER_CRITICAL(&sUpdateMux);
  bool busy = sUpdating;
  if (!busy) { sUpdateGot = 0; sUpdateSize = size; sUpdating = true; }
  portEXIT_CRITICAL(&sUpdateMux);
  if (busy) return "another update is running";
  if (!Update.begin(size)) { sUpdating = false; return "too big or no free slot"; }
  mbedtls_sha256_init(&sUpdateSha);
  mbedtls_sha256_starts_ret(&sUpdateSha, 0);
  return nullptr;
}

static bool updateAdd(uint8_t* buf, size_t n) {
  bool ok = Update.write(buf, n) == n;
  if (!ok) snprintf(sUpdateLast, sizeof(sUpdateLast), "memory: %s", Update.errorString());
  mbedtls_sha256_update_ret(&sUpdateSha, buf, n);
  sUpdateGot = sUpdateGot + n;
  return ok;
}

static const char* updateClose(bool ok, const char* shaHex) {
  uint8_t got[32];
  char gotHex[65];
  mbedtls_sha256_finish_ret(&sUpdateSha, got);
  mbedtls_sha256_free(&sUpdateSha);
  updateHex(got, 32, gotHex);
  const char* why = nullptr;
  if (!ok || memcmp(gotHex, shaHex, 64) != 0) { Update.abort(); why = "the file did not arrive complete"; }
  else if (!Update.end()) why = "the file is not a Pogo version";
  if (why) sUpdating = false;            // else it stays on until the restart
  return why;
}

// One line back to the PC: "ok" or the reason.
static const char* updateReceive(WiFiClient& c) {
  if (strlen(sKeys.update) < 20) return "no password set";
  uint8_t random[16], proof[32];
  char once[33], head[200];
  esp_fill_random(random, sizeof(random));
  updateHex(random, 16, once);
  c.printf("POGO %s\n", once);

  // "<size, 8 hex><sha256, 64 hex><proof, 64 hex>"
  if (!updateRead(c, (uint8_t*)head, 136, 4000)) return "no answer";
  head[136] = 0;
  char text[106];
  snprintf(text, sizeof(text), "%s%.72s", once, head);
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const uint8_t*)sKeys.update,
                  strlen(sKeys.update), (const uint8_t*)text, strlen(text), proof);
  char proofHex[65];
  updateHex(proof, 32, proofHex);
  uint8_t diff = 0;
  for (int i = 0; i < 64; i++) diff |= proofHex[i] ^ head[72 + i];
  if (diff) return "wrong password";
  if (sOnTrial) return "the last update is still on trial";

  char sizeHex[9] = {};
  memcpy(sizeHex, head, 8);
  uint32_t size = strtoul(sizeHex, nullptr, 16);
  const char* why = updateOpen(size);
  if (why) return why;
  c.print("GO\n");
  static uint8_t buf[1024];
  bool ok = true;
  while (ok && sUpdateGot < size) {
    size_t n = min<uint32_t>(sizeof(buf), size - sUpdateGot);
    ok = updateRead(c, buf, n, 10000) && updateAdd(buf, n);
  }
  why = updateClose(ok, head + 8);
  if (why) return why;
  return "ok";
}

static void updateLoop() {               // web task
  static bool open = false;
  if (WiFi.status() != WL_CONNECTED) return;
  if (!open) { sUpdateServer.begin(); open = true; }
  WiFiClient c = sUpdateServer.available();
  if (!c) return;
  if (!sUpdating) sUpdateGot = 0;
  sUpdateLast[0] = 0;
  const char* answer = updateReceive(c);
  if (!sUpdateLast[0]) snprintf(sUpdateLast, sizeof(sUpdateLast), "%s", answer);
  c.printf("%s\n", answer);
  bool restart = strcmp(answer, "ok") == 0;
  delay(restart ? 800 : 50);
  c.stop();
  if (restart) ESP.restart();
}

static String appId() {                  // the first 8 bytes of the program's fingerprint
  char b[17];
  const uint8_t* sha = esp_ota_get_app_description()->app_elf_sha256;
  for (int i = 0; i < 8; i++) snprintf(b + i * 2, 3, "%02x", sha[i]);
  return b;
}
