// SPDX-License-Identifier: CC0-1.0
// The classes of the characters, a byte of flags for each. The table begins with an entry for -1: a
// character's is (g_charClassTable + 1)[ch].
#ifndef CHAR_CLASS_H
#define CHAR_CLASS_H

enum CharClassFlag {
    CHAR_CLASS_UPPER = 1,   // an upper-case letter
    CHAR_CLASS_LOWER = 2,   // a lower-case letter
    CHAR_CLASS_DIGIT = 4,   // a decimal digit
    CHAR_CLASS_SPACE = 8    // white space
};

// What a letter's lower case and upper case differ by.
#define CHAR_CASE_OFFSET 0x20

#endif
