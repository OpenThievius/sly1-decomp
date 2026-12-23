// SPDX-License-Identifier: CC0-1.0
// ScopeMarker: an object with a destructor that does nothing.
#ifndef SCOPE_MARKER_H
#define SCOPE_MARKER_H

struct ScopeMarker {
    ~ScopeMarker() {}
};

#endif
