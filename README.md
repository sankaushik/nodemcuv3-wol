# nodemcuv3-wol: one-button Wake / Sleep / Power-off remote (ESP8266)

A small Wi-Fi remote, built on a **NodeMCU v3 (ESP8266)**, that controls one
computer on your LAN with a single button:

| Gesture | Action |
|---|---|
| **Click** | **ON**: wake the PC with Wake-on-LAN (from sleep or from shutdown). If the PC is already on: status check |
| **Double click** | **SLEEP**: suspend to RAM |
| **Hold 2 s, release, click** | **OFF**: clean shutdown (needs a confirmation click so it can't happen by accident) |

The board's LED shows the PC's **real** state (up, asleep, off, waking, going
down). The remote pings the PC to find out; it doesn't just remember the last
button press.

**Version 1.0 needs no soldering:** it uses only the NodeMCU's own FLASH button
and blue LED. Plug the board into any USB power source and it works. A
[3D-printable case](Case_3D_Print/) presses the FLASH button through the lid.

<p align="center"><img src="Case_3D_Print/case-render.png" alt="wol-remote in its 3D-printed case" width="480"></p>

---

## How it works

```
 ┌────────────────────────┐                                     ┌──────────────────────────────┐
 │  NodeMCU v3 (ESP8266)  │  ① Wake-on-LAN magic packet (UDP 9)  │  Target PC (Linux, systemd)  │
 │  "wol-remote"          │ ───────────────────────────────────►│  wired NIC with WoL enabled  │
 │                        │                                     │                              │
 │  FLASH button          │  ② HTTP POST /sleep or /poweroff     │  wol-agent (Python service)  │
 │  blue LED              │ ───────────────────────────────────►│    └ systemctl suspend /     │
 │                        │     bearer token, LAN only          │      poweroff                │
 │                        │  ③ ICMP ping, GET /health            │                              │
 │                        │ ◄──────────────────────────────────►│                              │
 └────────────────────────┘                                     └──────────────────────────────┘
```

1. **Wake** is standard Wake-on-LAN. Nothing has to run on the PC.
2. **Sleep and power-off** need help from the PC, because a network packet
   can't make a machine suspend. `wol-agent` is a small Python service (standard
   library only) that accepts authenticated requests from the remote and runs
   `systemctl suspend` or `systemctl poweroff`.
3. **State** comes from ping. Asleep and off look the same on the network, so
   the remote remembers which command it sent.

## Features

- One-button control with debounced, interrupt-driven gesture detection. Clicks
  are never lost, even while the remote is busy on the network.
- LED patterns for every state, plus acknowledgement and error blinks.
- Spots changes made outside the remote: waking the PC with its keyboard, or
  suspending it from the desktop.
- `wol-agent` security:
  - listens on one LAN address only
  - 64-character bearer token, checked in constant time
  - optional allow-list of client IPs
  - cooldown against repeated commands
  - dry-run mode for safe testing
  - hardened systemd unit
- Firmware updates over Wi-Fi (OTA), protected by a password.
- Serial console with test keys for development.
- Fits comfortably: about 38% of RAM, 32% of flash.

## What you need

| Item | Notes |
|---|---|
| NodeMCU v3 (ESP8266, CH340G USB) | Other ESP8266 boards with an ESP-12 module work with pin changes |
| Micro-USB **data** cable | Many cables are charge-only and won't work for flashing |
| Target PC | Linux with systemd (tested on Ubuntu 24.04). Wired Ethernet with Wake-on-LAN enabled in the BIOS |
| 2.4 GHz Wi-Fi | The ESP8266 can't join 5 GHz networks |
| Build machine | [PlatformIO Core](https://platformio.org/install/cli) (`pipx install platformio`) |
| Case (optional) | 3D printer. Files in [`Case_3D_Print/`](Case_3D_Print/) |

## Quick start

```bash
git clone git@github.com:sankaushik/nodemcuv3-wol.git
cd nodemcuv3-wol

# 1. On the target PC: install the agent (starts in dry-run mode, prints a token)
cd host-agent && sudo ./install.sh && cd ..

# 2. Configure the firmware
cp firmware/include/secrets.example.h firmware/include/secrets.h
$EDITOR firmware/include/secrets.h      # Wi-Fi, target MAC/IP, token, OTA password

# 3. Build, flash and watch the log (board on USB)
cd firmware
pio run -t upload
pio device monitor                      # 115200 baud; press ? for test keys
```

Then follow the **[User Manual](docs/USER_MANUAL.md)** for these steps:
- testing in dry-run mode
- switching the agent to live
- firewall rules
- the meaning of every LED pattern

## Documentation

| Document | For |
|---|---|
| [docs/USER_MANUAL.md](docs/USER_MANUAL.md) | Setting it up and using it: target preparation, install, gestures, LEDs, troubleshooting |
| [docs/DEVELOPER_GUIDE.md](docs/DEVELOPER_GUIDE.md) | Architecture, code layout, building, the agent API, testing, releasing |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Planned phases: external button and LEDs, enclosure, battery, hardening |
| [docs/IDEAS.md](docs/IDEAS.md) | Feature backlog for homelab use |
| [Case_3D_Print/README.md](Case_3D_Print/README.md) | Printing and assembling the case |

## Repository layout

```
├── firmware/                  PlatformIO project (Arduino core for ESP8266)
│   ├── platformio.ini         envs: nodemcu (USB), ota (Wi-Fi)
│   ├── include/config.h       pins, timings, thresholds
│   ├── include/secrets.example.h   copy to secrets.h (git-ignored)
│   └── src/                   main.cpp, button.*, led.*, net.*
├── host-agent/                runs on the target PC
│   ├── wol-agent.py           HTTP endpoint (Python 3, standard library only)
│   ├── wol-agent.service      hardened systemd unit
│   ├── wol-agent.env.example  configuration template
│   └── install.sh             install / update / --uninstall
├── Case_3D_Print/             3D-printable case (3MF) and renders
└── docs/
```

## Security notes

- Keep the agent on your LAN. **Never port-forward it**, or the remote, to the
  internet. For remote access, use a VPN (WireGuard or Tailscale) to a machine
  on the LAN.
- The token travels in plain HTTP on the LAN. HMAC request signing is on the
  [roadmap](docs/ROADMAP.md).
- `secrets.h` and `/etc/wol-agent.env` hold secrets and are never committed.

## Status

**v1.0:** working and tested. Wakes a PC from shutdown and from sleep, and
suspends and powers it off. Next is **Phase 2**: an external push button and
LEDs, as a step towards a properly housed device (see the roadmap).

## License

[MIT](LICENSE) © 2026 Sandeep Kaushik
