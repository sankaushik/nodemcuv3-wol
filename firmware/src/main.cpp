// wol-remote: one-button ON / SLEEP / OFF for one machine.
//
//   short press        ON     (Wake-on-LAN). If already up: status check.
//   double press       SLEEP  (POST /sleep to wol-agent)
//   long press + click OFF    (hold 2 s, LED flickers, click once within 3 s)
//   hold 10 s          restart the remote
//
// Serial test keys (115200 baud): w s O h p r ?   (O = power-off, capital on purpose)

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>

#include "button.h"
#include "config.h"
#include "led.h"
#include "net.h"

#define LOG(fmt, ...) Serial.printf("[%8lu] " fmt "\n", millis(), ##__VA_ARGS__)

namespace {

enum class Target : uint8_t { Unknown, Down, Waking, Up, Suspending, ShuttingDown };
enum class LastCmd : uint32_t { None = 0, Sleep = 1, Off = 2 };

const char *name(Target s) {
  switch (s) {
    case Target::Unknown: return "UNKNOWN";
    case Target::Down: return "DOWN";
    case Target::Waking: return "WAKING";
    case Target::Up: return "UP";
    case Target::Suspending: return "SUSPENDING";
    case Target::ShuttingDown: return "SHUTTING_DOWN";
  }
  return "?";
}

const char *name(LastCmd c) {
  switch (c) {
    case LastCmd::None: return "none";
    case LastCmd::Sleep: return "sleep";
    case LastCmd::Off: return "off";
  }
  return "?";
}

Target state = Target::Unknown;
uint32_t stateSince = 0;
LastCmd lastCmd = LastCmd::None;
uint8_t okCount = 0, failCount = 0;
uint32_t nextPollAt = 0;
bool wifiUp = false;
bool otaStarted = false;
bool confirmPending = false;
uint32_t confirmDeadline = 0;  // 0 = button not yet released after the long press

// ---- Last command survives resets (not power loss) in RTC memory -----------------
struct RtcState { uint32_t magic; uint32_t lastCmd; };
constexpr uint32_t kRtcMagic = 0x574F4C31;  // "WOL1"

void saveLastCmd(LastCmd c) {
  lastCmd = c;
  RtcState r{kRtcMagic, static_cast<uint32_t>(c)};
  ESP.rtcUserMemoryWrite(0, reinterpret_cast<uint32_t *>(&r), sizeof(r));
}

void loadLastCmd() {
  RtcState r{};
  if (ESP.rtcUserMemoryRead(0, reinterpret_cast<uint32_t *>(&r), sizeof(r)) && r.magic == kRtcMagic &&
      r.lastCmd <= static_cast<uint32_t>(LastCmd::Off)) {
    lastCmd = static_cast<LastCmd>(r.lastCmd);
  }
}

// ---- State --------------------------------------------------------------------------
void setState(Target s) {
  if (s != state) LOG("target %s -> %s", name(state), name(s));
  state = s;
  stateSince = millis();
  okCount = failCount = 0;
  if (s == Target::Up) saveLastCmd(LastCmd::None);
}

bool transitional() {
  return state == Target::Unknown || state == Target::Waking || state == Target::Suspending ||
         state == Target::ShuttingDown;
}

void pollTarget(uint32_t now) {
  if (!wifiUp || static_cast<int32_t>(now - nextPollAt) < 0) return;
  bool ok = pingTarget();
  nextPollAt = millis() + (transitional() ? POLL_FAST_MS : POLL_IDLE_MS);

  if (ok) {
    if (okCount < 255) okCount++;
    failCount = 0;
  } else {
    if (failCount < 255) failCount++;
    okCount = 0;
  }
  if (transitional()) LOG("ping %s (ok=%u fail=%u)", ok ? "reply" : "timeout", okCount, failCount);

  const bool isUp = okCount >= UP_THRESHOLD;
  const bool isDown = failCount >= DOWN_THRESHOLD;
  switch (state) {
    case Target::Unknown:
      if (isUp) setState(Target::Up);
      else if (isDown) setState(Target::Down);
      break;
    case Target::Down:
    case Target::Waking:
      if (isUp) setState(Target::Up);
      break;
    case Target::Up:
      if (isDown) {
        LOG("target went down on its own");
        saveLastCmd(LastCmd::None);
        setState(Target::Down);
      }
      break;
    case Target::Suspending:
    case Target::ShuttingDown:
      if (isDown) setState(Target::Down);
      break;
  }
}

void checkTimeouts(uint32_t now) {
  const uint32_t age = now - stateSince;
  if (state == Target::Waking && age > WAKE_TIMEOUT_MS) {
    LOG("wake timed out: no ping reply after %lu s", WAKE_TIMEOUT_MS / 1000);
    ledOverlay(LedOverlay::Error);
    setState(Target::Down);
  } else if ((state == Target::Suspending && age > SLEEP_TIMEOUT_MS) ||
             (state == Target::ShuttingDown && age > POWEROFF_TIMEOUT_MS)) {
    LOG("%s timed out: target still answers ping", name(state));
    ledOverlay(LedOverlay::Error);
    saveLastCmd(LastCmd::None);
    setState(Target::Up);
  }
}

// ---- Commands -------------------------------------------------------------------------
void doHealth(const char *src) {
  String body;
  ledActivity();
  int code = agentRequest(false, "/health", &body);
  LOG("status (%s): HTTP %d %s", src, code, code > 0 ? body.c_str() : HTTPClient::errorToString(code).c_str());
  ledOverlay(code == 200 ? LedOverlay::HealthOk : LedOverlay::Error);
}

void doWake(const char *src) {
  if (!wifiUp) {
    LOG("wake (%s) rejected: no Wi-Fi", src);
    ledOverlay(LedOverlay::Error);
    return;
  }
  if (state == Target::Up) {
    doHealth(src);
    return;
  }
  if (state == Target::Suspending || state == Target::ShuttingDown) {
    LOG("wake (%s) rejected: target is %s", src, name(state));
    ledOverlay(LedOverlay::Error);
    return;
  }
  ledActivity();
  bool ok = sendWakeOnLan();
  LOG("wake (%s): magic packet %s", src, ok ? "sent" : "FAILED");
  if (!ok) {
    ledOverlay(LedOverlay::Error);
    return;
  }
  ledOverlay(LedOverlay::Ack1);
  setState(Target::Waking);
  nextPollAt = millis() + POLL_FAST_MS;
}

void doAgentAction(bool sleep, const char *src) {
  const char *path = sleep ? "/sleep" : "/poweroff";
  if (!wifiUp || state != Target::Up) {
    LOG("%s (%s) rejected: %s", path, src, wifiUp ? name(state) : "no Wi-Fi");
    ledOverlay(LedOverlay::Error);
    return;
  }
  ledActivity();
  String body;
  int code = agentRequest(true, path, &body);
  LOG("%s (%s): HTTP %d %s", path, src, code, code > 0 ? body.c_str() : HTTPClient::errorToString(code).c_str());
  if (code != 202) {
    ledOverlay(LedOverlay::Error);
    return;
  }
  ledOverlay(sleep ? LedOverlay::Ack2 : LedOverlay::Ack3);
  saveLastCmd(sleep ? LastCmd::Sleep : LastCmd::Off);
  setState(sleep ? Target::Suspending : Target::ShuttingDown);
  nextPollAt = millis() + POLL_FAST_MS;
}

// ---- Inputs -----------------------------------------------------------------------------
void handleButton(uint32_t now) {
  uint8_t clicks = 0;
  ButtonEvent ev;
  while ((ev = buttonPoll(now, clicks)) != ButtonEvent::None) {
    switch (ev) {
      case ButtonEvent::Clicks:
        LOG("button: %u click%s", clicks, clicks == 1 ? "" : "s");
        if (confirmPending) {
          confirmPending = false;
          if (clicks == 1) doAgentAction(false, "button");
          else LOG("power-off cancelled");
        } else if (clicks == 1) {
          doWake("button");
        } else if (clicks == 2) {
          doAgentAction(true, "button");
        } else {
          LOG("%u clicks: no action", clicks);
          ledOverlay(LedOverlay::Error);
        }
        break;
      case ButtonEvent::LongPress:
        LOG("button: long press");
        if (state == Target::Up && wifiUp) {
          confirmPending = true;
          confirmDeadline = 0;
          LOG("power-off armed: release, then click once within %u s to confirm", CONFIRM_WINDOW_MS / 1000);
        } else {
          LOG("power-off rejected: target is %s", name(state));
          ledOverlay(LedOverlay::Error);
        }
        break;
      case ButtonEvent::VeryLongPress:
        LOG("button: held %u s, restarting", VERY_LONG_PRESS_MS / 1000);
        Serial.flush();
        ESP.restart();
        break;
      case ButtonEvent::None:
        break;
    }
  }

  if (confirmPending) {
    if (confirmDeadline == 0 && !buttonBusy()) confirmDeadline = now + CONFIRM_WINDOW_MS;
    if (confirmDeadline != 0 && static_cast<int32_t>(now - confirmDeadline) > 0 && !buttonBusy()) {
      confirmPending = false;
      LOG("power-off not confirmed, cancelled");
    }
  }
}

void printStatus() {
  LOG("fw %s | Wi-Fi %s %s RSSI %d | target %s (%s) for %lu s | last cmd %s", FW_VERSION,
      wifiUp ? "up" : "down", WiFi.localIP().toString().c_str(), WiFi.RSSI(), TARGET_NAME,
      name(state), (millis() - stateSince) / 1000, name(lastCmd));
}

void printHelp() {
  Serial.println(F("\nwol-remote keys:  w = wake/status   s = sleep   O = power off (capital)\n"
                   "                  h = agent health  p = print status   r = restart   ? = help\n"
                   "Button (FLASH):   click = ON   double = SLEEP   hold 2 s + click = OFF   hold 10 s = restart\n"));
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 'w': doWake("serial"); break;
      case 's': doAgentAction(true, "serial"); break;
      case 'O': doAgentAction(false, "serial"); break;
      case 'h': doHealth("serial"); break;
      case 'p': printStatus(); break;
      case 'r': LOG("restarting"); Serial.flush(); ESP.restart(); break;
      case '?': printHelp(); break;
      case '\r': case '\n': case ' ': break;
      default: LOG("unknown key '%c' (? for help)", c); break;
    }
  }
}

// ---- Wi-Fi and OTA ------------------------------------------------------------------------
void startOta() {
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([] { LOG("OTA update starting"); });
  ArduinoOTA.onEnd([] { LOG("OTA update done, rebooting"); });
  ArduinoOTA.onError([](ota_error_t e) { LOG("OTA error %u", e); });
  ArduinoOTA.begin();
  LOG("OTA ready as %s.local", HOSTNAME);
}

void handleWifi(uint32_t now) {
  const bool up = WiFi.status() == WL_CONNECTED;
  if (up && !wifiUp) {
    LOG("Wi-Fi connected: %s (RSSI %d dBm), target %s at %s", WiFi.localIP().toString().c_str(), WiFi.RSSI(),
        TARGET_NAME, targetIp().toString().c_str());
    if (!otaStarted) {
      startOta();
      otaStarted = true;
    }
    nextPollAt = now;
  } else if (!up && wifiUp) {
    LOG("Wi-Fi lost, reconnecting");
  }
  wifiUp = up;
  ledSetWifi(up);
}

void updateLed() {
  LedBase b;
  if (!wifiUp) b = LedBase::NoWifi;
  else if (confirmPending) b = LedBase::Confirm;
  else switch (state) {
      case Target::Unknown: b = LedBase::Booting; break;
      case Target::Down: b = lastCmd == LastCmd::Sleep ? LedBase::Asleep : LedBase::OffBlip; break;
      case Target::Waking: b = LedBase::Waking; break;
      case Target::Up: b = LedBase::Solid; break;
      default: b = LedBase::GoingDown; break;
    }
  ledSetBase(b);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(false);
  system_set_os_print(0);  // silence SDK chatter (e.g. "ping 1, timeout 0, ...")
  delay(50);
  Serial.println();
  LOG("wol-remote %s, reset reason: %s", FW_VERSION, ESP.getResetReason().c_str());

  ledBegin();
  buttonBegin();
  loadLastCmd();
  LOG("remembered last command: %s", name(lastCmd));

  if (strcmp(WIFI_SSID, "your-ssid") == 0 || strncmp(AGENT_TOKEN, "paste-", 6) == 0) {
    LOG("WARNING: include/secrets.h still has placeholder values");
  }

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(HOSTNAME);
#ifdef ESP_STATIC_IP
  WiFi.config(IPAddress(ESP_STATIC_IP), IPAddress(ESP_GATEWAY), IPAddress(ESP_SUBNET), IPAddress(ESP_DNS));
#endif
#if WIFI_NO_SLEEP
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
#endif
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  LOG("connecting to Wi-Fi '%s'", WIFI_SSID);

  printHelp();
  stateSince = millis();
}

void loop() {
  const uint32_t now = millis();
  if (otaStarted) ArduinoOTA.handle();
  handleWifi(now);
  handleSerial();
  handleButton(now);
  pollTarget(now);
  checkTimeouts(millis());
  updateLed();
  delay(5);
}
