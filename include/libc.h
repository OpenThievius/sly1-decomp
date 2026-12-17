// SPDX-License-Identifier: CC0-1.0
// The C library functions the game calls by their standard names, which the old compiler treats as
// its builtins: strcpy of a constant string is copied in place, abs is computed in place.
#ifndef LIBC_H
#define LIBC_H

#ifdef __cplusplus
extern "C" {
#endif
char* strcpy(char* dest, const char* src);
int abs(int value);
#ifdef __cplusplus
}
#endif

#endif
