#pragma once
// Tunables for wol-remote. Secrets (Wi-Fi, token, target) live in secrets.h.

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy include/secrets.example.h to include/secrets.h and fill it in."
#endif

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

#define HOSTNAME "wol-remote"

// ---- Pins: onboard parts only, nothing to solder ---------------------------
#define BUTTON_PIN 0          // FLASH button (D3 / GPIO0), active-low, has a pull-up
#define LED_PIN 2             // blue LED on the ESP-12 module (D4 / GPIO2)
#define LED_ACTIVE_LOW true
#define LED2_PIN 16           // second onboard LED on some boards (D0 / GPIO16); -1 = none
#define LED2_ACTIVE_LOW true

// ---- Button gestures (ms) ----------------------------------------------------
#define DEBOUNCE_MS 30
#define MULTI_CLICK_GAP_MS 400     // max gap between clicks of a double click
#define LONG_PRESS_MS 2000         // hold this long to arm power-off
#define VERY_LONG_PRESS_MS 10000   // hold this long to restart the remote
#define CONFIRM_WINDOW_MS 3000     // after a long press, click within this to confirm OFF

// ---- Target monitoring ---------------------------------------------------------
#define POLL_IDLE_MS 5000          // ping interval when the target is steady up/down
#define POLL_FAST_MS 1000          // ping interval while waking / going down
#define UP_THRESHOLD 2             // consecutive ping replies to call it "up"
#define DOWN_THRESHOLD 3           // consecutive misses to call it "down"
#define WAKE_TIMEOUT_MS 120000UL
#define SLEEP_TIMEOUT_MS 60000UL
#define POWEROFF_TIMEOUT_MS 180000UL

// ---- Network -------------------------------------------------------------------
#define HTTP_TIMEOUT_MS 3000
#define WOL_REPEAT 3               // magic packets per destination
#define WOL_PORT 9
#define WIFI_NO_SLEEP 1            // 1 = most responsive (USB power); 0 = save power (battery)
