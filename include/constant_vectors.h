// SPDX-License-Identifier: CC0-1.0
// The constant vectors as values for static initializers.
#ifndef CONSTANT_VECTORS_H
#define CONSTANT_VECTORS_H

#include "placed_object.h"
#include "functions/global_tables.h"

inline const Vec4& UnitXVector() { return g_unitXVector; }
inline const Vec4& UnitZVector() { return g_unitZVector; }

#endif
