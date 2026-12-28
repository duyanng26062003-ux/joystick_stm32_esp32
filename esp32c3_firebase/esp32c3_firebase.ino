/*
 * ESP32-C3 Mini: nhận Roll/Pitch/Yaw/Throttle từ STM32F103 qua UART và đẩy lên Firebase.
 * STM32 PB6 (TX) -> ESP32 GPIO20 (RX)
 * STM32 PB7 (RX) -> ESP32 GPIO21 (TX)
 * GND chung
 */
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// WiFi/Firebase credentials are kept in secrets.h (gitignored).
// Copy secrets.example.h -> secrets.h and fill in your values.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

static const int STM32_RX_PIN = 20; // nhận từ PB6
static const int STM32_TX_PIN = 21; // gửi tới PB7
static const uint32_t STM32_BAUD = 115200;

HardwareSerial STM32Serial(1);
WiFiClientSecure secureClient;

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  // ESP32-C3 chỉ hỗ trợ 2.4GHz (b/g/n), không có 5GHz
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Dang ket noi WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
    if (millis() - start > 20000) {
      Serial.println("\nWiFi timeout, thu lai...");
      WiFi.disconnect(true);
      delay(500);
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      start = millis();
    }
  }
  Serial.println();
  Serial.print("WiFi OK, IP: ");
  Serial.println(WiFi.localIP());
}

String firebaseUrl(const char *path) {
  String url = String(FIREBASE_DATABASE_URL);
  url += path;
  url += ".json";
  String auth = String(FIREBASE_AUTH);
  if (auth.length() > 0) { url += "?auth="; url += auth; }
  return url;
}

bool firebasePutJson(const char *path, const String &json) {
  if (WiFi.status() != WL_CONNECTED) return false;
  HTTPClient https;
  secureClient.setInsecure();
  String url = firebaseUrl(path);
  if (!https.begin(secureClient, url)) {
    Serial.println("HTTPS begin fail");
    return false;
  }
  https.addHeader("Content-Type", "application/json");
  int code = https.PUT(json);
  String resp = https.getString();
  https.end();
  Serial.printf("Firebase PUT %d\n", code);
  if (code < 200 || code >= 300) {
    Serial.println(resp);
    return false;
  }
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP32-C3 Joystick -> Firebase (REST) ===");
  STM32Serial.begin(STM32_BAUD, SERIAL_8N1, STM32_RX_PIN, STM32_TX_PIN);
  Serial.println("UART STM32: RX=GPIO20 TX=GPIO21 @115200");
  connectWiFi();
  // ghi trạng thái online lên Firebase
  firebasePutJson("/joystick/status", "{\"state\":\"online\",\"online\":true,\"last_seen\":{\".sv\":\"timestamp\"},\"source\":\"esp32c3\"}");
}

void handleLine(const String &line) {
  int roll = 0, pitch = 0, yaw = 0, throttle = 0, sw1 = 1, sw2 = 1;
  int n = sscanf(line.c_str(), "%d,%d,%d,%d,%d,%d", &roll, &pitch, &yaw, &throttle, &sw1, &sw2);
  if (n != 6) {
    Serial.print("Parse loi: ");
    Serial.println(line);
    return;
  }
  Serial.printf("Roll=%d Pitch=%d Yaw=%d Throttle=%d SW1=%d SW2=%d\n",
                roll, pitch, yaw, throttle, sw1, sw2);

  String json = "{";
  json += "\"roll\":" + String(roll);
  json += ",\"pitch\":" + String(pitch);
  json += ",\"yaw\":" + String(yaw);
  json += ",\"throttle\":" + String(throttle);
  json += ",\"sw1\":" + String(sw1);
  json += ",\"sw2\":" + String(sw2);
  json += ",\"source\":\"stm32f103c8t6\"";
  json += ",\"ts\":{\".sv\":\"timestamp\"}";
  json += "}";

  if (firebasePutJson("/joystick/current", json)) {
    Serial.println("Firebase OK -> /joystick/current");
  } else {
    Serial.println("Firebase loi");
  }
}

void loop() {
  static String line = "";
  static unsigned long lastHb = 0;

  while (STM32Serial.available()) {
    char c = (char)STM32Serial.read();
    if (c == '\n') {
      line.trim();
      if (line.length() > 0) handleLine(line);
      line = "";
    } else if (c != '\r') {
      line += c;
      if (line.length() > 100) line = "";
    }
  }

  if (millis() - lastHb > 2000) {
    lastHb = millis();
    Serial.printf("heartbeat alive, rx_avail=%d\n", STM32Serial.available());
    // keepalive lên Firebase (mỗi 2s). Nếu last_seen ngừng cập nhật >5-10s => offline.
    String st = "{\"state\":\"online\",\"online\":true,\"rx_avail\":" + String(STM32Serial.available()) + ",\"uptime_ms\":" + String((unsigned long)millis()) + ",\"last_seen\":{\".sv\":\"timestamp\"}}";
    firebasePutJson("/joystick/status", st);
  }
}
