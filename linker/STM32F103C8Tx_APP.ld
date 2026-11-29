/*
 * Linker script for the Blue Pill (STM32F103C8T6 / CKS32F103C8T6) WITH the
 * ADEPCUR-BOOT bootloader (ports/bluepill).
 *
 *   0x08000000  bootloader (16 KB)     -- never overwritten by an update
 *   0x08004000  app descriptor (16 B, written by the bootloader after a verified update)
 *   0x08004200  this app (vector table must be 0x200-aligned for VTOR)
 *   0x08010000  end of the 64 KB flash
 *
 * Same app address as the Blackpill on purpose: ADEPCUR-ESP's /update/blackpill
 * checks images against 0x08004200, so it works with either board unchanged.
 */

ENTRY(Reset_Handler)

_estack = ORIGIN(RAM) + LENGTH(RAM);

_Min_Heap_Size  = 0x200;   /* newlib sbrk */
_Min_Stack_Size = 0x400;   /* MSP: startup + interrupts */

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08004200, LENGTH = 0xBE00
    RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 20K
}

INCLUDE STM32F411_sections.ld
