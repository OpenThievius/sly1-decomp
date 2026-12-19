// SPDX-License-Identifier: CC0-1.0
// The saved game: the 0x1A00-byte block at g_saveDataBlock (.bss) and the records in it.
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
    LEVEL_FLAG_KEY = 0x2,       // the level's treasure key (the CLASS_TREASURE_KEY pickup sets it)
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
    VAULT_REWARD_COMPUTER_HACKING = 0x800,  // the Binocucom shows its labels (BinocucomLabel) (DrawBinocucomRewardOverlays) [inference: by the order]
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

// GameProgress::episodeIndex, the index of EpisodeRecord in GameProgress::episodes: Paris, then
// the game's five episodes, each named as its movie is (movie.h).
enum Episode {
    EPISODE_PROLOGUE = 0,               // Paris, with the hideout: no boss, no blueprints
    EPISODE_TIDE_OF_TERROR = 1,
    EPISODE_SUNSET_SNAKE_EYES = 2,
    EPISODE_VICIOUS_VOODOO = 3,
    EPISODE_FIRE_IN_THE_SKY = 4,
    EPISODE_COLD_HEART_OF_HATE = 5,     // the last: its boss ends the story
    EPISODE_LAST = EPISODE_COLD_HEART_OF_HATE,
};

// GameProgress::levelIndex values: level 0 of an episode is its intro, level 1 its hub
// [inference: as pause_menu.cpp's Exit Level choice reads them].
#define LEVEL_INDEX_INTRO 0
#define LEVEL_INDEX_HUB 1
// Episode 0's level index of the hideout (LEVEL_KEY_HIDEOUT).
#define LEVEL_INDEX_HIDEOUT 4

// A level's key: its episode and its index in the episode, one byte each.
#define LEVEL_KEY(episode, level) (((episode) << 8) | (level))

// Levels the code tells apart by their key, named by their titles in g_levelInfos.
#define LEVEL_KEY_RACE_A LEVEL_KEY(2, 4)        // "At the Dog Track": the two race levels (FindRaceStateWalker)
#define LEVEL_KEY_RACE_B LEVEL_KEY(4, 7)        // "A Desperate Race"
#define LEVEL_KEY_DEADLY_DANCE LEVEL_KEY(3, 8)  // "A Deadly Dance": its level music pauses with the pause menu
#define LEVEL_KEY_CHEST_HUNT LEVEL_KEY(1, 6)    // "Treasure in the Depths": leaving it from the pause menu goes through its chest hunt manager
#define LEVEL_KEY_PIRANHA_LAKE LEVEL_KEY(3, 4)  // "Piranha Lake", "Down Home Cooking" and "Burning Rubber": they offer
#define LEVEL_KEY_DOWN_HOME_COOKING LEVEL_KEY(3, 7) // Restart Level and show no counters with the pause menu
#define LEVEL_KEY_BURNING_RUBBER LEVEL_KEY(5, 2)
#define LEVEL_KEY_BENTLEY_COMES_THROUGH LEVEL_KEY(5, 4) // "Bentley Comes Through": no counters with the pause menu
#define LEVEL_KEY_HIDEOUT LEVEL_KEY(0, 4)       // "The Hideout": a shorter letterbox after a warp (AnnouncePendingWarpEntry)
#define LEVEL_KEY_PARIS LEVEL_KEY(0, 3)         // "Paris, France": PAL's language page fades to it in the new language

// EpisodeRecord::flags.
enum EpisodeFlag {
    EPISODE_FLAG_VISITED = 0x1,         // set on entering one of its levels (EnterLevel)
    EPISODE_FLAG_BOSS_BEATEN = 0x20,    // MarkBossBeaten: the episode's boss is beaten
};

// A key and the value a script stored under it in a level's record (LevelRecord::entrySlots); key 0
// is a free slot.
struct EntrySlot {
    s32 key;
    s32 value;
};

// The step sequences whose played flag a level record keeps (LevelRecord::playedFlags).
#define PLAYED_FLAG_COUNT 12
// The key/value slots of a level record (LevelRecord::entrySlots).
#define LEVEL_ENTRY_SLOT_COUNT 4
// The clue bottles and the progress marks a level record has a bit for.
#define LEVEL_CLUE_BOTTLE_CAPACITY 64
#define LEVEL_PROGRESS_MARK_CAPACITY 32

// One level's record in the saved game.
struct LevelRecord {
    union {
        s32 flags;          // LevelFlag bits
        u32 bits;           // the same, read unsigned (TestStepWaitConditions, StartVault, InitSprintCaption)
    };
    f32 elapsedTime;        // seconds played in the level (AddElapsedTime)
    f32 sprintBestTimeLeft; // the most time left on beating the Master Thief Sprint (SetSprintCaptionState)
    f32 assistLevel;        // the level's assist level, 0 to 1 (assist_controller.h)
    f32 extraLifeMeter;     // 0 to 1; above 0 a drop may be an extra life (DropRewardPickups)
    s32 playedFlags[PLAYED_FLAG_COUNT]; // the played flags of step sequences 0x33B..0x346 (GetSequencePlayedSlot,
                            // which step sequences read and set); the first is the chest hunt
                            // manager's intro: nonzero, SetChestHuntState does not look it up again
    EntrySlot entrySlots[LEVEL_ENTRY_SLOT_COUNT]; // the values scripts store by key (SetEntrySlotValue, GetEntrySlotValue)
    s32 clueBottlesFound;   // the bits set in clueBottleBits (MarkClueBottleFound)
    u8 clueBottleBits[LEVEL_CLUE_BOTTLE_CAPACITY / 8]; // one bit per clue bottle, by its number
    s32 progressMarkCount;  // the bits set in progressMarks (LowerAssistForProgress, RecordPathFollowerProgress;
                            // ResetAssist clears it); only saved and checksummed with the save block, never read
    u8 progressMarks[LEVEL_PROGRESS_MARK_CAPACITY / 8]; // one bit per checkpoint reached (a signal repeater's ordinal) or a race's lap
};

// The levels of an episode (EpisodeRecord::levels).
#define EPISODE_LEVEL_COUNT 9
// The episodes of the saved game, Paris and the five episodes (GameProgress::episodes).
#define EPISODE_COUNT 6

// One episode's record in the saved game.
struct EpisodeRecord {
    LevelRecord levels[EPISODE_LEVEL_COUNT]; // by the level's number within the episode
    s32 keysFound;          // the treasure keys found (SetTreasureKeyState), the count screen element 5 shows
    s32 vaultsOpened;       // OpenVault counts one
    s32 sprintsBeaten;      // SetSprintCaptionState counts one on a first win
    f32 elapsedTime;        // seconds played in the episode (AddElapsedTime)
    s32 flags;              // EpisodeFlag bits. Bits 1 to 4 are set by the key locks (the flag a
                            // lock holds, once all its keys are found, player.cpp) and by MarkEpisodeVisited;
                            // key locks follow one (StartKeyLock), and the warp map's
                            // hub gate entry needs 0x2 (episode 1) or 0x4 (episodes 2 to 4), g_warpHubGateFlags
};

// The block. The head's words are ChecksumGameProgress's and the memory card's (WriteMemoryCardSlotFile
// stamps them, ReadMemoryCardSlotFile checks them); the words after the records are read by twenty
// functions in fourteen files.
struct GameProgress {
    s32 type;               // GAME_PROGRESS_FORMAT (ResetGameProgress, WriteMemoryCardSlotFile)
    s32 size;               // 0x1A00, the block's size; a slot file whose size differs is refused
    s32 sum;                // the byte sum of the block from totalTime on (ChecksumGameProgress), stamped
                            // by WriteMemoryCardSlotFile and checked by ReadMemoryCardSlotFile
    f32 totalTime;          // seconds played (AddElapsedTime); 0.0 marks an empty save slot
                            // (ResumeAtSavedLevel, the pause menu's slot pages, FormatGameSummary)
    EpisodeRecord episodes[EPISODE_COUNT]; // Paris and the five episodes
    s32 episodeIndex;       // the episode being played
    s32 levelIndex;         // the level being played, its number within the episode
    s32 lives;              // 5 at the start, at most 99; LoseLife's game over is a count below 0
    s32 luckyCharms;        // charms Sly wears, 0 to GetMaxLuckyCharms's 2 (HasLuckyCharm)
    s32 coins;              // 0 to 99; the 100th buys a lucky charm or a life (CollectCoin)
    u32 optionFlags;        // GameOption bits: SetHideoutChoice, RecordClueBottleFound, ApplyPadPatternSetting, IsPadPatternEnabled, the options page's toggles, ActivatePauseMenuSelection
    s32 vaultRewards;       // VaultReward bits: what Sly has from the vaults and bosses
    u32 unlockedMovies;     // MOVIE_BIT of each movie the hideout's movie selector may play (movie.h): set when a movie is queued, by an episode's first entry, a boss and a goal
    s32 watchedMovies;      // MOVIE_BIT of each movie played to the end, which may then be skipped (PlayMovie)
    s32 lastPowerUp;        // the power-up whose label was shown last (SelectPowerUp), selected again when the player is activated (SetPlayerTracked); -1 for none
};

// GameProgress::type: ResetGameProgress stamps it, WriteMemoryCardSlotFile stamps it again and
// ReadMemoryCardSlotFile refuses a slot file without it [inference: the save's format number].
#define GAME_PROGRESS_FORMAT 0x12

// A counter record (ResetCounter, IncrementCounter, ReleaseCounterRef): a word nothing reads, then
// the count. g_sprintSpeedUpCounter is one, its count the exponent of the sprint timer's rate: alarms
// add one as they start sounding and take it off when disabled (SetAlarmState, placed_object.cpp).
struct Counter {
    u8 reserved[4];
    s32 count;
};

typedef char check_LevelRecord[sizeof(LevelRecord) == 0x78 ? 1 : -1];
typedef char check_EpisodeRecord[sizeof(EpisodeRecord) == 0x44C ? 1 : -1];
typedef char check_GameProgress[sizeof(GameProgress) == 0x1A00 ? 1 : -1];

#endif
