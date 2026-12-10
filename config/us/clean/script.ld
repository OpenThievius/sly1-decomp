/* SPDX-License-Identifier: CC0-1.0 */
/* Written by tools/clean_layout.py from splat's linker script (docs/CLEAN_BUILD.md). */
SECTIONS
{
    HIDDEN(__romPos = 0);
    elf_header_ROM_START = __romPos;
    elf_header_VRAM = ADDR(.elf_header);
    .elf_header : AT(elf_header_ROM_START)
    {
        FILL(0x00000000);
        elf_header_DATA_START = .;
        build/us/asm/us/data/elf_header.s.o(.data);
        elf_header_DATA_END = .;
        elf_header_DATA_SIZE = ABSOLUTE(elf_header_DATA_END - elf_header_DATA_START);
    }
    __romPos += SIZEOF(.elf_header);
    elf_header_ROM_END = __romPos;
    elf_header_VRAM_END = .;

    text_ROM_START = __romPos;
    text_VRAM = ADDR(.text);
    .text 0x100000 : AT(text_ROM_START)
    {
        FILL(0x00000000);
        text_TEXT_START = .;
        build/us/asm/us/text.s.o(.text);
        . = ALIGN(., 16);
        text_TEXT_END = .;
        text_TEXT_SIZE = ABSOLUTE(text_TEXT_END - text_TEXT_START);
        text_RODATA_START = .;
        build/us/asm/us/text.s.o(.rodata);
        . = ALIGN(., 16);
        text_RODATA_END = .;
        text_RODATA_SIZE = ABSOLUTE(text_RODATA_END - text_RODATA_START);
        text_DATA_START = .;
        build/us/asm/us/text.s.o(.data);
        . = ALIGN(., 16);
        text_DATA_END = .;
        text_DATA_SIZE = ABSOLUTE(text_DATA_END - text_DATA_START);
    }
    text_bss_VRAM = ADDR(.text_bss);
    .text_bss (NOLOAD) :
    {
        FILL(0x00000000);
        text_BSS_START = .;
        build/us/asm/us/text.s.o(.bss);
        . = ALIGN(., 16);
        text_BSS_END = .;
        text_BSS_SIZE = ABSOLUTE(text_BSS_END - text_BSS_START);
    }
    __romPos += SIZEOF(.text);
    __romPos = ALIGN(__romPos, 16);
    . = ALIGN(., 16);
    text_ROM_END = __romPos;
    text_VRAM_END = .;

    vutext_ROM_START = __romPos;
    vutext_VRAM = ADDR(.vutext);
    .vutext 0x211E10 : AT(vutext_ROM_START)
    {
        FILL(0x00000000);
        vutext_DATA_START = .;
        build/us/assets/us/vutext.bin.o(.data);
        . = ALIGN(., 16);
        vutext_DATA_END = .;
        vutext_DATA_SIZE = ABSOLUTE(vutext_DATA_END - vutext_DATA_START);
    }
    __romPos += SIZEOF(.vutext);
    __romPos = ALIGN(__romPos, 16);
    . = ALIGN(., 16);
    vutext_ROM_END = __romPos;
    vutext_VRAM_END = .;

    main_ROM_START = __romPos;
    main_VRAM = ADDR(.main);
    .main 0x217380 : AT(main_ROM_START)
    {
        FILL(0x00000000);
        main_RODATA_START = .;
        build/us/asm/us/data/rodata.rodata.s.o(.rodata);
        . = ALIGN(., 16);
        main_RODATA_END = .;
        main_RODATA_SIZE = ABSOLUTE(main_RODATA_END - main_RODATA_START);
        main_DATA_START = .;
        build/us/asm/us/data/data.data.s.o(.data);
        build/us/assets/us/gcc_except_table.bin.o(.data);
        . = ALIGN(., 16);
        main_DATA_END = .;
        main_DATA_SIZE = ABSOLUTE(main_DATA_END - main_DATA_START);
    }
    main_bss_VRAM = ADDR(.main_bss);
    .main_bss (NOLOAD) :
    {
        FILL(0x00000000);
        main_BSS_START = .;
        build/us/asm/us/data/bss.bss.s.o(.bss);
        . = ALIGN(., 16);
        main_BSS_END = .;
        main_BSS_SIZE = ABSOLUTE(main_BSS_END - main_BSS_START);
    }
    __romPos += SIZEOF(.main);
    __romPos = ALIGN(__romPos, 16);
    . = ALIGN(., 16);
    main_ROM_END = __romPos;
    main_VRAM_END = .;

    elf_tail_ROM_START = __romPos;
    elf_tail_VRAM = ADDR(.elf_tail);
    .elf_tail : AT(elf_tail_ROM_START)
    {
        FILL(0x00000000);
        elf_tail_DATA_START = .;
        build/us/asm/us/data/elf_tail.s.o(.data);
        elf_tail_DATA_END = .;
        elf_tail_DATA_SIZE = ABSOLUTE(elf_tail_DATA_END - elf_tail_DATA_START);
    }
    __romPos += SIZEOF(.elf_tail);
    elf_tail_ROM_END = __romPos;
    elf_tail_VRAM_END = .;

    /DISCARD/ :
    {
        *(*);
    }
}
