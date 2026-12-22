// SPDX-License-Identifier: CC0-1.0
// Original assembly at its place in a whole file (matching/layout/us/files.tsv). Written for this project.
// Some functions were not made from C (matching/docs/ASM_CLASSIFICATION.md), but the original file
// held them between its C functions: `ASM_FUNC(func_X);` at file scope, in retail's order, marks
// hand-written assembly, and `LINKER_REMNANT(func_X);` the bytes the linker left of a stripped
// function. This is not inline assembly in a function.
//
// The build of the game (docs/BUILDING.md) takes no code from a disassembly: there both markers are
// empty. The hand-written functions are defined instead by the files of src/asm/
// (matching/config/asm_files.tsv), and the linker's remnants, which nothing reaches, are left out.
//
// The matching build (matching/README.md) defines SLY1_MATCHING as the version's key: there each
// marker includes its function from the disassembly of your disc, which matching/tools/asm_func.py
// writes before compiling, so that the whole file's object holds it at its place and the build is
// retail's byte for byte. INCLUDE_ASM marks a function of the file's range whose C does not match yet, included
// the same way until it does; it counts as unmatched (matching/tools/verify.py,
// matching/tools/progress.py), and the build of the game cannot build it.
#ifndef ASM_FUNC_H
#define ASM_FUNC_H

#ifdef SLY1_MATCHING

// SLY1_MATCHING is the version's key (us, eu): each version's functions come from its own
// disassembly, matching/build/<version>/asm_func/.
#define SLY1_ASM_KEY_(KEY) #KEY
#define SLY1_ASM_KEY(KEY) SLY1_ASM_KEY_(KEY)
#define SLY1_ASM_DIR "matching/build/" SLY1_ASM_KEY(SLY1_MATCHING) "/asm_func/"

#define INCLUDE_ASM(NAME)                                                                   \
    __asm__(".section .text\n\t.set noat\n\t.set noreorder\n\t.include \"" SLY1_ASM_DIR #NAME \
            ".s\"\n\t.set reorder\n\t.set at")

// The same inclusion, for the two kinds of function that are final source, never replaced by C
// (matching/layout/us/original_asm.tsv): ASM_FUNC for hand-written assembly, LINKER_REMNANT for the bytes
// the linker left of a stripped function. INCLUDE_ASM itself then always means a function still to
// match; matching/tools/verify.py checks that each marker agrees with the classification.
#define ASM_FUNC(NAME) INCLUDE_ASM(NAME)

#define LINKER_REMNANT(NAME) INCLUDE_ASM(NAME)

// A remnant that sits, in retail, between the static initializer GCC generates at the end of a
// file and its _GLOBAL_$I$ (the linker left it of a function written out there). GCC emits a
// file-scope asm where it reads it, before those two, so matching/tools/mcompile.py moves a block marked
// this way to just before _GLOBAL_$I$.
#define LINKER_REMNANT_AFTER_INIT(NAME)                                                     \
    __asm__("# linker remnant\n\t.section .text\n\t.set noat\n\t.set noreorder\n\t.include \"" SLY1_ASM_DIR \
            #NAME ".s\"\n\t.set reorder\n\t.set at")

// The read-only data at a label that only original assembly uses (a jump table into an assembly
// function, a constant it loads), included in the whole file's .rodata in retail's order.
// The same for a .data label that only original assembly (or a function not matched yet) uses.
#define INCLUDE_DATA(LABEL)                                                                  \
    __asm__(".section .data\n\t.include \"" SLY1_ASM_DIR #LABEL ".s\"\n\t.previous")

#define INCLUDE_RODATA(LABEL)                                                                \
    __asm__(".section .rodata\n\t.include \"" SLY1_ASM_DIR #LABEL ".s\"\n\t.previous")

#else

#define ASM_FUNC(NAME) __asm__("")
#define LINKER_REMNANT(NAME) __asm__("")
#define LINKER_REMNANT_AFTER_INIT(NAME) __asm__("")

#endif

#endif
