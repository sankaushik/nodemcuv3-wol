# NodeMCU v3 (ESP8266) Homelab Controller — Idea Backlog

A list of ideas for a small Wake-on-LAN and homelab-status device built on a
NodeMCU v3 (LoLin style, ESP8266, CH340G, about 60 × 31 × 13 mm).

> These are ideas, not commitments. Version 1.0 (one-button wake, sleep and
> power-off) is built; the planned next steps are in [ROADMAP.md](ROADMAP.md).
> Pick ideas from here for later versions.

---

## 1. Board facts that shape every design choice

| Item | Detail |
|---|---|
| MCU | ESP8266, 80 MHz, 32-bit, 96 KB RAM, 4 MB flash |
| USB | Micro-USB through a CH340G (Linux driver: `ch341`, built in) |
| Regulator | Usually an AMS1117-3.3 (dropout about 1 V). **It can't run the board from a 1S LiPo directly** |
| ADC | One pin, A0. The NodeMCU's on-board divider gives a 0–3.3 V range |
| Onboard I/O | FLASH button (GPIO0 / D3), RST button, blue LED on the ESP-12 module (GPIO2 / D4, active-low), and on some boards a second LED on GPIO16 / D0 |
| Width | The LoLin v3 is about 31 mm wide and covers both rows of a breadboard. Plan the case for it |

### Pin cheat sheet

| Label | GPIO | Safe use | Caveat |
|---|---|---|---|
| D0 | 16 | Output, deep-sleep wake | No interrupt, no PWM, no I²C |
| D1 | 5 | Anything (I²C SCL by default) | — |
| D2 | 4 | Anything (I²C SDA by default) | — |
| D3 | 0 | Output, or a button read after boot | Boot strap: LOW at boot enters flash mode. The FLASH button is on this pin |
| D4 | 2 | Output (onboard LED) | Boot strap: must be HIGH at boot |
| D5 | 14 | Anything | — |
| D6 | 12 | Anything | — |
| D7 | 13 | Anything | — |
| D8 | 15 | Output | Boot strap: must be LOW at boot (has a pull-down) |
| RX/TX | 3/1 | Serial | Busy while logging over serial |
| SD2/SD3 | 9/10 | **Avoid** | Usually connected to the flash chip |
| A0 | ADC | Analog input | 10-bit, slow, noisy |

---

## 2. Core Wake-on-LAN features

- **The sleep/off problem:** WoL only turns a machine *on*. Sleep and shutdown
  need a small program on the target machine. Options:
  - [sleep-on-lan](https://github.com/SR-G/sleep-on-lan): listens for a magic
    packet with the MAC reversed. Works on Linux and Windows.
  - A tiny HTTP listener with a token (chosen for v1, see the concept doc).
  - Home Assistant or MQTT, if a broker exists.
- **Button gestures** (OneButton library):
  - Short press: wake
  - Double press: sleep
  - Long press: power off, after a confirmation
  - Very long press: open the Wi-Fi setup portal
  - Triple press: switch to the next target machine
- **Real state on the LEDs:** base the LEDs on a ping or a health check of the
  target, never on the last button pressed. Patterns: waking (fast blink),
  up (solid), going down (slow blink), error (double blink).

## 3. Internet and network health LED

Check in layers so the LED tells you *where* the fault is:

| Colour | Meaning |
|---|---|
| Green | Wi-Fi OK, router OK, 1.1.1.1 OK, DNS OK |
| Amber | The router answers but the internet doesn't (ISP outage) |
| Red | Wi-Fi or the router is down |
| Purple | Ping works but DNS doesn't (Pi-hole or AdGuard is down) |

## 4. Hardware add-ons for the spare pins

- **WS2812B LEDs:** any number on one data pin, any colour, adjustable
  brightness.
- **0.96" SSD1306 OLED** on I²C: target name, state, ping time, internet
  uptime, the device's own IP.
- **Optocoupler (PC817) on the motherboard power-switch header:** a real power
  button and a forced off (hold for 5 s). Works when WoL fails.
- **Optocoupler on the power-LED header:** reads the true power state, so you
  can tell sleep from off.
- **Temperature and humidity sensor (SHT31 or BME280):** rack or closet
  monitoring with alerts.
- **Light sensor (LDR) on A0:** dims the LEDs at night.
- **Buzzer** (driven through a transistor on D8): chirps when the internet
  drops or comes back.
- **Modem watchdog relay** on the modem's **low-voltage DC** supply (never
  mains), or a smart plug: power-cycles the modem after N minutes with no
  internet.

## 5. Software and homelab integrations

- **Internet outage log:** NTP timestamps, saved to LittleFS, shown on a web
  page. Useful when you complain to the ISP.
- **Notifications** through ntfy, Gotify or Telegram: "Internet back after
  14 min", "NAS is awake".
- **Several targets:** a list of MACs on a web page. The button controls the
  selected target.
- **Scheduled wake and sleep:** for example, wake the backup NAS at 02:00 and
  sleep it after the backup reports success.
- **Uptime Kuma push monitor:** the device sends a heartbeat, so the device
  itself is monitored.
- **MQTT with Home Assistant auto-discovery.**
- **OTA updates and a WiFiManager setup portal.**
- **Sleep blockers:** refuse to sleep the target while a GPU job, a backup or
  an SSH session is running, unless forced.

## 6. Firmware stack options

| Option | Good for | Weak at |
|---|---|---|
| ESPHome | Fast setup if Home Assistant exists. Has `wake_on_lan`, `on_multi_click` and `status_led` built in | Custom state machines, outage log, ping (needs extra components) |
| PlatformIO with Arduino | Full control, web UI, custom logic | More code to maintain |

## 7. Security notes

- WoL packets and the ESP's web UI have no real security of their own. Keep
  both on the LAN only.
- Put a password on the web UI. Sleep and shutdown commands need a token, and
  later an HMAC with a timestamp so a captured request can't be replayed.
- For remote access, use Tailscale or WireGuard on another machine. Never
  forward ports to the ESP.

## 8. Case ideas (for later)

- Parametric OpenSCAD model, using real caliper measurements of the board
  (v3 clones differ by about 1 mm).
- USB cutout kept reachable for flashing.
- LEDs that glow through a thin (about 0.6 mm) window printed in translucent
  PETG, or light pipes.
- Printed button cap over a 6 × 6 mm or 12 × 12 mm tactile switch.
- Keep the antenna end clear of metal and screws.
- A pocket for the LiPo that holds it without pressing on it, plus a slide
  switch.
- Mounting: keyhole slots for a wall, a 10" rack panel version, or a desk
  stand.
- Optional OLED window.
