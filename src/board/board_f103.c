/*
 * Placa "Blue Pill": STM32F103C8T6 o clones compatibles (CKS32F103C8T6, CS32...).
 * Solo se compila con -DBOARD=bluepill (board.c es la versión del Blackpill).
 *
 * Reloj: cristal HSE de 8 MHz -> PLL x9 = 72 MHz.
 *   AHB = 72 MHz (/1)   APB1 = 36 MHz (/2, máximo del F103)   APB2 = 72 MHz (/1)
 * Algunas Blue Pill baratas traen el cristal mal soldado o que no arranca: si el
 * HSE no está listo en ~50 ms seguimos con el oscilador interno (HSI/2 x16 =
 * 64 MHz). Las UART calculan su divisor con g_apb1_hz / g_apb2_hz, así que andan
 * igual en los dos casos.
 */
#include <stdbool.h>

#include "board/board.h"
#include "board/config.h"
#include "board/mcu.h"

uint32_t g_apb1_hz = 8000000u;   /* valores de reset (HSI 8 MHz) hasta board_clock_init */
uint32_t g_apb2_hz = 8000000u;

void board_enter_bootloader(void)
{
    /* Tiene que coincidir con BKP_REQ_HI/LO de ADEPCUR-BOOT/ports/bluepill/boot_main.c.
     * Los registros BKP sobreviven al reset por software. */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN | RCC_APB1ENR_BKPEN;
    (void)RCC->APB1ENR;
    PWR->CR |= PWR_CR_DBP;          /* desbloquear el dominio de backup */
    BKP->DR1 = 0xB007u;
    BKP->DR2 = 0xADE0u;
    __DSB();
    NVIC_SystemReset();
}

void board_clock_init(void)
{
    /* 1. Intentar el cristal externo. */
    RCC->CR |= RCC_CR_HSEON;
    bool hse = false;
    for (uint32_t i = 0; i < 400000u; i++) {   /* ~50 ms a 8 MHz */
        if (RCC->CR & RCC_CR_HSERDY) {
            hse = true;
            break;
        }
    }

    /* 2. Flash: 2 wait states + prefetch (necesario por encima de 48 MHz). */
    FLASH->ACR = FLASH_ACR_PRFTBE | (2u << FLASH_ACR_LATENCY_Pos);

    /* 3. Prescalers y PLL (todavía corriendo con HSI). */
    uint32_t cfgr = RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV1;
    uint32_t sysclk;
    if (hse) {
        cfgr |= RCC_CFGR_PLLSRC | RCC_CFGR_PLLMULL9;    /* 8 MHz x9  = 72 MHz */
        sysclk = 72000000u;
    } else {
        RCC->CR &= ~RCC_CR_HSEON;
        cfgr |= RCC_CFGR_PLLMULL16;                     /* 4 MHz x16 = 64 MHz */
        sysclk = 64000000u;
    }
    RCC->CFGR = cfgr;

    /* 4. Encender el PLL y esperar que enganche. */
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {
    }

    /* 5. Pasar SYSCLK al PLL. */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }

    SystemCoreClock = sysclk;
    g_apb2_hz = sysclk;
    g_apb1_hz = sysclk / 2u;
}
