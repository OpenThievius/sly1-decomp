// SPDX-License-Identifier: CC0-1.0
// What scripts call on the world and the save: the world's light, sound level and brightness, the progress and saved
// values of levels, the lives and lucky charms, the assist level, the pad, the letterbox and the pause menu. Also the
// object that shows its screen elements.
#include "common.h"
#include "unaligned_word.h"
#include "sound_volume_channel.h"
#include "class_id.h"
#include "pad_record.h"
#include "sound_level.h"
#include "pause_menu.h"
#include "pause_menu_page.h"
#include "step_sequence.h"
#include "world.h"
#include "game_progress.h"
#include "functions/iop_commands.h"
#include "functions/pad_input.h"
#include "functions/screen_element.h"
#include "functions/pickup.h"
#include "functions/game_progress.h"
#include "functions/assist_controller.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "state_walker.h"
#include "functions/sound_system.h"
#include "functions/pause_menu.h"
#include "functions/light_groups.h"
#include "functions/render_frame.h"
#include "functions/world.h"
#include "functions/world_builtins.h"

// Sets the light every surface gets in its middle tone, and has the cached lighting collected again.
void SetWorldAmbientMidLevel(World* self, f32 level)
{
    self->ambientMidLevel = level;
    g_lightingChangeFrame = g_frameCount;
}

// The same for the dark tone.
void SetWorldAmbientDarkLevel(World* self, f32 level)
{
    self->ambientDarkLevel = level;
    g_lightingChangeFrame = g_frameCount;
}

// Sets the sound level, in place of the one the pushed levels give, at once and with the music at its
// full volume.
void SetWorldSoundLevel(World* self, f32 level)
{
    self->soundLevel = level;
    g_previousSoundLevel = SOUND_LEVEL_SETTLED;
    SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, 1.0f);
    SendIopSoundLevel((s32)(self->soundLevel + 0.5f));
}

// Script built-in: whether the level with the id has been visited.
s32 IsLevelVisited(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_VISITED;
}

// Script built-in: whether the treasure key of the level with the id has been found.
s32 IsKeyFound(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_KEY;
}

// Script built-in: whether the vault of the level with the id has been opened.
s32 IsVaultOpened(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_VAULT;
}

// Script built-in: whether the Master Thief Sprint of the level with the id has been beaten.
s32 IsSprintBeaten(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_SPRINT;
}

// Returns whether a goal of a level is unlocked: the level has it (has: its goals), and the goals it needs are done.
// Bug: looks at what is done in the current level, not in the one whose goals has holds.
static inline s32 IsGoalUnlocked(u32 has, u32 goal, u32 needed)
{
    return (has & goal) && (needed & g_currentLevel->flags) == needed;
}

// Script built-in: whether the key of the level with the id is unlocked. A level's goals come in order: the
// visit, the key, the vault and the Master Thief Sprint; one is unlocked once every earlier goal the
// level has is done.
s32 IsKeyUnlocked(void* unused, s32 levelId)
{
    u32 has = GetLevelGoals(levelId);
    return IsGoalUnlocked(has, LEVEL_FLAG_KEY, LEVEL_FLAG_VISITED);
}

// Script built-in: whether the vault of the level with the id is unlocked.
s32 IsVaultUnlocked(void* unused, s32 levelId)
{
    u32 has = GetLevelGoals(levelId);
    return IsGoalUnlocked(has, LEVEL_FLAG_VAULT, has & (LEVEL_FLAG_VISITED | LEVEL_FLAG_KEY));
}

// Script built-in: whether the Master Thief Sprint of the level with the id is unlocked.
s32 IsSprintUnlocked(void* unused, s32 levelId)
{
    u32 has = GetLevelGoals(levelId);
    return IsGoalUnlocked(has, LEVEL_FLAG_SPRINT, has & (LEVEL_FLAG_VISITED | LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT));
}

// Script built-in: keeps a value under a key in a level's record of the save. A level has room for
// four keys; a value under a fifth is dropped.
void SetLevelSavedValue(void* unused, s32 levelId, s32 key, s32 value)
{
    LevelProgress* record = GetLevelProgress(levelId);
    if (record) {
        LevelSavedValue* found = NULL;
        for (u32 i = 0; i < LEVEL_SAVED_VALUE_COUNT; i++) {
            LevelSavedValue* slot = &record->savedValues[i];
            if (!found && slot->key == 0) {
                found = slot;
                continue;
            }
            if (slot->key == key) {
                found = slot;
                break;
            }
        }
        if (found) {
            found->key = key;
            found->value = value;
        }
    }
}

// Script built-in: the value SetLevelSavedValue kept under a key, or 0.
s32 GetLevelSavedValue(void* unused, s32 levelId, s32 key)
{
    LevelProgress* record = GetLevelProgress(levelId);
    if (record) {
        for (u32 i = 0; i < LEVEL_SAVED_VALUE_COUNT; i++) {
            LevelSavedValue* slot = &record->savedValues[i];
            if (slot->key == key) {
                return slot->value;
            }
        }
    }
    return 0;
}

// Script built-in: whether the episode has been visited (one of its levels entered).
s32 IsEpisodeVisited(void* unused, s32 episode)
{
    return g_saveData->episodes[episode].flags & EPISODE_FLAG_VISITED;
}

// Script built-in: whether the episode's boss is beaten.
s32 IsBossBeaten(void* unused, s32 episode)
{
    return g_saveData->episodes[episode].flags & EPISODE_FLAG_BOSS_BEATEN;
}

// Script built-in: the save's completion percentage.
s32 GetSaveCompletionPercent(void* unused)
{
    return ComputeCompletionPercent(g_saveData);
}

// Script built-in: scatters a random number of coins around a point.
void ScatterRandomCoins(void* unused, s32 minCount, s32 maxCount, Vec4* center)
{
    s32 count = RandomIntInRange(minCount, maxCount);
    if (count != 0) {
        ScatterPickups(g_currentWorld, CLASS_COIN_PICKUP, center, count, NULL);
    }
}

// Script built-in: sets the current level's assist level.
void SetAssistLevelBuiltin(f32 level)
{
    SetAssistLevel(&g_assistController, level);
}

// Script built-in: the current level's assist level.
void GetAssistLevelBuiltin(void* unused, f32* out)
{
    *out = g_currentLevel->assistLevel;
}

// Script built-in: sets the current level's extra-life meter, clamped to 0..1.
void SetExtraLifeMeter(void* unused, f32 level)
{
    g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, level);
}

// Script built-in: the current level's extra-life meter.
void GetExtraLifeMeter(void* unused, f32* out)
{
    *out = g_currentLevel->extraLifeMeter;
}

// Takes a hold on PAD_SELECT_SCENE, which while held takes the pad from the controlled object, the
// camera and the pause, as during a cutscene.
void AcquirePadSelectFlag(World* self)
{
    if (++self->padSelectHolds == 1) {
        SetPadSelectFlags(PAD_SELECT_SCENE);
    }
}

// Drops a hold on PAD_SELECT_SCENE.
void ReleasePadSelectFlag(World* self)
{
    if (--self->padSelectHolds == 0) {
        ClearPadSelectFlags(PAD_SELECT_SCENE);
    }
}

// Whether anything holds PAD_SELECT_SCENE: guards then do not see Sly and hits do not count.
s32 IsPadSelectFlagHeld(World* self)
{
    return self->padSelectHolds > 0;
}

// Script built-in: whether there is a streamed voice.
void GetStreamVoicePresent(void* unused, s32* out)
{
    *out = HasStreamVoice();
}

// Sets the world's brightness at once.
void SetWorldBrightness(World* self, f32 brightness)
{
    self->brightnessTarget = brightness;
    self->brightness = brightness;
}

// Fades the world's brightness to a new level.
void SetWorldBrightnessTarget(World* self, f32 brightness)
{
    self->brightnessTarget = brightness;
}

// Ends the active step sequence when it is a framed caption or a cutscene, by popping its screen. A
// conversation's screen is the player's own to pop (ControlPlayer).
void PopActiveSequenceElement(World* world)
{
    StepSequence* sequence = g_binocucomScreen.sequence;
    if (sequence && sequence->state != SEQUENCE_STATE_CLOSING
        && (sequence->mode == SEQUENCE_MODE_FRAMED_CAPTION || sequence->mode == SEQUENCE_MODE_CUTSCENE)) {
        PopStackElement(&g_elementStack);
    }
}

// Script built-in: shows a page of the pause menu whose answer goes to a state walker.
void ShowPauseMenuPageForWalker(void* unused, s32 page, StateWalker* walker)
{
    PauseMenu* menu = &g_pauseMenuElement;
    STORE_POINTER(&menu->walker, walker);
    SetPauseMenuLayerPage(menu, PAUSE_MENU_LAYER_MENU, page);
}

// Takes a hold on the letterbox bars, which show while anything holds them.
void ShowLetterbox(World* self)
{
    if (++self->letterboxHolds == 1) {
        SetScreenElementHoldTime(&g_letterboxElement, 0.0f);
        g_letterboxElement.vt->show(&g_letterboxElement);
    }
}

// Drops a hold on the letterbox bars.
void HideLetterbox(World* self)
{
    if (--self->letterboxHolds == 0) {
        g_letterboxElement.vt->hide(&g_letterboxElement);
    }
}

// Script built-in: pushes a sound level.
SoundLevelEntry* PushSoundLevelBuiltin(World* self, s32 level)
{
    return PushSoundLevel(level);
}

// Script built-in: removes a sound level PushSoundLevelBuiltin returned.
void RemoveSoundLevelBuiltin(World* self, SoundLevelEntry* entry)
{
    ReleaseSoundLevelGradually(entry);
}

// Has an object show its screen elements from now on, in place of the last one.
void SetWorldHudOwner(World* self, PlacedObject* owner)
{
    self->hudOwner = owner;
}

// Has the object whose turn it is show its screen elements, each frame.
void UpdateWorldHud(World* self)
{
    PlacedObject* owner = self->hudOwner;
    if (owner) {
        PlacedObjectFn showScreenElements = owner->descriptor()->showScreenElements;
        if (showScreenElements) {
            showScreenElements(owner);
        }
    }
}

// Lets Sly use a vault reward in this level again; rewardBit is the number of its VaultReward bit.
void AllowWorldVaultReward(World* self, s32 rewardBit)
{
    self->allowedVaultRewards |= 1 << rewardBit;
}

// Keeps Sly from using a vault reward in this level.
void DisallowWorldVaultReward(World* self, s32 rewardBit)
{
    self->allowedVaultRewards &= ~(1 << rewardBit);
}

// Script property: the lucky charms Sly wears.
void GetSavedLuckyCharms(void* unused, s32* out)
{
    *out = g_saveData->luckyCharms;
}

// Script property: the lives Sly has.
void GetSavedLives(void* unused, s32* out)
{
    *out = g_saveData->lives;
}
