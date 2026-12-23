// SPDX-License-Identifier: CC0-1.0
// The game's progress (game_progress.h): the sessions and levels being played, the level names and the level
// table's queries, the goals reached, and Sly's lives and lucky charms.
#include "common.h"
#include "current_level.h"
#include "world_load_request.h"
#include "movie.h"
#include "button_code.h"
#include "pause_menu_page.h"
#include "world.h"
#include "animation.h"
#include "list_walk.h"
#include "game_progress.h"
#include "memory_card.h"
#include "screen_fade.h"
#include "level_definition.h"
#include "scalar_math.h"
#include "object_finder.h"
#include "element_stack.h"
#include "trigger_volume.h"
#include "functions/signal_repeater.h"
#include "functions/movie_player.h"
#include "functions/pad_pattern.h"
#include "functions/sound_system.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/animation.h"
#include "functions/game_progress.h"
#include "functions/assist_controller.h"
#include "functions/element_stack.h"
#include "functions/screen_fade.h"
#include "placed_model_parts.h"
#include "model_part.h"
#include "functions/pause_menu.h"
#include "functions/world_load.h"
#include "functions/sprint_commentary.h"
#include "functions/object_finder.h"
#include "functions/global_tables.h"
#include "functions/memory_card.h"
#include "functions/memory_set.h"
#include "functions/pad_input.h"
#include "functions/screen_element.h"
#include "level_data_ids.h"
#include "unaligned_word.h"
#include "power_up.h"
#ifdef VERSION_EU
#include "pal_language.h"
#endif

#ifdef VERSION_EU
extern "C" u32 GetSystemLanguage(void);
#endif

GameProgress g_saveDataBlock;

#ifdef VERSION_EU
// The languages the menus offer, in the order of each level's keys.
s32 g_languageIds[PAL_LANGUAGE_COUNT] = {
    PAL_LANGUAGE_ID_ENGLISH, PAL_LANGUAGE_ID_FRENCH, PAL_LANGUAGE_ID_GERMAN, PAL_LANGUAGE_ID_SPANISH, PAL_LANGUAGE_ID_ITALIAN
};
s32 g_languageCount = PAL_LANGUAGE_COUNT;
#endif

// The game being played: its progress, and the records in it of the episode and the level.
GameProgress* g_saveData = &g_saveDataBlock;
EpisodeProgress* g_currentEpisode = g_saveDataBlock.episodes;
LevelProgress* g_currentLevel = g_saveDataBlock.episodes[0].levels;
s32 g_previousEpisodeIndex = EPISODE_NONE;
char g_missingLevelName[] = "<none>";
Counter g_sprintSpeedUpCounter = { { 0 }, 0 };
#ifdef VERSION_EU
// The language being played, an index in g_languageIds.
s32 g_languageIndex = 0;
#endif

#ifndef VERSION_EU
extern const char g_levelNameSplash[] = "Splash";
extern const char g_levelNameParisFrance[] = "Paris, France";
extern const char g_levelNameTheHideout[] = "The Hideout";
extern const char g_levelNameAStealthyApproach[] = "A Stealthy Approach";
extern const char g_levelNameProwlingTheGrounds[] = "Prowling the Grounds";
extern const char g_levelNameHighClassHeist[] = "High Class Heist";
extern const char g_levelNameIntoTheMachine[] = "Into the Machine";
extern const char g_levelNameACunningDisguise[] = "A Cunning Disguise";
extern const char g_levelNameTheFireDownBelow[] = "The Fire Down Below";
extern const char g_levelNameTreasureInTheDepths[] = "Treasure in the Depths";
extern const char g_levelNameTheGunboatGraveyard[] = "The Gunboat Graveyard";
extern const char g_levelNameTheEyeOfTheStorm[] = "The Eye of the Storm";
extern const char g_levelNameARockyStart[] = "A Rocky Start";
extern const char g_levelNameMuggshotsTurf[] = "Muggshot's Turf";
extern const char g_levelNameBoneyardCasino[] = "Boneyard Casino";
extern const char g_levelNameMurraysBigGamble[] = "Murray's Big Gamble";
extern const char g_levelNameAtTheDogTrack[] = "At the Dog Track";
extern const char g_levelNameTwoToTango[] = "Two to Tango";
extern const char g_levelNameStraightToTheTop[] = "Straight to the Top";
extern const char g_levelNameBackAlleyHeist[] = "Back Alley Heist";
extern const char g_levelNameLastCall[] = "Last Call";
extern const char g_levelNameTheDreadSwampPath[] = "The Dread Swamp Path";
extern const char g_levelNameTheSwampsDarkCenter[] = "The Swamp's Dark Center";
extern const char g_levelNameTheLairOfTheBeast[] = "The Lair of the Beast";
extern const char g_levelNameAGraveUndertaking[] = "A Grave Undertaking";
extern const char g_levelNamePiranhaLake[] = "Piranha Lake";
extern const char g_levelNameDescentIntoDanger[] = "Descent into Danger";
extern const char g_levelNameAGhastlyVoyage[] = "A Ghastly Voyage";
extern const char g_levelNameDownHomeCooking[] = "Down Home Cooking";
extern const char g_levelNameADeadlyDance[] = "A Deadly Dance";
extern const char g_levelNameAPerilousAscent[] = "A Perilous Ascent";
extern const char g_levelNameInsideTheStronghold[] = "Inside the Stronghold";
extern const char g_levelNameFlamingTempleOfFlame[] = "Flaming Temple of Flame";
extern const char g_levelNameTheUnseenFoe[] = "The Unseen Foe";
extern const char g_levelNameTheKingOfTheHill[] = "The King of the Hill";
extern const char g_levelNameRapidFireAssault[] = "Rapid Fire Assault";
extern const char g_levelNameDuelByTheDragon[] = "Duel by the Dragon";
extern const char g_levelNameADesperateRace[] = "A Desperate Race";
extern const char g_levelNameFlameFu[] = "Flame Fu!";
extern const char g_levelNameAHazardousPath[] = "A Hazardous Path";
extern const char g_levelNameBurningRubber[] = "Burning Rubber";
extern const char g_levelNameADaringRescue[] = "A Daring Rescue";
extern const char g_levelNameBentleyComesThrough[] = "Bentley Comes Through";
extern const char g_levelNameATemporaryTruce[] = "A Temporary Truce";
extern const char g_levelNameSinkingPeril[] = "Sinking Peril";
extern const char g_levelNameAStrangeReunion[] = "A Strange Reunion";
#else
// The console's language setting (SystemLanguage) for each of the game's language ids.
struct PalSystemLanguageCodes {
    s32 codes[PAL_LANGUAGE_ID_COUNT];
};
extern const PalSystemLanguageCodes g_systemLanguageCodes = { {
    SYSTEM_LANGUAGE_ENGLISH, SYSTEM_LANGUAGE_FRENCH, SYSTEM_LANGUAGE_ITALIAN, SYSTEM_LANGUAGE_GERMAN,
    SYSTEM_LANGUAGE_SPANISH, SYSTEM_LANGUAGE_JAPANESE, SYSTEM_LANGUAGE_NONE
} };
#endif

// Starts the first game session. PAL first picks the language of the console's setting, or English
// when the game does not offer it.
void InitGameSession()
{
#ifdef VERSION_EU
    g_languageIndex = 0;
    SelectLanguageFromSystem(GetSystemLanguage());
#endif
    ResetGameSessionAndFade();
}

#ifdef VERSION_EU
// Selects the offered language of a console language setting (SystemLanguage), if there is one.
void SelectLanguageFromSystem(s32 systemLanguage)
{
    PalSystemLanguageCodes systemLanguages = g_systemLanguageCodes;
    for (u32 i = 0; i < PAL_LANGUAGE_COUNT; i++) {
        if (systemLanguage == systemLanguages.codes[g_languageIds[i]]) {
            g_languageIndex = i;
            break;
        }
    }
}

// Selects the offered language with a language id (PalLanguageId).
void SelectLanguage(s32 languageId)
{
    for (u32 i = 0; i < PAL_LANGUAGE_COUNT; i++) {
        if (languageId == g_languageIds[i]) {
            g_languageIndex = i;
            break;
        }
    }
}

// Returns the level whose world file has this key in any language, or null.
const LevelDefinition* FindLevelDefinitionByAnyKey(const DiscFileKey* worldKey)
{
    for (u32 i = 0; i < LEVEL_COUNT; i++) {
        const LevelDefinition* level = &g_levelDefinitions[i];
        for (u32 language = 0; language < PAL_LANGUAGE_COUNT; language++) {
            if (IsSameDiscFile(worldKey, &level->keys[language])) {
                return level;
            }
        }
    }
    return NULL;
}

#endif

#ifndef VERSION_EU
// Returns the level whose world file has this key, or null.
const LevelDefinition* FindLevelDefinitionByKey(const DiscFileKey* worldKey)
{
    for (u32 i = 0; i < LEVEL_COUNT; i++) {
        const LevelDefinition* level = &g_levelDefinitions[i];
        if (IsSameDiscFile(worldKey, &level->key)) {
            return level;
        }
    }
    return NULL;
}
#endif

// Returns the level with this LevelId, or null.
const LevelDefinition* FindLevelDefinition(s32 id)
{
    for (u32 i = 0; i < LEVEL_COUNT; i++) {
        const LevelDefinition* level = &g_levelDefinitions[i];
        if (id == level->id) {
            return level;
        }
    }
    return NULL;
}

// Returns the name of the level with this id; "<none>", in PAL the empty text, when there is none.
#ifdef VERSION_EU
u16* GetLevelName(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    if (level) {
        return GetTextTableEntry(level->nameId);
    }
    return g_emptyText;
}
#else
const char* GetLevelName(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    return level ? level->name : g_missingLevelName;
}
#endif

// Returns the key of a level's world file, in PAL the one of the language being played, or null for an id
// that no level has.
#ifdef VERSION_EU
const DiscFileKey* GetLevelFileKey(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    if (!level) {
        return NULL;
    }
    return &level->keys[g_languageIndex];
}
#else
const DiscFileKey* GetLevelFileKey(s32 id)
{
    return &FindLevelDefinition(id)->key;
}
#endif

// Returns the id of the level whose world file has this key, or LEVEL_NONE.
s32 GetLevelIdByKey(const DiscFileKey* worldKey)
{
#ifdef VERSION_EU
    const LevelDefinition* level = FindLevelDefinitionByAnyKey(worldKey);
#else
    const LevelDefinition* level = FindLevelDefinitionByKey(worldKey);
#endif
    return level ? level->id : LEVEL_NONE;
}

// Returns the goals of the level with this id (LevelFlag bits), none for an id that no level has.
u32 GetLevelGoals(s32 id)
{
    const LevelDefinition* level = FindLevelDefinition(id);
    return level ? level->goalFlags : 0;
}

// Counts the levels of an episode that have a treasure key, a vault and a Master Thief Sprint.
void CountEpisodeGoals(s32 episode, s32* keys, s32* vaults, s32* sprints)
{
    *keys = *vaults = *sprints = 0;
    for (u32 i = 0; i < LEVEL_COUNT; i++) {
        const LevelDefinition* level = &g_levelDefinitions[i];
        if (LEVEL_EPISODE(level->id) == episode) {
            if (level->goalFlags & LEVEL_FLAG_KEY) {
                (*keys)++;
            }
            if (level->goalFlags & LEVEL_FLAG_VAULT) {
                (*vaults)++;
            }
            if (level->goalFlags & LEVEL_FLAG_SPRINT) {
                (*sprints)++;
            }
        }
    }
}

// Returns the goals reached over the whole game (LevelFlag bits): every key found, every vault opened,
// every sprint beaten. The key goal is the story, so it also needs the five bosses beaten.
s32 ComputeCompletedGoals(void)
{
    s32 goals = LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT;
    for (u32 i = 0; i < LEVEL_COUNT; i++) {
        const LevelDefinition* level = &g_levelDefinitions[i];
        goals &= ~level->goalFlags | GetLevelProgress(level->id)->flags;
    }
    for (s32 episode = EPISODE_TIDE_OF_TERROR; episode <= EPISODE_LAST; episode++) {
        if (!(g_saveData->episodes[episode].flags & EPISODE_FLAG_BOSS_BEATEN)) {
            goals &= ~LEVEL_FLAG_KEY;
        }
    }
    return goals;
}

// Unlocks the movie an episode opens with.
void UnlockEpisodeMovie(s32 episode)
{
    switch (episode) {
    case EPISODE_TIDE_OF_TERROR: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_TIDE_OF_TERROR); break;
    case EPISODE_SUNSET_SNAKE_EYES: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_SUNSET_SNAKE_EYES); break;
    case EPISODE_VICIOUS_VOODOO: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_VICIOUS_VOODOO); break;
    case EPISODE_FIRE_IN_THE_SKY: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_FIRE_IN_THE_SKY); break;
    case EPISODE_COLD_HEART_OF_HATE: g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_COLD_HEART_OF_HATE); break;
    }
}

// Records an episode's boss as beaten and unlocks the movie of the defeat. Beating Mz. Ruby also earns her
// page, invisibility; beating the last boss finishes the story.
void MarkBossBeaten(s32 episode)
{
    g_saveData->episodes[episode].flags |= EPISODE_FLAG_BOSS_BEATEN;
    switch (episode) {
    case EPISODE_TIDE_OF_TERROR:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_RALEIGH_HUNG_OUT_TO_DRY);
        break;
    case EPISODE_SUNSET_SNAKE_EYES:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MUGGSHOT_BUSTED);
        break;
    case EPISODE_VICIOUS_VOODOO:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MZ_RUBY_VEXED);
        g_saveData->vaultRewards |= VAULT_REWARD_INVISIBILITY;
        break;
    case EPISODE_FIRE_IN_THE_SKY:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_PANDA_KING_ON_ICE);
        break;
    case EPISODE_COLD_HEART_OF_HATE:
        UnlockGoalRewards(LEVEL_FLAG_KEY);
        break;
    }
}

// Unlocks the movies earned by a goal reached over the whole game. The bonus movies may be skipped from the
// start.
void UnlockGoalRewards(s32 goal)
{
    switch (goal) {
    case LEVEL_FLAG_KEY:
        g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_TOKYO_POLICE_FILE) | MOVIE_BIT(MOVIE_TEN_SECONDS)
            | MOVIE_BIT(MOVIE_CREDITS);
        g_saveData->watchedMovies |= MOVIE_BIT(MOVIE_TOKYO_POLICE_FILE);
        break;
    case LEVEL_FLAG_VAULT:
        if (ComputeCompletedGoals() & LEVEL_FLAG_VAULT) {
            g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_THIEVIUS_RACCOONUS) | MOVIE_BIT(MOVIE_CREDITS);
        }
        break;
    case LEVEL_FLAG_SPRINT:
        if (ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) {
            g_saveData->unlockedMovies |= MOVIE_BIT(MOVIE_MAKING_OF) | MOVIE_BIT(MOVIE_COMMERCIALS_AND_OUTTAKES);
            g_saveData->watchedMovies |= MOVIE_BIT(MOVIE_MAKING_OF) | MOVIE_BIT(MOVIE_COMMERCIALS_AND_OUTTAKES);
        }
        break;
    }
}

// Fades out to the hideout for a goal reached over the whole game, with the goal's movie and the credits
// playing first. The sprints' goal has no movie.
void FadeOutToGoalMovie(s32 goal)
{
    s32 movie = MOVIE_NONE;

    switch (goal) {
    case LEVEL_FLAG_KEY: movie = MOVIE_TEN_SECONDS; break;
    case LEVEL_FLAG_VAULT: movie = MOVIE_THIEVIUS_RACCOONUS; break;
    case LEVEL_FLAG_SPRINT: break;
    }
#ifdef VERSION_EU
    StartLevelFade(&g_hideoutLevelKey[g_languageIndex], OBJECT_ID_NONE, SCREEN_FADE_STYLE_SLOW);
#else
    StartLevelFade(&g_hideoutLevelKey, OBJECT_ID_NONE, SCREEN_FADE_STYLE_SLOW);
#endif
    if (movie != MOVIE_NONE) {
        QueueMovieWithSuccessor(movie, MOVIE_CREDITS);
    }
}

#define SLY_STARTING_LIVES 5

// Starts a new saved game, in Paris.
void ResetGameProgress(GameProgress* self)
{
    FillMemory(self, 0, sizeof(GameProgress));
    self->formatVersion = GAME_PROGRESS_FORMAT_VERSION;
    self->episodeIndex = EPISODE_PROLOGUE;
    self->vaultRewards = 0;
    self->size = sizeof(GameProgress);
    self->levelIndex = LEVEL_INDEX(LEVEL_PARIS_FRANCE);
    self->lives = SLY_STARTING_LIVES;
    self->lastPowerUp = POWER_UP_NONE;
    ApplyVibrationSetting(self);
}

// Returns the sum of the bytes of a saved game from totalTime to its end.
s32 ChecksumGameProgress(GameProgress* progress)
{
    u8* byte = (u8*)&progress->totalTime;
    s32 sum = 0;
    for (s32 i = 0; i < (u8*)(progress + 1) - (u8*)&progress->totalTime; i++) {
        sum += *byte++;
    }
    return sum;
}

// Makes the level of a world file the one being played, and marks it and its episode visited. The
// load's flags (WorldLoadFlag) say what happens to the session: lives and charms start again (always
// after a game over), the last checkpoint's flag table comes back, or everything starts again;
// otherwise the flag table is cleared.
void EnterLevel(const DiscFileKey* worldKey, s32 flags)
{
    s32 id = GetLevelIdByKey(worldKey);
    s32 episodeIndex = id != LEVEL_NONE ? LEVEL_EPISODE(id) : 0;
    s32 levelIndex = id != LEVEL_NONE ? LEVEL_INDEX(id) : 0;
    g_currentEpisode = &g_saveData->episodes[episodeIndex];
    g_currentLevel = &g_currentEpisode->levels[levelIndex];
    if (g_saveData->lives < 0 || (flags & WORLD_LOAD_FLAG_RESET_LIVES) != 0) {
        ResetLivesAndCharms();
    } else if ((flags & WORLD_LOAD_FLAG_RESTORE_CHECKPOINT) != 0) {
        RestoreFlagTableSnapshot(&g_flagTable);
    } else if ((flags & WORLD_LOAD_FLAG_NEW_SESSION) != 0) {
        ResetGameSession();
    } else {
        ResetFlagTable(&g_flagTable);
    }
    g_previousEpisodeIndex = g_saveData->episodeIndex;
    g_saveData->episodeIndex = episodeIndex;
    g_saveData->levelIndex = levelIndex;
    g_currentEpisode->flags |= EPISODE_FLAG_VISITED;
    g_currentLevel->flags |= LEVEL_FLAG_VISITED;
}

// Adds to the time played in the game, the episode and the level.
void AddElapsedTime(f32 seconds)
{
    g_saveData->totalTime += seconds;
    g_currentEpisode->elapsedTime += seconds;
    g_currentLevel->elapsedTime += seconds;
}

// Returns the progress of the level with this id, or null for LEVEL_NONE.
LevelProgress* GetLevelProgress(s32 id)
{
    return id == LEVEL_NONE ? NULL : &g_saveData->episodes[LEVEL_EPISODE(id)].levels[LEVEL_INDEX(id)];
}

// Returns what has been done in the level with this id (LevelFlag bits).
s32 GetLevelProgressFlags(s32 id)
{
    LevelProgress* level = GetLevelProgress(id);
    return level ? level->flags : 0;
}

// Starts a new game session: a new saved game, with no save slot in use (so no autosave).
void ResetGameSession(void)
{
    ResetGameProgress(g_saveData);
    STORE_POINTER(&g_memoryCard.saveSlot, NULL);
    ClearCounter(&g_sprintSpeedUpCounter);
    ClearAssistController(&g_assistController);
    g_buttonCodeFlags = 0;
    g_previousEpisodeIndex = EPISODE_NONE;
    ResetLivesAndCharms();
}

// Resets Sly to his starting lives and no charms, and clears the flag table. A game over does this too.
void ResetLivesAndCharms(void)
{
    g_saveData->lives = SLY_STARTING_LIVES;
    g_saveData->luckyCharms = 0;
    ResetFlagTable(&g_flagTable);
}

// Starts a new game session at the front end's level.
void ResetGameSessionAndFade(void)
{
    ResetGameSession();
#ifdef VERSION_EU
    StartLevelFade(&g_frontEndLevelKey[g_languageIndex], OBJECT_ID_NONE, SCREEN_FADE_STYLE_QUICK);
#else
    StartLevelFade(&g_frontEndLevelKey, OBJECT_ID_NONE, SCREEN_FADE_STYLE_QUICK);
#endif
}

// Goes to the saved level. When the title screen stands in that very level and no time has been
// played, play goes on there instead, once no fade is running.
void ResumeAtSavedLevel(void)
{
    const DiscFileKey* key = GetLevelFileKey(GetCurrentLevelId());
    if (!key) {
#ifdef VERSION_EU
        key = &g_frontEndLevelKey[g_languageIndex];
#else
        key = &g_frontEndLevelKey;
#endif
    }
    ClearCounter(&g_sprintSpeedUpCounter);
    if (g_elementStack.resumeState != ELEMENT_STACK_TITLE || g_saveData->totalTime != 0.0f
        || !IsSameDiscFile(key, &g_worldLoadRequest.current)) {
        StartLevelFade(key, OBJECT_ID_NONE, SCREEN_FADE_STYLE_SLOW);
    } else if (g_elementStack.resumeState == ELEMENT_STACK_TITLE) {
        if (g_screenFade.mode == SCREEN_FADE_MODE_IDLE) {
            ApplyMusicOption(g_saveData->flags & GAME_FLAG_MUSIC_OFF);
            ApplySpeakersOption(g_saveData->flags & GAME_FLAG_SPEAKERS_MONO);
            Animation* animation = (Animation*)FindFirstObjectById(
                g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, TITLE_ANIMATION_ID, NULL);
            if (animation) {
                ListWalk walk(&animation->players);
                for (AnimationPlayer* player = NextInList<AnimationPlayer>(&walk); player;
                     player = NextInList<AnimationPlayer>(&walk)) {
                    StopAnimationPlayer(player);
                }
            }
            g_elementStack.resumeState = ELEMENT_STACK_NONE;
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
        }
    }
}

// The bosses, one in each episode but the prologue.
#define BOSS_COUNT 5

// Returns the completion percentage the pause menu shows: a point for each level visited and each of its
// goals done, the prologue's levels aside, and a point for each boss. 0 means that nothing is done, 100
// that everything is.
s32 ComputeCompletionPercent(GameProgress* progress)
{
    s32 total = 0;
    s32 done = 0;
    for (u32 i = 0; i < LEVEL_COUNT; i++) {
        const LevelDefinition* level = &g_levelDefinitions[i];
        s32 id = level->id;
        s32 episode = LEVEL_EPISODE(id);
        if (episode != EPISODE_PROLOGUE) {
            LevelProgress* reached = &progress->episodes[episode].levels[LEVEL_INDEX(id)];
            total++;
            done += reached->flags & LEVEL_FLAG_VISITED;
            for (s32 goal = LEVEL_FLAG_KEY; goal & (LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT); goal <<= 1) {
                if (level->goalFlags & goal) {
                    total++;
                    if (reached->flags & goal) {
                        done++;
                    }
                }
            }
        }
    }
    for (s32 i = 0; i < BOSS_COUNT; i++) {
        EpisodeProgress* episode = &progress->episodes[EPISODE_TIDE_OF_TERROR + i];
        total++;
        if (episode->flags & EPISODE_FLAG_BOSS_BEATEN) {
            done++;
        }
    }
    if (done == 0) {
        return 0;
    }
    if (done == total) {
        return 100;
    }
    return ClampInt(done * 100 / total, 1, 99);
}

void SetLuckyCharms(s32 charms)
{
    g_saveData->luckyCharms = charms;
}

// Returns whether a hit takes a lucky charm instead of a life.
s32 HasLuckyCharm()
{
    return g_saveData->luckyCharms > 0 || (g_buttonCodeFlags & BUTTON_CODE_FLAG_INFINITE_CHARMS);
}

// The first of the step sequences a level's progress keeps a played flag for, by object id.
#define PLAYED_FLAG_FIRST_ID SEQUENCE_LEVEL_INTRO

// Returns the played flag of a step sequence in a level's progress, or null when it keeps none for the id.
s32* GetSequencePlayedSlot(LevelProgress* self, s32 id)
{
    if (id < PLAYED_FLAG_FIRST_ID || id >= PLAYED_FLAG_FIRST_ID + PLAYED_FLAG_COUNT) return NULL;
    return &self->playedFlags[id - PLAYED_FLAG_FIRST_ID];
}

void ClearCounter(Counter* counter)
{
    FillMemory(counter, 0, sizeof(Counter));
}

void ResetCounter(Counter* counter)
{
    counter->count = 0;
}

// Adds one and returns the new count.
s32 IncrementCounter(Counter* counter)
{
    return ++counter->count;
}

void DecrementCounter(Counter* counter)
{
    counter->count--;
}

// Returns the vault rewards Sly has and can use in this world.
s32 GetUsableVaultRewards()
{
    return g_saveData->vaultRewards & g_currentWorld->allowedVaultRewards;
}

// Finds the blueprints of the episode being played (VaultReward), 0 for an episode that has none.
void GetEpisodeBlueprintsReward(u32* out)
{
    s32 reward;
    switch (g_saveData->episodeIndex) {
    case EPISODE_FIRE_IN_THE_SKY: reward = VAULT_REWARD_BLUEPRINTS_4; break;
    case EPISODE_TIDE_OF_TERROR: reward = VAULT_REWARD_BLUEPRINTS_1; break;
    case EPISODE_SUNSET_SNAKE_EYES: reward = VAULT_REWARD_BLUEPRINTS_2; break;
    case EPISODE_VICIOUS_VOODOO: reward = VAULT_REWARD_BLUEPRINTS_3; break;
    case EPISODE_PROLOGUE:
    case EPISODE_COLD_HEART_OF_HATE: reward = 0; break;
    }
    if (out) *out = reward;
}

// The most lucky charms Sly can wear: a silver one, then a gold one over it.
#define SLY_MAX_LUCKY_CHARMS 2

s32 GetMaxLuckyCharms(void)
{
    return SLY_MAX_LUCKY_CHARMS;
}

// Takes a life when Sly dies or Murray is defeated, and restarts play: a hub reloads where Sly arrived in it, even on
// the last life; elsewhere the level restarts at the last signal repeater reached, or at its start; and when no
// life is left the pause menu asks whether to try again. Each death raises the level's assist level.
void LoseLife(void)
{
    g_saveData->lives--;
    PopActiveSequenceElement(g_currentWorld);
    StopLockedStreamVoice();
    if (g_saveData->levelIndex == LEVEL_INDEX_HUB) {
        FadeRequest reload;
        reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
        reload.key = &g_worldLoadRequest.current;
        reload.arrivalPointId = g_worldLoadRequest.arrivalPointId;
        reload.arrivalScopeId = g_worldLoadRequest.arrivalScopeId;
        reload.flags = WORLD_LOAD_FLAG_SHOW_LIVES;
        StartScreenFade(&g_screenFade, &reload, SCREEN_FADE_STYLE_SLOW);
    } else if (g_saveData->lives >= 0) {
        ReloadLevelFromCheckpoint(&g_flagTable);
    } else {
        SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_GAME_OVER);
    }
    RaiseAssistForFailure(&g_assistController, 1.0f);
}
