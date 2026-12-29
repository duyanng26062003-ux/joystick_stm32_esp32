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

#include "control_state.h" 

static const int STM32_RX_PIN = 20; // nhận từ PB6
static const int STM32_TX_PIN = 21; // gửi tới PB7
static const uint32_t STM32_BAUD = 9600;

HardwareSerial STM32Serial(1);
WiFiClientSecure secureClient;

void connectWiFi() {
  // Pattern ổn định cho ESP32-C3 Arduino core 3.x + debug khi không kết nối được.
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);

  // Quét mạng để xác nhận SSID có hiện (ESP32-C3 chỉ bắt được WiFi 2.4GHz).
  Serial.println("Dang quet WiFi 2.4GHz...");
  int n = WiFi.scanNetworks();
  if (n < 0) {
    Serial.println("Scan loi.");
  } else {
    Serial.printf("Tim thay %d mang:\n", n);
    for (int i = 0; i < n; i++) {
      Serial.printf("  %d) %s | RSSI=%d dBm | CH=%d | %s\n",
                    i + 1,
                    WiFi.SSID(i).c_str(),
                    WiFi.RSSI(i),
                    WiFi.channel(i),
                    (WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? "OPEN" : "SECURED");
    }
  }

  WiFi.disconnect(true); // clear trạng thái cũ/NVS để tránh kẹt kết nối
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Dang ket noi WiFi: %s\n", WIFI_SSID);

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.printf(".");
    // Sau 15s không được thì thử lại từ đầu (clear + begin lại).
    if (millis() - startAttempt > 15000) {
      Serial.printf("\nChua ket noi duoc (status=%d). Thu lai...\n", WiFi.status());
      Serial.println("Kiem tra: SSID/pass dung chua? WiFi co phai 2.4GHz khong?");
      WiFi.disconnect(true);
      delay(100);
      WiFi.mode(WIFI_STA);
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      startAttempt = millis();
    }
  }

  Serial.println();
  Serial.println("WiFi connected");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
  Serial.print("RSSI: ");
  Serial.println(WiFi.RSSI());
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
  String url = firebaseUrl(path);
  if (!https.begin(secureClient, url)) {
    Serial.println("HTTPS begin fail");
    return false;
  }
  https.setTimeout(5000);
  https.addHeader("Content-Type", "application/json");
  int code = https.PUT(json);
  String resp = https.getString();
  https.end();
  Serial.printf("Firebase PUT %s -> %d\n", path, code);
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
  // Tăng buffer UART để giảm nguy cơ mất gói khi HTTPS đang block (phải gọi trước begin).
  STM32Serial.setRxBufferSize(512);
  STM32Serial.begin(STM32_BAUD, SERIAL_8N1, STM32_RX_PIN, STM32_TX_PIN);
  Serial.println("UART STM32: RX=GPIO20 TX=GPIO21 @9600");

  secureClient.setInsecure(); // Firebase REST: bỏ verify cert (đơn giản cho demo)

  connectWiFi();
  // ghi trạng thái online lên Firebase
  firebasePutJson("/joystick/status", "{\"state\":\"online\",\"online\":true,\"last_seen\":{\".sv\":\"timestamp\"},\"source\":\"esp32c3\"}");
}

static ControlState latest;
static volatile bool hasNewData = false;

static bool parseLine(const String &line, ControlState &out) {
  int roll = 0, pitch = 0, yaw = 0, throttle = 0, sw1 = 1, sw2 = 1;
  int n = sscanf(line.c_str(), "%d,%d,%d,%d,%d,%d", &roll, &pitch, &yaw, &throttle, &sw1, &sw2);
  if (n != 6) return false;
  out.roll = roll;
  out.pitch = pitch;
  out.yaw = yaw;
  out.throttle = throttle;
  out.sw1 = sw1;
  out.sw2 = sw2;
  out.valid = true;
  return true;
}

static String controlJson(const ControlState &c) {
  String json = "{";
  json += "\"roll\":" + String(c.roll);
  json += ",\"pitch\":" + String(c.pitch);
  json += ",\"yaw\":" + String(c.yaw);
  json += ",\"throttle\":" + String(c.throttle);
  json += ",\"sw1\":" + String(c.sw1);
  json += ",\"sw2\":" + String(c.sw2);
  json += ",\"source\":\"stm32f103c8t6\"";
  json += ",\"ts\":{\".sv\":\"timestamp\"}";
  json += "}";
  return json;
}

void loop() {
  static char lineBuf[96];
  static size_t lineLen = 0;
  static unsigned long lastSendMs = 0;
  static unsigned long lastHbMs = 0;
  static unsigned long lastWifiCheckMs = 0;
  const unsigned long SEND_INTERVAL_MS = 150;   // rate-limit Firebase PUT (tránh lag do HTTPS blocking)
  const unsigned long HEARTBEAT_MS = 2000;

  // Đọc sạch buffer UART, chỉ giữ bản ghi mới nhất (tránh backlog khi HTTPS bị block).
  while (STM32Serial.available()) {
    char c = (char)STM32Serial.read();
    if (c == '\n') {
      lineBuf[lineLen] = '\0';
      String line = String(lineBuf);
      line.trim();
      lineLen = 0;
      if (line.length() > 0) {
        ControlState parsed;
        if (parseLine(line, parsed)) {
          latest = parsed;
          hasNewData = true;
        } else {
          Serial.print("Parse loi: ");
          Serial.println(line);
        }
      }
    } else if (c != '\r') {
      if (lineLen < sizeof(lineBuf) - 1) {
        lineBuf[lineLen++] = c;
      } else {
        // dòng quá dài -> bỏ và reset
        lineLen = 0;
      }
    }
  }

  unsigned long now = millis();

  // Tự kết nối lại WiFi nếu rớt.
  if (WiFi.status() != WL_CONNECTED && (now - lastWifiCheckMs >= 5000)) {
    lastWifiCheckMs = now;
    Serial.printf("WiFi mat ket noi (status=%d), dang reconnect...\n", WiFi.status());
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  // Chỉ gửi bản mới nhất theo chu kỳ để không làm nghẽn.
  if (hasNewData && latest.valid && (now - lastSendMs >= SEND_INTERVAL_MS)) {
    lastSendMs = now;
    hasNewData = false;
    Serial.printf("Roll=%d Pitch=%d Yaw=%d Throttle=%d SW1=%d SW2=%d\n",
                  latest.roll, latest.pitch, latest.yaw, latest.throttle, latest.sw1, latest.sw2);
    if (firebasePutJson("/joystick/current", controlJson(latest))) {
      Serial.println("Firebase OK -> /joystick/current");
    } else {
      Serial.println("Firebase loi");
    }
  }

  if (now - lastHbMs >= HEARTBEAT_MS) {
    lastHbMs = now;
    Serial.printf("heartbeat alive, rx_avail=%d, wifi=%s\n",
                  STM32Serial.available(),
                  WiFi.status() == WL_CONNECTED ? "OK" : "LOST");
    String st = "{\"state\":\"" + String(WiFi.status() == WL_CONNECTED ? "online" : "wifi_lost") +
                "\",\"online\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") +
                ",\"rx_avail\":" + String(STM32Serial.available()) +
                ",\"uptime_ms\":" + String((unsigned long)now) +
                ",\"last_seen\":{\".sv\":\"timestamp\"}}";
    firebasePutJson("/joystick/status", st);
  }
}
