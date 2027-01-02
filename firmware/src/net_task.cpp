#include "net_task.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <AsyncTCP.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_wifi.h>

#include <atomic>
#include <bitset>

#include "board.h"
#include "i2c_task.h"
#include "motion_task.h"
#include "protocol.h"
#include "storage.h"

namespace {

constexpr uint32_t kTelemetryPeriodMs = 66;
constexpr uint32_t kSlowEvery = 15;  // Diagnose etwa einmal je Sekunde
constexpr size_t kMaxTextBytes = 1400;
constexpr uint32_t kStaleClientMs = 4000;

struct TextMessage {
  uint32_t client;
  char text[kMaxTextBytes + 1];
};

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
DNSServer dns;
std::bitset<256> portalDone;  // letzte Stelle der IP: hat im Anmeldefenster WEITER getippt. Nur im Task des Webservers
QueueHandle_t messages = nullptr;
net_task::Info currentInfo{};
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
net::ControlOwner owner;  // geschützt durch lock
uint32_t fullSinceMs[net::kMaxClients] = {};
brain::Style wantedStyle;  // nur im Netz-Task. Gespeichert wird erst, wenn niemand mehr am Regler zieht
uint32_t styleChangedMs = 0;
bool styleDirty = false;
constexpr uint32_t kSaveStyleAfterMs = 3000;

template <typename F>
auto locked(F f) {
  portENTER_CRITICAL(&lock);
  auto result = f();
  portEXIT_CRITICAL(&lock);
  return result;
}

// Läuft im Netz-Task der Bibliothek: nichts Blockierendes hier.
void onSocket(AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t length) {
  if (type == WS_EVT_CONNECT) {
    client->setCloseClientOnQueueFull(false);
    locked([&] { owner.connected(client->id()); return 0; });
    return;
  }
  if (type == WS_EVT_DISCONNECT) {
    const bool wasDriving = locked([&] {
      const bool driving = owner.mayControl(client->id());
      owner.disconnected(client->id());
      return driving;
    });
    if (wasDriving) {
      i2c_task::chooseExpression(-1);
      if (motion_task::snapshot().state != brain::State::Rest) i2c_task::flashExpression(eyes::Expression::Searching, 3000);
    }
    return;
  }
  if (type != WS_EVT_DATA) return;
  const auto* frame = static_cast<AwsFrameInfo*>(arg);
  if (!frame->final || frame->index != 0 || frame->len != length) return;  // zerteilte Nachrichten brauchen wir nicht

  if (frame->opcode == WS_BINARY) {
    if (length > 0 && length <= net::kMaxPingBytes && data[0] == net::kPacketPing) {
      client->binary(data, length);
      return;
    }
    brain::Drive drive;
    if (net::parseDrive(data, length, drive) && locked([&] { return owner.mayControl(client->id()); }))
      motion_task::setDrive(drive);
    return;
  }
  // NOT-HALT darf jeder, sofort und ohne Umweg.
  if (length == 4 && memcmp(data, "stop", 4) == 0) {
    motion_task::estop();
    return;
  }
  if (length > kMaxTextBytes) return;
  static TextMessage message;  // nur dieser eine Task schreibt hierher
  message.client = client->id();
  memcpy(message.text, data, length);
  message.text[length] = 0;
  xQueueSend(messages, &message, 0);
}

void note(uint32_t client, const char* text, bool error) {
  JsonDocument doc;
  doc["t"] = "note";
  doc["text"] = text;
  doc["error"] = error;
  char out[200];
  serializeJson(doc, out, sizeof(out));
  ws.text(client, out);
}

void sendCalibration(uint32_t client) {
  const std::string json = "{\"t\":\"cal\",\"cal\":" + motion_task::snapshot().calibration.toJson() + "}";
  ws.text(client, json.c_str(), json.size());
}

void calibrationMessage(uint32_t client, JsonDocument& doc) {
  using motion_task::CommandType;
  const char* op = doc["op"] | "";
  motion_task::Command command;
  if (!strcmp(op, "get")) return sendCalibration(client);
  if (!strcmp(op, "start")) command.type = CommandType::BeginCalibration;
  else if (!strcmp(op, "mid")) command.type = CommandType::AllToMount;
  else if (!strcmp(op, "auto")) command.type = CommandType::AutoLift;
  else if (!strcmp(op, "move")) {
    command.type = CommandType::MoveJoint;
    command.joint = doc["j"] | -1;
    command.value = doc["v"] | NAN;
  } else if (!strcmp(op, "save")) {
    const auto calibration = motion_task::snapshot().calibration;
    const bool ok = calibration.problem().empty() && storage::saveCalibration(calibration);
    return note(client, ok ? "Kalibrierung gespeichert" : "Speichern fehlgeschlagen", !ok);
  } else {
    command.type = CommandType::SetCalibration;
    command.calibration = motion_task::snapshot().calibration;
    std::string error;
    bool ok = false;
    if (!strcmp(op, "set")) ok = servo::editCalibration(command.calibration, doc["j"] | -1, doc["k"] | "", doc["v"] | 0.0f, error);
    else if (!strcmp(op, "import")) ok = servo::Calibration::fromJson(doc["cal"] | "", command.calibration, error);
    if (!ok) return note(client, error.empty() ? "Unbekannter Befehl" : error.c_str(), true);
    motion_task::send(command);
    vTaskDelay(pdMS_TO_TICKS(50));  // der Bewegungs-Task übernimmt im nächsten Takt
    return sendCalibration(client);
  }
  motion_task::send(command);
}

void handle(const TextMessage& message) {
  using motion_task::CommandType;
  JsonDocument doc;
  if (deserializeJson(doc, message.text)) return;
  const char* name = doc["c"] | "";

  if (!strcmp(name, "take")) {
    const uint32_t ask = locked([&] { return owner.request(message.client); });
    if (ask) {
      char out[48];
      snprintf(out, sizeof(out), "{\"t\":\"ask\",\"id\":%lu}", static_cast<unsigned long>(message.client));
      ws.text(ask, out);
      note(message.client, "Anfrage gesendet", false);
    }
    return;
  }
  if (!locked([&] { return owner.mayControl(message.client); })) return note(message.client, "Ein anderes Handy steuert", true);

  if (!strcmp(name, "give")) {
    const uint32_t to = doc["id"] | 0u;
    locked([&] { return owner.grant(message.client, to); });
    return;
  }
  if (!strcmp(name, "cal")) return calibrationMessage(message.client, doc);

  if (!strcmp(name, "look")) return i2c_task::look(doc["x"] | 0.0f, doc["y"] | 0.0f);
  if (!strcmp(name, "eyes")) return i2c_task::chooseExpression(eyes::expressionIndex(doc["e"] | ""));

  motion_task::Command command;
  if (!strcmp(name, "gesture")) {
    command.type = CommandType::PlayGesture;
    command.gesture = brain::gestureIndex(doc["id"] | "");
    if (command.gesture < 0) return note(message.client, "Unbekannte Geste", true);
    const auto m = motion_task::snapshot();
    if (m.state != brain::State::Active) return note(message.client, "Erst einschalten", true);
    if (m.gesture >= 0) return;
  } else if (!strcmp(name, "on")) command.type = CommandType::PowerOn;
  else if (!strcmp(name, "dry")) command.type = CommandType::DryRun;
  else if (!strcmp(name, "off")) command.type = CommandType::PowerOff;
  else if (!strcmp(name, "reset")) command.type = CommandType::ClearEstop;
  else if (!strcmp(name, "style")) {  // nur die mitgeschickten Werte ändern sich
    command.type = CommandType::SetStyle;
    command.style = wantedStyle;
    if (doc["gait"].is<const char*>()) command.style.gait = motion::gaitIndex(doc["gait"]);
    if (doc["mood"].is<const char*>()) command.style.mood = motion::moodIndex(doc["mood"]);
    if (command.style.gait < 0 || command.style.mood < 0) return note(message.client, "Unbekannte Auswahl", true);
    command.style.amount = doc["amount"] | command.style.amount;
    command.style.speed = doc["speed"] | command.style.speed;
    wantedStyle = brain::checked(command.style);
    styleChangedMs = millis();
    styleDirty = true;
  } else if (!strcmp(name, "level")) {
    const auto s = i2c_task::snapshot();
    if (!s.imuFound) return note(message.client, "Kein Lagesensor", true);
    command.type = CommandType::SetLevel;
    command.up = s.up;
    storage::saveLevel(s.up);
    note(message.client, "Nulllage gespeichert", false);
  } else {
    return note(message.client, "Unbekannter Befehl", true);
  }
  motion_task::send(command);
}

constexpr const char* kLegLabels[] = {"Vorn links: ", "Vorn rechts: ", "Hinten links: ", "Hinten rechts: "};

void sendTelemetry(bool slow) {
  const auto m = motion_task::snapshot();
  const auto s = i2c_task::snapshot();
  const auto attitude = sense::bodyAttitude(s.up, m.level);
  wifi_sta_list_t stations{};
  if (slow) esp_wifi_ap_get_sta_list(&stations);

  char out[840];
  int n = snprintf(out, sizeof(out),
                   "{\"t\":\"s\",\"st\":%d,\"m\":%d,\"dry\":%d,\"cal\":%d,\"imu\":%d,\"r\":%.1f,\"p\":%.1f,\"a\":[",
                   static_cast<int>(m.state), static_cast<int>(m.mode), m.dryRun, m.calibration.complete(), s.imuFound,
                   attitude.rollDeg, attitude.pitchDeg);
  for (int i = 0; i < servo::kJointCount; ++i)
    n += snprintf(out + n, sizeof(out) - n, "%s%.1f", i ? "," : "", servo::jointAngle(m.pose, i));
  n += snprintf(out + n, sizeof(out) - n, "],\"g\":%d,\"gt\":%d,\"gait\":%d,\"mood\":%d,\"amt\":%.2f,\"spd\":%.2f", m.gesture,
                static_cast<int>(m.gestureTimeS * 1000), m.style.gait, m.style.mood, m.style.amount, m.style.speed);
  n += snprintf(out + n, sizeof(out) - n, ",\"al\":%d,\"alt\":\"%s%s\"", static_cast<int>(m.autoLift),
                m.autoLiftLeg < 0 ? "" : kLegLabels[m.autoLiftLeg], m.autoLiftMessage);
  const bool active = m.state == brain::State::Active;
  n += snprintf(out + n, sizeof(out) - n, ",\"mv\":[%.2f,%.2f]", active ? m.drive.forward : 0, active ? m.drive.turnLeft : 0);
  if (slow) {
    const int rssi = stations.num > 0 ? stations.sta[0].rssi : 0;
    n += snprintf(out + n, sizeof(out) - n,
                  ",\"rssi\":%d,\"up\":%lu,\"heap\":%u,\"psram\":%u,\"tick\":%lu,\"jit\":%lu,\"err\":%lu,\"oled\":%d,"
                  "\"cl\":%d",
                  rssi, static_cast<unsigned long>(millis() / 1000), static_cast<unsigned>(ESP.getFreeHeap() >> 10),
                  static_cast<unsigned>(ESP.getFreePsram() >> 10), static_cast<unsigned long>(m.worstStepUs),
                  static_cast<unsigned long>(m.worstJitterUs), static_cast<unsigned long>(s.imuErrors + s.oledErrors),
                  s.oledFound, locked([] { return owner.count(); }));
  }
  const auto clients = locked([] { return owner.clients(); });
  const uint32_t controller = locked([] { return owner.owner(); });
  for (int i = 0; i < net::kMaxClients; ++i) {
    const uint32_t id = clients[i];
    if (!id) {
      fullSinceMs[i] = 0;
      continue;
    }
    // Ein eingeschlafenes Handy darf die anderen nicht aufhalten.
    if (!ws.availableForWrite(id)) {
      if (!fullSinceMs[i]) fullSinceMs[i] = millis();
      else if (millis() - fullSinceMs[i] > kStaleClientMs) ws.close(id);
      continue;
    }
    fullSinceMs[i] = 0;
    snprintf(out + n, sizeof(out) - n, ",\"me\":%d}", id == controller ? 1 : controller ? 0 : 2);  // 2: Steuerung frei
    ws.text(id, out);
  }
}

// Der ruhigste der drei überlappungsfreien Kanäle.
int quietChannel() {
  constexpr int kChannels[] = {1, 6, 11};
  float load[3] = {};
  const int found = WiFi.scanNetworks(false, true);
  for (int i = 0; i < found; ++i)
    for (int k = 0; k < 3; ++k)
      if (abs(WiFi.channel(i) - kChannels[k]) < 5) load[k] += powf(10, (WiFi.RSSI(i) + 100) / 20.0f);
  WiFi.scanDelete();
  int best = 0;
  for (int k = 1; k < 3; ++k)
    if (load[k] < load[best]) best = k;
  return kChannels[best];
}

bool startAccessPoint() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  const int channel = quietChannel();
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  const String password = storage::wifiPassword();
  net_task::Info next{};
  snprintf(next.ssid, sizeof(next.ssid), "BOB-%02X%02X", mac[4], mac[5]);
  strlcpy(next.password, password.c_str(), sizeof(next.password));
  WiFi.mode(WIFI_AP);
  next.running = WiFi.softAP(next.ssid, next.password, channel, 0, net::kMaxClients);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  snprintf(next.address, sizeof(next.address), "http://%s", WiFi.softAPIP().toString().c_str());
  locked([&] { currentInfo = next; return 0; });
  Serial.printf("WLAN %s %s auf Kanal %d, Seite %s\n", next.ssid, next.running ? "bereit" : "FEHLER", channel, next.address);
  return next.running;
}

// Womit die Systeme prüfen, ob das WLAN Internet hat. Die richtige Antwort schließt das Anmeldefenster.
struct Probe {
  const char* path;
  int status;
  const char* type;
  const char* body;
};
constexpr char kAppleSuccess[] = "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>";
constexpr Probe kProbes[] = {
    {"/generate_204", 204, "", ""},  // Android
    {"/gen_204", 204, "", ""},
    {"/hotspot-detect.html", 200, "text/html", kAppleSuccess},  // iPhone, iPad, Mac
    {"/library/test/success.html", 200, "text/html", kAppleSuccess},
    {"/connecttest.txt", 200, "text/plain", "Microsoft Connect Test"},  // Windows
    {"/ncsi.txt", 200, "text/plain", "Microsoft NCSI"},
    {"/success.txt", 200, "text/plain", "success\n"},  // Firefox
};

uint8_t hostNumber(AsyncWebServerRequest* request) { return request->client()->remoteIP()[3]; }

void redirectTo(AsyncWebServerRequest* request, const char* path) {
  request->redirect(String(net_task::info().address) + path);
}

// Captive Portal: Bis WEITER getippt ist, führt jede unbekannte Adresse zur kurzen Anmeldeseite.
void onUnknownAddress(AsyncWebServerRequest* request) {
  if (!portalDone[hostNumber(request)]) return redirectTo(request, "/portal.html");
  for (const auto& probe : kProbes)
    if (request->url() == probe.path) return request->send(probe.status, probe.type, probe.body);
  redirectTo(request, "/");
}

void startServer() {
  ws.onEvent(onSocket);
  server.addHandler(&ws);
  server.on("/portal/done", HTTP_GET, [](AsyncWebServerRequest* request) {
    portalDone.set(hostNumber(request));
    redirectTo(request, "/portal.html?done");
  });
  server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html").setCacheControl("no-cache");
  server.onNotFound(onUnknownAddress);
  server.begin();
}

void run(void*) {
  if (!LittleFS.begin(false)) Serial.println("Webseite fehlt, bitte uploadfs ausfuehren");
  if (startAccessPoint()) {
    dns.setErrorReplyCode(DNSReplyCode::NoError);
    dns.start(53, "*", WiFi.softAPIP());
    if (MDNS.begin("bob")) MDNS.addService("http", "tcp", 80);
    startServer();
  }
  static TextMessage message;
  wantedStyle = storage::loadStyle();
  uint32_t lastMs = 0, count = 0;
  for (;;) {
    if (styleDirty && millis() - styleChangedMs > kSaveStyleAfterMs) {
      styleDirty = false;
      storage::saveStyle(wantedStyle);
    }
    if (xQueueReceive(messages, &message, pdMS_TO_TICKS(5))) handle(message);
    if (millis() - lastMs >= kTelemetryPeriodMs) {
      lastMs = millis();
      const int clients = locked([] { return currentInfo.clients = owner.count(); });
      if (clients) sendTelemetry(++count % kSlowEvery == 0);
      ws.cleanupClients(net::kMaxClients);
    }
  }
}

}  // namespace

namespace net_task {

void begin() {
  messages = xQueueCreate(4, sizeof(TextMessage));
  xTaskCreatePinnedToCore(run, "net", 8192, nullptr, 2, nullptr, 0);
}

Info info() {
  return locked([] { return currentInfo; });
}

// Ein Handy im Kleinen: verbinden, Ping, Kalibrierung abfragen und zwei Sekunden Telemetrie mitlesen.
static void socketTest() {
  WiFiClient client;
  if (!client.connect(IPAddress(127, 0, 0, 1), 80, 1000)) return Serial.println("/ws keine Verbindung"), void();
  client.setNoDelay(true);
  client.print("GET /ws HTTP/1.1\r\nHost: bob\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
  client.setTimeout(1000);
  while (client.connected()) {
    if (client.readStringUntil('\n').length() <= 1) break;  // Ende der Kopfzeilen
  }
  // Maske 0 ist erlaubt, damit bleiben die Daten lesbar.
  const auto sendFrame = [&](uint8_t opcode, const char* data, uint8_t length) {
    uint8_t frame[6 + 64] = {static_cast<uint8_t>(0x80 | opcode), static_cast<uint8_t>(0x80 | length)};
    memcpy(frame + 6, data, length);
    client.write(frame, 6 + length);
  };
  static const char kGetCalibration[] = "{\"c\":\"cal\",\"op\":\"get\"}";
  sendFrame(1, kGetCalibration, sizeof(kGetCalibration) - 1);
  int telemetry = 0, calibration = 0, pings = 0;
  uint32_t pingSentUs = 0, worstPingUs = 0, lastPingMs = 0;
  static char text[1500];
  static char lastStatus[700];
  const uint32_t startMs = millis();
  while (millis() - startMs < 2000 && client.connected()) {
    if (millis() - lastPingMs >= 100) {
      lastPingMs = millis();
      pingSentUs = micros();
      sendFrame(2, "\x02" "1234", 5);
    }
    if (client.available() < 2) {
      vTaskDelay(1);
      continue;
    }
    uint8_t head[4];
    client.readBytes(head, 2);
    size_t length = head[1] & 0x7f;
    if (length == 126) {
      client.readBytes(head + 2, 2);
      length = head[2] << 8 | head[3];
    }
    if (length >= sizeof(text)) break;
    client.readBytes(text, length);
    text[length] = 0;
    if ((head[0] & 0x0f) == 2) {
      ++pings;
      worstPingUs = max(worstPingUs, static_cast<uint32_t>(micros() - pingSentUs));
    } else if (!strncmp(text, "{\"t\":\"cal\"", 10)) {
      ++calibration;
    } else {
      ++telemetry;
      if (strstr(text, "\"heap\"")) strlcpy(lastStatus, text, sizeof(lastStatus));
    }
  }
  Serial.printf("/ws            %d Telemetrie in 2 s, Kalibrierung %s, %d Pings, laengster %lu us\n%s\n", telemetry,
                calibration ? "ok" : "FEHLT", pings, static_cast<unsigned long>(worstPingUs), lastStatus);
}

void selfTest() {
  for (const char* path : {"/", "/bob_hud.glb", "/portal.html", "/generate_204", "/portal/done", "/generate_204", "/hotspot-detect.html"}) {
    WiFiClient client;
    const uint32_t connectMs = millis();
    // Zuerst die eigene Adresse, dann die interne Schleife: so zeigt sich, ob der Server oder nur der Weg fehlt.
    if (!client.connect(WiFi.softAPIP(), 80, 1000) && !client.connect(IPAddress(127, 0, 0, 1), 80, 1000)) {
      Serial.printf("%-14s keine Verbindung nach %lu ms, Fehler %d, Server %s\n", path,
                    static_cast<unsigned long>(millis() - connectMs), errno, server.state() == LISTEN ? "lauscht" : "steht");
      continue;
    }
    Serial.printf("(%s) ", client.remoteIP().toString().c_str());
    client.printf("GET %s HTTP/1.1\r\nHost: bob\r\nAccept-Encoding: gzip\r\nConnection: close\r\n\r\n", path);
    const uint32_t startMs = millis();
    String status = client.readStringUntil('\n');
    status.trim();
    size_t bytes = 0;
    uint8_t buffer[512];
    while ((client.connected() || client.available()) && millis() - startMs < 5000) {
      const int got = client.read(buffer, sizeof(buffer));
      if (got > 0) bytes += got;
      else vTaskDelay(1);
    }
    Serial.printf("%-14s %s, %u Byte in %lu ms\n", path, status.c_str(), static_cast<unsigned>(bytes),
                  static_cast<unsigned long>(millis() - startMs));
  }
  socketTest();
}

}  // namespace net_task
