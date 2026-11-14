#ifndef BOARD_MCU_H
#define BOARD_MCU_H

/*
 * Header CMSIS del microcontrolador de la placa elegida en CMake (-DBOARD=...):
 *   blackpill  STM32F411CE (Cortex-M4F)            -> stm32f4xx.h
 *   bluepill   STM32F103C8 / clones CKS32, CS32...  -> stm32f1xx.h  (BOARD_BLUEPILL)
 * Todo el código de src/ incluye este archivo en lugar del header del chip.
 */
#if defined(BOARD_BLUEPILL)
#include "stm32f1xx.h"
#else
#include "stm32f4xx.h"
#endif

#endif /* BOARD_MCU_H */
