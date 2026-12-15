// SPDX-License-Identifier: CC0-1.0
// The attachments of a placed object (class 0x02, placed_object.h): a record that gives the
// object a position, an orientation and values of its own, or takes them from somewhere else
// (another object, a track of an animation, an aim). Written for this project from what
// the game's code does (docs/DISC.md "Objects").
//
// The records come from the world's pool at World::attachmentPool (CreatePoseSource takes one, stores the
// table at +0 and calls its init method; ReleasePoseSource, its release method, gives it back). An object keeps its
// attachments in the list at PlacedObject::attachments (the link at +8), and the ones that give its position
// and orientation in PlacedObject::positionAttachment and PlacedObject::orientationAttachment. Eight tables (g_ownerPoseSourceMethods ...) of ten slots make
// eight variants; they share this base, up to +0x17, and each adds fields from there.
// Every field line ends with its offset. The size of a record is the pool's, which no code here
// shows (the largest variant reaches 0xC8), so the variants have no sizeof check.
#ifndef ATTACHMENT_H
#define ATTACHMENT_H

#include "placed_object.h"
#include "shapes.h"   // Quad16
#include "value_range.h"
struct PlayingSound;    // playing_sound.h

struct Animation;     // an animation (animation.h)
struct AnimEvent;     // an animation event (animation.h)
struct QueuedCall;    // a callback record (queued_call.h)
struct Attachment;

// The table. getPos and getRot give the position and the orientation (each with a vector next
// to it), getValue a float and its slope, getMatrix a matrix, getIndexed a float by index.
struct AttachmentMethods {
    void (*init)(Attachment* self, PlacedObject* owner);                     // 0x00: set up for an owner
    void (*copy)(Attachment* self, Attachment* src);                         // 0x04: copy src's record, keeping the owner and the link
    void (*release)(Attachment* self, s32 flags);                            // 0x08: out of the owner's list, back to the pool
    void (*update)(Attachment* self, f32 dt);                                // 0x0C: every frame, when set (UpdatePlacedObject)
    void (*getPos)(Attachment* self, f32 t, Vec4* pos, Vec4* vec);           // 0x10
    void (*getRot)(Attachment* self, f32 t, Mat3* rot, Vec4* vec);           // 0x14
    void (*getValue)(Attachment* self, f32* value, f32* slope);              // 0x18
    void (*getMatrix)(Attachment* self, Mat3* out);                          // 0x1C
    f32 (*getIndexed)(Attachment* self, s32 index);                          // 0x20
    void* m9;                                                                // 0x24: slot 9, 0 in all eight tables (the seven AttachmentMethods of class_descriptors.cpp and g_aimPoseSourceBases.attachment) and never called
};

// The types of the table's slots, to define a table with.
typedef void (*AttachInit)(Attachment* self, PlacedObject* owner);
typedef void (*AttachCopy)(Attachment* self, Attachment* src);
typedef void (*AttachRelease)(Attachment* self, s32 flags);
typedef void (*AttachUpdate)(Attachment* self, f32 dt);
typedef void (*AttachGetPos)(Attachment* self, f32 t, Vec4* pos, Vec4* vec);
typedef void (*AttachGetRot)(Attachment* self, f32 t, Mat3* rot, Vec4* vec);
typedef void (*AttachGetValue)(Attachment* self, f32* value, f32* slope);
typedef void (*AttachGetMatrix)(Attachment* self, Mat3* out);
typedef f32 (*AttachGetIndexed)(Attachment* self, s32 index);

// The table of the attachments that take their pose from the owner itself (GetOwnerPosition,
// GetOwnerRotation, ...; class_descriptors.cpp defines it).
extern const AttachmentMethods g_ownerPoseSourceMethods;

// The link in the owner's list (an unaligned doubleword, as PlacedObject::activeRootLink and the others).
struct __attribute__((packed)) AttachmentListLink {
    Attachment* next;            // 0x00
    Attachment* prev;            // 0x04
};

struct Attachment {
    const AttachmentMethods* vt; // 0x00
    PlacedObject* owner;    // 0x04: set by the init method
    AttachmentListLink link; // 0x08: in PlacedObject::attachments
    s8 positionMode;        // 0x10: -1 unset; how the position is given (2, 3; 7 becomes 3, SettlePoseSourceModes)
    s8 rotationMode;        // 0x11: the same for the orientation (0 ends the chain of GetNextPoseSourceValue)
    s8 matrixMode;          // 0x12
    s8 valueMode;           // 0x13
    s32 key;                // 0x14: the list is kept in descending key order (InsertAttachment, SortAttachments)
};

// LinkRecord::flags: which parts LoadFollowRecord read from the stream, and LINK_RESOLVED once
// ResolveFollowRecordObjects has turned the stored ids into objects.
enum LinkRecordFlag {
    LINK_FIRST_OFFSET = 0x1,      // m[0] is a fixed rotation applied to the owner's pose
    LINK_SECOND_OFFSET = 0x2,     // m[1] is a fixed rotation applied to the pose and its offset
    LINK_FOLLOW_POSITION = 0x4,   // the owner's position sits in followed's frame, not its parent's
    LINK_FOLLOW_ROTATION = 0x8,   // the owner's rotation sits in followed's frame, not its parent's
    LINK_FOLLOWS_FRAME = 0xC,     // either of the two (followed is read by LoadFollowRecord)
    LINK_FOLLOW = 0x10,           // followed is constrained to (by index until resolved)
    LINK_TWO_SEGMENT_CHAIN = 0x20, // the owner poses a two-segment chain ending at chainEnd (angle)
    LINK_PAIR = 0x40,             // followed and second
    LINK_OWN_DRAW_QUADS = 0x80,   // the record keeps the draw matrix (quads; unscaleByParent read with it)
    LINK_RESOLVED = 0x8000,
};

// LinkRecord::linkFlags bits SolveTwoBoneChain reads (LINK_CHAIN_LIMIT_REACH is the one
// SetTurningColliderArmReachLimit toggles).
enum LinkChainFlag {
    LINK_CHAIN_FOLLOW_VELOCITY = 0x1, // also set the bones' spins from the target's motion
    LINK_CHAIN_LIMIT_REACH = 0x2,     // pull the end in when the target is out of reach
};

// The 0xC0-byte record the owner points to at PlacedObject::linkRecord (LoadFollowRecord reads it from the
// stream by the flag bits at +0xB0): two matrices, then either the objects it follows (ids until
// ResolveFollowRecordObjects resolves them) or, with flag 0x80, four quadwords of its own (DrawPlacedObject).
struct LinkRecord {
    union {
        u8 pad00[0x60];
        Mat3 m[2];         // 0x00: two matrices (flags 1 and 2), each the identity at first
    };
    union {
        Quad16 quads[4];      // 0x60: flag 0x80, given by DrawPlacedObject
        struct {
            Vec4 chainTarget;   // 0x60: flag 0x20: the point the chain's end reaches for, in the owner's frame
            Vec4 chainEndOffset; // 0x70: flag 0x20: the end's offset from the lower segment
        };
        struct {
            BaseObject* followed; // 0x60: the object followed (flags 4 and 8, 0x10, 0x40): the frame
                                  // flags 4 and 8 place the owner in (ApplyPlacedObjectTransform)
            BaseObject* second; // 0x64: the second one (flag 0x40); with flag 0x10 a mark instead,
                                // 1 while the owner's link constraint is due (ResolveFollowRecordObjects,
                                // ApplyPlacedObjectTransform set it, SolveTwoBoneChain clears it)
            u8 pad68[0x80 - 0x68]; // 0x68
            s32 linkParent;     // 0x80: the parent of chainEnd (flag 0x20)
            BaseObject* chainEnd; // 0x84: flag 0x20: the lower segment of the two-segment chain
                                  // SolveTwoBoneChain poses, under linkParent
            PlacedObject* chainTop; // 0x88: the ancestor the owner shares with linkParent, above the chain
            f32 initialAngle;   // 0x8C: the angle the link started at
            f32 angle;          // 0x90: EvaluateAngleBlendCurve
            f32 angleSlope;     // 0x94: copied with angle (CopyPlacedObjectFrame)
            s32 linkFlags;      // 0x98: 0 with flag 0x20 (LoadFollowRecord); bit 2 set or cleared by SetTurningColliderArmReachLimit when flags has 0x20
        };
    };
    s32 unscaleByParent;    // 0xA0: set, the owner's transform is unscaled by its parent's (ApplyPlacedObjectTransform)
    s32 hasDrawQuads;       // 0xA4: whether quads is set (DrawPlacedObject)
    u8 padA8[0xB0 - 0xA8];  // 0xA8
    s32 flags;              // 0xB0: the flags; bit 0x20 gives the value at +0x8C
};

// The player an animation track attachment follows (g_trackPoseSourceMethods): it holds the animation, a
// time and a speed, the attachment it drives (+0x28) and the list of the ones that follow it
// (+0x44). ApplyAnimationLoopMode keeps the time (+0x14) and the speed (+0x18) within the length.
// It is a 0xEC-byte record of the world's pool at World::animationPlayerPool (NewAnimationPlayer takes one,
// stores the table g_animationPlayerMethods at +0, makes the list at +0x44 with offset 0x20 and points +0x60
// at its own +0x64).
struct AnimationPlayer {
    const ClassHead* vt;    // 0x00: g_animationPlayerMethods
    u8 pad04[0x08 - 0x04];  // 0x04
    Animation* anim;        // 0x08: its tracks (Animation::tracks at +0x3C) are what the attachment follows
    BaseObject* object;     // 0x0C: an object NotifyAnimationPlayerCallbacks tells first (its send-notification method, BaseObjectDescriptor::sendNotification)
    f32 delay;              // 0x10: the time left before the player runs
    f32 time;               // 0x14
    f32 speed;              // 0x18
    f32 speedScale;         // 0x1C: a scale of the speed (SetAnimationPlayerSpeed, SetAnimationPlayerSpeedScale; CreateAnimationPlayer sets it)
    s32 nextEventIndex;     // 0x20: the next timed entry (RunSeekAnimationEvents, RunAnimationEvent)
    s8 padSelect;           // 0x24: SetAnimationPlayerPadSelect
    u8 pad25[0x28 - 0x25];  // 0x25
    Attachment* driven;     // 0x28
    AnimEvent* positionFalloff; // 0x2C: the drive event slowing the player by the driven object's distance (RunAnimationEvent)
    AnimEvent* rotationFalloff; // 0x30: the drive event slowing it by the driven object's angle (RunAnimationEvent)
    AnimationPlayer* next;  // 0x34: the link in World's list at 0x1B64 or 0x1B70 (offset 0x34, QueuePlayerEffectRingDraw)
    u8 pad38[0x3C - 0x38];  // 0x38
    AnimationPlayer* animNext; // 0x3C: in its animation's list at Animation::players (FindAnimationPlayerByScope)
    u8 pad40[0x44 - 0x40];  // 0x40
    ObjectList followers;   // 0x44: the attachments that follow it (offset 0x20)
    union {
        s32 soundHandle;    // 0x50: its address goes to ClearSoundRecordHandle (StopAnimationPlayer)
        PlayingSound* sound; // 0x50: the PlayingSound its sound effect plays as (RunAnimationEvent starts it
                            // with StartSoundEffect, tells the target of it, stops it with StopSoundRecord)
    };
    u8 rootGroup[8];        // 0x54: the head of a FoundList whose count and objects are rootCount and
                            // roots: RegisterObjectGroup takes it (CreateAnimationPlayer), UnregisterObjectGroup
                            // (UnregisterObjectGroup) gives it back (StopAnimationPlayer)
    s32 rootCount;          // 0x5C: the number of roots entries (CreateAnimationPlayer)
    PlacedObject** roots;   // 0x60: rootStore at set-up (NewAnimationPlayer)
    PlacedObject* rootStore[32]; // 0x64: the roots, one per object tree the player drives (CreateAnimationPlayer)
    QueuedCall* callbacks;  // 0xE4: its callbacks, records of World::queuedCallPool (NotifyAnimationPlayerCallbacks calls each, StopAnimationPlayer gives them back)
    u8 padE8[0xEC - 0xE8];  // 0xE8
};

typedef char check_AnimationPlayer[sizeof(AnimationPlayer) == 0xEC ? 1 : -1];   // the pool's records (InitWorldPools)

// The table every animation player's vt points at (class_descriptors.cpp defines it): the root
// class and id 0x92, a class head with no methods.
extern const ClassHead g_animationPlayerMethods;

// Two words read and written as one unaligned doubleword (TrackFollowAttachment's playerLink).
struct __attribute__((packed)) S32PairP { s32 lo; s32 hi; };

// g_snapshotPoseSourceMethods: a copy of the owner's position, matrix and values, taken when it is set up.
struct OwnerSnapshotAttachment : Attachment {
    f32 time;               // 0x18: the time of the snapshot (the player compares it with the game clock)
    u8 pad1C[0x20 - 0x1C];  // 0x1C
    Vec4 pos;               // 0x20: PlacedObject::initialPos
    Vec4 vec;               // 0x30
    Mat3 rot;               // 0x40: PlacedObject::initialRot
    Vec4 rotVec;            // 0x70: the vector getRot gives with rot (GetSnapshotRotation); a pose source
                            // on another adds it to the rotated one (GetIdentityPoseRotation)
    f32 value;              // 0x80: the value getValue gives (GetSnapshotValue): LinkRecord::initialAngle,
                            // when its flag is set
    f32 slope;              // 0x84: and its slope (GetSnapshotValue)
    u8 pad88[0x90 - 0x88];  // 0x88
    Mat3 matrix;            // 0x90: the identity; the matrix getMatrix gives (GetSnapshotMatrix)
    s32 valueCount;         // 0xC0: PlacedObject::valueCount, copied at set-up; never read
    f32* values;            // 0xC4: the owner's values (+0x274)
};

// g_linkedPoseSourceMethods: pointers into the owner's own fields.
struct OwnerPointerAttachment : Attachment {
    u8 pad18[0x1C - 0x18];  // 0x18
    Vec4* pos;              // 0x1C: &PlacedObject::initialPos
    Vec4* vec;              // 0x20: g_zeroVector
    Mat3* rot;              // 0x24: &PlacedObject::initialRot
    Vec4* rotVec;           // 0x28: g_zeroVector
    f32* value;             // 0x2C: the value getValue gives (GetLinkedValue): &LinkRecord::initialAngle,
                            // when its flag is set
    f32* slope;             // 0x30: and its slope: g_zeroVector
    Mat3* ident;            // 0x34: g_identityMatrix
    s32* count;             // 0x38: &PlacedObject::valueCount; never read (nor dereferenced)
    f32* values;            // 0x3C: the owner's values (+0x274)
};

// g_identityPoseSourceMethods: two matrices of its own.
struct IdentityMatrixAttachment : Attachment {
    u8 pad18[0x40 - 0x18]; // 0x18
    Mat3 rot;              // 0x40: the identity, where OwnerSnapshotAttachment keeps its rot
    u8 pad70[0x90 - 0x70]; // 0x70
    Mat3 matrix;           // 0x90: the identity, the matrix GetIdentityPoseMatrix composes with
};

// g_aimPoseSourceBases: a value of its own.
struct TiltValueAttachment : Attachment {
    u8 pad18[0x1C - 0x18];  // 0x18
    f32 tiltScale;          // 0x1C: 1.0
    f32 sampleTime;         // 0x20: 0.25
};

// g_childSumPoseSourceMethods: sums the poses of the attachments after it (SumChildPoseOffsets adds
// their offsets, CombineChildPoseRotations composes their rotations).
struct ChildSumPoseSource : Attachment {
    u8 pad18[0x1C - 0x18];  // 0x18
    s32 count;              // 0x1C: how many of the attachments after it that give a pose it takes; the
                            // player sets 2 (StartTurningCollider)
};

// g_trackPoseSourceMethods: follows a track of an animation: the animation's player drives it
// (getPos to getIndexed ask the track's curves).
struct TrackFollowAttachment : Attachment {
    f32 endTime;            // 0x18
    AnimationPlayer* player; // 0x1C
    S32PairP playerLink;    // 0x20: kept by the copy method
    s32 index;              // 0x28: the track
};

// One axis of an aim (AimAttachment::yaw at +0x50, pitch at +0x70): a quadratic applied to the angle
// toward the target and the range the result is clamped to. GetAimRotation gives both axes the same
// code, one inline per axis.
struct AimAxis {
    Vec4 curve;             // 0x00: the quadratic's coefficients, constant first (x + t * (y + t * z))
    union {
        ValueRange limits;  // 0x10: the low and high the result is clamped to
        U64P limitPair;     // 0x10: the same, as the setters and getters copy it (one unaligned doubleword)
        s32 limitWords[2];  // 0x10: the same, cleared as integers (ResolveFlashlightGuardObjects)
    };
    u8 pad18[0x20 - 0x18];  // 0x18

    f32 Apply(f32 t) { return limits.Limit(curve.x + t * (curve.y + t * curve.z)); }
};

// g_aimSwitchPoseSourceMethods: an aim at a target.
struct AimAttachment : Attachment {
    u8 pad18[0x1C - 0x18];  // 0x18
    s32 hasTarget;          // 0x1C
    s32 targetId;           // 0x20: -1
    BaseObject* target;     // 0x24
    u8 pad28[0x30 - 0x28];  // 0x28
    Vec4 point;             // 0x30
    f32 aimRange;           // 0x40: 800.0; the aim range, the distance that picks nearKey or farKey (SwitchAimByTargetDistance)
    s32 nearKey;            // 0x44: 1; the key taken when the target is within aimRange
    s32 farKey;             // 0x48: -1; the key taken when the target is beyond aimRange
    s32 hold;               // 0x4C: while set, GetAimRotation hands back the owner's own matrix
    AimAxis yaw;            // 0x50: g_defaultAimYawCurve and g_defaultAimYawLimits at set-up
    AimAxis pitch;          // 0x70: g_defaultAimPitchCurve and g_defaultAimPitchLimits at set-up
};

typedef char check_AimAxis[sizeof(AimAxis) == 0x20 ? 1 : -1];
typedef char check_AimAttachment[sizeof(AimAttachment) == 0x90 ? 1 : -1];

typedef char check_LinkRecord[sizeof(LinkRecord) == 0xC0 ? 1 : -1];
typedef char check_Attachment[sizeof(Attachment) == 0x18 ? 1 : -1];
typedef char check_AttachmentMethods[sizeof(AttachmentMethods) == 0x28 ? 1 : -1];

// Pose source modes (Attachment::positionMode, rotationMode, matrixMode, valueMode): how the owner
// follows what its pose source gives, once per frame (ApplyPoseSourcePosition, ApplyPoseSourceRotation).
enum PoseSourceMode {
    POSE_SOURCE_MODE_UNSET = -1,       // not given here: look further down the attachment chain
    POSE_SOURCE_MODE_END_OF_CHAIN = 0,   // stop looking down the chain: the owner's own pose
    POSE_SOURCE_MODE_SPRING = 1,       // pulled toward the source by a damped spring
    POSE_SOURCE_MODE_SNAP = 2,         // copied from the source
    POSE_SOURCE_MODE_RAMP = 3,         // approached at a ramped speed, then settled
    POSE_SOURCE_MODE_TIMED_BLEND = 4,   // blended to arrive exactly at the end time
    POSE_SOURCE_MODE_SELF_DRIVEN = 5,  // not applied: the owner moves itself (MovePlacedObject skips it); an agent steers after it (ComputeObjectSteeringHeading), ANIM_EVENT_FREEZE_ATTACHMENT sets it
    POSE_SOURCE_MODE_RAMP_BY_END = 6,    // ramped, but fast enough to arrive by the end time
    POSE_SOURCE_MODE_SETTLED = 7,      // arrived: copied like POSE_SOURCE_MODE_SNAP
    POSE_SOURCE_MODE_RAMP_HOLD = 9,     // ramped, and never marked settled
};

#endif
