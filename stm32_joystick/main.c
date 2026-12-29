#include "stm32f103c8.h"
#include "uart_device.h"
#include <stdint.h>

/*
 * Mapping chân (STM32F103C8T6 Blue Pill):
 *   Joystick 1 (RX1, RY1, SW1) -> PA5(ADC5), PA6(ADC6), PA7(digital)
 *   Joystick 2 (RX2, RY2, SW2) -> PB1(ADC9), PB0(ADC8), PB11(digital)
 *
 * UART gửi sang ESP32: PB6 (TX bit-bang, 9600 8N1) -> ESP32 RX GPIO20
 * Frame CSV: roll,pitch,yaw,throttle,sw1,sw2\n
 */

static void delay_cycles(volatile uint32_t n) {
    while (n--) {
        __NOP();
    }
}

static void delay_ms(uint32_t ms) {
    /* Xấp xỉ ở HSI 8MHz */
    while (ms--) {
        delay_cycles(800);
    }
}

static void clock_init_8mhz_hsi(void) {
    /* Dùng HSI 8MHz trực tiếp (không PLL) để ổn định trên Blue Pill clone. */
    RCC->CR |= (1U << 0);              /* HSION */
    while (!(RCC->CR & (1U << 1))) {   /* HSIRDY */
    }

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
    while ((RCC->CFGR & (3U << 2)) != (0U << 2)) {
    }
}

static void gpio_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN;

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

    /* PA9/PA10 input floating (tránh xung đột) */
    GPIOA->CRH &= ~(0xFU << ((9 - 8) * 4));
    GPIOA->CRH |=  (0x4U << ((9 - 8) * 4));
    GPIOA->CRH &= ~(0xFU << ((10 - 8) * 4));
    GPIOA->CRH |=  (0x4U << ((10 - 8) * 4));
}

static void adc1_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;

    /* Sample time 239.5 cycles cho kênh 0,1,5,6,8,9 */
    ADC1->SMPR2 &= ~((0x7U << (0 * 3)) | (0x7U << (1 * 3)) |
                     (0x7U << (5 * 3)) | (0x7U << (6 * 3)) |
                     (0x7U << (8 * 3)) | (0x7U << (9 * 3)));
    ADC1->SMPR2 |=  ((0x7U << (0 * 3)) | (0x7U << (1 * 3)) |
                     (0x7U << (5 * 3)) | (0x7U << (6 * 3)) |
                     (0x7U << (8 * 3)) | (0x7U << (9 * 3)));

    ADC1->CR2 |= ADC_CR2_ADON;
    delay_ms(1);

    ADC1->CR2 |= ADC_CR2_RSTCAL;
    while (ADC1->CR2 & ADC_CR2_RSTCAL) {
    }
    ADC1->CR2 |= ADC_CR2_CAL;
    while (ADC1->CR2 & ADC_CR2_CAL) {
    }

    ADC1->CR2 |= ADC_CR2_EXTSEL;  /* SWSTART */
    ADC1->CR2 |= ADC_CR2_EXTTRIG;
    ADC1->SQR1 = 0; /* 1 conversion */
}

static uint16_t adc1_read(uint8_t channel) {
    ADC1->SQR3 = channel;
    ADC1->SR &= ~ADC_SR_EOC;
    ADC1->CR2 |= ADC_CR2_ADON;
    ADC1->CR2 |= ADC_CR2_SWSTART;
    while (!(ADC1->SR & ADC_SR_EOC)) {
    }
    return (uint16_t)(ADC1->DR & 0x0FFF);
}

static int32_t map_i32(int32_t x, int32_t in_min, int32_t in_max,
                       int32_t out_min, int32_t out_max) {
    if (in_max == in_min) {
        return out_min;
    }
    if (x < in_min) x = in_min;
    if (x > in_max) x = in_max;
    return out_min + (x - in_min) * (out_max - out_min) / (in_max - in_min);
}

static int16_t apply_deadzone_i16(int16_t v, int16_t center, int16_t dz) {
    int16_t d = v - center;
    if (d > -dz && d < dz) {
        return center;
    }
    return v;
}

static void read_controls(ControlData *c) {
    /* Joystick 1: PA5, PA6, PA7 */
    c->rx1_raw = adc1_read(5);  /* PA5 ADC5  -> RX1 -> Yaw */
    c->ry1_raw = adc1_read(6);  /* PA6 ADC6  -> RY1 -> Throttle */
    c->sw1 = (GPIOA->IDR & (1U << 7)) ? 1 : 0;

    /* Joystick 2: PB1, PB0, PB11 */
    c->rx2_raw = adc1_read(9);  /* PB1 ADC9  -> RX2 -> Roll */
    c->ry2_raw = adc1_read(8);  /* PB0 ADC8  -> RY2 -> Pitch */
    c->sw2 = (GPIOB->IDR & (1U << 11)) ? 1 : 0;

    /* Chuyển đổi sang Roll/Pitch/Yaw/Throttle */
    c->yaw      = (int16_t)apply_deadzone_i16((int16_t)map_i32(c->rx1_raw, 0, 4095, -500, 500), 0, 25);
    c->throttle = (int16_t)map_i32(c->ry1_raw, 0, 4095, 0, 1000);
    c->roll     = (int16_t)apply_deadzone_i16((int16_t)map_i32(c->rx2_raw, 0, 4095, -500, 500), 0, 25);
    c->pitch    = (int16_t)apply_deadzone_i16((int16_t)map_i32(c->ry2_raw, 0, 4095, -500, 500), 0, 25);
}

/* Global để đọc qua ST-Link/GDB dễ dàng */
volatile ControlData g_ctrl;
volatile uint32_t g_loop_count = 0;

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
