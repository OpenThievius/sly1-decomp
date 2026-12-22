// SPDX-License-Identifier: CC0-1.0
#ifndef DEBUG_ASSERT_H
#define DEBUG_ASSERT_H

// Checks a condition in a debug build; in this one it compiles to nothing.
#define ASSERT(cond) do { } while (0)

#endif
