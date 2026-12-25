# User Manual: wol-remote v1.0

This manual takes you from a bare NodeMCU board to a working one-button remote
that wakes, suspends and powers off one PC on your network.

**Example values used throughout.** Replace them with your own.

| Placeholder | Example | Meaning |
|---|---|---|
| `TARGET_IP` | `192.168.1.10` | The PC's **wired** IP address |
| `TARGET_MAC` | `aa:bb:cc:dd:ee:ff` | The PC's **wired** network card's MAC address |
| `REMOTE_IP` | `192.168.1.50` | The IP address the remote will use |
| `GATEWAY` | `192.168.1.1` | Your router |
| `wired NIC` | `enp3s0` | The name of the PC's wired interface |

---

## 1. Before you start

**Hardware**
- A NodeMCU v3 (ESP8266, CH340G USB chip).
- A micro-USB **data** cable. Charge-only cables are common and won't work
  for flashing. Later, any USB power supply will do.

**Target PC**
- Linux with systemd (tested on Ubuntu 24.04).
- Connected by **wired Ethernet**: Wake-on-LAN over Wi-Fi is rarely reliable.

**Network**
- A **2.4 GHz** Wi-Fi network that the remote can join, on the same LAN as the
  PC.

**Build machine** (can be the target PC itself)
- PlatformIO Core:
  ```bash
  pipx install platformio      # then: pipx ensurepath, and open a new terminal
  ```
- Your user must be in the `dialout` group to use the serial port: run
  `groups`. If it's missing, run `sudo usermod -aG dialout $USER` and log in
  again.

## 2. Prepare the target PC

### 2.1 Find its wired MAC and IP
```bash
ip -br link        # e.g.  enp3s0  UP  aa:bb:cc:dd:ee:ff
ip -br addr        # e.g.  enp3s0  UP  192.168.1.10/24
```
Write both down. Give the PC a **fixed IP**, either with a DHCP reservation in
the router or a static IP. The remote finds the PC by that address.

### 2.2 Enable Wake-on-LAN
1. **BIOS/UEFI:**
   - Turn on *Wake on LAN* (sometimes called *Power on by PCI-E* or *Wake Up
     on LAN*).
   - Turn **off** *ErP / EuP / Deep Sleep*, or the network card loses power
     when the PC is shut down.
2. **Linux,** so the setting stays after a reboot (NetworkManager):
   ```bash
   nmcli -t -f NAME,DEVICE connection show --active   # find the wired connection's name
   sudo nmcli connection modify "<wired connection>" 802-3-ethernet.wake-on-lan magic
   sudo ethtool <wired NIC> | grep Wake-on            # expect: Wake-on: g
   ```
3. **Test it** from another machine on the LAN, with the PC shut down:
   ```bash
   wakeonlan aa:bb:cc:dd:ee:ff        # sudo apt install wakeonlan
   ```

### 2.3 Check that suspend works
```bash
cat /sys/power/mem_sleep      # "[deep]" means real suspend-to-RAM
systemctl suspend             # wake with the keyboard; check your services come back
```

## 3. Install the agent on the target PC

The agent receives the remote's sleep and power-off requests.

```bash
cd host-agent
sudo ./install.sh
```

The script:
- installs the agent to `/opt/wol-agent` and enables the `wol-agent` systemd
  service
- creates `/etc/wol-agent.env` (readable by root only) with a **random token**
  and **dry-run mode ON**
- binds the agent to the IP of the interface that carries your default route,
  and **warns if that's a Wi-Fi interface**
- prints the **token**, which you'll need in step 4
- tells you whether **ufw** is active

**If ufw is active, you must allow the remote in.** Without this rule, wake
still works, but sleep and power-off silently do nothing.
```bash
sudo ufw allow from 192.168.1.50 to 192.168.1.10 port 8765 proto tcp comment 'wol-remote'
```

Check the agent:
```bash
systemctl status wol-agent
sudo grep -E 'BIND|DRY' /etc/wol-agent.env
curl -s http://192.168.1.10:8765/health -H "Authorization: Bearer <token>"
# → {"host": "...", "uptime_s": ..., "version": "1.0.0", "dry_run": true}
```

### Agent settings (`/etc/wol-agent.env`)

| Setting | Default | Meaning |
|---|---|---|
| `WOL_AGENT_TOKEN` | random, 64 hex characters | Shared secret. Must match `AGENT_TOKEN` in the firmware |
| `WOL_AGENT_BIND` | detected | The address the agent listens on. Use the **wired** IP, never `0.0.0.0` |
| `WOL_AGENT_PORT` | `8765` | TCP port |
| `WOL_AGENT_ALLOW_FROM` | empty (any) | Comma-separated client IPs. Set it to `REMOTE_IP` for extra safety |
| `WOL_AGENT_DELAY` | `1.5` | Seconds between replying and acting |
| `WOL_AGENT_COOLDOWN` | `30` | Seconds during which a second sleep or off is refused |
| `WOL_AGENT_DRY_RUN` | `1` | `1` = only log "would suspend". `0` = live |

After any change: `sudo systemctl restart wol-agent`.

## 4. Configure the firmware

```bash
cp firmware/include/secrets.example.h firmware/include/secrets.h
```

Edit `firmware/include/secrets.h`:

| Setting | Example |
|---|---|
| `WIFI_SSID`, `WIFI_PASSWORD` | Your 2.4 GHz network |
| `ESP_STATIC_IP`, `ESP_GATEWAY`, `ESP_SUBNET`, `ESP_DNS` | **Recommended.** Uncomment and set, e.g. `192, 168, 1, 50`. Pick an address **outside the router's DHCP pool** |
| `TARGET_NAME` | Any label, e.g. `"my-pc"` (only used in the log) |
| `TARGET_MAC` | `{ 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF }` |
| `TARGET_IP` | `192, 168, 1, 10` (commas, not dots) |
| `AGENT_PORT` | `8765` |
| `AGENT_TOKEN` | The token printed by `install.sh` |
| `OTA_PASSWORD` | A password for updates over Wi-Fi |

`secrets.h` is git-ignored. Never commit it.

## 5. Build and flash

1. Plug in the board and check it's detected:
   ```bash
   lsusb | grep 1a86      # "QinHeng Electronics CH340 serial converter"
   ls /dev/ttyUSB*        # "/dev/ttyUSB0"
   ```
2. Build and flash:
   ```bash
   cd firmware
   pio run                # build only. The first run downloads the toolchain (a few minutes)
   pio run -t upload      # build and flash over USB
   ```
3. Watch the log:
   ```bash
   pio device monitor     # run it from inside firmware/ so it uses 115200 baud
   ```

Expected log:
```
[     130] wol-remote 1.0.0, reset reason: External System
[     235] connecting to Wi-Fi 'your-ssid'
[    5143] Wi-Fi connected: 192.168.1.50 (RSSI -45 dBm), target my-pc at 192.168.1.10
[    5146] OTA ready as wol-remote.local
[    8148] target UNKNOWN -> UP
```
A burst of garbage characters right after a reset is normal. The chip's
built-in bootloader prints at 74880 baud. (A "Use 9600 bps" note printed on
some boards applies to their factory firmware, not to this one.)

### 5.1 Optional: put it in the case
Print and assemble the case in [`Case_3D_Print/`](../Case_3D_Print/README.md) **after** the first
flash. The lid's plunger presses FLASH, so every gesture below works through the case.
The RST button is covered: use the 10 s hold, or unplug and plug in again, to restart.

## 6. First test (dry run), then go live

In the serial monitor:

| Key | Expected |
|---|---|
| `h` | `status (serial): HTTP 200 {"host": ..., "dry_run": true}` |
| `s` | `/sleep (serial): HTTP 202 {"accepted": "suspend", ..., "dry_run": true}` |

The agent log (`journalctl -u wol-agent -f`) shows
`DRY RUN: would execute /usr/bin/systemctl suspend`. In dry-run mode the remote
still waits for the PC to stop answering pings. It times out after 60 s and
shows the error blink, which is expected.

**Go live:**
```bash
sudo sed -i 's/^WOL_AGENT_DRY_RUN=1/WOL_AGENT_DRY_RUN=0/' /etc/wol-agent.env
sudo systemctl restart wol-agent
```

## 7. Daily use

### 7.1 Button (the FLASH button, beside the USB socket)

| Gesture | When the PC is… | Action |
|---|---|---|
| **Click** | off, asleep or waking | **ON**: sends Wake-on-LAN |
| **Click** | up | **Status check**: 2 dips = agent OK, long-short-long = problem |
| **Double click** (within 0.4 s) | up | **SLEEP** |
| **Hold 2 s**, release, **click within 3 s** | up | **OFF**: the LED flickers while waiting for the confirmation click |
| Hold 2 s, release, no click | up | Cancelled, nothing sent |
| **Hold 10 s** | any | Restarts the remote |

> **Don't hold FLASH while plugging in or pressing RST.** The ESP8266 then
> starts in flash mode and does nothing. Press RST again to recover.

Wait **30 s** between sleep and power-off commands (the agent's cooldown).

### 7.2 LED (blue LED on the ESP-12 module)

| Pattern | Meaning |
|---|---|
| **Solid** | PC is up |
| **One short blip every 4 s** | PC is asleep (you sent SLEEP) |
| **Two short blips every 4 s** | PC is off, or went down without a command from the remote |
| **Fast blink (4 Hz)** | Wake sent, waiting for the PC to answer (gives up after 120 s) |
| **Slow blink (1 Hz)** | Sleep or off sent, waiting for the PC to go quiet (gives up after 60 s or 180 s) |
| **Fast flicker (10 Hz)** | Power-off armed: click once to confirm |
| **Short tick every 0.5 s** | Just connected, finding out the PC's state |
| **Heartbeat** (two beats, pause) | The remote isn't on Wi-Fi |
| 1, 2 or 3 quick flashes | ON, SLEEP or OFF accepted |
| 2 dips | Status check OK |
| **Long-short-long** | Command rejected, failed or timed out. The serial log says why |

Some boards have a second LED on GPIO16. If yours does, it blinks while Wi-Fi
is down and flashes briefly when a command goes out.

### 7.3 Serial test keys (115200 baud)

| Key | Action |
|---|---|
| `w` | Wake (or status check if the PC is up) |
| `s` | Sleep |
| `O` | Power off. Capital O on purpose, and **no confirmation step** |
| `h` | Agent health check |
| `p` | Print status (firmware version, Wi-Fi, PC state, last command) |
| `r` | Restart the remote |
| `?` | Help |

## 8. Updating the firmware over Wi-Fi

```bash
cd firmware
export WOL_OTA_PASSWORD='<your OTA password>'
pio run -e ota -t upload          # uses wol-remote.local; or edit upload_port to the remote's IP
```

During an OTA update, the remote connects **back** to your build machine on a
random port. If the build machine runs a firewall, allow that, or flash over
USB instead.

## 9. Troubleshooting

| Symptom | Cause and fix |
|---|---|
| No `/dev/ttyUSB0`, nothing from `1a86` in `lsusb` | Charge-only cable, or a bad port or hub. Try another **data** cable or port |
| `Permission denied` on `/dev/ttyUSB0` | Add yourself to `dialout` and log in again |
| Upload stops part-way | Set `upload_speed = 115200` in `platformio.ini` |
| Upload can't connect | Hold FLASH, tap RST, release FLASH, then upload again |
| First `pio run -t upload` hangs at "Installing tool-…" | A PlatformIO download mirror stalled. Press Ctrl+C, then retry, or run `pio pkg install -g --tool "platformio/tool-mklittlefs@~1.203.0"` |
| Gibberish in the monitor | Wrong speed. Use `pio device monitor -b 115200` |
| Heartbeat LED never stops | Wrong Wi-Fi password, or a 5 GHz-only network |
| **Wake works, but sleep and off do nothing**, and the agent log shows no requests from the remote | **Firewall** on the PC is dropping port 8765. Add the ufw rule from §3 |
| `HTTP -1` or `-11` in the log | Agent unreachable: service stopped, wrong `TARGET_IP`, or firewall |
| `HTTP 401` | Token mismatch between `secrets.h` and `/etc/wol-agent.env` |
| `HTTP 403` | The remote's IP isn't in `WOL_AGENT_ALLOW_FROM` |
| `HTTP 429` | Cooldown. Wait 30 s |
| Wake times out from full shutdown, but works from sleep | BIOS: turn off ErP or Deep Sleep. Check `ethtool` shows `Wake-on: g` |
| The agent logs `cannot bind ..., retrying` | `WOL_AGENT_BIND` isn't an address the PC has. Fix it in `/etc/wol-agent.env` |
| The LED says "asleep" or "off" after I unplugged the remote | The last command is kept only through resets, not power loss. After a power loss the remote shows "off or unknown" until the PC changes state |

## 10. Uninstall

```bash
cd host-agent && sudo ./install.sh --uninstall    # keeps /etc/wol-agent.env
sudo rm /etc/wol-agent.env                        # if you're sure
sudo ufw delete allow from 192.168.1.50 to 192.168.1.10 port 8765 proto tcp
```
