// SPDX-License-Identifier: CC0-1.0
// The saved game: the 0x1A00-byte block at g_saveDataBlock (.bss) and the records in it. Written for
// this project from what the game's code does.
//
// The block is the saved game: a save slot file on the memory card holds exactly one
// (WriteMemoryCardSlotFile writes it, ReadMemoryCardSlotFile reads it back, memory_card.cpp), a
// type, a size and a sum, then the data: after a 0x10-byte head come six episode records of 0x44C bytes
// (episode 0 is Paris, with the hideout; 1 to 5 are the game's five episodes), then the game's
// own words at 0x19D8..0x19FC. Each episode record holds nine level records of 0x78 bytes, one per
// level of the episode, indexed by the level's number in its id (g_levelInfos: (episode << 8) |
// level). g_saveData points to the block, g_currentEpisode and g_currentLevel to the records of
// the level being played (game_progress.cpp defines all three pointers).
#ifndef GAME_PROGRESS_H
#define GAME_PROGRESS_H

#include "common.h"

// What a level has (LevelInfo::flags, the static table) and what of it has been done
// (LevelRecord::flags): the same bits. ComputeCompletionPercent counts one point for each bit a
// level has and one when its record has it too. 19 levels have the vault and the sprint, as the
// game has 19 vaults and 19 Master Thief Sprints.
enum LevelFlag {
    LEVEL_FLAG_VISITED = 0x1,   // record only: set on entering the level (EnterLevel)
    LEVEL_FLAG_KEY = 0x2,       // the level's treasure key (the class 0x59 pickup sets it)
    LEVEL_FLAG_VAULT = 0x4,     // the level's vault
    LEVEL_FLAG_SPRINT = 0x8,    // the level's Master Thief Sprint (SetSprintCaptionState sets it on a win)
};

// The options page's settings in GameProgress::optionFlags (the pause menu's captions show them),
// and the scenes played once, which the same word remembers [inference: Bentley's lines].
// The three control bits flip the default up/down: clear, Up looks, aims or flies down.
enum GameOptionFlag {
    GAME_OPTION_FIRST_BOTTLE_SCENE_PLAYED = 0x1, // the first clue bottle's scene, sequence 0x348 (RecordClueBottleFound)
    GAME_OPTION_CHOICE_LINE_PLAYED = 0x2,       // the hideout's one-time line for an entered episode (SetHideoutChoice)
    GAME_OPTION_LAST_BOTTLE_SCENE_PLAYED = 0x4, // a level's last clue bottle's scene, sequence 0x34A (RecordClueBottleFound)
    GAME_OPTION_VAULT_FIRST_SCENE_PLAYED = 0x8, // the first opened vault's line, sequence 0x39A (StartVault)
    GAME_OPTION_VAULT_SECOND_SCENE_PLAYED = 0x10, // the second opened vault's line, sequence 0x39B (StartVault)
    GAME_OPTION_VIBRATION_OFF = 0x20,           // vibration switched off (chest_hunt.cpp's pad settings)
    GAME_OPTION_SPEAKERS_MONO = 0x40,
    GAME_OPTION_MUSIC_OFF = 0x80,
    GAME_OPTION_AUTOSAVE_NOTICE_SEEN = 0x100,   // StartMemoryCardSave shows the autosave notice until set
    GAME_OPTION_INVERT_LOOK = 0x200,            // the binoc-u-com: Up looks up
    GAME_OPTION_INVERT_TURRET = 0x400,          // turrets: Up aims up
    GAME_OPTION_INVERT_JET_PACK = 0x800,        // the jet pack: Up flies up
};

// What Sly has from the vaults (and one boss): GameProgress::vaultRewards. The page bits follow
// the order players get the pages in (one per vault opened, not per level; StartVault gives the
// lowest page bit Sly lacks); seven are confirmed by the moves' button labels and masks
// (g_powerUpLabels, g_powerUpRewards: Dive 0x12, Roll 0x404, Slow 0x1008, Mine, Fast, Decoy, Stun),
// the others by the code that tests them, where noted. What Sly can use in a world is this masked
// by World::allowedVaultRewards (GetUsableVaultRewards).
enum VaultReward {
    VAULT_REWARD_POLICE_FILE = 0x1,         // the Paris safe (level 0x003)
    VAULT_REWARD_DIVE = 0x2,
    VAULT_REWARD_ROLL = 0x4,
    VAULT_REWARD_SLOW_MOTION = 0x8,
    VAULT_REWARD_DIVE_COLLECTION = 0x10,    // with Dive in g_powerUpRewards
    VAULT_REWARD_COIN_MAGNET = 0x20,        // a coin near Sly and not moving away from him is collected (CollectPickupNearPlayer)
    VAULT_REWARD_MINE = 0x40,
    VAULT_REWARD_FAST = 0x80,
    VAULT_REWARD_WATER_SAFETY = 0x100,      // a HIT_KIND_WATER hit costs no charm or life (ApplyHitToPlayer) [inference: by the order]
    VAULT_REWARD_DECOY = 0x200,
    VAULT_REWARD_ELECTRIC_ROLL = 0x400,     // with Roll in g_powerUpRewards
    VAULT_REWARD_COMPUTER_HACKING = 0x800,  // the Binocucom shows its labels (class 0x82) (DrawBinocucomRewardOverlays) [inference: by the order]
    VAULT_REWARD_PERPETUAL_SLOW = 0x1000,   // with Slow in g_powerUpRewards
    VAULT_REWARD_INVISIBLE_MOVE = 0x2000,   // moving while invisible (ControlPlayerInContext); it also allows invisibility itself [inference: by the order]
    VAULT_REWARD_DEFY_GRAVITY = 0x4000,     // a HIT_KIND_PIT hit costs no charm or life (ApplyHitToPlayer) [inference: by the order]
    VAULT_REWARD_STUN = 0x8000,             // the last page
    VAULT_REWARD_INVISIBILITY = 0x10000,    // from episode 3's boss (MarkBossBeaten); Circle with nothing to act on (PLAYER_CONTEXT_MODE_INVISIBLE)
    VAULT_REWARD_CLUE_BOTTLE_MAGNET = 0x20000, // a clue bottle near Sly and not moving away is collected, as Coin Magnet does for coins (UpdateClueBottle); outside VAULT_REWARD_ALL and given by no code, so never had in the game, though g_vaultRewardTable keeps a row and a sequence link for it
    VAULT_REWARD_BLUEPRINTS_4 = 0x10000000, // an episode's blueprints, from its third vault: in that episode the Binocucom marks the nearest clue bottles and breakables (UpdateBinocucomMarkers) and points toward them (DrawBinocucomRewardOverlays)
    VAULT_REWARD_BLUEPRINTS_1 = 0x20000000,
    VAULT_REWARD_BLUEPRINTS_2 = 0x40000000,
    VAULT_REWARD_BLUEPRINTS_3 = (s32)0x80000000,
    VAULT_REWARD_ALL = (s32)0xF000FFFF,     // every vault's reward: the "all pages" code, IsLastVaultLocked
};

// GameProgress::episodeIndex values the code tells apart.
#define EPISODE_PROLOGUE 0
#define EPISODE_LAST 5

// GameProgress::levelIndex values: level 0 of an episode is its intro, level 1 its hub
// [inference: as pause_menu.cpp's Exit Level choice reads them].
#define LEVEL_INDEX_INTRO 0
#define LEVEL_INDEX_HUB 1

// A level's key: its episode and its index in the episode, one byte each.
#define LEVEL_KEY(episode, level) (((episode) << 8) | (level))

// EpisodeRecord::flags.
enum EpisodeFlag {
    EPISODE_FLAG_VISITED = 0x1,         // set on entering one of its levels (EnterLevel)
    EPISODE_FLAG_BOSS_BEATEN = 0x20,    // MarkBossBeaten: the episode's boss is beaten
};

// A key and the value a script stored under it in a level's record (LevelRecord::entrySlots); key 0
// is a free slot.
struct EntrySlot {
    s32 key;                // 0x00
    s32 value;              // 0x04
};

// One level's record in the saved game.
struct LevelRecord {
    union {
        s32 flags;          // 0x00: LevelFlag bits
        u32 bits;           // 0x00: the same, read unsigned (TestStepWaitConditions, StartVault, InitSprintCaption)
    };
    f32 elapsedTime;        // 0x04: seconds played in the level (AddElapsedTime)
    f32 sprintBestTimeLeft; // 0x08: the most time left on beating the Master Thief Sprint (SetSprintCaptionState)
    f32 assistLevel;        // 0x0C: the level's assist level, 0 to 1 (assist_controller.h)
    f32 extraLifeMeter;     // 0x10: 0 to 1; above 0 a drop may be an extra life (DropRewardPickups)
    s32 chestHuntIntroPlayed;  // 0x14: the played flag of step sequence 0x33B, the chest hunt manager's intro (GetSequencePlayedSlot, which step sequences read and set as an s32);
                            // nonzero: SetChestHuntState does not look the intro up again
    u8 pad18[0x44 - 0x18];  // 0x18: from 0x14 to 0x44, the played flags of step sequences 0x33B..0x346 (GetSequencePlayedSlot)
    EntrySlot entrySlots[4]; // 0x44: the values scripts store by key (SetEntrySlotValue, GetEntrySlotValue)
    s32 clueBottlesFound;   // 0x64: the bits set in clueBottleBits (MarkClueBottleFound)
    u8 clueBottleBits[0x70 - 0x68]; // 0x68: one bit per clue bottle, by its number
    s32 progressMarkCount;  // 0x70: the bits set in progressMarks (LowerAssistForProgress, RecordPathFollowerProgress;
                            // ResetAssist clears it); only saved and checksummed with the save block, never read
    u8 progressMarks[0x78 - 0x74]; // 0x74: one bit per checkpoint reached (a signal repeater's ordinal) or a race's lap
};

// One episode's record in the saved game.
struct EpisodeRecord {
    LevelRecord levels[9];  // 0x000: by the level's number within the episode
    s32 keysFound;          // 0x438: the treasure keys found (SetTreasureKeyState), the count screen element 5 shows
    s32 vaultsOpened;       // 0x43C: OpenVault counts one
    s32 sprintsBeaten;      // 0x440: SetSprintCaptionState counts one on a first win
    f32 elapsedTime;        // 0x444: seconds played in the episode (AddElapsedTime)
    s32 flags;              // 0x448: EpisodeFlag bits. Bits 1 to 4 are set by the key locks (the flag a
                            // lock holds, once all its keys are found, player.cpp) and by MarkEpisodeVisited;
                            // key locks follow one (StartKeyLock), and the warp map's
                            // hub gate entry needs 0x2 (episode 1) or 0x4 (episodes 2 to 4), g_warpHubGateFlags
};

// The block. The head's words are ChecksumGameProgress's and the memory card's (WriteMemoryCardSlotFile
// stamps them, ReadMemoryCardSlotFile checks them); the words after the records are read by twenty
// functions in fourteen files.
struct GameProgress {
    s32 type;               // 0x00: GAME_PROGRESS_FORMAT (ResetGameProgress, WriteMemoryCardSlotFile)
    s32 size;               // 0x04: 0x1A00, the block's size; a slot file whose size differs is refused
    s32 sum;                // 0x08: the byte sum of the block from totalTime on (ChecksumGameProgress), stamped
                            // by WriteMemoryCardSlotFile and checked by ReadMemoryCardSlotFile
    f32 totalTime;          // 0x0C: seconds played (AddElapsedTime); 0.0 marks an empty save slot
                            // (ResumeAtSavedLevel, the pause menu's slot pages, FormatGameSummary)
    EpisodeRecord episodes[6]; // 0x10: Paris and the five episodes
    s32 episodeIndex;       // 0x19D8: the episode being played
    s32 levelIndex;         // 0x19DC: the level being played, its number within the episode
    s32 lives;              // 0x19E0: 5 at the start, at most 99; LoseLife's game over is a count below 0
    s32 luckyCharms;        // 0x19E4: charms Sly wears, 0 to GetMaxLuckyCharms's 2 (HasLuckyCharm)
    s32 coins;              // 0x19E8: 0 to 99; the 100th buys a lucky charm or a life (CollectCoin)
    union {
        s32 optionFlags;    // 0x19EC: SetHideoutChoice, RecordClueBottleFound, ApplyPadPatternSetting, IsPadPatternEnabled
        u32 optionBits;     // 0x19EC: the same, read unsigned (the options page's toggles, ActivatePauseMenuSelection)
    };
    union {
        s32 vaultRewards;   // 0x19F0: VaultReward bits: what Sly has from the vaults and bosses
        u32 vaultRewardBits; // 0x19F0: the same, read unsigned
    };
    u32 unlockedMovies;     // 0x19F4: MOVIE_BIT of each movie the hideout's movie selector may play (movie.h): set when a movie is queued, by an episode's first entry, a boss and a goal
    s32 watchedMovies;      // 0x19F8: MOVIE_BIT of each movie played to the end, which may then be skipped (PlayMovie)
    s32 lastPowerUp;        // 0x19FC: the power-up whose label was shown last (SelectPowerUp), selected again when the player is activated (SetPlayerTracked); -1 for none
};

// GameProgress::type: ResetGameProgress stamps it, WriteMemoryCardSlotFile stamps it again and
// ReadMemoryCardSlotFile refuses a slot file without it [inference: the save's format number].
#define GAME_PROGRESS_FORMAT 0x12

// A counter record (ResetCounter, IncrementCounter, ReleaseCounterRef): a word nothing reads, then
// the count. g_sprintSpeedUpCounter is one, its count the exponent of the sprint timer's rate: alarms
// add one as they start sounding and take it off when disabled (SetAlarmState, placed_object.cpp).
struct Counter {
    u8 pad00[4];
    s32 count;              // 0x04
};

typedef char check_LevelRecord[sizeof(LevelRecord) == 0x78 ? 1 : -1];
typedef char check_EpisodeRecord[sizeof(EpisodeRecord) == 0x44C ? 1 : -1];
typedef char check_GameProgress[sizeof(GameProgress) == 0x1A00 ? 1 : -1];

extern GameProgress g_saveDataBlock;      // .bss: the head (g_saveDataBlock, 0x10) and g_saveDataBlock.episodes (0x19F0)
extern GameProgress* g_saveData;          // game_progress.cpp: = g_saveDataBlock
extern EpisodeRecord* g_currentEpisode;   // game_progress.cpp: = g_saveDataBlock.episodes
extern LevelRecord* g_currentLevel;       // game_progress.cpp: = g_saveDataBlock.episodes

#endif
