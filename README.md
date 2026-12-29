# Joystick STM32F103 + ESP32-C3 + Firebase

Dự án đọc 2 joystick bằng **STM32F103C8T6 (bare-metal, thanh ghi)**, gửi dữ liệu qua **UART** sang **ESP32-C3**, rồi ESP32-C3 đẩy dữ liệu lên **Firebase Realtime Database**.

## Firebase

- Database URL: `https://taycam-d4566-default-rtdb.asia-southeast1.firebasedatabase.app`
- Path dữ liệu realtime: `/joystick/current`
- Path trạng thái: `/joystick/status`

> ESP32-C3 dùng Firebase REST API (HTTP PUT JSON). Cấu hình WiFi/Firebase đặt trong `esp32c3_firebase/secrets.h` (không commit), xem mẫu `esp32c3_firebase/secrets.example.h`.

## Sơ đồ nối dây

### STM32F103C8T6 <-> Joystick

| Chân STM32 | Chức năng | Ghi chú |
|---|---|---|
| PA5 (ADC1_IN5) | Joystick 1 RX1 | Yaw |
| PA6 (ADC1_IN6) | Joystick 1 RY1 | Throttle |
| PA7 | Joystick 1 SW1 | Input pull-up, nhấn = 0 |
| PB1 (ADC1_IN9) | Joystick 2 RX2 | Roll |
| PB0 (ADC1_IN8) | Joystick 2 RY2 | Pitch |
| PB11 | Joystick 2 SW2 | Input pull-up, nhấn = 0 |
| 3.3V / GND | Nguồn joystick | Chung GND |

### STM32F103C8T6 <-> ESP32-C3

| STM32 | ESP32-C3 | Ghi chú |
|---|---|---|
| PB6 (TX, bit-bang GPIO) | GPIO20 (RX) | UART 9600 8N1 |
| PB7 (RX, dự phòng) | GPIO21 (TX) | Chưa dùng trong luồng hiện tại |
| GND | GND | Bắt buộc chung mass |

## Cấu trúc source

```text
.
├── README.md
├── esp32c3_firebase/
│   ├── esp32c3_firebase.ino      # ESP32-C3: nhận UART + WiFi + Firebase REST
│   ├── control_state.h           # Struct dữ liệu điều khiển dùng chung cho sketch
│   ├── secrets.example.h         # Mẫu cấu hình WiFi/Firebase
│   └── secrets.h                 # Cấu hình thật (gitignored)
├── esp32c3_uart_test/
│   └── esp32c3_uart_test.ino     # Sketch test UART ESP32-C3
└── stm32_joystick/
    ├── main.c                    # Application logic STM32
    ├── uart_driver.c/.h          # Driver UART (register-level GPIO bit-bang)
    ├── uart_device.c/.h          # Device layer UART (đóng gói frame/protocol)
    ├── stm32f103c8.h             # Định nghĩa thanh ghi STM32F103C8
    ├── startup.c                 # Vector table + Reset_Handler
    ├── STM32F103C8Tx_FLASH.ld    # Linker script
    └── Makefile
```

## STM32 (bare-metal, thanh ghi)

### 1) Driver UART (`stm32_joystick/uart_driver.h/.c`)

Driver UART low-level tự bit-bang TX trên PB6 bằng thanh ghi GPIO (9600 8N1, idle HIGH).

| API | Prototype | Chức năng |
|---|---|---|
| `uart_driver_init` | `void uart_driver_init(void);` | Bật clock GPIOB/AFIO, cấu hình PB6 output push-pull 50MHz (TX, idle high), PB7 input pull-up (RX dự phòng). |
| `uart_driver_putc` | `void uart_driver_putc(char c);` | Gửi 1 byte theo UART 8N1 (start bit, 8 data bit LSB first, stop bit) bằng cách ghi thanh ghi `GPIOB->BRR/BSRR` và delay theo bit-rate. |
| `uart_driver_puts` | `void uart_driver_puts(const char *s);` | Gửi chuỗi; tự thêm `\r` trước `\n`. |

Chi tiết thanh ghi dùng trong driver UART:
- `RCC->APB2ENR` bật clock GPIOB/AFIO.
- `GPIOB->CRL` cấu hình mode/cnf cho PB6, PB7.
- `GPIOB->BSRR/BRR/ODR` điều khiển mức chân TX (idle/start/data/stop).

### 2) Device UART (`stm32_joystick/uart_device.h/.c`)

Lớp device đóng gói protocol/frame gửi cho ESP32.

| API | Prototype | Chức năng |
|---|---|---|
| `uart_device_init` | `void uart_device_init(void);` | Khởi tạo tầng device (gọi `uart_driver_init`). |
| `uart_device_send_text` | `void uart_device_send_text(const char *text);` | Gửi chuỗi text qua UART (dùng cho thông báo như `STM32_READY`). |
| `uart_device_send_control` | `void uart_device_send_control(const ControlData *c);` | Đóng gói và gửi frame CSV điều khiển: `roll,pitch,yaw,throttle,sw1,sw2\n`. |

Kiểu dữ liệu:

```c
typedef struct {
    uint16_t rx1_raw;
    uint16_t ry1_raw;
    uint16_t rx2_raw;
    uint16_t ry2_raw;
    uint8_t  sw1;      /* 1 = nhả, 0 = nhấn (pull-up) */
    uint8_t  sw2;
    int16_t  roll;     /* -500..500 */
    int16_t  pitch;    /* -500..500 */
    int16_t  yaw;      /* -500..500 */
    int16_t  throttle; /* 0..1000 */
} ControlData;
```

### 3) Application STM32 (`stm32_joystick/main.c`)

| Hàm | Chức năng |
|---|---|
| `clock_init_8mhz_hsi()` | Cấu hình clock HSI 8MHz (không PLL), AHB/APB/ADC prescaler bằng thanh ghi RCC/FLASH. |
| `gpio_init()` | Cấu hình chân ADC (PA5/PA6/PB0/PB1), nút nhấn pull-up (PA7/PB11), PA9/PA10 input floating. |
| `adc1_init()` | Bật ADC1, set sample time, hiệu chuẩn ADC (RSTCAL/CAL), cấu hình SWSTART. |
| `adc1_read(channel)` | Đọc 1 kênh ADC1 (polling EOC) bằng thanh ghi ADC1. |
| `map_i32(...)` | Map giá trị ADC sang khoảng điều khiển. |
| `apply_deadzone_i16(...)` | Áp deadzone cho trục joystick. |
| `read_controls(c)` | Đọc 2 joystick + 2 nút, tính `roll/pitch/yaw/throttle`. |
| `main()` | Khởi tạo hệ thống, gửi `STM32_READY`, vòng lặp 20Hz đọc joystick và gửi frame. |

### Logic ứng dụng STM32

1. Khởi tạo clock HSI 8MHz (`clock_init_8mhz_hsi`).
2. Khởi tạo GPIO cho joystick và ADC (`gpio_init`).
3. Khởi tạo ADC1 (`adc1_init`).
4. Khởi tạo UART device/driver (`uart_device_init`).
5. Gửi chuỗi `STM32_READY`.
6. Lặp mãi (20Hz):
   - Đọc ADC/nút nhấn -> chuẩn hóa ra `ControlData`.
   - Gọi `uart_device_send_control()` để gửi CSV qua UART.
   - Delay 50ms.

Đoạn logic chính:

```c
int main(void) {
    clock_init_8mhz_hsi();
    gpio_init();
    adc1_init();
    uart_device_init();

    uart_device_send_text("STM32_READY\n");

    while (1) {
        read_controls((ControlData *)&g_ctrl);
        uart_device_send_control((const ControlData *)&g_ctrl);
        g_loop_count++;
        delay_ms(50); /* 20Hz */
    }
}
```

## ESP32-C3 (Arduino)

### Sketch chính: `esp32c3_firebase/esp32c3_firebase.ino`

Chức năng:
- Nhận frame CSV từ STM32 qua UART (`RX=GPIO20`, `TX=GPIO21`, baud 9600).
- Parse thành `roll,pitch,yaw,throttle,sw1,sw2`.
- Kết nối WiFi (ESP32-C3 chỉ hỗ trợ 2.4GHz) và tự reconnect.
- Đẩy JSON lên Firebase Realtime Database bằng HTTPS REST (`PUT`).

Các hàm chính:

| Hàm | Chức năng |
|---|---|
| `connectWiFi()` | Quét mạng 2.4GHz, connect WiFi, tự retry/clear khi fail. |
| `firebaseUrl(path)` | Tạo URL REST Firebase (`.../path.json` + auth nếu có). |
| `firebasePutJson(path, json)` | PUT JSON lên Firebase bằng `HTTPClient + WiFiClientSecure`. |
| `parseLine(line, out)` | Parse CSV từ STM32 thành `ControlData`. |
| `controlJson(c)` | Đóng gói JSON điều khiển gửi Firebase. |
| `setup()` | Init Serial/UART/WiFi, đánh dấu online lên Firebase. |
| `loop()` | Đọc UART, cập nhật dữ liệu mới nhất, rate-limit PUT `/joystick/current`, heartbeat `/joystick/status`. |

### Sketch test UART: `esp32c3_uart_test/esp32c3_uart_test.ino`

Dùng để kiểm tra riêng đường UART STM32 -> ESP32-C3, in frame nhận được ra Serial Monitor.

## Build / nạp

### STM32

```bash
cd stm32_joystick
make clean
make
```

Nạp bằng ST-Link (OpenOCD):

```bash
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg \
  -c "program build/firmware.elf verify reset exit"
```

### ESP32-C3

```bash
cd esp32c3_firebase
arduino-cli compile --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc .
arduino-cli upload -p /dev/ttyACM0 --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc .
arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200
```

## Lưu ý

- `esp32c3_firebase/secrets.h` chứa WiFi/password thật nên đã được gitignore.
- ESP32-C3 chỉ kết nối WiFi **2.4GHz**.
- UART hiện tại chạy **9600 baud** cho ổn định với đường bit-bang PB6.
