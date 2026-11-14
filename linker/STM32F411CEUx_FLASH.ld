/*
 * Linker script for STM32F411CEU6 (Blackpill): 512 KB flash, 128 KB SRAM.
 * Symbol names match the CMSIS/ST gcc startup file (startup_stm32f411xe.s).
 */

ENTRY(Reset_Handler)

/* Top of stack = end of RAM. */
_estack = ORIGIN(RAM) + LENGTH(RAM);

_Min_Heap_Size  = 0x200;   /* required amount of heap  (newlib sbrk) */
_Min_Stack_Size = 0x400;   /* required amount of stack               */

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 512K
    RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 128K
}

INCLUDE STM32F411_sections.ld
