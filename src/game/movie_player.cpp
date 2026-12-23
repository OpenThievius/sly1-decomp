// SPDX-License-Identifier: CC0-1.0
// The explosive shots (explosive.h), then the movie player (movie_player.h): it queues the game's
// MPEG-2 movies and plays them from the disc, showing the pictures from a thread of its own and
// streaming their audio to the IOP.
#include "common.h"
#include "class_id.h"
#include "crc32.h"
#include "ee_registers.h"
#include "game_clock.h"
#include "gs_display.h"
#include "screen_fade.h"
#include "screen_owner.h"
#include "movie.h"
#include "vu0.h"
#include "explosive.h"
#include "pose_source.h"
#include "shapes.h"
#include "object_link.h"
#include "level_data_ids.h"
#include "stream_reader.h"
#include "disc_file_range.h"
#include "disc_file_key.h"
#include "pad_record.h"
#include "game_progress.h"
#include "world.h"
#include "movie_player.h"
#include "thread_params.h"
#include "packet_writer.h"
#include "list_walk.h"
#include "gs_registers.h"
#include "iop_dma_transfer.h"
#include "functions/material.h"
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
#include "functions/sprint_commentary.h"
#include "functions/explosive.h"
#include "functions/global_tables.h"
#include "functions/draw_requests.h"
#include "functions/memory_set.h"
#include "functions/movie_player.h"
#include "functions/switch.h"
#include "screen_to_gs.h"
#include "sound_volume_channel.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "shared_buffers.h"
#include "kernel_calls.h"
#include "link_symbols.h"
#ifdef VERSION_EU
#include "pal_text.h"
#endif
#include "disc_sync.h"
#include "libm.h"
#include "scalar_math.h"

// What the display thread is doing (MoviePlayer::threadStep).
enum MovieThreadStep {
    MOVIE_THREAD_IDLE = 0,      // waiting for the next picture
    MOVIE_THREAD_UPLOADING = 1, // sending the picture to GS memory; the picture buffer is busy
    MOVIE_THREAD_DRAWING = 2,   // drawing and showing the picture
};

#define MOVIE_DISPLAY_THREAD_STACK_SIZE 0x1000
#define MOVIE_DISPLAY_THREAD_PRIORITY 2

// The buttons that skip a movie watched before.
#define MOVIE_SKIP_BUTTONS (PAD_BUTTON_L2 | PAD_BUTTON_R2 | PAD_BUTTON_L1 | PAD_BUTTON_R1 \
                            | PAD_BUTTON_TRIANGLE | PAD_BUTTON_SELECT | PAD_BUTTON_START)
// The demultiplexer's stream kinds a movie has (g_streamIds, mpeg_demultiplexer.cpp): one video
// stream, 640x480 at 29.97 pictures a second, and one audio stream. PAL's story movies (all but
// MOVIE_TOKYO_POLICE_FILE, MOVIE_MAKING_OF, MOVIE_COMMERCIALS_AND_OUTTAKES and MOVIE_CREDITS) have
// five audio streams of a kind of their own instead, one per language.
#define MOVIE_STREAM_KIND_VIDEO 0
#define MOVIE_STREAM_KIND_AUDIO 2
#define MOVIE_STREAM_KIND_LANGUAGE_AUDIO 3

#ifdef VERSION_EU
// PAL's audio of this format (IopRingSink::format) is SPU2 ADPCM, which goes to the IOP a 1 KiB
// block of one channel at a time; its other audio goes as it is, as in US.
#define MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS 0x10
#define MOVIE_AUDIO_CHANNEL_BLOCK 0x400
#define MOVIE_AUDIO_CHANNEL_SLOTS 4     // each channel's blocks loop through four slots, 4 KiB
// MovieAudioStream::audioTrack before the first packet.
#define MOVIE_AUDIO_TRACK_UNKNOWN -1
// An SPU2 ADPCM frame, the byte of it that holds its loop flags, and the flags.
#define ADPCM_FRAME_SIZE 16
#define ADPCM_FRAME_FLAGS 1
#define ADPCM_LOOP_END 0x1
#define ADPCM_LOOP_REPEAT 0x2
#define ADPCM_LOOP_START 0x4
// What PAL's FeedMovieDecoder returns.
enum PalMovieFeedResult {
    PAL_MOVIE_FEED_TAKEN = 0,       // the decoder took data, or none has arrived yet and it does not wait
    PAL_MOVIE_FEED_RINGS_FULL = 1,  // it took none: a ring is short of room and must drain
    PAL_MOVIE_FEED_END = 2,         // all of the movie is read, or the decoder takes no more of it
};
#endif

// MovieAudioStream::state.
enum MovieAudioState {
    MOVIE_AUDIO_CLOSED = 0,
    MOVIE_AUDIO_READING_HEADER = 1,
    MOVIE_AUDIO_FILLING = 2,            // filling the IOP's ring before it starts playing
    MOVIE_AUDIO_PLAYING = 3,            // the IOP plays; the ring is topped up as it drains
};

// The IOP ring the movie's audio plays from, and the volumes of the voices and of everything
// meanwhile.
#define MOVIE_IOP_RING_SIZE 0x6000
#define MOVIE_IOP_RING_SPARE 0x400  // kept free between the IOP's read position and the write position
#define MOVIE_IOP_RING_BLOCK 0x400  // the sink writes whole blocks of this size
#define MOVIE_VOICE_VOLUME 0x400
#define MOVIE_MASTER_VOLUME 0x200   // half
#define IOP_ALL_VOICES 0xFFFFFFFF
#define MOVIE_HEADER_SIZE 40
// The sub-stream id before each packet of movie audio; its last byte is the audio track.
#define MOVIE_AUDIO_SUBSTREAM_ID_SIZE 4
// The IOP's ring position is an IOP address: its low 24 bits.
#define IOP_ADDRESS_MASK 0xFFFFFF
// PAL's 50 Hz display shows every third movie picture for one frame only (RunMovieDisplayThread).
#define MOVIE_PAL_CADENCE 3
#define UNCACHED_ADDRESS(address) ((s32)(address) | EE_UNCACHED)
#define MOVIE_MAX_MACROBLOCKS 0x4B0 // DecodeMpegPicture's limit: 40 x 30 macroblocks, the 640 x 480 of every movie
// What FlushMovieToIpu gathers in the video ring before draining it to the IPU, the most one
// IPU transfer takes, and the zeros that end the data.
#define MOVIE_IPU_CHUNK 0x1000
#define MOVIE_IPU_PADDING 0x40
#define MOVIE_IPU_ALIGN 32          // the zeros first fill the data up to a boundary of this many bytes

// GS primitive coordinates: 12.4 fixed point around the drawing offset (2048, 2048).
#define MOVIE_GS_COORD(pixel) ((GS_DRAW_CENTER + (pixel)) << 4)
// The decoded picture's place in GS memory and the texture it is drawn from (640 pixels wide).
#define MOVIE_PICTURE_GS_BLOCK 0x1E00
#define MOVIE_PICTURE_GS_WIDTH 10   // in 64-pixel units
#define MOVIE_TEXTURE_SIZE_LOG2 10  // the texture's width and height, 1024 (2^10), holding the picture
// The decoded picture's macroblocks: 16 by 16 pixels.
#define MOVIE_MACROBLOCK_SIZE 16
// The size of the image transfer of one 16x16 macroblock: 16 * 16 32-bit pixels in quadwords.
#define MOVIE_BLOCK_QWORDS 64
#define MOVIE_BLOCK_BYTES 1024

// AdvanceCodeChecksum's range: the executable's code, from just after its first words.
#define MOVIE_CHECKSUM_START (CODE_START_ADDRESS + 0x10)

u8 g_movieDisplayThreadStack[MOVIE_DISPLAY_THREAD_STACK_SIZE] __attribute__((aligned(16)));

// Finds where on the disc the movie a key names is, and returns whether the key names one.
static inline s32 LocateMovieFile(DiscFileRange* location, const DiscFileKey* key)
{
    ClearDiscFileRange(location);
    if (!key) {
        return 0;
    }
    u32 size = key->maskedSize ^ key->sizeMask;
    location->size = size;
    location->sector = key->maskedSector ^ key->sectorMask;
    return size != 0;
}

// Returns a movie's bit in the save data's sets of movies, 0 for a movie that is not one of the sixteen.
static inline s32 SavedMovieBit(u32 movie)
{
    if (movie >= MOVIE_COUNT) {
        return 0;
    }
    return MOVIE_BIT(movie);
}

// Returns whether the reader has used all the data it holds.
static inline bool ReaderEmpty(StreamReader* reader)
{
    return reader->readyLength == reader->usedLength;
}

// Returns whether every component of a vector is within 0.0001 of zero, too short to face along.
static inline s32 IsNearlyZeroVector(const Vec4& v)
{
    return fabsf(Vu0::ToFpuFloat(Vu0::Q(v))) < 0.0001f
        && fabsf(Vu0::ToFloatY(Vu0::Q(v))) < 0.0001f
        && fabsf(Vu0::ToFloatZ(Vu0::Q(v))) < 0.0001f;
}

ObjectLink g_explosiveShotLinks[] = { { OBJECT_LINK_OPTIONAL, EXPLOSIVE_SHOT_CLIP, offsetof(ExplosiveShot, animation) } };
f32 g_homingShotLookahead = 0.5f;
// Each movie's title (movie.h), shown by the hideout's movie selector; in PAL the titles' text ids.
#ifdef VERSION_EU
const char* g_movieTitles[MOVIE_COUNT] = {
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

// ExplosiveShot's init method: it faces the way it flies.
void InitExplosiveShot(ExplosiveShot* self)
{
    InitExplosive(self);
    self->facesVelocity = 1;
}

// Its load method: loads the explosive, resolves its links and keeps it active, however far the camera is.
void LoadExplosiveShot(ExplosiveShot* self, BufferedStream* stream)
{
    LoadExplosive(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_explosiveShotLinks), g_explosiveShotLinks);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
}

// Its unregister method: unregisters the collider and stops its animation.
void UnregisterExplosiveShot(ExplosiveShot* self)
{
    UnregisterCollider(self);
    if (self->animationPlayer) {
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
}

// Its move method: turns it to its velocity, then moves it as a collider, without its pose sources.
void MoveExplosiveShot(ExplosiveShot* self, s32 parentMoved, f32 dt)
{
    if (self->facesVelocity != 0) {
        BuildBasisFromX(&self->velocity, &self->rot);
    }
    PoseSource* savedPosition = self->positionSource;
    PoseSource* savedOrientation = self->rotationSource;
    self->positionSource = NULL;
    self->rotationSource = NULL;
    MoveCollider(self, dt, parentMoved);
    self->positionSource = savedPosition;
    self->rotationSource = savedOrientation;
}

// Its launch method: takes the object and the point on it to fly to, starts its animation and turns
// it to its velocity.
void LaunchExplosiveShot(ExplosiveShot* self, PlacedObject* anchor, Vec4* offset)
{
    self->anchorObject = anchor;
    self->anchorOffset = *offset;
    if (self->animation) {
        CreateAnimationPlayerForObject(self->animation, self, 0.0f, 1.0f, 0, &self->animationPlayer);
    }
    if (self->facesVelocity != 0 && !IsNearlyZeroVector(self->velocity)) {
        Mat3 facing;
        BuildBasisFromX(&self->velocity, &facing);
        self->descriptor()->setRotation(self, &facing);
    }
}

// Its draw method: draws it and its children where it is, moved and turned by its pose sources, unless it
// is hidden.
void ApplyExplosiveShotPoseSources(ExplosiveShot* self, Camera* camera, FadedTransform* parentTransform)
{
    Vec4 position;
    Vec4 positionVector;
    Vec4 rotationVector;
    Mat3 rotation;
    Mat4A sourceTransform;
    FadedTransform objectTransform;

    if ((self->flags & PLACED_FLAG_HIDDEN) == 0) {
        if (!self->positionSource && !self->rotationSource) {
            DrawPlacedObjectTree(self, camera, parentTransform);
        } else {
            if (self->positionSource) {
                self->positionSource->vt->getPosition(self->positionSource, 0.0f, &position, &positionVector);
            } else {
                position = g_zeroVector;
            }
            if (self->rotationSource) {
                self->rotationSource->vt->getRotation(self->rotationSource, 0.0f, &rotation,
                                                           &rotationVector);
            } else {
                rotation = g_identityMatrix;
            }
            BuildPlacedObjectTransform(self, parentTransform, &objectTransform);
            BuildMatrixFromRotationAndTranslation(&position, &rotation, &sourceTransform);
            Mat4A combined = MultiplyMatrices(objectTransform.matrix, sourceTransform);
            objectTransform.matrix = combined;
            DrawPlacedObjectTree(self, camera, &objectTransform);
        }
    }
}

// Its contact-ignore method: returns whether the shot passes through an object: its launcher, one of its
// ignored ids or kinds, or whatever any collider ignores.
s32 TestExplosiveShotIgnoresContact(ExplosiveShot* self, void* other)
{
    if (other == self->launcher) {
        return 1;
    }
    for (s32 i = 0; i < self->ignoredIdCount; i++) {
        if (MatchesObjectId((BaseObject*)other, self->ignoredIds[i]) != 0) {
            return 1;
        }
    }
    for (s32 j = 0; j < self->ignoredKindCount; j++) {
        if (IsObjectOfKind((BaseObject*)other, self->ignoredKinds[j])) {
            return 1;
        }
    }
    return TestCollidersIgnoreContact(self, (Collider*)other);
}

// Has the shot pass through the objects of an id (SHOT_IGNORED_ID_CAPACITY ids at most).
void AddShotIgnoredId(ExplosiveShot* self, s32 id)
{
    u32 count = self->ignoredIdCount;
    if (count < SHOT_IGNORED_ID_CAPACITY) {
        self->ignoredIds[count] = id;
        self->ignoredIdCount = count + 1;
    }
}

// Has the shot pass through the objects of a kind (SHOT_IGNORED_KIND_CAPACITY kinds at most).
void AddShotIgnoredKind(ExplosiveShot* self, s32 kind)
{
    s32 count = self->ignoredKindCount;
    if ((u32)count < SHOT_IGNORED_KIND_CAPACITY) {
        self->ignoredKinds[count] = kind;
        self->ignoredKindCount = count + 1;
    }
}

// The straight shot's init method: an explosive shot without gravity.
void InitStraightShot(ExplosiveShot* self)
{
    InitExplosiveShot(self);
    self->gravity = g_zeroVector;
}

// The straight shot's launch method: launches it and has it keep its direction at glideSpeed (along X
// when it has none).
void LaunchStraightShot(SteeredShot* self, PlacedObject* anchor, Vec4* offset)
{
    LaunchExplosiveShot(self, anchor, offset);
    u128 speed = Vu0::LoadScalar(self->glideSpeed);
    Vu0::Q(self->goalVelocity) = Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)), speed);
}

// The straight shot's step method: steps the collider, then pulls it back to the velocity it keeps
// with an acceleration of maxAcceleration at most.
void StepStraightShot(SteeredShot* self, f32 dt)
{
    Vec4 accel;
    Vec4 dtVector;
    StepCollider(self, dt);
    Vu0::Q(dtVector) = Vu0::FromFloat(dt);
    Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->goalVelocity), Vu0::Q(self->velocity)), Vu0::Q(dtVector));
    ClampVectorLength(&accel, &accel, self->maxAcceleration);
    AddColliderForce(self, &accel);
}

// The homing shot's launch method: launches it and sets when it reaches its target: flightTime seconds
// from now when that is positive, otherwise as soon as an acceleration of maxAcceleration allows, four
// seconds at most.
void LaunchHomingShot(SteeredShot* self, PlacedObject* anchor, Vec4* offset)
{
    Mat3 rot;
    Vec4 halfBack;
    Vec4 reach;
    Vec4 pos;
    ColliderSpan hit;
    LaunchExplosiveShot(self, anchor, offset);
    f32 flightTime = self->flightTime;
    if (flightTime > 0.0f) {
        self->arrivalTime = g_gameTime + flightTime;
    } else {
        // Where the anchor point will be a moment from now.
        ComputeObjectFrameAhead(self->anchorObject, NULL, g_homingShotLookahead, &pos, &rot, NULL, NULL);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        // One over the trip's time: how far along from minus half the velocity toward 1.5 times the
        // gap an acceleration of maxAcceleration reaches, a quarter at least.
        Vu0::Q(halfBack) = Vu0::MulX(Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        ClampVectorLength(&halfBack, &halfBack, self->maxAcceleration * 0.75f);
        Vu0::Q(reach) = Vu0::MulAddX(Vu0::Q(halfBack), Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f));
        FindSegmentSphereSpan(&g_zeroVector, &halfBack, &reach, self->maxAcceleration, 1, &hit);
        f32 exitTime = hit.time[1];
        f32 rate = 0.25f;
        rate = MaxF(rate, exitTime);
        self->arrivalTime = g_gameTime + 1.0f / rate;
    }
}

// The homing shot's move method: until its arrival time it follows a Hermite curve to where its target
// will be a moment ahead, afterwards it coasts. It faces its velocity and banks into its turns.
// Then moves its children, and recomputes its frame unless its parent moved (parentMoved) and will do it.
void MoveHomingShot(SteeredShot* self, s32 parentMoved, f32 dt)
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
        ComputeObjectFrameAhead(self->anchorObject, NULL, MinF(g_homingShotLookahead, remain), &pos, &rot,
                                 NULL, NULL);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        if (IsNearlyZeroVector(self->goalVelocity)) {
            Vu0::Q(vel) = Vu0::MulXSum(Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f / remain),
                                       Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        } else {
            vel = self->goalVelocity;
        }
        Vec4 outPos;
        Vec4 outVel;
        EvaluateHermiteVectorSegment(remain, dt, 1.0f, &self->pos, &self->velocity, &pos, &vel, &outPos,
                                     &outVel, &accel);
        self->pos = outPos;
        self->velocity = outVel;
    } else {
        accel = g_zeroVector;
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
    }
    // Face the velocity, banked by the sideways part of the acceleration against gravity.
    if (self->facesVelocity != 0 && !IsNearlyZeroVector(self->velocity)) {
        Vec4 dir;
        Vec4 upHint;
        Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)));
        SplitVectorAlongAxis(&accel, &self->rot.r[0], NULL, &upHint);
        u128 upFromGravity = Vu0::Scalar(-1.0f);
        u128 sideways = Vu0::Q(upHint);
        u128 gravity = Vu0::Q(g_currentWorld->gravity);
        u128 bank = Vu0::LoadScalar(self->bankScale);
        Vu0::Q(upHint) = Vu0::MulXSum(gravity, upFromGravity, sideways, bank);
        BuildBasisFromXAndZHint(&self->velocity, &upHint, &self->rot);
    }
    ListWalk walk(&self->children);
    for (PlacedObject* child = (PlacedObject*)walk.First(); child; child = (PlacedObject*)walk.Next()) {
        if (child->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            child->descriptor()->move(child, dt, 1);
        }
    }
    if (parentMoved == 0 && self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
}

// Returns the movie (Movie) a key names, or MOVIE_NONE.
s32 FindMovieIndex(const DiscFileKey* key)
{
    const DiscFileKey* movieKey = g_movieKeys;
    for (s32 i = 0; i < MOVIE_COUNT; i++, movieKey++) {
        if (IsSameDiscFile(movieKey, key)) {
            return i;
        }
    }
    return MOVIE_NONE;
}

// Returns the title of a movie (Movie). In PAL anything else has the empty text for a title.
#ifdef VERSION_EU
u16* GetMovieTitle(s32 index)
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
    QueueMovie(&g_moviePlayer, &g_movieKeys[movie]);
}

// Queues two movies to play one after the other, and unlocks both for the hideout's movie selector.
void QueueMovieWithSuccessor(s32 movie, u32 nextMovie)
{
    QueueMovieByIndex(movie);
    g_moviePlayer.queuedNext = &g_movieKeys[nextMovie];
    g_saveData->unlockedMovies |= SavedMovieBit(nextMovie);
}

// The display thread: waits for each picture StepMovieFrame decodes, uploads it to the GS and shows
// it for two frames, so that the 59.94 Hz display shows the movies' 29.97 pictures a second. PAL's
// 50 Hz display shows every third picture for one frame only: three pictures in 2 + 2 + 1 frames, 30
// a second.
void RunMovieDisplayThread(void)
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
        if (pictures % MOVIE_PAL_CADENCE != 0) {
            SendGsPacketAndWait(g_gifChannel, player->drawPacket);
            FlipDisplayFrame();
        }
#else
        SendGsPacketAndWait(g_gifChannel, player->drawPacket);
        FlipDisplayFrame();
#endif
    }
}

// Starts the movies' display thread and creates the semaphore it waits on (at start-up).
void CreateMovieDisplayThread(void)
{
    ThreadParams params;

    g_moviePlayer.frameSemaphore = CreateLockSemaphore(0, 1);
    g_moviePlayer.reader = NULL;
    FillMemory(&params, 0, sizeof(params));
    params.entry = RunMovieDisplayThread;
    params.stack = g_movieDisplayThreadStack;
    params.gp = g_globalPointer;
    params.stackSize = MOVIE_DISPLAY_THREAD_STACK_SIZE;
    params.priority = MOVIE_DISPLAY_THREAD_PRIORITY;
    g_threadIds.movieDisplay = MakeThread(&params);
    RunThread(g_threadIds.movieDisplay, NULL);
}

#ifdef VERSION_EU
// Takes the audio's format and parameters from its header, opens the IOP's ring for that format and
// resets the sink. Returns whether the ring opened.
s32 InitIopRingSinkFromHeader(IopRingSink* self, PalMovieAudioHeader* header)
{
    s32 format = header->format;
    self->format = format;
    self->sampleRate = header->sampleRate;
    s32 channels = header->channels;
    self->channels = channels;
    self->interleave = header->interleave;
    if (format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        self->capacity = channels * MOVIE_AUDIO_CHANNEL_SLOTS * MOVIE_AUDIO_CHANNEL_BLOCK;
        self->iopBase = OpenIopRing(MOVIE_AUDIO_CHANNEL_BLOCK, MOVIE_AUDIO_CHANNEL_SLOTS * MOVIE_AUDIO_CHANNEL_BLOCK,
                                    MOVIE_IOP_RING_BLOCK, 0, 2, 3);
    } else {
        self->capacity = MOVIE_IOP_RING_SIZE;
        self->iopBase = OpenIopRing(MOVIE_IOP_RING_SIZE, 0, MOVIE_IOP_RING_BLOCK, 0, 2, 2);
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

// Empties the sink: all of its capacity free and its positions at 0.
void ResetIopRingSink(IopRingSink* self)
{
    self->freeBytes = self->capacity;
    self->usedBytes = 0;
    self->readPosition = 0;
    self->writePosition = 0;
    self->totalWritten = 0;
}

#ifdef VERSION_EU
// Rearranges size bytes of channel block audio in place, a block per channel at a time, from the
// channels' interleaved runs to one block of each channel.
void SplitMovieAudioChannels(IopRingSink* self, s32 size, u8* data)
{
    if (self->format != MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        return;
    }
    if (self->channels == 1) {
        return;
    }
    PushBackMemoryMark();
    s32 chunk = self->channels * MOVIE_AUDIO_CHANNEL_BLOCK;
    u8* cursor = data;
    u8* scratch = (u8*)AllocateBackMemory(chunk);
    s32 left = size;
    // Each chunk: deal its runs to the channels in turn, then copy it back.
    while (left != 0) {
        s32 channel = 0;
        s32 row = 0;
        s32 offset = 0;
        for (; offset < chunk; offset += self->interleave) {
            CopyMemory(scratch + (channel * MOVIE_AUDIO_CHANNEL_BLOCK + row * self->interleave), cursor + offset,
                       (u32)self->interleave);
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

// Writes up to count bytes of the movie's audio, whole kilobytes, into the IOP's ring, wrapping at its
// end; with count 0 or less, a single run of all that fits. Returns how many bytes it wrote. PAL
// splits the channels of its channel block audio and writes a block at a time, setting the loop
// flags by the block's slot among its channel's four.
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
        left &= -(channels * MOVIE_AUDIO_CHANNEL_BLOCK);
        SplitMovieAudioChannels(this, left, data);
    } else {
        left &= -MOVIE_IOP_RING_BLOCK;
    }
    // Write block by block, wrapping at the ring's end; channel blocks go a block at a time, and
    // each channel's four slots make a loop: the first block's first two frames and the last
    // block's last frame get loop flags.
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
            s32 slot = totalWritten / MOVIE_AUDIO_CHANNEL_BLOCK / channels % MOVIE_AUDIO_CHANNEL_SLOTS;
            chunk = MOVIE_AUDIO_CHANNEL_BLOCK;
            if (slot == 0) {
                block[ADPCM_FRAME_FLAGS] = ADPCM_LOOP_START | ADPCM_LOOP_REPEAT;
                block[ADPCM_FRAME_SIZE + ADPCM_FRAME_FLAGS] = ADPCM_LOOP_REPEAT;
            } else if (slot == MOVIE_AUDIO_CHANNEL_SLOTS - 1) {
                block[MOVIE_AUDIO_CHANNEL_BLOCK - ADPCM_FRAME_SIZE + ADPCM_FRAME_FLAGS] =
                    ADPCM_LOOP_END | ADPCM_LOOP_REPEAT;
            }
        }
        s32 written = WriteIopRingBlockByFormat(this, chunk, block);
        if (written == 0) {
            break;
        }
        total += written;
        left -= written;
        writePosition += written;
        writePosition %= capacity;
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
        writePosition %= capacity;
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
// Copies a block into the IOP's ring and waits for the transfer to finish. Channel blocks all land
// at the ring's base, and the IOP is told where they go: a slot of the channel's four.
s32 WriteIopRingBlockByFormat(IopRingSink* self, s32 size, u8* data)
{
    IopDmaTransfer span;
    s32 position = 0;

    if (self->format != MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        position = self->writePosition;
    }
    span.src = (s32)data;
    span.dst = self->iopBase + position;
    span.size = size;
    span.mode = 0;
    SyncCache(CACHE_WRITE_BACK_DATA);
    s32 transfer = StartIopDma(&span, 1);
    while (GetIopDmaStatus(transfer) >= 0) {
    }
    if (self->format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        s32 blocks = self->totalWritten / MOVIE_AUDIO_CHANNEL_BLOCK;
        s32 round = blocks / self->channels;
        s32 channel = blocks % self->channels;
        s32 slot = round % MOVIE_AUDIO_CHANNEL_SLOTS;
        SendIopRingBlockSlot(size, slot * MOVIE_AUDIO_CHANNEL_BLOCK
                                       + channel * (MOVIE_AUDIO_CHANNEL_SLOTS * MOVIE_AUDIO_CHANNEL_BLOCK));
    }
    return size;
}

// Recomputes the sink's free and used bytes and read position from where the IOP plays, keeping
// MOVIE_IOP_RING_SPARE bytes spare unless the audio is in channel blocks.
void UpdateIopRingSinkByFormat(IopRingSink* self)
{
    if (self->format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
        s32 readBytes = GetIopRingChannelPosition() * self->channels;
        if (readBytes >= 0 && self->capacity >= readBytes) {
            s32 readPosition = readBytes % self->capacity;
            self->readPosition = readPosition;
            if (readPosition == self->writePosition) {
                self->freeBytes = self->capacity;
            } else {
                self->freeBytes = readPosition - self->writePosition + self->capacity;
                self->freeBytes %= self->capacity;
            }
        }
        self->usedBytes = self->capacity - self->freeBytes;
    } else {
        s32 iopPosition = GetIopRingPosition() & IOP_ADDRESS_MASK;
        s32 base = self->iopBase;
        s32 writePosition = self->writePosition;
        s32 capacity = self->capacity;
        s32 freeBytes = iopPosition - base - writePosition - MOVIE_IOP_RING_SPARE;
        self->freeBytes = freeBytes + capacity;
        self->freeBytes %= capacity;
        self->usedBytes = capacity - self->freeBytes;
        self->readPosition = writePosition - self->usedBytes + capacity;
        self->readPosition %= capacity;
    }
}
#else
// Copies a block into the IOP's ring at the write position and waits for the transfer to finish.
s32 WriteIopRingBlock(IopRingSink* sink, s32 size, u8* data)
{
    IopDmaTransfer span;
    span.src = (s32)data;
    span.dst = sink->iopBase + sink->writePosition;
    span.size = size;
    span.mode = 0;
    SyncCache(CACHE_WRITE_BACK_DATA);
    s32 transfer = StartIopDma(&span, 1);
    while (GetIopDmaStatus(transfer) >= 0) {
    }
    return size;
}

// Recomputes the sink's free and used bytes and read position from where the IOP plays, keeping
// MOVIE_IOP_RING_SPARE bytes spare.
void UpdateIopRingSink(IopRingSink* self)
{
    s32 iopPosition = GetIopRingPosition();
    s32 freeBytes = (iopPosition & IOP_ADDRESS_MASK) - self->iopBase;
    freeBytes -= self->writePosition;
    freeBytes -= MOVIE_IOP_RING_SPARE;
    freeBytes += self->capacity;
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

// Returns 0: the bytes are copied to the IOP's memory, so the caller's are free at once.
s32 IopRingSink::ReadsInPlace()
{
    return 0;
}

// Starts the IPU's input DMA on up to MOVIE_IPU_CHUNK bytes of video, whole quadwords, with the DMA
// channels held while it is set up. Returns the bytes sent.
s32 IpuDmaSink::Put(s32 size, u8* data)
{
    s32 bytes = size & 0xFFFFFFF0;
    if (bytes > MOVIE_IPU_CHUNK) {
        bytes = MOVIE_IPU_CHUNK;
    }
    u32 savedEnable = EE_REGISTER(DMA_ENABLEW);
    EE_REGISTER(DMA_ENABLEW) = DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_TO_IPU_QWC) = (u32)bytes >> 4;
    u32 physical = (u32)data & EE_PHYSICAL_MASK;
    EE_REGISTER(DMA_TO_IPU_MADR) = physical;
    EE_REGISTER(DMA_TO_IPU_CHCR) = DMA_CHCR_STR | DMA_CHCR_FROM_MEMORY;
    EE_REGISTER(DMA_ENABLEW) = savedEnable;
    return bytes;
}

// Returns 1: the IPU's DMA reads the video from the ring's memory.
s32 IpuDmaSink::ReadsInPlace()
{
    return 1;
}

// Opens the movie's audio: silences the game's sounds, waits for the IOP and the disc to settle, sets
// the volumes and opens the IOP's ring; the audio stays closed when it cannot be opened. PAL opens
// the ring once the header is in (InitIopRingSinkFromHeader).
s32 StartMovieAudio(MovieAudioStream* self)
{
    SuspendIopVoices(IOP_ALL_VOICES);
    PushIopChannel2Setting(g_currentWorld, 0, 0);
    StopAllIopSounds();
    while (PollIopCommands() != 0) {
    }
    WaitForIopSoundStop(1);
    SyncDiscRead(DISC_SYNC_WAIT);
    self->savedVoiceVolume = GetIopVolumeChannel(VOLUME_CHANNEL_VOICE);
    self->savedMasterVolume = GetIopVolumeChannel(IOP_VOLUME_CHANNEL_MASTER);
    SetIopVolumeChannel(VOLUME_CHANNEL_VOICE, MOVIE_VOICE_VOLUME);
    SetIopVolumeChannel(IOP_VOLUME_CHANNEL_MASTER, MOVIE_MASTER_VOLUME);
#ifdef VERSION_EU
    self->state = MOVIE_AUDIO_READING_HEADER;
    self->audioTrack = MOVIE_AUDIO_TRACK_UNKNOWN;
    InitRingBuffer(&self->headerRing, MOVIE_HEADER_SIZE, self->header);
    InitRingBuffer(&self->dataRing, MOVIE_DATA_RING_SIZE, g_sharedBuffers.movie.dataRing);
#else
    s32 ringBase = OpenIopRing(MOVIE_IOP_RING_SIZE, MOVIE_IOP_RING_BLOCK, 0, 2, 2);
    if (ringBase < 0) {
        self->state = MOVIE_AUDIO_CLOSED;
    } else {
        self->state = MOVIE_AUDIO_READING_HEADER;
        InitRingBuffer(&self->headerRing, MOVIE_HEADER_SIZE, self->header);
        InitRingBuffer(&self->dataRing, MOVIE_DATA_RING_SIZE, g_sharedBuffers.movie.dataRing);
        InitIopRingSink(&self->sink, MOVIE_IOP_RING_SIZE, ringBase);
    }
#endif
}

// Empties the movie's audio, to read its header again.
void ResetMovieAudio(MovieAudioStream* self)
{
    if (self->state != MOVIE_AUDIO_CLOSED) {
        ResetIopRing();
        self->state = MOVIE_AUDIO_READING_HEADER;
#ifdef VERSION_EU
        self->audioTrack = MOVIE_AUDIO_TRACK_UNKNOWN;
#endif
        ResetRingBuffer(&self->headerRing);
        ResetRingBuffer(&self->dataRing);
        ResetIopRingSink(&self->sink);
    }
}

// Closes the movie's audio: stops the IOP playing it, restores the volumes and resumes the game's
// sounds.
void StopMovieAudio(MovieAudioStream* self)
{
    self->state = MOVIE_AUDIO_CLOSED;
    StopIopMovieStream();
    SetIopVolumeChannel(VOLUME_CHANNEL_VOICE, self->savedVoiceVolume);
    SetIopVolumeChannel(IOP_VOLUME_CHANNEL_MASTER, self->savedMasterVolume);
    PopIopChannel2Setting(g_currentWorld);
    ResumeIopVoices(IOP_ALL_VOICES);
}

// Takes one packet of movie audio, first the header, then the data. Returns 0 when there is no room for it
// yet, otherwise 1. PAL takes only the packets of one track and, when the header is in, opens the IOP's
// ring for its format.
#ifdef VERSION_EU
s32 FeedMovieAudio(MovieAudioStream* self, s32 size, u8* data)
{
    s32 taken;
    s32 track;

    if (self->state == MOVIE_AUDIO_CLOSED) {
        return 0;
    }
    // Keep only the packets of one audio track, the sub-stream id's last byte: the first packet
    // seen of track 0 (a movie's only audio) or of the language being played
    // (g_languageIndex + 1, the five language tracks) chooses it; the others are taken and dropped.
    track = data[MOVIE_AUDIO_SUBSTREAM_ID_SIZE - 1];
    if (self->audioTrack == MOVIE_AUDIO_TRACK_UNKNOWN && (track == 0 || track == g_languageIndex + 1)) {
        self->audioTrack = track;
    }
    if (self->audioTrack != track) {
        return 1;
    }
    // The header first, then the sink is opened from it; the rest goes to the data ring.
    size -= MOVIE_AUDIO_SUBSTREAM_ID_SIZE;
    data += MOVIE_AUDIO_SUBSTREAM_ID_SIZE;
    if (self->state == MOVIE_AUDIO_READING_HEADER) {
        taken = FillRingBufferFromMemory(&self->headerRing, size, data);
        size -= taken;
        data += taken;
        if (self->headerRing.space > 0) {
            return 1;
        }
        if (InitIopRingSinkFromHeader(&self->sink, &self->audioHeader) != 0) {
            self->state = MOVIE_AUDIO_FILLING;
        } else {
            self->state = MOVIE_AUDIO_CLOSED;
        }
    }
    if (self->dataRing.space >= size) {
        FillRingBufferFromMemory(&self->dataRing, size, data);
        return 1;
    }
    return 0;
}
#else
s32 FeedMovieAudio(MovieAudioStream* self, s32 size, u8* data)
{
    s32 taken;

    if (self->state == MOVIE_AUDIO_CLOSED) {
        return 0;
    }
    size -= MOVIE_AUDIO_SUBSTREAM_ID_SIZE;
    data += MOVIE_AUDIO_SUBSTREAM_ID_SIZE;
    switch (self->state) {
    case MOVIE_AUDIO_READING_HEADER:
        taken = FillRingBufferFromMemory(&self->headerRing, size, data);
        size -= taken;
        data += taken;
        if (self->headerRing.space > 0) {
            break;
        }
        self->state = MOVIE_AUDIO_FILLING;
        // fall through
    default:
        if (self->dataRing.space < size) {
            return 0;
        }
        FillRingBufferFromMemory(&self->dataRing, size, data);
        break;
    }
    return 1;
}
#endif

// Moves the movie's audio on to the IOP: fills its ring, starts it playing once the ring is full, and
// then keeps the ring topped up as it plays.
void UpdateMovieAudio(MovieAudioStream* self)
{
    switch (self->state) {
    case MOVIE_AUDIO_FILLING:
        DrainRingBuffer(&self->dataRing, self->sink.freeBytes, &self->sink);
        if (self->sink.freeBytes != 0) {
            break;
        }
#ifdef VERSION_EU
        if (self->sink.format == MOVIE_AUDIO_FORMAT_CHANNEL_BLOCKS) {
            StartIopMovieStream(self->sink.iopBase, MOVIE_AUDIO_CHANNEL_SLOTS * MOVIE_AUDIO_CHANNEL_BLOCK, 0,
                                self->sink.sampleRate, self->sink.channels);
        } else {
            StartIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
        }
#else
        StartIopMovieStream(self->sink.iopBase, self->sink.capacity, self->sink.iopBase, 0, 0);
#endif
        self->state = MOVIE_AUDIO_PLAYING;
        break;
    case MOVIE_AUDIO_PLAYING: {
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

// The video stream's handler: puts a packet's payload into the video ring if it has room. Returns 1 when
// it did, otherwise 0, which stops the demultiplexer until the IPU drains the ring.
s32 AcceptMovieVideo(MpegHandle* decoder, MpegStreamPacket* packet, void* arg)
{
    MoviePlayer* player = (MoviePlayer*)arg;
    if ((u32)player->videoRing.space >= (u32)packet->payloadSize) {
        FillRingBufferFromMemory(&player->videoRing, packet->payloadSize, packet->payload);
        return 1;
    }
    return 0;
}

// The audio streams' handler: hands a packet's payload to the movie's audio, whose 0 stops the
// demultiplexer the same way.
s32 AcceptMovieAudio(MpegHandle* decoder, MpegStreamPacket* packet, void* arg)
{
    MoviePlayer* player = (MoviePlayer*)arg;
    return FeedMovieAudio(&player->audio, packet->payloadSize, packet->payload);
}

// The decoder's callback while it waits on the IPU (MPEG_MESSAGE_STALL): reads on until the video
// ring holds MOVIE_IPU_CHUNK bytes, ending the data with zeros (up to a 32-byte boundary, and 32
// more) when the movie runs out, then releases what the IPU has read and starts its input on the
// next contiguous run of the ring.
s32 FlushMovieToIpu(MpegHandle* decoder, MpegMessage* message, void* arg)
{
    MoviePlayer* self = (MoviePlayer*)arg;
#ifdef VERSION_EU
    while (self->videoRing.filled < MOVIE_IPU_CHUNK) {
        s32 result = FeedMovieDecoder(self, 1);
        if (result == PAL_MOVIE_FEED_END) {
            u8 zero[MOVIE_IPU_PADDING];
            FillMemory(zero, 0, MOVIE_IPU_PADDING);
            FillRingBufferFromMemory(&self->videoRing,
                                     MOVIE_IPU_PADDING - (self->videoRing.filled % MOVIE_IPU_ALIGN), zero);
            break;
        }
        if (result == PAL_MOVIE_FEED_RINGS_FULL) {
            UpdateMovieAudio(&self->audio);
        }
    }
#else
    while (self->videoRing.filled < MOVIE_IPU_CHUNK) {
        if (FeedMovieDecoder(self, 1) == 0) {
            u8 zero[MOVIE_IPU_PADDING];
            FillMemory(zero, 0, MOVIE_IPU_PADDING);
            FillRingBufferFromMemory(&self->videoRing,
                                     MOVIE_IPU_PADDING - (self->videoRing.filled % MOVIE_IPU_ALIGN), zero);
            break;
        }
    }
#endif
    IpuDmaSink dma;
    ReleaseRingBufferBytes(&self->videoRing, 0);
    DrainRingBuffer(&self->videoRing, 0, &dma);
    return 1;
}

// The decoder's callback while the IPU converts a picture's colors (MPEG_MESSAGE_COLOR_CONVERSION):
// reads on meanwhile, without waiting for data. PAL also tops up the audio.
s32 FeedMovieDecoderWithoutWaiting(MpegHandle* decoder, MpegMessage* message, void* arg)
{
    MoviePlayer* player = (MoviePlayer*)arg;
    FeedMovieDecoder(player, 0);
#ifdef VERSION_EU
    UpdateMovieAudio(&player->audio);
#endif
    return 1;
}

// The decoder's callback for errors (MPEG_MESSAGE_ERROR): ignores them, where the library would print
// them.
s32 IgnoreMovieDecoderError(MpegHandle*, MpegMessage*, void*)
{
    return 1;
}

// Builds the packet that copies a decoded picture of width by height pixels from main memory
// (picture, one 16x16 macroblock after another, column by column) into the GS memory of the
// movie's texture, a macroblock per image transfer, then waits for the uploads to finish.
void BuildMovieUploadPacket(void* packetMemory, u8* picture, s32 width, s32 height)
{
    s32 columns = width / MOVIE_MACROBLOCK_SIZE;
    s32 rows = height / MOVIE_MACROBLOCK_SIZE;
    s32 row;
    GifWriter packet;

    // The transfers' destination buffer and size.
    UsePacketBufferMemory(&packet, MOVIE_UPLOAD_PACKET_SIZE, packetMemory);
    BeginDmaTag(&packet);
    BeginGifTag(&packet, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_BITBLTBUF,
                        GS_BITBLTBUF_DEST(MOVIE_PICTURE_GS_BLOCK, MOVIE_PICTURE_GS_WIDTH, GS_PSMCT32));
    AddGifRegisterWrite(&packet, GS_TRXREG, GS_TRXREG(MOVIE_MACROBLOCK_SIZE, MOVIE_MACROBLOCK_SIZE));
    // One image transfer per macroblock, its pixels referenced where the decoder put them.
    for (s32 column = 0; column < columns; column++) {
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
void BuildMovieDrawPacket(void* packetMemory, s32 width, s32 height)
{
    GifWriter packet;
    UsePacketBufferMemory(&packet, MOVIE_DRAW_PACKET_SIZE, packetMemory);
    BeginDmaTag(&packet);
    // The texture and how it is drawn: clamped, filtered, blended, with no depth test.
    BeginGifTag(&packet, GS_PRIM_SPRITE, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_TEX0_1,
                        GS_TEX0(MOVIE_PICTURE_GS_BLOCK, MOVIE_PICTURE_GS_WIDTH, GS_PSMCT32,
                                MOVIE_TEXTURE_SIZE_LOG2, MOVIE_TEXTURE_SIZE_LOG2, 0, GS_TFX_DECAL));
    AddGifRegisterWrite(&packet, GS_TEX1_1, GS_TEX1_LCM_FIXED | GS_TEX1_FILTER(GS_FILTER_LINEAR, GS_FILTER_LINEAR));
    AddGifRegisterWrite(&packet, GS_CLAMP_1, GS_CLAMP(GS_WRAP_CLAMP, GS_WRAP_CLAMP));
    AddGifRegisterWrite(&packet, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(&packet, GS_TEST_1,
                        GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    // The sprite, then a FINISH.
    BeginGifTag(&packet, GS_PRIM_SPRITE | GS_PRIM_TEXTURED | GS_PRIM_UV, 5,
                GIF_REGS5(GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_UV, GIF_REG_XYZF2, GIF_REG_AD));
    AddGifUvEntry(&packet, HALF_TEXEL_GS_UNITS, HALF_TEXEL_GS_UNITS);
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(-GS_FIELD_WIDTH / 2), MOVIE_GS_COORD(-GS_FIELD_HEIGHT / 2), 0, 0);
    AddGifUvEntry(&packet, (width << 4) | HALF_TEXEL_GS_UNITS, (height << 4) | HALF_TEXEL_GS_UNITS);
    AddGifXyzfEntry(&packet, MOVIE_GS_COORD(GS_FIELD_WIDTH / 2), MOVIE_GS_COORD(GS_FIELD_HEIGHT / 2), 0, 0);
    AddGifRegisterWrite(&packet, GS_FINISH, 0);
    EndGifPacket(&packet);
    AddDmaEndTag(&packet);
    DetachPacketBuffer(&packet, NULL, NULL);
}

// Queues a movie to play unless one is queued already, and unlocks it for the hideout's movie
// selector.
void QueueMovie(MoviePlayer* self, const DiscFileKey* key)
{
    if (self->queued) {
        return;
    }
    self->queued = key;
    g_saveData->unlockedMovies |= SavedMovieBit(FindMovieIndex(key));
}

// Plays the queued movie and then the one queued after it.
void PlayQueuedMovies(MoviePlayer* self)
{
    const DiscFileKey* pending = self->queuedNext;
    const DiscFileKey* first = self->queued;
    self->queued = NULL;
    self->queuedNext = NULL;
    PlayMovie(self, first);
    if (pending) {
        PlayMovie(self, pending);
    }
}

// Plays one movie to its end, or until it is skipped or the disc is taken out. Only a movie watched
// before may be skipped. The game's time stands still meanwhile. A movie that cannot be opened plays the
// menus' refusing sound instead.
void PlayMovie(MoviePlayer* self, const DiscFileKey* key)
{
    SetScreenOwner(SCREEN_OWNER_MOVIE);
    self->movieIndex = FindMovieIndex(key);
    StreamReader reader(g_sharedBuffers.movie.streamBuffer);
    DiscFileRange location;
    if (LocateMovieFile(&location, key) && OpenSectorStreamRange(&reader, &location)) {
        InitMoviePlayback(self, &reader);
        while (!IsMpegStreamEnded(&self->decoder)) {
            AdvanceGameClockElapsed(&g_gameClock);
            UpdatePadConnection(&g_padRecord);
            s32 maySkip = 0;
            if (IsSameDiscFile(key, &g_logoMovieKey)) {
                maySkip = g_logoMovieWatched != 0;
            }
            if (g_saveData->watchedMovies & SavedMovieBit(self->movieIndex)) {
                maySkip = 1;
            }
            if (maySkip) {
#ifdef VERSION_EU
                s32 skipped = 0;
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) {
                    skipped = 1;
                } else if (g_padRecord.pressed & MOVIE_SKIP_BUTTONS) {
                    ClearPadPressedBits(&g_padRecord, MOVIE_SKIP_BUTTONS);
                    skipped = 1;
                }
                if (skipped) {
                    break;
                }
#else
                if (StartFadeSkip(&g_screenFade, &g_padRecord, SCREEN_FADE_MODE_LOADING)) {
                    break;
                }
                if (g_padRecord.pressed & MOVIE_SKIP_BUTTONS) {
                    ClearPadPressedBits(&g_padRecord, MOVIE_SKIP_BUTTONS);
                    break;
                }
#endif
            }
            StepDiscSectorCheck();
            if (g_discSectorCheckState != DISC_CHECK_STATE_WAIT_CHANGE) {
                break;
            }
            StepMovieFrame(self);
        }
        if (IsSameDiscFile(key, &g_logoMovieKey)) {
            g_logoMovieWatched = 1;
        }
        FinishMovie(self);
        CloseStreamReader(&reader);
    } else {
        StartSoundEffect(SOUND_EFFECT_MENU_REFUSE, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f,
                         0.0f, 0.0f, NULL, NULL);
    }
    ClearScreenOwner(SCREEN_OWNER_MOVIE);
}

// Prepares the player to play from a stream reader: the video ring (uncached, for the IPU's DMA), the
// audio, the MPEG decoder with its handlers, read ahead until the rings are full, and the code
// checksum. PAL takes both kinds of audio stream, of every track.
void InitMoviePlayback(MoviePlayer* self, StreamReader* reader)
{
    self->reader = reader;
    self->decoderWork = g_sharedBuffers.movie.decoderWork;
    self->picture = g_sharedBuffers.movie.picture;
    InitRingBuffer(&self->videoRing, MOVIE_VIDEO_RING_SIZE, (u8*)UNCACHED_ADDRESS(g_sharedBuffers.movie.videoRing));
    StartMovieAudio(&self->audio);
    InitMpegLibrary();
    CreateMpegDecoder(&self->decoder, self->decoderWork, MOVIE_DECODER_WORK_SIZE);
    SetStreamCallback(&self->decoder, MOVIE_STREAM_KIND_VIDEO, 0, AcceptMovieVideo, self);
#ifdef VERSION_EU
    for (s32 track = 0; track <= g_languageCount; track++) {
        SetStreamCallback(&self->decoder, MOVIE_STREAM_KIND_AUDIO, track, AcceptMovieAudio, self);
        SetStreamCallback(&self->decoder, MOVIE_STREAM_KIND_LANGUAGE_AUDIO, track, AcceptMovieAudio, self);
    }
#else
    SetStreamCallback(&self->decoder, MOVIE_STREAM_KIND_AUDIO, 0, AcceptMovieAudio, self);
#endif
    SetMpegCallback(&self->decoder, MPEG_MESSAGE_STALL, FlushMovieToIpu, self);
    SetMpegCallback(&self->decoder, MPEG_MESSAGE_COLOR_CONVERSION, FeedMovieDecoderWithoutWaiting, self);
    SetMpegCallback(&self->decoder, MPEG_MESSAGE_ERROR, IgnoreMovieDecoderError, self);
#ifdef VERSION_EU
    while (FeedMovieDecoder(self, 1) == PAL_MOVIE_FEED_TAKEN) {
    }
#else
    while (FeedMovieDecoder(self, 1) != 0) {
    }
#endif
    self->uploadPacket = g_sharedBuffers.movie.uploadPacket;
    self->drawPacket = g_sharedBuffers.movie.drawPacket;
    g_displayFieldMode = DISPLAY_FIELD_MODE_OFF;
    g_moviePlayer.checksumCursor = (u8*)MOVIE_CHECKSUM_START;
    g_moviePlayer.checksumRemaining = (s32)g_movieChecksumLength;
    g_moviePlayer.checksum = CRC32_INITIAL;
    // The CRC-32 table: each entry its index shifted through the polynomial bit by bit.
    u8* table = g_sharedBuffers.movie.crcTable;
    s32 next;
    for (s32 i = 0; i < 256; i = next) {
        u32 crc = i;
        s32 offset = i * 4;
        next = i + 1;
        for (s32 bit = 7; bit >= 0; bit--) {
            if (crc & 1) {
                crc = (crc >> 1) ^ CRC32_POLYNOMIAL;
            } else {
                crc >>= 1;
            }
        }
        *(u32*)(table + offset) = crc;
    }
}

// Adds the next four bytes of the executable's code to a running CRC-32, on each pass of
// StepMovieFrame's wait for the display thread. Once a movie has lasted long enough to check it all,
// a result other than zero means the code was changed: the vehicles then drive slowly and the hover
// blaster cannot aim (g_movieChecksumFailed).
void AdvanceCodeChecksum(MoviePlayer* self)
{
    if (self->checksumRemaining > 0) {
        s32 remain = self->checksumRemaining - 4;
        const u8* table = g_sharedBuffers.movie.crcTable;
        u8* bytes = self->checksumCursor;
        self->checksum = Crc32AddByte(table, self->checksum, bytes[0]);
        self->checksum = Crc32AddByte(table, self->checksum, bytes[1]);
        self->checksumRemaining = remain;
        self->checksum = Crc32AddByte(table, self->checksum, bytes[2]);
        self->checksum = Crc32AddByte(table, self->checksum, bytes[3]);
        self->checksumCursor = bytes + 4;
        if (remain == 0 && self->checksum != 0) {
            g_movieChecksumFailed = 1;
        }
    }
}

// Decodes one picture of the movie and hands it to the display thread, once the thread has uploaded
// the last one, which the picture buffer held. The two GS packets are built for the first picture
// only: the upload packet refers to the picture buffer, so sending it again uploads each new one.
// Reads on, and advances the code checksum, while the thread is busy.
void StepMovieFrame(MoviePlayer* self)
{
    while (self->threadStep == MOVIE_THREAD_UPLOADING) {
        FeedMovieDecoder(self, 0);
    }
    if (DecodeMpegPicture(&self->decoder, self->picture, MOVIE_MAX_MACROBLOCKS) < 0) {
        return;
    }
    if (self->decoder.pictureIndex == 0) {
        BuildMovieUploadPacket(self->uploadPacket, self->picture, self->decoder.pictureWidth,
                               self->decoder.pictureHeight);
        BuildMovieDrawPacket(self->drawPacket, self->decoder.pictureWidth, self->decoder.pictureHeight);
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    while (self->threadStep != MOVIE_THREAD_IDLE) {
        FeedMovieDecoder(self, 0);
        AdvanceCodeChecksum(self);
    }
    PostSemaphore(self->frameSemaphore);
    UpdateMovieAudio(&self->audio);
}

// Ends a movie: stops its audio and the decoder, waits for the display thread, sends the GS the
// images the movie overwrote and records the movie as watched.
void FinishMovie(MoviePlayer* self)
{
    self->reader = NULL;
    ResetMovieAudio(&self->audio);
    StopMovieAudio(&self->audio);
    ResetMpegDecoder(&self->decoder);
    DeleteMpegDecoder(&self->decoder);
    while (self->threadStep != MOVIE_THREAD_IDLE) {
    }
    g_displayFieldMode = DISPLAY_FIELD_MODE_FLIP_IN_VBLANK;
    SendResidentImages();
    g_saveData->watchedMovies |= SavedMovieBit(self->movieIndex);
}

// Hands the demultiplexer the movie data the reader holds, waiting for some when there is none and wait is
// set. Returns how many bytes it took; PAL returns a PalMovieFeedResult instead.
#ifdef VERSION_EU
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait)
{
    s32 count = self->reader->readyLength - self->reader->usedLength;
    while (count == 0) {
        if (self->reader->remaining == 0) {
            return PAL_MOVIE_FEED_END;
        }
        PumpStreamReader(self->reader);
        count = self->reader->readyLength - self->reader->usedLength;
        if (count == 0 && !wait) {
            return PAL_MOVIE_FEED_TAKEN;
        }
    }
    SyncCache(CACHE_WRITE_BACK_DATA);
    StreamReader* window = self->reader;
    s32 taken = DemultiplexBuffer(&self->decoder, (u8*)window->readyStart + window->usedLength, count);
    ConsumeStreamBytes(self->reader, taken);
    if (taken != 0) {
        return PAL_MOVIE_FEED_TAKEN;
    }
    if (self->videoRing.space >= count && self->audio.dataRing.space >= count) {
        return PAL_MOVIE_FEED_END;
    }
    return PAL_MOVIE_FEED_RINGS_FULL;
}
#else
s32 FeedMovieDecoder(MoviePlayer* self, s32 wait)
{
    // Bug: with wait set this never returns once the whole movie has been read and used. PAL returns
    // PAL_MOVIE_FEED_END.
    while (ReaderEmpty(self->reader)) {
        PumpStreamReader(self->reader);
        if (ReaderEmpty(self->reader) && !wait) {
            return 0;
        }
    }
    SyncCache(CACHE_WRITE_BACK_DATA);
    StreamReader* window = self->reader;
    s32 count = window->readyLength - window->usedLength;
    s32 taken = DemultiplexBuffer(&self->decoder, (u8*)window->readyStart + window->usedLength, count);
    ConsumeStreamBytes(self->reader, taken);
    return taken;
}
#endif
