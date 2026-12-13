// SPDX-License-Identifier: CC0-1.0
// Class 0x66 (descriptor g_idLinkedObjectClass, 0x340 bytes), a placed object (class 0x02) that follows
// another object it names by id. Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
//
// Fields follow the parent's 0x2D0 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef ID_LINKED_OBJECT_H
#define ID_LINKED_OBJECT_H

#include "placed_object.h"
#include "shapes.h"

// 0x66: SetObjectLinkId sets the id: it lets go of the old link (DestroyStateWalker), looks the id
// up (FindFirstObjectById with 0x101) and links to what it finds (CreateStateWalker).
struct StateWalker;
struct IdLinkedObject : PlacedObject {
    union {
        u32 color;          // 0x2D0: 0x80808080 at set-up (InitIdLinkedObject)
        Rgba4 colorBytes;   // 0x2D0: the same color by channel, as a caption step copies it to the
                            //       Binocucom screen's text color when the object speaks (StartSequenceStep)
    };
    f32 arcZoom;            // 0x2D4: 0.5 at set-up; the camera zoom a caption arc draws it at (QueueArcDraw)
    f32 closeUpDistance;    // 0x2D8: 400.0 at set-up; the depth a caption arc unprojects its box point at
                            //       (QueueArcDraw); 4/9 of it is how far the camera stands from
                            //       it in a caption close-up (UpdateTargetCameraController's mode 4,
                            //       where it is an arc's target, a caption speaker [inference])
    f32 arcBoxU;            // 0x2DC: 0.5 at set-up; where across the arc's box it stands, 0 to 1 (QueueArcDraw);
                            //       the hacking avatar drives it by the stick
    f32 arcBoxV;            // 0x2E0: 0.5 at set-up; and down the box (QueueArcDraw)
    u8 pad2E4[0x2F0 - 0x2E4];
    Vec4 arcOffset;         // 0x2F0: (0, 0, 50) at set-up; its offset in the camera's frame in an arc (QueueArcDraw)
    Vec4 arcPoint;          // 0x300: (100, 80, 50) at set-up; its point in the arc's special object's frame (QueueArcDraw)
    Vec4 closeUpOffset;     // 0x310: added to the close-up camera's point (mode 4)
    f32 closeUpScreenX;     // 0x320: 0.3 at set-up; where it sits across the close-up's screen
                            //       (0 left, 1 right: the view turns by twice it less one)
    f32 closeUpScreenY;     // 0x324: 0.5 at set-up; and up the screen
    f32 closeUpRoll;        // 0x328: the close-up camera's roll about its forward axis
    s32 linkId;             // 0x32C
    BaseObject* linkTarget; // 0x330: what FindFirstObjectById returns for linkId
    StateWalker* link;      // 0x334: what CreateStateWalker returns, 0 for none
    u8 pad338[0x340 - 0x338];
};

typedef char check_IdLinkedObject[sizeof(IdLinkedObject) == 0x340 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void InitIdLinkedObject(IdLinkedObject* self);                        // class 0x66's init method
void StartIdLinkedObject(IdLinkedObject* self);                       // class 0x66's start method
void SetObjectLinkId(IdLinkedObject* self, s32 id);                   // sets linkId (called by the start method)

#endif
