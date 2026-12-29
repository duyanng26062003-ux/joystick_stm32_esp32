#include "uart_driver.h"
#include "stm32f103c8.h"

/*
 * Bit-bang UART TX trên PB6.
 * Baud: 9600 (8N1), SYSCLK = HSI 8MHz.
 * 1 bit = 8,000,000 / 9600 ~= 833 chu kỳ CPU.
 */

/* Delay ~1 bit ở 9600 baud khi chạy HSI 8MHz */
static void uart_delay_bit_9600(void) {
    __asm volatile (
        "mov r3, #275\n"
        "1: subs r3, #1\n"
        "bne 1b\n" ::: "r3", "cc");
}

void uart_driver_init(void) {
    /* Bật clock GPIOB + AFIO (an toàn nếu gọi độc lập) */
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN;

    /* PB6 = TX: output push-pull 50MHz (MODE=11, CNF=00 => 0x3) */
    GPIOB->CRL &= ~(0xFU << (6 * 4));
    GPIOB->CRL |=  (0x3U << (6 * 4));
    GPIOB->BSRR = (1U << 6); /* idle high */

    /* PB7 = RX (dự phòng): input pull-up */
    GPIOB->CRL &= ~(0xFU << (7 * 4));
    GPIOB->CRL |=  (0x8U << (7 * 4));
    GPIOB->ODR |=  (1U << 7);
}

void uart_driver_putc(char c) {
    uint8_t b = (uint8_t)c;

    __asm volatile ("cpsid i" ::: "memory"); /* tắt IRQ để giữ timing bit */

    /* Start bit (LOW) */
    GPIOB->BRR = (1U << 6);
    uart_delay_bit_9600();

    /* 8 data bits, LSB first */
    for (int i = 0; i < 8; i++) {
        if (b & 1) {
            GPIOB->BSRR = (1U << 6); /* bit 1 */
        } else {
            GPIOB->BRR  = (1U << 6); /* bit 0 */
        }
        b >>= 1;
        uart_delay_bit_9600();
    }

    /* Stop bit (HIGH) */
    GPIOB->BSRR = (1U << 6);
    uart_delay_bit_9600();

    __asm volatile ("cpsie i" ::: "memory");
}

void uart_driver_puts(const char *s) {
    while (*s) {
        if (*s == '\n') {
            uart_driver_putc('\r');
        }
        uart_driver_putc(*s++);
    }
}
