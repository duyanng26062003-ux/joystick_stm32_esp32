#include "stm32f103c8.h"
#include <stdint.h>

/*
 * Mapping chân (theo yêu cầu mới của bạn):
 *   Joystick 1 (RX1, RY1, SW1) -> PA5(ADC5), PA6(ADC6), PA7(digital)
 *   Joystick 2 (RX2, RY2, SW2) -> PB1(ADC9), PB0(ADC8), PB11(digital)
 *
 * UART gửi sang ESP32: USART1 remap TX=PB6, RX=PB7, 115200 8N1.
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

static void delay_cycles(volatile uint32_t n) {
    while (n--) __NOP();
}

static void delay_ms(uint32_t ms) {
    /* xấp xỉ ở 8MHz */
    while (ms--) delay_cycles(800);
}

static void clock_init_8mhz_hsi(void) {
    /* Dùng HSI 8MHz trực tiếp (không PLL) để đơn giản và ổn định nhất trên Blue Pill clone. */
    RCC->CR |= (1U << 0); /* HSION */
    while (!(RCC->CR & (1U << 1))); /* HSIRDY */

    FLASH->ACR &= ~(3U << 0);
    FLASH->ACR |= 0U; /* 0 wait state cho 0-24MHz */

    RCC->CFGR &= ~(0xFU << 4);
    RCC->CFGR |= RCC_CFGR_HPRE_DIV1;
    RCC->CFGR &= ~(0x7U << 8);
    RCC->CFGR |= RCC_CFGR_PPRE1_DIV1;
    RCC->CFGR &= ~(0x7U << 11);
    RCC->CFGR |= RCC_CFGR_PPRE2_DIV1;
    RCC->CFGR &= ~(0x3U << 14);
    RCC->CFGR |= RCC_CFGR_ADCPRE_DIV2; /* 8/2 = 4MHz */

    /* SYSCLK = HSI */
    RCC->CFGR &= ~(3U << 0);
    RCC->CFGR |= (0U << 0);
    while ((RCC->CFGR & (3U << 2)) != (0U << 2));
}

static void gpio_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN;

    /* USART1 dùng bitbang TX trên PB6 (GPIO output) */

    /* PA5, PA6 analog input (CNF=00 MODE=00) cho RX1, RY1 */
    GPIOA->CRL &= ~((0xFU << (5 * 4)) | (0xFU << (6 * 4)));

    /* PA7 input pull-up (CNF=10 MODE=00 = 0x8) cho SW1 */
    GPIOA->CRL &= ~(0xFU << (7 * 4));
    GPIOA->CRL |=  (0x8U << (7 * 4));
    GPIOA->ODR |=  (1U << 7);

    /* PB0, PB1 analog input cho RY2(PB0), RX2(PB1) */
    GPIOB->CRL &= ~((0xFU << (0 * 4)) | (0xFU << (1 * 4)));

    /* PB11 input pull-up cho SW2 (CNF=10 MODE=00) */
    GPIOB->CRH &= ~(0xFU << ((11 - 8) * 4));
    GPIOB->CRH |=  (0x8U << ((11 - 8) * 4));
    GPIOB->ODR |=  (1U << 11);

    /* PB6 TX bitbang: output push-pull 50MHz, idle high */
    GPIOB->CRL &= ~(0xFU << (6 * 4));
    GPIOB->CRL |=  (0x3U << (6 * 4));
    GPIOB->BSRR = (1U << 6);

    /* PB7 RX (không dùng), input pull-up */
    GPIOB->CRL &= ~(0xFU << (7 * 4));
    GPIOB->CRL |=  (0x8U << (7 * 4));
    GPIOB->ODR |=  (1U << 7);

    /* PA9/PA10 để input floating (tránh xung đột khi remap) */
    GPIOA->CRH &= ~(0xFU << ((9 - 8) * 4));
    GPIOA->CRH |=  (0x4U << ((9 - 8) * 4)); /* input floating */
    GPIOA->CRH &= ~(0xFU << ((10 - 8) * 4));
    GPIOA->CRH |=  (0x4U << ((10 - 8) * 4)); /* input floating */
}

static void adc1_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;

    /* Sample time 239.5 cycles cho kênh 0,1,5,6,8,9 (PA5,PA6,PB0,PB1) */
    ADC1->SMPR2 &= ~((0x7U << (0 * 3)) | (0x7U << (1 * 3)) | (0x7U << (5 * 3)) | (0x7U << (6 * 3)) | (0x7U << (8 * 3)) | (0x7U << (9 * 3)));
    ADC1->SMPR2 |=  ((0x7U << (0 * 3)) | (0x7U << (1 * 3)) | (0x7U << (5 * 3)) | (0x7U << (6 * 3)) | (0x7U << (8 * 3)) | (0x7U << (9 * 3)));

    ADC1->CR2 |= ADC_CR2_ADON;
    delay_ms(1);

    ADC1->CR2 |= ADC_CR2_RSTCAL;
    while (ADC1->CR2 & ADC_CR2_RSTCAL);
    ADC1->CR2 |= ADC_CR2_CAL;
    while (ADC1->CR2 & ADC_CR2_CAL);

    ADC1->CR2 |= ADC_CR2_EXTSEL;  /* SWSTART */
    ADC1->CR2 |= ADC_CR2_EXTTRIG;
    ADC1->SQR1 = 0; /* 1 conversion */
}

static uint16_t adc1_read(uint8_t channel) {
    ADC1->SQR3 = channel;
    ADC1->SR &= ~ADC_SR_EOC;
    ADC1->CR2 |= ADC_CR2_ADON;
    ADC1->CR2 |= ADC_CR2_SWSTART;
    while (!(ADC1->SR & ADC_SR_EOC));
    return (uint16_t)(ADC1->DR & 0x0FFF);
}

static void usart1_init(void) {
    /* Bitbang UART TX trên PB6 (GPIO output push-pull) để tránh phụ thuộc remap USART. */
    GPIOB->CRL &= ~(0xFU << (6 * 4));
    GPIOB->CRL |=  (0x3U << (6 * 4)); /* output push-pull 50MHz */
    GPIOB->BSRR = (1U << 6); /* idle high */
}

static void delay_bit_9600(void) {
    /* 8MHz / 9600 = 833 cycles/bit. */
    __asm volatile (
        "mov r3, #275\n"
        "1: subs r3, #1\n"
        "bne 1b\n" ::: "r3", "cc");
}

static void usart1_putc(char c) {
    uint8_t b = (uint8_t)c;
    __asm volatile ("cpsid i" ::: "memory");
    /* start bit */
    GPIOB->BRR = (1U << 6);
    delay_bit_9600();
    for (int i = 0; i < 8; i++) {
        if (b & 1) GPIOB->BSRR = (1U << 6);
        else       GPIOB->BRR  = (1U << 6);
        b >>= 1;
        delay_bit_9600();
    }
    /* stop bit */
    GPIOB->BSRR = (1U << 6);
    delay_bit_9600();
    __asm volatile ("cpsie i" ::: "memory");
}

static void usart1_puts(const char *s) {
    while (*s) {
        if (*s == '\n') usart1_putc('\r');
        usart1_putc(*s++);
    }
}

static void utoa_dec(int32_t v, char *buf) {
    char tmp[12];
    int i = 0, j = 0;
    uint32_t n;
    if (v < 0) { buf[j++] = '-'; n = (uint32_t)(-v); }
    else n = (uint32_t)v;
    if (n == 0) { tmp[i++] = '0'; }
    while (n > 0) { tmp[i++] = (char)('0' + (n % 10)); n /= 10; }
    while (i--) buf[j++] = tmp[i];
    buf[j] = '\0';
}

static int32_t map_i32(int32_t x, int32_t in_min, int32_t in_max, int32_t out_min, int32_t out_max) {
    if (in_max == in_min) return out_min;
    if (x < in_min) x = in_min;
    if (x > in_max) x = in_max;
    return out_min + (x - in_min) * (out_max - out_min) / (in_max - in_min);
}

static int16_t apply_deadzone_i16(int16_t v, int16_t center, int16_t dz) {
    int16_t d = v - center;
    if (d > -dz && d < dz) return center;
    return v;
}

static void read_controls(ControlData *c) {
    /* Joystick 1: PA5, PA6, PA7 */
    c->rx1_raw = adc1_read(5);  /* PA5 ADC5  -> RX1 -> Yaw */
    c->ry1_raw = adc1_read(6);  /* PA6 ADC6  -> RY1 -> Throttle */
    c->sw1 = (GPIOA->IDR & (1U << 7)) ? 1 : 0; /* PA7 */

    /* Joystick 2: PB1, PB0, PB11 */
    c->rx2_raw = adc1_read(9);  /* PB1 ADC9  -> RX2 -> Roll */
    c->ry2_raw = adc1_read(8);  /* PB0 ADC8  -> RY2 -> Pitch */
    c->sw2 = (GPIOB->IDR & (1U << 11)) ? 1 : 0; /* PB11 */

    /* Chuyển đổi sang Roll/Pitch/Yaw/Throttle */
    c->yaw      = (int16_t)apply_deadzone_i16((int16_t)map_i32(c->rx1_raw, 0, 4095, -500, 500), 0, 25);
    c->throttle = (int16_t)map_i32(c->ry1_raw, 0, 4095, 0, 1000);
    c->roll     = (int16_t)apply_deadzone_i16((int16_t)map_i32(c->rx2_raw, 0, 4095, -500, 500), 0, 25);
    c->pitch    = (int16_t)apply_deadzone_i16((int16_t)map_i32(c->ry2_raw, 0, 4095, -500, 500), 0, 25);

    /* Nếu cần đảo chiều joystick, bỏ comment dòng tương ứng: */
    /* c->pitch = -c->pitch; */
    /* c->roll = -c->roll; */
    /* c->yaw = -c->yaw; */
    /* c->throttle = (int16_t)(1000 - c->throttle); */
}

static void send_csv(const ControlData *c) {
    char b[12];
    utoa_dec(c->roll, b);     usart1_puts(b); usart1_putc(',');
    utoa_dec(c->pitch, b);    usart1_puts(b); usart1_putc(',');
    utoa_dec(c->yaw, b);      usart1_puts(b); usart1_putc(',');
    utoa_dec(c->throttle, b); usart1_puts(b); usart1_putc(',');
    utoa_dec(c->sw1, b);      usart1_puts(b); usart1_putc(',');
    utoa_dec(c->sw2, b);      usart1_puts(b); usart1_puts("\n");
}

/* Global để đọc qua ST-Link/GDB dễ dàng */
volatile ControlData g_ctrl;
volatile uint32_t g_loop_count = 0;

int main(void) {
    clock_init_8mhz_hsi();
    gpio_init();
    adc1_init();
    usart1_init();

    usart1_puts("STM32_READY\n");

    while (1) {
        read_controls((ControlData *)&g_ctrl);
        send_csv((const ControlData *)&g_ctrl);
        g_loop_count++;
        delay_ms(50); /* 20Hz */
    }
}
