// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "movie.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "vu0.h"
#include "child_group_object.h"
#include "attachment.h"
#include "shapes.h"
#include "object_link.h"
#include "stream_reader.h"
#include "stream_reader_window.h"
#include "key_id.h"
#include "identity_key.h"
#include "pad_record.h"
#include "game_progress.h"
#include "globals.h"
#include "movie_player.h"
#include "thread_params.h"
#include "packet_writer.h"
#include "list_iter.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"
#include "functions/disc_access.h"
#include "functions/display.h"
#include "functions/game_clock.h"
#include "functions/heap.h"
#include "functions/iop_commands.h"
#include "functions/matrix.h"
#include "functions/mpeg_decoder.h"
#include "functions/mpeg_demultiplexer.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/ring_buffer.h"
#include "functions/sound_system.h"
#include "functions/text_format.h"
#include "functions/warp_menu.h"
#include "functions/game_progress.h"

// A transfer to the IOP's memory, as StartIopDma takes it.
struct IopDmaTransfer {
    s32 src;    // the EE address
    s32 dest;   // the IOP address
    void* size;
    s32 attr;
};

// A block of data the decoder hands a stream callback.
struct MovieDataBlock { u8 pad0[8]; u8* data; s32 size; };

struct AttachedTransformFrame {
    Vec4 q00;
    Vec4 q10;
    Vec4 q20;
    Mat3 tbl30;
    Vec4 q60;
    u8 pad70[0xA0 - 0x70];
    Mat4A blkA0;
    u8 padE0[0xF0 - 0xE0];
    Mat4A blkF0;
};

extern u8 g_movieDataRingBuffer[];
extern DmaChannel* g_gifChannel;
extern u8 g_movieCrcTable[];
extern s32 g_fieldOffsetMode;
extern const u32 g_movieKeys[128];
extern u8 g_packetBufferMemory[];
extern s32 g_discSectorCheckState;
extern u8 g_movieDecodeThreadStack[];
extern u8 g_globalPointer[];
extern s32 g_movieDecodeThread;
extern u8 g_movieDecoderWork[];
extern u8 g_moviePictureBuffer[];
extern u8 g_movieVideoRingBuffer[];
extern u8 g_movieUploadPacket[];
extern u8 g_movieDrawPacket[];
extern u8 g_moviePlayerChecksumEnd[];

extern "C" void SyncDataCache(s32 a);
extern "C" void* StartIopDma(IopDmaTransfer* span, s32 n);
extern "C" s32 GetIopDmaStatus(void* obj);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 PostSemaphore(s32 sema);
extern "C" void* FillMemory(void* p, s32 value, s32 size);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);
s32 MakeThread(ThreadParams* p);

// This file's functions.
void LaunchContactListObject(ContactListObject* self);
s32 FindKeyIndex(IdentityKey* key);
const char* GetMovieTitle(s32 index);
void QueueMovieByIndex(s32 idx);
void QueueMovieWithSuccessor(s32 idx, u32 n);
void RunMovieDecodeThread(void);
void CreateMovieDecodeThread(void);
void InitIopRingSink(IopRingSink* self, s32 capacity, s32 iopBase);
void ResetIopRingSink(IopRingSink* c);
s32 WriteIopRingBlock(IopRingSink* p, s32 size, u8* buf);
void UpdateIopRingSink(IopRingSink* self);
s32 StartMovieStream(MovieStream* self);
void ResetMovieStream(MovieStream* self);
void StopMovieStream(MovieStream* self);
s32 FeedMovieStream(MovieStream* self, s32 left, u8* right);
void UpdateMovieStream(MovieStream* self);
s32 AcceptMovieDataIntoRing(void* decoder, MovieDataBlock* block, MoviePlayer* player);
s32 PassMovieDataToStream(void* decoder, MovieDataBlock* block, MoviePlayer* player);
s32 FlushMovieToIpu(void* decoder, void* message, MoviePlayer* self);
s32 FeedMovieDecoderWithoutWaiting(void* decoder, s32 message, MoviePlayer* player);
s32 AcceptMovieDecoderEvent(void);
void UploadMovieFrame(void* packetMemory, u8* addr, s32 width, s32 height);
void DrawMovieFrame(void* self, s32 width, s32 height);
void QueueMovie(MoviePlayer* self, void* p);
void PlayQueuedMovies(MoviePlayer* self);
void PlayMovie(MoviePlayer* self, IdentityKey* key);
void InitMoviePlayback(MoviePlayer* self, void* v);
void AdvanceCodeChecksum(MoviePlayer* self);
void StepMovieFrame(MoviePlayer* self);
void FinishMovie(MoviePlayer* self);
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait);

struct SameMovieKey {
    static s32 Of(IdentityKey* a, const IdentityKey* b)
    {
        if (a == b) return 1;
        if (!a) return 0;
        if (!b) return 0;
        return ((a->words[2] ^ a->words[6]) ^ (b->words[2] ^ b->words[6])) == 0;
    }
};

struct KeyIdOfMovie {
    static s32 Of(KeyId* p, IdentityKey* key)
    {
        ClearKeyId(p);
        s32 ok;
        if (!key) {
            ok = 0;
        } else {
            u32 t = key->words[1] ^ key->words[7];
            p->k1 = t;
            p->k0 = key->words[0] ^ key->words[5];
            ok = t != 0;
        }
        return ok;
    }
};

struct ReaderEmpty {
    static bool Of(StreamReaderWindow* b) { return b->readyLength == b->usedLength; }
};

ObjectLink g_contactListObjectLinks[1] = { { 2, 0x317, 0x6B0 } };
f32 g_movieFrameLookahead = 0.5f;
// Each movie's title (movie.h), shown by the hideout's movie selector.
const char* g_movieTitles[MOVIE_COUNT] = {
    "The Secret Police File",
    "The Tokyo Police File",
    "The Making Of Sly Cooper",
    "Commercials & Outtakes",
    "Tide of Terror",
    "Raleigh Hung out to Dry",
    "Sunset Snake Eyes",
    "Muggshot Busted",
    "Vicious Voodoo",
    "Mz Ruby Vexed",
    "Fire in the Sky",
    "The Panda King on Ice",
    "The Cold Heart of Hate",
    "Ten Seconds",
    "The Thievius Raccoonus",
    "Credits"
};
MoviePlayer g_moviePlayer;
s32 g_movieChecksumFailed;
s32 g_keyedMovieWatched;

// Initialises the child group object and marks it ready.
void InitContactListObject(ContactListObject* self)
{
    InitChildGroupObject(self);
    self->ready = 1;
}

// Loads the child group object, resolves its links and sets flag bit 40 (clearing bit 41).
void LoadContactListObject(ContactListObject* self, BufferedStream* stream)
{
    u64 mask = (u64)(s64)-0x301;
    u64 set = 0x8000;
    LoadChildGroupObject(self, stream);
    ResolveObjectLinks(self, 1, g_contactListObjectLinks);
    mask <<= 16;
    mask |= 0xFFFF;
    mask <<= 16;
    mask |= 0xFFFF;
    set <<= 25;
    self->flags = (self->flags & mask) | set;
}

// Unregisters the collider and stops its animation player.
void UnregisterContactListObject(ContactListObject* self)
{
    UnregisterCollider(self);
    void* p = self->animationPlayer;
    if (p != 0) {
        StopAnimationPlayer((AnimationPlayer*)p);
        self->animationPlayer = 0;
    }
}

// Moves the collider with its position and orientation attachments set aside for the move,
// after rebuilding its basis from its velocity when it is ready.
void MoveContactListObject(ContactListObject* self, s32 flag, f32 dt)
{
    if (self->ready != 0) {
        BuildBasisFromX(&self->velocity, &self->rot);
    }
    s32 savedPosition = (s32)self->positionAttachment;
    s32 savedOrientation = (s32)self->orientationAttachment;
    self->positionAttachment = 0;
    self->orientationAttachment = 0;
    MoveCollider(self, dt, flag);
    self->positionAttachment = (Attachment*)savedPosition;
    self->orientationAttachment = (Attachment*)savedOrientation;
}

// Attaches the object to an anchor object at an offset, starts its animation player if it has an
// animation, and, when it is ready and moving, turns it to face its velocity.
void LaunchContactListObject(ContactListObject* self, PlacedObject* a, Vec4* v)
{
    self->anchorObject = a;
    self->anchorOffset = *v;
    if (self->animation != 0) {
        CreateAnimationPlayerWithoutPresetTargets(self->animation, self, 0.0f, 1.0f, 0, (AnimationPlayer**)&self->animationPlayer);
    }
    if (self->ready != 0) {
        s32 still = 0;
        if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(self->velocity))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(self->velocity))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(self->velocity))) < 0.0001f) {
            still = 1;
        }
        if (!still) {
            Mat3 m;
            BuildBasisFromX(&self->velocity, &m);
            self->desc02()->setRotation(self, &m);
        }
    }
}

// Applies the object's transform to the camera: directly when it has no attachments, otherwise the
// position and orientation attachment's values (the origin or the identity where one is missing)
// are combined with the object's own transform first. Skipped when the object has flag bit 32 set.
void ApplyContactListAttachments(ContactListObject* self, void* in1, void* in2)
{
    AttachedTransformFrame f;

    if ((self->flags & 0x100000000ULL) == 0) {
        if (self->positionAttachment == 0 && self->orientationAttachment == 0) {
            ApplyPlacedObjectTransform(self, (Camera*)in1, (ScaledTransform*)in2);
        } else {
            if (self->positionAttachment != 0) {
                self->positionAttachment->vt->getPos(self->positionAttachment, 0.0f, &f.q00, &f.q10);
            } else {
                f.q00 = g_zeroVector;
            }
            if (self->orientationAttachment != 0) {
                self->orientationAttachment->vt->getRot(self->orientationAttachment, 0.0f, &f.tbl30, &f.q20);
            } else {
                f.tbl30 = g_identityMatrix;
            }
            BuildPlacedObjectTransform(self, (Quad16*)in2, (ScaledTransform*)&f.blkA0);
            BuildMatrixFromRotationAndTranslation((const Vec4*)&f, &f.tbl30, (Mat4A*)&f.q60);
            // retail's call passes the frame's own block as the result's place, which an
            // assignment of the returned matrix does not
            ((void (*)(Mat4A*, Mat4A*, Vec4*))MultiplyMatrices)(&f.blkF0, &f.blkA0, &f.q60);
            f.blkA0 = f.blkF0;
            ApplyPlacedObjectTransform(self, (Camera*)in1, (ScaledTransform*)&f.blkA0);
        }
    }
}

// Whether the object may touch key: its allowedContact object, anything matching one of its listed
// ids or kinds, or whatever the base collider test allows.
s32 TestContactListMayContact(ContactListObject* self, void* key)
{
    if (key == self->allowedContact) {
        return 1;
    }
    for (s32 i = 0; i < self->acceptedIdCount; i++) {
        if (MatchesObjectId((BaseObject*)key, self->acceptedIds[i]) != 0) {
            return 1;
        }
    }
    for (s32 j = 0; j < self->acceptedKindCount; j++) {
        if (IsObjectOfKind((BaseObject*)key, self->acceptedKinds[j]) != 0) {
            return 1;
        }
    }
    return TestCollidersMayContact(self, (Collider*)key);
}

// Adds an object id to the object's list of 4 ids it may contact.
void AddContactListId(ContactListObject* self, s32 item)
{
    u32 n = self->acceptedIdCount;
    if (n < 4) {
        self->acceptedIds[n] = item;
        self->acceptedIdCount = n + 1;
    }
}

// Adds a kind to the object's list of 4 kinds it may contact.
void AddContactListKind(ContactListObject* self, s32 value)
{
    s32 n = self->acceptedKindCount;
    if ((u32)n < 4) {
        self->acceptedKinds[n] = value;
        self->acceptedKindCount = n + 1;
    }
}

// Initialises the contact list object and sets its gravity to a fixed constant.
void InitContactListObjectWithoutGravity(ContactListObject* self)
{
    InitContactListObject(self);
    self->gravity = g_zeroVector;
}

// Launches the object as the base does, then sets its target velocity to the unit X direction
// of its velocity scaled by its speed.
void LaunchContactListObjectWithoutGravity(ContactListGlider* self, PlacedObject* target, Vec4* offset)
{
    LaunchContactListObject(self, target, offset);
    u128 speed = Vu0::ScalarAt(self->glideSpeed);
    Vu0::Q(self->goalVelocity) = Vu0::MulX(Vu0::NormalizeOrMoved(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)), speed);
}

// Steps the collider, then adds a force that pulls its velocity toward the target velocity
// within one step, its length clamped to the object's rate limit.
void StepContactListObjectWithoutGravity(ContactListGlider* self, f32 dt)
{
    Vec4 accel;
    Vec4 t;
    StepCollider(self, dt);
    Vu0::Q(t) = Vu0::FromFloat(dt);
    Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->goalVelocity), Vu0::Q(self->velocity)), Vu0::Q(t));
    ClampVectorLength(&accel, &accel, self->turnRate);
    AddColliderForce(self, &accel);
}

// Launches the object like LaunchContactListObject and sets the time at which it should reach the
// anchor: glideSpeed seconds from now when that is positive, otherwise computed from the distance to
// where the anchor will be and turnRate (at most four seconds).
void LaunchTimedContactListObject(ContactListGlider* self, PlacedObject* target, Vec4* offset)
{
    Mat3 rot;
    Vec4 d;
    Vec4 e;
    Vec4 pos;
    ColliderSpan hit;
    LaunchContactListObject(self, target, offset);
    f32 speed = self->glideSpeed;
    if (0.0f < speed) {
        self->arrivalTime = g_gameTime + speed;
    } else {
        ComputeObjectFrameAtTime(self->anchorObject, 0, g_movieFrameLookahead, &pos, &rot, 0, 0);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        Vu0::Q(d) = Vu0::MulX(Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        ClampVectorLength(&d, &d, self->turnRate * 0.75f);
        Vu0::Q(e) = Vu0::MulAddX(Vu0::Q(d), Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f));
        FindSegmentSphereSpan((Vec4*)&g_zeroVector, &d, &e, self->turnRate, 1, &hit);
        f32 x = hit.time[1];
        f32 m = 0.25f;
        m = m >? x;
        self->arrivalTime = g_gameTime + 1.0f / m;
    }
}

struct GliderListFrame {
    void* base;
    void* cur;
    s32 off;
    GliderListFrame* prev;
    GliderListFrame(ObjectList* l)
    {
        cur = l;
        base = l;
        GliderListFrame* p = (GliderListFrame*)g_activeListFrames;
        off = l->offset;
        g_activeListFrames = (ListFrame*)this;
        prev = p;
    }
    ~GliderListFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// Moves the glider-like contact list object one step of dt: until its end time it follows a Hermite
// curve to the anchor object's position a short time ahead, afterwards it coasts. Once ready it
// faces its velocity with up from gravity; then it steps its flagged children and calls method 12
// unless hold is set.
void MoveTimedContactListObject(ContactListGlider* self, s32 hold, f32 dt)
{
    Vec4 accel;
    f32 now = g_gameClock.time;
    if (now < self->arrivalTime) {
        // Until arrival: a Hermite step toward the anchor's point a moment ahead, arriving with
        // the goal velocity (or one from the remaining gap when none is set).
        Vec4 pos;
        Vec4 vel;
        Mat3 rot;
        f32 remain = self->arrivalTime - now + dt;
        ComputeObjectFrameAtTime(self->anchorObject, 0, g_movieFrameLookahead <? remain, &pos, &rot, 0, 0);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        s32 still = 0;
        if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(self->goalVelocity))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(self->goalVelocity))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(self->goalVelocity))) < 0.0001f) {
            still = 1;
        }
        if (still) {
            Vu0::Q(vel) = Vu0::MulXSum(Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f / remain), Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        } else {
            vel = self->goalVelocity;
        }
        Vec4 outPos;
        Vec4 outVel;
        EvaluateHermiteVectorSegment(remain, dt, 1.0f, &self->pos, &self->velocity, &pos, &vel, &outPos, &outVel, &accel);
        self->pos = outPos;
        self->velocity = outVel;
    } else {
        accel = g_zeroVector;
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
    }
    // Face the velocity, banked by the sideways part of the acceleration against gravity.
    if (self->ready != 0) {
        s32 still = 0;
        if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(self->velocity))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(self->velocity))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(self->velocity))) < 0.0001f) {
            still = 1;
        }
        if (!still) {
            Vec4 dir;
            Vec4 rest;
            Vu0::Set(dir, Vu0::NormalizeOrMoved(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)));
            SplitVectorAlongAxis(&accel, &self->rot.r[0], 0, &rest);
            u128 s = Vu0::Scalar(-1.0f);
            u128 b = Vu0::Q(rest);
            u128 a = Vu0::Q(g_currentWorld->gravity);
            u128 t = Vu0::ScalarAt(self->bankScale);
            Vu0::Q(rest) = Vu0::MulXSum(a, s, b, t);
            BuildBasisFromXAndZHint(&self->velocity, &rest, &self->rot);
        }
    }
    // Step the children that move with it, then let the class rebuild the frame.
    GliderListFrame f(&self->children);
    void* n;
    void* t = *(void**)f.base;
    f.cur = (u8*)t + f.off;
    n = t;
    if (n != 0) {
        do {
            if (((PlacedObject*)n)->desc->flags & 1) {
                ((PlacedObject*)n)->desc->move((PlacedObject*)n, dt, 1);
            }
            void* c = f.cur;
            s32 o = f.off;
            void* a = *(void**)c;
            f.cur = (u8*)a + o;
            n = a;
        } while (n != 0);
    }
    if (hold == 0) {
        if (self->desc->recomputeFrame != 0) {
            self->desc->recomputeFrame(self);
        }
    }
}

// The index (0 to 15) of the movie key equal to key, or -1.
s32 FindKeyIndex(IdentityKey* key)
{
    IdentityKey* p = (IdentityKey*)(u8*)g_movieKeys;
    s32 i = 0;
    s32 m;

    do {
        if (p == key) {
            m = 1;
        } else if (p == 0 || key == 0) {
            m = 0;
        } else {
            m = ((p->signedWords[2] ^ p->signedWords[6]) ^ (key->signedWords[2] ^ key->signedWords[6])) == 0;
        }
        if (!m) {
            i++;
            p++;
        } else {
            return i;
        }
    } while (i < 16);
    return -1;
}

// The title of a movie (Movie), "Nil" for MOVIE_NONE, otherwise "(unknown)".
const char* GetMovieTitle(s32 index)
{
    if ((u32)index < MOVIE_COUNT) {
        return g_movieTitles[index];
    }
    if (index == MOVIE_NONE) {
        return "Nil";
    }
    return "(unknown)";
}

// Queues the movie with key number idx.
void QueueMovieByIndex(s32 idx)
{
    QueueMovie(&g_moviePlayer, (u8*)g_movieKeys + (idx << 5));
}

// Queues movie idx to play, with movie n queued to play right after it, and unlocks movie n
// (idx is unlocked by QueueMovie).
void QueueMovieWithSuccessor(s32 idx, u32 n)
{
    GameProgress* dev;
    s32 m;

    QueueMovieByIndex(idx);
    g_moviePlayer.queuedNext = (IdentityKey*)((u8*)g_movieKeys + (n << 5));
    if (n >= MOVIE_COUNT) { m = 0; } else { m = MOVIE_BIT(n); }
    dev = g_saveData;
    dev->unlockedMovies |= m;
}

// The decode thread's loop: wait for a frame, send the upload packet to the GS, apply the
// pending display flip, then send the draw packet and flip twice (once per field or buffer).
void RunMovieDecodeThread(void)
{
    MoviePlayer* t = &g_moviePlayer;

    for (;;) {
        t->threadStep = 0;
        AwaitSemaphore(t->frameSemaphore);
        t->threadStep = 1;
        SendGsPacketAndWait(g_gifChannel, t->uploadPacket);
        t->threadStep = 2;
        ApplyPendingDisplayFlip();
        SendGsPacketAndWait(g_gifChannel, t->drawPacket);
        FlipDisplayFrame();
        SendGsPacketAndWait(g_gifChannel, t->drawPacket);
        FlipDisplayFrame();
    }
}

// Creates the frame semaphore and starts the movie decode thread (priority 2, 0x1000-byte
// stack) running RunMovieDecodeThread.
void CreateMovieDecodeThread(void)
{
    ThreadParams l;
    s32 v;

    g_moviePlayer.frameSemaphore = CreateLockSemaphore(0, 1);
    g_moviePlayer.reader = 0;
    (void)FillMemory(&l, 0, sizeof(l));
    l.entry = RunMovieDecodeThread;
    l.stack = g_movieDecodeThreadStack;
    l.gp = g_globalPointer;
    l.stackSize = 0x1000;
    l.priority = 2;
    v = MakeThread(&l);
    g_movieDecodeThread = v;
    RunThread(v, 0);
}

// Sets the sink's capacity and IOP base address, and resets it.
void InitIopRingSink(IopRingSink* self, s32 capacity, s32 iopBase)
{
    self->iopBase = iopBase;
    self->capacity = capacity;
    ResetIopRingSink(self);
}

// Marks the sink empty: all of its capacity free, nothing used, positions at 0.
void ResetIopRingSink(IopRingSink* c)
{
    c->freeBytes = c->capacity;
    c->usedBytes = 0;
    c->readPosition = 0;
    c->writePosition = 0;
    c->totalWritten = 0;
}

// Data sink of the movie's audio: writes up to count bytes (whole kilobytes, at most the free
// space) into the IOP ring, wrapping at its end; with count 0 or less, all the free space up to
// the ring's end. Gives how many bytes it wrote.
s32 IopRingSink::Put(s32 count, u8* dst)
{
    s32 n = count;
    s32 total = 0;
    s32 left = n;
    s32 r;

    // How much: the free space when count is 0 or less or too large, in whole kilobytes.
    if (left <= 0 || freeBytes < left) {
        left = freeBytes;
    }
    left &= -0x400;
    // Write up to the ring's end each time, wrapping the write position.
    while (left != 0) {
        s32 avail = capacity - writePosition;
        r = WriteIopRingBlock(this, left < avail ? left : avail, dst + total);
        if (r == 0) {
            break;
        }
        total += r;
        left -= r;
        writePosition += r;
        writePosition = writePosition % capacity;
        usedBytes += r;
        freeBytes -= r;
        totalWritten += r;
        if (n <= 0) {
            break;
        }
    }
    return total;
}

// Copies size bytes to the sink's IOP ring at the write position by DMA and waits for the
// transfer to finish.
s32 WriteIopRingBlock(IopRingSink* p, s32 size, u8* buf)
{
    IopDmaTransfer span;
    void* obj;

    span.src = (s32)buf;
    span.dest = p->iopBase + p->writePosition;
    span.size = (void*)size;
    span.attr = 0;
    SyncDataCache(0);
    obj = StartIopDma(&span, 1);
    while (GetIopDmaStatus(obj) >= 0) {
    }
    return size;
}

// Reads the IOP ring's position and recomputes the sink's free bytes (keeping 0x400 spare),
// used bytes and read position, all modulo the capacity.
void UpdateIopRingSink(IopRingSink* self) { s32 raw = GetIopRingPosition(); s32 x = (raw & 0xFFFFFF) - self->iopBase; x = x - self->writePosition; x = x - 0x400; x = x + self->capacity; self->freeBytes = x; self->freeBytes = x % self->capacity; s32 d = self->capacity - self->freeBytes; self->usedBytes = d; s32 y = self->writePosition - d; y += self->capacity; self->readPosition = y; self->readPosition = y % self->capacity; }

// Data sink: the IOP ring is never idle.
s32 IopRingSink::Idle()
{
    return 0;
}

// Data sink of the video: starts an IPU input DMA of up to 0x1000 bytes (whole quadwords) from
// buf, with the DMA channels held while it is set up; gives the bytes sent.
s32 IpuDmaSink::Put(s32 size, u8* buf)
{
    s32 n = size & 0xFFFFFFF0;
    if (n > 0x1000) n = 0x1000;
    u32 old = *(volatile u32*)0x1000F590;
    *(volatile u32*)0x1000F590 = 0x10000;
    *(volatile u32*)0x1000B420 = (u32)n >> 4;
    u32 addr = (u32)buf & 0x0FFFFFFF;
    *(volatile u32*)0x1000B410 = addr;
    *(volatile u32*)0x1000B400 = 0x101;
    *(volatile u32*)0x1000F590 = old;
    return n;
}

// Data sink: the IPU is always idle.
s32 IpuDmaSink::Idle()
{
    return 1;
}

// Declared to return a value it never sets. Retail's code sets no result: v0 is 1 on the failed
// path (the delay slot's store value of the other branch) and InitIopRingSink's result on the
// other. Its one caller, InitMoviePlayback, ignores the result, but only a
// declaration with one matches it: the call is then a call_value setting v0, and declared void
// the next call (InitMpegLibrary) gets output dependences on the earlier calls instead, which
// changes the priorities of the second scheduling pass and swaps `sw v0,0x58(s1)` and
// `lui a1,0x3` before InitRingBuffer (cc1plus -dR -dS dumps, 2026-11-21). Falling off the end
// of a non-void function is undefined in C++: a port must make this void or return a value.
s32 StartMovieStream(MovieStream* self)
{
    s32 r;
    SuspendIopVoices(0xFFFFFFFF);
    PushIopChannel2Setting(g_currentWorld, 0, 0);
    StopAllIopSounds();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(0);
    self->savedVolume2 = GetIopVolumeChannel(2);
    self->savedVolume8 = GetIopVolumeChannel(8);
    SetIopVolumeChannel(2, 0x400);
    SetIopVolumeChannel(8, 0x200);
    r = OpenIopRing(0x6000, 0x400, 0, 2, 2);
    if (r < 0) {
        self->state = 0;
    } else {
        self->state = 1;
        InitRingBuffer(&self->headerRing, 0x28, self->header);
        InitRingBuffer(&self->dataRing, 0xC000, g_movieDataRingBuffer);
        InitIopRingSink(&self->sink, 0x6000, r);
    }
}

// Resets a running movie stream to state 1: the IOP ring, both rings and the sink.
void ResetMovieStream(MovieStream* self)
{
    if (self->state != 0) {
        ResetIopRing();
        self->state = 1;
        ResetRingBuffer(&self->headerRing);
        ResetRingBuffer(&self->dataRing);
        ResetIopRingSink(&self->sink);
    }
}

// Stops the movie audio stream: state 0, stops the IOP stream, restores the two saved channel
// volumes and the channel 2 setting and resumes all IOP voices.
void StopMovieStream(MovieStream* self)
{
    self->state = 0;
    StopIopMovieStream();
    SetIopVolumeChannel(2, self->savedVolume2);
    SetIopVolumeChannel(8, self->savedVolume8);
    PopIopChannel2Setting(g_currentWorld);
    ResumeIopVoices(0xFFFFFFFF);
}

// Takes one block of movie data (after a 4-byte header): state 1 fills the header ring first,
// then the data ring; 0 when the data ring has no room for it yet.
s32 FeedMovieStream(MovieStream* self, s32 left, u8* right)
{
    s32 n;

    if (self->state == 0) {
        goto zero;
    }
    left -= 4;
    right += 4;
    if (self->state == 1) {
        n = FillRingBufferFromMemory(&self->headerRing, left, right);
        left -= n;
        right += n;
        if (self->headerRing.space > 0) {
            goto one;
        }
        self->state = 2;
    }
    if (self->dataRing.space >= left) {
        goto call;
    }
zero:
    return 0;
call:
    FillRingBufferFromMemory(&self->dataRing, left, right);
one:
    return 1;
}

// Per-frame movie audio step: state 2 drains the data ring to the IOP sink and, once the sink
// is full, starts the IOP stream and moves to state 3; state 3 refreshes the sink's free space
// and keeps draining.
void UpdateMovieStream(MovieStream* self)
{
    switch (self->state) {
    case 2:
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, &self->sink);
        if (self->sink.freeBytes != 0) {
            break;
        }
        UpdateIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
        self->state = 3;
        break;
    case 3: {
        IopRingSink* sink = &self->sink;
        UpdateIopRingSink(sink);
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, sink);
        break;
    }
    }
}

// Puts a block of movie data into the video ring if it has room; 1 when it did, otherwise 0.
s32 AcceptMovieDataIntoRing(void* decoder, MovieDataBlock* block, MoviePlayer* player)
{
    if ((u32)player->videoRing.space >= (u32)block->size) {
        FillRingBufferFromMemory(&player->videoRing, block->size, block->data);
        return 1;
    }
    return 0;
}

// Hands a block of movie data to the movie stream (FeedMovieStream).
s32 PassMovieDataToStream(void* decoder, MovieDataBlock* block, MoviePlayer* player)
{
    return FeedMovieStream(&player->stream, block->size, block->data);
}

// Decoder callback: feeds the decoder until the video ring holds 0x1000 bytes, padding the ring
// with zeros if the data runs out, then drains the ring to the IPU by DMA.
s32 FlushMovieToIpu(void* decoder, void* message, MoviePlayer* self)
{
    s32 total = 0x40;
    while (self->videoRing.filled < 0x1000) {
        if (FeedMovieDecoder(self, 1) == 0) {
            u8 zero[0x40];
            FillMemory(zero, 0, 0x40);
            s32 k = self->videoRing.filled;
            FillRingBufferFromMemory(&self->videoRing, total - (k % 32), zero);
            break;
        }
    }
    {
        IpuDmaSink dma;
        ConsumeSpan(&self->videoRing, 0);
        DrainRingBuffer(&self->videoRing, 0, &dma);
    }
    return 1;
}

// Feeds the decoder once without waiting for data; always 1.
s32 FeedMovieDecoderWithoutWaiting(void* decoder, s32 message, MoviePlayer* player)
{
    FeedMovieDecoder(player, 0);
    return 1;
}

// Decoder callback 0: accepts every event.
s32 AcceptMovieDecoderEvent(void)
{
    return 1;
}

// Builds the packet that copies a decoded picture of width by height pixels from main memory (addr) into GS
// memory in 16x16 blocks of 0x40 quadwords each, then a flush register write.
void UploadMovieFrame(void* packetMemory, u8* addr, s32 width, s32 height)
{
    s32 ny = width / 16;
    s32 nx = height / 16;
    s32 x;
    s32 y;
    PacketWriter packet;

    // Set the transfer's destination and size, then one image transfer per 16x16 block.
    InitGifPacket(&packet);
    UsePacketBufferMemory(&packet, 0x1C28, packetMemory);
    BeginDmaTag(&packet);
    BeginGifTag(&packet, 0, 1, 0xE);
    AddGifRegisterWrite(&packet, 0x50, (u64)0xA1E0 << 36);
    AddGifRegisterWrite(&packet, 0x52, ((u64)0x10 << 32) | 0x10);
    for (y = 0; y < ny; y++) {
        for (x = 0; x < nx; x++) {
            BeginGifTag(&packet, 0, 1, 0xE);
            AddGifRegisterWrite(&packet, 0x51, ((u64)(y << 4) << 32) | ((u64)(x << 4) << 48));
            AddGifRegisterWrite(&packet, 0x53, 0);
            AddGifImageTag(&packet, 0x40);
            AddDmaRefTag(&packet, 0x40, DMA_PHYSICAL_ADDRESS(addr));
            addr += 0x400;
        }
    }
    // Finish with a texture flush.
    BeginGifTag(&packet, 0, 1, 0xE);
    AddGifRegisterWrite(&packet, 0x3F, 0);
    AddGifRegisterWrite(&packet, 0x61, 0);
    EndGifPacket(&packet);
    AddDmaEndTag(&packet);
    DetachPacketBuffer(&packet, 0, 0);
}

// Builds the packet that draws the decoded movie picture as one textured sprite across the screen
// area (0x6C00,0x7900 to 0x9400,0x8700 in GS units), with texture coordinates up to the picture's
// width and height.
void DrawMovieFrame(void* self, s32 width, s32 height)
{
    PacketWriter buf;
    InitGifPacket(&buf);
    UsePacketBufferMemory(&buf, 0x12, self);
    BeginDmaTag(&buf);
    BeginGifTag(&buf, 6, 1, 0xE);
    AddGifRegisterWrite(&buf, 6, 0x0AA8029E00ULL);
    AddGifRegisterWrite(&buf, 0x14, 0x61);
    AddGifRegisterWrite(&buf, 8, 5);
    AddGifRegisterWrite(&buf, 0x42, 0x44);
    AddGifRegisterWrite(&buf, 0x47, 0x31001);
    BeginGifTag(&buf, 0x116, 5, 0xE4343);
    AddGifUvEntry(&buf, 8, 8);
    AddGifXyzfEntry(&buf, 0x6C00, 0x7900, 0, 0);
    AddGifUvEntry(&buf, (width << 4) | 8, (height << 4) | 8);
    AddGifXyzfEntry(&buf, 0x9400, 0x8700, 0, 0);
    AddGifRegisterWrite(&buf, 0x61, 0);
    EndGifPacket(&buf);
    AddDmaEndTag(&buf);
    DetachPacketBuffer(&buf, 0, 0);
}

// Queues a movie (a key) to play unless one is queued already, and unlocks it for the hideout's
// movie selector.
void QueueMovie(MoviePlayer* self, void* p)
{
    s32 m;
    s32 v;

    if (self->queued != 0) {
        return;
    }
    self->queued = (IdentityKey*)p;
    v = FindKeyIndex((IdentityKey*)p);
    if ((u32)v >= MOVIE_COUNT) {
        m = 0;
    } else {
        m = MOVIE_BIT(v);
    }
    g_saveData->unlockedMovies |= m;
}

// Plays the queued movie and then the one queued after it, clearing both.
void PlayQueuedMovies(MoviePlayer* self)
{
    IdentityKey* pending = self->queuedNext;
    IdentityKey* first = self->queued;
    self->queued = 0;
    self->queuedNext = 0;
    PlayMovie(self, first);
    if (pending != 0) {
        PlayMovie(self, pending);
    }
}

// Plays one movie to the end or until skipped: opens its sector stream, starts the decoder and
// steps frames (clock, pad, disc check) until it finishes. Skipping (buttons 0x91F or a fade
// request) is allowed only for a movie watched before (GameProgress::watchedMovies); plays
// sound 0x7B if the stream cannot be opened. Holds screen owner 4.
void PlayMovie(MoviePlayer* self, IdentityKey* key)
{
    StreamReader loc;
    KeyId pr;
    SetScreenOwner(4);
    self->movieIndex = FindKeyIndex(key);
    // Open the movie's sectors and set up the decoder; a missing stream gives an error sound.
    InitStreamReader(&loc, g_packetBufferMemory);
    if (KeyIdOfMovie::Of(&pr, key) && OpenSectorStreamRange(&loc, &pr)) {
        InitMoviePlayback(self, &loc);
        // Step the decoder a frame at a time; a movie watched before may be skipped.
        while (!GetMpegDecoderStatus((MpegHandle*)&self->decoder)) {
            AdvanceGameClockElapsed(&g_gameClock);
            UpdatePadConnection(&g_padRecord);
            s32 flag = 0;
            if (SameMovieKey::Of(key, &g_watchedMovieKey)) flag = g_keyedMovieWatched != 0;
            u32 m;
            if (self->movieIndex >= MOVIE_COUNT) m = 0;
            else m = 1u << self->movieIndex;
            if (g_saveData->watchedMovies & m) flag = 1;
            if (flag) {
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) break;
                if (g_padRecord.flags & 0x91F) {
                    ClearPadPressedBits(&g_padRecord, 0x91F);
                    break;
                }
            }
            StepDiscSectorCheck();
            if (g_discSectorCheckState != 3) break;
            StepMovieFrame(self);
        }
        if (SameMovieKey::Of(key, &g_watchedMovieKey)) g_keyedMovieWatched = 1;
        FinishMovie(self);
        CloseStreamReader(&loc);
    } else {
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    ClearScreenOwner(4);
    DestroyStreamReader(&loc, 2);
}

// Prepares the player to play from reader v: buffers, the video ring (0x30000 bytes, uncached), the
// MPEG decoder with its stream and decoder callbacks (fed until it stops asking), the upload and
// draw packets, and the 256-entry CRC-32 table (0xEDB88320) used by AdvanceCodeChecksum.
void InitMoviePlayback(MoviePlayer* self, void* v)
{
    s32 i;

    // Buffers, rings and the audio stream.
    self->reader = (StreamReaderWindow*)v;
    self->decoderWork = g_movieDecoderWork;
    self->picture = g_moviePictureBuffer;
    InitRingBuffer(&self->videoRing, 0x30000, (u8*)((s32)g_movieVideoRingBuffer | 0x20000000));
    StartMovieStream(&self->stream);
    // The decoder and its callbacks, fed until it stops asking for data.
    InitMpegLibrary();
    CreateMpegDecoder((MpegHandle*)&self->decoder, self->decoderWork, 0x152F68);
    SetStreamCallback((MpegHandle*)&self->decoder, 0, 0, (MpegStreamFn)AcceptMovieDataIntoRing, self);
    SetStreamCallback((MpegHandle*)&self->decoder, 2, 0, (MpegStreamFn)PassMovieDataToStream, self);
    SetMpegCallback((MpegHandle*)&self->decoder, 1, (void*)FlushMovieToIpu, self);
    SetMpegCallback((MpegHandle*)&self->decoder, 4, (void*)FeedMovieDecoderWithoutWaiting, self);
    SetMpegCallback((MpegHandle*)&self->decoder, 0, (void*)AcceptMovieDecoderEvent, self);
    while (FeedMovieDecoder(self, 1) != 0) {
    }
    // The two GS packets, and the CRC-32 table of the code checksum over the executable.
    self->uploadPacket = g_movieUploadPacket;
    self->drawPacket = g_movieDrawPacket;
    g_fieldOffsetMode = 0;
    g_moviePlayer.cur = (u8*)0x100010;
    g_moviePlayer.remain = (s32)g_moviePlayerChecksumEnd;
    g_moviePlayer.crc = 0xFFFFFFFF;
    u8* tb = g_movieCrcTable;
    i = 0;
    s32 j;
    do {
        u32 c = i;
        s32 k;
        s32 off = c * 4;
        j = c + 1;
        for (k = 7; k >= 0; k--) {
            if (c & 1) c = (c >> 1) ^ 0xEDB88320; else c = c >> 1;
        }
        *(u32*)(tb + off) = c;
        i = j;
    } while (j < 256);
}

// Folds the next four bytes of the player's data (a range starting at the address stored in cur)
// into a running CRC-32; when the whole range has been read and the result is not zero it sets the
// checksum-failed flag.
void AdvanceCodeChecksum(MoviePlayer* self)
{
    if (self->remain > 0) {
        s32 n = self->remain - 4;
        u32* tab = (u32*)g_movieCrcTable;
        u8* p = self->cur;
        u8* nxt = p + 4;
        u32 c0 = self->crc;
        u32 c1, c2, c3;

        c1 = tab[(c0 ^ p[0]) & 0xff] ^ (c0 >> 8);
        self->crc = c1;
        c2 = tab[(c1 ^ p[1]) & 0xff] ^ (c1 >> 8);
        self->crc = c2;
        self->remain = n;
        c3 = tab[(c2 ^ p[2]) & 0xff] ^ (c2 >> 8);
        self->crc = c3;
        u32 t = tab[(c3 ^ p[3]) & 0xff];
        self->cur = nxt;
        u32 c = t ^ (c3 >> 8);
        self->crc = c;
        if (n == 0 && c != 0) {
            g_movieChecksumFailed = 1;
        }
    }
}

// Plays one movie frame: lets the decoder consume until its thread step is done, decodes a picture,
// and (unless the decoder says not to) uploads and draws it; then feeds the stream and updates the
// code checksum until the thread step is 0, posts the frame semaphore and updates the movie stream.
void StepMovieFrame(MoviePlayer* self)
{
    MovieStream* stream;
    if (self->threadStep == 1) {
        do {
            (void)FeedMovieDecoder(self, 0);
        } while (self->threadStep == 1);
    }
    if (DecodeMpegPicture((MpegHandle*)&self->decoder, self->picture, 0x4B0) < 0) {
        return;
    }
    if (self->decoder.skipPicture == 0) {
        UploadMovieFrame(self->uploadPacket, self->picture, self->decoder.width, self->decoder.height);
        DrawMovieFrame(self->drawPacket, self->decoder.width, self->decoder.height);
        SyncDataCache(0);
    }
    stream = &self->stream;
    if (self->threadStep != 0) {
        do {
            (void)FeedMovieDecoder(self, 0);
            AdvanceCodeChecksum(self);
        } while (self->threadStep != 0);
    }
    PostSemaphore(self->frameSemaphore);
    UpdateMovieStream(stream);
}

// Ends a movie: stops and resets the stream and the MPEG decoder, waits for the decode thread
// to go idle, resends the resident images and records the movie as seen (bit of its index,
// below 16) in the save's movie bits.
void FinishMovie(MoviePlayer* self)
{
    s32 mask;

    self->reader = 0;
    ResetMovieStream(&self->stream);
    StopMovieStream(&self->stream);
    ResetMpegDecoder((MpegHandle*)&self->decoder);
    (void)DeleteMpegDecoder((MpegHandle*)&self->decoder);
    if (self->threadStep != 0) {
        do {
        } while (self->threadStep != 0);
    }
    g_fieldOffsetMode = 3;
    SendResidentImages();
    if (self->movieIndex >= MOVIE_COUNT) {
        mask = 0;
    } else {
        mask = MOVIE_BIT(self->movieIndex);
    }
    g_saveData->watchedMovies |= mask;
}

// Pumps the stream reader until data is there (returning 0 instead of waiting when wait is 0),
// gives the decoder's demultiplexer the unused bytes and consumes what it took; gives back that
// count.
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait)
{
    while (ReaderEmpty::Of(self->reader)) {
        PumpStreamReader(self->reader);
        if (ReaderEmpty::Of(self->reader) && !wait) return 0;
    }
    SyncDataCache(0);
    StreamReaderWindow* buffer = self->reader;
    s32 count = buffer->readyLength - buffer->usedLength;
    s32 result = DemultiplexBuffer((MpegHandle*)&self->decoder, buffer->readyStart + buffer->usedLength, count);
    ConsumeStreamBytes(self->reader, result);
    return result;
}

LINKER_REMNANT(func_0018F938);
