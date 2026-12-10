/*
 * ============================================================================
 * AirGuard ESP32 WiFi + MQTT Remote Bridge (STM32F103 <-> ESP32 <-> Internet)
 * ============================================================================
 * Thu vien can cai trong Arduino IDE (Library Manager):
 *   - PubSubClient (tac gia: Nick O'Leary)
 *   (Thu vien WiFi.h da co san trong goi board ESP32)
 * ============================================================================
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>

// ===================== 1. CAU HINH WIFI & THIET BI =====================
// Copy "secrets.example.h" -> "secrets.h" de dien ten & mat khau WiFi rieng (da .gitignore)
#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #include "secrets.example.h"
#endif

#ifndef CALLMEBOT_APIKEY
  #define CALLMEBOT_APIKEY ""
#endif
#ifndef ZALO_BOT_TOKEN
  #define ZALO_BOT_TOKEN   ""
#endif
#ifndef ZALO_CHAT_ID
  #define ZALO_CHAT_ID     ""
#endif
#ifndef PUBLIC_WEB_URL
  #define PUBLIC_WEB_URL   "https://phtun206.github.io/indoor-air-quality-monitoring-system/"
#endif
#define ALERT_COOLDOWN_MS  60000UL                 // Gian cach toi thieu 60s moi tin canh bao (chong spam)

#define TEST_MODE         0                        // 0 = doc du lieu that tu STM32 | 1 = tu gia lap de test

// ===================== 2. CAU HINH CHAN UART2 & COI BAO ================
#define RXD2              16                       // Noi voi PA9  (TX1) cua STM32
#define TXD2              17                       // Noi voi PA10 (RX1) cua STM32
#define BUZZER_PIN        25                       // Chan kich Relay/Coi bao (GPIO25)
#define USE_RELAY_BUZZER  1                        // 1 = dung Module Relay 5V (jumper H) | 0 = dung Transistor
#define UART_BAUD         115200

// Nguong canh bao khop voi giao dien Web & STM32
#define TEMP_LOW_WARN     18.0f
#define TEMP_LOW_DANGER   14.0f
#define TEMP_WARN         38.0f
#define TEMP_DANGER       43.0f

#define HUM_LOW_WARN      40.0f
#define HUM_LOW_DANGER    30.0f
#define HUM_WARN          70.0f
#define HUM_DANGER        85.0f

#define CO2_WARN          800.0f
#define CO2_DANGER        1200.0f

#define GAS_WARN          300.0f
#define GAS_DANGER        700.0f

// ===================== BIEN TOAN CUC ===================================
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

String topicData = String("airguard/") + DEVICE_ID + "/data";
String topicCmd  = String("airguard/") + DEVICE_ID + "/cmd";

String uartBuffer = "";
unsigned long lastReconnectAttempt = 0;
unsigned long lastTestPublish = 0;
int testRelay = 0;

// Trang thai coi bao: 0 = An toan (tat), 1 = Canh bao (bip cham), 2 = Nguy hiem (keu lien tuc)
int alarmLevel = 0;
bool buzzerMuted = false;
bool buzzerOutState = false;
unsigned long lastBuzzerToggle = 0;
unsigned long lastDirectAlertMs = 0;

String urlEncodeStr(const String& str) {
  String out = "";
  const char* hex = "0123456789ABCDEF";
  for (size_t i = 0; i < str.length(); i++) {
    unsigned char c = (unsigned char)str[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else if (c == ' ') {
      out += "%20";
    } else {
      out += '%';
      out += hex[(c >> 4) & 0x0F];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

// Tuy chon gui canh bao truc tiep 24/7 tu ESP32 ve Messenger / Zalo Bot khi len muc Nguy hiem (Do)
void sendDirectCloudAlerts(float t, float h, float co2, float gas) {
  bool hasMess = (strlen(CALLMEBOT_APIKEY) > 0);
  bool hasZalo = (strlen(ZALO_BOT_TOKEN) > 0 && strlen(ZALO_CHAT_ID) > 0);
  if (!hasMess && !hasZalo) return;
  if (WiFi.status() != WL_CONNECTED) return;

  unsigned long now = millis();
  if (lastDirectAlertMs != 0 && (now - lastDirectAlertMs) < ALERT_COOLDOWN_MS) return;
  lastDirectAlertMs = now;

  String msg = "CANH BAO NGUY HIEM - Khong khi trong nha!\n";
  msg += "- Nhiet do: " + String(t, 1) + " C\n";
  msg += "- Do am: " + String((int)h) + " %\n";
  msg += "- CO2: " + String((int)co2) + " ppm\n";
  msg += "- Khi Gas: " + String((int)gas) + " ppm\n";
  msg += "Xem truc tiep: " + String(PUBLIC_WEB_URL);

  WiFiClientSecure secureClient;
  secureClient.setInsecure();
  HTTPClient http;
  http.setTimeout(3500);

  if (hasMess) {
    String url = String("https://api.callmebot.com/facebook/send.php?apikey=")
               + urlEncodeStr(CALLMEBOT_APIKEY) + "&text=" + urlEncodeStr(msg);
    if (http.begin(secureClient, url)) {
      int code = http.GET();
      Serial.printf("[ALERT Messenger] HTTP %d\n", code);
      http.end();
    }
  }

  if (hasZalo) {
    String zUrl = String("https://bot-api.zaloplatforms.com/bot") + ZALO_BOT_TOKEN + "/sendMessage";
    if (http.begin(secureClient, zUrl)) {
      http.addHeader("Content-Type", "application/x-www-form-urlencoded");
      String body = "chat_id=" + urlEncodeStr(ZALO_CHAT_ID) + "&text=" + urlEncodeStr(msg);
      int code = http.POST(body);
      Serial.printf("[ALERT ZaloBot] HTTP %d\n", code);
      http.end();
    }
  }
}

// Tach so thuc theo khoa trong chuoi JSON (khong can cai them thu vien ArduinoJson)
bool extractJsonFloat(const String& json, const char* key, float& outVal) {
  String pattern = String("\"") + key + "\"";
  int idx = json.indexOf(pattern);
  if (idx < 0) return false;
  int colon = json.indexOf(':', idx + pattern.length());
  if (colon < 0) return false;
  int start = colon + 1;
  while (start < (int)json.length() && (json[start] == ' ' || json[start] == '\t')) start++;
  int end = start;
  while (end < (int)json.length() && (isDigit(json[end]) || json[end] == '.' || json[end] == '-')) end++;
  if (end == start) return false;
  outVal = json.substring(start, end).toFloat();
  return true;
}

// Danh gia muc canh bao tu chuoi JSON de dieu khien coi
void updateAlarmFromJson(const String& json) {
  float v = 0;
  float lastT = 0, lastH = 0, lastCo2 = 0, lastGas = 0;
  int level = 0;

  if (extractJsonFloat(json, "temp", v)) {
    lastT = v;
    if (v >= TEMP_DANGER || v <= TEMP_LOW_DANGER) level = max(level, 2);
    else if (v >= TEMP_WARN || v < TEMP_LOW_WARN) level = max(level, 1);
  }
  if (extractJsonFloat(json, "hum", v)) {
    lastH = v;
    if (v >= HUM_DANGER || v <= HUM_LOW_DANGER) level = max(level, 2);
    else if (v >= HUM_WARN || v < HUM_LOW_WARN) level = max(level, 1);
  }
  if (extractJsonFloat(json, "co2", v)) {
    lastCo2 = v;
    if (v >= CO2_DANGER) level = max(level, 2);
    else if (v >= CO2_WARN) level = max(level, 1);
  }
  if (extractJsonFloat(json, "gas", v)) {
    lastGas = v;
    if (v >= GAS_DANGER) level = max(level, 2);
    else if (v >= GAS_WARN) level = max(level, 1);
  }

  alarmLevel = level;
  if (alarmLevel == 0 || buzzerMuted) {
    buzzerOutState = false;
    digitalWrite(BUZZER_PIN, LOW);
  } else if (alarmLevel == 2) {
    // Dong coi ngay truoc khi goi HTTPS canh bao de khong tre 1ms nao
    if (!buzzerMuted) {
      buzzerOutState = true;
      digitalWrite(BUZZER_PIN, HIGH);
    }
    sendDirectCloudAlerts(lastT, lastH, lastCo2, lastGas);
  }
}

// Dieu khien coi keu theo nhip (khong dung delay, khong lam treo WiFi/MQTT)
void handleBuzzer() {
  if (alarmLevel == 0 || buzzerMuted) {
    if (buzzerOutState) {
      buzzerOutState = false;
      digitalWrite(BUZZER_PIN, LOW);
    }
    return;
  }

#if USE_RELAY_BUZZER
  // Dung Relay co: Nguy hiem -> giu dong lien tuc (ben tiep diem); Canh bao -> dong cham 0.5s / nghi 2.5s
  if (alarmLevel == 2) {
    if (!buzzerOutState) {
      buzzerOutState = true;
      digitalWrite(BUZZER_PIN, HIGH);
    }
    return;
  }
  unsigned long now = millis();
  unsigned long waitMs = buzzerOutState ? 500 : 2500;
#else
  // Dung Transistor: Nguy hiem -> bip nhanh; Canh bao -> bip cham
  unsigned long now = millis();
  unsigned long waitMs = buzzerOutState ? 150 : ((alarmLevel == 2) ? 150 : 1200);
#endif

  if (now - lastBuzzerToggle >= waitMs) {
    lastBuzzerToggle = now;
    buzzerOutState = !buzzerOutState;
    digitalWrite(BUZZER_PIN, buzzerOutState ? HIGH : LOW);
  }
}

// Nhan lenh dieu khien tu Web qua Internet -> gui xuong STM32
void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String cmd = "";
  cmd.reserve(length + 1);
  for (unsigned int i = 0; i < length; i++) {
    cmd += (char)payload[i];
  }
  cmd.trim();
  if (cmd.length() == 0) return;

  Serial.printf("[MQTT RX] %s -> %s\n", topic, cmd.c_str());

  // Chuyen lenh xuong STM32 qua UART2
  Serial2.println(cmd);

  // Ho tro tat/mo coi bao tu xa qua lenh CMD:BUZZER:0 / CMD:BUZZER:1
  if (cmd.indexOf("CMD:BUZZER:0") >= 0) {
    buzzerMuted = true;
    buzzerOutState = false;
    digitalWrite(BUZZER_PIN, LOW);
  } else if (cmd.indexOf("CMD:BUZZER:1") >= 0) {
    buzzerMuted = false;
  }

  // Cap nhat trang thai gia lap neu dang chay TEST_MODE
  if (cmd.indexOf("CMD:RELAY:1") >= 0) testRelay = 1;
  else if (cmd.indexOf("CMD:RELAY:0") >= 0) testRelay = 0;
}

bool wifiWasConnected = false;

void connectWiFi(bool waitInitial) {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.printf("[WiFi] Dang ket noi toi '%s'...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  if (!waitInitial) return; // Trong loop(): ket noi nen khong block UART2/Coi

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 8000) {
    handleBuzzer();
    delay(100);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    wifiWasConnected = true;
    Serial.printf("\n[WiFi] Da ket noi! IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\n[WiFi] Chua ket noi duoc, se thu lai ngam (van nhan STM32 & bao coi)...");
  }
}

bool reconnectMqtt() {
  if (WiFi.status() != WL_CONNECTED) return false;

  String clientId = String("airguard_esp32_") + DEVICE_ID + "_" + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.printf("[MQTT] Dang ket noi %s:%d (Client: %s)...\n", MQTT_BROKER, MQTT_PORT, clientId.c_str());

  bool ok;
  if (strlen(MQTT_USER) > 0) {
    ok = mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS);
  } else {
    ok = mqtt.connect(clientId.c_str());
  }

  if (ok) {
    Serial.println("[MQTT] Da ket noi thanh cong!");
    mqtt.subscribe(topicCmd.c_str());
    Serial.printf("[MQTT] Topic gui du lieu : %s\n", topicData.c_str());
    Serial.printf("[MQTT] Topic nhan lenh   : %s\n", topicCmd.c_str());
  } else {
    Serial.printf("[MQTT] That bai (rc=%d), thu lai sau 3 giay.\n", mqtt.state());
  }
  return ok;
}

void publishPayload(const String& jsonLine) {
  if (!mqtt.connected()) return;
  // retained = true: Web vua mo len la nhan ngay gia tri moi nhat + tiep tuc cap nhat thoi gian thuc
  bool sent = mqtt.publish(topicData.c_str(), jsonLine.c_str(), true);
  Serial.printf("[MQTT TX %s] %s\n", sent ? "OK" : "ERR", jsonLine.c_str());
}

void setup() {
  Serial.begin(UART_BAUD);
  Serial.setTimeout(50);
  Serial2.begin(UART_BAUD, SERIAL_8N1, RXD2, TXD2);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  delay(200);

  // Bip ngan 1 lan bao khoi dong (150ms de Relay co dong/nha dut khoat)
  digitalWrite(BUZZER_PIN, HIGH);
  delay(150);
  digitalWrite(BUZZER_PIN, LOW);

  Serial.println("\n=== AirGuard ESP32 WiFi + MQTT + Buzzer ===");
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setBufferSize(512);
  mqtt.setCallback(onMqttMessage);

  connectWiFi(true);
  reconnectMqtt();
}

void loop() {
  // Giu ket noi WiFi & MQTT on dinh (100% khong block UART2 / Coi bao)
  if (WiFi.status() != WL_CONNECTED) {
    wifiWasConnected = false;
    if (millis() - lastReconnectAttempt > 10000) {
      lastReconnectAttempt = millis();
      connectWiFi(false);
    }
  } else {
    if (!wifiWasConnected) {
      wifiWasConnected = true;
      Serial.printf("[WiFi] Da ket noi lai! IP: %s\n", WiFi.localIP().toString().c_str());
    }
    if (!mqtt.connected()) {
      if (millis() - lastReconnectAttempt > 3000) {
        lastReconnectAttempt = millis();
        reconnectMqtt();
      }
    } else {
      mqtt.loop();
    }
  }

  // Xu ly coi bao dong theo muc canh bao
  handleBuzzer();

#if TEST_MODE
  if (millis() - lastTestPublish >= 1500) {
    lastTestPublish = millis();
    float temp = 26.5 + (random(-15, 55) / 10.0);
    float hum  = 56.0 + (random(-30, 80) / 10.0);
    int co2    = 480 + random(0, 420);
    int gas    = 95  + random(0, 220);

    char buf[128];
    snprintf(buf, sizeof(buf),
             "{\"temp\":%.1f,\"hum\":%.1f,\"co2\":%d,\"gas\":%d,\"relay\":%d}",
             temp, hum, co2, gas, testRelay);
    String payload = String(buf);
    updateAlarmFromJson(payload);
    if (mqtt.connected()) {
      publishPayload(payload);
    } else {
      Serial.println(payload);
    }
  }
#else
  while (Serial2.available()) {
    char c = (char)Serial2.read();
    if (c == '\n') {
      uartBuffer.trim();
      if (uartBuffer.length() > 0) {
        updateAlarmFromJson(uartBuffer);
        publishPayload(uartBuffer);
        Serial.println(uartBuffer);
      }
      uartBuffer = "";
    } else if (c != '\r') {
      if (uartBuffer.length() < 256) uartBuffer += c;
    }
  }

  if (Serial.available()) {
    String usbCmd = Serial.readStringUntil('\n');
    usbCmd.trim();
    if (usbCmd.length() > 0) {
      if (usbCmd.indexOf("CMD:BUZZER:0") >= 0) {
        buzzerMuted = true;
        buzzerOutState = false;
        digitalWrite(BUZZER_PIN, LOW);
      } else if (usbCmd.indexOf("CMD:BUZZER:1") >= 0) {
        buzzerMuted = false;
      }
      Serial2.println(usbCmd);
    }
  }
#endif
}