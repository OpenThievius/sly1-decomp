// SPDX-License-Identifier: CC0-1.0
// Class 0x02 (descriptor g_placedObjectClass, 0x2D0 bytes), the parent of every placed object: what its
// load method LoadPlacedObject reads is the common block of docs/DISC.md ("Objects"). Written for this
// project from what the game's code does.
//
// The fields are the ones the class's own methods (src/game/pose_source.cpp,
// placed_object.cpp, game_progress.cpp) and the families under it read. Records only the class points
// to, which its readers see in different shapes, stay `void*` until their own types exist.
#ifndef PLACED_OBJECT_H
#define PLACED_OBJECT_H

#include "base_object.h"

struct ModelPartState;  // model_part.h
struct ModelPart;       // model_part.h

struct PlacedObject;
struct Attachment;          // an attachment (attachment.h): a record of the world's pool at World::attachmentPool
struct CursorAnimator;      // a model part's texture animator (cursor_animator.h)
struct LinkRecord;          // the 0xC0-byte record at +0x224 (attachment.h)
struct AimAttachment;       // the aim attachment at +0x200 (attachment.h)
struct TiltValueAttachment; // the own-value attachment at +0x204 (attachment.h)
struct OwnerPointerAttachment; // the value-pointer attachment at +0x2C0 (attachment.h)
struct RangeRecord;         // the 0x2E0-byte record at +0x284 (range_record.h)
struct SoundRecord;         // the 0x24-byte record at +0x2AC (sound_record.h)
struct Animation;           // class 0x83 (animation.h)
struct ObjectEvent;         // what the event handler takes (object_event.h)
struct OscPart;             // the oscillator part at +0x278 (oscillator.h)
struct RampProfile;         // the ramps at +0x21C and +0x220 (ramp_profile.h)
struct FaceTreeNode;        // the face tree at +0x8C (collider.h)
struct ScaledTransform;     // what the queue-model-parts method queues the model parts with (scaled_transform.h)

// A 16-byte vector (a position, a velocity, a matrix row), 16-aligned as the code moves it.
struct __attribute__((aligned(16))) Vec4 {
    f32 x, y, z, w;
};

// Three rows: the placement matrix of the common block (+0xD0) and the two like it. Row i is the
// object's axis i in its parent's frame; a vector turns as a row vector, v M (matrix.cpp).
struct Mat3 {
    Vec4 r[3];
};

// A spring's gains (+0x20C to +0x218), copied as one quadword. For a distance d the pull is
// gains[2] * d + gains[1] + gains[0] / d (SteerColliderTowardPosition, ComputePositionSpringAcceleration);
// for a rotation by an angle a, gains[2] * a * a + gains[1] * a + gains[0]
// (SteerColliderTowardRotation, ComputeRotationSpringAcceleration).
struct __attribute__((aligned(16))) SpringGains {
    f32 gains[4];
};

// The identity (rows 1 0 0 0, 0 1 0 0, 0 0 1 0), in .rodata: read as a matrix (three lq) and
// row by row. global_tables.cpp defines it.
extern const Mat3 g_identityMatrix;

// A link (next, previous) kept as one unaligned doubleword by the copy method (CopyPlacedObject).
struct __attribute__((packed)) ObjectListLink {
    u32 next;
    u32 prev;
};

// A row of PlacedObject::keyedValues, read by LoadPlacedObject: a key and one value for each of the
// object's values (valueCount floats), which SelectValueEntryByKey hands to keyedValueAttachment.
struct KeyedValues {
    s32 key;                // 0x00
    f32* values;            // 0x04
};

// An entry of the list at +0x2C4 (QueueObjectRemovalAtStart pushes one, from front memory): the id of an
// object the start method (StartPlacedObject) starts and takes out of its parent's list.
struct StartRemovalNode {
    s32 id;         // 0x00: the object's id, found in the owner's descendants (or the owner itself)
    StartRemovalNode* next; // 0x04
};

// The 0x14-byte record at +0x2A0 (EnsureTimerRecord makes it): the animation the object starts when
// it starts (StartPlacedObject queues StartAnimationFromContext while anim or key is set), and from where.
struct AnimationStart {
    Animation* anim;        // 0x00: the animation, or 0 to find it by key
    s32 key;                // 0x04: -1 at set-up; the animation's id
    s32 mode;               // 0x08: 0: value is a time, 1: a fraction of the length, 2: the time at the position
    f32 value;              // 0x0C
    f32 speedScale;         // 0x10: 1.0 at set-up; the player's scale of its speed (CreateAnimationPlayer)
};

// A node of the world's pool at +0x1C18, in its list at +0x1C30 or +0x1C24 by the owner's
// +0x294 (AddObjectNodeToWorld): the object and a level its rate moves (StepObjectLevelRamp).
struct WorldObjectNode {
    PlacedObject* owner;    // 0x00
    f32 level;              // 0x04
    f32 rate;               // 0x08
};

// The 0x40-byte color record at +0x288 (EnsureColorRecord makes it from preset
// COLOR_PRESET_NEW_RECORD); the presets g_colorPresets are records of this shape, given as words.
struct __attribute__((aligned(16))) ColorRecord {
    union {
        s32 w[16];          // 0x00: the record as its presets give it
        struct {
            s32 preset;     // 0x00: the preset's index, -1 when none (SetColorPreset)
            u8 pad04[0x10 - 0x04];
            Vec4 firstColor; // 0x10: a color (SetColorRecordFirstColor)
            Vec4 secondColor; // 0x20: a second one (SetColorRecordSecondColor)
            f32 factor;     // 0x30: 2.0 in the presets (SetColorRecordFactor)
        };
    };
};

// The color presets (g_colorPresets, placed_object.cpp), and the one a new record starts from.
#define COLOR_PRESET_COUNT 6
#define COLOR_PRESET_NEW_RECORD 4

// Class 0x02's descriptor: the root's slots, then twenty more (slot n at 0x10 + 4n), named for
// what their methods do (config/names/).
struct PlacedObjectDescriptor : BaseObjectDescriptor {
    void (*stepBeforeMove)(PlacedObject* self);              // 0x80: slot 28, run by slot 27 with the frame time before it moves the object (BeginPlacedObjectMove is empty; StepCollider applies gravity, StepPlayer, StepAgent, ...)
    void (*setPosition)(PlacedObject* self, const Vec4* pos); // 0x84: slot 29 (SetPlacedObjectPosition, SetColliderPosition, SetPlayerPosition)
    void (*setRotation)(PlacedObject* self, Mat3* rot);      // 0x88: slot 30, set the matrix (SetPlacedObjectRotation, SetColliderRotation, SetTurningColliderRotation)
    void (*copyFrameFrom)(PlacedObject* self, PlacedObject* other); // 0x8C: slot 31, take other's position, matrix and rates in its parent's frame (CopyPlacedObjectFrame)
    void (*setVelocity)(PlacedObject* self, const Vec4* v);  // 0x90: slot 32, the vector at +0x150 (SetPlacedObjectVelocity, SetColliderVelocity)
    void (*setSpin)(PlacedObject* self, const Vec4* v);      // 0x94: slot 33, the vector at +0x160 (SetPlacedObjectSpin, SetColliderSpin)
    void (*getPositionAt)(PlacedObject* self, f32 t, Vec4* pos, Vec4* vel); // 0x98: slot 34, the position and rate at a time (GetPlacedObjectPositionAt, GetMzRubyDodgeColliderPositionAt; ComputeObjectFrameAtTime calls it)
    void (*getRotationAt)(PlacedObject* self, f32 t, Mat3* rot, Vec4* spin); // 0x9C: slot 35, the matrix and rate at a time (GetPlacedObjectRotationAt and 3 overrides; GetTurningColliderPose declares the time last, which passes it in the same register; ComputeObjectFrameAtTime calls it)
    void (*applyTransform)(PlacedObject* self, void* a, void* b); // 0xA0: slot 36, the slot before the draw slot (ApplyPlacedObjectTransform and 11 overrides)
    void (*draw)(PlacedObject* self, void* a, ScaledTransform* m); // 0xA4: slot 37, called by slot 36 with its transform m (or 0) (DrawPlacedObject, DrawCollider and 17 overrides)
    void (*queueModelParts)(PlacedObject* self, void* a, ScaledTransform* m); // 0xA8: slot 38, queue the model parts' draws with the transform m, or 0 for the object's own frame; slot 37 calls it (QueuePlacedObjectModelParts, QueueModelPartDraws, which ignores m)
    void (*updateAttachmentFrames)(PlacedObject* self, void* frame); // 0xAC: slot 39 (UpdateAttachmentFrames, UpdatePathFollowerAttachmentFrames)
    // 0xB0: slot 40, 0 in every class: the attachments that give a position (GetSnapshotPosition
    // and the other pose sources of pose_source.cpp) hand it what they give when it is set, as
    // they hand slot 41 the orientation, for the owner to adjust [inference].
    void (*adjustAttachedPosition)(PlacedObject* self, Vec4* pos, Vec4* vec);
    void (*applyFrameOffsetToPose)(PlacedObject* self, Mat3* rot, Vec4* v); // 0xB4: slot 41, the orientation an attachment gives, offset by the +0x224 record's rotations (ApplyObjectFrameOffsetToPose; GetLinkedRotation, SetRotationDegrees call it)
    void (*removeFrameOffsetFromPose)(PlacedObject* self, void* out); // 0xB8: slot 42, undo slot 41 (RemoveObjectFrameOffsetFromPose)
    void (*chooseActiveAttachments)(PlacedObject* self);     // 0xBC: slot 43, pick the attachments that give the position, orientation and values (ChooseActiveAttachments)
    void (*updateLinkConstraint)(PlacedObject* self);        // 0xC0: slot 44 (UpdateLinkConstraint, SimulateChain); slot 37 calls it
    s32 (*handleEvent)(PlacedObject* self, ObjectEvent* ev); // 0xC4: slot 45, take an event or refuse it (HasObjectEventFlags and 19 overrides; DeliverObjectEvent)
    void (*showScreenElements)(PlacedObject* self);          // 0xC8: slot 46, 0 in class 0x02: show or hide the object's screen elements (ShowRaleighBossBar, ShowSwampSkiffDisplays, UpdatePathFollowerScreenElements, ...); NotifyWorldActiveFollower calls it on World::activeFollower
    // 0xCC: slot 47, 0 in class 0x02; colliders and pickups fill it differently.
    union {
        void (*applyPendingMove)(PlacedObject* self, s32 flag);  // class 0x03: add the pending move and turn, then tell the parts (ApplyColliderPendingMove)
        void (*setState)(PlacedObject* self, s32 state);         // the pickups (classes 0x55 to 0x5A): leave the old state, enter a PickupState (SetPickupState and its overrides)
    };
};

struct FoundList;

struct PlacedObject : BaseObject {
    ObjectList children;    // 0x34: the child objects, linked at BaseObject::next (offset 0x1C)
    ObjectListLink activeRootLink; // 0x40: the link in World::activeRoots (offset 0x40, InitWorldPools;
                            // RegisterPlacedObject appends a root to it)
    ObjectListLink rootListLink; // 0x48: the link in World::rootPlacedObjects or steppedRootObjects (offset
                            // 0x48, InitWorldPools; UpdateGroupsNearCamera walks the roots by it)
    PlacedObject* root;     // 0x50: the topmost object above it (itself at the top)
    PlacedObject* linkListOwner; // 0x54: the owner of its link list (MergeObjectLinkLists); given back with DissolveObjectLinkList by the unregister method
    ObjectListLink linkListEntry; // 0x58: the link in its owner's linkList
    ObjectList linkList;    // 0x60: the objects of its link list, linked at linkListEntry (offset 0x58); a
                            // root heads its own, MergeObjectLinkLists splices another's onto it
    s32 linkGroupCount;     // 0x6C: the number of linkGroups (at most 4)
    FoundList* linkGroups[4]; // 0x70: the groups it is in (RegisterObjectGroup); each group merges its
                            // members' link lists (MergeObjectGroupMembers)
    f32 fadeDistanceFar;    // 0x80: the object's draw distance at fadeCullMode 2: it is culled beyond it
                            // (scaled by rangeScale, plus boundRadius) and its outerFade falls to 0 over the
                            // last 400 scaled units (ApplyPlacedObjectTransform, ComputeCameraDistanceFade);
                            // also a member within fadeDistanceFar + boundRadius (unscaled) and in the
                            // camera's areas keeps its group running (UpdateGroupsNearCamera). FLT_MAX at
                            // set-up, 1e10 when the data leaves it unset
    f32 fadeDistanceNear;   // 0x84: the same for its innerFade (its parts' outlines), which is 0
                            // beyond it; FLT_MAX at set-up, 2000 (at most fadeDistanceFar) when unset
    s32 visibilityMask;     // 0x88: 0x0FFFFFFF at set-up
    FaceTreeNode* faceTree; // 0x8C: the face tree a point is tested against for being inside the object
                            // (TestPointAgainstObjectShape)
    s32 savedLinearAnchorMode; // 0x90: Collider::linearAnchorMode kept by SetColliderForcedState
    s32 savedAngularAnchorMode; // 0x94: Collider::angularAnchorMode kept by SetColliderForcedState
    u8 pad98[0xA0 - 0x98];
    Vec4 frozenVelocity;   // 0xA0: velocity kept while frozen (SetPlacedObjectFrozen, the freeze method), given
                            // back to the set-velocity method when unfrozen
    Vec4 frozenAngularVelocity; // 0xB0: angularVelocity kept while frozen, given back to the set-spin method
    u64 savedAnchorFlags;  // 0xC0: bits 0, 1: Collider::colliderFlags bits 54, 55 kept by SetColliderForcedState
    u8 padC8[0xD0 - 0xC8];
    Mat3 rot;              // 0xD0: the placement matrix (the common block), in the parent's frame
    Vec4 pos;              // 0x100: the position (the common block; the set-position method), in the parent's frame
    Mat3 worldRot;         // 0x110: rot composed with the parent's worldRot (ComputePlacedObjectWorldFrame;
                            // rot itself for a root)
    Vec4 worldPos;         // 0x140: pos turned by the parent's worldRot plus the parent's worldPos
                            // (ComputePlacedObjectWorldFrame; pos itself for a root)
    Vec4 velocity;         // 0x150: set by the set-velocity method (SetPlacedObjectVelocity); MovePlacedObject adds it times dt
                            // to pos
    Vec4 angularVelocity;  // 0x160: the spin, set by the set-spin method (SetPlacedObjectSpin); MovePlacedObject turns rot
                            // by it times dt
    Vec4 acceleration;     // 0x170: MovePlacedObject adds it times dt to velocity, and dt^2 / 2 to pos
    Vec4 angularAcceleration; // 0x180: MovePlacedObject adds it times dt to angularVelocity; crossed with the
                            // arm to the pivot (ApplyTurningColliderDrive)
    Vec4 initialPos;       // 0x190: pos when the initial frame is saved (SavePlacedObjectInitialFrame, after
                            // loading and reparenting); the owner's pose sources start from it
                            // (InitSnapshotPoseSource, InitLinkedPoseSource)
    Mat3 initialRot;       // 0x1A0: rot then, passed to the remove-frame-offset method
    Vec4 initialAngles;    // 0x1D0: the Euler angles of initialRot (MatrixToEulerAngles)
    ObjectList attachments; // 0x1E0: the attachments (Attachment records), linked at Attachment::link (offset 8)
    Attachment* positionAttachment; // 0x1EC: the attachment that gives the position (its getPos)
    Attachment* orientationAttachment; // 0x1F0: the one that gives the orientation (its getRot)
    Attachment* matrixAttachment; // 0x1F4
    Attachment** indexedAttachments; // 0x1F8: valueCount entries: the attachment that gives each value, or 0 (ChooseActiveAttachments fills it, QueuePlacedObjectModelParts applies it)
    Attachment* baseAttachment; // 0x1FC: the base attachment (EnsureBaseAttachment, table g_ownerPoseSourceMethods)
    AimAttachment* aimAttachment; // 0x200: the aim attachment (EnsureAimAttachment)
    TiltValueAttachment* ownValueAttachment; // 0x204: the own-value attachment (SetValueAttachment)
    u8 pad208[0x20C - 0x208];
    SpringGains* positionSpring; // 0x20C: &g_defaultPositionSpring until set; the gains
                            // SteerColliderTowardPosition takes for the position
    SpringGains* velocitySpring; // 0x210: &g_defaultVelocitySpring until set; the gains for the velocity
    SpringGains* rotationSpring; // 0x214: &g_defaultRotationSpring until set; SteerColliderTowardRotation's for
                            // the rotation
    SpringGains* spinSpring; // 0x218: &g_defaultSpinSpring until set; its gains for the spin
    RampProfile* positionRamp; // 0x21C: &g_defaultPositionRamp until set; the ramp a pose source approaches
                            // a position by
    RampProfile* rotationRamp; // 0x220: &g_defaultRotationRamp until set; the ramp of the link record's angle
    LinkRecord* linkRecord; // 0x224: a 0xC0-byte record (attachment.h)
    s32 restFrames;         // 0x228: as UpdatedObject::restFrames, the frames at rest of a root; UpdateDebris tests it, ResetRootRestFrames clears the root's
    union {
        u8 model[0x26C - 0x22C];   // 0x22C: the object's model block: ReadPlacedObjectModel reads it,
                                    // StartAttachments, BindAttachmentTargets, CopyAttachmentBlock and
                                    // UpdateAttachments work on it, each model part's draw request carries it
        struct {
            u8 pad22C[0x238 - 0x22C];
            s32 drawPartCount;      // 0x238: the parts DrawPlacedObjectParts draws
            ModelPart* drawParts;   // 0x23C: drawPartCount parts of 0x70 bytes
            ModelPartState* partStates; // 0x240: drawPartCount entries of 0x28 bytes (ClearObjectRecordValues clears their +8 to -1)
            u8 pad244[0x264 - 0x244];
            u32 recordFlags;        // 0x264: bit 2 set when a value was stored (SetObjectTreeRecordValue)
            u32 recordValue;        // 0x268: a value stored in the record and in its children's
        };
    };
    s32 valueCount;         // 0x26C: the number of indexedAttachments entries
    f32* currentValues;     // 0x270: the object's value array, valueCount floats
    f32* defaultValues;     // 0x274: the values currentValues returns to
    OscPart* oscillatorPart; // 0x278: the part an oscillator moves the object by (oscillator.h); its owner's
                            // displacement is added to the object's points, and StartLiquidVolume calls the update-bounds method
                            // while it is set
    s32 elemCount;          // 0x27C
    CursorAnimator** elems; // 0x280: elemCount of them: the animators of the model's parts (CollectNonNullRefs); SetElementsScrollScale, SetCrossfadeRatioDeep, ApplyConveyorBeltScroll and StartFloorSensor pick them by type
    RangeRecord* rangeRecord; // 0x284: a 0x2E0-byte record in the world's list at 0x1C00
    ColorRecord* colorRecord; // 0x288: a 0x40-byte record
    f32 xyScale;            // 0x28C
    f32 zScale;             // 0x290
    s32 frameStepClock;     // 0x294: in the world's list at 0x78 instead of 0x54
    WorldObjectNode* rampNode; // 0x298: its node in the world's list (EnsureObjectWorldNode)
    union {
        s32 eventTimerWord; // 0x29C: eventTimer's word, cleared as an integer when the object is frozen
                            // (SetPlacedObjectFrozen, the freeze method)
        f32 eventTimer;     // 0x29C: a timer SuppressScriptEvent drops events by;
                            // the script builtin SetScriptObjectEventTimer sets it
    };
    AnimationStart* animationStart; // 0x2A0
    f32 extentRadius;       // 0x2A4: the distance from the object's center to its bounds' corner (MoveEffectsAndBounds,
                            // MoveParticleSystem); a breaking masked collider's blast reaches the larger of it
                            // and sphereRadius
    f32 boundRadius;        // 0x2A8: the radius for culling and ranges
    SoundRecord* soundRecord; // 0x2AC: a 0x24-byte record
    u8 eventFlagsByAttack[5]; // 0x2B0: the ObjectEventFlag bits an event of each kind of attack gets here, by AttackEventSlot (DeliverObjectEvent)
    u8 pad2B5[0x2B8 - 0x2B5];
    s32 keyedValueCount;    // 0x2B8
    KeyedValues* keyedValues; // 0x2BC: keyedValueCount rows (LoadPlacedObject); SelectValueEntryByKey looks a key up
    OwnerPointerAttachment* keyedValueAttachment; // 0x2C0: the attachment SelectValueEntryByKey points at the values of a key of keyedValues
    StartRemovalNode* removedAtStart; // 0x2C4: the objects to take out of the tree at its start; the start method empties it
    union {
        u64 flags;          // 0x2C8
        struct {
            u8 surfaceKind; // 0x2C8: the kind of surface a contact with it reports (SetColliderSurfaceKind;
                            // collider_contact.cpp reads it signed)
            s8 defaultPositionMode; // 0x2C9: -1 at set-up; SetDefaultPositionMode; given to a new position
                            // attachment's positionMode when not -1
            s8 defaultOrientationMode; // 0x2CA: -1 at set-up; SetDefaultOrientationMode; given to a new
                            // orientation attachment's rotationMode when not -1
            u32 visibilityMaskMode : 2; // the first of the common block's three culling modes; set-up: 1 with a
                            // parent, 2 without; at 2 ComputePlacedObjectWorldFrame asks the world's value
                            // list for visibilityMask (an int field: it reads it as ld, then dsll 8, dsra32
                            // and andi 3, the 32-bit extraction)
            u64 areaCullMode : 2; // the second; set-up: 0 with a parent, 2 without; at 1 a model part whose
                            // mask lacks a camera area bit is not drawn (QueuePlacedObjectModelParts)
            u64 fadeCullMode : 2; // the third; at 1 each model part is culled by the camera planes and its
                            // own draw distances and faded by distance (QueuePlacedObjectModelParts); at 2
                            // the whole object is, by fadeDistanceFar and fadeDistanceNear
                            // (ApplyPlacedObjectTransform). LoadPlacedObject reads it from the data;
                            // ReparentPlacedObject sets 2 on a root unless it is 1, and 0 on a child
                            // unless it is 2 with a fadeDistanceFar other than 1e10; InitEffectOwner
                            // and AcquireParticleSystem set 2, AddParticleSystemListener sets 0 for a
                            // spawner with feeders, and LoadObjectGroup sets 2 when its override byte
                            // is 2, with fadeDistanceFar
            u32 followState : 2; // PlacedFollowState: a pose follow state (ComputeObjectSteeringHeading): 1 once the object is close
                            // and slow, 0 again when it is far or fast (an int field as visibilityMaskMode:
                            // read as ld, dsll 2, dsra32, andi 3; stored as the doubleword's ld, and, or, sd)
        };
        struct {
            u64 : 42;
            u64 mark : 4;   // bits 42..45: only while a finder runs (GatherObjectsWithId, GatherObjectsOfClass): on the
                            // asker's chain of ancestors, 1 + the ancestor's distance above it, which
                            // CollectObjectInSearchScope reads as the level of a candidate's nearest common
                            // ancestor with the asker; 0 otherwise
        };
        struct {
            u64 : 35;
            u64 inLiquid : 1;  // bit 35: Collider::colliderFlags bit 60, copied when it changes (UpdateLiquidVolume)
        };
        struct {
            u32 flagsLo;    // 0x2C8
            u32 flagsHi;    // 0x2CC: bits 32 up, read as a word (CanColliderCutLaser, CanColliderBlockSearchlight)
        };
    };

    const PlacedObjectDescriptor* desc02() const { return (const PlacedObjectDescriptor*)desc; }
};

typedef char check_PlacedObject[sizeof(PlacedObject) == 0x2D0 ? 1 : -1];
typedef char check_ColorRecord[sizeof(ColorRecord) == 0x40 ? 1 : -1];
typedef char check_Desc02[sizeof(PlacedObjectDescriptor) == 0xD0 ? 1 : -1];

// PlacedObject::followState: the follow state ComputeObjectSteeringHeading keeps.
enum PlacedFollowState {
    FOLLOW_MOVING = 0,   // heading for the target
    FOLLOW_ARRIVED = 1,  // close to a slow target: holding its orientation
};

// Bits of PlacedObject::flags above its byte fields, as bit numbers (the code shifts by some);
// the masks below are made from them. Bits 24-31 are the bit-fields of the flags union
// (visibilityMaskMode, areaCullMode, fadeCullMode, followState) and 42-45 its mark.
enum PlacedFlagBit {
    PLACED_FLAG_HIDDEN_BIT = 32,          // not drawn by its parent's pass: hidden (UpdateSwitchedCollider,
                                          // ApplyHoverBlasterTint), or drawn by its owner alone (the
                                          // arc's held object, the spinning cane DrawPlayer blurs)
    PLACED_FLAG_MESH_SHARED_BIT = 33,     // its geometry is used as loaded, with no transformed copy (LoadCollider,
                                          // QueuePlacedObjectModelParts' fixed part positions)
    PLACED_FLAG_IN_LIQUID_BIT = 35,          // the inLiquid bit-field: Collider::colliderFlags bit 60, copied (UpdateLiquidVolume)
    PLACED_FLAG_CAMERA_TRACKED_BIT = 36,  // in the camera's object list while attached (SetObjectCameraTracked)
    PLACED_FLAG_IN_ACTIVE_LISTS_BIT = 37,  // a root in the world's activeRoots (and updatedObjects): its group is active, awake
    PLACED_FLAG_FROZEN_BIT = 38,          // frozen, and so are its children (SetPlacedObjectFrozen)
    PLACED_FLAG_REGROUP_QUEUED_BIT = 39,  // in the world's regroup queue (QueueObjectForRegroup)
    PLACED_FLAG_GROUP_MODE_SHIFT = 40,    // two bits: a PlacedGroupMode
    PLACED_FLAG_ROOT_TAKEN_BIT = 46,      // a root CreateAnimationPlayer has listed already
};

// How an object's group decides it is active (UpdateGroupsNearCamera), at PLACED_FLAG_GROUP_MODE_SHIFT;
// 0 and 3: active when the camera is near.
enum PlacedGroupMode {
    PLACED_GROUP_MODE_FORCE_ON = 1,       // keeps its group active
    PLACED_GROUP_MODE_FORCE_OFF = 2,      // keeps its group inactive
};

#define PLACED_FLAG_HIDDEN (1ULL << PLACED_FLAG_HIDDEN_BIT)
#define PLACED_FLAG_MESH_SHARED (1ULL << PLACED_FLAG_MESH_SHARED_BIT)
#define PLACED_FLAG_IN_LIQUID (1ULL << PLACED_FLAG_IN_LIQUID_BIT)
#define PLACED_FLAG_CAMERA_TRACKED (1ULL << PLACED_FLAG_CAMERA_TRACKED_BIT)
#define PLACED_FLAG_IN_ACTIVE_LISTS (1ULL << PLACED_FLAG_IN_ACTIVE_LISTS_BIT)
#define PLACED_FLAG_FROZEN (1ULL << PLACED_FLAG_FROZEN_BIT)
#define PLACED_FLAG_REGROUP_QUEUED (1ULL << PLACED_FLAG_REGROUP_QUEUED_BIT)
#define PLACED_FLAG_GROUP_MODE_MASK (3ULL << PLACED_FLAG_GROUP_MODE_SHIFT)
#define PLACED_FLAG_GROUP_FORCE_ON ((u64)PLACED_GROUP_MODE_FORCE_ON << PLACED_FLAG_GROUP_MODE_SHIFT)
#define PLACED_FLAG_ROOT_TAKEN (1ULL << PLACED_FLAG_ROOT_TAKEN_BIT)
// The areaCullMode bit-field (bits 26-27) as a mask, and its mode 2 (the visibility mask is
// tested against the camera's areas).
#define PLACED_FLAG_AREA_CULL_MODE_MASK (3ULL << 26)
#define PLACED_FLAG_AREA_CULL_BY_MASK (2ULL << 26)
// The fadeCullMode bit-field (bits 28-29) as a mask, and its mode 2 (the object as a whole is
// culled and faded by fadeDistanceFar).
#define PLACED_FLAG_FADE_CULL_MODE_MASK (3ULL << 28)
#define PLACED_FLAG_FADE_CULL_BY_FAR_DISTANCE (2ULL << 28)

// What an object tells its listeners when its position is set (OBJECT_NOTIFY_MOVED): the object
// and its position before (a collider sends a longer record with the same two fields).
struct MoveNotice {
    PlacedObject* object;   // 0x00: never read (the only handler, OnTrailAnchorEnded, reads only before)
    u8 pad04[0x10 - 0x04];
    Vec4 before;            // 0x10
};

#endif
