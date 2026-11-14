/*
 * Linker script for STM32F411CEU6 (Blackpill) WITH the ADEPCUR-BOOT bootloader.
 *
 *   0x08000000  bootloader (sector 0, 16 KB)  -- ADEPCUR-BOOT, never overwritten by an update
 *   0x08004000  app descriptor (16 B, written by the bootloader after a verified update)
 *   0x08004200  this app (vector table must be 0x200-aligned for VTOR)
 * Symbol names match the CMSIS/ST gcc startup file (startup_stm32f411xe.s).
 */

ENTRY(Reset_Handler)

/* Top of stack = end of RAM. */
_estack = ORIGIN(RAM) + LENGTH(RAM);

_Min_Heap_Size  = 0x200;   /* required amount of heap  (newlib sbrk) */
_Min_Stack_Size = 0x400;   /* required amount of stack               */

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08004200, LENGTH = 0x7BE00
    RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 128K
}

INCLUDE STM32F411_sections.ld
