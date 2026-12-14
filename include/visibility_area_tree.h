// SPDX-License-Identifier: CC0-1.0
// Class 0x86 (descriptor g_visibilityAreaTreeClass, 0x44 bytes), a direct child of 0x01: the
// level's visibility areas. It holds a tree of planes (a BSP tree) whose leaves are masks of area
// bits, and a table with a mask for each area bit. The camera keeps the mask of the leaf it is in
// (UpdateCameraLocation, LookupVisibilityTreeLeaf, Camera::areaMask); placed objects, pickups,
// security devices and lights get the masks of the leaves their bounding sphere reaches, each
// widened through the table (QueryVisibilityAreaMask, PlacedObject::visibilityMask, Light::mask),
// and an object that culls by area is drawn only while its mask holds every bit of the camera's,
// (visibilityMask & areaMask) == areaMask (ApplyPlacedObjectTransform). Written for this project
// from what the game's code does. Fields follow the parent's 0x34 bytes; pads keep each at its
// offset.
#ifndef VISIBILITY_AREA_TREE_H
#define VISIBILITY_AREA_TREE_H

#include "base_object.h"

struct BufferedStream;
struct PlaneNode;       // plane_node.h

// 0x86: registers itself as its world's tree (InitVisibilityAreaTree) and loads the plane tree and
// the area table (LoadVisibilityAreaTree).
struct VisibilityAreaTree : BaseObject {
    s32 itemCount;          // 0x34: the number of plane nodes ReadPlaneTree read
    PlaneNode* root;        // 0x38: the plane tree's nodes, the first its root (ReadPlaneTree); QueryVisibilityTreeMask and LookupVisibilityTreeLeaf walk it from there
    s32 valueCount;         // 0x3C: the number of entries in the area table, one for each area bit
    s32* values;            // 0x40: the area table, one mask for each area bit: ExpandMaskThroughTable ANDs together
                            // those of a leaf's bits and adds the result to the leaf's mask
};

typedef char check_VisibilityAreaTree[sizeof(VisibilityAreaTree) == 0x44 ? 1 : -1];

void InitVisibilityAreaTree(VisibilityAreaTree* self);                 // init
void LoadVisibilityAreaTree(VisibilityAreaTree* self, BufferedStream* stream); // load

#endif
