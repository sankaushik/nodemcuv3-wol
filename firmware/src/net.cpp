#include "net.h"
#include <ESP8266HTTPClient.h>
#include <ESP8266Ping.h>
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include "config.h"

namespace {
const uint8_t kTargetMac[6] = TARGET_MAC;
}

IPAddress targetIp() { return IPAddress(TARGET_IP); }

bool sendWakeOnLan() {
  uint8_t packet[102];
  memset(packet, 0xFF, 6);
  for (int i = 0; i < 16; i++) memcpy(packet + 6 + i * 6, kTargetMac, 6);

  const uint32_t local = WiFi.localIP();
  const uint32_t mask = WiFi.subnetMask();
  const IPAddress destinations[] = {IPAddress(local | ~mask), IPAddress(255, 255, 255, 255)};

  WiFiUDP udp;
  bool anySent = false;
  for (int r = 0; r < WOL_REPEAT; r++) {
    for (const IPAddress &dst : destinations) {
      if (udp.beginPacket(dst, WOL_PORT)) {
        udp.write(packet, sizeof(packet));
        anySent |= udp.endPacket() == 1;
      }
    }
    delay(100);
  }
  return anySent;
}

int agentRequest(bool post, const char *path, String *body) {
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  if (!http.begin(client, targetIp().toString(), AGENT_PORT, path)) return HTTPC_ERROR_CONNECTION_FAILED;
  http.addHeader("Authorization", "Bearer " AGENT_TOKEN);
  int code = post ? http.POST("") : http.GET();
  if (body && code > 0) *body = http.getString();
  http.end();
  return code;
}

bool pingTarget() { return Ping.ping(targetIp(), 1); }
