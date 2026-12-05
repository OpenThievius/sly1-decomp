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
#include "list_walk.h"
#include "gs_registers.h"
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

// ApplyContactListAttachments' stack frame: what the attachments give, the transform built
// from them and the object's own transform.
struct AttachedTransformFrame {
    Vec4 position;          // 0x00: the position attachment's position (the origin without one)
    Vec4 positionVector;    // 0x10: the vector it gives with it
    Vec4 rotationVector;    // 0x20: the vector the orientation attachment gives with its rotation
    Mat3 rotation;          // 0x30: its rotation (the identity without one)
    Mat4A attachedTransform; // 0x60: rotation and position as one matrix
    Mat4A objectTransform;  // 0xA0: the object's own transform, then the combined one
    u8 padE0[0xF0 - 0xE0];
    Mat4A combined;         // 0xF0: attachedTransform applied to objectTransform
};
typedef char check_AttachedTransformFrame[sizeof(AttachedTransformFrame) == 0x130 ? 1 : -1];

// The decode thread's step (MoviePlayer::threadStep): StepMovieFrame decodes the next picture
// while the thread uploads one and waits for it to be idle before posting the next.
enum MovieThreadStep {
    MOVIE_THREAD_IDLE = 0,      // waiting for the frame semaphore
    MOVIE_THREAD_UPLOADING = 1, // sending the picture to GS memory (the picture buffer is busy)
    MOVIE_THREAD_DRAWING = 2,   // flipping and drawing the picture
};

#define MOVIE_DECODE_THREAD_STACK_SIZE 0x1000
#define MOVIE_DECODE_THREAD_PRIORITY 2

// The buttons that skip a movie watched before: L1, L2, R1, R2, triangle, select and start.
#define MOVIE_SKIP_BUTTONS (PAD_BUTTON_L2 | PAD_BUTTON_R2 | PAD_BUTTON_L1 | PAD_BUTTON_R1 \
                            | PAD_BUTTON_TRIANGLE | PAD_BUTTON_SELECT | PAD_BUTTON_START)
// The screen owner a playing movie holds (SetScreenOwner).
#define MOVIE_SCREEN_OWNER 4
// The disc check's state while the disc reads fine (StepDiscSectorCheck, disc_access.cpp).
#define DISC_SECTOR_CHECK_READY 3
// The decoder's stream kinds the movie registers handlers for [inference: libmpeg's stream
// types, 0 the MPEG-2 video and 2 the PCM audio].
#define MOVIE_STREAM_VIDEO 0
#define MOVIE_STREAM_AUDIO 2
// The sound played when a movie's stream cannot be opened.
#define MOVIE_ERROR_SOUND 0x7B

// PAL only: a stream of kind IOP_RING_KIND_COLUMNS goes to the IOP in interleaved columns, a
// kilobyte block per column (IopRingSink::kind, InitIopRingSinkByKind); the second channel PAL
// turns down; its bigger data ring; and what its FeedMovieDecoder reports.
#define IOP_RING_KIND_COLUMNS 0x10
#define IOP_RING_COLUMN_BLOCK 0x400
#define PAL_MOVIE_OTHER_CHANNEL 0x10
#define PAL_MOVIE_DATA_RING_SIZE 0x20000
#define MOVIE_STREAM_ID_UNKNOWN -1
enum PalMovieFeedResult {
    PAL_MOVIE_FEED_TAKEN = 0,       // the decoder took data (or there is none yet, not waiting)
    PAL_MOVIE_FEED_RINGS_FULL = 1,  // it took none: a ring is short of room and must drain
    PAL_MOVIE_FEED_END = 2,         // the reader is at its end (or nothing is taken with room)
};

// The movie audio stream's states (MovieStream::state).
enum MovieStreamState {
    MOVIE_STREAM_CLOSED = 0,
    MOVIE_STREAM_HEADER = 1,    // filling the header ring
    MOVIE_STREAM_FILLING = 2,   // filling the IOP's ring before it starts playing
    MOVIE_STREAM_PLAYING = 3,   // the IOP plays; the ring is topped up as it drains
};

// The IOP ring the movie's audio plays from, and the volumes of the two IOP channels meanwhile.
#define MOVIE_IOP_RING_SIZE 0x6000
#define MOVIE_IOP_RING_SPARE 0x400  // kept free between the IOP's read position and the write position
#define MOVIE_IOP_RING_BLOCK 0x400  // the sink writes whole blocks of this size
#define MOVIE_SOUND_CHANNEL 2       // IOP volume channel 2: the movie's audio [inference]
#define MOVIE_SOUND_VOLUME 0x400
#define MOVIE_OTHER_CHANNEL 8       // IOP volume channel 8, turned down meanwhile
#define MOVIE_OTHER_VOLUME 0x200
#define IOP_ALL_VOICES 0xFFFFFFFF
#define MOVIE_HEADER_SIZE 0x28
#define MOVIE_DATA_RING_SIZE 0xC000
#define MOVIE_VIDEO_RING_SIZE 0x30000
#define UNCACHED_ADDRESS(address) ((s32)(address) | 0x20000000)
#define MOVIE_DECODER_WORK_SIZE 0x152F68
#define MOVIE_MAX_MACROBLOCKS 0x4B0 // DecodeMpegPicture's limit: 40 x 30 macroblocks, 640 x 480 [inference]
// What FlushMovieToIpu gathers in the video ring before draining it to the IPU, the most one
// IPU transfer takes, and the zeros that end the data.
#define MOVIE_IPU_CHUNK 0x1000
#define MOVIE_IPU_PADDING 0x40

// The DMA controller's channel 4 (to the IPU) and its enable register, as the public EE
// documentation names them.
#define DMAC_ENABLEW ((volatile u32*)0x1000F590)    // written to hold (bit 16) or release all channels
#define DMAC_ENABLE_SUSPEND 0x10000
#define DMA_IPU_TO_CHCR ((volatile u32*)0x1000B400)
#define DMA_IPU_TO_MADR ((volatile u32*)0x1000B410)
#define DMA_IPU_TO_QWC ((volatile u32*)0x1000B420)
#define DMA_CHCR_FROM_MEMORY 0x1
#define DMA_CHCR_START 0x100

// GS primitive coordinates: 12.4 fixed point around the drawing offset (2048, 2048).
#define MOVIE_GS_COORD(pixel) ((2048 + (pixel)) << 4)
// The decoded picture's place in GS memory and the texture it is drawn from (640 pixels wide).
#define MOVIE_PICTURE_GS_BLOCK 0x1E00
#define MOVIE_PICTURE_GS_WIDTH 10   // in 64-pixel units
// The size of the image transfer of one 16x16 macroblock: 16 * 16 32-bit pixels in quadwords.
#define MOVIE_BLOCK_QWORDS 0x40
#define MOVIE_BLOCK_BYTES 0x400
// The packets' buffer sizes (UsePacketBufferMemory).
#define MOVIE_UPLOAD_PACKET_SIZE 0x1C28
#define MOVIE_DRAW_PACKET_SIZE 0x12

// The CRC-32 of the code checksum (the reflected polynomial of zlib's CRC-32).
#define CRC32_POLYNOMIAL 0xEDB88320
// AdvanceCodeChecksum's range: the executable's code, from just after its first words.
#define CODE_CHECKSUM_START 0x100010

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

extern "C" void SyncDataCache(s32 mode);
extern "C" void* StartIopDma(IopDmaTransfer* span, s32 count);
extern "C" s32 GetIopDmaStatus(void* transfer);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 PostSemaphore(s32 sema);
extern "C" void* FillMemory(void* dest, s32 value, s32 size);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);
s32 MakeThread(ThreadParams* params);

// This file's functions.
void LaunchContactListObject(ContactListObject* self);
s32 FindKeyIndex(IdentityKey* key);
const char* GetMovieTitle(s32 index);
void QueueMovieByIndex(s32 movie);
void QueueMovieWithSuccessor(s32 movie, u32 nextMovie);
void RunMovieDecodeThread(void);
void CreateMovieDecodeThread(void);
void InitIopRingSink(IopRingSink* self, s32 capacity, s32 iopBase);
void ResetIopRingSink(IopRingSink* self);
s32 WriteIopRingBlock(IopRingSink* sink, s32 size, u8* data);
void UpdateIopRingSink(IopRingSink* self);
s32 StartMovieStream(MovieStream* self);
void ResetMovieStream(MovieStream* self);
void StopMovieStream(MovieStream* self);
s32 FeedMovieStream(MovieStream* self, s32 size, u8* data);
void UpdateMovieStream(MovieStream* self);
s32 AcceptMovieDataIntoRing(void* decoder, MovieDataBlock* block, MoviePlayer* player);
s32 PassMovieDataToStream(void* decoder, MovieDataBlock* block, MoviePlayer* player);
s32 FlushMovieToIpu(void* decoder, void* message, MoviePlayer* self);
s32 FeedMovieDecoderWithoutWaiting(void* decoder, s32 message, MoviePlayer* player);
s32 AcceptMovieDecoderEvent(void);
void UploadMovieFrame(void* packetMemory, u8* picture, s32 width, s32 height);
void DrawMovieFrame(void* packetMemory, s32 width, s32 height);
void QueueMovie(MoviePlayer* self, void* key);
void PlayQueuedMovies(MoviePlayer* self);
void PlayMovie(MoviePlayer* self, IdentityKey* key);
void InitMoviePlayback(MoviePlayer* self, void* reader);
void AdvanceCodeChecksum(MoviePlayer* self);
void StepMovieFrame(MoviePlayer* self);
void FinishMovie(MoviePlayer* self);
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait);

// Whether two movie keys name the same movie: the same key, or keys whose words 2 and 6 fold to
// the same value.
struct SameMovieKey {
    static s32 Of(IdentityKey* a, const IdentityKey* b)
    {
        if (a == b) return 1;
        if (!a) return 0;
        if (!b) return 0;
        return ((a->words[2] ^ a->words[6]) ^ (b->words[2] ^ b->words[6])) == 0;
    }
};

// Fills keyId with the disc file id of a movie key (words 1 and 7, and 0 and 5, folded);
// whether the key gives one.
struct KeyIdOfMovie {
    static s32 Of(KeyId* keyId, IdentityKey* key)
    {
        ClearKeyId(keyId);
        s32 ok;
        if (!key) {
            ok = 0;
        } else {
            u32 high = key->words[1] ^ key->words[7];
            keyId->k1 = high;
            keyId->k0 = key->words[0] ^ key->words[5];
            ok = high != 0;
        }
        return ok;
    }
};

// Whether the reader has used all the data it holds.
struct ReaderEmpty {
    static bool Of(StreamReaderWindow* reader) { return reader->readyLength == reader->usedLength; }
};

// Whether every component of a vector is within 0.0001 of zero (too short to face along).
static inline s32 IsNearlyZeroVector(const Vec4& v)
{
    s32 still = 0;
    if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(v))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(v))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(v))) < 0.0001f) {
        still = 1;
    }
    return still;
}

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

// Slot 0: initialises the child group object and marks it ready (to face its velocity).
void InitContactListObject(ContactListObject* self)
{
    InitChildGroupObject(self);
    self->ready = 1;
}

// Slot 10: loads the child group object, resolves its links and sets flag bit 40, clearing
// bit 41.
void LoadContactListObject(ContactListObject* self, BufferedStream* stream)
{
    LoadChildGroupObject(self, stream);
    ResolveObjectLinks(self, 1, g_contactListObjectLinks);
    self->flags = (self->flags & ~(3ULL << 40)) | (1ULL << 40);
}

// Slot 7: unregisters the collider and stops its animation player.
void UnregisterContactListObject(ContactListObject* self)
{
    UnregisterCollider(self);
    void* player = self->animationPlayer;
    if (player != 0) {
        StopAnimationPlayer((AnimationPlayer*)player);
        self->animationPlayer = 0;
    }
}

// Slot 27: moves the collider with its position and orientation attachments set aside for the
// move, after rebuilding its basis from its velocity when it is ready.
void MoveContactListObject(ContactListObject* self, s32 flag, f32 dt)
{
    if (self->ready != 0) {
        BuildBasisFromX(&self->velocity, &self->rot);
    }
    Attachment* savedPosition = self->positionAttachment;
    Attachment* savedOrientation = self->orientationAttachment;
    self->positionAttachment = 0;
    self->orientationAttachment = 0;
    MoveCollider(self, dt, flag);
    self->positionAttachment = savedPosition;
    self->orientationAttachment = savedOrientation;
}

// Attaches the object to an anchor object at an offset, starts its animation player if it has an
// animation, and, when it is ready and moving, turns it to face its velocity.
void LaunchContactListObject(ContactListObject* self, PlacedObject* anchor, Vec4* offset)
{
    self->anchorObject = anchor;
    self->anchorOffset = *offset;
    if (self->animation != 0) {
        CreateAnimationPlayerWithoutPresetTargets(self->animation, self, 0.0f, 1.0f, 0, (AnimationPlayer**)&self->animationPlayer);
    }
    if (self->ready != 0) {
        if (!IsNearlyZeroVector(self->velocity)) {
            Mat3 facing;
            BuildBasisFromX(&self->velocity, &facing);
            self->desc02()->setRotation(self, &facing);
        }
    }
}

// Applies the object's transform to the camera: directly when it has no attachments, otherwise the
// position and orientation attachment's values (the origin or the identity where one is missing)
// are combined with the object's own transform first. Skipped when the object has flag bit 32 set.
void ApplyContactListAttachments(ContactListObject* self, void* camera, void* parentTransform)
{
    AttachedTransformFrame f;

    if ((self->flags & (1ULL << 32)) == 0) {
        if (self->positionAttachment == 0 && self->orientationAttachment == 0) {
            ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)parentTransform);
        } else {
            // What the attachments give, or the origin and the identity in their place.
            if (self->positionAttachment != 0) {
                self->positionAttachment->vt->getPos(self->positionAttachment, 0.0f, &f.position, &f.positionVector);
            } else {
                f.position = g_zeroVector;
            }
            if (self->orientationAttachment != 0) {
                self->orientationAttachment->vt->getRot(self->orientationAttachment, 0.0f, &f.rotation, &f.rotationVector);
            } else {
                f.rotation = g_identityMatrix;
            }
            // The object's transform, then the attachments' transform applied to it.
            BuildPlacedObjectTransform(self, (Quad16*)parentTransform, (ScaledTransform*)&f.objectTransform);
            BuildMatrixFromRotationAndTranslation(&f.position, &f.rotation, &f.attachedTransform);
            // retail's call passes the frame's own block as the result's place, which an
            // assignment of the returned matrix does not
            ((void (*)(Mat4A*, Mat4A*, Mat4A*))MultiplyMatrices)(&f.combined, &f.objectTransform, &f.attachedTransform);
            f.objectTransform = f.combined;
            ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)&f.objectTransform);
        }
    }
}

// Slot 56: whether the object may touch other: its allowedContact object, anything matching one
// of its listed ids or kinds, or whatever the base collider test allows.
s32 TestContactListMayContact(ContactListObject* self, void* other)
{
    if (other == self->allowedContact) {
        return 1;
    }
    for (s32 i = 0; i < self->acceptedIdCount; i++) {
        if (MatchesObjectId((BaseObject*)other, self->acceptedIds[i]) != 0) {
            return 1;
        }
    }
    for (s32 j = 0; j < self->acceptedKindCount; j++) {
        if (IsObjectOfKind((BaseObject*)other, self->acceptedKinds[j]) != 0) {
            return 1;
        }
    }
    return TestCollidersMayContact(self, (Collider*)other);
}

// Adds an object id to the object's list of 4 ids it may contact.
void AddContactListId(ContactListObject* self, s32 id)
{
    u32 count = self->acceptedIdCount;
    if (count < 4) {
        self->acceptedIds[count] = id;
        self->acceptedIdCount = count + 1;
    }
}

// Adds a kind to the object's list of 4 kinds it may contact.
void AddContactListKind(ContactListObject* self, s32 kind)
{
    s32 count = self->acceptedKindCount;
    if ((u32)count < 4) {
        self->acceptedKinds[count] = kind;
        self->acceptedKindCount = count + 1;
    }
}

// Slot 0 of class 0x3D: initialises the contact list object without gravity.
void InitContactListObjectWithoutGravity(ContactListObject* self)
{
    InitContactListObject(self);
    self->gravity = g_zeroVector;
}

// Launches the object as the base does, then sets the velocity it keeps to glideSpeed along its
// velocity's direction (along X when it has none).
void LaunchContactListObjectWithoutGravity(ContactListGlider* self, PlacedObject* target, Vec4* offset)
{
    LaunchContactListObject(self, target, offset);
    u128 speed = Vu0::ScalarAt(self->glideSpeed);
    Vu0::Q(self->goalVelocity) = Vu0::MulX(Vu0::NormalizeOrMoved(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)), speed);
}

// Steps the collider, then adds a force that pulls its velocity to the velocity it keeps within
// one step, its length clamped to turnRate.
void StepContactListObjectWithoutGravity(ContactListGlider* self, f32 dt)
{
    Vec4 accel;
    Vec4 dtVector;
    StepCollider(self, dt);
    Vu0::Q(dtVector) = Vu0::FromFloat(dt);
    Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->goalVelocity), Vu0::Q(self->velocity)), Vu0::Q(dtVector));
    ClampVectorLength(&accel, &accel, self->turnRate);
    AddColliderForce(self, &accel);
}

// Launches the object like LaunchContactListObject and sets the time at which it should reach the
// anchor: glideSpeed seconds from now when that is positive, otherwise computed from the distance to
// where the anchor will be and turnRate (at most four seconds).
void LaunchTimedContactListObject(ContactListGlider* self, PlacedObject* target, Vec4* offset)
{
    Mat3 rot;
    Vec4 halfBack;
    Vec4 reach;
    Vec4 pos;
    ColliderSpan hit;
    LaunchContactListObject(self, target, offset);
    f32 speed = self->glideSpeed;
    if (0.0f < speed) {
        self->arrivalTime = g_gameTime + speed;
    } else {
        // Where the anchor point will be a moment from now.
        ComputeObjectFrameAtTime(self->anchorObject, 0, g_movieFrameLookahead, &pos, &rot, 0, 0);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        // The rate of the trip there: when a step of turnRate from minus half the velocity
        // reaches 1.5 times the gap plus that (at least a quarter: four seconds at most).
        Vu0::Q(halfBack) = Vu0::MulX(Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        ClampVectorLength(&halfBack, &halfBack, self->turnRate * 0.75f);
        Vu0::Q(reach) = Vu0::MulAddX(Vu0::Q(halfBack), Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f));
        FindSegmentSphereSpan((Vec4*)&g_zeroVector, &halfBack, &reach, self->turnRate, 1, &hit);
        f32 exitTime = hit.time[1];
        f32 rate = 0.25f;
        rate = rate >? exitTime;
        self->arrivalTime = g_gameTime + 1.0f / rate;
    }
}

// Slot 27 of the timed glider: moves it one step of dt: until its arrival time it follows a
// Hermite curve to the anchor object's position a short time ahead, afterwards it coasts. Once
// ready it faces its velocity with up from gravity; then it moves its flagged children and
// recomputes its frame unless hold is set.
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
        if (IsNearlyZeroVector(self->goalVelocity)) {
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
        if (!IsNearlyZeroVector(self->velocity)) {
            Vec4 dir;
            Vec4 upHint;
            Vu0::Set(dir, Vu0::NormalizeOrMoved(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)));
            SplitVectorAlongAxis(&accel, &self->rot.r[0], 0, &upHint);
            u128 minusOne = Vu0::Scalar(-1.0f);
            u128 sideways = Vu0::Q(upHint);
            u128 gravity = Vu0::Q(g_currentWorld->gravity);
            u128 bank = Vu0::ScalarAt(self->bankScale);
            Vu0::Q(upHint) = Vu0::MulXSum(gravity, minusOne, sideways, bank);
            BuildBasisFromXAndZHint(&self->velocity, &upHint, &self->rot);
        }
    }
    // Move the children that move with it, then let the class rebuild the frame.
    ListWalk walk(&self->children);
    for (PlacedObject* child = (PlacedObject*)walk.First(); child != 0; child = (PlacedObject*)walk.Next()) {
        if (child->desc->flags & 1) {
            child->desc->move(child, dt, 1);
        }
    }
    if (hold == 0) {
        if (self->desc->recomputeFrame != 0) {
            self->desc->recomputeFrame(self);
        }
    }
}

// The index in g_movieKeys (a Movie) of the movie key naming the same movie as key, or -1.
s32 FindKeyIndex(IdentityKey* key)
{
    IdentityKey* movieKey = (IdentityKey*)g_movieKeys;
    for (s32 i = 0; i < MOVIE_COUNT; i++, movieKey++) {
        if (SameMovieKey::Of(movieKey, key)) {
            return i;
        }
    }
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

// Queues a movie (Movie) to play.
void QueueMovieByIndex(s32 movie)
{
    QueueMovie(&g_moviePlayer, (IdentityKey*)g_movieKeys + movie);
}

// Queues a movie to play, with nextMovie queued to play right after it, and unlocks nextMovie
// for the hideout's movie selector (QueueMovie unlocks the first).
void QueueMovieWithSuccessor(s32 movie, u32 nextMovie)
{
    s32 bit;

    QueueMovieByIndex(movie);
    g_moviePlayer.queuedNext = (IdentityKey*)g_movieKeys + nextMovie;
    if (nextMovie >= MOVIE_COUNT) {
        bit = 0;
    } else {
        bit = MOVIE_BIT(nextMovie);
    }
    g_saveData->unlockedMovies |= bit;
}

// The decode thread's loop: wait for StepMovieFrame's frame, send the upload packet to the GS,
// apply the pending display flip, then send the draw packet and flip twice (each picture shows
// for two frames: the movies run at 30 pictures a second).
void RunMovieDecodeThread(void)
{
    MoviePlayer* player = &g_moviePlayer;

    for (;;) {
        player->threadStep = MOVIE_THREAD_IDLE;
        AwaitSemaphore(player->frameSemaphore);
        player->threadStep = MOVIE_THREAD_UPLOADING;
        SendGsPacketAndWait(g_gifChannel, player->uploadPacket);
        player->threadStep = MOVIE_THREAD_DRAWING;
        ApplyPendingDisplayFlip();
        SendGsPacketAndWait(g_gifChannel, player->drawPacket);
        FlipDisplayFrame();
        SendGsPacketAndWait(g_gifChannel, player->drawPacket);
        FlipDisplayFrame();
    }
}

// Creates the frame semaphore and starts the movie decode thread running RunMovieDecodeThread
// (at start-up).
void CreateMovieDecodeThread(void)
{
    ThreadParams params;
    s32 thread;

    g_moviePlayer.frameSemaphore = CreateLockSemaphore(0, 1);
    g_moviePlayer.reader = 0;
    (void)FillMemory(&params, 0, sizeof(params));
    params.entry = RunMovieDecodeThread;
    params.stack = g_movieDecodeThreadStack;
    params.gp = g_globalPointer;
    params.stackSize = MOVIE_DECODE_THREAD_STACK_SIZE;
    params.priority = MOVIE_DECODE_THREAD_PRIORITY;
    thread = MakeThread(&params);
    g_movieDecodeThread = thread;
    RunThread(thread, 0);
}

// Sets the sink's capacity and IOP base address, and resets it.
void InitIopRingSink(IopRingSink* self, s32 capacity, s32 iopBase)
{
    self->iopBase = iopBase;
    self->capacity = capacity;
    ResetIopRingSink(self);
}

// Marks the sink empty: all of its capacity free, nothing used, positions at 0.
void ResetIopRingSink(IopRingSink* self)
{
    self->freeBytes = self->capacity;
    self->usedBytes = 0;
    self->readPosition = 0;
    self->writePosition = 0;
    self->totalWritten = 0;
}

// Data sink of the movie's audio: writes up to count bytes of data (whole kilobytes, at most the
// free space) into the IOP ring, wrapping at its end; with count 0 or less, all the free space
// up to the ring's end. Gives how many bytes it wrote.
s32 IopRingSink::Put(s32 count, u8* data)
{
    s32 requested = count;
    s32 total = 0;
    s32 left = requested;
    s32 written;

    // How much: the free space when count is 0 or less or too large, in whole blocks.
    if (left <= 0 || freeBytes < left) {
        left = freeBytes;
    }
    left &= -MOVIE_IOP_RING_BLOCK;
    // Write up to the ring's end each time, wrapping the write position.
    while (left != 0) {
        s32 toEnd = capacity - writePosition;
        written = WriteIopRingBlock(this, left < toEnd ? left : toEnd, data + total);
        if (written == 0) {
            break;
        }
        total += written;
        left -= written;
        writePosition += written;
        writePosition = writePosition % capacity;
        usedBytes += written;
        freeBytes -= written;
        totalWritten += written;
        if (requested <= 0) {
            break;
        }
    }
    return total;
}

// Copies size bytes to the sink's IOP ring at the write position by DMA and waits for the
// transfer to finish.
s32 WriteIopRingBlock(IopRingSink* sink, s32 size, u8* data)
{
    IopDmaTransfer span;
    void* transfer;

    span.src = (s32)data;
    span.dest = sink->iopBase + sink->writePosition;
    span.size = (void*)size;
    span.attr = 0;
    SyncDataCache(0);
    transfer = StartIopDma(&span, 1);
    while (GetIopDmaStatus(transfer) >= 0) {
    }
    return size;
}

// Reads where the IOP plays in its ring and recomputes the sink's free bytes (keeping
// MOVIE_IOP_RING_SPARE spare), used bytes and read position, all modulo the capacity.
void UpdateIopRingSink(IopRingSink* self)
{
    // (one step per statement, as retail's code runs them: the sum in one expression differs)
    s32 iopPosition = GetIopRingPosition();
    s32 freeBytes = (iopPosition & 0xFFFFFF) - self->iopBase;   // the IOP address's 24 bits
    freeBytes = freeBytes - self->writePosition;
    freeBytes = freeBytes - MOVIE_IOP_RING_SPARE;
    freeBytes = freeBytes + self->capacity;
    self->freeBytes = freeBytes;
    self->freeBytes = freeBytes % self->capacity;
    s32 usedBytes = self->capacity - self->freeBytes;
    self->usedBytes = usedBytes;
    s32 readPosition = self->writePosition - usedBytes;
    readPosition += self->capacity;
    self->readPosition = readPosition;
    self->readPosition = readPosition % self->capacity;
}

// Data sink: the IOP ring is never idle.
s32 IopRingSink::Idle()
{
    return 0;
}

// Data sink of the video: starts an IPU input DMA of up to MOVIE_IPU_CHUNK bytes (whole
// quadwords) from data, with the DMA channels held while it is set up; gives the bytes sent.
s32 IpuDmaSink::Put(s32 size, u8* data)
{
    s32 bytes = size & 0xFFFFFFF0;
    if (bytes > MOVIE_IPU_CHUNK) bytes = MOVIE_IPU_CHUNK;
    // (retail reads the enable back from the write register itself)
    u32 savedEnable = *DMAC_ENABLEW;
    *DMAC_ENABLEW = DMAC_ENABLE_SUSPEND;
    *DMA_IPU_TO_QWC = (u32)bytes >> 4;
    u32 physical = (u32)data & 0x0FFFFFFF;
    *DMA_IPU_TO_MADR = physical;
    *DMA_IPU_TO_CHCR = DMA_CHCR_START | DMA_CHCR_FROM_MEMORY;
    *DMAC_ENABLEW = savedEnable;
    return bytes;
}

// Data sink: the IPU is always idle.
s32 IpuDmaSink::Idle()
{
    return 1;
}

// Opens the movie's audio stream (InitMoviePlayback): silences the game's sounds, waits for the
// IOP and the disc to settle, saves and sets the two channel volumes, then opens the IOP ring
// and sets up the header and data rings and the sink; the stream stays closed when the ring
// cannot be opened.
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
    s32 ringBase;
    SuspendIopVoices(IOP_ALL_VOICES);
    PushIopChannel2Setting(g_currentWorld, 0, 0);
    StopAllIopSounds();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(0);
    self->savedVolume2 = GetIopVolumeChannel(MOVIE_SOUND_CHANNEL);
    self->savedVolume8 = GetIopVolumeChannel(MOVIE_OTHER_CHANNEL);
    SetIopVolumeChannel(MOVIE_SOUND_CHANNEL, MOVIE_SOUND_VOLUME);
    SetIopVolumeChannel(MOVIE_OTHER_CHANNEL, MOVIE_OTHER_VOLUME);
    ringBase = OpenIopRing(MOVIE_IOP_RING_SIZE, 0x400, 0, 2, 2);
    if (ringBase < 0) {
        self->state = MOVIE_STREAM_CLOSED;
    } else {
        self->state = MOVIE_STREAM_HEADER;
        InitRingBuffer(&self->headerRing, MOVIE_HEADER_SIZE, self->header);
        InitRingBuffer(&self->dataRing, MOVIE_DATA_RING_SIZE, g_movieDataRingBuffer);
        InitIopRingSink(&self->sink, MOVIE_IOP_RING_SIZE, ringBase);
    }
}

// Resets an open movie stream to read its header again: the IOP ring, both rings and the sink.
void ResetMovieStream(MovieStream* self)
{
    if (self->state != MOVIE_STREAM_CLOSED) {
        ResetIopRing();
        self->state = MOVIE_STREAM_HEADER;
        ResetRingBuffer(&self->headerRing);
        ResetRingBuffer(&self->dataRing);
        ResetIopRingSink(&self->sink);
    }
}

// Closes the movie audio stream: stops the IOP stream, restores the two saved channel volumes
// and the channel 2 setting and resumes all IOP voices.
void StopMovieStream(MovieStream* self)
{
    self->state = MOVIE_STREAM_CLOSED;
    StopIopMovieStream();
    SetIopVolumeChannel(MOVIE_SOUND_CHANNEL, self->savedVolume2);
    SetIopVolumeChannel(MOVIE_OTHER_CHANNEL, self->savedVolume8);
    PopIopChannel2Setting(g_currentWorld);
    ResumeIopVoices(IOP_ALL_VOICES);
}

// Takes one block of movie audio data (after its 4-byte header): the header ring is filled
// first, the rest goes to the data ring; 0 when the data ring has no room for it yet (or the
// stream is closed), otherwise 1.
s32 FeedMovieStream(MovieStream* self, s32 size, u8* data)
{
    s32 taken;

    if (self->state == MOVIE_STREAM_CLOSED) {
        return 0;
    }
    size -= 4;
    data += 4;
    if (self->state == MOVIE_STREAM_HEADER) {
        taken = FillRingBufferFromMemory(&self->headerRing, size, data);
        size -= taken;
        data += taken;
        // (a goto to the shared `return 1`, as retail's branch goes there: a return of its
        // own here, or a result variable, makes the code longer)
        if (self->headerRing.space > 0) {
            goto accepted;
        }
        self->state = MOVIE_STREAM_FILLING;
    }
    if (self->dataRing.space < size) {
        return 0;
    }
    FillRingBufferFromMemory(&self->dataRing, size, data);
accepted:
    return 1;
}

// Per-frame movie audio step: state 2 drains the data ring to the IOP sink and, once the sink
// is full, starts the IOP stream and moves to state 3; state 3 refreshes the sink's free space
// and keeps draining.
void UpdateMovieStream(MovieStream* self)
{
    switch (self->state) {
    case MOVIE_STREAM_FILLING:
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, &self->sink);
        if (self->sink.freeBytes != 0) {
            break;
        }
        UpdateIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
        self->state = MOVIE_STREAM_PLAYING;
        break;
    case MOVIE_STREAM_PLAYING: {
        IopRingSink* sink = &self->sink;
        UpdateIopRingSink(sink);
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, sink);
        break;
    }
    }
}

// Stream callback of the video: puts a block of movie data into the video ring if it has room;
// 1 when it did, otherwise 0.
s32 AcceptMovieDataIntoRing(void* decoder, MovieDataBlock* block, MoviePlayer* player)
{
    if ((u32)player->videoRing.space >= (u32)block->size) {
        FillRingBufferFromMemory(&player->videoRing, block->size, block->data);
        return 1;
    }
    return 0;
}

// Stream callback of the audio: hands a block of movie data to the movie stream.
s32 PassMovieDataToStream(void* decoder, MovieDataBlock* block, MoviePlayer* player)
{
    return FeedMovieStream(&player->stream, block->size, block->data);
}

// Decoder callback 1 (the IPU wants data): feeds the decoder until the video ring holds
// MOVIE_IPU_CHUNK bytes, ending the data with zeros (up to a 32-byte boundary, and 32 more) when
// the stream runs out, then drains the ring to the IPU by DMA.
s32 FlushMovieToIpu(void* decoder, void* message, MoviePlayer* self)
{
    while (self->videoRing.filled < MOVIE_IPU_CHUNK) {
        if (FeedMovieDecoder(self, 1) == 0) {
            u8 zero[MOVIE_IPU_PADDING];
            FillMemory(zero, 0, MOVIE_IPU_PADDING);
            s32 filled = self->videoRing.filled;
            FillRingBufferFromMemory(&self->videoRing, MOVIE_IPU_PADDING - (filled % 32), zero);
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

// Decoder callback 4: feeds the decoder once without waiting for data; always 1.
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

// Builds the packet that copies a decoded picture of width by height pixels from main memory
// (picture, one 16x16 macroblock after another, column by column) into the GS memory of the
// movie's texture, a macroblock per image transfer, then waits for the uploads to finish.
void UploadMovieFrame(void* packetMemory, u8* picture, s32 width, s32 height)
{
    s32 columns = width / 16;
    s32 rows = height / 16;
    s32 row;
    s32 column;
    PacketWriter packet;

    // The transfers' destination buffer and size.
    InitGifPacket(&packet);
    UsePacketBufferMemory(&packet, MOVIE_UPLOAD_PACKET_SIZE, packetMemory);
    BeginDmaTag(&packet);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_BITBLTBUF, GS_BITBLTBUF_DEST(MOVIE_PICTURE_GS_BLOCK, MOVIE_PICTURE_GS_WIDTH, GS_PSMCT32));
    AddGifRegisterWrite(&packet, GS_TRXREG, GS_TRXREG(16, 16));
    // One image transfer per macroblock, its pixels referenced where the decoder put them.
    for (column = 0; column < columns; column++) {
        for (row = 0; row < rows; row++) {
            BeginGifTag(&packet, 0, 1, GIF_REG_AD);
            AddGifRegisterWrite(&packet, GS_TRXPOS, GS_TRXPOS_DEST(column << 4, row << 4));
            AddGifRegisterWrite(&packet, GS_TRXDIR, GS_TRXDIR_HOST_TO_LOCAL);
            AddGifImageTag(&packet, MOVIE_BLOCK_QWORDS);
            AddDmaRefTag(&packet, MOVIE_BLOCK_QWORDS, DMA_PHYSICAL_ADDRESS(picture));
            picture += MOVIE_BLOCK_BYTES;
        }
    }
    // Finish with a texture flush.
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEXFLUSH, 0);
    AddGifRegisterWrite(&packet, GS_FINISH, 0);
    EndGifPacket(&packet);
    AddDmaEndTag(&packet);
    DetachPacketBuffer(&packet, 0, 0);
}

// Builds the packet that draws the decoded movie picture as one textured sprite across the
// screen (640 by 224 pixels around the centre), from the movie's texture with linear filtering,
// its texture coordinates (at texel centres) up to the picture's width and height.
void DrawMovieFrame(void* packetMemory, s32 width, s32 height)
{
    PacketWriter packet;
    InitGifPacket(&packet);
    UsePacketBufferMemory(&packet, MOVIE_DRAW_PACKET_SIZE, packetMemory);
    BeginDmaTag(&packet);
    // The texture and how it is drawn: clamped, filtered, blended, with no depth test.
    BeginGifTag(&packet, GS_PRIM_SPRITE, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEX0_1,
                        GS_TEX0(MOVIE_PICTURE_GS_BLOCK, MOVIE_PICTURE_GS_WIDTH, GS_PSMCT32, 10, 10, 0, GS_TFX_DECAL));
    AddGifRegisterWrite(&packet, GS_TEX1_1, GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR));
    AddGifRegisterWrite(&packet, GS_CLAMP_1, GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP));
    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    // The sprite, then a FINISH.
    BeginGifTag(&packet, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_UV, 5,
                GIF_REGS5(GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_AD));
    AddGifUvEntry(&packet, 8, 8);
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(-320), MOVIE_GS_COORD(-112), 0, 0);
    AddGifUvEntry(&packet, (width << 4) | 8, (height << 4) | 8);
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(320), MOVIE_GS_COORD(112), 0, 0);
    AddGifRegisterWrite(&packet, GS_FINISH, 0);
    EndGifPacket(&packet);
    AddDmaEndTag(&packet);
    DetachPacketBuffer(&packet, 0, 0);
}

// Queues a movie (a key in g_movieKeys) to play unless one is queued already, and unlocks it for
// the hideout's movie selector.
void QueueMovie(MoviePlayer* self, void* key)
{
    s32 bit;
    s32 movie;

    if (self->queued != 0) {
        return;
    }
    self->queued = (IdentityKey*)key;
    movie = FindKeyIndex((IdentityKey*)key);
    if ((u32)movie >= MOVIE_COUNT) {
        bit = 0;
    } else {
        bit = MOVIE_BIT(movie);
    }
    g_saveData->unlockedMovies |= bit;
}

// Plays the queued movie and then the one queued after it, clearing both (main_loop.cpp, when
// a movie is queued).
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
// steps frames (clock, pad, disc check) until it finishes. Skipping (MOVIE_SKIP_BUTTONS or a fade
// request) is allowed only for a movie watched before (GameProgress::watchedMovies, or the keyed
// movie once seen); plays MOVIE_ERROR_SOUND if the stream cannot be opened.
void PlayMovie(MoviePlayer* self, IdentityKey* key)
{
    StreamReader reader;
    KeyId fileId;
    SetScreenOwner(MOVIE_SCREEN_OWNER);
    self->movieIndex = FindKeyIndex(key);
    // Open the movie's sectors and set up the decoder; a missing stream gives an error sound.
    InitStreamReader(&reader, g_packetBufferMemory);
    if (KeyIdOfMovie::Of(&fileId, key) && OpenSectorStreamRange(&reader, &fileId)) {
        InitMoviePlayback(self, &reader);
        // Step the decoder a frame at a time; a movie watched before may be skipped.
        while (!GetMpegDecoderStatus((MpegHandle*)&self->decoder)) {
            AdvanceGameClockElapsed(&g_gameClock);
            UpdatePadConnection(&g_padRecord);
            s32 maySkip = 0;
            if (SameMovieKey::Of(key, &g_watchedMovieKey)) maySkip = g_keyedMovieWatched != 0;
            u32 watchedBit;
            if (self->movieIndex >= MOVIE_COUNT) watchedBit = 0;
            else watchedBit = 1u << self->movieIndex;
            if (g_saveData->watchedMovies & watchedBit) maySkip = 1;
            if (maySkip) {
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) break;
                if (g_padRecord.flags & MOVIE_SKIP_BUTTONS) {
                    ClearPadPressedBits(&g_padRecord, MOVIE_SKIP_BUTTONS);
                    break;
                }
            }
            // Stop when the disc check finds a problem.
            StepDiscSectorCheck();
            if (g_discSectorCheckState != DISC_SECTOR_CHECK_READY) break;
            StepMovieFrame(self);
        }
        if (SameMovieKey::Of(key, &g_watchedMovieKey)) g_keyedMovieWatched = 1;
        FinishMovie(self);
        CloseStreamReader(&reader);
    } else {
        StartSoundEffect(MOVIE_ERROR_SOUND, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
    ClearScreenOwner(MOVIE_SCREEN_OWNER);
    DestroyStreamReader(&reader, 2);
}

// Prepares the player to play from a stream reader (PlayMovie): buffers, the video ring
// (uncached), the audio stream, the MPEG decoder with its stream and decoder callbacks (fed
// until it stops asking), the upload and draw packets, and the CRC-32 table of
// AdvanceCodeChecksum.
void InitMoviePlayback(MoviePlayer* self, void* reader)
{
    // Buffers, rings and the audio stream.
    self->reader = (StreamReaderWindow*)reader;
    self->decoderWork = g_movieDecoderWork;
    self->picture = g_moviePictureBuffer;
    InitRingBuffer(&self->videoRing, MOVIE_VIDEO_RING_SIZE, (u8*)UNCACHED_ADDRESS(g_movieVideoRingBuffer));
    StartMovieStream(&self->stream);
    // The decoder and its callbacks, fed until it stops asking for data.
    InitMpegLibrary();
    CreateMpegDecoder((MpegHandle*)&self->decoder, self->decoderWork, MOVIE_DECODER_WORK_SIZE);
    SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_VIDEO, 0, (MpegStreamFn)AcceptMovieDataIntoRing, self);
    SetStreamCallback((MpegHandle*)&self->decoder, MOVIE_STREAM_AUDIO, 0, (MpegStreamFn)PassMovieDataToStream, self);
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_STALL, (void*)FlushMovieToIpu, self);
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_COLOUR_CONVERSION, (void*)FeedMovieDecoderWithoutWaiting, self);
    SetMpegCallback((MpegHandle*)&self->decoder, MPEG_MESSAGE_ERROR, (void*)AcceptMovieDecoderEvent, self);
    while (FeedMovieDecoder(self, 1) != 0) {
    }
    // The two GS packets, and the CRC-32 table of the code checksum over the executable.
    self->uploadPacket = g_movieUploadPacket;
    self->drawPacket = g_movieDrawPacket;
    g_fieldOffsetMode = 0;
    g_moviePlayer.cur = (u8*)CODE_CHECKSUM_START;
    g_moviePlayer.remain = (s32)g_moviePlayerChecksumEnd;
    g_moviePlayer.crc = 0xFFFFFFFF;
    // Each entry: its index shifted through the polynomial bit by bit. (retail takes the entry's
    // byte offset and the next index before the shifts: a for loop or table[i] reorders them)
    u8* table = g_movieCrcTable;
    s32 i = 0;
    s32 next;
    do {
        u32 crc = i;
        s32 offset = crc * 4;
        next = crc + 1;
        for (s32 bit = 7; bit >= 0; bit--) {
            if (crc & 1) crc = (crc >> 1) ^ CRC32_POLYNOMIAL; else crc = crc >> 1;
        }
        *(u32*)(table + offset) = crc;
        i = next;
    } while (next < 256);
}

// One byte of a table-driven CRC-32.
static inline u32 Crc32Step(const u32* table, u32 crc, u8 byte)
{
    return table[(crc ^ byte) & 0xff] ^ (crc >> 8);
}

// Folds the next four bytes of the executable's code (from cur) into the running CRC-32, a word
// each frame while a movie plays (StepMovieFrame); when the whole range has been read and the
// result is not zero, the code was changed: it sets g_movieChecksumFailed.
void AdvanceCodeChecksum(MoviePlayer* self)
{
    if (self->remain > 0) {
        s32 remain = self->remain - 4;
        u32* table = (u32*)g_movieCrcTable;
        u8* bytes = self->cur;
        u8* next = bytes + 4;
        u32 crc0 = self->crc;
        u32 crc1, crc2, crc3;

        // (the stores to the player between the steps are retail's order; the last step is
        // split around the cur store as retail does it: Crc32Step after the store differs)
        crc1 = Crc32Step(table, crc0, bytes[0]);
        self->crc = crc1;
        crc2 = Crc32Step(table, crc1, bytes[1]);
        self->crc = crc2;
        self->remain = remain;
        crc3 = Crc32Step(table, crc2, bytes[2]);
        self->crc = crc3;
        u32 entry = table[(crc3 ^ bytes[3]) & 0xff];
        self->cur = next;
        u32 crc = entry ^ (crc3 >> 8);
        self->crc = crc;
        if (remain == 0 && crc != 0) {
            g_movieChecksumFailed = 1;
        }
    }
}

// Plays one movie frame (PlayMovie): feeds the decoder while the decode thread still uploads the
// last picture, decodes the next one and (unless the decoder says to skip it) builds its upload
// and draw packets; then, while the thread is still busy, feeds the decoder and advances the
// code checksum; finally hands the picture to the thread and tops up the audio stream.
void StepMovieFrame(MoviePlayer* self)
{
    MovieStream* stream;
    if (self->threadStep == MOVIE_THREAD_UPLOADING) {
        do {
            (void)FeedMovieDecoder(self, 0);
        } while (self->threadStep == MOVIE_THREAD_UPLOADING);
    }
    if (DecodeMpegPicture((MpegHandle*)&self->decoder, self->picture, MOVIE_MAX_MACROBLOCKS) < 0) {
        return;
    }
    if (self->decoder.skipPicture == 0) {
        UploadMovieFrame(self->uploadPacket, self->picture, self->decoder.width, self->decoder.height);
        DrawMovieFrame(self->drawPacket, self->decoder.width, self->decoder.height);
        SyncDataCache(0);
    }
    stream = &self->stream;
    if (self->threadStep != MOVIE_THREAD_IDLE) {
        do {
            (void)FeedMovieDecoder(self, 0);
            AdvanceCodeChecksum(self);
        } while (self->threadStep != MOVIE_THREAD_IDLE);
    }
    PostSemaphore(self->frameSemaphore);
    UpdateMovieStream(stream);
}

// Ends a movie (PlayMovie): stops and resets the stream and the MPEG decoder, waits for the
// decode thread to go idle, resends the resident images and records the movie as watched (so
// it may be skipped from now on).
void FinishMovie(MoviePlayer* self)
{
    s32 bit;

    self->reader = 0;
    ResetMovieStream(&self->stream);
    StopMovieStream(&self->stream);
    ResetMpegDecoder((MpegHandle*)&self->decoder);
    (void)DeleteMpegDecoder((MpegHandle*)&self->decoder);
    if (self->threadStep != MOVIE_THREAD_IDLE) {
        do {
        } while (self->threadStep != MOVIE_THREAD_IDLE);
    }
    g_fieldOffsetMode = 3;
    SendResidentImages();
    if (self->movieIndex >= MOVIE_COUNT) {
        bit = 0;
    } else {
        bit = MOVIE_BIT(self->movieIndex);
    }
    g_saveData->watchedMovies |= bit;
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
    StreamReaderWindow* window = self->reader;
    s32 count = window->readyLength - window->usedLength;
    s32 taken = DemultiplexBuffer((MpegHandle*)&self->decoder, window->readyStart + window->usedLength, count);
    ConsumeStreamBytes(self->reader, taken);
    return taken;
}

LINKER_REMNANT(func_0018F938);
