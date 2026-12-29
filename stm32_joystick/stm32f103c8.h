/* Minimal register definitions for STM32F103C8T6 (bare metal) */
#ifndef STM32F103C8_H
#define STM32F103C8_H
#include <stdint.h>

#define __IO volatile
#define __NOP() __asm volatile ("nop")

typedef struct { __IO uint32_t CR; __IO uint32_t CFGR; __IO uint32_t CIR; __IO uint32_t APB2RSTR; __IO uint32_t APB1RSTR; __IO uint32_t AHBENR; __IO uint32_t APB2ENR; __IO uint32_t APB1ENR; __IO uint32_t BDCR; __IO uint32_t CSR; } RCC_TypeDef;
typedef struct { __IO uint32_t CRL; __IO uint32_t CRH; __IO uint32_t IDR; __IO uint32_t ODR; __IO uint32_t BSRR; __IO uint32_t BRR; __IO uint32_t LCKR; } GPIO_TypeDef;
typedef struct { __IO uint32_t SR; __IO uint32_t DR; __IO uint32_t BRR; __IO uint32_t CR1; __IO uint32_t CR2; __IO uint32_t CR3; __IO uint32_t GTPR; } USART_TypeDef;
typedef struct { __IO uint32_t SR; __IO uint32_t CR1; __IO uint32_t CR2; __IO uint32_t SMPR1; __IO uint32_t SMPR2; __IO uint32_t JOFR1; __IO uint32_t JOFR2; __IO uint32_t JOFR3; __IO uint32_t JOFR4; __IO uint32_t HTR; __IO uint32_t LTR; __IO uint32_t SQR1; __IO uint32_t SQR2; __IO uint32_t SQR3; __IO uint32_t JSQR; __IO uint32_t JDR1; __IO uint32_t JDR2; __IO uint32_t JDR3; __IO uint32_t JDR4; __IO uint32_t DR; } ADC_TypeDef;
typedef struct { __IO uint32_t EVCR; __IO uint32_t MAPR; __IO uint32_t EXTICR[4]; uint32_t RESERVED0; __IO uint32_t MAPR2; } AFIO_TypeDef;
typedef struct { __IO uint32_t ACR; __IO uint32_t KEYR; __IO uint32_t OPTKEYR; __IO uint32_t SR; __IO uint32_t CR; __IO uint32_t AR; __IO uint32_t RESERVED; __IO uint32_t OBR; __IO uint32_t WRPR; } FLASH_TypeDef;

#define PERIPH_BASE   0x40000000UL
#define APB1PERIPH    PERIPH_BASE
#define APB2PERIPH    (PERIPH_BASE + 0x10000UL)
#define AHBPERIPH     (PERIPH_BASE + 0x20000UL)

#define AFIO_BASE     (APB2PERIPH + 0x0000UL)
#define GPIOA_BASE    (APB2PERIPH + 0x0800UL)
#define GPIOB_BASE    (APB2PERIPH + 0x0C00UL)
#define ADC1_BASE     (APB2PERIPH + 0x2400UL)
#define USART1_BASE   (APB2PERIPH + 0x3800UL)
#define RCC_BASE      (AHBPERIPH  + 0x1000UL)
#define FLASH_R_BASE  (AHBPERIPH  + 0x2000UL)

#define RCC    ((RCC_TypeDef *) RCC_BASE)
#define GPIOA  ((GPIO_TypeDef *) GPIOA_BASE)
#define GPIOB  ((GPIO_TypeDef *) GPIOB_BASE)
#define AFIO   ((AFIO_TypeDef *) AFIO_BASE)
#define ADC1   ((ADC_TypeDef *) ADC1_BASE)
#define USART1 ((USART_TypeDef *) USART1_BASE)
#define FLASH  ((FLASH_TypeDef *) FLASH_R_BASE)

/* RCC */
#define RCC_CR_HSEON      (1U<<16)
#define RCC_CR_HSERDY     (1U<<17)
#define RCC_CR_PLLON      (1U<<24)
#define RCC_CR_PLLRDY     (1U<<25)
#define RCC_CFGR_SW_PLL   (2U<<0)
#define RCC_CFGR_SWS_PLL  (2U<<2)
#define RCC_CFGR_HPRE_DIV1  (0U<<4)
#define RCC_CFGR_PPRE1_DIV1 (0U<<8)
#define RCC_CFGR_PPRE1_DIV2 (4U<<8)
#define RCC_CFGR_PPRE2_DIV1 (0U<<11)
#define RCC_CFGR_ADCPRE_DIV2 (0U<<14)
#define RCC_CFGR_ADCPRE_DIV6 (2U<<14)
#define RCC_CFGR_PLLSRC    (1U<<16)
#define RCC_CFGR_PLLMULL9  (7U<<18) /* 0111: PLL x9 */
#define RCC_CFGR_PLLMULL16 (0xFU<<18) /* 1111: PLL x16 */
#define RCC_APB2ENR_AFIOEN (1U<<0)
#define RCC_APB2ENR_IOPAEN (1U<<2)
#define RCC_APB2ENR_IOPBEN (1U<<3)
#define RCC_APB2ENR_ADC1EN (1U<<9)
#define RCC_APB2ENR_USART1EN (1U<<14)

/* FLASH */
#define FLASH_ACR_LATENCY_2 (2U<<0)
#define FLASH_ACR_PRFTBE    (1U<<4)

/* AFIO */
#define AFIO_MAPR_USART1_REMAP (1U<<2)

/* ADC */
#define ADC_CR2_ADON    (1U<<0)
#define ADC_CR2_CAL     (1U<<2)
#define ADC_CR2_RSTCAL  (1U<<3)
#define ADC_CR2_EXTTRIG (1U<<20)
#define ADC_CR2_EXTSEL  (7U<<17) /* SWSTART */
#define ADC_CR2_SWSTART (1U<<22)
#define ADC_SR_EOC      (1U<<1)

/* USART */
#define USART_SR_TXE    (1U<<7)
#define USART_CR1_RE    (1U<<2)
#define USART_CR1_TE    (1U<<3)
#define USART_CR1_UE    (1U<<13)

#endif
