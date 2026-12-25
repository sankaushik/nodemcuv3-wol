#include "button.h"
#include "config.h"

namespace {

// ---- Edge queue filled by the interrupt -----------------------------------------
constexpr uint8_t kEdgeQ = 32;
volatile uint32_t edgeTime[kEdgeQ];
volatile bool edgeLow[kEdgeQ];
volatile uint8_t edgeHead = 0, edgeTail = 0;

void IRAM_ATTR onEdge() {
  uint8_t next = (edgeHead + 1) % kEdgeQ;
  if (next == edgeTail) return;  // full: drop (debounce noise only)
  edgeTime[edgeHead] = millis();
  edgeLow[edgeHead] = !GPIP(BUTTON_PIN);
  edgeHead = next;
}

bool popEdge(uint32_t &t, bool &low) {
  noInterrupts();
  bool have = edgeTail != edgeHead;
  if (have) {
    t = edgeTime[edgeTail];
    low = edgeLow[edgeTail];
    edgeTail = (edgeTail + 1) % kEdgeQ;
  }
  interrupts();
  return have;
}

// ---- Output event queue ---------------------------------------------------------
struct Out { ButtonEvent ev; uint8_t clicks; };
constexpr uint8_t kOutQ = 8;
Out outQ[kOutQ];
uint8_t outHead = 0, outTail = 0;

void emit(ButtonEvent ev, uint8_t clicks = 0) {
  uint8_t next = (outHead + 1) % kOutQ;
  if (next == outTail) return;
  outQ[outHead] = {ev, clicks};
  outHead = next;
}

// ---- Decoder state ----------------------------------------------------------------
bool pressed = false;      // debounced state
uint32_t lastEdge = 0;     // time of last accepted edge
uint32_t pressStart = 0;
uint32_t lastRelease = 0;
uint8_t clickCount = 0;
bool longFired = false;
bool veryLongFired = false;

void acceptEdge(uint32_t t, bool low) {
  if (low == pressed) return;                // no change
  if (t - lastEdge < DEBOUNCE_MS) return;    // bounce
  lastEdge = t;
  pressed = low;
  if (pressed) {
    // A new press after a long enough gap closes the previous click sequence.
    if (clickCount > 0 && t - lastRelease >= MULTI_CLICK_GAP_MS) {
      emit(ButtonEvent::Clicks, clickCount);
      clickCount = 0;
    }
    pressStart = t;
    longFired = veryLongFired = false;
  } else {
    uint32_t held = t - pressStart;
    if (!longFired && held >= LONG_PRESS_MS) {  // loop() was blocked during the hold
      longFired = true;
      emit(ButtonEvent::LongPress);
    }
    if (!longFired) {
      clickCount++;
      lastRelease = t;
    }
  }
}

}  // namespace

void buttonBegin() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pressed = !GPIP(BUTTON_PIN);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onEdge, CHANGE);
}

ButtonEvent buttonPoll(uint32_t now, uint8_t &clicks) {
  uint32_t t;
  bool low;
  bool sawEdge = false;
  while (popEdge(t, low)) {
    acceptEdge(t, low);
    sawEdge = true;
  }
  // If a bounce was filtered and the pin settled elsewhere, resynchronise.
  if (!sawEdge && now - lastEdge > 4 * DEBOUNCE_MS) {
    bool level = !GPIP(BUTTON_PIN);
    if (level != pressed) acceptEdge(now, level);
  }

  if (pressed) {
    uint32_t held = now - pressStart;
    if (!longFired && held >= LONG_PRESS_MS) {
      longFired = true;
      emit(ButtonEvent::LongPress);
    }
    if (!veryLongFired && held >= VERY_LONG_PRESS_MS) {
      veryLongFired = true;
      emit(ButtonEvent::VeryLongPress);
    }
  } else if (clickCount > 0 && now - lastRelease >= MULTI_CLICK_GAP_MS) {
    emit(ButtonEvent::Clicks, clickCount);
    clickCount = 0;
  }

  if (outTail == outHead) return ButtonEvent::None;
  Out o = outQ[outTail];
  outTail = (outTail + 1) % kOutQ;
  clicks = o.clicks;
  return o.ev;
}

bool buttonBusy() { return pressed || clickCount > 0 || outTail != outHead; }
