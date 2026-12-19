// SPDX-License-Identifier: CC0-1.0
// PlacedObject (descriptor g_placedObjectClass, 0x2D0 bytes), the parent of every placed object:
// what its load method LoadPlacedObject reads is the common block of docs/DISC.md ("Objects").
//
// The fields are the ones the class's own methods (src/game/pose_source.cpp,
// placed_object.cpp, game_progress.cpp) and the families under it read. Records only the class points
// to, which its readers see in different shapes, stay `void*` until their own types exist.
#ifndef PLACED_OBJECT_H
#define PLACED_OBJECT_H

#include "base_object.h"
#include "attack_kind.h"     // ATTACK_EVENT_SLOT_COUNT

struct ModelPartState;  // model_part.h
struct ModelPart;       // model_part.h

struct PlacedObject;
struct Attachment;          // an attachment (attachment.h): a record of the world's pool at World::attachmentPool
struct CursorAnimator;      // a model part's texture animator (cursor_animator.h)
struct LinkRecord;          // the 0xC0-byte record at linkRecord (attachment.h)
struct AimAttachment;       // the aim attachment at aimAttachment (attachment.h)
struct TiltValueAttachment; // the own-value attachment at ownValueAttachment (attachment.h)
struct OwnerPointerAttachment; // the value-pointer attachment at keyedValueAttachment (attachment.h)
struct RangeRecord;         // the 0x2E0-byte record at rangeRecord (range_record.h)
struct SoundRecord;         // the 0x24-byte record at soundRecord (sound_record.h)
struct Animation;           // CLASS_ANIMATION (animation.h)
struct ObjectEvent;         // what the event handler takes (object_event.h)
struct ModelLink;           // a model part's link record (model_part.h)
struct AttachmentTarget;    // an entry of a model's links (placed_model_parts.h)
struct RampProfile;         // the ramps at positionRamp and rotationRamp (ramp_profile.h)
struct FaceTreeNode;        // the face tree at faceTree (collider.h)
struct ScaledTransform;     // what the queue-model-parts method queues the model parts with (scaled_transform.h)
struct Camera;              // what the draw methods draw for (camera.h)
struct ParentFrame;         // the frame the attachments are updated in (model_build.h)

// A 16-byte vector (a position, a velocity, a matrix row), 16-aligned as the code moves it.
struct __attribute__((aligned(16))) Vec4 {
    f32 x, y, z, w;
};

// Three rows: the placement matrix of the common block (rot) and the two like it. Row i is the
// object's axis i in its parent's frame; a vector turns as a row vector, v M (matrix.cpp).
struct Mat3 {
    Vec4 r[3];
};

// A spring's gains (positionSpring, spinSpring), copied as one quadword. For a distance d the pull is
// gains[2] * d + gains[1] + gains[0] / d (SteerColliderTowardPosition, ComputePositionSpringAcceleration);
// for a rotation by an angle a, gains[2] * a * a + gains[1] * a + gains[0]
// (SteerColliderTowardRotation, ComputeRotationSpringAcceleration).
struct __attribute__((aligned(16))) SpringGains {
    f32 gains[4];
};

// A link (next, previous) that the copy method keeps (CopyPlacedObject).
struct ObjectListLink {
    void* next;
    void* prev;
};

// A row of PlacedObject::keyedValues, read by LoadPlacedObject: a key and one value for each of the
// object's values (valueCount floats), which SelectValueEntryByKey hands to keyedValueAttachment.
struct KeyedValues {
    s32 key;
    f32* values;
};

// An entry of the list at removedAtStart (QueueObjectRemovalAtStart pushes one, from front memory): the id of an
// object the start method (StartPlacedObject) starts and takes out of its parent's list.
struct StartRemovalNode {
    s32 id;         // the object's id, found in the owner's descendants (or the owner itself)
    StartRemovalNode* next;
};

// The 0x14-byte record at animationStart (EnsureTimerRecord makes it): the animation the object starts when
// it starts (StartPlacedObject queues StartAnimationFromContext while anim or key is set), and from where.
struct AnimationStart {
    Animation* anim;        // the animation, or 0 to find it by key
    s32 key;                // -1 at set-up; the animation's id
    s32 mode;               // an AnimationStartMode: what value is
    f32 value;
    f32 speedScale;         // 1.0 at set-up; the player's scale of its speed (CreateAnimationPlayer)
};

// AnimationStart::mode: where in the animation it starts (StartAnimationFromContext).
enum AnimationStartMode {
    ANIMATION_START_AT_TIME = 0,        // value is the time
    ANIMATION_START_AT_FRACTION = 1,    // value is a fraction of the length
    ANIMATION_START_AT_POSITION = 2,    // at the time the animation's path is nearest the object
};

// A node of World::clockNodePool, in World::stepClockNodes or World::worldClockNodes by the
// owner's frameStepClock (AddObjectNodeToWorld): the object and a level its rate moves
// (StepObjectLevelRamp).
struct WorldObjectNode {
    PlacedObject* owner;
    f32 level;
    f32 rate;
    ListLink link;          // in World::worldClockNodes or stepClockNodes
};

// The 0x40-byte color record at colorRecord (EnsureColorRecord makes it from preset
// COLOR_PRESET_NEW_RECORD); the presets g_colorPresets are records of this shape.
struct __attribute__((aligned(16))) ColorRecord {
    s32 preset;             // the preset's index, -1 when none (SetColorPreset)
    Vec4 firstColor;        // a color (SetColorRecordFirstColor)
    Vec4 secondColor;       // a second one (SetColorRecordSecondColor)
    f32 factor;             // 2.0 in the presets (SetColorRecordFactor)
};

// The color presets (g_colorPresets, placed_object.cpp), and the one a new record starts from.
#define COLOR_PRESET_COUNT 6
#define COLOR_PRESET_NEW_RECORD 4

// The types of the placed object's slots, each taking the object as PlacedObject.
typedef void (*PlacedObjectFn)(PlacedObject* self);
typedef void (*PlacedObjectMoveFn)(PlacedObject* self, f32 dt, s32 flag);
typedef void (*PlacedObjectStepFn)(PlacedObject* self, f32 dt);
typedef void (*PlacedObjectVectorFn)(PlacedObject* self, const Vec4* v);
typedef void (*PlacedObjectRotationFn)(PlacedObject* self, const Mat3* rot);
typedef void (*PlacedObjectPairFn)(PlacedObject* self, PlacedObject* other);
typedef void (*PlacedObjectPositionAtFn)(PlacedObject* self, f32 t, Vec4* pos, Vec4* vel);
typedef void (*PlacedObjectRotationAtFn)(PlacedObject* self, f32 t, Mat3* rot, Vec4* spin);
typedef void (*PlacedObjectDrawFn)(PlacedObject* self, Camera* camera, ScaledTransform* m);
typedef void (*PlacedObjectAttachmentFramesFn)(PlacedObject* self, ParentFrame* frame);
typedef void (*PlacedObjectPoseFn)(PlacedObject* self, Vec4* pos, Vec4* vec);
typedef void (*PlacedObjectOffsetPoseFn)(PlacedObject* self, Mat3* rot, Vec4* v);
typedef void (*PlacedObjectMatrixFn)(PlacedObject* self, Mat3* rot);
typedef s32 (*PlacedObjectEventFn)(PlacedObject* self, ObjectEvent* ev);
typedef void (*PlacedObjectStateFn)(PlacedObject* self, s32 state);

// The slots PlacedObject adds, named for what their methods do (config/names/); the first, move,
// takes the place of the message receiver that classes that are not placed have. Every placed
// descriptor lists them after the object slots.
#define PLACED_OBJECT_DESCRIPTOR_SLOTS \
    PlacedObjectMoveFn move;        /* move the object over a frame (MovePlacedObject and its overrides) */ \
    PlacedObjectStepFn stepBeforeMove; /* run by move with the frame time before it moves the object (BeginPlacedObjectMove is empty; StepCollider applies gravity, StepPlayer, StepAgent, ...) */ \
    PlacedObjectVectorFn setPosition; /* (SetPlacedObjectPosition, SetColliderPosition, SetPlayerPosition) */ \
    PlacedObjectRotationFn setRotation; /* set the matrix (SetPlacedObjectRotation, SetColliderRotation, SetTurningColliderRotation) */ \
    PlacedObjectPairFn copyFrameFrom; /* take other's position, matrix and rates in its parent's frame (CopyPlacedObjectFrame) */ \
    PlacedObjectVectorFn setVelocity; /* the vector at +0x150 (SetPlacedObjectVelocity, SetColliderVelocity) */ \
    PlacedObjectVectorFn setSpin;   /* the vector at +0x160 (SetPlacedObjectSpin, SetColliderSpin) */ \
    PlacedObjectPositionAtFn getPositionAt; /* the position and rate at a time (GetPlacedObjectPositionAt, GetMzRubyDodgeColliderPositionAt; ComputeObjectFrameAtTime calls it) */ \
    PlacedObjectRotationAtFn getRotationAt; /* the matrix and rate at a time (GetPlacedObjectRotationAt and 3 overrides; GetTurningColliderPose declares the time last, which passes it in the same register; ComputeObjectFrameAtTime calls it) */ \
    PlacedObjectDrawFn applyTransform; /* the slot before the draw slot, with the transform m (or 0) (ApplyPlacedObjectTransform and 11 overrides) */ \
    PlacedObjectDrawFn draw;        /* called by applyTransform with its transform m (or 0) (DrawPlacedObject, DrawCollider and 17 overrides) */ \
    PlacedObjectDrawFn queueModelParts; /* queue the model parts' draws with the transform m, or 0 for the object's own frame; draw calls it (QueuePlacedObjectModelParts, QueueModelPartDraws, which ignores m) */ \
    PlacedObjectAttachmentFramesFn updateAttachmentFrames; /* the attachments' frames in the frame the object is drawn in, or its own for 0: the draw methods hand it their transform's matrix (UpdateAttachmentFrames, UpdatePathFollowerAttachmentFrames) */ \
    /* 0 in every class: the attachments that give a position (GetSnapshotPosition */ \
    /* and the other pose sources of pose_source.cpp) hand it what they give when it is set, as */ \
    /* they hand applyFrameOffsetToPose the orientation, for the owner to adjust [inference]. */ \
    PlacedObjectPoseFn adjustAttachedPosition; \
    PlacedObjectOffsetPoseFn applyFrameOffsetToPose; /* the orientation an attachment gives, offset by the +0x224 record's rotations (ApplyObjectFrameOffsetToPose; GetLinkedRotation, SetRotationDegrees call it) */ \
    PlacedObjectMatrixFn removeFrameOffsetFromPose; /* undo applyFrameOffsetToPose (RemoveObjectFrameOffsetFromPose) */ \
    PlacedObjectFn chooseActiveAttachments; /* pick the attachments that give the position, orientation and values (ChooseActiveAttachments) */ \
    PlacedObjectFn updateLinkConstraint; /* (UpdateLinkConstraint, SimulateChain); draw calls it */ \
    PlacedObjectEventFn handleEvent; /* take an event or refuse it (HasObjectEventFlags and 19 overrides; DeliverObjectEvent) */ \
    PlacedObjectFn showScreenElements; /* 0 in PlacedObject: show or hide the object's screen elements (ShowRaleighBossBar, ShowSwampSkiffDisplays, UpdatePathFollowerScreenElements, ...); NotifyWorldActiveFollower calls it on World::activeFollower */

// The descriptor of PlacedObject and of the placed classes with no slots of their own: the object
// slots, the placed object's, then one more, 0 in all of them. Colliders (collider.h) and pickups
// (pickup.h) fill that one differently; a reader holding either as a placed object calls it by the
// name of what it holds.
struct PlacedObjectDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    union {
        PlacedObjectStateFn applyPendingMove; // a collider's: add the pending move and turn, then tell the parts (ApplyColliderPendingMove)
        PlacedObjectStateFn setState;         // a pickup's: leave the old state, enter a PickupState (SetPickupState and its overrides)
    };
};

// PlacedObjectModel::outlineFlags: how DrawModelPart draws the parts' outlines.
enum ModelOutlineFlag {
    MODEL_OUTLINE_HIDDEN = 0x1,         // no outlines
    MODEL_OUTLINE_OWN_COLOR = 0x2,      // in outlineColor, not the default color (SetObjectOutlineColor
                                        // and SetObjectTreeOutlineColor set it)
};

// A placed object's model (PlacedObject::model): ReadPlacedObjectModel reads it from the level
// stream, CopyAttachmentBlock copies it when the object is cloned; StartAttachments,
// BindAttachmentTargets and UpdateAttachments work on it, and each model part's draw request
// carries it.
struct PlacedObjectModel {
    s32 targetCount;
    AttachmentTarget* targets; // targetCount 0x90-byte records
    s32* targetIds;         // targetCount ids, read as halfwords after the count
    s32 count;              // the parts, which DrawPlacedObjectParts draws
    ModelPart* parts;       // count parts of 0x70 bytes
    ModelPartState* partStates; // count entries of 0x28 bytes (ClearObjectRecordValues clears their +8 to -1)
    u8 reserved[32];
    u32 outlineFlags;       // ModelOutlineFlag bits (DrawModelPart)
    union {
        u8 outlineColor[4]; // r, g, b, a: the outline color with MODEL_OUTLINE_OWN_COLOR
        u32 outlineColorWord; // the same, as the outline color setters store it (the tinting
                            // colliders set it every frame: ApplyPulsingColorToObjectTree,
                            // clockwerk_boss.cpp, hover_blaster.cpp ...)
    };
    s32 valueCount;         // the number of the object's values, and of indexedAttachments entries
    f32* currentValues;     // the object's value array, valueCount floats
    f32* defaultValues;     // the values currentValues returns to, as read
    ModelLink* links;       // the parts' link records; the first is the part an oscillator moves
                            // the object by: its owner's displacement is added to the object's
                            // points, and StartLiquidVolume calls the update-bounds method while
                            // it is set
    s32 animatorCount;      // the parts with an animator (ReadPlacedObjectModel and CopyAttachmentPart
                            // count them)
    CursorAnimator** animators; // the parts' animators, animatorCount of them (CollectNonNullRefs);
                            // SetElementsScrollScale, SetCrossfadeRatioDeep, ApplyConveyorBeltScroll
                            // and StartFloorSensor pick them by type
};

typedef char check_PlacedObjectModel[sizeof(PlacedObjectModel) == 0x58 ? 1 : -1];

struct FoundList;

// The link groups an object is in at most (PlacedObject::linkGroups, RegisterObjectGroup).
#define PLACED_OBJECT_LINK_GROUP_CAPACITY 4

struct PlacedObject : BaseObject {
    ObjectList children;    // the child objects, linked at BaseObject::next (offset 0x1C)
    ObjectListLink activeRootLink; // the link in World::activeRoots (offset 0x40, InitWorldPools;
                            // RegisterPlacedObject appends a root to it)
    ObjectListLink rootListLink; // the link in World::rootPlacedObjects or steppedRootObjects (offset
                            // 0x48, InitWorldPools; UpdateGroupsNearCamera walks the roots by it)
    PlacedObject* root;     // the topmost object above it (itself at the top)
    PlacedObject* linkListOwner; // the owner of its link list (MergeObjectLinkLists); given back with DissolveObjectLinkList by the unregister method
    ObjectListLink linkListEntry; // the link in its owner's linkList
    ObjectList linkList;    // the objects of its link list, linked at linkListEntry (offset 0x58); a
                            // root heads its own, MergeObjectLinkLists splices another's onto it
    s32 linkGroupCount;     // the number of linkGroups (at most PLACED_OBJECT_LINK_GROUP_CAPACITY)
    FoundList* linkGroups[PLACED_OBJECT_LINK_GROUP_CAPACITY]; // the groups it is in (RegisterObjectGroup); each group merges its
                            // members' link lists (MergeObjectGroupMembers)
    f32 fadeDistanceFar;    // the object's draw distance at fadeCullMode 2: it is culled beyond it
                            // (scaled by rangeScale, plus boundRadius) and its outerFade falls to 0 over the
                            // last 400 scaled units (ApplyPlacedObjectTransform, ComputeCameraDistanceFade);
                            // also a member within fadeDistanceFar + boundRadius (unscaled) and in the
                            // camera's areas keeps its group running (UpdateGroupsNearCamera). FLT_MAX at
                            // set-up, 1e10 when the data leaves it unset
    f32 fadeDistanceNear;   // the same for its innerFade (its parts' outlines), which is 0
                            // beyond it; FLT_MAX at set-up, 2000 (at most fadeDistanceFar) when unset
    s32 visibilityMask;     // 0x0FFFFFFF at set-up
    FaceTreeNode* faceTree; // the face tree a point is tested against for being inside the object
                            // (TestPointAgainstObjectShape)
    s32 savedLinearAnchorMode; // the kind of Collider::linearAnchor kept by SetColliderForcedState
    s32 savedAngularAnchorMode; // the kind of Collider::angularAnchor kept by SetColliderForcedState
    Vec4 frozenVelocity;   // velocity kept while frozen (SetPlacedObjectFrozen, the freeze method), given
                            // back to the set-velocity method when unfrozen
    Vec4 frozenAngularVelocity; // angularVelocity kept while frozen, given back to the set-spin method
    u64 savedAnchorFlags;  // bits 0, 1: Collider::colliderFlags bits 54, 55 kept by SetColliderForcedState
    Mat3 rot;              // the placement matrix (the common block), in the parent's frame
    Vec4 pos;              // the position (the common block; the set-position method), in the parent's frame
    Mat3 worldRot;         // rot composed with the parent's worldRot (ComputePlacedObjectWorldFrame;
                            // rot itself for a root)
    Vec4 worldPos;         // pos turned by the parent's worldRot plus the parent's worldPos
                            // (ComputePlacedObjectWorldFrame; pos itself for a root)
    Vec4 velocity;         // set by the set-velocity method (SetPlacedObjectVelocity); MovePlacedObject adds it times dt
                            // to pos
    Vec4 angularVelocity;  // the spin, set by the set-spin method (SetPlacedObjectSpin); MovePlacedObject turns rot
                            // by it times dt
    Vec4 acceleration;     // MovePlacedObject adds it times dt to velocity, and dt^2 / 2 to pos
    Vec4 angularAcceleration; // MovePlacedObject adds it times dt to angularVelocity; crossed with the
                            // arm to the pivot (ApplyTurningColliderDrive)
    Vec4 initialPos;       // pos when the initial frame is saved (SavePlacedObjectInitialFrame, after
                            // loading and reparenting); the owner's pose sources start from it
                            // (InitSnapshotPoseSource, InitLinkedPoseSource)
    Mat3 initialRot;       // rot then, passed to the remove-frame-offset method
    Vec4 initialAngles;    // the Euler angles of initialRot (MatrixToEulerAngles)
    ObjectList attachments; // the attachments (Attachment records), linked at Attachment::link (offset 8)
    Attachment* positionAttachment; // the attachment that gives the position (its getPos)
    Attachment* orientationAttachment; // the one that gives the orientation (its getRot)
    Attachment* matrixAttachment;
    Attachment** indexedAttachments; // valueCount entries: the attachment that gives each value, or 0 (ChooseActiveAttachments fills it, QueuePlacedObjectModelParts applies it)
    Attachment* baseAttachment; // the base attachment (EnsureBaseAttachment, table g_ownerPoseSourceMethods)
    AimAttachment* aimAttachment; // the aim attachment (EnsureAimAttachment)
    TiltValueAttachment* ownValueAttachment; // the own-value attachment (SetValueAttachment)
    u8 reserved[4];
    SpringGains* positionSpring; // &g_defaultPositionSpring until set; the gains
                            // SteerColliderTowardPosition takes for the position
    SpringGains* velocitySpring; // &g_defaultVelocitySpring until set; the gains for the velocity
    SpringGains* rotationSpring; // &g_defaultRotationSpring until set; SteerColliderTowardRotation's for
                            // the rotation
    SpringGains* spinSpring; // &g_defaultSpinSpring until set; its gains for the spin
    RampProfile* positionRamp; // &g_defaultPositionRamp until set; the ramp a pose source approaches
                            // a position by
    RampProfile* rotationRamp; // &g_defaultRotationRamp until set; the ramp of the link record's angle
    LinkRecord* linkRecord; // a 0xC0-byte record (attachment.h)
    s32 restFrames;         // a root's frames at rest in a row, counted to 2 by UpdateWorld while IsObjectTreeAtRest holds; 0 again when it moves (ResetRootRestFrames); UpdateDebris tests it
    PlacedObjectModel model;
    RangeRecord* rangeRecord; // a 0x2E0-byte record in World::rangeRecords
    ColorRecord* colorRecord; // a 0x40-byte record
    f32 xyScale;
    f32 zScale;
    s32 frameStepClock;     // in the world's list at 0x78 instead of 0x54
    WorldObjectNode* rampNode; // its node in the world's list (EnsureObjectWorldNode)
    f32 eventTimer;         // a timer SuppressScriptEvent drops events by; the script builtin
                            // SetScriptObjectEventTimer sets it, freezing the object clears it
    AnimationStart* animationStart;
    f32 extentRadius;       // the distance from the object's center to its bounds' corner (MoveEffectsAndBounds,
                            // MoveParticleSystem); a breaking masked collider's blast reaches the larger of it
                            // and sphereRadius
    f32 boundRadius;        // the radius for culling and ranges
    SoundRecord* soundRecord; // a 0x24-byte record
    u8 eventFlagsByAttack[ATTACK_EVENT_SLOT_COUNT]; // the ObjectEventFlag bits an event of each kind of attack gets here, by AttackEventSlot (DeliverObjectEvent)
    s32 keyedValueCount;
    KeyedValues* keyedValues; // keyedValueCount rows (LoadPlacedObject); SelectValueEntryByKey looks a key up
    OwnerPointerAttachment* keyedValueAttachment; // the attachment SelectValueEntryByKey points at the values of a key of keyedValues
    StartRemovalNode* removedAtStart; // the objects to take out of the tree at its start; the start method empties it
    union {
        u64 flags;
        struct {
            u8 surfaceKind; // the kind of surface a contact with it reports (SetColliderSurfaceKind;
                            // collider_contact.cpp reads it signed)
            s8 defaultPositionMode; // a PoseSourceMode, POSE_SOURCE_MODE_UNSET at set-up; SetDefaultPositionMode;
                            // given to a new position attachment's positionMode when set
            s8 defaultOrientationMode; // a PoseSourceMode, POSE_SOURCE_MODE_UNSET at set-up;
                            // SetDefaultOrientationMode; given to a new orientation attachment's
                            // rotationMode when set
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
            u32 flagsLo;
            u32 flagsHi;    // bits 32 up, read as a word (CanColliderCutLaser, CanColliderBlockSearchlight)
        };
    };

    const PlacedObjectDescriptor* descriptor() const { return (const PlacedObjectDescriptor*)desc; }
};

typedef char check_PlacedObject[sizeof(PlacedObject) == 0x2D0 ? 1 : -1];
typedef char check_ColorRecord[sizeof(ColorRecord) == 0x40 ? 1 : -1];
typedef char check_PlacedObjectDescriptor[sizeof(PlacedObjectDescriptor) == 0xD0 ? 1 : -1];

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

// The visibility mask (PlacedObject::visibilityMask: one bit per visibility area) a bee gives its
// maskedObject and a rat its companionObject on every change of state: areas 1 to 3.
#define COMPANION_VISIBILITY_MASK 0xE

// PlacedObject::visibilityMaskMode: whether visibilityMask is asked for every frame.
enum PlacedVisibilityMaskMode {
    PLACED_VISIBILITY_MASK_KEPT = 1,      // a child's: the mask is left as it is
    PLACED_VISIBILITY_MASK_QUERIED = 2,   // recomputed each frame from the world's area tree (ComputePlacedObjectWorldFrame)
};

// PlacedObject::areaCullMode: how the camera's areas cull the object.
enum PlacedAreaCullMode {
    PLACED_AREA_CULL_NONE = 0,
    PLACED_AREA_CULL_PER_PART = 1,        // a model part whose mask lacks a camera area bit is not drawn
    PLACED_AREA_CULL_WHOLE = 2,           // the object's visibilityMask is tested against the camera's areas
};

// PlacedObject::fadeCullMode: how distance and the camera planes cull and fade the object.
enum PlacedFadeCullMode {
    PLACED_FADE_CULL_NONE = 0,
    PLACED_FADE_CULL_PER_PART = 1,        // each model part, by its own draw distances
    PLACED_FADE_CULL_WHOLE = 2,           // the object as a whole, by fadeDistanceFar and fadeDistanceNear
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
    PlacedObject* object;   // never read (the only handler, OnTrailAnchorEnded, reads only before)
    Vec4 before;
};

#endif
