/*
 * ESP32-C3 UART test: nhận dữ liệu từ STM32F103 và in ra Serial Monitor.
 * STM32 PB6 (TX)  -> ESP32 GPIO20 (RX)
 * STM32 PB7 (RX)  -> ESP32 GPIO21 (TX)  (không bắt buộc cho test này)
 * GND chung
 *
 * Baud STM32: 115200
 */

#include <Arduino.h>

static const int STM32_RX_PIN = 20; // nhận từ PB6
static const int STM32_TX_PIN = 21; // gửi tới PB7 (dự phòng)
static const uint32_t STM32_BAUD = 115200;

HardwareSerial STM32Serial(1);

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP32-C3 UART TEST ===");
  Serial.println("Nhan chuoi tu STM32: roll,pitch,yaw,throttle,sw1,sw2");

  STM32Serial.setRxBufferSize(512);
  STM32Serial.begin(STM32_BAUD, SERIAL_8N1, STM32_RX_PIN, STM32_TX_PIN);
  Serial.println("UART STM32: RX=GPIO20 TX=GPIO21 @115200");
  Serial.println("Dang cho du lieu...\n");
}

void loop() {
  static char lineBuf[96];
  static size_t lineLen = 0;
  static unsigned long lastStatus = 0;
  static unsigned long lineCount = 0;

  while (STM32Serial.available()) {
    char c = (char)STM32Serial.read();
    if (c == '\n') {
      lineBuf[lineLen] = '\0';
      String line = String(lineBuf);
      line.trim();
      lineLen = 0;
      if (line.length() > 0) {
        lineCount++;

        int roll = 0, pitch = 0, yaw = 0, throttle = 0, sw1 = 1, sw2 = 1;
        int n = sscanf(line.c_str(), "%d,%d,%d,%d,%d,%d", &roll, &pitch, &yaw, &throttle, &sw1, &sw2);

        if (n == 6) {
          Serial.printf("[OK #%lu] roll=%d pitch=%d yaw=%d throttle=%d sw1=%d sw2=%d\n",
                        lineCount, roll, pitch, yaw, throttle, sw1, sw2);
        } else {
          Serial.printf("[RAW #%lu] %s\n", lineCount, line.c_str());
        }
      }
    } else if (c != '\r') {
      if (lineLen < sizeof(lineBuf) - 1) {
        lineBuf[lineLen++] = c;
      } else {
        lineBuf[lineLen] = '\0';
        Serial.printf("[OVERFLOW] %s\n", lineBuf);
        lineLen = 0;
      }
    }
  }

  unsigned long now = millis();
  if (now - lastStatus >= 3000) {
    lastStatus = now;
    Serial.printf("[status] alive %lu ms, lines=%lu, rx_avail=%d\n",
                  now, lineCount, STM32Serial.available());
  }
}
