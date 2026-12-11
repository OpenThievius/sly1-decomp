// SPDX-License-Identifier: CC0-1.0
// The file from 0x1D6CB0 to 0x1D7100 (its .data from 0x275188): the explosive hat (class 0x3F,
// ExplosiveHat), the Mine power-up: the player's drop of it, its contact test, its run (a spin and
// a forward push until it touches something) and its stop; then InitHitRequest. Both edges are
// choices: retail shows no file edge from player_contact.cpp's start (0x1D62E0) to
// path_follower_helpers.cpp (0x1D8E40), whose .data runs on with no padding of a file's own and
// no static initializer. The player's last data (g_attachedContactRamp) is read by
// ApplyPlayerAttachedSetContact, which ends at 0x1D6CB0, and this file's first
// (g_explosiveHatSpinRate) by StepExplosiveHat at 0x1D6DD8, so the cut before it could lie at
// 0x1D6CB0, 0x1D6DA0 or 0x1D6DD8; it is at 0x1D6CB0, DropPlayerExplosiveHat, where the hat's
// functions begin. The cut after it is at the output buffer's start (output_buffer.cpp, whose
// head gives the range), after the linker remnant func_001D70E8, so InitHitRequest, which reads no
// data, stays here. Its name is ours, after the class. Written for this project from what retail's
// code does.
#include "common.h"
#include "game_clock.h"
#include "asm_func.h"
#include "child_group_object.h"
#include "object_message.h"
#include "globals.h"
#include "functions/base_object.h"
#include "functions/child_group_object.h"
#include "functions/collider.h"
#include "functions/matrix.h"
#include "functions/script_builtins.h"

typedef int Quadword __attribute__((mode(TI)));

extern "C" void* FillMemory(void* p, s32 value, s32 size);

float g_explosiveHatSpinRate = 10.0f;
float g_explosiveHatPushSpeed = 50.0f;
float g_explosiveHatRotationPull[4] = {0.0f, 45.0f, 0.0f, 0.0f};
float g_explosiveHatRotationTurn[4] = {0.0f, 2.5f, 0.0f, 0.0f};
float g_explosiveHatPositionTurn[4] = {0.0f, 7.5f, 0.0f, 0.0f};
float g_explosiveHatAgeCurve[4] = {0.0f, 4.0f, 0.0f, 0.0f};

// Drops the player's explosive hat (the Mine power-up): the script built-in
// DropScriptPlayerExplosiveHat calls it [inference: from the mine-drop clip's script,
// Player::mineDropAnim]. The hat takes the place of the first attached of wornHats (the hats Sly
// wears [inference]), else of hatDropMount, moves to the world root, starts running
// (StepExplosiveHat spins it and pushes it forward until it touches something), and the worn one
// is taken out of the world.
void DropPlayerExplosiveHat(Player* self)
{
    ExplosiveHat* hat = self->mine;
    if (hat != 0) {
        BaseObject* target = 0;
        u32 i = 0;
        while (i < 4) {
            target = self->wornHats[i];
            if (target != 0 && IsObjectAttached(target) != 0) {
                break;
            }
            i++;
        }
        if (i >= 4) {
            target = self->hatDropMount;
        }
        hat->desc->addToParent(hat);
        hat->desc02()->reparent(hat, 0);
        hat->desc02()->copyFrameFrom(hat, (PlacedObject*)target);
        hat->startTime = g_gameClock.time;
        hat->running = 1;
        if (target != self->hatDropMount) {
            target->desc->removeFromParent(target);
        }
    }
}

// Slot 56: the explosive hat ignores the player; anything else the ordinary collider test decides.
s32 TestExplosiveHatIgnoresContact(ExplosiveHat* self, Collider* value)
{
    if (value == g_player) {
        return 1;
    }
    return TestCollidersIgnoreContact(self, value);
}

// scale times the vector at source, into dst (the quadword helpers' product).
static inline void StoreScaledQuadword(Vec4* dst, f32 scale, f32* source)
{
    Quadword scaleQuad;
    StoreFloatAsQuadword((u128*)&scaleQuad, scale);
    Quadword scaleArg = scaleQuad;
    Quadword vector;
    CopyQuadword((u128*)&vector, source);
    StoreQuadword((u128*)dst, ScaleQuadword(scaleArg, vector));
}

// Per-frame update of the explosive hat: steers it upright, and while running (from its drop until
// it touches something) adds a spin about its up axis, a forward push and gains that grow with
// its age.
void StepExplosiveHat(ExplosiveHat* self, f32 dt)
{
    Mat3 upright;
    Vec4 push;
    Vec4 spin;
    Vec4 rotationPull;
    Vec4 turnGains;
    StepCollider(self, dt);
    // Gains that grow with its age (0 to 1 over a quarter second); it spins and pushes forward
    // only while running.
    f32 since = g_gameClock.time - self->startTime;
    f32 age = g_unitRange.Limit(g_explosiveHatAgeCurve[0] + since * (g_explosiveHatAgeCurve[1] + since * g_explosiveHatAgeCurve[2]));
    // Turn toward upright, spinning about its up axis while running
    RotateMatrixUpright(&self->rot, 0, &upright);
    StoreScaledQuadword(&rotationPull, age, g_explosiveHatRotationPull);
    StoreScaledQuadword(&turnGains, age, g_explosiveHatRotationTurn);
    if (self->running != 0) {
        Vu0::Q(spin) = Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::ScalarAt(g_explosiveHatSpinRate));
    } else {
        spin = g_zeroVector;
        rotationPull = *(Vec4*)&g_zeroQuad;
    }
    SteerColliderTowardRotation(self, &upright, (f32*)&rotationPull, &spin, (f32*)&turnGains, dt);
    // Push along its forward axis while running
    if (self->running != 0) {
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->rot.r[0]), Vu0::ScalarAt(g_explosiveHatPushSpeed));
    } else {
        push = g_zeroVector;
    }
    StoreScaledQuadword(&turnGains, age, g_explosiveHatPositionTurn);
    SteerColliderTowardPosition(self, 0, 0, &push, (f32*)&turnGains, dt);
}

// Handles the contact as the child group object does and then stops the hat's run.
void StopExplosiveHat(ExplosiveHat* self, ContactPair* pair, s32 kind)
{
    HandleChildGroupObjectContact(self, pair, kind);
    self->running = 0;
}

// Handles the child group notification (which sets off the blast at once when it is aimed at the
// hat and contactMode allows it) and, for message 10 aimed at this hat, stops its run.
void HandleExplosiveHatNotification(ExplosiveHat* self, s32 kind, ObjectMessage* message)
{
    HandleChildGroupNotification(self, kind, message);
    if (kind == OBJECT_NOTIFY_CONTACT_BEGAN && message->target == self) {
        ((ExplosiveHat*)message->target)->running = 0;
    }
}

// Clears the 16 bytes of the request and fills in its kind and source (the source is also the
// callback's context).
void InitHitRequest(HitRequest* self, s32 kind, void* source) { FillMemory(self, 0, sizeof(*self)); self->source = (PlacedObject*)source; self->kind = kind; self->context = source; }

LINKER_REMNANT(func_001D70E8);
