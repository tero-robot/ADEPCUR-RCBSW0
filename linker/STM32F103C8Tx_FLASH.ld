/*
 * Linker script for the Blue Pill (STM32F103C8T6 / CKS32F103C8T6) WITHOUT the
 * bootloader: app at 0x08000000 (-DUSE_BOOTLOADER=OFF), flashed with ST-Link.
 */

ENTRY(Reset_Handler)

_estack = ORIGIN(RAM) + LENGTH(RAM);

_Min_Heap_Size  = 0x200;
_Min_Stack_Size = 0x400;

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 64K
    RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 20K
}

/* The section layout is generic Cortex-M, shared with the Blackpill scripts. */
INCLUDE STM32F411_sections.ld
