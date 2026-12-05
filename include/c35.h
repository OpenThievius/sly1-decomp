// SPDX-License-Identifier: CC0-1.0
// Class 0x35 (descriptor D_002198F0, 0x550 bytes): a plain 0x03 object that adds no field of its
// own; its only own method is slot 37 (DrawC35Collider), which calls DrawCollider and takes no
// object. Written for this project from what retail's code does (config/us/classes.tsv).
#ifndef C35_H
#define C35_H

#include "collider.h"

struct C35 : Collider {
};

typedef char check_C35[sizeof(C35) == 0x550 ? 1 : -1];

#endif
