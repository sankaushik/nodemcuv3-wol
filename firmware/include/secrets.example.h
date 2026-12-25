#pragma once
// Copy this file to secrets.h (git-ignored) and fill in your own values:
//   cp include/secrets.example.h include/secrets.h

// ---- Wi-Fi (2.4 GHz only: the ESP8266 cannot join 5 GHz networks) ------------
#define WIFI_SSID "your-ssid"
#define WIFI_PASSWORD "your-wifi-password"

// ---- Optional fixed IP for the remote ------------------------------------------
// Leave commented out to use DHCP (then reserve an address for it in your router).
// If you use it, pick an address OUTSIDE your router's DHCP pool.
// #define ESP_STATIC_IP 192, 168, 1, 50
// #define ESP_GATEWAY   192, 168, 1, 1
// #define ESP_SUBNET    255, 255, 255, 0
// #define ESP_DNS       192, 168, 1, 1

// ---- The machine to control ----------------------------------------------------
// MAC and IP of its WIRED network interface (Wake-on-LAN needs the wired NIC).
// Find them on the target with:  ip -br link   and   ip -br addr
#define TARGET_NAME "my-pc"
#define TARGET_MAC { 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF }
#define TARGET_IP 192, 168, 1, 10

// ---- wol-agent on the target ---------------------------------------------------
// The token is printed by host-agent/install.sh (it is also in /etc/wol-agent.env).
#define AGENT_PORT 8765
#define AGENT_TOKEN "paste-the-token-from-install.sh-here"

// ---- Over-the-air updates (pio run -e ota -t upload) ---------------------------
#define OTA_PASSWORD "choose-an-ota-password"
