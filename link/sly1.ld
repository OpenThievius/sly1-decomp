/* SPDX-License-Identifier: CC0-1.0 */
/* The game's executable, from the program's base address: the code, the VU microprograms
   (src/vu/), the read-only data, the data, the C++ exception tables and .bss, one after another,
   each object's sections in the order link/<version>.txt gives. Above .bss lies the main
   thread's stack; the heap starts where the stack ends. Both versions link with this script. */

INCLUDE aliases.ld

ENTRY(EnterProgram)

PHDRS
{
    image PT_LOAD FLAGS(7);
}

SECTIONS
{
    . = 0x100000;
    .text : { *(.text) } :image
    .vutext ALIGN(16) : { *(.vutext) } :image
    .rodata ALIGN(128) : { *(.rodata) } :image
    .data ALIGN(128) : { *(.data) } :image
    .gcc_except_table ALIGN(128) : { *(.gcc_except_table) } :image
    .bss ALIGN(128) (NOLOAD) :
    {
        _bss_start = .;
        /* .scommon: ld's own section for the small common symbols, which would otherwise go after
           .bss, where the stack is. */
        *(.sbss) *(.bss) *(.scommon) *(COMMON)
    } :image
    /DISCARD/ : { *(.reginfo) *(.mdebug*) *(.pdr) *(.comment) *(.gnu.attributes) *(.MIPS.abiflags) }
}

/* What the program entry (src/asm/entry.cpp) clears and where it puts the main thread's stack:
   .bss from _bss_start, then the stack, on 128 bytes after it. The heap starts at its end. */
_stack = ALIGN(ADDR(.bss) + SIZEOF(.bss), 128);
_stack_size = 0x20000;
_end = _stack + _stack_size;
g_heapBase = _end;
g_heapBaseRoundUp = _end + 0xF;

/* The value $gp holds (EnterProgram): 0x7FF0 past the start of .bss, as the toolchain's
   start-up sets it. */
g_globalPointer = _bss_start + 0x7FF0;

/* The game's four checks of its own code (VerifyCodeChecksum, the movie player, the
   CodeChecksum object and StepMemoryChecksum) each read a CRC-32 from a fixed start in the code
   to the end of its word of g_codeChecksumWords; the length each reads is the address of its
   symbol here. tools/checksums.py writes the words after the link. */
g_codeChecksumSize = g_codeChecksumWords + 0x4 - 0x100000;
g_movieChecksumLength = g_codeChecksumWords + 0x8 - 0x100010;
g_codeChecksumLength = g_codeChecksumWords + 0xC - 0x100018;
g_memoryChecksumLength = g_codeChecksumWords + 0x10 - 0x100004;
