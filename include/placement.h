// SPDX-License-Identifier: CC0-1.0
// The placement new: constructs an object in memory the caller has.
#ifndef PLACEMENT_H
#define PLACEMENT_H

typedef unsigned int size_t;

inline void* operator new(size_t, void* place) throw() { return place; }

#endif
