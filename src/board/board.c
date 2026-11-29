#include "board/board.h"

#include "board/config.h"
#include "board/mcu.h"

/*
 * Clock tree (25 MHz HSE -> 96 MHz SYSCLK):
 *
 *   VCO   = HSE / PLLM * PLLN = 25 MHz / 25 * 192 = 192 MHz
 *   SYSCLK= VCO / PLLP        = 192 MHz / 2       = 96 MHz
 *   USBCLK= VCO / PLLQ        = 192 MHz / 4       = 48 MHz (for future USB)
 *
 *   AHB  = 96 MHz (/1)   APB1 = 48 MHz (/2)   APB2 = 96 MHz (/1)
 *   APB1 timer clock is doubled -> 96 MHz (TIM2/TIM3).
 */
void board_enter_bootloader(void)
{
    /* Must match BOOT_BKP_MAGIC in ADEPCUR-BOOT/ports/stm32f411/boot_main.c. */
    const uint32_t BOOT_BKP_MAGIC = 0xB007ADE0u;
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    PWR->CR |= PWR_CR_DBP;          /* unlock the backup domain */
    RTC->BKP0R = BOOT_BKP_MAGIC;
    __DSB();
    NVIC_SystemReset();
}

void board_clock_init(void)
{
    /* 1. Turn on HSE and wait for it to stabilise. */
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY)) {
    }

    /* 2. Voltage scale 1 (required above 84 MHz). */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS; /* both VOS bits set = scale 1 */

    /* 3. Flash: 3 wait states + prefetch + I/D caches for 96 MHz @ 3.3 V. */
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN |
                 FLASH_ACR_LATENCY_3WS;

    /* 4. Bus prescalers: AHB /1, APB1 /2, APB2 /1. */
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2)) |
                RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV1;

    /* 5. PLL: source HSE, M=25, N=192, P=2 (00), Q=4. */
    RCC->PLLCFGR = (25u << RCC_PLLCFGR_PLLM_Pos) |
                   (192u << RCC_PLLCFGR_PLLN_Pos) |
                   (0u << RCC_PLLCFGR_PLLP_Pos) |
                   (4u << RCC_PLLCFGR_PLLQ_Pos) |
                   RCC_PLLCFGR_PLLSRC_HSE;

    /* 6. Enable PLL and wait for lock. */
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {
    }

    /* 7. Switch SYSCLK to the PLL and wait until it is selected. */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }

    SystemCoreClock = SYSCLK_HZ;
}
