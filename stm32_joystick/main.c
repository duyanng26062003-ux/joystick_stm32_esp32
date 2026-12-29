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
    /* xấp xỉ ở 64MHz */
    while (ms--) delay_cycles(6400);
}

static void clock_init_64mhz_hsi(void) {
    /* Dùng HSI (8MHz nội) để tránh treo nếu board Blue Pill clone không có HSE ổn định.
     * HSI/2 = 4MHz -> PLL x16 = 64MHz.
     */
    RCC->CR |= (1U << 0); /* HSION */
    while (!(RCC->CR & (1U << 1))); /* HSIRDY */

    FLASH->ACR |= FLASH_ACR_PRFTBE;
    FLASH->ACR &= ~(3U << 0);
    FLASH->ACR |= FLASH_ACR_LATENCY_2;

    /* PLLSRC = 0 (HSI/2), PLLMUL = x16 (1111) */
    RCC->CFGR &= ~RCC_CFGR_PLLSRC;
    RCC->CFGR &= ~(0xFU << 18);
    RCC->CFGR |= RCC_CFGR_PLLMULL16;

    RCC->CFGR &= ~(0xFU << 4);
    RCC->CFGR |= RCC_CFGR_HPRE_DIV1;
    RCC->CFGR &= ~(0x7U << 8);
    RCC->CFGR |= RCC_CFGR_PPRE1_DIV2;  /* 32MHz APB1 */
    RCC->CFGR &= ~(0x7U << 11);
    RCC->CFGR |= RCC_CFGR_PPRE2_DIV1;  /* 64MHz APB2 */
    RCC->CFGR &= ~(0x3U << 14);
    RCC->CFGR |= RCC_CFGR_ADCPRE_DIV6; /* 64/6 ~ 10.67MHz */

    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY));

    RCC->CFGR &= ~(3U << 0);
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & (3U << 2)) != RCC_CFGR_SWS_PLL);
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

    /* PB6 USART1_TX remap, AF push-pull 50MHz (CNF=10 MODE=11 = 0xB) */
    GPIOB->CRL &= ~(0xFU << (6 * 4));
    GPIOB->CRL |=  (0xBU << (6 * 4));

    /* PB7 USART1_RX remap, input pull-up (CNF=10 MODE=00 = 0x8) */
    GPIOB->CRL &= ~(0xFU << (7 * 4));
    GPIOB->CRL |=  (0x8U << (7 * 4));
    GPIOB->ODR |=  (1U << 7);

    /* Remap USART1 -> PB6/PB7 */
    AFIO->MAPR |= AFIO_MAPR_USART1_REMAP;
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
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    /* 64,000,000 / 115200 = 555.56 => mantissa=555 fraction=9 => 0x22B9 */
    USART1->BRR = 0x22B9;
    USART1->CR1 = 0;
    USART1->CR1 |= USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

static void usart1_putc(char c) {
    while (!(USART1->SR & USART_SR_TXE));
    USART1->DR = (uint16_t)c;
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

int main(void) {
    ControlData ctrl;
    clock_init_64mhz_hsi();
    gpio_init();
    adc1_init();
    usart1_init();

    while (1) {
        read_controls(&ctrl);
        send_csv(&ctrl);
        delay_ms(50); /* 20Hz */
    }
}
