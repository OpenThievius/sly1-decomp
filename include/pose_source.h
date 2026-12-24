// SPDX-License-Identifier: CC0-1.0
// The pose sources of a placed object (placed_object.h): each gives the object some parts of its local
// pose (in its parent's frame), one method and one mode for each part. The parts are the position and
// velocity, the rotation and spin (with the twist of the object's two-segment chain), the scale matrix
// and the weights of the model's morph channels.
//
// They are records of the world's pool (World::poseSourcePool: CreatePoseSource takes one, its release
// method gives it back) in the object's list PlacedObject::poseSources, highest key first. For each part
// the first source whose mode is set gives it (ChooseActivePoseSources), and once per frame the object
// moves toward its sources as their modes say (ApplyPoseSourcePosition, ApplyPoseSourceRotation,
// ApplyPoseSourceMorphWeight). Each kind of source is a method table with a struct under PoseSource.
//
// With them: the animation player (AnimationPlayer), which drives the track sources, and the link
// record (LinkRecord), the fixed offsets, the followed frame and the chain of an object.
#ifndef POSE_SOURCE_H
#define POSE_SOURCE_H

#include "activation_group.h"   // ObjectSet
#include "placed_object.h"
#include "shapes.h"   // Mat4A
#include "value_range.h"
#include "functions/animation.h"
struct PlayingSound;    // playing_sound.h
struct TransformObject; // transform_object.h

struct Animation;     // an animation (animation.h)
struct AnimEvent;     // an animation event (animation.h)
struct PoseSource;

typedef void (*PoseSourceInitFn)(PoseSource* self, PlacedObject* owner);
typedef void (*PoseSourceCopyFn)(PoseSource* self, PoseSource* src);
typedef void (*PoseSourceReleaseFn)(PoseSource* self, s32 flags);
typedef void (*PoseSourceUpdateFn)(PoseSource* self, f32 dt);
typedef void (*PoseSourceGetPositionFn)(PoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity);
typedef void (*PoseSourceGetRotationFn)(PoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin);
typedef void (*PoseSourceGetChainTwistFn)(PoseSource* self, f32* outTwist, f32* outRate);
typedef void (*PoseSourceGetScaleMatrixFn)(PoseSource* self, Mat3* out);
typedef f32 (*PoseSourceGetMorphWeightFn)(PoseSource* self, s32 channel);

// The methods of a kind of pose source. The poses are those lead seconds ahead of now.
struct PoseSourceMethods {
    PoseSourceInitFn init;
    PoseSourceCopyFn copy;  // copies src, keeping the owner and the list links
    PoseSourceReleaseFn release; // PoseSourceReleaseFlag bits
    PoseSourceUpdateFn update; // every frame (UpdatePlacedObject), or 0
    PoseSourceGetPositionFn getPosition;
    PoseSourceGetRotationFn getRotation;
    PoseSourceGetChainTwistFn getChainTwist;
    PoseSourceGetScaleMatrixFn getScaleMatrix;
    PoseSourceGetMorphWeightFn getMorphWeight;
    void* reserved;         // 0 in every table
};

// The release method's flags: which of the owner's motions, once no source gives it any more, is brought in line
// with its anchors, or stopped (ReleasePoseSource).
enum PoseSourceReleaseFlag {
    RELEASE_CONSTRAIN_VELOCITY = 0x1,
    RELEASE_CONSTRAIN_SPIN = 0x2,
    RELEASE_UNUSED = 0x4,
    RELEASE_CONSTRAIN_ALL = RELEASE_CONSTRAIN_VELOCITY | RELEASE_CONSTRAIN_SPIN | RELEASE_UNUSED,
};

// How the owner follows a part of its pose (PoseSource::positionMode, rotationMode, scaleMode, morphMode).
enum PoseSourceMode {
    POSE_SOURCE_MODE_UNSET = -1,        // not given here: the next source down the list is asked
    POSE_SOURCE_MODE_END_OF_CHAIN = 0,  // no source further down is asked: the owner's own pose
    POSE_SOURCE_MODE_SPRING = 1,        // pulled toward the source by a damped spring
    POSE_SOURCE_MODE_SNAP = 2,          // copied from the source
    POSE_SOURCE_MODE_RAMP = 3,          // approached at a ramped speed, then settled
    POSE_SOURCE_MODE_TIMED_BLEND = 4,   // blended to arrive exactly at endTime
    POSE_SOURCE_MODE_SELF_DRIVEN = 5,   // not applied: the owner moves itself, steering after the source
                                        // (ComputeFollowSteering)
    POSE_SOURCE_MODE_RAMP_BY_END = 6,   // ramped, but fast enough to arrive by endTime
    POSE_SOURCE_MODE_SETTLED = 7,       // arrived: copied like POSE_SOURCE_MODE_SNAP
    POSE_SOURCE_MODE_RAMP_HOLD = 9,     // ramped, and never marked settled
};

// The key of the offset source a part of the player, a hover blaster or a turret van is moved by
// (AddOffsetPoseSource): it offsets what the part's animations of a lower key give.
#define POSE_SOURCE_KEY_PART_OFFSET 5

// The links in the owner's list.
struct PoseSourceLink {
    PoseSource* next;
    PoseSource* prev;
};

struct PoseSource {
    const PoseSourceMethods* vt;
    PlacedObject* owner;
    PoseSourceLink link;    // in PlacedObject::poseSources
    s32 positionMode : 8;   // a PoseSourceMode for each part; rotationMode covers the chain twist too
    s32 rotationMode : 8;
    s32 scaleMode : 8;
    s32 morphMode : 8;
    s32 key;                // the list is kept in descending key order (InsertPoseSource, SortPoseSources)
    f32 endTime;            // the clock time a timed mode arrives at
};

// g_storedPoseSourceMethods: gives the pose it holds, the owner's rest pose until something sets it.
// g_offsetPoseSourceMethods: adds the pose it holds, no offset until something sets it, to that of
// the next source down the list.
struct StoredPoseSource : PoseSource {
    Vec4 pos;
    Vec4 velocity;
    Mat3 rot;
    Vec4 spin;
    f32 chainTwist;
    f32 chainTwistRate;
    Mat3 scale;
    s32 morphWeightCount;   // unused
    f32* morphWeights;      // the model's default weights (PlacedObjectModel::defaultMorphWeights)
};

// g_linkedPoseSourceMethods: gives a pose kept elsewhere, the owner's rest pose until something points
// it at another (SelectMorphPreset points morphWeights at a preset).
struct LinkedPoseSource : PoseSource {
    Vec4* pos;
    const Vec4* velocity;
    Mat3* rot;
    const Vec4* spin;
    f32* chainTwist;
    const f32* chainTwistRate;
    const Mat3* scale;
    s32* morphWeightCount;  // unused
    f32* morphWeights;
};

// g_velocityAimPoseSourceMethods: turns the owner along its velocity, leaning into its
// acceleration (GetVelocityAimRotation).
struct VelocityAimPoseSource : PoseSource {
    f32 tiltScale;          // the share of the acceleration it leans by, 1.0 at set-up
    f32 sampleTime;         // the seconds ahead the acceleration is measured over, 0.25 at set-up
};

// g_layerSumPoseSourceMethods: gives the rest pose with the offsets from it that the sources after it give
// added up (SumLayerPositions, SumLayerRotations).
struct LayerSumPoseSource : PoseSource {
    s32 count;              // how many of the sources that give a pose it adds; the player sets 2
};

// The links in a player's list (AnimationPlayer::followers).
struct TrackPoseSource;
struct TrackPoseSourceLink {
    TrackPoseSource* next;
    TrackPoseSource* prev;
};

// g_trackPoseSourceMethods: gives the pose a track of an animation has at its player's time.
struct AnimationPlayer;
struct TrackPoseSource : PoseSource {
    AnimationPlayer* player;
    TrackPoseSourceLink playerLink;
    s32 trackIndex;         // in Animation::tracks
};

// One axis of an aim (TargetAimPoseSource::yaw and pitch): a quadratic of the angle toward the target
// and the range its result is clamped to.
struct AimAxis {
    PaddedQuadratic curve;
    ValueRange limits;

    f32 Apply(f32 t) { return limits.Limit(curve.Eval(t)); }
};

// g_targetAimPoseSourceMethods: turns the owner toward a target (GetAimRotation).
struct TargetAimPoseSource : PoseSource {
    s32 hasTarget;
    s32 targetId;           // the target's id until it is found, -1 for none
    BaseObject* target;
    Vec4 point;             // the point aimed at, in the target's frame
    f32 aimRange;           // how far away a target is aimed at; also picks nearKey or farKey, 800.0 at set-up
    s32 nearKey;            // the key taken while the target is within aimRange, 1 at set-up
    s32 farKey;             // the key taken while it is beyond, -1 at set-up
    s32 hold;               // while set, the owner keeps the rotation it has
    AimAxis yaw;
    AimAxis pitch;
};

// LinkRecord::flags: the parts of the record the level data holds (LoadLinkRecord reads them), and
// LINK_RESOLVED once ResolveLinkRecordObjects has turned the stored ids into objects.
enum LinkRecordFlag {
    LINK_INNER_ROTATION = 0x1,      // innerRotation
    LINK_OUTER_ROTATION = 0x2,      // outerRotation
    LINK_FOLLOW_POSITION = 0x4,     // the owner's position is in followed's frame, not its parent's
    LINK_FOLLOW_ROTATION = 0x8,     // the owner's rotation is in followed's frame, not its parent's
    LINK_FOLLOWS_FRAME = LINK_FOLLOW_POSITION | LINK_FOLLOW_ROTATION,
    LINK_CHAIN_SEGMENT = 0x10,      // the owner is a segment of the two-segment chain chainOwner poses
    LINK_TWO_SEGMENT_CHAIN = 0x20,  // the owner is the target a two-segment chain (an arm or a leg) reaches for
    LINK_EYE = 0x40,                // the owner is an eye that looks at gazeTarget (AimEyeAnimator)
    LINK_OWN_DRAW_MATRIX = 0x80,    // the record keeps the owner's draw matrix
    LINK_RESOLVED = 0x8000,
};

// LinkRecord::chainFlags.
enum LinkChainFlag {
    LINK_CHAIN_FOLLOW_VELOCITY = 0x1, // the segments' spins follow the target's motion, else they are 0; never set
    LINK_CHAIN_LIMIT_REACH = 0x2,     // a target out of reach is pulled in to the chain's full length
};

// How a placed object hangs on others besides its parent (PlacedObject::linkRecord). The fixed rotations
// make a pose source's rotation R into outerRotation R innerRotation (ApplyObjectFrameOffsetToPose);
// flags say which of the rest is there. An object the level data names is an id until resolved.
struct LinkRecord {
    Mat3 innerRotation;             // the identity without its flag, as the outer one
    Mat3 outerRotation;
    union {
        Mat4A drawMatrix;           // LINK_OWN_DRAW_MATRIX: the last matrix it was drawn with (DrawPlacedObject)
        struct {
            Vec4 chainTarget;       // LINK_TWO_SEGMENT_CHAIN: the point the chain's tip reaches for, in the owner's frame
            Vec4 chainTipOffset;    // the tip, in the lower segment's frame
        };
        struct {
            union {
                PlacedObject* followed;     // LINK_FOLLOWS_FRAME
                PlacedObject* chainOwner;   // LINK_CHAIN_SEGMENT: the object whose record poses the chain
                s32 chainOwnerId;
                BaseObject* eyeCenter;      // LINK_EYE: a point at the eyeball's center
                s32 eyeCenterId;
            };
            union {
                s32 chainDirty;             // LINK_CHAIN_SEGMENT: the chain is to be posed again (SolveTwoBoneChain)
                BaseObject* gazeTarget;     // LINK_EYE: a point the eye looks at
                s32 gazeTargetId;
            };
            u8 reservedChain[24];           // chainTarget and chainTipOffset
            PlacedObject* upperSegment;     // LINK_TWO_SEGMENT_CHAIN: the parent of lowerSegment
            union {
                PlacedObject* lowerSegment;
                s32 lowerSegmentId;
            };
            PlacedObject* chainTop;         // the nearest ancestor the owner shares with the chain
            f32 restChainTwist;
            f32 chainTwist;                 // the chain's turn about the line from its upper joint to the target
            f32 chainTwistRate;
            s32 chainFlags;                 // LinkChainFlag bits
        };
    };
    s32 unscaleByParent;            // the owner is drawn without its parent's scale (DrawPlacedObjectTree)
    s32 hasDrawMatrix;              // whether drawMatrix was set by the last draw
    u8 reserved[8];
    s32 flags;                      // LinkRecordFlag bits
};

// The flags an animation player is created with (CreateAnimationPlayer).
enum AnimationPlayerFlag {
    ANIMATION_PLAYER_FOLLOW_CURVES = 0x1, // the objects ramp to the animation's pose, whatever their own modes
    ANIMATION_PLAYER_SEEK_EVENTS = 0x2,   // of the earlier events, those that set a lasting state, the markers and the
                                          // starts of animations run too, up to a stop event (RunSeekAnimationEvents)
    ANIMATION_PLAYER_FORCE_POSES = 0x4,   // all the objects are put in the first pose at once, not only the snapping ones
};

// The most roots an animation player drives (AnimationPlayer::rootStore), one per object tree.
#define ANIMATION_PLAYER_ROOT_CAPACITY 32

// A playing animation: a record of the world's pool (World::animationPlayerPool, NewAnimationPlayer) that
// moves its time along the animation and runs its events. Each object the animation moves has a track
// source that reads the pose at that time.
struct AnimationPlayer {
    const ClassHead* desc;  // g_animationPlayerClass
    u8 reservedHead[4];
    Animation* anim;
    BaseObject* object;     // the object it is played on, told of its events first (NotifyAnimationPlayerCallbacks)
    f32 delay;              // the time it still waits before it runs on
    f32 time;               // seconds into the animation, kept within it by its end mode (ApplyAnimationLoopMode)
    f32 speed;
    f32 speedScale;         // multiplies each speed it is given (SetAnimationPlayerSpeed)
    s32 nextEventIndex;     // the next of the animation's timed events
    // Whether it holds the world's pad-select flag (SetAnimationPlayerPadSelect); unsigned in the PAL version.
#ifdef VERSION_EU
    u8 padSelect;
#else
    s8 padSelect;
#endif
    TrackPoseSource* driven; // the source whose object the player slows down for as it falls behind
    AnimEvent* positionFalloff; // the drive event slowing it by the object's distance from the track
    AnimEvent* rotationFalloff; // the drive event slowing it by the object's angle from the track
    AnimationPlayer* next;  // in World::animationPlayers or World::stepClockAnimationPlayers
    AnimationPlayer* prev;
    AnimationPlayer* animNext; // in Animation::players
    AnimationPlayer* animPrev;
    ObjectList followers;   // its track sources, linked at TrackPoseSource::playerLink
    PlayingSound* sound;    // the looping sound a sound event started, or null
    ObjectSet roots;        // the roots of the object trees it moves, grouped while it plays (RegisterActivationGroup)
    PlacedObject* rootStore[ANIMATION_PLAYER_ROOT_CAPACITY]; // where roots keeps its objects
    ObjectCallback* callbacks; // told of its events (NotifyAnimationPlayerCallbacks)
    s32 sortKey;            // never set; a script reads it as the key of its track sources
};

typedef char check_AimAxis[sizeof(AimAxis) == 0x20 ? 1 : -1];
typedef char check_PoseSource[sizeof(PoseSource) == 0x1C ? 1 : -1];
typedef char check_PoseSourceMethods[sizeof(PoseSourceMethods) == 0x28 ? 1 : -1];
typedef char check_StoredPoseSource[sizeof(StoredPoseSource) == 0xD0 ? 1 : -1];
typedef char check_LinkedPoseSource[sizeof(LinkedPoseSource) == 0x40 ? 1 : -1];
typedef char check_TrackPoseSource[sizeof(TrackPoseSource) == 0x2C ? 1 : -1];
typedef char check_TargetAimPoseSource[sizeof(TargetAimPoseSource) == 0x90 ? 1 : -1];
typedef char check_LinkRecord[sizeof(LinkRecord) == 0xC0 ? 1 : -1];
typedef char check_AnimationPlayer[sizeof(AnimationPlayer) == 0xEC ? 1 : -1];

// Returns the object whose frame an object's position (LINK_FOLLOW_POSITION in flags) or rotation (LINK_FOLLOW_ROTATION) is
// in: the one it follows, or else its parent. With both flags, the one it follows for either.
inline PlacedObject* GetFrameObject(const PlacedObject* self, s32 flags)
{
    LinkRecord* link = self->linkRecord;
    if (link && (link->flags & flags)) {
        return link->followed;
    }
    return self->parent;
}

// Stops the player in *player, if there is one, and clears it.
static inline void StopAndClearAnimationPlayer(AnimationPlayer** player)
{
    if (*player) {
        StopAnimationPlayer(*player);
        *player = NULL;
    }
}

// The same, but only once the player's speed is 0, as it is when its animation has ended.
static inline void StopAndClearFinishedAnimationPlayer(AnimationPlayer** player)
{
    if (*player && (*player)->speed == 0.0f) {
        StopAnimationPlayer(*player);
        *player = NULL;
    }
}

#endif
