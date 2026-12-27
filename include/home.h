// Is the PC on? The PC script says so every minute (POST /pc), and so does every
// message to /claude. 5 minutes without a sign = Home mode: only cards that do
// not need the PC. The web task (core 0) writes, both cores read.
#pragma once

#include <Arduino.h>
#include <esp_timer.h>

const uint32_t PC_GONE_SEC = 5 * 60;
const uint32_t HOME_TEST_SEC = 4 * 60;          // long enough for all 5 cards

// Seconds since the start, from the 64-bit timer: millis() starts again at 0 after 49 days.
static uint32_t upSeconds() { return (uint32_t)(esp_timer_get_time() / 1000000); }

constexpr bool pcGone(uint32_t now, uint32_t seen) { return now - seen >= PC_GONE_SEC; }
static_assert(!pcGone(299, 0) && pcGone(300, 0) && !pcGone(5000, 4701) && pcGone(5000, 4700), "Home mode");

static volatile uint32_t sPcSeenAt = 0;         // 0 = no sign since the start
static volatile uint32_t sHomeTestAt = 0;       // 0 = no test


static volatile uint32_t sPcBackAt = 0;         // the PC came back after a real Home mode

static uint32_t pcQuietSeconds() {
  uint32_t seen = sPcSeenAt;                    // read before the clock, the other core may change it
  return upSeconds() - seen;
}

static bool pcOn() {
  uint32_t seen = sPcSeenAt;
  return seen && !pcGone(upSeconds(), seen);
}

// A test ignores the PC, else the next sign would end it at once.
static bool homeTesting() {
  uint32_t at = sHomeTestAt;
  return at && upSeconds() - at < HOME_TEST_SEC;
}

static void pcSign() {                          // web task only
  uint32_t now = max<uint32_t>(upSeconds(), 1);
  if (pcGone(now, sPcSeenAt) && !homeTesting()) sPcBackAt = now;
  sPcSeenAt = now;
}

// Old news after a minute: something more important was on screen.
static bool pcJustBack() {
  uint32_t at = sPcBackAt;
  return at && upSeconds() - at < 60;
}

// The first minute of a real Home mode, once. Not after a restart without any sign.
static uint32_t sPcGoneShown = 0;               // the last sign before the PC went off
static bool pcJustGone() {
  uint32_t seen = sPcSeenAt, now = upSeconds();
  return seen && seen != sPcGoneShown && pcGone(now, seen) && now - seen < PC_GONE_SEC + 60 && !homeTesting();
}

static void homeTestToggle() { sHomeTestAt = homeTesting() ? 0 : max<uint32_t>(upSeconds(), 1); }

static bool homeOn() {
  uint32_t seen = sPcSeenAt;                    // 0 after a restart: 5 minutes to wait
  return homeTesting() || pcGone(upSeconds(), seen);
}
