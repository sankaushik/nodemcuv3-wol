#pragma once
#include <Arduino.h>

// LED engine driven by a 10 ms timer (Ticker), so patterns keep running while
// loop() waits on the network.

enum class LedBase : uint8_t {
  Off,
  Booting,    // short tick every 0.5 s: Wi-Fi up, target state not known yet
  Solid,      // target up
  Asleep,     // single blip every 4 s: down after a SLEEP command
  OffBlip,    // double blip every 4 s: down after OFF, or down for unknown reason
  Waking,     // 4 Hz: wake sent, waiting for the target
  GoingDown,  // 1 Hz: sleep/off sent, waiting for the target to go quiet
  Confirm,    // 10 Hz flicker: click once to confirm power-off
  NoWifi,     // heartbeat (double beat every 2 s): remote is not on Wi-Fi
};

enum class LedOverlay : uint8_t {
  Ack1,      // 1 flash: ON accepted
  Ack2,      // 2 flashes: SLEEP accepted
  Ack3,      // 3 flashes: OFF accepted
  HealthOk,  // 2 dips: status check OK (agent reachable)
  Error,     // long-short-long: rejected, failed or timed out
};

void ledBegin();
void ledSetBase(LedBase b);
void ledOverlay(LedOverlay o);  // plays once on top of the base pattern
void ledSetWifi(bool connected);  // LED2: blinks while Wi-Fi is down
void ledActivity();               // LED2: short flash on network command
