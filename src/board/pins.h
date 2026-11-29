#ifndef BOARD_PINS_H
#define BOARD_PINS_H

/*
 * Configuración de pines del STM32F103 (Blue Pill). En el F1 cada pin se
 * configura con 4 bits en GPIOx->CRL (pines 0..7) o CRH (8..15):
 * CNF[1:0] MODE[1:0]. En el F411 no hace falta (usa MODER/AFR directamente).
 */
#if defined(BOARD_BLUEPILL)

#include "board/mcu.h"

#define PIN_OUT_PP   0x2u   /* salida push-pull, 2 MHz              */
#define PIN_AF_PP    0xBu   /* función alternativa push-pull, 50 MHz */
#define PIN_IN_PULL  0x8u   /* entrada con pull (ODR=1 sube, 0 baja) */

static inline void pin_cfg(GPIO_TypeDef *g, uint32_t pin, uint32_t cfg)
{
    volatile uint32_t *cr = (pin < 8u) ? &g->CRL : &g->CRH;
    const uint32_t sh = (pin & 7u) * 4u;
    *cr = (*cr & ~(0xFu << sh)) | (cfg << sh);
}

#endif /* BOARD_BLUEPILL */

#endif /* BOARD_PINS_H */
