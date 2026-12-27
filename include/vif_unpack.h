// SPDX-License-Identifier: CC0-1.0
// ReserveVifUnpack for data of any type.
#ifndef VIF_UNPACK_H
#define VIF_UNPACK_H

#include "common.h"
#include "packet_writer.h"
#include "functions/vif_writer.h"

// Appends a VIF UNPACK code and gives the address of the data reserved for it as the type the caller
// writes there.
template <class T>
static inline void ReserveVifUnpack(VifWriter* self, s32 format, s32 count, s32 address, s32* outSize, T** outData)
{
    ReserveVifUnpack(self, format, count, address, outSize, (u8**)outData);
}

#endif
