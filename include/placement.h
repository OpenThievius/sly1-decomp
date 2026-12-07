// SPDX-License-Identifier: CC0-1.0
// Placement allocation: the memory is given. Written for this project.
#ifndef PLACEMENT_H
#define PLACEMENT_H

typedef unsigned int size_t;

inline void* operator new(size_t, void* place) throw() { return place; }

#endif
