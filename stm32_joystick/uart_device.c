#include "uart_device.h"

static void utoa_dec(int32_t v, char *buf) {
    char tmp[12];
    int i = 0;
    int j = 0;
    uint32_t n;

    if (v < 0) {
        buf[j++] = '-';
        n = (uint32_t)(-v);
    } else {
        n = (uint32_t)v;
    }

    if (n == 0) {
        tmp[i++] = '0';
    }
    while (n > 0) {
        tmp[i++] = (char)('0' + (n % 10));
        n /= 10;
    }
    while (i--) {
        buf[j++] = tmp[i];
    }
    buf[j] = '\0';
}

void uart_device_init(void) {
    uart_driver_init();
}

void uart_device_send_text(const char *text) {
    uart_driver_puts(text);
}

void uart_device_send_control(const ControlData *c) {
    char b[12];

    utoa_dec(c->roll, b);     uart_driver_puts(b); uart_driver_putc(',');
    utoa_dec(c->pitch, b);    uart_driver_puts(b); uart_driver_putc(',');
    utoa_dec(c->yaw, b);      uart_driver_puts(b); uart_driver_putc(',');
    utoa_dec(c->throttle, b); uart_driver_puts(b); uart_driver_putc(',');
    utoa_dec(c->sw1, b);      uart_driver_puts(b); uart_driver_putc(',');
    utoa_dec(c->sw2, b);      uart_driver_puts(b); uart_driver_puts("\n");
}
