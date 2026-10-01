/*
  Smart Agriculture - Device (ESP32-C6)
  Fitur:
   - Baca kelembaban tanah, level air tangki, dan baterai
   - Kirim data ke server tiap 5 detik (HTTP POST JSON) -> jadi "online" di main dashboard
   - Endpoint lokal /status (JSON) untuk dicek langsung via browser
   - Pompa otomatis menyala saat tanah kering (histeresis + batas durasi)

  Wiring (semua pin aman, bukan strapping/USB-JTAG):
   Soil moisture (capacitive, AOUT) -> GPIO0 (ADC)
   Water level sensor (analog)      -> GPIO1 (ADC)
   Baterai via pembagi tegangan     -> GPIO2 (ADC)
        Bat+ --[100k]--+--[100k]-- GND ; titik tengah ke GPIO2
   Relay pompa (IN)                 -> GPIO18
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>

// ---------- KONFIGURASI ----------
const char* WIFI_SSID = "ISI_NAMA_WIFI";
const char* WIFI_PASS = "ISI_PASSWORD_WIFI";

const char* DEVICE_ID   = "AGR-01";
const char* DEVICE_NAME = "Kebun Tomat";
const char* DEVICE_LOC  = "Blok A";

// Alamat server dashboard (ganti IP/domain server kamu). Kosongkan "" jika belum ada.
const char* SERVER_URL = "http://IP_SERVER:8000/api/devices/update";

// Harus sama dengan api_key di server/config.yaml
const char* API_KEY = "GANTI_DENGAN_KUNCI_RAHASIA";

// ---------- PIN ----------
const int PIN_SOIL  = 0;
const int PIN_WATER = 1;
const int PIN_BATT  = 2;
const int PIN_PUMP  = 18;
const bool RELAY_ACTIVE_HIGH = true;   // ubah ke false jika relay aktif LOW

// ---------- KALIBRASI ----------
// Ukur nilai mV sensor saat kering (di udara) dan saat basah (di air), lalu isi di sini.
const int SOIL_DRY_MV  = 2800;   // tanah kering / di udara
const int SOIL_WET_MV  = 1200;   // tanah basah / di air
const int WATER_EMPTY_MV = 100;  // tangki kosong
const int WATER_FULL_MV  = 1800; // tangki penuh
const float BATT_DIVIDER = 2.0;  // 100k : 100k
const float BATT_EMPTY_V = 3.3;  // Li-ion 1 sel
const float BATT_FULL_V  = 4.2;

// ---------- PENYIRAMAN OTOMATIS ----------
const int  SOIL_ON_BELOW  = 40;  // pompa ON jika kelembaban < 40%
const int  SOIL_OFF_ABOVE = 55;  // pompa OFF jika kelembaban > 55%
const int  WATER_MIN      = 10;  // pompa dilarang jika air < 10%
const unsigned long PUMP_MAX_MS  = 60UL * 1000;       // maksimal 1 menit sekali nyala
const unsigned long PUMP_REST_MS = 5UL * 60 * 1000;   // jeda minimal antar penyiraman

// ---------- STATE ----------
WebServer server(80);
float soilPct = 0, waterPct = 0, battPct = 0, battVolt = 0;
bool pumpOn = false;
unsigned long pumpStart = 0, pumpStop = 0;
unsigned long tSensor = 0, tSend = 0;

// ---------- UTIL ----------
int readMvAvg(int pin, int n = 16) {
  long sum = 0;
  for (int i = 0; i < n; i++) { sum += analogReadMilliVolts(pin); delay(2); }
  return sum / n;
}

float mapPct(int v, int lo, int hi) {
  float p = (float)(v - lo) * 100.0f / (float)(hi - lo);
  return constrain(p, 0.0f, 100.0f);
}

void setPump(bool on) {
  pumpOn = on;
  digitalWrite(PIN_PUMP, (on == RELAY_ACTIVE_HIGH) ? HIGH : LOW);
  if (on) pumpStart = millis(); else pumpStop = millis();
}

void readSensors() {
  soilPct  = mapPct(readMvAvg(PIN_SOIL),  SOIL_DRY_MV, SOIL_WET_MV);       // dry>wet otomatis terbalik
  waterPct = mapPct(readMvAvg(PIN_WATER), WATER_EMPTY_MV, WATER_FULL_MV);
  battVolt = readMvAvg(PIN_BATT) * BATT_DIVIDER / 1000.0f;
  battPct  = mapPct((int)(battVolt * 1000), (int)(BATT_EMPTY_V * 1000), (int)(BATT_FULL_V * 1000));
}

void autoWater() {
  unsigned long now = millis();
  if (pumpOn) {
    bool done = soilPct > SOIL_OFF_ABOVE || waterPct < WATER_MIN || (now - pumpStart) > PUMP_MAX_MS;
    if (done) setPump(false);
  } else {
    bool rested = (pumpStop == 0) || (now - pumpStop) > PUMP_REST_MS;
    if (soilPct < SOIL_ON_BELOW && waterPct >= WATER_MIN && rested) setPump(true);
  }
}

String buildJson() {
  String j = "{";
  j += "\"id\":\"" + String(DEVICE_ID) + "\",";
  j += "\"name\":\"" + String(DEVICE_NAME) + "\",";
  j += "\"loc\":\"" + String(DEVICE_LOC) + "\",";
  j += "\"soil\":" + String(soilPct, 1) + ",";
  j += "\"water\":" + String(waterPct, 1) + ",";
  j += "\"batt\":" + String(battPct, 1) + ",";
  j += "\"batt_v\":" + String(battVolt, 2) + ",";
  j += "\"pump\":" + String(pumpOn ? "true" : "false") + ",";
  j += "\"rssi\":" + String(WiFi.RSSI()) + ",";
  j += "\"uptime\":" + String(millis() / 1000);
  j += "}";
  return j;
}

void sendToServer() {
  if (strlen(SERVER_URL) == 0 || WiFi.status() != WL_CONNECTED) return;
  HTTPClient http;
  http.setTimeout(3000);
  http.begin(SERVER_URL);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-API-Key", API_KEY);
  int code = http.POST(buildJson());
  Serial.printf("POST server -> %d\n", code);
  http.end();
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting WiFi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(500); Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nConnected to %s\nIP address: %s\n", WIFI_SSID, WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\nWiFi gagal, akan dicoba lagi otomatis.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_PUMP, OUTPUT);
  setPump(false);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_SOIL,  ADC_11db);
  analogSetPinAttenuation(PIN_WATER, ADC_11db);
  analogSetPinAttenuation(PIN_BATT,  ADC_11db);

  connectWiFi();

  if (MDNS.begin("esp32c6-agri")) {
    Serial.println("mDNS: http://esp32c6-agri.local/status");
  }

  server.on("/status", HTTP_GET, []() {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", buildJson());
  });
  server.on("/pump", HTTP_GET, []() {          // manual: /pump?state=1 atau 0
    server.sendHeader("Access-Control-Allow-Origin", "*");
    if (server.hasArg("state")) {
      bool want = server.arg("state") == "1";
      if (want && waterPct < WATER_MIN) {
        server.send(409, "application/json", "{\"error\":\"air habis\"}");
        return;
      }
      setPump(want);
    }
    server.send(200, "application/json", buildJson());
  });
  server.begin();
  Serial.println("HTTP server started");

  readSensors();
}

void loop() {
  server.handleClient();

  if (WiFi.status() != WL_CONNECTED && millis() % 10000 < 20) WiFi.reconnect();

  unsigned long now = millis();

  if (now - tSensor >= 1000) {
    tSensor = now;
    readSensors();
    autoWater();
    Serial.printf("Soil %.0f%% | Air %.0f%% | Baterai %.0f%% (%.2fV) | Pompa %s\n",
                  soilPct, waterPct, battPct, battVolt, pumpOn ? "ON" : "OFF");
  }

  if (now - tSend >= 5000) {
    tSend = now;
    sendToServer();
  }
}
