// SPDX-License-Identifier: CC0-1.0
// The C library functions the game calls by their standard names.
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
