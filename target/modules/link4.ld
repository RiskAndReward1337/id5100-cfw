OUTPUT_FORMAT("elf32-rx-be-ns")
OUTPUT_ARCH(rx)
ENTRY(_page)

/* link4 (notes/LINK.md "link4"): module.ld, but the DTC vector table base
 * (DTCVBR, 4 KB aligned) is the module base 0x1D000, so the TXI4 (232) word
 * sits at +3A0h. State fills the space below it; code follows. link4 keeps no
 * display shadow, so the image may run up to its transmit buffer at 0x1E448
 * (RAM map in notes/LINK.md "link4"). */
MEMORY
{
    MOD (rwx) : ORIGIN = 0x1d000, LENGTH = 0x1448
}

SECTIONS
{
    .modhdr 0x1d000 : { KEEP(*(.modhdr)) } > MOD
    ASSERT(SIZEOF(.modhdr) == 16, "link4 is an RMOD (page + tick) module")
    /* LONG(0) makes this PROGBITS, so .bss is zero-filled inside the image */
    .data : ALIGN(4) { LONG(0) *(.data .data.*) *(.bss .bss.* COMMON) . = ALIGN(4); } > MOD
    /* rx7's companion code and the constant section fill the rest below the
     * vector: the image is otherwise full up to the transmit buffer. */
    .lowtext : ALIGN(4) { *(LOWTEXT) *(C C.*) } > MOD
    ASSERT(. <= 0x1d3a0, "link4 state overlaps the TXI4 DTC vector at 0x1D3A0")
    .dtcv232 0x1d3a0 : { KEEP(*(.dtcv232)) } > MOD
    ASSERT(SIZEOF(.dtcv232) == 4, "missing TXI4 DTC vector")
    .text 0x1d3a4 : ALIGN(2) { *(.text .text.*) . = ALIGN(4); } > MOD
    .rodata : ALIGN(4) { *(.rodata .rodata.*) . = ALIGN(4); } > MOD
    __mod_end = .;
    ASSERT(__mod_end <= 0x1e448, "link4 overlaps its transmit buffer at 0x1E448")

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
