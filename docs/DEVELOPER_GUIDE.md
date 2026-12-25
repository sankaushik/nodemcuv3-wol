# Developer Guide: wol-remote

This guide covers how the code is organised, how to build and test it, the
agent's API, and how to extend it. For setup and daily use, see the
[User Manual](USER_MANUAL.md).

---

## 1. Architecture

There are two programs:

| Component | Runs on | Language | Job |
|---|---|---|---|
| **Firmware** (`firmware/`) | NodeMCU v3 / ESP8266 | C++ (Arduino core for ESP8266, PlatformIO) | Reads the button, drives the LEDs, tracks the PC's state, sends WoL and agent requests |
| **wol-agent** (`host-agent/`) | Target PC (Linux, systemd) | Python 3, standard library only | Authenticated HTTP endpoint that runs `systemctl suspend` / `poweroff` |

The firmware uses **three ways** to reach the target:

1. **Wake:** a 102-byte magic packet (6 × `0xFF`, then the MAC 16 times). It
   goes to UDP port 9 at the subnet broadcast (worked out from the remote's
   own IP and mask) and at `255.255.255.255`, `WOL_REPEAT` times each.
2. **Commands:** `POST /sleep` or `POST /poweroff` with
   `Authorization: Bearer <token>`. The agent replies `202` *before* acting, so
   the reply reaches the remote.
3. **State:** one ICMP echo per poll. `GET /health` is used only for the
   status check (a single click while the PC is up).

## 2. Repository layout

```
firmware/
  platformio.ini            envs: nodemcu (USB), ota (espota)
  include/config.h          pins, gesture timings, polling, timeouts (no secrets)
  include/secrets.example.h template for secrets.h (git-ignored)
  src/main.cpp              Wi-Fi, OTA, state machine, commands, serial console
  src/button.{h,cpp}        interrupt-driven gesture decoder
  src/led.{h,cpp}           timer-driven LED pattern engine
  src/net.{h,cpp}           WoL sender, agent HTTP client, ping
host-agent/
  wol-agent.py              HTTP server (ThreadingHTTPServer)
  wol-agent.service         systemd unit (root + sandboxing)
  wol-agent.env.example     configuration template
  install.sh                install / update / --uninstall
docs/                       user manual, this guide, roadmap, ideas
```

## 3. Toolchain and building

```bash
pipx install platformio
cd firmware
cp include/secrets.example.h include/secrets.h   # placeholders are enough to compile
pio run                    # build
pio run -t upload          # flash over USB (default env: nodemcu)
pio device monitor         # 115200 baud, with the exception decoder and timestamps
pio run -e ota -t upload   # flash over Wi-Fi; needs WOL_OTA_PASSWORD in the environment
```

| Item | Value |
|---|---|
| Platform | `espressif8266`, board `nodemcuv2` (the LoLin NodeMCU v3 has the same ESP-12 module and pinout) |
| Library | `dancol90/ESP8266Ping` (everything else comes from the core) |
| Flags | `-Wall`. `FW_VERSION` is set in `platformio.ini` |
| Footprint (v1.0) | About 38% RAM (31 KB of 80 KB), 32% flash (336 KB of 1 MB sketch area) |

If `include/secrets.h` is missing, the build stops with a clear `#error`
telling you to copy the example.

## 4. Firmware design

### 4.1 Main loop (`main.cpp`)

```
loop():  ArduinoOTA.handle → handleWifi → handleSerial → handleButton
         → pollTarget → checkTimeouts → updateLed → delay(5)
```

Nothing in the loop may block for long. The two calls that do block, ping (up
to about 1 s) and HTTP (up to `HTTP_TIMEOUT_MS`), **yield while waiting**. The
button and LED modules are built so they keep working during those waits
(§4.3, §4.4).

### 4.2 State machine

```
UNKNOWN ──2 replies──► UP            UNKNOWN ──3 misses──► DOWN
DOWN ──click/WoL──► WAKING ──2 replies──► UP      (timeout 120 s → DOWN + error)
UP ──double click → 202──► SUSPENDING ──3 misses──► DOWN   (timeout 60 s → UP + error)
UP ──long + confirm → 202──► SHUTTING_DOWN ──3 misses──► DOWN (timeout 180 s → UP + error)
DOWN ──2 replies──► UP   (woken some other way)
UP ──3 misses──► DOWN    (went down some other way; last command = none)
```

- **Polling:** every `POLL_IDLE_MS` (5 s) in UP and DOWN, every
  `POLL_FAST_MS` (1 s) in the other states.
- **Hysteresis:** `UP_THRESHOLD` (2) replies in a row mean up,
  `DOWN_THRESHOLD` (3) misses in a row mean down. Counters reset on every
  state change.
- **Last command:** `SLEEP`, `OFF` or none, kept in **RTC user memory** (magic
  `"WOL1"`). It survives resets and OTA updates but not power loss. It only
  decides which DOWN pattern the LED shows.
- **Gestures that don't fit the state** (e.g. SLEEP while DOWN) are rejected
  with the error overlay and a log line.

### 4.3 Button decoder (`button.cpp`)

- A `CHANGE` interrupt on `BUTTON_PIN` puts `(millis(), level)` into a
  32-entry ring buffer. The ISR uses `GPIP()` and lives in IRAM.
- `buttonPoll(now)` drains the buffer and decodes **using the recorded
  timestamps**, not the time it happens to run. So a double click made while
  `loop()` was blocked in a 1 s ping is still a double click.
- **Debounce:** an edge within `DEBOUNCE_MS` of the last accepted edge is
  ignored. If a bounce was filtered and the pin then settled at a different
  level, a resync step accepts the pin's real level.
- **Events:**
  - `Clicks(n)`: sent once `MULTI_CLICK_GAP_MS` passes after the last
    release, or when the next press comes too late to belong to the sequence.
  - `LongPress`: sent once while the button is still held.
  - `VeryLongPress`: sent once while the button is still held.
- `buttonBusy()` reports a press in progress or clicks not yet emitted. The
  OFF confirmation window uses it so it doesn't expire while a click is still
  being decoded.

### 4.4 LED engine (`led.cpp`)

- A `Ticker` fires every 10 ms. It plays a **base pattern** (loops) or a
  one-shot **overlay** (ack, error, health). An overlay pauses the base.
- Patterns are tables of `{on, ms}` steps (`kBase[]`, `kOverlay[]`). The
  `LedBase` and `LedOverlay` enums index those tables, so keep the order
  matched.
- `Ticker` callbacks run in the SDK's system context and never preempt
  `loop()`, so the shared state needs no locks.
- **LED2** (GPIO16, optional) is driven separately: it blinks while Wi-Fi is
  down and flashes for 60 ms on each outgoing command.

### 4.5 Network (`net.cpp`)

- `sendWakeOnLan()` sends to the subnet broadcast and to `255.255.255.255`,
  `WOL_REPEAT` times each, 100 ms apart.
- `agentRequest()` builds a new `WiFiClient` and `HTTPClient` for each call
  (`HTTP_TIMEOUT_MS`). It returns the HTTP status, or a negative `HTTPC_ERROR_*`
  code (e.g. `-1` connection refused, `-11` read timeout).
- `pingTarget()` sends one echo through `ESP8266Ping`. The call takes about
  1 s even when a reply arrives, because the library waits a full second.
  `setup()` calls `system_set_os_print(0)` to stop the SDK's ping printout.

### 4.6 Settings (`include/config.h`)

| Group | Settings |
|---|---|
| Pins | `BUTTON_PIN` (0 = FLASH), `LED_PIN` (2), `LED_ACTIVE_LOW`, `LED2_PIN` (16, or -1), `LED2_ACTIVE_LOW` |
| Gestures | `DEBOUNCE_MS` 30, `MULTI_CLICK_GAP_MS` 400, `LONG_PRESS_MS` 2000, `VERY_LONG_PRESS_MS` 10000, `CONFIRM_WINDOW_MS` 3000 |
| Monitoring | `POLL_IDLE_MS` 5000, `POLL_FAST_MS` 1000, `UP_THRESHOLD` 2, `DOWN_THRESHOLD` 3, `WAKE_TIMEOUT_MS` 120 s, `SLEEP_TIMEOUT_MS` 60 s, `POWEROFF_TIMEOUT_MS` 180 s |
| Network | `HTTP_TIMEOUT_MS` 3000, `WOL_REPEAT` 3, `WOL_PORT` 9, `WIFI_NO_SLEEP` 1 (turn off for battery use) |

### 4.7 ESP8266 pin notes

| Pin | GPIO | Note |
|---|---|---|
| D3 | 0 | FLASH button. **Boot strap**: LOW at reset enters the bootloader |
| D4 | 2 | Onboard LED (active-low). Boot strap: must be HIGH at reset |
| D8 | 15 | Boot strap: must be LOW at reset. Fine as an output |
| D0 | 16 | No interrupt, no PWM. Needed for timer wake from deep sleep |
| D1, D2 | 5, 4 | Default I²C pins. Keep them free for a display or sensor |
| D5, D6, D7 | 14, 12, 13 | Free for general use. Planned for the external button and LEDs (see roadmap) |
| SD2, SD3 | 9, 10 | Avoid: usually connected to the flash chip |

## 5. wol-agent

### 5.1 HTTP API

All requests need `Authorization: Bearer <WOL_AGENT_TOKEN>`.

| Method and path | Success | Body |
|---|---|---|
| `GET /health` | `200` | `{"host": str, "uptime_s": int, "version": str, "dry_run": bool}` |
| `POST /sleep` | `202` | `{"accepted": "suspend", "delay_s": float, "dry_run": bool}`, then `systemctl suspend` after `delay_s` |
| `POST /poweroff` | `202` | `{"accepted": "poweroff", ...}`, then `systemctl poweroff` |

| Error | When |
|---|---|
| `401` | Missing or wrong token (compared with `hmac.compare_digest`) |
| `403` | Client IP not in `WOL_AGENT_ALLOW_FROM` (when it's set) |
| `404` | Unknown path |
| `429` | Another action within `WOL_AGENT_COOLDOWN` seconds. Measured with `CLOCK_BOOTTIME`, so time spent suspended counts |

### 5.2 Behaviour

- **Startup:** refuses to start with a token shorter than 32 characters.
- **Binding:** listens on exactly one address, `WOL_AGENT_BIND`. If that
  address doesn't exist yet (early boot, just after resume), it retries every
  5 s.
- **Logging:** to stdout, so it ends up in journald. Every refusal and every
  accepted action is logged at WARNING level, with the client's IP.
- **Service:** the unit runs as root, which `poweroff` needs, but sandboxed:
  `ProtectSystem=strict`, `ProtectHome`, `PrivateTmp`, `PrivateDevices`,
  `NoNewPrivileges`, `RestrictAddressFamilies=AF_INET AF_INET6 AF_UNIX`
  (`AF_UNIX` is for D-Bus to logind), `MemoryDenyWriteExecute`.

## 6. Testing

### 6.1 Agent, locally and safely (no root, nothing suspends)

```bash
T=$(openssl rand -hex 32)
WOL_AGENT_TOKEN=$T WOL_AGENT_BIND=127.0.0.1 WOL_AGENT_PORT=18765 \
WOL_AGENT_DRY_RUN=1 WOL_AGENT_DELAY=0.3 python3 -I host-agent/wol-agent.py &
u=http://127.0.0.1:18765
curl -s -w ' %{http_code}\n' $u/health -H "Authorization: Bearer $T"              # 200
curl -s -w ' %{http_code}\n' $u/health -H "Authorization: Bearer wrong"           # 401
curl -s -w ' %{http_code}\n' -X POST $u/sleep -H "Authorization: Bearer $T"       # 202 + "DRY RUN" log
curl -s -w ' %{http_code}\n' -X POST $u/poweroff -H "Authorization: Bearer $T"    # 429 (cooldown)
curl -s -w ' %{http_code}\n' $u/nope -H "Authorization: Bearer $T"               # 404
kill %1
```

### 6.2 Firmware on hardware (test matrix)

Run with the agent in dry-run mode first, then live.

| # | Start | Action | Expected |
|---|---|---|---|
| T1 | Up | Click | 2 dips (health 200). Nothing sent |
| T2 | Up | Double click | 2 flashes, slow blink, then a blip every 4 s |
| T3 | Asleep | Click | 1 flash, fast blink, then solid |
| T4 | Up | Hold 2 s, release, click | Flicker, 3 flashes, slow blink, then a double blip every 4 s |
| T5 | Up | Hold 2 s, release, no click | Flicker for about 3 s, then solid. Nothing sent |
| T6 | Off | Click | PC boots (WoL from S5) |
| T7 | Up, agent stopped | Double click | Error overlay. Stays solid |
| T8 | Any | Wi-Fi off, then on | Heartbeat, then recovers by itself |
| T9 | Asleep | Press RST on the remote | Comes back showing the asleep blip (RTC memory) |
| T10 | Asleep | Wake the PC with its keyboard | Solid within about 10 s |
| T11 | Up | Suspend from the desktop | Double blip ("down, unknown") |

The serial keys (`w`, `s`, `O`, `h`, `p`) call the same command functions as
the gestures, which helps when testing the network side on its own.

## 7. Extending

### 7.1 Phase 2: external button and LEDs (planned)

- **Button:** set `BUTTON_PIN 14` (D5). Wire the button between D5 and GND;
  the internal pull-up is enabled. This frees GPIO0 from user presses, which
  removes the risk of booting into flash mode.
- **LEDs:**
  - Point `LED_PIN` at an external LED on D6 (GPIO12), wired GPIO → 470 Ω →
    LED → GND, with `LED_ACTIVE_LOW false`.
  - Add a second status LED on D7 (GPIO13): Wi-Fi status, errors, and later
    the battery. The likely change is to turn LED2's single pin into a small
    table of outputs.
- Keep D1 and D2 free for I²C.

### 7.2 Adding a gesture or command
1. Add the action in `main.cpp`, following `doAgentAction()`.
2. Map it in `handleButton()`, and in `handleSerial()` for testing.
3. If it needs its own LED feedback, add an overlay: a new `LedOverlay` value
   **and** a matching `kOverlay[]` entry, in the same position.
4. On the agent side, add a path to `ACTIONS` in `wol-agent.py`.

### 7.3 Changing timings or pins
Edit `include/config.h` only. Nothing else hard-codes pins or timings.

## 8. Security model and limits

- **Who you're protecting against:** other devices on the same LAN. The agent
  shouldn't be reachable from anywhere else.
- **Current protections:**
  - binds to one interface
  - bearer token
  - optional IP allow-list
  - host firewall
  - cooldown
- **Known gap:** the token travels over plain HTTP, so a device on the LAN
  that can capture traffic could replay it. Planned fix: an HMAC-SHA256
  signature over a timestamp and the path, accepted within ±30 s (time on
  the ESP from NTP).
- **WoL** has no authentication at all, by design. Anyone on the LAN can wake
  the PC.
- **Secrets** live only in `firmware/include/secrets.h` and
  `/etc/wol-agent.env`. Both are git-ignored or outside the repo, and the
  compiled firmware in `firmware/.pio/` also contains them. Don't share builds.

## 9. Known limitations

- Asleep and off look the same on the network. The remote shows the
  difference only from its own last command, and loses that on power loss.
- Each ping blocks for about 1 s. The button and LED design hides this, but
  the serial console can respond slowly.
- OTA updates need the remote to connect back to the build machine, which a
  firewall there can block.
- `nodemcuv2` board settings: if your clone has a different flash size, set
  `board_build.flash_mode` and `board_build.ldscript` in `platformio.ini`.

## 10. Releasing

1. Bump `FW_VERSION` in `firmware/platformio.ini` and `VERSION` in
   `host-agent/wol-agent.py` if either changed.
2. `pio run` must build with no warnings from `src/`, and the agent tests in
   §6.1 must pass.
3. Run the hardware test matrix (§6.2).
4. Check that no secrets or machine-specific values are staged:
   ```bash
   git diff --cached | grep -nEi 'token|password|[0-9a-f]{64}' | grep -v -e example -e placeholder
   ```
5. Commit, then `git tag -a vX.Y -m "…"` and `git push --follow-tags`.
