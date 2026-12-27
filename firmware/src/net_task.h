// Eigenes WLAN, Captive Portal, Webseite und WebSocket. Läuft auf Kern 0.
#pragma once
#include <cstddef>
#include <cstdint>

namespace net_task {

struct Info {
  char ssid[16];
  char password[16];
  char address[24];
  bool running;
  int clients;
};

void begin();
Info info();
void selfTest();  // ruft die eigene Seite ab und meldet das Ergebnis über USB

}  // namespace net_task
