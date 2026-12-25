# Roadmap

## v1.0: one-button remote, board only (done)

- [x] Wake-on-LAN (wakes from both shutdown and sleep)
- [x] Sleep and power-off through `wol-agent` (bearer token, dry-run mode,
      cooldown, hardened systemd unit)
- [x] Gestures: click = ON or status, double click = SLEEP,
      hold + confirm = OFF, hold 10 s = restart
- [x] LED patterns based on the PC's real state (ping), with ack and error
      overlays
- [x] Last command kept in RTC memory, OTA updates, serial test console
- [x] Uses only the parts already on the board: FLASH button, blue LED
- [x] 3D-printed three-part case (tray, lid, FLASH plunger):
      [`Case_3D_Print/`](../Case_3D_Print/)

## Phase 2: external button and LEDs

Goal: controls that can be mounted in a case.

- [ ] Panel-mount or 12 mm momentary push button on **D5 / GPIO14**, wired
      to GND (internal pull-up)
- [ ] **Power-state LED** (green, 3 mm or 5 mm) on **D6 / GPIO12**, through
      470 Ω to GND
- [ ] **Status LED** (amber, or a two-colour LED) on **D7 / GPIO13**: Wi-Fi,
      errors, later the battery
- [ ] Firmware: move the button to GPIO14, active-high LEDs, a table of
      LED outputs. Keep FLASH working as a second input
- [ ] Optional: WS2812B addressable LEDs (one data pin, any colour) instead of
      separate LEDs
- [ ] Keep D1 and D2 free for an I²C display or sensor

## Phase 3: enclosure for the external controls

- [x] v1 case for the bare board (FLASH plunger), shipped with v1.0
- [ ] Case revision for Phase 2: panel button, LED windows or light pipes,
      antenna end kept clear of metal
- [ ] Mounting: desk stand, wall keyholes, or a 10" rack panel

## Phase 4: battery (LiPo)

- [ ] 1S LiPo, TP4056 charger with protection, 5 V boost converter into
      `VIN`. The board's AMS1117 regulator can't run directly from a LiPo
- [ ] Battery voltage on A0, through a 100 kΩ series resistor (0–4.2 V full
      scale)
- [ ] Power modes: mostly on USB with the battery as backup, and/or deep
      sleep with the button wiring a short pulse to RST
- [ ] `WIFI_NO_SLEEP 0`, low-battery LED pattern

## Phase 5: hardening and integrations

- [ ] HMAC-signed requests with a timestamp (replay protection)
- [ ] Agent without root (dedicated user plus a polkit rule)
- [ ] Sleep blockers: refuse while a GPU job, SSH session or `systemd-inhibit`
      lock is active, unless forced
- [ ] Status web page on the remote, MQTT or Home Assistant, notifications

More ideas: [IDEAS.md](IDEAS.md).
