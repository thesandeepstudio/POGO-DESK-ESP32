// Touch sensor edges, timestamped by an interrupt.
// Drawing one GIF or game frame can take longer than a quick tap, so reading
// the pin once per frame misses taps. The interrupt records them instead.
#pragma once

#include <Arduino.h>

struct TouchEdge {
  bool down;
  uint32_t at;   // millis() when it happened
};

const uint8_t TOUCH_QUEUE_LEN = 16;
static volatile bool sTouchDown[TOUCH_QUEUE_LEN];
static volatile uint32_t sTouchAt[TOUCH_QUEUE_LEN];
static volatile uint8_t sTouchHead = 0;   // written by the interrupt only
static volatile uint8_t sTouchTail = 0;   // written by the reader only
static uint8_t sTouchPin = 0;

static volatile bool sWebTap = false;     // a tap from the web page, for the game

static void IRAM_ATTR onTouchChange() {
  uint8_t next = (sTouchHead + 1) % TOUCH_QUEUE_LEN;
  if (next == sTouchTail) return;   // full: drop, the reader re-checks the pin
  sTouchDown[sTouchHead] = digitalRead(sTouchPin) == HIGH;
  sTouchAt[sTouchHead] = millis();
  sTouchHead = next;
}

static void touchBegin(int pin) {
  sTouchPin = pin;
  pinMode(pin, INPUT_PULLDOWN);
  attachInterrupt(digitalPinToInterrupt(pin), onTouchChange, CHANGE);
}

static bool touchNext(TouchEdge& edge) {
  if (sTouchTail == sTouchHead) return false;
  edge.down = sTouchDown[sTouchTail];
  edge.at = sTouchAt[sTouchTail];
  sTouchTail = (sTouchTail + 1) % TOUCH_QUEUE_LEN;
  return true;
}

static void touchClear() {
  sTouchTail = sTouchHead;
  sWebTap = false;
}