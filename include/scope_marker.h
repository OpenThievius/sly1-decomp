// SPDX-License-Identifier: CC0-1.0
// A scope object that does nothing in this build: UpdateChickenFleeGoal, GatherCollidersInBox,
// GatherCollidersInSphere, GatherObjectsWithId and CollideColliderParts each declare one for a
// block, and nothing reads it. Plausibly a debug or profiling scope whose body release builds leave
// out.
#ifndef SCOPE_MARKER_H
#define SCOPE_MARKER_H

struct ScopeMarker {
    ~ScopeMarker() {}
};

#endif
