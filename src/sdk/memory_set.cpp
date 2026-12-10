// SPDX-License-Identifier: CC0-1.0
// The C library's memory fill (memset in layout/us/libcalls.tsv), its own object from 0x1F5C0C
// to 0x1F5CCC, padded to 0x1F5CD0 where the next object starts on 8 (layout/us/files.tsv): one
// original assembly function (layout/us/original_asm.tsv), word for word a member of the
// toolchain's libc.a assembled from a .S source. No data of its own.
#include "asm_func.h"

ASM_FUNC(func_001F5C0C);
