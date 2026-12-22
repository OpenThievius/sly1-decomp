// SPDX-License-Identifier: CC0-1.0
// What a failed allocation throws. src/sdk/new_handler.cpp holds the vtable and the inline members'
// out-of-line copies.
#ifndef NEW_H
#define NEW_H
#pragma interface

#include "exception.h"

class bad_alloc : public exception {
public:
    virtual const char* what() const { return "bad_alloc"; }
};

#endif
