#pragma once
#include <Arduino.h>
#include <IPAddress.h>

IPAddress targetIp();
// Sends WOL_REPEAT magic packets to the subnet broadcast and to 255.255.255.255.
bool sendWakeOnLan();
// HTTP request to wol-agent. Returns the HTTP status, or a negative HTTPClient error.
int agentRequest(bool post, const char *path, String *body = nullptr);
// One ICMP echo to the target (blocks up to about 1 s when it does not answer).
bool pingTarget();
