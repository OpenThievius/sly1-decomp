// SPDX-License-Identifier: CC0-1.0
// Class ids of config/us/classes.tsv, as IsObjectOfKind and the class descriptors take them.
#ifndef CLASS_ID_H
#define CLASS_ID_H

enum ClassId {
    CLASS_PLACED_OBJECT = 0x02,         // placed_object.h
    CLASS_SWITCHED_COLLIDER = 0x05,     // Sly, the guards and the other bodies a pad or a brain drives (switched_collider.h)
    CLASS_PLAYER = 0x07,                // Sly
    CLASS_AGENT = 0x08,                 // the guards and other agents (Agent, switched_collider.h)
    CLASS_PLAYER_LINKED_COLLIDER = 0x16, // a collider that stands for another object (PlayerLinkedCollider, switched_collider.h)
    CLASS_PLAYER_FLAGGED_COLLIDER = 0x21, // masked_collider.h; the base of the pooled holders (0x23)
    CLASS_TIMED_STATE_OBJECT = 0x27,    // timed_state_object.h
    CLASS_LISTED_COLLISION_PART = 0x3A, // a part that catches thrown pooled objects and holds up to heldLimit of them
    CLASS_CONTACT_LIST_GLIDER = 0x3D,   // a contact-list object that keeps a velocity of its own (child_group_object.h)
    CLASS_OBJECT_GATHERER = 0x41,       // the items a pooled holder aims at once Sly collects them
    CLASS_POOLED_OBJECT = 0x46,         // pooled_object.h
    CLASS_WORLD_LISTED_OBJECT = 0x4D,   // world_listed_object.h
    CLASS_EFFECT_SPAWNER = 0x50,        // effect_spawner.h
    CLASS_ON_OFF_OBJECT = 0x63,         // on_off_object.h
    CLASS_PATH_CURVE_OBJECT = 0x6E,     // path_curve_object.h
    CLASS_TARGET_CURVE = 0x6F,          // path_curve_object.h
    CLASS_TARGET_VECTOR = 0x70,         // a climbable taken with the cane (path_curve_object.h)
    CLASS_RAIL = 0x71,                  // path_curve_object.h
    CLASS_TRANSFORM_OBJECT = 0x73,      // a frame (transform_object.h)
    CLASS_ARRIVAL_POINT = 0x74,         // TransformSet (transform_object.h)
    CLASS_HOOK = 0x76,                  // transform_object.h
    CLASS_FLAG_SHAPE = 0x7B,            // g_flagShapeObjectClass: a flagged object's trigger shape (flagged_object.h)
    CLASS_POINT_OBJECT = 0x7E,          // point_object.h
    CLASS_TARGET_POINT = 0x7F,          // point_object.h
    CLASS_LISTED_POINT_OBJECT = 0x81,   // point_object.h
    CLASS_ANIMATION = 0x83,             // animation.h
    CLASS_BLEND_ANIMATION = 0x84,       // a RuntimeAnimation mixing several animations (BuildCombinedBlendAnimation)
};

// BaseObjectDescriptor::flags bit: the class is a placed object (class 0x02 or one derived from it).
#define CLASS_FLAG_PLACED_OBJECT 0x1
// BaseObjectDescriptor::flags bit: the class is a collider (class 0x03 or one derived from it).
#define CLASS_FLAG_COLLIDER 0x2
// BaseObjectDescriptor::flags bit: the class is a switched collider (class 0x05 or one derived from it).
#define CLASS_FLAG_SWITCHED_COLLIDER 0x8
// BaseObjectDescriptor::flags bit: the class is a child group (class 0x3B or one derived from it, to 0x3F).
#define CLASS_FLAG_CHILD_GROUP 0x20

#endif
