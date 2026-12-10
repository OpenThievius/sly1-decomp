// SPDX-License-Identifier: CC0-1.0
// An object of a class whose destructor emits no code. Written for this project.
// Some of retail's frames hold one unread slot of 1 to 4 bytes right after the function's
// aggregate locals and before its address-taken scalars and spills. An object of a class with a
// non-trivial destructor is addressable, so expand_decl gives it a stack slot even when it is
// empty and never read; nothing else of that size and kind fits (matching/docs/toolchain/alias-classes.md, "An object
// with a destructor keeps a slot"). The original's class is unknown, plausibly a scope object
// whose body is compiled out in release builds. Used only where a retail frame shows exactly
// this slot: UpdateChickenFleeGoal, GatherCollidersInBox, GatherCollidersInSphere, GatherObjectsByMode and CollideColliderParts (whose
// slot is at the bottom of the frame: matching/docs/toolchain/stack-slots.md, "A 4-byte slot nothing
// touches", says why a one-byte object whose address a destructor takes is homed at once).
#ifndef SCOPE_MARKER_H
#define SCOPE_MARKER_H

struct ScopeMarker {
    ~ScopeMarker() {}
};

#endif
