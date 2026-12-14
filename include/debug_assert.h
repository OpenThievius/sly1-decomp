// SPDX-License-Identifier: CC0-1.0
#ifndef DEBUG_ASSERT_H
#define DEBUG_ASSERT_H

// The assertion macro of a debug build, as the release build compiles it: nothing, in the form a
// statement macro takes. Written for this project; the name is our own.
#define ASSERT(cond) do { } while (0)

#endif
