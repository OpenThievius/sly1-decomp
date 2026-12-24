// SPDX-License-Identifier: CC0-1.0
// The game's progress: what is saved in a slot of the memory card (memory_card.cpp). It holds the
// progress of each episode and of each level in it, and what Sly has.
#ifndef GAME_PROGRESS_H
#define GAME_PROGRESS_H

#include "bit_array.h"
#include "common.h"

// The goals a level has (LevelDefinition::goalFlags), and what has been done in it (LevelProgress::flags).
enum LevelFlag {
    LEVEL_FLAG_VISITED = 0x1,   // never a goal
    LEVEL_FLAG_KEY = 0x2,       // the treasure key
    LEVEL_FLAG_VAULT = 0x4,
    LEVEL_FLAG_SPRINT = 0x8,    // the Master Thief Sprint
    LEVEL_FLAG_GOALS = LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT, // every goal
};

// GameProgress::flags: the player's choices on the options and controls pages, and the scenes, lines and
// notices that come only once.
enum GameFlag {
    GAME_FLAG_FIRST_BOTTLE_SCENE_PLAYED = 0x1,      // the scene of the first clue bottle
    GAME_FLAG_CHOICE_LINE_PLAYED = 0x2,             // the hideout's line for an episode chosen again
    GAME_FLAG_LAST_BOTTLE_SCENE_PLAYED = 0x4,       // the scene of a level's last clue bottle
    GAME_FLAG_VAULT_FIRST_SCENE_PLAYED = 0x8,       // the scenes of the first two vaults
    GAME_FLAG_VAULT_SECOND_SCENE_PLAYED = 0x10,
    GAME_FLAG_VIBRATION_OFF = 0x20,
    GAME_FLAG_SPEAKERS_MONO = 0x40,
    GAME_FLAG_MUSIC_OFF = 0x80,
    GAME_FLAG_AUTOSAVE_NOTICE_SEEN = 0x100,
    // Up looks, aims or flies down unless its control is inverted.
    GAME_FLAG_INVERT_LOOK = 0x200,                  // the Binocucom
    GAME_FLAG_INVERT_TURRET = 0x400,
    GAME_FLAG_INVERT_JET_PACK = 0x800,
};

// The pages of the Thievius Raccoonus and the blueprints Sly has (GameProgress::vaultRewards). A vault
// holds the first page he lacks, in this order. A world can forbid some (GetUsableVaultRewards).
enum VaultReward {
    VAULT_REWARD_POLICE_FILE = 0x1,         // from the safe in Paris
    VAULT_REWARD_DIVE = 0x2,
    VAULT_REWARD_ROLL = 0x4,
    VAULT_REWARD_SLOW_MOTION = 0x8,
    VAULT_REWARD_DIVE_COLLECTION = 0x10,    // a better Dive
    VAULT_REWARD_COIN_MAGNET = 0x20,        // coins near Sly are collected
    VAULT_REWARD_MINE = 0x40,
    VAULT_REWARD_FAST = 0x80,
    VAULT_REWARD_WATER_SAFETY = 0x100,      // falling into water costs nothing
    VAULT_REWARD_DECOY = 0x200,
    VAULT_REWARD_ELECTRIC_ROLL = 0x400,     // a better Roll
    VAULT_REWARD_COMPUTER_HACKING = 0x800,  // the Binocucom shows its labels
    VAULT_REWARD_PERPETUAL_SLOW = 0x1000,   // a better Slow
    VAULT_REWARD_INVISIBLE_MOVE = 0x2000,   // a better invisibility: he can move
    VAULT_REWARD_DEFY_GRAVITY = 0x4000,     // falling into a pit costs nothing
    VAULT_REWARD_STUN = 0x8000,
    VAULT_REWARD_INVISIBILITY = 0x10000,    // from Mz. Ruby
    VAULT_REWARD_CLUE_BOTTLE_MAGNET = 0x20000, // clue bottles near Sly are collected; no vault or boss holds it
    // An episode's blueprints, which make the Binocucom point out its clue bottles and breakables.
    VAULT_REWARD_BLUEPRINTS_4 = 0x10000000,
    VAULT_REWARD_BLUEPRINTS_1 = 0x20000000,
    VAULT_REWARD_BLUEPRINTS_2 = 0x40000000,
    VAULT_REWARD_BLUEPRINTS_3 = (s32)0x80000000,
    VAULT_REWARD_BLUEPRINTS_ANY = (s32)0xF0000000,
};

// Everything the vaults hold. Not in the enum, where it would be negative: rewards are tested against it as an unsigned
// 64-bit value.
#define VAULT_REWARD_ALL 0xF000FFFFUL

enum Episode {
    EPISODE_NONE = -1,
    EPISODE_PROLOGUE = 0,               // Paris and the hideout
    EPISODE_TIDE_OF_TERROR = 1,
    EPISODE_SUNSET_SNAKE_EYES = 2,
    EPISODE_VICIOUS_VOODOO = 3,
    EPISODE_FIRE_IN_THE_SKY = 4,
    EPISODE_COLD_HEART_OF_HATE = 5,
    EPISODE_LAST = EPISODE_COLD_HEART_OF_HATE,
};

// In each episode but the prologue: the first level, the hub that leads to the others, which the last episode does
// not have, and the boss's level.
#define LEVEL_INDEX_INTRO 0
#define LEVEL_INDEX_HUB 1
#define LEVEL_INDEX_BOSS 8
// The hideout's index in the prologue.
#define LEVEL_INDEX_HIDEOUT 4

// A level's id: its episode, and its index in it.
#define LEVEL_ID(episode, level) (((episode) << 8) | (level))
#define LEVEL_EPISODE(id) ((id) >> 8)
#define LEVEL_INDEX(id) ((id) & 0xFF)

enum LevelId {
    LEVEL_NONE = -1,
    LEVEL_SPLASH = LEVEL_ID(0, 2),
    LEVEL_PARIS_FRANCE = LEVEL_ID(0, 3),
    LEVEL_THE_HIDEOUT = LEVEL_ID(0, 4),
    LEVEL_A_STEALTHY_APPROACH = LEVEL_ID(1, 0),
    LEVEL_PROWLING_THE_GROUNDS = LEVEL_ID(1, 1),
    LEVEL_HIGH_CLASS_HEIST = LEVEL_ID(1, 2),
    LEVEL_INTO_THE_MACHINE = LEVEL_ID(1, 3),
    LEVEL_A_CUNNING_DISGUISE = LEVEL_ID(1, 4),
    LEVEL_THE_FIRE_DOWN_BELOW = LEVEL_ID(1, 5),
    LEVEL_TREASURE_IN_THE_DEPTHS = LEVEL_ID(1, 6),
    LEVEL_THE_GUNBOAT_GRAVEYARD = LEVEL_ID(1, 7),
    LEVEL_THE_EYE_OF_THE_STORM = LEVEL_ID(1, 8),
    LEVEL_A_ROCKY_START = LEVEL_ID(2, 0),
    LEVEL_MUGGSHOTS_TURF = LEVEL_ID(2, 1),
    LEVEL_BONEYARD_CASINO = LEVEL_ID(2, 2),
    LEVEL_MURRAYS_BIG_GAMBLE = LEVEL_ID(2, 3),
    LEVEL_AT_THE_DOG_TRACK = LEVEL_ID(2, 4),
    LEVEL_TWO_TO_TANGO = LEVEL_ID(2, 5),
    LEVEL_STRAIGHT_TO_THE_TOP = LEVEL_ID(2, 6),
    LEVEL_BACK_ALLEY_HEIST = LEVEL_ID(2, 7),
    LEVEL_LAST_CALL = LEVEL_ID(2, 8),
    LEVEL_THE_DREAD_SWAMP_PATH = LEVEL_ID(3, 0),
    LEVEL_THE_SWAMPS_DARK_CENTER = LEVEL_ID(3, 1),
    LEVEL_THE_LAIR_OF_THE_BEAST = LEVEL_ID(3, 2),
    LEVEL_A_GRAVE_UNDERTAKING = LEVEL_ID(3, 3),
    LEVEL_PIRANHA_LAKE = LEVEL_ID(3, 4),
    LEVEL_DESCENT_INTO_DANGER = LEVEL_ID(3, 5),
    LEVEL_A_GHASTLY_VOYAGE = LEVEL_ID(3, 6),
    LEVEL_DOWN_HOME_COOKING = LEVEL_ID(3, 7),
    LEVEL_A_DEADLY_DANCE = LEVEL_ID(3, 8),
    LEVEL_A_PERILOUS_ASCENT = LEVEL_ID(4, 0),
    LEVEL_INSIDE_THE_STRONGHOLD = LEVEL_ID(4, 1),
    LEVEL_FLAMING_TEMPLE_OF_FLAME = LEVEL_ID(4, 2),
    LEVEL_THE_UNSEEN_FOE = LEVEL_ID(4, 3),
    LEVEL_THE_KING_OF_THE_HILL = LEVEL_ID(4, 4),
    LEVEL_RAPID_FIRE_ASSAULT = LEVEL_ID(4, 5),
    LEVEL_DUEL_BY_THE_DRAGON = LEVEL_ID(4, 6),
    LEVEL_A_DESPERATE_RACE = LEVEL_ID(4, 7),
    LEVEL_FLAME_FU = LEVEL_ID(4, 8),
    LEVEL_A_HAZARDOUS_PATH = LEVEL_ID(5, 0),
    LEVEL_BURNING_RUBBER = LEVEL_ID(5, 2),
    LEVEL_A_DARING_RESCUE = LEVEL_ID(5, 3),
    LEVEL_BENTLEY_COMES_THROUGH = LEVEL_ID(5, 4),
    LEVEL_A_TEMPORARY_TRUCE = LEVEL_ID(5, 5),
    LEVEL_SINKING_PERIL = LEVEL_ID(5, 6),
    LEVEL_A_STRANGE_REUNION = LEVEL_ID(5, 8),
};

// EpisodeProgress::flags.
enum EpisodeFlag {
    EPISODE_FLAG_VISITED = 0x1,
    EPISODE_FLAG_KEY_LOCKS = 0x1E,      // the key locks opened (EPISODE_FLAG_KEY_LOCK)
    EPISODE_FLAG_BOSS_BEATEN = 0x20,
};

// The flag of a key lock, by its number in the episode.
#define EPISODE_FLAG_KEY_LOCK(number) (1 << ((number) + 1))

// A value a script keeps in the level's progress. Key 0 marks a free slot.
struct LevelSavedValue {
    s32 key;
    s32 value;
};

#define PLAYED_FLAG_COUNT 12
#define LEVEL_SAVED_VALUE_COUNT 4
#define LEVEL_CLUE_BOTTLE_CAPACITY 64
#define LEVEL_PROGRESS_MARK_CAPACITY 32

struct LevelProgress {
    s32 flags;              // LevelFlag bits
    f32 elapsedTime;        // the seconds played in the level
    f32 sprintBestTimeLeft; // the most time left at the end of a Master Thief Sprint
    f32 assistLevel;        // how much help the player gets in the level, from 0 to 1 (assist_controller.h)
    f32 extraLifeMeter;     // from 0 to 1; above 0 a drop may be an extra life (DropRewardPickups)
    s32 playedFlags[PLAYED_FLAG_COUNT]; // of the step sequences that play once (GetSequencePlayedSlot)
    LevelSavedValue savedValues[LEVEL_SAVED_VALUE_COUNT];
    s32 clueBottlesFound;
    u8 clueBottleBits[LEVEL_CLUE_BOTTLE_CAPACITY / 8]; // which, by their numbers
    s32 progressMarkCount;
    u8 progressMarks[LEVEL_PROGRESS_MARK_CAPACITY / 8]; // which signal repeaters, or places in the race, were reached
};

// Whether a progress mark of a level is set: a signal repeater's ordinal, or a race place counted from the last (0).
inline s32 IsProgressMarked(const LevelProgress* level, s32 ordinal)
{
    return TestBit(level->progressMarks, ordinal);
}

// Sets a progress mark of a level and counts it, once.
inline void MarkProgress(LevelProgress* level, s32 ordinal)
{
    if (!IsProgressMarked(level, ordinal)) {
        SetBit(level->progressMarks, ordinal);
        level->progressMarkCount++;
    }
}

#define EPISODE_LEVEL_COUNT 9
#define EPISODE_COUNT 6

struct EpisodeProgress {
    LevelProgress levels[EPISODE_LEVEL_COUNT];
    s32 keysFound;          // the treasure keys
    s32 vaultsOpened;
    s32 sprintsBeaten;      // the Master Thief Sprints
    f32 elapsedTime;        // the seconds played in the episode
    s32 flags;              // EpisodeFlag bits
};

// The version of the saved data. A slot file of another version is not loaded (ReadMemoryCardSlotFile).
#define GAME_PROGRESS_FORMAT_VERSION 0x12

struct GameProgress {
    s32 formatVersion;      // GAME_PROGRESS_FORMAT_VERSION
    s32 size;               // of this structure
    s32 checksum;           // the sum of the bytes that follow (ChecksumGameProgress)
    f32 totalTime;          // the seconds played; 0 in an empty save slot
    EpisodeProgress episodes[EPISODE_COUNT];
    s32 episodeIndex;       // the episode and the level being played
    s32 levelIndex;
    s32 lives;
    s32 luckyCharms;        // the charms Sly wears
    s32 coins;              // up to 99: the next one buys a lucky charm or a life
    u32 flags;              // GameFlag bits
    s32 vaultRewards;       // VaultReward bits
    u32 unlockedMovies;     // MOVIE_BIT of each movie the hideout's movie selector offers
    s32 watchedMovies;      // MOVIE_BIT of each movie that has been played, which may be skipped from then on
    s32 lastPowerUp;        // the PowerUp selected last
};

// A count that things add to and take from (IncrementCounter, DecrementCounter).
struct Counter {
    u8 reserved[4];         // unused
    s32 count;
};

typedef char check_LevelProgress[sizeof(LevelProgress) == 0x78 ? 1 : -1];
typedef char check_EpisodeProgress[sizeof(EpisodeProgress) == 0x44C ? 1 : -1];
typedef char check_GameProgress[sizeof(GameProgress) == 0x1A00 ? 1 : -1];

#endif
