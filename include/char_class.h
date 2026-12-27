// SPDX-License-Identifier: CC0-1.0
// The classes of the characters, a byte of flags for each. The table begins with an entry for -1: a
// character's is (g_charClassTable + 1)[ch].
#ifndef CHAR_CLASS_H
#define CHAR_CLASS_H

#include "common.h"
#include "functions/char_class_table.h"

enum CharClassFlag {
    CHAR_CLASS_UPPER = 0x01,        // A to Z
    CHAR_CLASS_LOWER = 0x02,        // a to z
    CHAR_CLASS_DIGIT = 0x04,        // 0 to 9
    CHAR_CLASS_SPACE = 0x08,        // tab, line feed, vertical tab, form feed, carriage return, space
    CHAR_CLASS_PUNCTUATION = 0x10,  // what else is printed, but for the space
    CHAR_CLASS_CONTROL = 0x20,      // the control characters
    CHAR_CLASS_HEX_LETTER = 0x40,   // A to F, a to f
    CHAR_CLASS_BLANK = 0x80         // space
};

// What a letter's lower case and upper case differ by.
#define CHAR_CASE_OFFSET 0x20

// Returns which of some classes a character (or -1) is of, as their bits: zero for none.
static inline s32 HasCharClass(s32 ch, s32 classes)
{
    return (g_charClassTable + 1)[ch] & classes;
}

#endif
