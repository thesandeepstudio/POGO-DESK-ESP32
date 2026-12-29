// Hand sensor (infrared) on G22: LOW while something is close in front of it.
// A wave = next screen, or "seen it" when a message is on screen. A hand held still = petting Pogo.
#pragma once

#include <Arduino.h>

const int HAND_PIN = 22;
const uint32_t WAVE_MIN_MS = 30, WAVE_REST_MS = 700, HAND_HOLD_MS = 1500;

static volatile uint32_t sHandDownAt = 0;      // 0 = nothing in front
static volatile bool sHandWave = false;
static volatile uint32_t sHandCount = 0;       // waves since the start, for the wire test

static void IRAM_ATTR onHandChange() {
  static uint32_t lastWave = 0;
  uint32_t now = millis();
  if (digitalRead(HAND_PIN) == LOW) {
    if (!sHandDownAt) sHandDownAt = now ? now : 1;
    return;
  }
  uint32_t from = sHandDownAt;
  sHandDownAt = 0;
  if (!from || now - from < WAVE_MIN_MS || now - from >= HAND_HOLD_MS || now - lastWave < WAVE_REST_MS) return;
  lastWave = now;
  sHandCount = sHandCount + 1;
  sHandWave = true;
}

static void handBegin() {
  pinMode(HAND_PIN, INPUT_PULLUP);             // no sensor = always clear
  sHandDownAt = 0;                             // something that stands there from the start does not count
  attachInterrupt(digitalPinToInterrupt(HAND_PIN), onHandChange, CHANGE);
}

static bool handWaved() {
  if (!sHandWave) return false;
  sHandWave = false;
  return true;
}

// True once for each hand that stays.
static bool handHeld() {
  static uint32_t told = 0;
  uint32_t from = sHandDownAt;
  if (!from || from == told || millis() - from < HAND_HOLD_MS) return false;
  told = from;
  return true;
}
