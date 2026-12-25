#include "led.h"
#include <Ticker.h>
#include "config.h"

namespace {

constexpr uint16_t kTickMs = 10;

struct Step { bool on; uint16_t ms; };
struct Pattern { const Step *steps; uint8_t count; };

template <size_t N>
constexpr Pattern P(const Step (&a)[N]) { return {a, static_cast<uint8_t>(N)}; }

// ---- Base patterns (loop forever) -----------------------------------------------
const Step kOff[]       = {{false, 1000}};
const Step kBooting[]   = {{true, 20}, {false, 480}};
const Step kSolid[]     = {{true, 1000}};
const Step kAsleep[]    = {{true, 30}, {false, 3970}};
const Step kOffBlip[]   = {{true, 30}, {false, 150}, {true, 30}, {false, 3790}};
const Step kWaking[]    = {{true, 125}, {false, 125}};
const Step kGoingDown[] = {{true, 500}, {false, 500}};
const Step kConfirm[]   = {{true, 50}, {false, 50}};
const Step kNoWifi[]    = {{true, 100}, {false, 100}, {true, 100}, {false, 1700}};

const Pattern kBase[] = {
    P(kOff), P(kBooting), P(kSolid), P(kAsleep), P(kOffBlip),
    P(kWaking), P(kGoingDown), P(kConfirm), P(kNoWifi),
};

// ---- Overlays (play once; lead/trail gaps separate them from the base) ---------
const Step kAck1[] = {{false, 300}, {true, 80}, {false, 400}};
const Step kAck2[] = {{false, 300}, {true, 80}, {false, 170}, {true, 80}, {false, 400}};
const Step kAck3[] = {{false, 300}, {true, 80}, {false, 170}, {true, 80},
                      {false, 170}, {true, 80}, {false, 400}};
const Step kHealthOk[] = {{false, 300}, {true, 150}, {false, 150}, {true, 150}, {false, 300}};
const Step kError[] = {{false, 300}, {true, 600}, {false, 150}, {true, 150},
                       {false, 150}, {true, 600}, {false, 400}};

const Pattern kOverlay[] = {P(kAck1), P(kAck2), P(kAck3), P(kHealthOk), P(kError)};

// ---- Player state (only touched from loop() and the Ticker callback, which ---
// ---- never preempt each other on the ESP8266) ---------------------------------
Ticker ticker;
LedBase baseId = LedBase::Off;
uint8_t baseIdx = 0;
int32_t baseLeft = 0;
const Pattern *ov = nullptr;
uint8_t ovIdx = 0;
int32_t ovLeft = 0;

bool wifiOk = false;
uint16_t wifiBlink = 0;
int16_t activityLeft = 0;

void write(int pin, bool activeLow, bool on) {
  if (pin >= 0) digitalWrite(pin, (on ^ activeLow) ? HIGH : LOW);
}

bool advance(const Pattern &p, uint8_t &idx, int32_t &left, bool loop) {
  left -= kTickMs;
  if (left > 0) return true;
  idx++;
  if (idx >= p.count) {
    if (!loop) return false;
    idx = 0;
  }
  left = p.steps[idx].ms;
  return true;
}

void tick() {
  if (ov) {
    write(LED_PIN, LED_ACTIVE_LOW, ov->steps[ovIdx].on);
    if (!advance(*ov, ovIdx, ovLeft, false)) ov = nullptr;
  } else {
    const Pattern &p = kBase[static_cast<uint8_t>(baseId)];
    write(LED_PIN, LED_ACTIVE_LOW, p.steps[baseIdx].on);
    advance(p, baseIdx, baseLeft, true);
  }

  bool on2;
  if (!wifiOk) {
    wifiBlink = (wifiBlink + kTickMs) % 500;
    on2 = wifiBlink < 250;
  } else if (activityLeft > 0) {
    activityLeft -= kTickMs;
    on2 = true;
  } else {
    on2 = false;
  }
  write(LED2_PIN, LED2_ACTIVE_LOW, on2);
}

}  // namespace

void ledBegin() {
  pinMode(LED_PIN, OUTPUT);
  write(LED_PIN, LED_ACTIVE_LOW, false);
  if (LED2_PIN >= 0) {
    pinMode(LED2_PIN, OUTPUT);
    write(LED2_PIN, LED2_ACTIVE_LOW, false);
  }
  baseLeft = kBase[0].steps[0].ms;
  ticker.attach_ms(kTickMs, tick);
}

void ledSetBase(LedBase b) {
  if (b == baseId) return;
  baseId = b;
  baseIdx = 0;
  baseLeft = kBase[static_cast<uint8_t>(b)].steps[0].ms;
}

void ledOverlay(LedOverlay o) {
  ov = &kOverlay[static_cast<uint8_t>(o)];
  ovIdx = 0;
  ovLeft = ov->steps[0].ms;
}

void ledSetWifi(bool connected) { wifiOk = connected; }

void ledActivity() { activityLeft = 60; }
