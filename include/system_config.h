// SPDX-License-Identifier: CC0-1.0
// The console's settings, made in its own menu, as the kernel gives and takes them (ReadSystemConfig,
// WriteSystemConfig). C and C++.
#ifndef SYSTEM_CONFIG_H
#define SYSTEM_CONFIG_H

#include "common.h"

typedef struct SystemConfig {
    u32 reserved0 : 4;
    u32 oldLanguage : 1;    // the language in format 0: 0 or 1
    u32 reserved5 : 8;
    u32 format : 3;         // 0 on the oldest consoles, whose kernel keeps none of the fields from here on
    u32 language : 5;
    u32 reserved21 : 11;
} SystemConfig;

#endif
