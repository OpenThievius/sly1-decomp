// SPDX-License-Identifier: CC0-1.0
// The explosive shots (classes 0x3C to 0x3E, include/explosive.h), at the top of the file, then the
// movie player (g_moviePlayer, include/movie_player.h): it queues the game's MPEG-2 movies and plays
// them from the disc, decoding the pictures on a thread of its own and streaming their audio to the
// IOP. Its name is ours, after the movie player, which holds most of its code.
#include "common.h"
#include "class_id.h"
#include "crc32.h"
#include "ee_registers.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "movie.h"
#include "asm_functions.h"
#include "vu0.h"
#include "explosive.h"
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
#include "world.h"
#include "movie_player.h"
#include "thread_params.h"
#include "packet_writer.h"
#include "list_iter.h"
#include "list_walk.h"
#include "gs_registers.h"
#include "iop_dma_transfer.h"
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
#include "functions/packet_writer.h"
#include "functions/ring_buffer.h"
#include "functions/sound_system.h"
#include "functions/text_format.h"
#include "functions/vector_math.h"
#include "functions/screen_fade.h"
#include "functions/game_progress.h"
#include "functions/world.h"
#include "screen_to_gs.h"
#include "sound_volume_channel.h"
#ifdef VERSION_EU
#include "pal_language.h"
#include "pal_text.h"
#endif

// What ApplyExplosiveShotAttachments works with: what the attachments give, the transform built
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
// The demultiplexer's stream kinds (g_streamIds, mpeg_demultiplexer.cpp) the movie registers
// handlers for: kind 0, video stream 0xE0 plus a number; kind 2, private stream 1 with the
// sub-stream id 0xFFA00000 plus a number; PAL also kind 3, sub-stream 0xFFA10000 plus a number.
// Every movie on both discs is one MPEG-2 video stream 0xE0 (640x480, 29.97 pictures a second)
// and audio in sub-stream 0xFFA00000, except PAL's story movies (all but MOVIE_TOKYO_POLICE_FILE,
// MOVIE_MAKING_OF, MOVIE_COMMERCIALS_AND_OUTTAKES and MOVIE_CREDITS), whose audio is five streams
// 0xFFA10001 to 0xFFA10005, one per language (MovieStream::streamId).
#define MOVIE_STREAM_VIDEO 0
#define MOVIE_STREAM_AUDIO 2
#define MOVIE_STREAM_LANGUAGE_AUDIO 3
// The sound played when a movie's stream cannot be opened.
#define MOVIE_ERROR_SOUND 0x7B

// PAL only: audio of format MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS (IopRingSink::format, from the
// audio header) goes to the IOP a 1 KiB block of one channel at a time [inference: SPU2 ADPCM,
// whose 16-byte frames carry their loop flags in their second byte, which IopRingSink::Put sets];
// the audio track the data carries is unknown until the first block (MovieStream::streamId);
// and what PAL's FeedMovieDecoder reports.
#define MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS 0x10
#define MOVIE_AUDIO_CHANNEL_BLOCK 0x400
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
#define MOVIE_MASTER_VOLUME 0x200   // IOP_VOLUME_CHANNEL_MASTER, turned down to half meanwhile
#define IOP_ALL_VOICES 0xFFFFFFFF
#define MOVIE_HEADER_SIZE 0x28
#ifdef VERSION_EU
#define MOVIE_DATA_RING_SIZE 0x20000
#else
#define MOVIE_DATA_RING_SIZE 0xC000
#endif
#define MOVIE_VIDEO_RING_SIZE 0x30000
#define UNCACHED_ADDRESS(address) ((s32)(address) | 0x20000000)
#define MOVIE_DECODER_WORK_SIZE 0x152F68
#define MOVIE_MAX_MACROBLOCKS 0x4B0 // DecodeMpegPicture's limit: 40 x 30 macroblocks, the 640 x 480 of every movie
// What FlushMovieToIpu gathers in the video ring before draining it to the IPU, the most one
// IPU transfer takes, and the zeros that end the data.
#define MOVIE_IPU_CHUNK 0x1000
#define MOVIE_IPU_PADDING 0x40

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

// AdvanceCodeChecksum's range: the executable's code, from just after its first words.
#define MOVIE_CHECKSUM_START (CODE_START_ADDRESS + 0x10)

u8 g_movieDataRingBuffer[0xC000] __attribute__((aligned(64)));
extern DmaChannel* g_gifChannel;
u8 g_movieCrcTable[0x20CA0] __attribute__((aligned(32)));
extern s32 g_fieldOffsetMode;
extern const u32 g_movieKeys[128];
u8 g_packetBufferMemory[0x8040] __attribute__((aligned(128)));
extern s32 g_discSectorCheckState;
u8 g_movieDecodeThreadStack[0x1000] __attribute__((aligned(128)));
extern u8 g_globalPointer[];
extern s32 g_movieDecodeThread;
u8 g_movieDecoderWork[0xEBFC0] __attribute__((aligned(64)));
u8 g_moviePictureBuffer[0x12C000] __attribute__((aligned(64)));
u8 g_movieVideoRingBuffer[0x30000] __attribute__((aligned(64)));
u8 g_movieUploadPacket[0x1C280] __attribute__((aligned(64)));
u8 g_movieDrawPacket[0x120] __attribute__((aligned(64)));
extern u8 g_movieChecksumLength[];

extern "C" void SyncDataCache(s32 mode);
extern "C" void* StartIopDma(IopDmaTransfer* span, s32 count);
extern "C" s32 GetIopDmaStatus(void* transfer);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 PostSemaphore(s32 sema);
extern "C" void* FillMemory(void* dest, s32 value, s32 size);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);
extern "C" s32 MakeThread(ThreadParams* params);

// This file's functions.
void LaunchExplosiveShot(ExplosiveShot* self);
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
s32 AcceptMovieDataIntoRing(MpegHandle* decoder, MpegStreamPacket* block, MoviePlayer* player);
s32 PassMovieDataToStream(MpegHandle* decoder, MpegStreamPacket* block, MoviePlayer* player);
s32 FlushMovieToIpu(MpegHandle* decoder, MpegMessage* message, MoviePlayer* self);
s32 FeedMovieDecoderWithoutWaiting(MpegHandle* decoder, MpegMessage* message, MoviePlayer* player);
s32 IgnoreMovieDecoderError(void);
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
#ifdef VERSION_EU
s32 InitIopRingSinkFromHeader(IopRingSink* self, PalMovieStreamHeader* header);
void SplitMovieAudioChannels(IopRingSink* self, s32 size, u8* data);
s32 WriteIopRingBlockByFormat(IopRingSink* self, s32 size, u8* data);
void UpdateIopRingSinkByFormat(IopRingSink* self);
extern char g_emptyText[];
#endif

// Fills keyId from a movie key: the movie's first disc sector (words 0 and 5, folded) and its
// length in bytes (words 1 and 7, folded), which OpenSectorStreamRange reads; whether the key
// gives a length.
static inline s32 KeyIdOfMovie(KeyId* keyId, IdentityKey* key)
{
    ClearKeyId(keyId);
    if (!key) {
        return 0;
    }
    u32 high = key->words[1] ^ key->words[7];
    keyId->k1 = high;
    keyId->k0 = key->words[0] ^ key->words[5];
    return high != 0;
}

// Whether the reader has used all the data it holds.
static inline bool ReaderEmpty(StreamReaderWindow* reader) { return reader->readyLength == reader->usedLength; }

// Whether every component of a vector is within 0.0001 of zero (too short to face along).
static inline s32 IsNearlyZeroVector(const Vec4& v)
{
    return __builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(v))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(v))) < 0.0001f
        && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(v))) < 0.0001f;
}

ObjectLink g_explosiveShotLinks[1] = { { 2, 0x317, offsetof(ExplosiveShot, animation) } };
f32 g_homingShotLookahead = 0.5f;
// Each movie's title (movie.h), shown by the hideout's movie selector: PAL gives the text ids of
// the titles in the text table.
#ifdef VERSION_EU
const char* g_movieTitles[16] = {
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_SECRET_POLICE_FILE),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_TOKYO_POLICE_FILE),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_MAKING_OF),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_COMMERCIALS_AND_OUTTAKES),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_TIDE_OF_TERROR),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_RALEIGH_HUNG_OUT_TO_DRY),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_SUNSET_SNAKE_EYES),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_MUGGSHOT_BUSTED),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_VICIOUS_VOODOO),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_MZ_RUBY_VEXED),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_FIRE_IN_THE_SKY),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_PANDA_KING_ON_ICE),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_COLD_HEART_OF_HATE),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_TEN_SECONDS),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_THIEVIUS_RACCOONUS),
    (const char*)(PAL_TEXT_MOVIE_TITLES + MOVIE_CREDITS)
};
#else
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
#endif
MoviePlayer g_moviePlayer;
s32 g_movieChecksumFailed;
s32 g_logoMovieWatched;

// The init method: initializes the explosive and marks it ready (to face its velocity).
void InitExplosiveShot(ExplosiveShot* self)
{
    InitExplosive(self);
    self->ready = 1;
}

// The load method: loads the explosive, resolves its links and sets flag bit 40, clearing
// bit 41.
void LoadExplosiveShot(ExplosiveShot* self, BufferedStream* stream)
{
    LoadExplosive(self, stream);
    ResolveObjectLinks(self, 1, g_explosiveShotLinks);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
}

// The unregister method: unregisters the collider and stops its animation player.
void UnregisterExplosiveShot(ExplosiveShot* self)
{
    UnregisterCollider(self);
    if (self->animationPlayer != NULL) {
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
}

// The mover (move): moves the collider with its position and orientation attachments set aside for
// the move, after rebuilding its basis from its velocity when it is ready.
void MoveExplosiveShot(ExplosiveShot* self, s32 flag, f32 dt)
{
    if (self->ready != 0) {
        BuildBasisFromX(&self->velocity, &self->rot);
    }
    Attachment* savedPosition = self->positionAttachment;
    Attachment* savedOrientation = self->orientationAttachment;
    self->positionAttachment = NULL;
    self->orientationAttachment = NULL;
    MoveCollider(self, dt, flag);
    self->positionAttachment = savedPosition;
    self->orientationAttachment = savedOrientation;
}

// Class 0x3C's launch method: records the target object and point the launch gives (anchorObject,
// anchorOffset), starts its animation player if it has an animation, and, when it is ready and
// moving, turns it to face its velocity.
void LaunchExplosiveShot(ExplosiveShot* self, PlacedObject* anchor, Vec4* offset)
{
    self->anchorObject = anchor;
    self->anchorOffset = *offset;
    if (self->animation != NULL) {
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
void ApplyExplosiveShotAttachments(ExplosiveShot* self, void* camera, void* parentTransform)
{
    AttachedTransformFrame f;

    if ((self->flags & PLACED_FLAG_HIDDEN) == 0) {
        if (self->positionAttachment == NULL && self->orientationAttachment == NULL) {
            ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)parentTransform);
        } else {
            // What the attachments give, or the origin and the identity in their place.
            if (self->positionAttachment != NULL) {
                self->positionAttachment->vt->getPos(self->positionAttachment, 0.0f, &f.position, &f.positionVector);
            } else {
                f.position = g_zeroVector;
            }
            if (self->orientationAttachment != NULL) {
                self->orientationAttachment->vt->getRot(self->orientationAttachment, 0.0f, &f.rotation, &f.rotationVector);
            } else {
                f.rotation = g_identityMatrix;
            }
            // The object's transform, then the attachments' transform applied to it.
            BuildPlacedObjectTransform(self, (Quad16*)parentTransform, (ScaledTransform*)&f.objectTransform);
            BuildMatrixFromRotationAndTranslation(&f.position, &f.rotation, &f.attachedTransform);
            ((void (*)(Mat4A*, Mat4A*, Mat4A*))MultiplyMatrices)(&f.combined, &f.objectTransform, &f.attachedTransform);
            f.objectTransform = f.combined;
            ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)&f.objectTransform);
        }
    }
}

// The contact-ignore test: whether the shot ignores other: its allowedContact object (the launcher's
// root), anything matching one of its ignored ids or kinds, or whatever the base collider test ignores.
s32 TestExplosiveShotIgnoresContact(ExplosiveShot* self, void* other)
{
    if (other == self->allowedContact) {
        return 1;
    }
    for (s32 i = 0; i < self->ignoredIdCount; i++) {
        if (MatchesObjectId((BaseObject*)other, self->ignoredIds[i]) != 0) {
            return 1;
        }
    }
    for (s32 j = 0; j < self->ignoredKindCount; j++) {
        if (IsObjectOfKind((BaseObject*)other, self->ignoredKinds[j]) != 0) {
            return 1;
        }
    }
    return TestCollidersIgnoreContact(self, (Collider*)other);
}

// Adds an object id to the shot's list of 4 ids it ignores (TestExplosiveShotIgnoresContact).
void AddShotIgnoredId(ExplosiveShot* self, s32 id)
{
    u32 count = self->ignoredIdCount;
    if (count < 4) {
        self->ignoredIds[count] = id;
        self->ignoredIdCount = count + 1;
    }
}

// Adds a kind to the shot's list of 4 kinds it ignores (TestExplosiveShotIgnoresContact).
void AddShotIgnoredKind(ExplosiveShot* self, s32 kind)
{
    s32 count = self->ignoredKindCount;
    if ((u32)count < 4) {
        self->ignoredKinds[count] = kind;
        self->ignoredKindCount = count + 1;
    }
}

// Class 0x3D's init method: initializes the straight shot as an explosive shot without gravity.
void InitStraightShot(ExplosiveShot* self)
{
    InitExplosiveShot(self);
    self->gravity = g_zeroVector;
}

// Class 0x3D's launch method: launches the straight shot as the base does, then sets the velocity
// it keeps to glideSpeed along its velocity's direction (along X when it has none).
void LaunchStraightShot(SteeredShot* self, PlacedObject* target, Vec4* offset)
{
    LaunchExplosiveShot(self, target, offset);
    u128 speed = Vu0::ScalarAt(self->glideSpeed);
    Vu0::Q(self->goalVelocity) = Vu0::MulX(Vu0::NormalizeOrMoved(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)), speed);
}

// Class 0x3D's step method: steps the collider, then adds a force that pulls its velocity to the
// velocity it keeps within one step, its length clamped to turnRate (a maximum acceleration).
void StepStraightShot(SteeredShot* self, f32 dt)
{
    Vec4 accel;
    Vec4 dtVector;
    StepCollider(self, dt);
    Vu0::Q(dtVector) = Vu0::FromFloat(dt);
    Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->goalVelocity), Vu0::Q(self->velocity)), Vu0::Q(dtVector));
    ClampVectorLength(&accel, &accel, self->turnRate);
    AddColliderForce(self, &accel);
}

// Class 0x3E's launch method: launches the homing shot like LaunchExplosiveShot and sets the time
// at which it should reach its target: glideSpeed seconds from now when that is positive, otherwise
// computed from the distance to where the target will be and turnRate (at most four seconds).
void LaunchHomingShot(SteeredShot* self, PlacedObject* target, Vec4* offset)
{
    Mat3 rot;
    Vec4 halfBack;
    Vec4 reach;
    Vec4 pos;
    ColliderSpan hit;
    LaunchExplosiveShot(self, target, offset);
    f32 speed = self->glideSpeed;
    if (0.0f < speed) {
        self->arrivalTime = g_gameTime + speed;
    } else {
        // Where the anchor point will be a moment from now.
        ComputeObjectFrameAtTime(self->anchorObject, NULL, g_homingShotLookahead, &pos, &rot, NULL, NULL);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        // The rate of the trip there: when a step of turnRate from minus half the velocity
        // reaches 1.5 times the gap plus that (at least a quarter: four seconds at most).
        Vu0::Q(halfBack) = Vu0::MulX(Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        ClampVectorLength(&halfBack, &halfBack, self->turnRate * 0.75f);
        Vu0::Q(reach) = Vu0::MulAddX(Vu0::Q(halfBack), Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f));
        FindSegmentSphereSpan(&g_zeroVector, &halfBack, &reach, self->turnRate, 1, &hit);
        f32 exitTime = hit.time[1];
        f32 rate = 0.25f;
        rate = rate >? exitTime;
        self->arrivalTime = g_gameTime + 1.0f / rate;
    }
}

// The homing shot's mover (move): moves it one step of dt: until its arrival time it follows a
// Hermite curve to the anchor object's position a short time ahead, afterwards it coasts. Once
// ready it faces its velocity with up from gravity; then it moves its flagged children and
// recomputes its frame unless hold is set.
void MoveHomingShot(SteeredShot* self, s32 hold, f32 dt)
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
        ComputeObjectFrameAtTime(self->anchorObject, NULL, g_homingShotLookahead <? remain, &pos, &rot, NULL, NULL);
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
            SplitVectorAlongAxis(&accel, &self->rot.r[0], NULL, &upHint);
            u128 upFromGravity = Vu0::Scalar(-1.0f);
            u128 sideways = Vu0::Q(upHint);
            u128 gravity = Vu0::Q(g_currentWorld->gravity);
            u128 bank = Vu0::ScalarAt(self->bankScale);
            Vu0::Q(upHint) = Vu0::MulXSum(gravity, upFromGravity, sideways, bank);
            BuildBasisFromXAndZHint(&self->velocity, &upHint, &self->rot);
        }
    }
    // Move the children that move with it, then let the class rebuild the frame.
    ListWalk walk(&self->children);
    for (PlacedObject* child = (PlacedObject*)walk.First(); child != NULL; child = (PlacedObject*)walk.Next()) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            child->desc->move(child, dt, 1);
        }
    }
    if (hold == 0) {
        if (self->desc->recomputeFrame != NULL) {
            self->desc->recomputeFrame(self);
        }
    }
}

// The index in g_movieKeys (a Movie) of the movie key naming the same movie as key, or -1.
s32 FindKeyIndex(IdentityKey* key)
{
    IdentityKey* movieKey = (IdentityKey*)g_movieKeys;
    for (s32 i = 0; i < MOVIE_COUNT; i++, movieKey++) {
        if (SameIdentityKey::Of(movieKey, key)) {
            return i;
        }
    }
    return -1;
}

// The title of a movie (Movie), "Nil" for MOVIE_NONE, otherwise "(unknown)". PAL's title is the
// text of its string id in the text table, and anything else PAL's empty text.
#ifdef VERSION_EU
const char* GetMovieTitle(s32 index)
{
    if ((u32)index < MOVIE_COUNT) {
        return GetTextTableEntry((s32)g_movieTitles[index]);
    }
    return g_emptyText;
}
#else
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
#endif

// Queues a movie (Movie) to play.
void QueueMovieByIndex(s32 movie)
{
    QueueMovie(&g_moviePlayer, (IdentityKey*)g_movieKeys + movie);
}

// Queues a movie to play, with nextMovie queued to play right after it, and unlocks nextMovie
// for the hideout's movie selector (QueueMovie unlocks the first).
void QueueMovieWithSuccessor(s32 movie, u32 nextMovie)
{
    QueueMovieByIndex(movie);
    g_moviePlayer.queuedNext = (IdentityKey*)g_movieKeys + nextMovie;
    s32 bit;
    if (nextMovie >= MOVIE_COUNT) {
        bit = 0;
    } else {
        bit = MOVIE_BIT(nextMovie);
    }
    g_saveData->unlockedMovies |= bit;
}

// The decode thread's loop: wait for StepMovieFrame's frame, send the upload packet to the GS,
// apply the pending display flip, then send the draw packet and flip twice: each picture shows
// for two frames, so the 59.94 Hz display shows the movies' 29.97 pictures a second. PAL's
// display runs at 50 Hz with the same movies: it counts its pictures and shows every third for
// one frame only, so three pictures take 2 + 2 + 1 frames, 30 pictures a second.
void RunMovieDecodeThread(void)
{
#ifdef VERSION_EU
    s32 pictures = 0;
#endif
    MoviePlayer* player = &g_moviePlayer;

    for (;;) {
#ifdef VERSION_EU
        pictures++;
#endif
        player->threadStep = MOVIE_THREAD_IDLE;
        AwaitSemaphore(player->frameSemaphore);
        player->threadStep = MOVIE_THREAD_UPLOADING;
        SendGsPacketAndWait(g_gifChannel, player->uploadPacket);
        player->threadStep = MOVIE_THREAD_DRAWING;
        ApplyPendingDisplayFlip();
        SendGsPacketAndWait(g_gifChannel, player->drawPacket);
        FlipDisplayFrame();
#ifdef VERSION_EU
        if (pictures % 3 != 0) {
            SendGsPacketAndWait(g_gifChannel, player->drawPacket);
            FlipDisplayFrame();
        }
#else
        SendGsPacketAndWait(g_gifChannel, player->drawPacket);
        FlipDisplayFrame();
#endif
    }
}

// Creates the frame semaphore and starts the movie decode thread running RunMovieDecodeThread
// (at start-up).
void CreateMovieDecodeThread(void)
{
    ThreadParams params;

    g_moviePlayer.frameSemaphore = CreateLockSemaphore(0, 1);
    g_moviePlayer.reader = NULL;
    FillMemory(&params, 0, sizeof(params));
    params.entry = RunMovieDecodeThread;
    params.stack = g_movieDecodeThreadStack;
    params.gp = g_globalPointer;
    params.stackSize = MOVIE_DECODE_THREAD_STACK_SIZE;
    params.priority = MOVIE_DECODE_THREAD_PRIORITY;
    g_movieDecodeThread = MakeThread(&params);
    RunThread(g_movieDecodeThread, NULL);
}

#ifdef VERSION_EU
// Only in PAL, in InitIopRingSink's place: copies the audio's format and parameters from its header
// into the sink, opens the IOP's ring with the arguments of that format (four 1 KiB blocks per
// channel for MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS, else the 0x6000-byte ring US opens) and on success
// resets the sink. Whether the ring opened.
s32 InitIopRingSinkFromHeader(IopRingSink* self, PalMovieStreamHeader* header)
{
    s32 format = header->format;
    self->format = format;
    self->sampleRate = header->sampleRate;
    s32 channels = header->channels;
    self->channels = channels;
    self->interleave = header->interleave;
    if (format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        self->capacity = channels << 12;    // four blocks per channel
        self->iopBase = OpenIopRing(0x400, 0x1000, 0x400, 0, 2, 3);
    } else {
        self->capacity = MOVIE_IOP_RING_SIZE;
        self->iopBase = OpenIopRing(MOVIE_IOP_RING_SIZE, 0, 0x400, 0, 2, 2);
    }
    if (self->iopBase >= 0) {
        ResetIopRingSink(self);
        return 1;
    }
    return 0;
}
#else
// Sets the sink's capacity and IOP base address, and resets it.
void InitIopRingSink(IopRingSink* self, s32 capacity, s32 iopBase)
{
    self->iopBase = iopBase;
    self->capacity = capacity;
    ResetIopRingSink(self);
}
#endif

// Marks the sink empty: all of its capacity free, nothing used, positions at 0.
void ResetIopRingSink(IopRingSink* self)
{
    self->freeBytes = self->capacity;
    self->usedBytes = 0;
    self->readPosition = 0;
    self->writePosition = 0;
    self->totalWritten = 0;
}

#ifdef VERSION_EU
// Only in PAL: for audio of MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS with more than one channel,
// rearranges size bytes of data, a block per channel at a time, through a scratch buffer, from
// the channels' interleaved runs of interleave bytes to one block per channel (IopRingSink::Put,
// before writing).
void SplitMovieAudioChannels(IopRingSink* self, s32 size, u8* data)
{
    if (self->format != MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        return;
    }
    if (self->channels == 1) {
        return;
    }
    PushBackMemoryMark();
    s32 chunk = self->channels << 10;
    u8* cursor = data;
    u8* scratch = (u8*)AllocateBackMemory(chunk);
    s32 left = size;
    // Each chunk: deal its interleave-sized runs to the channels in turn, then copy it back.
    while (left != 0) {
        s32 channel = 0;
        s32 row = 0;
        s32 offset = 0;
        for (; offset < chunk; offset += self->interleave) {
            CopyMemory(scratch + ((channel << 10) + row * self->interleave), cursor + offset, (u32)self->interleave);
            channel++;
            if (channel >= self->channels) {
                row++;
                channel = 0;
            }
        }
        CopyMemory(cursor, scratch, (u32)chunk);
        cursor += chunk;
        left -= chunk;
    }
    PopBackMemoryMark();
}
#endif

// Data sink of the movie's audio: writes up to count bytes of data (whole kilobytes, at most the
// free space) into the IOP ring, wrapping at its end; with count 0 or less, all the free space
// up to the ring's end. Gives how many bytes it wrote. PAL's sink for
// MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS first splits the channels and writes a block at a time, setting
// flags in the data by the block's slot among its channel's four.
#ifdef VERSION_EU
s32 IopRingSink::Put(s32 count, u8* data)
{
    s32 total = 0;
    s32 left = count;

    // How much: whole blocks (a block per channel in channel blocks) of the free space.
    if (count <= 0 || freeBytes < count) {
        left = freeBytes;
    }
    if (format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        left &= -(channels << 10);
        SplitMovieAudioChannels(this, left, data);
    } else {
        left &= -MOVIE_IOP_RING_BLOCK;
    }
    // Write block by block, wrapping at the ring's end; channel blocks go a block at a time, and
    // each channel's four slots make a loop: the first block's first two frames and the last
    // block's last frame get flags [inference: SPU2 ADPCM loop start, repeat and end flags, in
    // the second byte of a 16-byte frame].
    while (left != 0) {
        s32 chunk;
        s32 toEnd = capacity - writePosition;
        if (left < toEnd) {
            chunk = left;
        } else {
            chunk = toEnd;
        }
        u8* block = data + total;
        if (format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
            s32 slot = totalWritten / 1024 / channels % 4;
            chunk = MOVIE_AUDIO_CHANNEL_BLOCK;
            if (slot == 0) {
                block[1] = 6;
                block[0x11] = 2;
            } else if (slot == 3) {
                block[0x3F1] = slot;
            }
        }
        s32 written = WriteIopRingBlockByFormat(this, chunk, block);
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
        if (count <= 0) {
            break;
        }
    }
    return total;
}
#else
s32 IopRingSink::Put(s32 count, u8* data)
{
    s32 total = 0;
    s32 left = count;

    // How much: the free space when count is 0 or less or too large, in whole blocks.
    if (count <= 0 || freeBytes < count) {
        left = freeBytes;
    }
    left &= -MOVIE_IOP_RING_BLOCK;
    // Write up to the ring's end each time, wrapping the write position.
    while (left != 0) {
        s32 toEnd = capacity - writePosition;
        s32 written = WriteIopRingBlock(this, left < toEnd ? left : toEnd, data + total);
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
        if (count <= 0) {
            break;
        }
    }
    return total;
}
#endif

#ifdef VERSION_EU
// Only in PAL, in WriteIopRingBlock's place: copies a block into the IOP's ring (waiting for the
// transfer), then for channel blocks tells the IOP where the block goes: its slot (1 KiB apart)
// within its channel's 4 KiB. Channel blocks all land at the ring's base.
s32 WriteIopRingBlockByFormat(IopRingSink* self, s32 size, u8* data)
{
    IopDmaTransfer span;
    s32 position = 0;

    // Channel blocks all land at the ring's base; the IOP is told where they go.
    if (self->format != MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        position = self->writePosition;
    }
    span.src = (s32)data;
    span.dst = self->iopBase + position;
    span.size = size;
    span.mode = 0;
    SyncDataCache(0);
    void* transfer = StartIopDma(&span, 1);
    while (GetIopDmaStatus(transfer) >= 0) {
    }
    if (self->format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        s32 blocks = self->totalWritten / 1024;
        s32 round = blocks / self->channels;
        s32 channel = blocks % self->channels;
        s32 slot = round % 4;
        SendIopRingBlockSlot(size, (slot << 10) + (channel << 12));
    }
    return size;
}

// Only in PAL, in UpdateIopRingSink's place: recomputes the sink's free and used bytes and read
// position from where the IOP plays: for channel blocks from the IOP's reply to
// GetIopRingBlockIndex times the channel count, otherwise as UpdateIopRingSink does.
void UpdateIopRingSinkByFormat(IopRingSink* self)
{
    if (self->format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        s32 readBytes = GetIopRingBlockIndex() * self->channels;
        if (readBytes >= 0 && self->capacity >= readBytes) {
            s32 readPosition = readBytes % self->capacity;
            self->readPosition = readPosition;
            if (readPosition == self->writePosition) {
                self->freeBytes = self->capacity;
            } else {
                self->freeBytes = readPosition - self->writePosition + self->capacity;
                self->freeBytes = self->freeBytes % self->capacity;
            }
        }
        self->usedBytes = self->capacity - self->freeBytes;
    } else {
        s32 iopPosition = GetIopRingPosition() & 0xFFFFFF;  // the IOP address's 24 bits
        s32 base = self->iopBase;
        s32 writePosition = self->writePosition;
        s32 capacity = self->capacity;
        s32 freeBytes = iopPosition - base - writePosition - MOVIE_IOP_RING_SPARE;
        self->freeBytes = freeBytes + capacity;
        self->freeBytes = self->freeBytes % capacity;
        self->usedBytes = capacity - self->freeBytes;
        self->readPosition = writePosition - self->usedBytes + capacity;
        self->readPosition = self->readPosition % capacity;
    }
}
#else
// Copies size bytes to the sink's IOP ring at the write position by DMA and waits for the
// transfer to finish.
s32 WriteIopRingBlock(IopRingSink* sink, s32 size, u8* data)
{
    IopDmaTransfer span;
    span.src = (s32)data;
    span.dst = sink->iopBase + sink->writePosition;
    span.size = size;
    span.mode = 0;
    SyncDataCache(0);
    void* transfer = StartIopDma(&span, 1);
    while (GetIopDmaStatus(transfer) >= 0) {
    }
    return size;
}

// Reads where the IOP plays in its ring and recomputes the sink's free bytes (keeping
// MOVIE_IOP_RING_SPARE spare), used bytes and read position, all modulo the capacity.
void UpdateIopRingSink(IopRingSink* self)
{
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
#endif

// Data sink: the IOP ring copies the bytes away, so the ring's space is free at once.
s32 IopRingSink::ReadsInPlace()
{
    return 0;
}

// Data sink of the video: starts an IPU input DMA of up to MOVIE_IPU_CHUNK bytes (whole
// quadwords) from data, with the DMA channels held while it is set up; gives the bytes sent.
s32 IpuDmaSink::Put(s32 size, u8* data)
{
    s32 bytes = size & 0xFFFFFFF0;
    if (bytes > MOVIE_IPU_CHUNK) bytes = MOVIE_IPU_CHUNK;
    u32 savedEnable = EE_REGISTER(DMA_ENABLEW);
    EE_REGISTER(DMA_ENABLEW) = DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_TO_IPU_QWC) = (u32)bytes >> 4;
    u32 physical = (u32)data & EE_PHYSICAL_MASK;
    EE_REGISTER(DMA_TO_IPU_MADR) = physical;
    EE_REGISTER(DMA_TO_IPU_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY;
    EE_REGISTER(DMA_ENABLEW) = savedEnable;
    return bytes;
}

// Data sink: the IPU's DMA reads the ring's memory in place, so its bytes stay held until
// ConsumeSpan.
s32 IpuDmaSink::ReadsInPlace()
{
    return 1;
}

// Opens the movie's audio stream (InitMoviePlayback): silences the game's sounds, waits for the
// IOP and the disc to settle, saves and sets the two channel volumes, then opens the IOP ring
// and sets up the header and data rings and the sink; the stream stays closed when the ring
// cannot be opened. PAL opens no ring here (InitIopRingSinkFromHeader opens it once the header is in)
// and forgets the stream id.
// Declared to return a value it never sets; its one caller, InitMoviePlayback, ignores it.
s32 StartMovieStream(MovieStream* self)
{
#ifndef VERSION_EU
    s32 ringBase;
#endif
    SuspendIopVoices(IOP_ALL_VOICES);
    PushIopChannel2Setting(g_currentWorld, 0, 0);
    StopAllIopSounds();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(0);
    self->savedMovieVolume = GetIopVolumeChannel(MOVIE_SOUND_CHANNEL);
    self->savedMasterVolume = GetIopVolumeChannel(IOP_VOLUME_CHANNEL_MASTER);
    SetIopVolumeChannel(MOVIE_SOUND_CHANNEL, MOVIE_SOUND_VOLUME);
    SetIopVolumeChannel(IOP_VOLUME_CHANNEL_MASTER, MOVIE_MASTER_VOLUME);
#ifdef VERSION_EU
    self->state = MOVIE_STREAM_HEADER;
    self->streamId = MOVIE_STREAM_ID_UNKNOWN;
    InitRingBuffer(&self->headerRing, MOVIE_HEADER_SIZE, self->header);
    InitRingBuffer(&self->dataRing, MOVIE_DATA_RING_SIZE, g_movieDataRingBuffer);
#else
    ringBase = OpenIopRing(MOVIE_IOP_RING_SIZE, 0x400, 0, 2, 2);
    if (ringBase < 0) {
        self->state = MOVIE_STREAM_CLOSED;
    } else {
        self->state = MOVIE_STREAM_HEADER;
        InitRingBuffer(&self->headerRing, MOVIE_HEADER_SIZE, self->header);
        InitRingBuffer(&self->dataRing, MOVIE_DATA_RING_SIZE, g_movieDataRingBuffer);
        InitIopRingSink(&self->sink, MOVIE_IOP_RING_SIZE, ringBase);
    }
#endif
}

// Resets an open movie stream to read its header again: the IOP ring, both rings and the sink.
void ResetMovieStream(MovieStream* self)
{
    if (self->state != MOVIE_STREAM_CLOSED) {
        ResetIopRing();
        self->state = MOVIE_STREAM_HEADER;
#ifdef VERSION_EU
        self->streamId = MOVIE_STREAM_ID_UNKNOWN;
#endif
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
    SetIopVolumeChannel(MOVIE_SOUND_CHANNEL, self->savedMovieVolume);
    SetIopVolumeChannel(IOP_VOLUME_CHANNEL_MASTER, self->savedMasterVolume);
    PopIopChannel2Setting(g_currentWorld);
    ResumeIopVoices(IOP_ALL_VOICES);
}

// Takes one packet of movie audio (after its 4-byte sub-stream id): the header ring is filled
// first, the rest goes to the data ring; 0 when the data ring has no room for it yet (or the
// stream is closed), otherwise 1. PAL checks the packet's audio track first and, when the header
// is in, opens the sink from it.
#ifdef VERSION_EU
s32 FeedMovieStream(MovieStream* self, s32 size, u8* data)
{
    s32 taken;
    s32 blockStream;

    if (self->state == MOVIE_STREAM_CLOSED) {
        return 0;
    }
    // Keep only the packets of one audio track, the sub-stream id's last byte: the first packet
    // seen of track 0 (a movie's only audio) or of the language being played
    // (g_languageIndex + 1, the five language tracks) chooses it; the others are taken and dropped.
    blockStream = data[3];
    if (self->streamId == MOVIE_STREAM_ID_UNKNOWN) {
        if (blockStream == 0 || blockStream == g_languageIndex + 1) {
            self->streamId = blockStream;
        }
    }
    if (self->streamId != blockStream) {
        return 1;
    }
    // The header first, then the sink is opened from it; the rest goes to the data ring.
    size -= 4;
    data += 4;
    if (self->state == MOVIE_STREAM_HEADER) {
        taken = FillRingBufferFromMemory(&self->headerRing, size, data);
        size -= taken;
        data += taken;
        if (self->headerRing.space > 0) {
            return 1;
        }
        if (InitIopRingSinkFromHeader(&self->sink, (PalMovieStreamHeader*)self->header) != 0) {
            self->state = MOVIE_STREAM_FILLING;
        } else {
            self->state = MOVIE_STREAM_CLOSED;
        }
    }
    if (self->dataRing.space >= size) {
        FillRingBufferFromMemory(&self->dataRing, size, data);
        return 1;
    }
    return 0;
}
#else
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
#endif

// The movie audio's step (StepMovieFrame, and PAL's decoder callbacks): MOVIE_STREAM_FILLING
// drains the data ring to the IOP sink and, once the IOP's ring is full, starts the IOP playing it
// and moves to MOVIE_STREAM_PLAYING, which refreshes the sink's free space from the IOP's position
// and keeps draining into it.
void UpdateMovieStream(MovieStream* self)
{
    switch (self->state) {
    case MOVIE_STREAM_FILLING:
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, &self->sink);
        if (self->sink.freeBytes != 0) {
            break;
        }
#ifdef VERSION_EU
        // PAL: channel blocks start the IOP stream with the audio's sample rate and channels.
        if (self->sink.format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
            StartIopMovieStream(self->sink.iopBase, 0x1000, 0, self->sink.sampleRate, self->sink.channels);
        } else {
            StartIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
        }
#else
        StartIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
#endif
        self->state = MOVIE_STREAM_PLAYING;
        break;
    case MOVIE_STREAM_PLAYING: {
        IopRingSink* sink = &self->sink;
#ifdef VERSION_EU
        UpdateIopRingSinkByFormat(sink);
#else
        UpdateIopRingSink(sink);
#endif
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, sink);
        break;
    }
    }
}

// Stream callback of the video (MOVIE_STREAM_VIDEO): puts a packet's payload into the video ring
// if it has room; 1 when it did, otherwise 0, which stops the demultiplexer until the IPU drains
// the ring.
s32 AcceptMovieDataIntoRing(MpegHandle* decoder, MpegStreamPacket* block, MoviePlayer* player)
{
    if ((u32)player->videoRing.space >= (u32)block->payloadSize) {
        FillRingBufferFromMemory(&player->videoRing, block->payloadSize, block->payload);
        return 1;
    }
    return 0;
}

// Stream callback of the audio: hands a packet's payload to the movie stream; its 0 (the data
// ring is full) stops the demultiplexer the same way.
s32 PassMovieDataToStream(MpegHandle* decoder, MpegStreamPacket* block, MoviePlayer* player)
{
    return FeedMovieStream(&player->stream, block->payloadSize, block->payload);
}

// Decoder callback MPEG_MESSAGE_STALL (the decoder waits on the IPU): feeds the decoder until the
// video ring holds MOVIE_IPU_CHUNK bytes, ending the data with zeros (up to a 32-byte boundary,
// and 32 more) when the stream runs out, then releases what the IPU has read and starts its input
// DMA on the next contiguous run of the ring.
s32 FlushMovieToIpu(MpegHandle* decoder, MpegMessage* message, MoviePlayer* self)
{
#ifdef VERSION_EU
    // PAL: full rings make it top up the audio stream, and the zeros end the data when the reader
    // is at its end.
    while (self->videoRing.filled < MOVIE_IPU_CHUNK) {
        s32 result = FeedMovieDecoder(self, 1);
        if (result == PAL_MOVIE_FEED_END) {
            u8 zero[MOVIE_IPU_PADDING];
            FillMemory(zero, 0, MOVIE_IPU_PADDING);
            FillRingBufferFromMemory(&self->videoRing, MOVIE_IPU_PADDING - (self->videoRing.filled % 32), zero);
            break;
        }
        if (result == PAL_MOVIE_FEED_RINGS_FULL) {
            UpdateMovieStream(&self->stream);
        }
    }
#else
    while (self->videoRing.filled < MOVIE_IPU_CHUNK) {
        if (FeedMovieDecoder(self, 1) == 0) {
            u8 zero[MOVIE_IPU_PADDING];
            FillMemory(zero, 0, MOVIE_IPU_PADDING);
            FillRingBufferFromMemory(&self->videoRing, MOVIE_IPU_PADDING - (self->videoRing.filled % 32), zero);
            break;
        }
    }
#endif
    {
        IpuDmaSink dma;
        ConsumeSpan(&self->videoRing, 0);
        DrainRingBuffer(&self->videoRing, 0, &dma);
    }
    return 1;
}

// Decoder callback MPEG_MESSAGE_COLOR_CONVERSION (the IPU converts a picture's colors): meanwhile
// feeds the decoder once without waiting for data; always 1. PAL also tops up the audio stream.
s32 FeedMovieDecoderWithoutWaiting(MpegHandle* decoder, MpegMessage* message, MoviePlayer* player)
{
    FeedMovieDecoder(player, 0);
#ifdef VERSION_EU
    UpdateMovieStream(&player->stream);
#endif
    return 1;
}

// Decoder callback MPEG_MESSAGE_ERROR: takes every error without a word, where the library would
// otherwise print it (ReportMpegError).
s32 IgnoreMovieDecoderError(void)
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
    DetachPacketBuffer(&packet, NULL, NULL);
}

// Builds the packet that draws the decoded movie picture as one textured sprite across the
// screen (640 pixels by a field's lines, 224 or PAL's 256, around the center), from the movie's
// texture with linear filtering, its texture coordinates (at texel centers) up to the picture's
// width and height.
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
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(-320), MOVIE_GS_COORD(-GS_FIELD_HEIGHT / 2), 0, 0);
    AddGifUvEntry(&packet, (width << 4) | 8, (height << 4) | 8);
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(320), MOVIE_GS_COORD(GS_FIELD_HEIGHT / 2), 0, 0);
    AddGifRegisterWrite(&packet, GS_FINISH, 0);
    EndGifPacket(&packet);
    AddDmaEndTag(&packet);
    DetachPacketBuffer(&packet, NULL, NULL);
}

// Queues a movie (a key in g_movieKeys) to play unless one is queued already, and unlocks it for
// the hideout's movie selector.
void QueueMovie(MoviePlayer* self, void* key)
{
    s32 bit;
    s32 movie;

    if (self->queued != NULL) {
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
    self->queued = NULL;
    self->queuedNext = NULL;
    PlayMovie(self, first);
    if (pending != NULL) {
        PlayMovie(self, pending);
    }
}

// Plays one movie to the end or until skipped, holding the screen (MOVIE_SCREEN_OWNER): opens its
// sectors (KeyIdOfMovie), starts the decoder and steps frames until the decoder reads the
// sequence's end. Each frame advances only the clock's elapsed time (the game's time stands
// still), polls the pad and steps the disc check, which stops the movie when the disc is not
// right. Skipping (MOVIE_SKIP_BUTTONS, or Start while a fade's skip request is stored and the
// world's select flag is held) is allowed only for a movie watched before
// (GameProgress::watchedMovies, or the logo movie once seen); plays MOVIE_ERROR_SOUND if the key
// gives no data.
void PlayMovie(MoviePlayer* self, IdentityKey* key)
{
    StreamReader reader;
    KeyId fileId;
    SetScreenOwner(MOVIE_SCREEN_OWNER);
    self->movieIndex = FindKeyIndex(key);
    // Open the movie's sectors and set up the decoder; a missing stream gives an error sound.
    InitStreamReader(&reader, g_packetBufferMemory);
    if (KeyIdOfMovie(&fileId, key) && OpenSectorStreamRange(&reader, &fileId)) {
        InitMoviePlayback(self, &reader);
        // Step the decoder a frame at a time; a movie watched before may be skipped.
        while (!GetMpegDecoderStatus(&self->decoder)) {
            AdvanceGameClockElapsed(&g_gameClock);
            UpdatePadConnection(&g_padRecord);
            s32 maySkip = 0;
            if (SameIdentityKey::Of(key, &g_logoMovieKey)) maySkip = g_logoMovieWatched != 0;
            u32 watchedBit;
            if (self->movieIndex >= MOVIE_COUNT) watchedBit = 0;
            else watchedBit = 1u << self->movieIndex;
            if (g_saveData->watchedMovies & watchedBit) maySkip = 1;
            if (maySkip) {
#ifdef VERSION_EU
                // PAL: a stop flag after the skip tests.
                s32 stop = 0;
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) {
                    stop = 1;
                } else if (g_padRecord.pressed & MOVIE_SKIP_BUTTONS) {
                    ClearPadPressedBits(&g_padRecord, MOVIE_SKIP_BUTTONS);
                    stop = 1;
                }
                if (stop) break;
#else
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) break;
                if (g_padRecord.pressed & MOVIE_SKIP_BUTTONS) {
                    ClearPadPressedBits(&g_padRecord, MOVIE_SKIP_BUTTONS);
                    break;
                }
#endif
            }
            // Stop when the disc check finds a problem.
            StepDiscSectorCheck();
            if (g_discSectorCheckState != DISC_SECTOR_CHECK_READY) break;
            StepMovieFrame(self);
        }
        if (SameIdentityKey::Of(key, &g_logoMovieKey)) g_logoMovieWatched = 1;
        FinishMovie(self);
        CloseStreamReader(&reader);
    } else {
        StartSoundEffect(MOVIE_ERROR_SOUND, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    }
    ClearScreenOwner(MOVIE_SCREEN_OWNER);
    DestroyStreamReader(&reader, 2);
}

// Prepares the player to play from a stream reader (PlayMovie): buffers, the video ring
// (uncached, read by the IPU's DMA), the audio stream, the MPEG decoder with its stream and
// decoder callbacks, fed until the demultiplexer takes no more (the rings are full), the upload
// and draw packets, and the CRC-32 table of AdvanceCodeChecksum. PAL registers the audio callback
// for both audio kinds of track 0 and of every language's track, and feeds the decoder while
// it takes data.
void InitMoviePlayback(MoviePlayer* self, void* reader)
{
#ifdef VERSION_EU
    s32 channel;

#endif
    // Buffers, rings and the audio stream.
    self->reader = (StreamReaderWindow*)reader;
    self->decoderWork = g_movieDecoderWork;
    self->picture = g_moviePictureBuffer;
    InitRingBuffer(&self->videoRing, MOVIE_VIDEO_RING_SIZE, (u8*)UNCACHED_ADDRESS(g_movieVideoRingBuffer));
    StartMovieStream(&self->stream);
    // The decoder and its callbacks, fed until it stops asking for data.
    InitMpegLibrary();
    CreateMpegDecoder(&self->decoder, self->decoderWork, MOVIE_DECODER_WORK_SIZE);
    SetStreamCallback(&self->decoder, MOVIE_STREAM_VIDEO, 0, (MpegStreamFn)AcceptMovieDataIntoRing, self);
#ifdef VERSION_EU
    for (channel = 0; g_languageCount >= channel; channel++) {
        SetStreamCallback(&self->decoder, MOVIE_STREAM_AUDIO, channel, (MpegStreamFn)PassMovieDataToStream, self);
        SetStreamCallback(&self->decoder, MOVIE_STREAM_LANGUAGE_AUDIO, channel, (MpegStreamFn)PassMovieDataToStream, self);
    }
#else
    SetStreamCallback(&self->decoder, MOVIE_STREAM_AUDIO, 0, (MpegStreamFn)PassMovieDataToStream, self);
#endif
    SetMpegCallback(&self->decoder, MPEG_MESSAGE_STALL, (void*)FlushMovieToIpu, self);
    SetMpegCallback(&self->decoder, MPEG_MESSAGE_COLOR_CONVERSION, (void*)FeedMovieDecoderWithoutWaiting, self);
    SetMpegCallback(&self->decoder, MPEG_MESSAGE_ERROR, (void*)IgnoreMovieDecoderError, self);
#ifdef VERSION_EU
    while (FeedMovieDecoder(self, 1) == PAL_MOVIE_FEED_TAKEN) {
    }
#else
    while (FeedMovieDecoder(self, 1) != 0) {
    }
#endif
    // The two GS packets, and the CRC-32 table of the code checksum over the executable.
    self->uploadPacket = g_movieUploadPacket;
    self->drawPacket = g_movieDrawPacket;
    g_fieldOffsetMode = 0;
    g_moviePlayer.checksumCursor = (u8*)MOVIE_CHECKSUM_START;
    g_moviePlayer.checksumRemaining = (s32)g_movieChecksumLength;
    g_moviePlayer.checksum = CRC32_INITIAL;
    // Each entry: its index shifted through the polynomial bit by bit.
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

// Folds the next four bytes of the executable's code (from checksumCursor) into the running
// CRC-32: a word on each pass of StepMovieFrame's wait for the decode thread, starting over
// with each movie (InitMoviePlayback); when the whole range has been read within one movie and
// the result is not zero, the code was changed: it sets g_movieChecksumFailed, which slows the
// vehicles (ControlPathFollower) and keeps the hover blaster from aiming (hover_blaster.cpp).
void AdvanceCodeChecksum(MoviePlayer* self)
{
    if (self->checksumRemaining > 0) {
        s32 remain = self->checksumRemaining - 4;
        const u8* table = g_movieCrcTable;
        u8* bytes = self->checksumCursor;
        u8* next = bytes + 4;
        u32 crc0 = self->checksum;
        u32 crc1, crc2, crc3;

        crc1 = Crc32AddByte(table, crc0, bytes[0]);
        self->checksum = crc1;
        crc2 = Crc32AddByte(table, crc1, bytes[1]);
        self->checksum = crc2;
        self->checksumRemaining = remain;
        crc3 = Crc32AddByte(table, crc2, bytes[2]);
        self->checksum = crc3;
        u32 entry = *(u32*)(table + (((crc3 ^ bytes[3]) & 0xFF) << 2));
        self->checksumCursor = next;
        u32 crc = entry ^ (crc3 >> 8);
        self->checksum = crc;
        if (remain == 0 && crc != 0) {
            g_movieChecksumFailed = 1;
        }
    }
}

// Plays one movie frame (PlayMovie): feeds the decoder while the decode thread still uploads the
// last picture (the IPU writes the next into the same buffer), decodes the next one and, for the
// movie's first picture only (the decoder's pictureIndex 0), builds the upload and draw packets:
// the upload packet refers to the picture buffer by address, so the thread's sending it again
// uploads each new picture. Then, while the thread is still busy, feeds the decoder and advances
// the code checksum; finally hands the picture to the thread and tops up the audio stream.
void StepMovieFrame(MoviePlayer* self)
{
    if (self->threadStep == MOVIE_THREAD_UPLOADING) {
        do {
            FeedMovieDecoder(self, 0);
        } while (self->threadStep == MOVIE_THREAD_UPLOADING);
    }
    if (DecodeMpegPicture(&self->decoder, self->picture, MOVIE_MAX_MACROBLOCKS) < 0) {
        return;
    }
    if (self->decoder.pictureIndex == 0) {
        UploadMovieFrame(self->uploadPacket, self->picture, self->decoder.pictureWidth, self->decoder.pictureHeight);
        DrawMovieFrame(self->drawPacket, self->decoder.pictureWidth, self->decoder.pictureHeight);
        SyncDataCache(0);
    }
    if (self->threadStep != MOVIE_THREAD_IDLE) {
        do {
            FeedMovieDecoder(self, 0);
            AdvanceCodeChecksum(self);
        } while (self->threadStep != MOVIE_THREAD_IDLE);
    }
    PostSemaphore(self->frameSemaphore);
    UpdateMovieStream(&self->stream);
}

// Ends a movie (PlayMovie): stops and resets the stream and the MPEG decoder, waits for the
// decode thread to go idle, resends the resident images and records the movie as watched (so
// it may be skipped from now on).
void FinishMovie(MoviePlayer* self)
{
    s32 bit;

    self->reader = NULL;
    ResetMovieStream(&self->stream);
    StopMovieStream(&self->stream);
    ResetMpegDecoder(&self->decoder);
    DeleteMpegDecoder(&self->decoder);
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
// count. PAL reports a PalMovieFeedResult instead: taken (or no data yet when not waiting), rings
// full (it took nothing and a ring lacks room for the data), or the end (the reader is at its end,
// or it took nothing though both rings have room).
#ifdef VERSION_EU
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait)
{
    s32 count = self->reader->readyLength - self->reader->usedLength;
    while (count == 0) {
        if (self->reader->remaining == 0) return PAL_MOVIE_FEED_END;
        PumpStreamReader(self->reader);
        count = self->reader->readyLength - self->reader->usedLength;
        if (count == 0 && !wait) return PAL_MOVIE_FEED_TAKEN;
    }
    SyncDataCache(0);
    StreamReaderWindow* window = self->reader;
    s32 taken = DemultiplexBuffer(&self->decoder, window->readyStart + window->usedLength, count);
    ConsumeStreamBytes(self->reader, taken);
    if (taken != 0) return PAL_MOVIE_FEED_TAKEN;
    if (self->videoRing.space >= count) {
        if (self->stream.dataRing.space >= count) return PAL_MOVIE_FEED_END;
    }
    return PAL_MOVIE_FEED_RINGS_FULL;
}
#else
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait)
{
    while (ReaderEmpty(self->reader)) {
        PumpStreamReader(self->reader);
        if (ReaderEmpty(self->reader) && !wait) return 0;
    }
    SyncDataCache(0);
    StreamReaderWindow* window = self->reader;
    s32 count = window->readyLength - window->usedLength;
    s32 taken = DemultiplexBuffer(&self->decoder, window->readyStart + window->usedLength, count);
    ConsumeStreamBytes(self->reader, taken);
    return taken;
}
#endif
