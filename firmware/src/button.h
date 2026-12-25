#pragma once
#include <Arduino.h>

// Gesture decoder for one active-low button.
// Edges are timestamped in an interrupt, so gestures are decoded correctly even
// if loop() was blocked (ping, HTTP) while the button was being pressed.

enum class ButtonEvent : uint8_t {
  None,
  Clicks,         // one or more short presses; count in `clicks`
  LongPress,      // held >= LONG_PRESS_MS (fires once, while still held)
  VeryLongPress,  // held >= VERY_LONG_PRESS_MS (fires once, while still held)
};

void buttonBegin();
// Call often. Returns the next decoded event, or None.
ButtonEvent buttonPoll(uint32_t now, uint8_t &clicks);
// True while the button is held or a click sequence is still being collected.
bool buttonBusy();
