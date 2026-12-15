// SPDX-License-Identifier: CC0-1.0
// Class 0x46 (descriptor g_dartClass, 0x590 bytes): a dart, placed in A Cunning Disguise and A Daring Rescue. A dart
// shooter (class 0x23, masked_collider.h) takes one from the world's shared queue (+0x1C78) and
// fires it at Sly or at a rat; it flies straight, knocks Sly back unless he is in a barrel (class
// 0x3A), sticks in a barrel (plays its landing clip and fades after its delay) and goes back to
// the queue, as the darts of the game's booby-trapped rugs and dart shooters do. SetDartState
// sets its state; the update method, UpdateDart, runs it. Written for this project from what the
// game's code does.
#ifndef DART_H
#define DART_H

#include "collider.h"
#include "unaligned_word.h"

struct DartShooter;     // masked_collider.h
struct MemberObject;    // transform_object.h
struct AnimationPlayer; // attachment.h
struct BufferedStream;

// A dart's states (Dart::state; SetDartState).
enum DartState {
    DART_STATE_NONE = -1,       // just set up
    DART_STATE_FREE = 0,        // in the world's queue of free darts (AddToWorldQueue)
    DART_STATE_HELD = 1,        // taken by a shooter, waiting at its saved pose to be fired (AcquireDart)
    DART_STATE_THROWN = 2,      // in flight toward its target (UpdateThrownDart)
    DART_STATE_SETTLING = 3,    // stuck in a barrel, playing its landing clip
    DART_STATE_LANDED = 4,      // stuck; fades once its delay is over, unless Sly is in its barrel
    DART_STATE_FADING = 5,      // fading out, to go back to the free queue
};

struct Dart : Collider {
    s32 state;              // SetDartState (-1 at set-up, 0 on entering the world)
    f32 stateTime;          // the clock when the state changed (g_gameTime)
    f32 flightSpeed;        // thrown, the speed it flies at toward flightTarget (UpdateThrownDart)
    f32 throwEventValue;    // handed to SendPointEventToWorldListener when it is thrown (ThrowHeldDart)
    f32 landEventValue;     // handed to SendPointEventToWorldListener when it lands (UpdateThrownDart)
    f32 fadeOutTime;        // handed to FadeOutPlacedObject when the state becomes 5
    f32 delay;              // the update method waits this long in state 4
    UnalignedDword ownWords; // the object's own eight bytes at an odd word offset, kept across a copy (CopyDart)
    Animation* landingClip; // the clip it plays as it comes to rest on a barrel (UpdateThrownDart)
    AnimationPlayer* landingPlayer; // the player of its landing clip, whose end (notification 6) clears it (the notification handler)
    Collider* flightTarget; // thrown (state 2), the object it flies at (UpdateThrownDart); cleared when the state leaves 2
    f32 flightTime;         // thrown, the time it takes to reach its target at flightSpeed (ThrowHeldDart)
    f32 aimHeight;          // thrown, the height above flightTarget it aims at (UpdateThrownDart)
    DartShooter* taker;     // the dart shooter (class 0x23) that took it (AcquireDart; TestDartShooterIgnoresContact)
    MemberObject* memberGroup; // the member (class 0x77) or member group (0x78) FindOrBuildMemberGroup finds (the load method); told where it landed (UpdateThrownDart)
};

typedef char check_Dart[sizeof(Dart) == 0x590 ? 1 : -1];

#endif
