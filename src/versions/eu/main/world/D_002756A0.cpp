// SPDX-License-Identifier: CC0-1.0
// PAL: the range is the pair CreateConeVolumes passes, and the zero key record GetLoadedKeyRecord
// (0x1DE018) returns for an id of 14 or more follows it, data only PAL has; the zeros after it are
// the clip planes' alignment.
#include "key_record.h"
f32 g_coneVolumeMode3Range[2] = { 500.0f, 2500.0f };
KeyRecord g_emptyKeyRecord = { 0 };
