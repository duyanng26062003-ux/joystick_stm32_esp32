#ifndef UART_DEVICE_H
#define UART_DEVICE_H

#include <stdint.h>
#include "uart_driver.h"

/*
 * UART device layer (application-facing)
 * --------------------------------------
 * Đóng gói giao thức frame gửi sang ESP32 qua uart_driver.
 * Frame CSV: roll,pitch,yaw,throttle,sw1,sw2\n
 */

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

void uart_device_init(void);
void uart_device_send_text(const char *text);
void uart_device_send_control(const ControlData *c);

#endif /* UART_DEVICE_H */
