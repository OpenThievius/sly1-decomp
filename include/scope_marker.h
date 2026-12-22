// SPDX-License-Identifier: CC0-1.0
// ScopeMarker: marks a block for a debug build's profiler; it does nothing in a release build.
#ifndef SCOPE_MARKER_H
#define SCOPE_MARKER_H

struct ScopeMarker {
    ~ScopeMarker() {}
};

#endif
