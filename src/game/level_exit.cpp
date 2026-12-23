// SPDX-License-Identifier: CC0-1.0
// The level exits (level_exit.h), which take the player to another level when he enters them, and leaving a level
// from the pause menu.
#include "common.h"
#include "object_motion.h"
#include "animation.h"
#include "camera.h"
#include "class_id.h"
#include "game_progress.h"
#include "level_exit.h"
#include "level_data_ids.h"
#include "libm.h"
#include "object_finder.h"
#include "scalar_math.h"
#include "binocucom.h"
#include "screen_element.h"
#include "sprint_caption.h"
#include "screen_fade.h"
#include "player.h"
#include "vu0.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/volume_tree.h"
#include "functions/world_load.h"
#include "functions/sprint_commentary.h"
#include "functions/object_finder.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/level_exit.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/object_loading.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/screen_fade.h"
#include "functions/controllable.h"
#include "functions/world.h"
#include "functions/world_builtins.h"

// The most objects of a class looked at in a level (GatherObjectsOfClass).
#define GATHER_CAPACITY 64

LevelExit* FindDefaultLevelExit(void)
{
    LevelExit* exits[GATHER_CAPACITY];
    LevelExit* found = NULL;
    // Bug: as in FindArrivalPoint (arrival_point.cpp), more than GATHER_CAPACITY exits are written past the array's end.
    s32 count = GatherObjectsOfClass(g_currentWorld, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_TRUE_COUNT, CLASS_LEVEL_EXIT, NULL,
                                     sizeof(exits), exits);
    count = MinInt(count, GATHER_CAPACITY);
    for (s32 i = 0; i < count; i++) {
        if (exits[i]->isDefaultExit != 0) {
            found = exits[i];
            break;
        }
    }
    return found;
}

// Leaves the level for the one above it (the pause menu's Exit Level): a level for its hub, by the level's
// default exit, whose animations can be skipped; an episode's intro for the hub, or for the hideout while the hub
// has not been visited; and the last episode for the hideout. A level with no default exit starts again.
void BeginLevelExit(s32 skipAnimations, s32 fadeStyle)
{
    GameProgress* progress = g_saveData;
    if (progress->episodeIndex == EPISODE_LAST
        || (progress->levelIndex == LEVEL_INDEX_INTRO
            && (g_currentEpisode->levels[LEVEL_INDEX_HUB].flags & LEVEL_FLAG_VISITED) == 0)) {
#ifdef VERSION_EU
        StartLevelFade(&g_hideoutLevelKey[g_languageIndex], OBJECT_ID_NONE, fadeStyle);
#else
        StartLevelFade(&g_hideoutLevelKey, OBJECT_ID_NONE, fadeStyle);
#endif
    } else if (progress->levelIndex == LEVEL_INDEX_INTRO) {
        const DiscFileKey* hubKey = GetLevelFileKey(LEVEL_ID(progress->episodeIndex, LEVEL_INDEX_HUB));
        StartLevelFade(hubKey, HUB_ARRIVAL_FROM_INTRO, fadeStyle);
    } else {
        LevelExit* defaultExit = FindDefaultLevelExit();
        if (defaultExit) {
            if (skipAnimations != 0) {
                defaultExit->animationCount = 0;
            }
            TakeLevelExit(defaultExit);
        } else {
            FadeRequest reload;
            reload.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            reload.key = &g_worldLoadRequest.current;
            reload.arrivalPointId = OBJECT_ID_NONE;
            reload.arrivalScopeId = OBJECT_ID_NONE;
            reload.flags = 0;
            StartScreenFade(&g_screenFade, &reload, fadeStyle);
        }
    }
}

void LoadLevelExit(LevelExit* self, BufferedStream* stream)
{
    ReadOptionalDiscFileKey(stream, &self->destinationKey);
    ReadOptionalDiscFileKey(stream, &self->keyFoundDestinationKey);
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    RecomputeObjectFrame(self);
    self->state = LEVEL_EXIT_STATE_STARTED_INSIDE;
    ReadVolumeTree(stream, &self->facePlaneCount, &self->facePlanes, &self->faceTreeNodeCount, &self->faceTree);
    ReadPropertyRecords(self, stream);
    self->animationCount = ReadStreamS16(stream);
    self->animations = (Animation**)AllocateFrontMemory(self->animationCount * sizeof(Animation*));
    for (s32 i = 0; i < self->animationCount; i++) {
        s32 classId = ReadStreamS16(stream);
        s32 id = ReadStreamS16(stream);
        s32 scriptId = ReadStreamS16(stream);
        BaseObject* animation = CreateObject(classId, self->world, self->parent, id, scriptId);
        self->animations[i] = (Animation*)animation;
        animation->desc->load(animation, stream);
        animation->desc->removeFromParent(animation);
    }
}

void StartLevelExit(LevelExit* self)
{
    StartPlacedObject(self);
    for (s32 i = 0; i < self->animationCount; i++) {
        if (self->animations[i]->desc->postLoad) {
            self->animations[i]->desc->postLoad(self->animations[i]);
        }
        self->animations[i]->desc->start(self->animations[i]);
    }
    // Without its key the exit is not there, nor is anything it is part of.
    if (self->requiresKey != 0 && (g_currentLevel->flags & LEVEL_FLAG_KEY) == 0) {
        BaseObject* root = self;
        while (root->parent) {
            root = root->parent;
        }
        root->desc->removeFromParent(root);
    }
}

void SetLevelExitState(LevelExit* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    if (self->state == LEVEL_EXIT_STATE_ANNOUNCING && state != LEVEL_EXIT_STATE_LEAVING) {
        g_locationCaption.vt->hide(&g_locationCaption);
    }
    if (state == LEVEL_EXIT_STATE_LEAVING) {
        // Keep it running, and the controls from the player, until the level is gone.
        self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
        AcquirePadSelectFlag(self->world);
    }
    self->state = state;
    self->stateStartTime = g_gameClock.time;
}

// The player takes an exit. If a Master Thief Sprint is under way and this is its finish, the sprint is won and he
// stays; otherwise the sprint is lost and he leaves.
void TakeLevelExit(LevelExit* self)
{
    BaseObject* player = GetActiveControllable();
    s32 animationFades = 0;
    if (g_sprintCaption.state == SPRINT_CAPTION_STATE_RUNNING
        && (self->finishesSprint != 0 || self->requiresKey != 0
            || (g_saveData->levelIndex == LEVEL_INDEX_INTRO && (u8)GetLevelIdByKey(self->destinationKey) == LEVEL_INDEX_HUB))) {
        FinishSprint(&g_sprintCaption);
        SetLevelExitState(self, LEVEL_EXIT_STATE_FINISHED);
    } else {
        if (g_sprintCaption.state >= SPRINT_CAPTION_STATE_RUNNING) {
            SetSprintCaptionState(&g_sprintCaption, SPRINT_CAPTION_STATE_LEFT_LEVEL);
        }
        if (self->usesDefaultExit != 0) {
            BeginLevelExit(1, self->exitFadeStyle);
            SetLevelExitState(self, LEVEL_EXIT_STATE_STARTED_INSIDE);
            return;
        }
        // The exit's animations take the camera, unless he leaves in a turret, which keeps it.
        if (!player || !IsObjectOfKind(player, CLASS_TURRET)) {
            RemoveCameraControllers(g_camera, CAMERA_MATCH_CONTROLLER, 0, &g_camera->targetController, NULL, NULL);
        }
        SetLevelExitState(self, LEVEL_EXIT_STATE_LEAVING);
        for (s32 i = 0; i < self->animationCount; i++) {
            Animation* animation = self->animations[i];
            CreateAnimationPlayerForObject(animation, NULL, 0.0f, 1.0f, 0, NULL);
            animationFades = animationFades != 0 || HasAnimationScreenFade(animation);
        }
        if (animationFades == 0) {
            if (self->fadeDelay > 0.0f) {
                self->fadeTime = g_gameClock.time + self->fadeDelay;
            } else if (self->animationCount > 0) {
                self->fadeTime = g_gameClock.time + self->animations[0]->length;
            } else {
                self->fadeTime = g_gameClock.time;
            }
        }
    }
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
}

// Fades out and loads the exit's destination.
void StartLevelExitFade(LevelExit* self)
{
    FadeRequest request;
    s32 keyFound = 0;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    switch (self->keySource) {
    case LEVEL_EXIT_KEY_OF_DESTINATION:
        keyFound = (GetLevelProgressFlags(GetLevelIdByKey(self->destinationKey)) & LEVEL_FLAG_KEY) != 0;
        break;
    case LEVEL_EXIT_KEY_OF_CURRENT_LEVEL:
        keyFound = (g_currentLevel->flags & LEVEL_FLAG_KEY) != 0;
        break;
    }
    if (keyFound) {
        request.key = self->keyFoundDestinationKey;
        request.arrivalPointId = self->keyFoundArrivalPointId;
    } else {
        request.key = self->destinationKey;
        request.arrivalPointId = self->arrivalPointId;
    }
    request.arrivalScopeId = OBJECT_ID_NONE;
    request.flags = 0;
    StartScreenFade(&g_screenFade, &request, self->exitFadeStyle);
}

// An exit's destination is announced while the player is within these distances of it, along the ground and in
// height, once a sphere of this radius around the exit is in view.
#define EXIT_NEAR_DISTANCE 1000.0f
#define EXIT_NEAR_HEIGHT 300.0f
#define EXIT_VIEW_RADIUS 100.0f

void UpdateLevelExit(LevelExit* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    switch (self->state) {
    case LEVEL_EXIT_STATE_LEAVING:
        if (self->fadeTime > 0.0f && self->fadeTime < g_gameClock.time) {
            StartLevelExitFade(self);
            self->fadeTime = 0.0f;
        }
        return;
    case LEVEL_EXIT_STATE_ANNOUNCING:
        if (g_warpMenu.open == 0) {
            // The pause menu and the Binocucom's texts are in the caption's place.
            if (g_pauseMenuElement.open != 0 || g_binocucomScreen.state == BINOCUCOM_STATE_LOOK
                || g_binocucomScreen.state == BINOCUCOM_STATE_CONVERSATION
                || (g_binocucomScreen.state == BINOCUCOM_STATE_FRAMED_CAPTION && g_binocucomScreen.text[0] != 0)) {
                g_locationCaption.vt->hide(&g_locationCaption);
            } else {
                SetScreenElementHoldTime(&g_locationCaption, 0.0f);
                SetElementTextToLevelId(&g_locationCaption, GetLevelIdByKey(self->destinationKey));
                g_locationCaption.announcing = 0;
                g_locationCaption.vt->show(&g_locationCaption);
            }
        }
        break;
    case LEVEL_EXIT_STATE_STARTED_INSIDE:
    case LEVEL_EXIT_STATE_STEPPED_OUT:
    case LEVEL_EXIT_STATE_ARMED:
        break;
    default:
        return;
    }
    Collider* player = GetActiveControllable();
    if (!player) {
        return;
    }
    Vec4 local;
    TransformPointBetweenFrames(NULL, self, &player->worldPos, &local);
    s32 inside = IsPointInsideFaceTree(self->faceTree, &local);
    s32 near = inside == 0 && self->announcesDestination != 0 && fabsf(local.z) < EXIT_NEAR_HEIGHT
        && Vu0::ToFloat(Vu0::LengthXY(Vu0::Q(local))) <= EXIT_NEAR_DISTANCE;
    switch (self->state) {
    case LEVEL_EXIT_STATE_ARMED:
        if (inside != 0) {
            TakeLevelExit(self);
        } else if (near != 0) {
            // Announce it once it is in view, unless another caption is still there.
            if (g_locationCaption.mode == SCREEN_ELEMENT_MODE_HIDDEN) {
                Camera* camera = g_camera;
                u128 fromCamera = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position));
                if (IsSphereInFrustum(camera, fromCamera, EXIT_VIEW_RADIUS)) {
                    SetLevelExitState(self, LEVEL_EXIT_STATE_ANNOUNCING);
                }
            }
        }
        break;
    case LEVEL_EXIT_STATE_ANNOUNCING:
        if (inside != 0) {
            TakeLevelExit(self);
        } else if (near == 0) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_ARMED);
        }
        break;
    case LEVEL_EXIT_STATE_STEPPED_OUT:
        if (inside != 0) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_STARTED_INSIDE);
        } else if (self->armDelay < g_gameClock.time - self->stateStartTime) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_ARMED);
        }
        break;
    case LEVEL_EXIT_STATE_STARTED_INSIDE:
        if (inside == 0) {
            SetLevelExitState(self, LEVEL_EXIT_STATE_STEPPED_OUT);
        }
        break;
    }
}
