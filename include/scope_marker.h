// SPDX-License-Identifier: CC0-1.0
// An object of a class whose destructor emits no code. Written for this project.
// An unread object kept on the stack frame of a few functions: UpdateChickenFleeGoal,
// GatherCollidersInBox, GatherCollidersInSphere, GatherObjectsWithId and CollideColliderParts.
// Its class is unknown, plausibly a scope object whose body is compiled out in release builds.
#ifndef SCOPE_MARKER_H
#define SCOPE_MARKER_H

struct ScopeMarker {
    ~ScopeMarker() {}
};

#endif
