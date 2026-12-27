/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's classes of characters (isalpha and its kind). */
#include "common.h"
#include "char_class.h"

/* The table's entries. */
#define C CHAR_CLASS_CONTROL
#define S (CHAR_CLASS_CONTROL | CHAR_CLASS_SPACE)
#define P CHAR_CLASS_PUNCTUATION
#define D CHAR_CLASS_DIGIT
#define UX (CHAR_CLASS_UPPER | CHAR_CLASS_HEX_LETTER)
#define U CHAR_CLASS_UPPER
#define LX (CHAR_CLASS_LOWER | CHAR_CLASS_HEX_LETTER)
#define L CHAR_CLASS_LOWER

/* The class bits of the end-of-file value, -1, and then of each character. */
const u8 g_charClassTable[1 + 256] = {
    0,
    C, C, C, C, C, C, C, C, C, S, S, S, S, S, C, C,
    C, C, C, C, C, C, C, C, C, C, C, C, C, C, C, C,
    CHAR_CLASS_SPACE | CHAR_CLASS_BLANK, P, P, P, P, P, P, P, P, P, P, P, P, P, P, P,
    D, D, D, D, D, D, D, D, D, D, P, P, P, P, P, P,
    P, UX, UX, UX, UX, UX, UX, U, U, U, U, U, U, U, U, U,
    U, U, U, U, U, U, U, U, U, U, U, P, P, P, P, P,
    P, LX, LX, LX, LX, LX, LX, L, L, L, L, L, L, L, L, L,
    L, L, L, L, L, L, L, L, L, L, L, P, P, P, P, C,
};
