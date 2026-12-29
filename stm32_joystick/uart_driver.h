#ifndef UART_DRIVER_H
#define UART_DRIVER_H

#include <stdint.h>

/*
 * UART driver (register-level, bare-metal STM32F103C8T6)
 * ------------------------------------------------------
 * Thực tế dùng GPIO bit-bang TX trên PB6 (9600 8N1, idle high).
 * Lý do: đường PCB đi PB6 -> ESP32 RX, nên bit-bang GPIO cho ổn định/đúng chân.
 * Toàn bộ thao tác đều đụng thanh ghi GPIO/RCC trực tiếp.
 *
 * Chân:
 *   PB6 - TX (output push-pull, 50MHz), idle HIGH
 *   PB7 - RX (input pull-up, dự phòng; hiện chưa dùng)
 */

void uart_driver_init(void);
void uart_driver_putc(char c);
void uart_driver_puts(const char *s);

#endif /* UART_DRIVER_H */
