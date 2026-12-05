// SPDX-License-Identifier: CC0-1.0
// The character class table's bits (g_charClassFlags, one byte per character; PAL's table is
// D_eu_0024FB49): text_format.cpp's case and digit tests, screen_element.cpp's number parsing.
#ifndef CHAR_CLASS_H
#define CHAR_CLASS_H

enum CharClassFlag {
    CHAR_CLASS_UPPER = 1,   // an upper-case letter
    CHAR_CLASS_LOWER = 2,   // a lower-case letter
    CHAR_CLASS_DIGIT = 4,   // a decimal digit
    CHAR_CLASS_SPACE = 8,   // white space
};

// What upper and lower case letters differ by.
#define CHAR_CASE_OFFSET 0x20

#endif
