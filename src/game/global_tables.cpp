// SPDX-License-Identifier: CC0-1.0
// A file of data only: tables code all over the game reads, the sound table, the class
// descriptors by class id, the checksum table of the disc check, keys, the level table, unit
// vectors. Named after what it holds.
#include "common.h"
#include "class_descriptor.h"
#include "anim_curve.h"
#include "level_info.h"
#include "key_record.h"
#include "screen_element.h"
#include "level_entry.h"
#include "sound_entry.h"
#include "attachment.h"
#include "math_constants.h"
#include "game_progress.h"

// The sector the disc check reads and the checksum it expects of it: each version's disc has its
// own.
#ifdef VERSION_EU
#include "pal_text.h"
#define DISC_CHECK_SECTOR 0x15C8AE
#define DISC_CHECK_EXPECTED_CRC 0xE7802533
#else
#define DISC_CHECK_SECTOR 0x14E0EF
#define DISC_CHECK_EXPECTED_CRC 0x2E774159
#endif

extern const ClassHead g_classRoot;
extern const ClassDescriptor<28> g_objectClass;
extern const ClassDescriptor<48> g_placedObjectClass;
extern const ClassDescriptor<86> g_colliderClass;
extern const ClassDescriptor<28> g_pathCurveObjectClass;
extern const ClassDescriptor<28> g_pointObjectClass;
extern const ClassDescriptor<28> g_textPointObjectClass;
extern const ClassDescriptor<28> g_transformObjectClass;
extern const ClassDescriptor<28> g_arrivalPointClass;
extern const ClassDescriptor<48> g_levelExitClass;
extern const ClassDescriptor<48> g_lookupObjectClass;
extern const ClassDescriptor<48> g_coneVolumeClass;
extern const ClassDescriptor<124> g_switchedColliderClass;
extern const ClassDescriptor<28> g_coloredTriangleSetClass;
extern const ClassDescriptor<72> g_liquidVolumeClass;
extern const ClassDescriptor<48> g_cameraZoneClass;
extern const ClassDescriptor<74> g_maskedColliderClass;
extern const ClassDescriptor<72> g_timedStateClass;
extern const ClassDescriptor<74> g_playerFlaggedColliderClass;
extern const ClassDescriptor<74> g_massScalingColliderClass;
extern const ClassDescriptor<74> g_latchedSwitchColliderClass;
extern const ClassDescriptor<72> g_triggerVolumeClass;
extern const ClassDescriptor<72> g_switchClass;
extern const ClassDescriptor<28> g_idLookupObjectClass;
extern const ClassDescriptor<48> g_unnamedClass4F;
extern const ClassDescriptor<72> g_unnamedClass2B;
extern const ClassDescriptor<28> g_valueListObjectClass;
extern const ClassDescriptor<28> g_unnamedClass85;
extern const ClassDescriptor<28> g_animationClass;
extern const ClassDescriptor<28> g_blendAnimationClass;
extern const ClassDescriptor<28> g_stateGraphClass;
extern const ClassHead g_stateWalkerMethods;
extern const ClassDescriptor<72> g_drawForwardingColliderClass;
extern const ClassDescriptor<48> g_drawForwardingObjectClass;
extern const ClassDescriptor<72> g_effectOwnerClass;
extern const ClassDescriptor<48> g_particleSystemClass;
extern const ClassDescriptor<48> g_effectSpawnerClass;
extern const ClassDescriptor<28> g_memberObjectClass;
extern const ClassDescriptor<28> g_groupMembersClass;
extern const ClassDescriptor<28> g_recordMemberClass;
extern const ClassDescriptor<28> g_holdingMemberClass;
extern const ClassDescriptor<48> g_objectGroupClass;
extern const ClassDescriptor<48> g_stepSequenceClass;
extern const ClassDescriptor<28> g_targetCurveClass;
extern const ClassDescriptor<28> g_targetPointClass;
extern const ClassDescriptor<72> g_listedCollisionPartClass;
extern const ClassDescriptor<28> g_aimBlendGridClass;
extern const ClassDescriptor<88> g_turningColliderClass;
extern const ClassDescriptor<74> g_alarmBoxClass;
extern const ClassDescriptor<72> g_alarmClass;
extern const ClassDescriptor<78> g_securityDeviceClass;
extern const ClassDescriptor<78> g_laserClass;
extern const ClassDescriptor<78> g_searchlightClass;
extern const ClassDescriptor<78> g_floorSensorClass;
extern const ClassDescriptor<28> g_aimSpotClass;
extern const ClassDescriptor<28> g_hookSpotClass;
extern const ClassDescriptor<28> g_climbableClass;
extern const ClassDescriptor<72> g_idFilterObjectClass;
extern const ClassDescriptor<48> g_chainLinkClass;
extern const ClassDescriptor<72> g_explosiveClass;
extern const ClassDescriptor<28> g_entryQueueClass;
extern const ClassDescriptor<88> g_playerClass;
extern const ClassDescriptor<28> g_targetFindingPointClass;
extern const ClassDescriptor<72> g_explosiveHatClass;
extern const ClassDescriptor<72> g_decoyClass;
extern const ClassDescriptor<28> g_guardSquadClass;
extern const ClassDescriptor<100> g_agentClass;
extern const ClassDescriptor<100> g_coneAgentClass;
extern const ClassDescriptor<100> g_flashlightAgentClass;
extern const ClassDescriptor<72> g_contactTrackerClass;
extern const ClassDescriptor<72> g_overlapTrackerClass;
extern const ClassDescriptor<28> g_flagShapeObjectClass;
extern const ClassDescriptor<72> g_signalRepeaterClass;
extern const ClassDescriptor<28> g_pointGraphObjectClass;
extern const ClassDescriptor<48> g_cameraPositionedObjectClass;
extern const ClassDescriptor<72> g_objectCyclerClass;
extern const ClassDescriptor<48> g_pickupClass;
extern const ClassDescriptor<48> g_coinPickupClass;
extern const ClassDescriptor<48> g_luckyCharmPickupClass;
extern const ClassDescriptor<48> g_treasureKeyClass;
extern const ClassDescriptor<48> g_sprintHourglassClass;
extern const ClassDescriptor<48> g_extraLifePickupClass;
extern const ClassDescriptor<48> g_nitroPickupClass;
extern const ClassDescriptor<76> g_objectSetClass;
extern const ClassDescriptor<76> g_flaggedObjectSetClass;
extern const ClassDescriptor<76> g_clueBottleClass;
extern const ClassDescriptor<48> g_stateWalkerObjectClass;
extern const ClassDescriptor<48> g_stateWalkerGroupClass;
extern const ClassDescriptor<84> g_vaultClass;
extern const ClassDescriptor<28> g_ratHoleClass;
extern const ClassDescriptor<72> g_ratClass;
extern const ClassDescriptor<48> g_chestHuntManagerClass;
extern const ClassDescriptor<84> g_submarineClass;
extern const ClassDescriptor<72> g_crabClass;
extern const ClassDescriptor<72> g_treasureChestClass;
extern const ClassDescriptor<72> g_soundStateObjectClass;
extern const ClassDescriptor<72> g_objectCreatorClass;
extern const ClassDescriptor<72> g_pooledObjectClass;
extern const ClassDescriptor<74> g_pooledHolderClass;
extern const ClassDescriptor<48> g_scalingVolumeClass;
extern const ClassDescriptor<74> g_contactListObjectClass;
extern const ClassDescriptor<74> g_contactListObjectWithoutGravityClass;
extern const ClassDescriptor<74> g_timedContactListObjectClass;
extern const ClassDescriptor<36> g_objectPoolClass;
extern const ClassDescriptor<72> g_scaledOffsetObjectClass;
extern const ClassDescriptor<48> g_textureRenderObjectClass;
extern const ClassDescriptor<48> g_patrolStopClass;
extern const ClassDescriptor<100> g_raleighBossClass;
extern const ClassDescriptor<100> g_muggshotBossClass;
extern const ClassDescriptor<100> g_pandaKingBossClass;
extern const ClassDescriptor<84> g_mzRubyDodgeColliderClass;
extern const ClassDescriptor<100> g_mzRubyBossClass;
extern const ClassDescriptor<28> g_mzRubyTimelineClass;
extern const ClassDescriptor<48> g_entryTableObjectClass;
extern const ClassDescriptor<72> g_followableObjectClass;
extern const ClassDescriptor<72> g_targetFollowerClass;
extern const ClassDescriptor<28> g_spirePointClass;
extern const ClassDescriptor<28> g_railClass;
extern const ClassDescriptor<28> g_perchCurveClass;
extern const ClassDescriptor<28> g_oscillatorClass;
extern const ClassDescriptor<88> g_hoverBlasterClass;
extern const ClassDescriptor<84> g_turretClass;
extern const ClassDescriptor<100> g_seekingAgentClass;
extern const ClassDescriptor<84> g_swampSkiffClass;
extern const ClassDescriptor<100> g_piranhaAgentClass;
extern const ClassDescriptor<72> g_tikiTorchClass;
extern const ClassDescriptor<72> g_contactlessColliderClass;
extern const ClassDescriptor<100> g_worldListedAgentClass;
extern const ClassDescriptor<100> g_chickenAgentClass;
extern const ClassDescriptor<100> g_bombRoosterAgentClass;
extern const ClassDescriptor<48> g_chickenHuntManagerClass;
extern const ClassDescriptor<84> g_pathFollowerClass;
extern const ClassDescriptor<84> g_jetpackClass;
extern const ClassDescriptor<72> g_clockwerkBossClass;
extern const ClassDescriptor<72> g_clockwerkHeadClass;
extern const ClassDescriptor<74> g_fireSlugClass;
extern const ClassDescriptor<84> g_turretVanClass;
extern const ClassDescriptor<28> g_colorFadeClass;
extern const ClassDescriptor<84> g_hackingAvatarClass;
extern const ClassDescriptor<72> g_modelPartColliderClass;
extern const ClassDescriptor<48> g_idLinkedObjectClass;
extern const ClassDescriptor<48> g_warpPageClass;
extern const ClassDescriptor<48> g_souvenirDisplayClass;
extern const ClassDescriptor<48> g_hideoutClass;
extern const ClassDescriptor<48> g_codeChecksumClass;
extern const ClassDescriptor<28> g_worldClass;
extern const ClassDescriptor<28> g_cameraClass;
extern const char g_levelNameSplash[8];
extern const char g_levelNameParisFrance[16];
extern const char g_levelNameTheHideout[16];
extern const char g_levelNameAStealthyApproach[24];
extern const char g_levelNameProwlingTheGrounds[24];
extern const char g_levelNameHighClassHeist[24];
extern const char g_levelNameIntoTheMachine[24];
extern const char g_levelNameACunningDisguise[24];
extern const char g_levelNameTheFireDownBelow[24];
extern const char g_levelNameTreasureInTheDepths[24];
extern const char g_levelNameTheGunboatGraveyard[24];
extern const char g_levelNameTheEyeOfTheStorm[24];
extern const char g_levelNameARockyStart[16];
extern const char g_levelNameMuggshotsTurf[16];
extern const char g_levelNameBoneyardCasino[16];
extern const char g_levelNameMurraysBigGamble[24];
extern const char g_levelNameAtTheDogTrack[24];
extern const char g_levelNameTwoToTango[16];
extern const char g_levelNameStraightToTheTop[24];
extern const char g_levelNameBackAlleyHeist[24];
extern const char g_levelNameLastCall[16];
extern const char g_levelNameTheDreadSwampPath[24];
extern const char g_levelNameTheSwampsDarkCenter[24];
extern const char g_levelNameTheLairOfTheBeast[24];
extern const char g_levelNameAGraveUndertaking[24];
extern const char g_levelNamePiranhaLake[16];
extern const char g_levelNameDescentIntoDanger[24];
extern const char g_levelNameAGhastlyVoyage[24];
extern const char g_levelNameDownHomeCooking[24];
extern const char g_levelNameADeadlyDance[16];
extern const char g_levelNameAPerilousAscent[24];
extern const char g_levelNameInsideTheStronghold[24];
extern const char g_levelNameFlamingTempleOfFlame[24];
extern const char g_levelNameTheUnseenFoe[16];
extern const char g_levelNameTheKingOfTheHill[24];
extern const char g_levelNameRapidFireAssault[24];
extern const char g_levelNameDuelByTheDragon[24];
extern const char g_levelNameADesperateRace[24];
extern const char g_levelNameFlameFu[16];
extern const char g_levelNameAHazardousPath[24];
extern const char g_levelNameBurningRubber[16];
extern const char g_levelNameADaringRescue[16];
extern const char g_levelNameBentleyComesThrough[24];
extern const char g_levelNameATemporaryTruce[24];
extern const char g_levelNameSinkingPeril[16];
extern const char g_levelNameAStrangeReunion[24];
extern const char g_levelCredits0100[];
extern const char g_levelCredits0102[];
extern const char g_levelCredits0103[];
extern const char g_levelCredits0104[];
extern const char g_levelCredits0105[];
extern const char g_levelCredits0106[];
extern const char g_levelCredits0107[];
extern const char g_levelCredits0200[];
extern const char g_levelCredits0202[];
extern const char g_levelCredits0204[];
extern const char g_levelCredits0205[];
extern const char g_levelCredits0207[];
extern const char g_levelCredits0300[];
extern const char g_levelCredits0302[];
extern const char g_levelCredits0303[];
extern const char g_levelCredits0304[];
extern const char g_levelCredits0305[];
extern const char g_levelCredits0306[];
extern const char g_levelCredits0307[];
extern const char g_levelCredits0400[];
extern const char g_levelCredits0402[];
extern const char g_levelCredits0403[];
extern const char g_levelCredits0404[];
extern const char g_levelCredits0405[];
extern const char g_levelCredits0406[];
extern const char g_levelCredits0407[];
extern const char g_levelCredits0502[];
extern const char g_levelCredits0503[];
extern const char g_levelCredits0504[];
extern const char g_levelCredits0505[];
extern const char g_levelCredits0506[];

#ifdef VERSION_EU
// PAL's sound bank keys: every key is another.
extern const KeyRecord g_soundBankKeys[7] = {
    { 0x2204CFA7, 0xCB8C6B9F, 0xA1FEBB87, 0xAA6C9A8F, 0xCC11C919, 0x22026695, 0xA1FEBB82, 0xCB87D10F },
    { 0xF601F0C1, 0x00064E9E, 0x7129C5F1, 0x5518A2BD, 0x31C66A0E, 0xF60D1AB3, 0x7129C5EB, 0x000F6E7E },
    { 0x4680D010, 0xD0C9FF06, 0x1016B0EF, 0x14454F55, 0xB9CA5740, 0x46863549, 0x1016B0FB, 0xD0C2951A },
    { 0xF5CE6897, 0x6F3C4E91, 0x783F0068, 0x276DF842, 0x2405516C, 0xF5C97155, 0x783F007D, 0x6F368F19 },
    { 0x1CCF1D2F, 0xDF7B9B5A, 0xAB3A50DA, 0xE57545DA, 0xF49FA11D, 0x1CC714F8, 0xAB3A50D1, 0xDF70CC4E },
    { 0x1B9B86F6, 0x05197E23, 0x371D87D1, 0x1E9C3FF0, 0x8CA58A80, 0x1B93D079, 0x371D87D5, 0x051225A7 },
    { 0xD1C6D721, 0x23535B69, 0x55542894, 0xE5EF5027, 0x95760261, 0xD1C08ABC, 0x55542892, 0x2356930D },
};
#else
extern const KeyRecord g_soundBankKeys[7] = {
    { 0x586CE175, 0xA5D810DD, 0x6CE4D53F, 0xECC6A60C, 0xF9C79CAC, 0x586738D6, 0x6CE4D502, 0xA5D3AA4D },
    { 0x76189614, 0x6EE970CD, 0x717ACA47, 0xF4A7BE8B, 0x0813F34A, 0x7615DDF6, 0x717ACA02, 0x6EE0502D },
    { 0xD57DEF5E, 0xDE51C895, 0x60C9BCCE, 0x68BEB12D, 0x3C9CC701, 0xD57600A0, 0x60C9BC90, 0xDE5AA289 },
    { 0x2E978089, 0x6C3DACD2, 0x404E96BE, 0xEB7C87D1, 0x1A44A8FD, 0x2E9C7A76, 0x404E96F5, 0x6C376D5A },
    { 0xF7910242, 0xB22A7031, 0x7E493E67, 0xC0C5A294, 0x7DAAC2EE, 0xF79D3FE7, 0x7E493E01, 0xB2212725 },
    { 0x62D93F7B, 0xF44F6995, 0xE714AFF6, 0xE9D43879, 0x45BB4335, 0x62D5735D, 0xE714AFAC, 0xF4443211 },
    { 0x903B9250, 0x94FE5B03, 0xAE386CA4, 0x5CA78ADB, 0x9C29A26A, 0x9030552E, 0xAE386C98, 0x94FB9367 },
};
#endif

// The sounds' table: each sound's bank and its index in the bank, by id (EnsureSoundEntryBankLoaded reads it;
// UpdateSoundEmitters reads it from its second word, g_soundEntryIndexes).
extern const SoundEntry g_soundEntries[771] = {
    { 0, 0 }, { 0, 1 }, { 0, 2 }, { 0, 3 }, { 0, 4 }, { 0, 5 }, { 0, 6 }, { 0, 7 },
    { 0, 8 }, { 0, 9 }, { 0, 10 }, { 0, 11 }, { 0, 12 }, { 0, 13 }, { 0, 14 }, { 0, 15 },
    { 0, 16 }, { 0, 17 }, { 0, 18 }, { 0, 19 }, { 0, 20 }, { 0, 21 }, { 0, 22 }, { 0, 23 },
    { 0, 24 }, { 0, 25 }, { 0, 26 }, { 0, 27 }, { 0, 28 }, { 0, 29 }, { 0, 30 }, { 0, 31 },
    { 0, 32 }, { 0, 33 }, { 0, 34 }, { 0, 35 }, { 0, 36 }, { 0, 37 }, { 0, 38 }, { 0, 39 },
    { 0, 40 }, { 0, 41 }, { 0, 42 }, { 0, 43 }, { 0, 44 }, { 0, 45 }, { 0, 46 }, { 0, 47 },
    { 0, 48 }, { 0, 49 }, { 0, 50 }, { 0, 51 }, { 0, 52 }, { 0, 53 }, { 0, 54 }, { 0, 55 },
    { 0, 56 }, { 0, 57 }, { 0, 58 }, { 0, 59 }, { 0, 60 }, { 0, 61 }, { 0, 62 }, { 0, 63 },
    { 0, 64 }, { 0, 65 }, { 0, 66 }, { 0, 67 }, { 0, 68 }, { 0, 69 }, { 0, 70 }, { 0, 71 },
    { 0, 72 }, { 0, 73 }, { 0, 74 }, { 0, 75 }, { 0, 76 }, { 0, 77 }, { 0, 78 }, { 0, 79 },
    { 0, 80 }, { 0, 81 }, { 0, 82 }, { 0, 83 }, { 0, 84 }, { 0, 85 }, { 0, 86 }, { 0, 87 },
    { 0, 88 }, { 0, 89 }, { 0, 90 }, { 0, 91 }, { 0, 92 }, { 0, 93 }, { 0, 94 }, { 0, 95 },
    { 0, 96 }, { 0, 97 }, { 0, 98 }, { 0, 99 }, { 0, 100 }, { 0, 101 }, { 0, 102 }, { 0, 103 },
    { 0, 104 }, { 0, 105 }, { 0, 106 }, { 0, 107 }, { 0, 108 }, { 0, 109 }, { 0, 110 }, { 0, 111 },
    { 0, 112 }, { 0, 113 }, { 0, 114 }, { 0, 115 }, { 0, 116 }, { 0, 117 }, { 0, 118 }, { 0, 119 },
    { 0, 120 }, { 0, 121 }, { 0, 122 }, { 0, 123 }, { 0, 124 }, { 0, 125 }, { 0, 126 }, { 0, 127 },
    { 0, 128 }, { 0, 129 }, { 0, 130 }, { 0, 131 }, { 0, 132 }, { 0, 133 }, { 0, 134 }, { 0, 135 },
    { 0, 136 }, { 0, 137 }, { 0, 138 }, { 0, 139 }, { 0, 140 }, { 0, 141 }, { 0, 142 }, { 0, 143 },
    { 0, 144 }, { 0, 145 }, { 0, 146 }, { 0, 147 }, { 0, 148 }, { 0, 149 }, { 0, 150 }, { 0, 151 },
    { 0, 152 }, { 0, 153 }, { 0, 154 }, { 0, 155 }, { 0, 156 }, { 0, 157 }, { 0, 158 }, { 0, 159 },
    { 0, 160 }, { 0, 161 }, { 0, 162 }, { 0, 163 }, { 0, 164 }, { 0, 165 }, { 0, 166 }, { 0, 167 },
    { 0, 168 }, { 1, 0 }, { 1, 1 }, { 1, 2 }, { 1, 3 }, { 1, 4 }, { 1, 5 }, { 1, 6 },
    { 1, 7 }, { 1, 8 }, { 1, 9 }, { 1, 10 }, { 1, 11 }, { 1, 12 }, { 1, 13 }, { 1, 14 },
    { 1, 15 }, { 1, 16 }, { 1, 17 }, { 1, 18 }, { 1, 19 }, { 1, 20 }, { 1, 21 }, { 1, 22 },
    { 1, 23 }, { 1, 24 }, { 1, 25 }, { 1, 26 }, { 1, 27 }, { 1, 28 }, { 1, 29 }, { 1, 30 },
    { 1, 31 }, { 1, 32 }, { 1, 33 }, { 1, 34 }, { 1, 35 }, { 1, 36 }, { 1, 37 }, { 1, 38 },
    { 1, 39 }, { 1, 40 }, { 1, 41 }, { 1, 42 }, { 1, 43 }, { 1, 44 }, { 1, 45 }, { 1, 46 },
    { 1, 47 }, { 1, 48 }, { 1, 49 }, { 1, 50 }, { 1, 51 }, { 1, 52 }, { 1, 53 }, { 1, 54 },
    { 1, 55 }, { 1, 56 }, { 1, 57 }, { 1, 58 }, { 1, 59 }, { 1, 60 }, { 1, 61 }, { 1, 62 },
    { 1, 63 }, { 1, 64 }, { 2, 0 }, { 2, 1 }, { 2, 2 }, { 2, 3 }, { 2, 4 }, { 2, 5 },
    { 2, 6 }, { 2, 7 }, { 2, 8 }, { 2, 9 }, { 2, 10 }, { 2, 11 }, { 2, 12 }, { 2, 13 },
    { 2, 14 }, { 2, 15 }, { 2, 16 }, { 2, 17 }, { 2, 18 }, { 2, 19 }, { 2, 20 }, { 2, 21 },
    { 2, 22 }, { 2, 23 }, { 2, 24 }, { 2, 25 }, { 2, 26 }, { 2, 27 }, { 2, 28 }, { 2, 29 },
    { 2, 30 }, { 2, 31 }, { 2, 32 }, { 2, 33 }, { 2, 34 }, { 2, 35 }, { 2, 36 }, { 2, 37 },
    { 2, 38 }, { 2, 39 }, { 2, 40 }, { 2, 41 }, { 2, 42 }, { 2, 43 }, { 2, 44 }, { 2, 45 },
    { 2, 46 }, { 2, 47 }, { 2, 48 }, { 2, 49 }, { 2, 50 }, { 2, 51 }, { 2, 52 }, { 2, 53 },
    { 2, 54 }, { 2, 55 }, { 2, 56 }, { 2, 57 }, { 2, 58 }, { 2, 59 }, { 2, 60 }, { 2, 61 },
    { 2, 62 }, { 2, 63 }, { 2, 64 }, { 2, 65 }, { 2, 66 }, { 2, 67 }, { 2, 68 }, { 2, 69 },
    { 2, 70 }, { 2, 71 }, { 2, 72 }, { 2, 73 }, { 2, 74 }, { 2, 75 }, { 2, 76 }, { 2, 77 },
    { 2, 78 }, { 2, 79 }, { 2, 80 }, { 2, 81 }, { 2, 82 }, { 2, 83 }, { 2, 84 }, { 2, 85 },
    { 2, 86 }, { 2, 87 }, { 2, 88 }, { 2, 89 }, { 2, 90 }, { 2, 91 }, { 2, 92 }, { 2, 93 },
    { 2, 94 }, { 2, 95 }, { 2, 96 }, { 2, 97 }, { 2, 98 }, { 2, 99 }, { 2, 100 }, { 2, 101 },
    { 2, 102 }, { 2, 103 }, { 2, 104 }, { 2, 105 }, { 2, 106 }, { 2, 107 }, { 2, 108 }, { 2, 109 },
    { 2, 110 }, { 2, 111 }, { 2, 112 }, { 2, 113 }, { 2, 114 }, { 2, 115 }, { 2, 116 }, { 2, 117 },
    { 2, 118 }, { 2, 119 }, { 2, 120 }, { 2, 121 }, { 2, 122 }, { 2, 123 }, { 2, 124 }, { 2, 125 },
    { 2, 126 }, { 2, 127 }, { 2, 128 }, { 2, 129 }, { 2, 130 }, { 2, 131 }, { 2, 132 }, { 2, 133 },
    { 2, 134 }, { 2, 135 }, { 3, 0 }, { 3, 1 }, { 3, 2 }, { 3, 3 }, { 3, 4 }, { 3, 5 },
    { 3, 6 }, { 3, 7 }, { 3, 8 }, { 3, 9 }, { 3, 10 }, { 3, 11 }, { 3, 12 }, { 3, 13 },
    { 3, 14 }, { 3, 15 }, { 3, 16 }, { 3, 17 }, { 3, 18 }, { 3, 19 }, { 3, 20 }, { 3, 21 },
    { 3, 22 }, { 3, 23 }, { 3, 24 }, { 3, 25 }, { 3, 26 }, { 3, 27 }, { 3, 28 }, { 3, 29 },
    { 3, 30 }, { 3, 31 }, { 3, 32 }, { 3, 33 }, { 3, 34 }, { 3, 35 }, { 3, 36 }, { 3, 37 },
    { 3, 38 }, { 3, 39 }, { 3, 40 }, { 3, 41 }, { 3, 42 }, { 3, 43 }, { 3, 44 }, { 3, 45 },
    { 3, 46 }, { 3, 47 }, { 3, 48 }, { 3, 49 }, { 3, 50 }, { 3, 51 }, { 3, 52 }, { 3, 53 },
    { 3, 54 }, { 3, 55 }, { 3, 56 }, { 3, 57 }, { 3, 58 }, { 3, 59 }, { 3, 60 }, { 3, 61 },
    { 3, 62 }, { 3, 63 }, { 3, 64 }, { 3, 65 }, { 3, 66 }, { 3, 67 }, { 3, 68 }, { 3, 69 },
    { 3, 70 }, { 3, 71 }, { 3, 72 }, { 3, 73 }, { 3, 74 }, { 3, 75 }, { 3, 76 }, { 3, 77 },
    { 3, 78 }, { 3, 79 }, { 3, 80 }, { 3, 81 }, { 3, 82 }, { 3, 83 }, { 3, 84 }, { 3, 85 },
    { 3, 86 }, { 3, 87 }, { 3, 88 }, { 3, 89 }, { 3, 90 }, { 3, 91 }, { 3, 92 }, { 3, 93 },
    { 3, 94 }, { 3, 95 }, { 3, 96 }, { 3, 97 }, { 3, 98 }, { 3, 99 }, { 3, 100 }, { 3, 101 },
    { 3, 102 }, { 3, 103 }, { 3, 104 }, { 3, 105 }, { 3, 106 }, { 3, 107 }, { 3, 108 }, { 3, 109 },
    { 3, 110 }, { 3, 111 }, { 3, 112 }, { 3, 113 }, { 3, 114 }, { 3, 115 }, { 3, 116 }, { 3, 117 },
    { 3, 118 }, { 3, 119 }, { 3, 120 }, { 4, 0 }, { 4, 1 }, { 4, 2 }, { 4, 3 }, { 4, 4 },
    { 4, 5 }, { 4, 6 }, { 4, 7 }, { 4, 8 }, { 4, 9 }, { 4, 10 }, { 4, 11 }, { 4, 12 },
    { 4, 13 }, { 4, 14 }, { 4, 15 }, { 4, 16 }, { 4, 17 }, { 4, 18 }, { 4, 19 }, { 4, 20 },
    { 4, 21 }, { 4, 22 }, { 4, 23 }, { 4, 24 }, { 4, 25 }, { 4, 26 }, { 4, 27 }, { 4, 28 },
    { 4, 29 }, { 4, 30 }, { 4, 31 }, { 4, 32 }, { 4, 33 }, { 4, 34 }, { 4, 35 }, { 4, 36 },
    { 4, 37 }, { 4, 38 }, { 4, 39 }, { 4, 40 }, { 4, 41 }, { 4, 42 }, { 4, 43 }, { 4, 44 },
    { 4, 45 }, { 4, 46 }, { 4, 47 }, { 4, 48 }, { 4, 49 }, { 4, 50 }, { 4, 51 }, { 4, 52 },
    { 4, 53 }, { 4, 54 }, { 4, 55 }, { 4, 56 }, { 4, 57 }, { 4, 58 }, { 4, 59 }, { 4, 60 },
    { 4, 61 }, { 4, 62 }, { 4, 63 }, { 4, 64 }, { 4, 65 }, { 4, 66 }, { 4, 67 }, { 4, 68 },
    { 4, 69 }, { 4, 70 }, { 4, 71 }, { 4, 72 }, { 4, 73 }, { 4, 74 }, { 4, 75 }, { 4, 76 },
    { 4, 77 }, { 4, 78 }, { 4, 79 }, { 4, 80 }, { 4, 81 }, { 4, 82 }, { 4, 83 }, { 4, 84 },
    { 4, 85 }, { 4, 86 }, { 4, 87 }, { 4, 88 }, { 4, 89 }, { 4, 90 }, { 4, 91 }, { 4, 92 },
    { 4, 93 }, { 4, 94 }, { 4, 95 }, { 4, 96 }, { 4, 97 }, { 4, 98 }, { 4, 99 }, { 4, 100 },
    { 4, 101 }, { 5, 0 }, { 5, 1 }, { 5, 2 }, { 5, 3 }, { 5, 4 }, { 5, 5 }, { 5, 6 },
    { 5, 7 }, { 5, 8 }, { 5, 9 }, { 5, 10 }, { 5, 11 }, { 5, 12 }, { 5, 13 }, { 5, 14 },
    { 5, 15 }, { 5, 16 }, { 5, 17 }, { 5, 18 }, { 5, 19 }, { 5, 20 }, { 5, 21 }, { 5, 22 },
    { 5, 23 }, { 5, 24 }, { 5, 25 }, { 5, 26 }, { 5, 27 }, { 5, 28 }, { 5, 29 }, { 5, 30 },
    { 5, 31 }, { 5, 32 }, { 5, 33 }, { 5, 34 }, { 5, 35 }, { 5, 36 }, { 5, 37 }, { 5, 38 },
    { 5, 39 }, { 5, 40 }, { 5, 41 }, { 5, 42 }, { 5, 43 }, { 5, 44 }, { 5, 45 }, { 5, 46 },
    { 5, 47 }, { 5, 48 }, { 5, 49 }, { 5, 50 }, { 5, 51 }, { 5, 52 }, { 5, 53 }, { 5, 54 },
    { 5, 55 }, { 5, 56 }, { 5, 57 }, { 5, 58 }, { 5, 59 }, { 5, 60 }, { 5, 61 }, { 5, 62 },
    { 5, 63 }, { 5, 64 }, { 5, 65 }, { 5, 66 }, { 5, 67 }, { 5, 68 }, { 5, 69 }, { 5, 70 },
    { 5, 71 }, { 5, 72 }, { 5, 73 }, { 5, 74 }, { 5, 75 }, { 5, 76 }, { 5, 77 }, { 5, 78 },
    { 5, 79 }, { 5, 80 }, { 5, 81 }, { 5, 82 }, { 5, 83 }, { 5, 84 }, { 5, 85 }, { 5, 86 },
    { 5, 87 }, { 5, 88 }, { 5, 89 }, { 5, 90 }, { 5, 91 }, { 5, 92 }, { 5, 93 }, { 5, 94 },
    { 5, 95 }, { 5, 96 }, { 5, 97 }, { 6, 0 }, { 6, 1 }, { 6, 2 }, { 6, 3 }, { 6, 4 },
    { 6, 5 }, { 6, 6 }, { 6, 7 }, { 6, 8 }, { 6, 9 }, { 6, 10 }, { 6, 11 }, { 6, 12 },
    { 6, 13 }, { 6, 14 }, { 6, 15 }, { 6, 16 }, { 6, 17 }, { 6, 18 }, { 6, 19 }, { 6, 20 },
    { 6, 21 }, { 6, 22 }, { 6, 23 }, { 6, 24 }, { 6, 25 }, { 6, 26 }, { 6, 27 }, { 6, 28 },
    { 6, 29 }, { 6, 30 }, { 6, 31 }, { 6, 32 }, { 6, 33 }, { 6, 34 }, { 6, 35 }, { 6, 36 },
    { 6, 37 }, { 6, 38 }, { 6, 39 }, { 6, 40 }, { 6, 41 }, { 6, 42 }, { 6, 43 }, { 6, 44 },
    { 6, 45 }, { 6, 46 }, { 6, 47 }, { 6, 48 }, { 6, 49 }, { 6, 50 }, { 6, 51 }, { 6, 52 },
    { 6, 53 }, { 6, 54 }, { 6, 55 }, { 6, 56 }, { 6, 57 }, { 6, 58 }, { 6, 59 }, { 6, 60 },
    { 6, 61 }, { 6, 62 }, { 6, 63 }, { 6, 64 }, { 6, 65 }, { 6, 66 }, { 6, 67 }, { 6, 68 },
    { 6, 69 }, { 6, 70 }, { 6, 71 }, { 6, 72 }, { 6, 73 }, { 6, 74 }, { 6, 75 }, { 6, 76 },
    { 6, 77 }, { 6, 78 }, { 6, 79 },
};
extern const s32 g_soundEntryForcedLoops[772] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
extern ClassHead g_emptyClass;  // defined below
extern const void* const g_classDescriptorTable[149] = {
    &g_classRoot,
    &g_objectClass,
    &g_placedObjectClass,
    &g_colliderClass,
    &g_modelPartColliderClass,
    &g_switchedColliderClass,
    &g_turningColliderClass,
    &g_playerClass,
    &g_agentClass,
    &g_flashlightAgentClass,
    &g_coneAgentClass,
    &g_raleighBossClass,
    &g_muggshotBossClass,
    &g_pandaKingBossClass,
    &g_seekingAgentClass,
    &g_piranhaAgentClass,
    &g_worldListedAgentClass,
    &g_chickenAgentClass,
    &g_bombRoosterAgentClass,
    &g_mzRubyBossClass,
    &g_hoverBlasterClass,
    &g_submarineClass,
    &g_turretClass,
    &g_vaultClass,
    &g_swampSkiffClass,
    &g_pathFollowerClass,
    &g_turretVanClass,
    &g_jetpackClass,
    &g_mzRubyDodgeColliderClass,
    &g_hackingAvatarClass,
    &g_effectOwnerClass,
    &g_liquidVolumeClass,
    &g_maskedColliderClass,
    &g_playerFlaggedColliderClass,
    &g_alarmBoxClass,
    &g_pooledHolderClass,
    &g_fireSlugClass,
    &g_massScalingColliderClass,
    &g_latchedSwitchColliderClass,
    &g_timedStateClass,
    &g_switchClass,
    &g_triggerVolumeClass,
    &g_followableObjectClass,
    &g_unnamedClass2B,
    &g_objectSetClass,
    &g_flaggedObjectSetClass,
    &g_clueBottleClass,
    &g_alarmClass,
    &g_securityDeviceClass,
    &g_laserClass,
    &g_searchlightClass,
    &g_floorSensorClass,
    &g_idFilterObjectClass,
    &g_drawForwardingColliderClass,
    &g_contactTrackerClass,
    &g_overlapTrackerClass,
    &g_signalRepeaterClass,
    &g_scaledOffsetObjectClass,
    &g_listedCollisionPartClass,
    &g_explosiveClass,
    &g_contactListObjectClass,
    &g_contactListObjectWithoutGravityClass,
    &g_timedContactListObjectClass,
    &g_explosiveHatClass,
    &g_objectCyclerClass,
    &g_ratClass,
    &g_crabClass,
    &g_treasureChestClass,
    &g_soundStateObjectClass,
    &g_objectCreatorClass,
    &g_pooledObjectClass,
    &g_targetFollowerClass,
    &g_tikiTorchClass,
    &g_contactlessColliderClass,
    &g_clockwerkBossClass,
    &g_clockwerkHeadClass,
    &g_decoyClass,
    &g_particleSystemClass,
    &g_lookupObjectClass,
    &g_unnamedClass4F,
    &g_effectSpawnerClass,
    &g_coneVolumeClass,
    &g_drawForwardingObjectClass,
    &g_objectGroupClass,
    &g_cameraPositionedObjectClass,
    &g_pickupClass,
    &g_luckyCharmPickupClass,
    &g_extraLifePickupClass,
    &g_coinPickupClass,
    &g_treasureKeyClass,
    &g_sprintHourglassClass,
    &g_nitroPickupClass,
    &g_stateWalkerObjectClass,
    &g_stateWalkerGroupClass,
    &g_chainLinkClass,
    &g_chestHuntManagerClass,
    &g_scalingVolumeClass,
    &g_textureRenderObjectClass,
    &g_patrolStopClass,
    &g_cameraZoneClass,
    &g_entryTableObjectClass,
    &g_stepSequenceClass,
    &g_idLinkedObjectClass,
    &g_warpPageClass,
    &g_chickenHuntManagerClass,
    &g_hideoutClass,
    &g_souvenirDisplayClass,
    &g_codeChecksumClass,
    &g_worldClass,
    &g_cameraClass,
    &g_pathCurveObjectClass,
    &g_targetCurveClass,
    &g_climbableClass,
    &g_railClass,
    &g_perchCurveClass,
    &g_transformObjectClass,
    &g_arrivalPointClass,
    &g_aimSpotClass,
    &g_hookSpotClass,
    &g_memberObjectClass,
    &g_groupMembersClass,
    &g_recordMemberClass,
    &g_holdingMemberClass,
    &g_flagShapeObjectClass,
    &g_ratHoleClass,
    &g_levelExitClass,
    &g_pointObjectClass,
    &g_targetPointClass,
    &g_targetFindingPointClass,
    &g_spirePointClass,
    &g_textPointObjectClass,
    &g_animationClass,
    &g_blendAnimationClass,
    &g_unnamedClass85,
    &g_valueListObjectClass,
    &g_idLookupObjectClass,
    &g_stateGraphClass,
    &g_guardSquadClass,
    &g_pointGraphObjectClass,
    &g_aimBlendGridClass,
    &g_objectPoolClass,
    &g_oscillatorClass,
    &g_coloredTriangleSetClass,
    &g_entryQueueClass,
    &g_mzRubyTimelineClass,
    &g_colorFadeClass,
    &g_animationPlayerMethods,
    &g_stateWalkerMethods,
    &g_emptyClass
};
extern const u32 g_crc32Table[256] = {
    0x00000000, 0x77073096, 0xEE0E612C, 0x990951BA, 0x076DC419, 0x706AF48F, 0xE963A535, 0x9E6495A3,
    0x0EDB8832, 0x79DCB8A4, 0xE0D5E91E, 0x97D2D988, 0x09B64C2B, 0x7EB17CBD, 0xE7B82D07, 0x90BF1D91,
    0x1DB71064, 0x6AB020F2, 0xF3B97148, 0x84BE41DE, 0x1ADAD47D, 0x6DDDE4EB, 0xF4D4B551, 0x83D385C7,
    0x136C9856, 0x646BA8C0, 0xFD62F97A, 0x8A65C9EC, 0x14015C4F, 0x63066CD9, 0xFA0F3D63, 0x8D080DF5,
    0x3B6E20C8, 0x4C69105E, 0xD56041E4, 0xA2677172, 0x3C03E4D1, 0x4B04D447, 0xD20D85FD, 0xA50AB56B,
    0x35B5A8FA, 0x42B2986C, 0xDBBBC9D6, 0xACBCF940, 0x32D86CE3, 0x45DF5C75, 0xDCD60DCF, 0xABD13D59,
    0x26D930AC, 0x51DE003A, 0xC8D75180, 0xBFD06116, 0x21B4F4B5, 0x56B3C423, 0xCFBA9599, 0xB8BDA50F,
    0x2802B89E, 0x5F058808, 0xC60CD9B2, 0xB10BE924, 0x2F6F7C87, 0x58684C11, 0xC1611DAB, 0xB6662D3D,
    0x76DC4190, 0x01DB7106, 0x98D220BC, 0xEFD5102A, 0x71B18589, 0x06B6B51F, 0x9FBFE4A5, 0xE8B8D433,
    0x7807C9A2, 0x0F00F934, 0x9609A88E, 0xE10E9818, 0x7F6A0DBB, 0x086D3D2D, 0x91646C97, 0xE6635C01,
    0x6B6B51F4, 0x1C6C6162, 0x856530D8, 0xF262004E, 0x6C0695ED, 0x1B01A57B, 0x8208F4C1, 0xF50FC457,
    0x65B0D9C6, 0x12B7E950, 0x8BBEB8EA, 0xFCB9887C, 0x62DD1DDF, 0x15DA2D49, 0x8CD37CF3, 0xFBD44C65,
    0x4DB26158, 0x3AB551CE, 0xA3BC0074, 0xD4BB30E2, 0x4ADFA541, 0x3DD895D7, 0xA4D1C46D, 0xD3D6F4FB,
    0x4369E96A, 0x346ED9FC, 0xAD678846, 0xDA60B8D0, 0x44042D73, 0x33031DE5, 0xAA0A4C5F, 0xDD0D7CC9,
    0x5005713C, 0x270241AA, 0xBE0B1010, 0xC90C2086, 0x5768B525, 0x206F85B3, 0xB966D409, 0xCE61E49F,
    0x5EDEF90E, 0x29D9C998, 0xB0D09822, 0xC7D7A8B4, 0x59B33D17, 0x2EB40D81, 0xB7BD5C3B, 0xC0BA6CAD,
    0xEDB88320, 0x9ABFB3B6, 0x03B6E20C, 0x74B1D29A, 0xEAD54739, 0x9DD277AF, 0x04DB2615, 0x73DC1683,
    0xE3630B12, 0x94643B84, 0x0D6D6A3E, 0x7A6A5AA8, 0xE40ECF0B, 0x9309FF9D, 0x0A00AE27, 0x7D079EB1,
    0xF00F9344, 0x8708A3D2, 0x1E01F268, 0x6906C2FE, 0xF762575D, 0x806567CB, 0x196C3671, 0x6E6B06E7,
    0xFED41B76, 0x89D32BE0, 0x10DA7A5A, 0x67DD4ACC, 0xF9B9DF6F, 0x8EBEEFF9, 0x17B7BE43, 0x60B08ED5,
    0xD6D6A3E8, 0xA1D1937E, 0x38D8C2C4, 0x4FDFF252, 0xD1BB67F1, 0xA6BC5767, 0x3FB506DD, 0x48B2364B,
    0xD80D2BDA, 0xAF0A1B4C, 0x36034AF6, 0x41047A60, 0xDF60EFC3, 0xA867DF55, 0x316E8EEF, 0x4669BE79,
    0xCB61B38C, 0xBC66831A, 0x256FD2A0, 0x5268E236, 0xCC0C7795, 0xBB0B4703, 0x220216B9, 0x5505262F,
    0xC5BA3BBE, 0xB2BD0B28, 0x2BB45A92, 0x5CB36A04, 0xC2D7FFA7, 0xB5D0CF31, 0x2CD99E8B, 0x5BDEAE1D,
    0x9B64C2B0, 0xEC63F226, 0x756AA39C, 0x026D930A, 0x9C0906A9, 0xEB0E363F, 0x72076785, 0x05005713,
    0x95BF4A82, 0xE2B87A14, 0x7BB12BAE, 0x0CB61B38, 0x92D28E9B, 0xE5D5BE0D, 0x7CDCEFB7, 0x0BDBDF21,
    0x86D3D2D4, 0xF1D4E242, 0x68DDB3F8, 0x1FDA836E, 0x81BE16CD, 0xF6B9265B, 0x6FB077E1, 0x18B74777,
    0x88085AE6, 0xFF0F6A70, 0x66063BCA, 0x11010B5C, 0x8F659EFF, 0xF862AE69, 0x616BFFD3, 0x166CCF45,
    0xA00AE278, 0xD70DD2EE, 0x4E048354, 0x3903B3C2, 0xA7672661, 0xD06016F7, 0x4969474D, 0x3E6E77DB,
    0xAED16A4A, 0xD9D65ADC, 0x40DF0B66, 0x37D83BF0, 0xA9BCAE53, 0xDEBB9EC5, 0x47B2CF7F, 0x30B5FFE9,
    0xBDBDF21C, 0xCABAC28A, 0x53B39330, 0x24B4A3A6, 0xBAD03605, 0xCDD70693, 0x54DE5729, 0x23D967BF,
    0xB3667A2E, 0xC4614AB8, 0x5D681B02, 0x2A6F2B94, 0xB40BBE37, 0xC30C8EA1, 0x5A05DF1B, 0x2D02EF8D
};
// The read mode word every disc read passes (disc_access.cpp), then the sector the disc check
// reads and the CRC-32 it expects of it.
extern const u32 g_discReadMode = 0x17F;
extern const u32 g_discCheckSector = DISC_CHECK_SECTOR;
extern const u32 g_discCheckExpectedCrc[2] = { DISC_CHECK_EXPECTED_CRC, 0 };
#ifdef VERSION_EU
// PAL: the key of the level the game starts in and returns to, in each of the five languages
// (identity_key.h).
extern const IdentityKey g_frontEndLevelKey[PAL_LANGUAGE_COUNT] = {
    { { { 0x113A0F11, 0x014137E0, 0x35160811, 0xFECA7079, 0xE7066CE5, 0x11361CAB, 0x3516080A, 0x014356B9 } } },
    { { { 0x0CA7303B, 0xF406720F, 0xEDDE2F49, 0x836D1FD7, 0x73EACD53, 0x0CABA343, 0xEDDE2F55, 0xF40412FE } } },
    { { { 0x25C2CC86, 0x75E566C5, 0xC61F8573, 0xE6849224, 0x14AC2B91, 0x25C438E5, 0xC61F856D, 0x75E7056A } } },
    { { { 0xDB923946, 0xA1A23AB4, 0x29D98DE1, 0x4CBA710C, 0x1AA58BFC, 0xDB98EBCA, 0x29D98DFE, 0xA1A058E2 } } },
    { { { 0xAFF5A5EA, 0x41CEBB3A, 0x9E72C0B8, 0x790E3F20, 0x0A948BCB, 0xAFFCE913, 0x9E72C0A5, 0x41CCD9C8 } } },
};
#else
extern const IdentityKey g_frontEndLevelKey = { { { 0xFDC02D54, 0x0AB32899, 0x6BD9B0B8, 0x3C8FB5B8, 0x02EF0F96, 0xFDCCA9C0, 0x6BD9B0AD, 0x0AB165D8 } } };
#endif
#ifdef VERSION_EU
// PAL: the hideout's key in each of the five languages; PAL's readers add the language index
// << 5.
extern const u32 g_hideoutLevelKey[8 * PAL_LANGUAGE_COUNT] = {
    0x3D739C34, 0x78BA0F58, 0x0AD3CAEA, 0xBADD6AC1, 0xEE4567BC, 0x3D7B87AC, 0x0AD3CACF, 0x78952F65,
    0x0CD13663, 0xCB1AA138, 0x924B7722, 0x79F68171, 0x9FC94DD1, 0x0CD66A97, 0x924B7704, 0xCB35BEFA,
    0x5EDBF131, 0x177A2B28, 0x70FF44B6, 0xAAD864A8, 0xF04A8294, 0x5ED71AA6, 0x70FF449E, 0x17550ACD,
    0xA7DA1F62, 0x49748AF7, 0x6D4B869C, 0x19C1DD29, 0xE8B3BECD, 0xA7D380C0, 0x6D4B86B5, 0x495BAB6F,
    0x010BA160, 0xC35206A7, 0xE9ED18AA, 0xDC3C0F4B, 0x96D51133, 0x010C4072, 0xE9ED188D, 0xC37D2700,
};
#else
extern const u32 g_hideoutLevelKey[8] = { 0x2F5A2B8C, 0x7C1B2134, 0xF6CA6520, 0x75002C27, 0xB708AA18, 0x2F5705BF, 0xF6CA6529, 0x7C35CE16 };
#endif
#ifdef VERSION_EU
// PAL: a key per language, and each name as a text id, PAL_TEXT_LEVEL_NAMES + the row (level_info.h).
extern const LevelInfo g_levelInfos[46] = {
    { { {
        { { { 0x113A0F11, 0x014137E0, 0x35160811, 0xFECA7079, 0xE7066CE5, 0x11361CAB, 0x3516080A, 0x014356B9 } } },
        { { { 0x0CA7303B, 0xF406720F, 0xEDDE2F49, 0x836D1FD7, 0x73EACD53, 0x0CABA343, 0xEDDE2F55, 0xF40412FE } } },
        { { { 0x25C2CC86, 0x75E566C5, 0xC61F8573, 0xE6849224, 0x14AC2B91, 0x25C438E5, 0xC61F856D, 0x75E7056A } } },
        { { { 0xDB923946, 0xA1A23AB4, 0x29D98DE1, 0x4CBA710C, 0x1AA58BFC, 0xDB98EBCA, 0x29D98DFE, 0xA1A058E2 } } },
        { { { 0xAFF5A5EA, 0x41CEBB3A, 0x9E72C0B8, 0x790E3F20, 0x0A948BCB, 0xAFFCE913, 0x9E72C0A5, 0x41CCD9C8 } } } } },
      0x00000002, PAL_TEXT_LEVEL_NAMES + 0, 0x00000000 },
    { { {
        { { { 0xE0C17EBD, 0x56DC98B9, 0x2C46DA2D, 0x52A32026, 0x13CBDD38, 0xE0C75014, 0x2C46DA0D, 0x569500DC } } },
        { { { 0x491156EA, 0x799FAFC2, 0xF37B619F, 0xD45AA132, 0xF8EE60E8, 0x491BAE2C, 0xF37B61BE, 0x79D639F5 } } },
        { { { 0x202E2B70, 0xD12466C2, 0x57A01521, 0x86B3121B, 0x3982CF76, 0x2025212F, 0x57A01502, 0xD16DFDB5 } } },
        { { { 0x4D6D91DA, 0xFDF814C9, 0x5EDF5911, 0x1D8A4576, 0xFC173903, 0x4D675883, 0x5EDF5935, 0xFDB18025 } } },
        { { { 0xE6FCCC2C, 0x26EC814F, 0xD3038217, 0x15509AEE, 0xBD7EA988, 0xE6F7878E, 0xD3038235, 0x26A517E5 } } } } },
      0x00000003, PAL_TEXT_LEVEL_NAMES + 1, 0x00000000 },
    { { {
        { { { 0x3D739C34, 0x78BA0F58, 0x0AD3CAEA, 0xBADD6AC1, 0xEE4567BC, 0x3D7B87AC, 0x0AD3CACF, 0x78952F65 } } },
        { { { 0x0CD13663, 0xCB1AA138, 0x924B7722, 0x79F68171, 0x9FC94DD1, 0x0CD66A97, 0x924B7704, 0xCB35BEFA } } },
        { { { 0x5EDBF131, 0x177A2B28, 0x70FF44B6, 0xAAD864A8, 0xF04A8294, 0x5ED71AA6, 0x70FF449E, 0x17550ACD } } },
        { { { 0xA7DA1F62, 0x49748AF7, 0x6D4B869C, 0x19C1DD29, 0xE8B3BECD, 0xA7D380C0, 0x6D4B86B5, 0x495BAB6F } } },
        { { { 0x010BA160, 0xC35206A7, 0xE9ED18AA, 0xDC3C0F4B, 0x96D51133, 0x010C4072, 0xE9ED188D, 0xC37D2700 } } } } },
      0x00000004, PAL_TEXT_LEVEL_NAMES + 2, 0x00000000 },
    { { {
        { { { 0xC2D57C20, 0x921BDF8A, 0x85A4912D, 0x6ABE6B7F, 0x2D06608C, 0xC2D83BEF, 0x85A49107, 0x9250DB9B } } },
        { { { 0xA2840209, 0x861ABE70, 0xDB114E79, 0x82678892, 0x554742B6, 0xA28F5FEB, 0xDB114E52, 0x8651BAB1 } } },
        { { { 0x8C9D658A, 0xF75C1883, 0x0379D48E, 0x702C6931, 0x24845416, 0x8C9A0C4F, 0x0379D4A3, 0xF7171F9E } } },
        { { { 0x22E01AF6, 0xE00567E5, 0xA79F72FB, 0x24F5A9BD, 0x0F26B131, 0x22E73AAB, 0xA79F72D5, 0xE04E6F8A } } },
        { { { 0x860192E9, 0x5C6345DC, 0x34F5A21A, 0xDD09C875, 0x11B2BD4A, 0x8608B6A3, 0x34F5A236, 0x5C284287 } } } } },
      0x00000100, PAL_TEXT_LEVEL_NAMES + 3, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xA239450B, 0x79237B70, 0xB4FF07A6, 0xD8194E4B, 0xEE5E3F6F, 0xA232FDD9, 0xB4FF0789, 0x796622C0 } } },
        { { { 0xC944109D, 0x83BBFA9F, 0x13B08A74, 0xCA5A78D0, 0x03D39831, 0xC94DB6FB, 0x13B08A44, 0x83FEAD5C } } },
        { { { 0x441478E6, 0xBD46F305, 0xB1A7914C, 0x3E46B36B, 0xBAD6536E, 0x441E37F9, 0xB1A7917E, 0xBD03AA90 } } },
        { { { 0x685EB6EC, 0x54A04E48, 0xFEEA762D, 0xC238D6A0, 0xF65388B3, 0x6852572B, 0xFEEA761E, 0x54E519BF } } },
        { { { 0x3F0801B4, 0xCBFBD509, 0x67867C85, 0xC8A953D0, 0xB8C073DE, 0x3F0F75BB, 0x67867CB4, 0xCBBE891E } } } } },
      0x00000101, PAL_TEXT_LEVEL_NAMES + 4, 0x00000000 },
    { { {
        { { { 0xE2838571, 0x6CF364DC, 0x124B50F4, 0x196A71D9, 0x0AC83680, 0xE28B52CE, 0x124B50C0, 0x6CCF0D49 } } },
        { { { 0x58D92A55, 0x955B3034, 0x42654B2D, 0x07630E57, 0x8D61FFAE, 0x58D1597B, 0x42654B18, 0x956740C3 } } },
        { { { 0x155FEB76, 0x780FCDD3, 0x92304CEE, 0x1C0DCE20, 0x95E3447F, 0x15595AF8, 0x92304CD9, 0x7833BCCA } } },
        { { { 0xF90B9ED1, 0xD81E90D1, 0x5ECC6215, 0xB53DA06E, 0x6AE57D02, 0xF90053E0, 0x5ECC622D, 0xD822FCA9 } } },
        { { { 0x49791C53, 0xB784160D, 0xCFAA5390, 0xA98CD561, 0xA2F4FC98, 0x497058D1, 0xCFAA53A6, 0xB7B87ACD } } } } },
      0x00000102, PAL_TEXT_LEVEL_NAMES + 5, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x763CEA3F, 0x053C5E22, 0x98FEBDCB, 0xAA8C0CDB, 0x1EDE27DD, 0x763A2F7F, 0x98FEBD86, 0x056ED3BA } } },
        { { { 0xA4D73A49, 0x74220664, 0xE6D781F7, 0xDD923707, 0x647F2AD3, 0xA4DF91C8, 0xE6D781B9, 0x7470979C } } },
        { { { 0x5E023869, 0xDF588774, 0xD54D9451, 0x526507B2, 0x00AACD9F, 0x5E09C162, 0xD54D9401, 0xDF0A15E0 } } },
        { { { 0xD1D98FB4, 0x69F3925C, 0xFF233B19, 0xA7B15CCE, 0xBE4BA53A, 0xD1DE070A, 0xFF233B48, 0x69A1034D } } },
        { { { 0x80D9112C, 0x57510126, 0xC3DD50C4, 0x348E960A, 0x9A1F0655, 0x80DF7F69, 0xC3DD508B, 0x570391ED } } } } },
      0x00000103, PAL_TEXT_LEVEL_NAMES + 6, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x6F012941, 0x880A185C, 0xB76BA979, 0x13D0F2A0, 0x5C344FC1, 0x6F08ED5B, 0xB76BA947, 0x883D858D } } },
        { { { 0x2844D226, 0xA929BEC2, 0x264501BF, 0x504773ED, 0x3CF48EDF, 0x284CF805, 0x26450180, 0xA91E25BD } } },
        { { { 0xA1BB80D3, 0x60182D29, 0xF28E2879, 0x78DDD090, 0xDA5FE24A, 0xA1BC6E68, 0xF28E2838, 0x602F8C29 } } },
        { { { 0xD88A0589, 0xB67CC906, 0x4F41DC37, 0xB133A08D, 0x9284F416, 0xD883F59B, 0x4F41DC75, 0xB64B69C6 } } },
        { { { 0xFE6EEAE2, 0xF4E4BC64, 0xB7AB7C24, 0x1B165654, 0x81F933B3, 0xFE68660A, 0xB7AB7C64, 0xF4D319A4 } } } } },
      0x00000104, PAL_TEXT_LEVEL_NAMES + 7, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xBB091750, 0xFAAEFD73, 0xC3AFE088, 0x18DC8E1F, 0x65504831, 0xBB05E50B, 0xC3AFE0B1, 0xFA974CCB } } },
        { { { 0xC33B5871, 0xAC164A41, 0x65BDFCD6, 0x6A865540, 0xF3183E35, 0xC330235A, 0x65BDFCEC, 0xAC2FFE6D } } },
        { { { 0xA3652AFD, 0x71B2096A, 0xF8B6D980, 0x031CD0C0, 0x87075850, 0xA3693192, 0xF8B6D9BC, 0x718BBFEB } } },
        { { { 0x7FCBB07B, 0x1ACA056F, 0xC14B74EA, 0xE1C924D9, 0x7BCDE43B, 0x7FCCFA07, 0xC14B74D7, 0x1AF3B8DD } } },
        { { { 0x921A4DE9, 0x2DA86D21, 0x66135CFB, 0xD1A2A525, 0x1B6138FB, 0x921DD054, 0x66135CC0, 0x2D91D4BB } } } } },
      0x00000105, PAL_TEXT_LEVEL_NAMES + 8, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x1D7AEEF5, 0x93AD230C, 0x3A87270F, 0x3E7E7503, 0xB896D7BB, 0x1D71CDDD, 0x3A872747, 0x93A1E19B } } },
        { { { 0xFDF72C05, 0x95C37FD6, 0x72A8C983, 0x3147607F, 0x07B0F504, 0xFDF2D6D3, 0x72A8C9CA, 0x95CFC21A } } },
        { { { 0x1C0E7C8E, 0x576B793C, 0xB10DED45, 0xF9A69B23, 0x831B49C5, 0x1C043C79, 0xB10DED0E, 0x5767B98B } } },
        { { { 0x15142554, 0xC102530A, 0xE260A169, 0xE483DB01, 0x98490F03, 0x151D247B, 0xE260A125, 0xC10E914A } } },
        { { { 0xA4B7E43B, 0x8346FE48, 0x38976018, 0x282D15B8, 0x5159C4D1, 0xA4BB77FE, 0x38976052, 0x834A3EFD } } } } },
      0x00000106, PAL_TEXT_LEVEL_NAMES + 9, LEVEL_FLAG_KEY },
    { { {
        { { { 0x04DB60D7, 0xD92B2131, 0x2C138715, 0x954B1092, 0x1C6DECBF, 0x04DD23F3, 0x2C138756, 0xD915B68D } } },
        { { { 0x2C77BE2C, 0x27490BA9, 0x1C7F5375, 0x41A1BF0C, 0xB9E1E9CF, 0x2C7A9A74, 0x1C7F5331, 0x27779C1F } } },
        { { { 0x1DA8E599, 0x6C49F22F, 0x749A4022, 0x7D1B5870, 0x07632DCB, 0x1DA38DB5, 0x749A4064, 0x6C776887 } } },
        { { { 0xE33572E9, 0x2393423F, 0x40636C02, 0x003C6FEE, 0xF042F379, 0xE333EF1E, 0x40636C45, 0x23ADD80E } } },
        { { { 0x63B5E3ED, 0xBFEAEBA3, 0x1D37F076, 0x84FE8EF8, 0xF66635DE, 0x63BDD211, 0x1D37F033, 0xBFD4729C } } } } },
      0x00000107, PAL_TEXT_LEVEL_NAMES + 10, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x1197F4A8, 0x37DDDB8A, 0xB90D59D4, 0x48D0168D, 0xD78B5BBB, 0x119BF972, 0xB90D5986, 0x37FA8C78 } } },
        { { { 0xC7D21F6E, 0x24966D81, 0x1DDEF813, 0x0CE24FF1, 0xDDC36222, 0xC7D52790, 0x1DDEF840, 0x24B13818 } } },
        { { { 0x59779432, 0x4E931D67, 0x1C068BF9, 0xBBC90154, 0x6FF97D56, 0x597E2A0B, 0x1C068BAC, 0x4EB444DF } } },
        { { { 0x4684EBF9, 0x883DF3D1, 0xA81FCFE3, 0x2AC2F917, 0xD1A91E86, 0x468FEA00, 0xA81FCFB5, 0x881AAAAE } } },
        { { { 0xB0CCFF15, 0x63642D5F, 0xA815B11D, 0x3B246ECB, 0x57E8D1A5, 0xB0C6CA1D, 0xA815B149, 0x63437709 } } } } },
      0x00000108, PAL_TEXT_LEVEL_NAMES + 11, 0x00000000 },
    { { {
        { { { 0x80E838C7, 0x92FB8F33, 0x263324BF, 0x76C45006, 0xC5553721, 0x80E10022, 0x263324E8, 0x92AD1954 } } },
        { { { 0x80058255, 0x1AFF92AE, 0xD8993A73, 0x57417E5C, 0x3808FECF, 0x800EB31D, 0xD8993A2B, 0x1AA901FB } } },
        { { { 0x411C1688, 0xEBF37947, 0x51B6BBEA, 0x27C881AC, 0x9482217D, 0x411B2856, 0x51B6BBB0, 0xEBA5E18B } } },
        { { { 0x6B0843A0, 0xD7FE69A3, 0x5DFDA1FB, 0x78446DD8, 0x265E420C, 0x6B03660B, 0x5DFDA1A0, 0xD7A8FE68 } } },
        { { { 0xB49FB896, 0x969BF518, 0x54E4FAA8, 0x8345E60C, 0x306A15EE, 0xB49455F8, 0x54E4FAF1, 0x96CD621B } } } } },
      0x00000200, PAL_TEXT_LEVEL_NAMES + 12, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xBE08ACD7, 0xF80A6240, 0x2952AAB3, 0xC5DEC207, 0x06F9659E, 0xBE024F17, 0x2952AAEF, 0xF85C00C3 } } },
        { { { 0xCDFF0DF2, 0x8B5BA2C3, 0xBFFB050C, 0x4BE6E97F, 0xACFE6DB9, 0xCDF3C9C2, 0xBFFB0551, 0x8B0DC311 } } },
        { { { 0x1722908F, 0xCD6B9948, 0xAB3ED425, 0x552CC8CB, 0x5F34A578, 0x172BF289, 0xAB3ED47A, 0xCD3DFAE0 } } },
        { { { 0x70E1D492, 0x6672FEA6, 0xDFEB0749, 0x907E2A17, 0x0F28A703, 0x70E8CC53, 0xDFEB0729, 0x662498B8 } } },
        { { { 0x736217C6, 0xBEA61DC9, 0x718C39AF, 0x5A2D555D, 0xFE3C8625, 0x73689ACB, 0x718C39F1, 0xBEF07F98 } } } } },
      0x00000201, PAL_TEXT_LEVEL_NAMES + 13, 0x00000000 },
    { { {
        { { { 0xF53F15BA, 0xC023DE16, 0x31D3F047, 0x2B91A8A0, 0x19F94C92, 0xF5370459, 0x31D3F026, 0xC0655C85 } } },
        { { { 0x447E3654, 0x8A504239, 0xFEC2EE16, 0x8BABB85F, 0x29ECDE94, 0x447688C5, 0xFEC2EE74, 0x8A16C646 } } },
        { { { 0x9B6FDFBC, 0x38F76B71, 0x2CA575FD, 0x693D1A18, 0x81BEFEE3, 0x9B638747, 0x2CA57599, 0x38B1E11C } } },
        { { { 0xC29AE21C, 0x944301AC, 0x306A5F1B, 0x907BD23A, 0xB29E9C56, 0xC2967454, 0x306A5F7E, 0x94058240 } } },
        { { { 0x69693D11, 0x3B2A8219, 0x7F9DF402, 0x6617FC51, 0x64A88BA1, 0x696EA919, 0x7F9DF461, 0x3B6C0555 } } } } },
      0x00000202, PAL_TEXT_LEVEL_NAMES + 14, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x0172A218, 0x5B3D4373, 0x4616A204, 0x2EFC1BCA, 0xE5809C73, 0x0174C405, 0x4616A271, 0x5B049668 } } },
        { { { 0x659AECCB, 0x4EE6F26B, 0xF56E7CAC, 0x8B2B6097, 0xBC938816, 0x659D534B, 0xF56E7CDA, 0x4EDF2405 } } },
        { { { 0xE657DB91, 0x6FE0BBB3, 0xE7FC12E2, 0xD6BC9586, 0x91A89B69, 0xE65E7480, 0xE7FC129A, 0x6FD963B6 } } },
        { { { 0x74DD31D1, 0x770B3BE7, 0x1D6DFBA8, 0x4884FDE2, 0x78792F2C, 0x74D7920F, 0x1D6DFBD1, 0x7732EC34 } } },
        { { { 0x8A4EA3D1, 0x23DFA753, 0x9E334583, 0x82A081EF, 0x3AE0C841, 0x8A420BF8, 0x9E3345F4, 0x23E67F28 } } } } },
      0x00000203, PAL_TEXT_LEVEL_NAMES + 15, LEVEL_FLAG_KEY },
    { { {
        { { { 0x5D60EFEB, 0xF6A7B223, 0xF93821EB, 0x73A167AF, 0xD190B585, 0x5D66B1BC, 0xF9382191, 0xF6999EDD } } },
        { { { 0x12697795, 0x0B7E4850, 0x3D45B700, 0x2A854D59, 0xED5EB656, 0x126F3C4C, 0x3D45B77B, 0x0B4061B9 } } },
        { { { 0xB2F54A34, 0xA54094FB, 0x1BCD565F, 0x9151CC76, 0xE987C662, 0xB2FCDDE8, 0x1BCD5622, 0xA57EBF2B } } },
        { { { 0x5B230EE9, 0x48DA4EA5, 0xFF123121, 0x05661A68, 0xE28E736A, 0x5B2BB822, 0xFF12315F, 0x48E467B4 } } },
        { { { 0x929EB8E0, 0xACE0B362, 0x867A8884, 0xA28EAE6E, 0x4FE63519, 0x92969ABC, 0x867A88F8, 0xACDE8380 } } } } },
      0x00000204, PAL_TEXT_LEVEL_NAMES + 16, LEVEL_FLAG_KEY },
    { { {
        { { { 0xFF16ABFA, 0x413B0BD4, 0x2D245457, 0xE9EBD03F, 0xD55B7DA6, 0xFF1A73B7, 0x2D245431, 0x417F37C2 } } },
        { { { 0x93C3ACF2, 0x708A3107, 0x6BD8B7CA, 0x9E8D0FD0, 0x8503B382, 0x93C80DEC, 0x6BD8B7AD, 0x70CE0AD2 } } },
        { { { 0x07AACA3B, 0x7B64A8D3, 0x56A75D7C, 0x6F4D2FB8, 0x29CEDEF4, 0x07A3C989, 0x56A75D15, 0x7B20E97D } } },
        { { { 0xF07CC10E, 0x585710AC, 0xA7AE807F, 0x4206C1B0, 0xEE332A74, 0xF07BC9DA, 0xA7AE8015, 0x58135550 } } },
        { { { 0x5B1B309A, 0x220A3FE9, 0x43A1B7EF, 0xC21DFCE0, 0xB06E17F4, 0x5B12E1AF, 0x43A1B787, 0x224E7E33 } } } } },
      0x00000205, PAL_TEXT_LEVEL_NAMES + 17, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xD13816A1, 0x5C1F4E51, 0x586C3CA6, 0x524FABAC, 0xCCA45A3E, 0xD1346307, 0x586C3CCD, 0x5C5E128C } } },
        { { { 0xF6C65E96, 0x78F1B4CB, 0x2F0A063F, 0x70421D35, 0xE65C471E, 0xF6CD4D05, 0x2F0A0653, 0x78B0EED4 } } },
        { { { 0x2A981647, 0xEC7F14E3, 0xA6A2D218, 0x1BCE6E3F, 0x77970967, 0x2A9F3CEF, 0xA6A2D276, 0xEC3E4AA8 } } },
        { { { 0x7631B45A, 0xD8C499DC, 0x0264EDC4, 0x08BE37EC, 0xC8990CB9, 0x763D2BA7, 0x0264EDAB, 0xD885C5EB } } },
        { { { 0x5630C268, 0xC6D60D5B, 0x411178CD, 0xD4AD9FC1, 0x0B3623D6, 0x563DC4D1, 0x411178A0, 0xC69752F6 } } } } },
      0x00000206, PAL_TEXT_LEVEL_NAMES + 18, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xE11AFBB8, 0x1D541EF3, 0x85BF064F, 0xBD931B4C, 0xC04A5B7A, 0xE11233FE, 0x85BF063F, 0x1D690244 } } },
        { { { 0x91BCE8C2, 0xE5E1025A, 0xC6748524, 0x75DF0207, 0x2DDDE0F1, 0x91BACED7, 0xC6748555, 0xE5DC1EF0 } } },
        { { { 0x48AE080C, 0xFF3CC98C, 0xD1EAE073, 0x57A87502, 0xD79CE96F, 0x48A5ECD5, 0xD1EAE000, 0xFF01E890 } } },
        { { { 0x5C3F8652, 0x7019EA36, 0x6100C382, 0x54EF3F52, 0xB22581CE, 0x5C3349EB, 0x6100C3F6, 0x7024F457 } } },
        { { { 0xBFAF6F87, 0x5FB7FA12, 0xECD09E68, 0xC3D88C8D, 0x5426913E, 0xBFA50E4D, 0xECD09E1A, 0x5F8ADA43 } } } } },
      0x00000207, PAL_TEXT_LEVEL_NAMES + 19, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xBF61E882, 0xC08F5E7A, 0x89580735, 0x5AB0502A, 0xF1AA61F7, 0xBF6CC58F, 0x8958074A, 0xC0BB02CE } } },
        { { { 0x259FDDBD, 0x30C8C35C, 0x1E08B05E, 0x241B50AE, 0xF1043915, 0x2596A2DA, 0x1E08B0DE, 0x30FC9F5B } } },
        { { { 0xBD2AF446, 0x08A48EBE, 0x3116DA2A, 0x98459214, 0xEE04ED60, 0xBD2DE609, 0x3116DAA8, 0x0890D05D } } },
        { { { 0xE4DE93FE, 0x1B88F007, 0x21C0C146, 0xBD00D36B, 0x78AE4AEC, 0xE4D6C405, 0x21C0C1C5, 0x1BBCAF27 } } },
        { { { 0xDFDA1C4E, 0x70D1AAA5, 0xFB67D559, 0x8BF66919, 0xA917DEEB, 0xDFDC65C1, 0xFB67D5D8, 0x70E5F458 } } } } },
      0x00000208, PAL_TEXT_LEVEL_NAMES + 20, 0x00000000 },
    { { {
        { { { 0xF85D5640, 0xF5FB20B9, 0xE6AF4F96, 0x94682051, 0x69EA43B3, 0xF8500BBF, 0xE6AF4F12, 0xF5B02D4D } } },
        { { { 0x8F1DA77C, 0xCEC77BA1, 0x6F056237, 0x8398B049, 0x7BAE31BD, 0x8F17D508, 0x6F0562B2, 0xCE8C76AC } } },
        { { { 0x43B34B4C, 0x366BAAAF, 0x7E850CF7, 0x2B29EE3A, 0xA1D5AB78, 0x43B419EF, 0x7E850C70, 0x3620BB22 } } },
        { { { 0x18302694, 0x0C65A3C0, 0xA80BBBB4, 0xF7B05C83, 0xEC963673, 0x183A279B, 0xA80BBB3C, 0x0C2EB35E } } },
        { { { 0xE82FD045, 0xDCC1B81D, 0x90BA6089, 0x73F469A5, 0xF6F8789F, 0xE826FED1, 0x90BA600F, 0xDC8AA820 } } } } },
      0x00000300, PAL_TEXT_LEVEL_NAMES + 21, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x81FCF36C, 0x53F00EB7, 0xEE881016, 0x92630880, 0x119C740D, 0x81FAE9ED, 0xEE88109F, 0x53AC957B } } },
        { { { 0xD40445DB, 0x20E2CC6E, 0xA78B5090, 0x5FB63F77, 0x54190DFF, 0xD403F636, 0xA78B501A, 0x20BE5AF8 } } },
        { { { 0xAB601554, 0x9D3A3DD9, 0xC108B3D3, 0x0764BFD5, 0x0A7A6180, 0xAB6AA891, 0xC108B35F, 0x9D66A19E } } },
        { { { 0x5E1D60AE, 0x708DD123, 0xE3D668ED, 0x7B0A4602, 0x0ED7337A, 0x5E146D83, 0xE3D66860, 0x70D1490F } } },
        { { { 0x11CE7C2B, 0xE19AC6E5, 0x857959EA, 0x358307D7, 0xF22CE68F, 0x11C4CE1A, 0x85795961, 0xE1C65F54 } } } } },
      0x00000301, PAL_TEXT_LEVEL_NAMES + 22, 0x00000000 },
    { { {
        { { { 0xD6E1927E, 0x884EF48C, 0xF1D9165F, 0xCDC05512, 0x476E0D43, 0xD6E9DF78, 0xF1D916CC, 0x8802B7A3 } } },
        { { { 0x27AE7115, 0x000C7F2F, 0x2BB9D596, 0x45AA26FC, 0x1FB51448, 0x27A686B3, 0x2BB9D502, 0x00403E30 } } },
        { { { 0xDCCA2A93, 0x98A67D62, 0xA434C23B, 0x4D4CD4A3, 0xBBF717A5, 0xDCCCDE23, 0xA434C2AD, 0x98EA3980 } } },
        { { { 0x7A250471, 0x4653B774, 0x55E2E0B2, 0x3337D2DF, 0x16E63569, 0x7A23EEAB, 0x55E2E025, 0x461FF321 } } },
        { { { 0x93AC22CA, 0x0E4EDF6D, 0xF5C776B4, 0x7F07E740, 0x299D30EA, 0x93AAF91A, 0xF5C77621, 0x0E029B31 } } } } },
      0x00000302, PAL_TEXT_LEVEL_NAMES + 23, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x622D66D7, 0x5B09FD78, 0x18EE0294, 0x89876F9C, 0xDC80B5AE, 0x622725AD, 0x18EE021A, 0x5B5C8160 } } },
        { { { 0xB5429B18, 0x6B540AF5, 0x2B0A1AC2, 0x3413C6A5, 0xE9908A70, 0xB54849C1, 0x2B0A1A4D, 0x6B017297 } } },
        { { { 0xE774B1B3, 0xB0E21AFF, 0xE139133D, 0x1EAB2AE8, 0x22E04E57, 0xE7714CEB, 0xE13913AC, 0xB0B79BCA } } },
        { { { 0x0D1E1E20, 0x3BC78842, 0x748F2EEA, 0xD3180C46, 0x0352D515, 0x0D123DB5, 0x748F2E78, 0x3B92F66C } } },
        { { { 0xAC886A18, 0x5E40DB46, 0xED6840EA, 0xFDA0A7E0, 0x6D0CBFA2, 0xAC826583, 0xED68407A, 0x5E155ACC } } } } },
      0x00000303, PAL_TEXT_LEVEL_NAMES + 24, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xA98F785E, 0x48AD47C7, 0xA05E584D, 0x97DE5FA3, 0x463F90DC, 0xA9881BE9, 0xA05E58EF, 0x48846CB2 } } },
        { { { 0x78F0BF50, 0xB83F1AC4, 0xD48FC1C2, 0xFE55317A, 0x861DFF38, 0x78FDBFFB, 0xD48FC161, 0xB81634E1 } } },
        { { { 0xE1E24D6D, 0x5C9651FC, 0x7A1A5FBA, 0x864C327F, 0xE5923DA4, 0xE1E993A6, 0x7A1A5F1F, 0x5CBF7EF8 } } },
        { { { 0xADF5B39B, 0x41121028, 0x3083C6F3, 0x9B89B6D5, 0x5F9E92A3, 0xADFEC379, 0x3083C655, 0x413B3F8E } } },
        { { { 0x723A7414, 0x4BB01618, 0xE5F53F6A, 0x850D94DF, 0x08013E5F, 0x72304EFD, 0xE5F53FCE, 0x4B993A95 } } } } },
      0x00000304, PAL_TEXT_LEVEL_NAMES + 25, LEVEL_FLAG_KEY },
    { { {
        { { { 0x1D534F67, 0xED4B543C, 0x3B7F313C, 0x5951A543, 0x09C6E5B5, 0x1D5FFF35, 0x3B7F31A4, 0xED02AB04 } } },
        { { { 0x99F2FC25, 0x3BC39BD0, 0xC6DFDD05, 0x72E432E0, 0x35E85D95, 0x99FB7AFF, 0xC6DFDD9C, 0x3B8A6488 } } },
        { { { 0xAE265DB5, 0x826D4C36, 0xE7071B4F, 0x9658ACC5, 0x8BA2DC28, 0xAE2C2171, 0xE7071BD4, 0x82274DDB } } },
        { { { 0xF7A876FB, 0x46E2175A, 0x6002C1D3, 0x45B397F9, 0x3F29C979, 0xF7A0F84A, 0x6002C14F, 0x46ABE88A } } },
        { { { 0x9BB4AC61, 0x61EF2E44, 0x918CEF17, 0x60802AE5, 0x140D62FC, 0x9BB353D9, 0x918CEF8D, 0x61A52D1F } } } } },
      0x00000305, PAL_TEXT_LEVEL_NAMES + 26, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xE84A1EC4, 0x48907D91, 0xFD9B3203, 0x7AF5FE35, 0xC7788F4C, 0xE8427D45, 0xFD9B329E, 0x48D088A9 } } },
        { { { 0xDE2DFDC4, 0xE963D92A, 0x3E5017B7, 0x12B2708A, 0x6E92AEA1, 0xDE21CB66, 0x3E501729, 0xE9232D90 } } },
        { { { 0x6FA27D5F, 0x5271A900, 0xB04B7288, 0x751C1ED6, 0x7B93D0B8, 0x6FAA06F9, 0xB04B7228, 0x52315F73 } } },
        { { { 0x33FD069E, 0xCC0B7046, 0xB0D7BD8C, 0x58038741, 0x47915071, 0x33F45E67, 0xB0D7BD2D, 0xCC4B858A } } },
        { { { 0x0A0680B7, 0x52AEEE75, 0x3A87F034, 0x40C667F1, 0xDC7EF34A, 0x0A0DD462, 0x3A87F0AB, 0x52EE1961 } } } } },
      0x00000306, PAL_TEXT_LEVEL_NAMES + 27, LEVEL_FLAG_KEY },
    { { {
        { { { 0xC688C291, 0x4500934E, 0xDD22F0B7, 0xAA4CEABE, 0x9082E378, 0xC6844779, 0xDD22F010, 0x4519C288 } } },
        { { { 0xF9E23E49, 0xDFCEE52B, 0xA2914B91, 0xE0CC482C, 0x20E7FCFE, 0xF9E4D88E, 0xA2914B39, 0xDFD7B412 } } },
        { { { 0x0B0B88C1, 0x5AEDE485, 0x13E2FA78, 0xB9379373, 0x46E75D87, 0x0B03D7AF, 0x13E2FAD2, 0x5AF4B62E } } },
        { { { 0xB731A090, 0xCB6BD1D5, 0x223FC4C4, 0x1D4AAC1E, 0xFD6B4207, 0xB737B6FE, 0x223FC46F, 0xCB728266 } } },
        { { { 0x2150321F, 0xE3704194, 0xF285BDC4, 0x95AF025B, 0x53804265, 0x2158DA54, 0xF285BD6D, 0xE36912DC } } } } },
      0x00000307, PAL_TEXT_LEVEL_NAMES + 28, LEVEL_FLAG_KEY },
    { { {
        { { { 0x5D2462E4, 0xC6AE7912, 0xD95290AA, 0x15E6532F, 0xBFC97F7A, 0x5D226A1A, 0xD9529006, 0xC6EC553B } } },
        { { { 0xAFDE744B, 0xFF656ED4, 0x4DBE23B7, 0xA1AE90AC, 0x8D0CB3EB, 0xAFD9A396, 0x4DBE231A, 0xFF2740E5 } } },
        { { { 0xE87131CA, 0x5B6948B6, 0x0E25F81A, 0xB1AB5597, 0x96E0765E, 0xE87D5DBB, 0x0E25F8B5, 0x5B2B63CC } } },
        { { { 0x521F3A04, 0xBEB2B427, 0x99AD1428, 0x3E7A45DB, 0x9DB64DA3, 0x5219AEC6, 0x99AD1498, 0xBEF09B46 } } },
        { { { 0xC457CCDA, 0x7E5A42AE, 0x11D435AF, 0xA729E31F, 0xB5257A49, 0xC450027D, 0x11D43501, 0x7E1872EC } } } } },
      0x00000308, PAL_TEXT_LEVEL_NAMES + 29, 0x00000000 },
    { { {
        { { { 0x21382597, 0xA9A16F27, 0x51CD99E1, 0xB2FB3A58, 0x1165D04B, 0x213EA495, 0x51CD9950, 0xA9F6DD00 } } },
        { { { 0xD61AF121, 0x73480BD9, 0xEFE59E03, 0x6199A233, 0xC8AD2C95, 0xD617A338, 0xEFE59EB1, 0x731FBB57 } } },
        { { { 0x3431692A, 0x153E7F66, 0x646F6690, 0xE2826B5F, 0x54831E7A, 0x3438B39A, 0x646F6624, 0x1569CDD7 } } },
        { { { 0x819A31F9, 0xF4ADCA87, 0xF80F3719, 0x4DA9B8D3, 0xF635D655, 0x8191A4C1, 0xF80F37AC, 0xF4FA7857 } } },
        { { { 0x64050E1C, 0x96206260, 0x92312333, 0x2E32F054, 0xD8D9A8B4, 0x64083A9C, 0x92312380, 0x9677D059 } } } } },
      0x00000400, PAL_TEXT_LEVEL_NAMES + 30, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xCECB0B92, 0x7732CE3F, 0xB58BC3D9, 0x5E42F469, 0x133635AF, 0xCECD580D, 0xB58BC36F, 0x777D227B } } },
        { { { 0x6E1CB742, 0x36001F35, 0x40604801, 0xE551FA8E, 0x6F470757, 0x6E1433F1, 0x406048B6, 0x364FF48F } } },
        { { { 0xD2DFC6B1, 0xBB638519, 0x72DF00B0, 0xB45C7F0D, 0x9B782AF5, 0xD2D5917A, 0x72DF0009, 0xBB2C768F } } },
        { { { 0x651BAF7B, 0xFF2DCC09, 0x4B35733D, 0x4578DD50, 0xCD577D96, 0x651001A8, 0x4B357387, 0xFF623CA5 } } },
        { { { 0xE8631AA5, 0xDE8E9F2D, 0x46B75401, 0xEDA67513, 0xA580283E, 0xE86F250A, 0x46B754B9, 0xDEC16E9B } } } } },
      0x00000401, PAL_TEXT_LEVEL_NAMES + 31, 0x00000000 },
    { { {
        { { { 0xC0F23E88, 0x66A702D6, 0x2651309D, 0xE902E54E, 0xD4634180, 0xC0FA7FDB, 0x26513058, 0x66F11E59 } } },
        { { { 0xCAF96C63, 0x4708DA00, 0x86104FD5, 0x6DDAFB3D, 0x364C62AA, 0xCAF02125, 0x86104F13, 0x475EC701 } } },
        { { { 0x62E6961A, 0x2DB8AD97, 0x84AD9A85, 0x81E2C93E, 0xF6400BC3, 0x62EB8EBF, 0x84AD9A4D, 0x2DEEB044 } } },
        { { { 0xB6AD14CE, 0xE5428DD4, 0x952C2F01, 0x2E8A8163, 0xAA487A1F, 0xB6A58C01, 0x952C2FC8, 0xE51491D5 } } },
        { { { 0x5FF492EF, 0x6CBEACD9, 0x366F94FA, 0xF7380784, 0xAAE99A3B, 0x5FFF5391, 0x366F943D, 0x6CE8B370 } } } } },
      0x00000402, PAL_TEXT_LEVEL_NAMES + 32, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xF9D4B4EA, 0xFE80466C, 0x09424EA0, 0x3A2198B4, 0x0AB3FC59, 0xF9DF880F, 0x09424E1B, 0xFEC4D20B } } },
        { { { 0x06D9FE1F, 0x4AF0E705, 0xAB1C3BA1, 0xBC85C15D, 0xBACE19F7, 0x06D31156, 0xAB1C3B1D, 0x4AB47D7A } } },
        { { { 0x431A1FA5, 0xCFD92D95, 0xCA90A222, 0x6BEB91FC, 0x7B022722, 0x4313F933, 0xCA90A29C, 0xCF9DBBD9 } } },
        { { { 0x84BBD19F, 0x422FE460, 0xD0DA52EF, 0x6EC19AE0, 0x30ED4EAC, 0x84B75864, 0xD0DA5250, 0x426B7DC9 } } },
        { { { 0x2CD2D504, 0xD8454241, 0xD78C4B19, 0x0D7306DB, 0x1CB06B39, 0x2CD5AA45, 0xD78C4BA4, 0xD801DC9B } } } } },
      0x00000403, PAL_TEXT_LEVEL_NAMES + 33, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0xAD3426F5, 0x662233EF, 0xE1C14D32, 0x692ABA8F, 0x9052BB34, 0xAD3E3DB4, 0xE1C14DF8, 0x6663B950 } } },
        { { { 0x1F2CD99F, 0x4367624E, 0xFD6049C4, 0x17C4215C, 0x3FB8DC32, 0x1F209647, 0xFD60490F, 0x4326EBCD } } },
        { { { 0x5D7AEDE9, 0x9A049D55, 0x9542D783, 0xCE3C6BE3, 0x8B829B44, 0x5D7D1B7C, 0x9542D74E, 0x9A45135A } } },
        { { { 0xBA98E741, 0x151F4272, 0x7A2A4A69, 0x3655F0E1, 0x5458D7F8, 0xBA9110AD, 0x7A2A4AA7, 0x155EC888 } } },
        { { { 0xD503866E, 0x78B67D94, 0x6C2164D1, 0xDF401B8B, 0x077D3A66, 0xD50853C6, 0x6C21641D, 0x78F7F019 } } } } },
      0x00000404, PAL_TEXT_LEVEL_NAMES + 34, LEVEL_FLAG_KEY },
    { { {
        { { { 0x99D3FF74, 0x816F8E93, 0x395BA83A, 0x72937EF8, 0x5016E5DD, 0x99D9DB10, 0x395BA8EE, 0x8128BB1E } } },
        { { { 0x720E3369, 0xC80B1BE2, 0x80D5AE20, 0x16A7C49B, 0xC5CFF381, 0x720251D8, 0x80D5AEF5, 0xC84C2EE0 } } },
        { { { 0x2FE56BB2, 0xEFB4591A, 0x0998DAA9, 0x7603181F, 0x81A2E188, 0x2FEC1E16, 0x0998DA7E, 0xEFF3118A } } },
        { { { 0x69828C15, 0x91415DFF, 0xB80E3ABD, 0xC49EDAF2, 0x1C355EE4, 0x698F82F0, 0xB80E3A65, 0x91066AB2 } } },
        { { { 0xA3BE81F7, 0x6FCD7EFA, 0xCB1F2E0C, 0x34D278E9, 0xE4673905, 0xA3B23B87, 0xCB1F2EDA, 0x6F8A492D } } } } },
      0x00000405, PAL_TEXT_LEVEL_NAMES + 35, LEVEL_FLAG_KEY },
    { { {
        { { { 0x71F1ED1D, 0x0B173E73, 0x1C14ECE1, 0x36D3F64D, 0x88CB688B, 0x71F90143, 0x1C14EC21, 0x0B44643E } } },
        { { { 0x46BFEDD1, 0xE0E8D010, 0x7D17E535, 0xDBB38E58, 0x970A473E, 0x46B46423, 0x7D17E5F4, 0xE0BB9FAE } } },
        { { { 0xD6107848, 0xE2A61996, 0x4E00F9B0, 0x296347BB, 0xBC3A589B, 0xD61AE0DE, 0x4E00F973, 0xE2F544C6 } } },
        { { { 0xBF8B074C, 0x72397027, 0x664182BE, 0x51DF7737, 0x285C26A6, 0xBF8DD7C5, 0x6641827A, 0x726A21B3 } } },
        { { { 0x8BDE6231, 0x9CF8FCEB, 0x95D48EDD, 0x0CD29430, 0x9B64FE06, 0x8BD855EC, 0x95D48E1F, 0x9CABAD02 } } } } },
      0x00000406, PAL_TEXT_LEVEL_NAMES + 36, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { {
        { { { 0x779E88BF, 0x788B47AF, 0xCE7F9ACF, 0xD8091C8C, 0xDA803DE5, 0x779836FE, 0xCE7F9A00, 0x78BB8DE7 } } },
        { { { 0x589DE939, 0x1FFA7C83, 0x7F9D78D6, 0xD4E94350, 0xD1FB6889, 0x58954DBB, 0x7F9D7806, 0x1FCAB0E6 } } },
        { { { 0x3C94881C, 0xEE8D2AD0, 0x56CC8E60, 0x47D8D672, 0x7B2B1DA1, 0x3C9D3F26, 0x56CC8EB2, 0xEEBDE141 } } },
        { { { 0xA73416A8, 0xD9C7786A, 0xF0A668D6, 0xB6026FBD, 0xE9CE9976, 0xA733D100, 0xF0A66805, 0xD9F7B13C } } },
        { { { 0xD9C861B6, 0x761C97E3, 0x777481B2, 0x3A7168A9, 0x4D029B40, 0xD9C465E3, 0x77748163, 0x762C5C84 } } } } },
      0x00000407, PAL_TEXT_LEVEL_NAMES + 37, LEVEL_FLAG_KEY },
    { { {
        { { { 0xB8447566, 0x5B99E6E4, 0xCEBC52A0, 0xE9AD185C, 0xF6560D54, 0xB84F3307, 0xCEBC5279, 0x5BBAF1A6 } } },
        { { { 0x38CE009A, 0xA4746D51, 0x638795F2, 0x5314A56F, 0x81D07109, 0x38C4DEE4, 0x63879528, 0xA4577519 } } },
        { { { 0x4C259B80, 0x9E428765, 0x95F74611, 0x75380FFB, 0x28323C24, 0x4C22809B, 0x95F746CD, 0x9E619D01 } } },
        { { { 0xCF942CA2, 0x0CFD1A29, 0x03E5E32E, 0x290B8365, 0x707A068B, 0xCF9DE751, 0x03E5E3F3, 0x0CDE025B } } },
        { { { 0xFC3475E9, 0x2C5F302A, 0xFE3E30AF, 0xD090BAA2, 0x89FDF666, 0xFC31807D, 0xFE3E3074, 0x2C7C2891 } } } } },
      0x00000408, PAL_TEXT_LEVEL_NAMES + 38, 0x00000000 },
    { { {
        { { { 0xC2E060CA, 0xBA01B310, 0x8D833DD6, 0x3C092CBD, 0xF375C361, 0xC2E7C52E, 0x8D833D08, 0xBA320FAD } } },
        { { { 0xD5E2D8C9, 0x50799CC7, 0xBAC0A1D4, 0x25931C9B, 0xE4B6F2AE, 0xD5EEF7F3, 0xBAC0A10B, 0x504A2281 } } },
        { { { 0x178AAD53, 0x63A20889, 0x275FD79B, 0x6F794407, 0x5C5174C4, 0x1786B954, 0x275FD77A, 0x6391B626 } } },
        { { { 0x58362AD8, 0x0E071B05, 0xF794190A, 0x929CE28C, 0x89AB8D71, 0x583D3167, 0xF79419E8, 0x0E34DA24 } } },
        { { { 0x573336C5, 0xEDD64446, 0x7798EB9A, 0x8E89D980, 0x54533037, 0x573E76A3, 0x7798EB7A, 0xEDE584D7 } } } } },
      0x00000500, PAL_TEXT_LEVEL_NAMES + 39, 0x00000000 },
    { { {
        { { { 0x8BE5878A, 0xE1D7731E, 0x161DBC14, 0x23EF8079, 0xB0994F4B, 0x8BEE2D12, 0x161DBCF7, 0xE1CD29ED } } },
        { { { 0xD4FBD0C6, 0xE2907C2B, 0xDCA782DE, 0xDFB7C648, 0xCF6EADE9, 0xD4F1DBA6, 0xDCA7823A, 0xE28A273C } } },
        { { { 0xBB9549DD, 0xC3EAC27B, 0xA424D506, 0xD1598A05, 0x4E5C27C1, 0xBB935BEE, 0xA424D5E0, 0xC3F09C76 } } },
        { { { 0x0A99CB96, 0x990CB39D, 0x55348670, 0x1CD47B31, 0x7567339C, 0x0A9F7190, 0x55348697, 0x9916EF66 } } },
        { { { 0x3D98EFEF, 0xF4F8AEDA, 0x68D31269, 0x21B1984D, 0x0FB7E6C8, 0x3D93991F, 0x68D3128C, 0xF4E2F352 } } } } },
      0x00000502, PAL_TEXT_LEVEL_NAMES + 40, 0x00000000 },
    { { {
        { { { 0xB5069BA2, 0x2E023A0E, 0x5407C537, 0x506B989D, 0x61B72840, 0xB501A976, 0x5407C5DF, 0x2E2B86AC } } },
        { { { 0xE4A617DB, 0xCF82BCC9, 0x4CE15DDA, 0x345BC252, 0xB727C57A, 0xE4AA5E75, 0x4CE15D33, 0xCFAB0187 } } },
        { { { 0x2A9A46B9, 0xF34425D3, 0x96ECCD34, 0x855F9479, 0x4CDB29D8, 0x2A90C05A, 0x96ECCDDF, 0xF36D9A68 } } },
        { { { 0x86A75987, 0x545DE546, 0xF7ADD5B2, 0x01D7BA6E, 0x3212FC93, 0x86ABA306, 0xF7ADD55E, 0x547458B6 } } },
        { { { 0x0A18A336, 0xC116BB9F, 0xF7D365DF, 0x0563BAEE, 0x34262011, 0x0A120F30, 0xF7D36535, 0xC13F7B03 } } } } },
      0x00000503, PAL_TEXT_LEVEL_NAMES + 41, 0x00000000 },
    { { {
        { { { 0x3E138772, 0x84455CA0, 0x26559973, 0x483D6A5B, 0xE25395D3, 0x3E1880A8, 0x2655999E, 0x844E03B3 } } },
        { { { 0x69BB2249, 0x15CD481D, 0x36E49F99, 0xF4D18C9A, 0x4D98D51E, 0x69BC2406, 0x36E49F77, 0x15C61709 } } },
        { { { 0x3A97A2C4, 0xDAB07344, 0x2F9992F1, 0xF7E3B85E, 0xE1F9EA8E, 0x3A910469, 0x2F999201, 0xDABB2DC8 } } },
        { { { 0x1D0F74C4, 0x507B19CD, 0x68B81B57, 0x24FCF2BD, 0xA926AB61, 0x1D037F90, 0x68B81BA6, 0x507079E1 } } },
        { { { 0x32D18336, 0xFAB311B0, 0x3E1B03CA, 0x7C1E3369, 0x4F92BD5D, 0x32D6FF8D, 0x3E1B0325, 0xFAB8703A } } } } },
      0x00000504, PAL_TEXT_LEVEL_NAMES + 42, 0x00000000 },
    { { {
        { { { 0x5492AAC1, 0x99A7A504, 0x44DFC253, 0x00D70E42, 0xCE4521C7, 0x549B3A39, 0x44DFC2A1, 0x998868DC } } },
        { { { 0xB8917D0E, 0xCA652186, 0xE741ADDA, 0x0C9AF902, 0xCD4F391C, 0xB897D7A4, 0xE741AD29, 0xCA4AEFE6 } } },
        { { { 0x5D085A9F, 0x1EE59139, 0x49E5450F, 0x4A61D1A0, 0x12C43D2D, 0x5D0274BB, 0x49E545FA, 0x1ECA5FE1 } } },
        { { { 0x7CFC7ACD, 0x0D4D17E8, 0xE27F1180, 0x219C8AD5, 0x26C5816B, 0x7CFB9D1B, 0xE27F1176, 0x0D62C767 } } },
        { { { 0x606D8C5D, 0x8C04C0C3, 0x3A330D76, 0x4D00E7D7, 0xB237E01C, 0x60655C87, 0x3A330D82, 0x8C2B105D } } } } },
      0x00000505, PAL_TEXT_LEVEL_NAMES + 43, 0x00000000 },
    { { {
        { { { 0xB0D6CBF5, 0x846CC390, 0x650E614D, 0x166E6C28, 0xFD760190, 0xB0DEA77B, 0x650E61BA, 0x8441BCAA } } },
        { { { 0xC38FDC6A, 0x4CFE4B42, 0x8CA9D076, 0x9F425043, 0x92017B6C, 0xC387D728, 0x8CA9D08E, 0x4CD3C940 } } },
        { { { 0xE3E36F09, 0xB3BA4A4D, 0x8018BCC4, 0xC39F76E9, 0x695CAF05, 0xE3E8EC58, 0x8018BC3E, 0xB397C830 } } },
        { { { 0xE138D02B, 0xA40581EA, 0x5B9146AF, 0x41F9F54A, 0x65E2C997, 0xE13F7D67, 0x5B914654, 0xA4280545 } } },
        { { { 0x4CB2CAE9, 0x1D34078F, 0x052F1245, 0x7D61FAF4, 0xF7EC4D4A, 0x4CBAF05B, 0x052F12BC, 0x1D1987F5 } } } } },
      0x00000506, PAL_TEXT_LEVEL_NAMES + 44, 0x00000000 },
    { { {
        { { { 0xE06040B2, 0x701B86FB, 0x88FAAD10, 0x3E95C9CE, 0xC47E7D10, 0xE06A2AED, 0x88FAADEC, 0x702CCB47 } } },
        { { { 0xA85A929C, 0x2351F3E7, 0x3D8494C1, 0x2FBDA149, 0x14E0B7AD, 0xA85272AA, 0x3D84943C, 0x2366BF24 } } },
        { { { 0x74BC8172, 0x61C2C995, 0x8BEF0D3F, 0x855FFDE2, 0x41454D17, 0x74B0FCA0, 0x8BEF0DC0, 0x61F59AD6 } } },
        { { { 0x0D34C9E9, 0x7615A5C8, 0x38BE4E89, 0x2973BFC7, 0x34C84709, 0x0D3DA466, 0x38BE4F89, 0x7622EA72 } } },
        { { { 0x79E69C7D, 0xCBAAAEAF, 0x26351E7C, 0xC2CCFE52, 0xB28D09BA, 0x79E06244, 0x26351E82, 0xCB9DFF3F } } } } },
      0x00000508, PAL_TEXT_LEVEL_NAMES + 45, 0x00000000 },
};
#else
extern const LevelInfo g_levelInfos[46] = {
    { { 0xFDC02D54, 0x0AB32899, 0x6BD9B0B8, 0x3C8FB5B8, 0x02EF0F96, 0xFDCCA9C0, 0x6BD9B0AD, 0x0AB165D8 }, 0x00000002, g_levelNameSplash, 0x00000000 },
    { { 0x70692A0C, 0x7C1ADFDF, 0x8DDAB8A2, 0xFEC7AC06, 0xCF2C336D, 0x7065AED2, 0x8DDAB8A8, 0x7C53A53E }, 0x00000003, g_levelNameParisFrance, 0x00000000 },
    { { 0x2F5A2B8C, 0x7C1B2134, 0xF6CA6520, 0x75002C27, 0xB708AA18, 0x2F5705BF, 0xF6CA6529, 0x7C35CE16 }, 0x00000004, g_levelNameTheHideout, 0x00000000 },
    { { 0x21AE2EFD, 0x8032D4F4, 0x57308A08, 0xFCC368AF, 0x5AE57D3A, 0x21A31573, 0x57308A2D, 0x8078262F }, 0x00000100, g_levelNameAStealthyApproach, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x3A18A984, 0x43DF3FC4, 0x462872FD, 0x368F2E0E, 0xC389BEF7, 0x3A1358E8, 0x462872DB, 0x439A73E7 }, 0x00000101, g_levelNameProwlingTheGrounds, 0x00000000 },
    { { 0x8AFD3960, 0xAC2F4521, 0xF66CA215, 0x7550F254, 0x1C0429D2, 0x8AF1EF1F, 0xF66CA234, 0xAC131937 }, 0x00000102, g_levelNameHighClassHeist, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0xFA00A4D4, 0x2B9592C6, 0x19333451, 0xF3021496, 0xED95088F, 0xFA0CDD98, 0x19333475, 0x2BC71397 }, 0x00000103, g_levelNameIntoTheMachine, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x55782648, 0x7C38E297, 0x6512C668, 0xB5AF751C, 0x49FAB8FB, 0x55741958, 0x6512C648, 0x7C0F6898 }, 0x00000104, g_levelNameACunningDisguise, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x5ED07C40, 0x4ACAA4FF, 0x4CF76E84, 0xDF64A3A2, 0xA0F55FC3, 0x5EDC7797, 0x4CF76E9B, 0x4AF304E9 }, 0x00000105, g_levelNameTheFireDownBelow, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x59A2D291, 0x6F41BEA4, 0xCEEE7857, 0xBF734963, 0x588DB2A7, 0x59AF9F96, 0xCEEE7870, 0x6F4D10EA }, 0x00000106, g_levelNameTreasureInTheDepths, LEVEL_FLAG_KEY },
    { { 0x0AF17BCA, 0x357EBDDD, 0x65AEC442, 0x209BF707, 0x2AA7CBEF, 0x0AFDDFA6, 0x65AEC46A, 0x354038F4 }, 0x00000107, g_levelNameTheGunboatGraveyard, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0xBD799A28, 0xBB675614, 0xA2CFD3E5, 0x18D9F2E5, 0x1C494DB2, 0xBD75AA4A, 0xA2CFD3C7, 0xBB4013AF }, 0x00000108, g_levelNameTheEyeOfTheStorm, 0x00000000 },
    { { 0x9443A65C, 0x6A8C5C73, 0xF461374C, 0xB7E0CF07, 0x32B103EF, 0x94481DBB, 0xF4613740, 0x6ADA3CC7 }, 0x00000200, g_levelNameARockyStart, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0xB2C1322F, 0x027AF1AE, 0x73D1F95C, 0x7EDA6F1F, 0x65366029, 0xB2CDECDB, 0x73D1F953, 0x022CC41B }, 0x00000201, g_levelNameMuggshotsTurf, 0x00000000 },
    { { 0xF6AA3766, 0x6EE44033, 0xC8CEDC91, 0xF54C0C2A, 0x413C17A4, 0xF6A6DD11, 0xC8CEDC9F, 0x6EA20BE1 }, 0x00000202, g_levelNameBoneyardCasino, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x96B81254, 0x87BFCA5D, 0x16A6D62F, 0x976F1995, 0xFE4CA8EC, 0x96B4DC09, 0x16A6D63D, 0x87866960 }, 0x00000203, g_levelNameMurraysBigGamble, LEVEL_FLAG_KEY },
    { { 0xE3D43512, 0x27982FB7, 0x516A4462, 0x7C1565F7, 0x1DEDAD16, 0xE3D8C137, 0x516A4471, 0x27A5D3A9 }, 0x00000204, g_levelNameAtTheDogTrack, LEVEL_FLAG_KEY },
    { { 0x3F452A5A, 0xE7DFCB19, 0x3D2FF024, 0x0A466EB9, 0xADD4FA33, 0x3F487850, 0x3D2FF034, 0xE79BCC30 }, 0x00000205, g_levelNameTwoToTango, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x27EEDC0C, 0x42D1114A, 0x2AFB9928, 0xAACE171D, 0xE50F8A06, 0x27E220C6, 0x2AFB9939, 0x4290349A }, 0x00000206, g_levelNameStraightToTheTop, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0xB3590529, 0x2936FC1F, 0xE38710D4, 0xC8802051, 0xF19B17C4, 0xB35516D2, 0xE38710C0, 0x290A1469 }, 0x00000207, g_levelNameBackAlleyHeist, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x21CADA41, 0x635F5DD8, 0x1756DB03, 0x3DE92F94, 0x3CC24DD3, 0x21C12619, 0x1756DB0E, 0x636B749E }, 0x00000208, g_levelNameLastCall, 0x00000000 },
    { { 0x4792B776, 0xDB3479C6, 0xD5D60AD4, 0x49270025, 0x0648E89D, 0x479ED350, 0xD5D60AFD, 0xDB7E83B6 }, 0x00000300, g_levelNameTheDreadSwampPath, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x70F7F5BA, 0xF3A4A6F8, 0x2B0CE758, 0x1B2E85EF, 0x941D6918, 0x70FAF97B, 0x2B0CE775, 0xF3F82427 }, 0x00000301, g_levelNameTheSwampsDarkCenter, 0x00000000 },
    { { 0x4288AE87, 0xF946ECEE, 0x2EC30CB4, 0x9FDEF57C, 0xF31E36E5, 0x42840398, 0x2EC30C85, 0xF90AC054 }, 0x00000302, g_levelNameTheLairOfTheBeast, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x18553E3D, 0x147C896A, 0x2A4B495D, 0x98E7B7BC, 0xAD4148A7, 0x1859FC84, 0x2A4B4971, 0x1429F912 }, 0x00000303, g_levelNameAGraveUndertaking, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x14ADD7B5, 0x26637BFA, 0xF61DDB5C, 0xC6091F6E, 0x0E0C8BE4, 0x14A09263, 0xF61DDB73, 0x264A610B }, 0x00000304, g_levelNamePiranhaLake, LEVEL_FLAG_KEY },
    { { 0xD5FA54DB, 0x352BF531, 0xF504CCE4, 0xA52CA674, 0x56FC4BC8, 0xD5F64852, 0xF504CCD4, 0x35621799 }, 0x00000305, g_levelNameDescentIntoDanger, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0xFC736514, 0x7BDCD02C, 0x07BCD396, 0x04D7BB91, 0xABA60A6C, 0xFC7F3E08, 0x07BCD3B8, 0x7B9C0BDE }, 0x00000306, g_levelNameAGhastlyVoyage, LEVEL_FLAG_KEY },
    { { 0x552F9A6D, 0x851FEF4D, 0x7ED446BB, 0xD56439EA, 0xEE405DE8, 0x5523D7FF, 0x7ED44690, 0x8506AECD }, 0x00000307, g_levelNameDownHomeCooking, LEVEL_FLAG_KEY },
    { { 0x631E0C66, 0x786F0552, 0x5CD8547B, 0x790F7F64, 0xE5763F4F, 0x6315D77D, 0x5CD85451, 0x782D1F0A }, 0x00000308, g_levelNameADeadlyDance, 0x00000000 },
    { { 0xDDE3089F, 0xF6445E0B, 0x839A18B5, 0x12B38073, 0x24AD5171, 0xDDEE11AF, 0x839A18A3, 0xF613C5C4 }, 0x00000400, g_levelNameAPerilousAscent, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x09FCA124, 0x2FDB235A, 0x4E7C6634, 0x244D8BD6, 0xA817793B, 0x09F0CF50, 0x4E7C662D, 0x2F94FF1B }, 0x00000401, g_levelNameInsideTheStronghold, 0x00000000 },
    { { 0x073DAB55, 0x33416024, 0x8CC5FB13, 0x38B05273, 0x2EBC58F1, 0x07364F1B, 0x8CC5FB08, 0x33176720 }, 0x00000402, g_levelNameFlamingTempleOfFlame, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x69193071, 0x64C2907F, 0x9D7744B7, 0x0D7B899C, 0xBCDFE0BF, 0x691561D2, 0x9D7744A0, 0x6486EFC7 }, 0x00000403, g_levelNameTheUnseenFoe, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x31C24155, 0x2A93133E, 0xF733F040, 0x1C2232DE, 0xB2A034DB, 0x31CF6446, 0xF733F05C, 0x2AD267C8 }, 0x00000404, g_levelNameTheKingOfTheHill, LEVEL_FLAG_KEY },
    { { 0x55F238FD, 0xA436D1AD, 0xF5C88A4C, 0x1862E8EB, 0xD61AFAD8, 0x55FE1E59, 0xF5C88A52, 0xA471F3B7 }, 0x00000405, g_levelNameRapidFireAssault, LEVEL_FLAG_KEY },
    { { 0x2390CCDD, 0xE7ABA666, 0x0A8E45C4, 0x6643FE22, 0x97D2FB1E, 0x239B04E5, 0x0A8E45DE, 0xE7F898A4 }, 0x00000406, g_levelNameDuelByTheDragon, LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT | LEVEL_FLAG_SPRINT },
    { { 0x0F84BC15, 0x5C2652BF, 0xBD31382E, 0x11FED1F7, 0xB4E14DA6, 0x0F880B96, 0xBD313833, 0x5C16E898 }, 0x00000407, g_levelNameADesperateRace, LEVEL_FLAG_KEY },
    { { 0xE4806B75, 0x1DE290C8, 0xDFCAEBC4, 0x4A1C6170, 0x71E1A8DE, 0xE48C2D92, 0xDFCAEBDC, 0x1DC193FE }, 0x00000408, g_levelNameFlameFu, 0x00000000 },
    { { 0xD5B67B6A, 0x4854289A, 0xE1FCA832, 0x4F3C70E6, 0x2C782027, 0xD5BA4D2A, 0xE1FCA83A, 0x48678D7B }, 0x00000500, g_levelNameAHazardousPath, 0x00000000 },
    { { 0xCB5C1CD2, 0x7DA13F74, 0xD29AD321, 0x41CC84D6, 0x212F6EC3, 0xCB50A252, 0xD29AD326, 0x7DBB77CD }, 0x00000502, g_levelNameBurningRubber, 0x00000000 },
    { { 0x36E5CD84, 0x066ED834, 0x3DA04171, 0x7BE81ABD, 0x86A774CA, 0x36EE1EF8, 0x3DA04177, 0x06477F5B }, 0x00000503, g_levelNameADaringRescue, 0x00000000 },
    { { 0x981B0998, 0x35E939CD, 0xE0016E8A, 0x7210407C, 0x923436E4, 0x9816461F, 0xE0016E88, 0x35E27074 }, 0x00000504, g_levelNameBentleyComesThrough, 0x00000000 },
    { { 0x48C10A2C, 0xED11F262, 0xBF175611, 0x9D181905, 0x86D2E9A9, 0x48CC0FF3, 0xBF175614, 0xED3E4BF8 }, 0x00000505, g_levelNameATemporaryTruce, 0x00000000 },
    { { 0x9EAE1C3C, 0xC2FEDE9B, 0x2AFD4D95, 0x573AF42F, 0xA18F6572, 0x9EA328CC, 0x2AFD4D91, 0xC2D3B7FC }, 0x00000506, g_levelNameSinkingPeril, 0x00000000 },
    { { 0xAC0C665D, 0x524AA938, 0x33CB5B57, 0xE1FFC9B9, 0x35BE9ACD, 0xAC006598, 0x33CB5B54, 0x527D9E86 }, 0x00000508, g_levelNameAStrangeReunion, 0x00000000 },
};
#endif
#ifdef VERSION_EU
// PAL: the key record ids of the stream voices, where US has the key records themselves.
extern const s32 g_streamVoiceKeys[7] = { 7, 8, 9, 10, 11, 12, 13 };
#else
extern const KeyRecord g_streamVoiceKeys[7] = {
    {0x239C1F4B, 0x4F1B6BCE, 0x332880C9, 0xDC1FC810, 0xB3EF7189, 0x239FB500, 0x332882F6, 0x4F1B486E},
    {0x674A1AEF, 0xEAAAB4AD, 0xCE2EF724, 0xB0B61237, 0x30E7A079, 0x67448204, 0xCE2EF564, 0xEAAA8C7D},
    {0x9FFD39A4, 0x92C0B086, 0x1904453E, 0x13763226, 0x52A098D3, 0x9FFD0941, 0x1904477F, 0x92C08E66},
    {0x631F4A84, 0xB9572D78, 0xA364788C, 0xBAF57CFC, 0xB7D7C188, 0x63176250, 0xA3647ACE, 0xB9571298},
    {0x816C657F, 0xB563A94D, 0x90993FD9, 0x2B5164CE, 0xA46DB733, 0x81696BC7, 0x90993D9A, 0xB563EFCD},
    {0xD4312CB4, 0xC376AE2A, 0x8D50D2C3, 0xC7A8D28C, 0x39A7CE66, 0xD422EB19, 0x8D50D087, 0xC3769B7A},
    {0x3909A2A2, 0xDA5D87C2, 0xC3446569, 0x59D126B9, 0x6943323B, 0x390995E6, 0xC344672C, 0xDA5DAE02}
};
#endif
extern const char g_scrambledPassword[24] = "@KFWHJGL";
extern const Mat3 g_identityMatrix = { { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } } };
extern const PaddedMat4A g_identityMatrix4 = { { { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } } };
#ifdef VERSION_EU
// PAL's memory card icon key.
extern const KeyRecord g_memoryCardIconKey = { 0xB9515250, 0xE261EAE1, 0x6BDDC59B, 0xD8A53953, 0x2F813160, 0xB9506E58, 0x6BDDC598, 0xE261BE79 };
#else
extern const KeyRecord g_memoryCardIconKey = { 0x80CFADA9, 0x930F4F53, 0x7F1AF6BE, 0x5EAA1EBC, 0xDDC30E98, 0x80DB63DE, 0x7F1AF5F2, 0x930F1BCB };
#endif
#ifdef VERSION_EU
// PAL's key of the logo movie that plays at boot.
extern const IdentityKey g_logoMovieKey = { { { 0x7B8D8CBA, 0xC8592892, 0x8A48CE17, 0xB4B06C49, 0x6DDE070B, 0x7B9CBC8F, 0x8A48CE1F, 0xC8F26896 } } };
#else
extern const IdentityKey g_logoMovieKey = { { { 0xEF312076, 0x53B6BFB5, 0x4846D1FF, 0x0EAD57EE, 0x9E3389D7, 0xEF3E4A62, 0x4846D2BB, 0x531DFFB1 } } };
#endif
#ifdef VERSION_EU
// PAL's movie keys: every key is another.
extern const IdentityKey g_movieKeys[16] = {
    { { { 0x39DE460B, 0xE26E408C, 0x1ECF3598, 0xFD1C7453, 0x84E29AFF, 0x39DD0963, 0x1ECF3589, 0xE7D9C088 } } },
    { { { 0x2D32B794, 0x6C6220C8, 0x4B331A65, 0xFCAF22E2, 0xB9EDB88A, 0x2D3D55B5, 0x4B331A73, 0x690660CC } } },
    { { { 0x2A66C27F, 0x802AF8B3, 0x3414D21B, 0xBD3090D9, 0x70C08245, 0x2A749D73, 0x3414D203, 0x94F238B7 } } },
    { { { 0x8AECED59, 0x32873C05, 0x1DA5EB3B, 0xBE2B5BF9, 0xD2695F4D, 0x8AE87BE9, 0x1DA5EB28, 0x350EBC01 } } },
    { { { 0x722DEB77, 0xEB2C8853, 0x3D6C635B, 0x2E0CD2AF, 0x6F20A69E, 0x722DA294, 0x3D6C6356, 0xE86D0857 } } },
    { { { 0x85237CD6, 0x106EFDE3, 0xD49EF7D3, 0xC8E3745F, 0x0DACE1F0, 0x852C57AB, 0xD49EF7D9, 0x1204FDE7 } } },
    { { { 0x43D49E87, 0x592D2CAF, 0x749E8265, 0xAC19D270, 0x93B33027, 0x43D5FAA2, 0x749E8275, 0x5DEB6CAB } } },
    { { { 0x478EA3E5, 0x0F989FCA, 0xA3FD2534, 0x4CB89C05, 0xC9F88714, 0x478333DD, 0xA3FD253A, 0x0DEF9FCE } } },
    { { { 0x8EDC3D17, 0x1068D795, 0x61AA63EF, 0x236658DB, 0xF2ADCE90, 0x8EDEE2BE, 0x61AA63FD, 0x12955791 } } },
    { { { 0x7BA3D3D5, 0x009F86BF, 0xA98CA7A9, 0x5B32CAC2, 0xD683CFD7, 0x7BAC779B, 0xA98CA7BE, 0x0102C6BB } } },
    { { { 0x2B61AC2A, 0x15C88716, 0x6C770B04, 0x57BF1410, 0xD741E0DB, 0x2B70640C, 0x6C770B03, 0x16314712 } } },
    { { { 0xCEE5B7BD, 0xCB0F7954, 0xFD57DB06, 0xD603E001, 0x24132C5C, 0xCEE57879, 0xFD57DB04, 0xC9BCB950 } } },
    { { { 0x3B1E2E7D, 0x51D7CA3E, 0x79B183EA, 0xC429A43F, 0x768D27AB, 0x3B0F5384, 0x79B183F3, 0x503E4A3A } } },
    { { { 0xCE5DDAA4, 0xA5665B59, 0x576A7E5F, 0x965628A1, 0x41AF8B7F, 0xCE53BA74, 0x576A7E50, 0xA0D69B5D } } },
    { { { 0x54DCAB63, 0xF180BC8D, 0x7B370734, 0x304199AE, 0x4E4DA151, 0x54C9EE8D, 0x7B370738, 0xF30D3C89 } } },
    { { { 0xC6149092, 0x8B884F6E, 0xB39A863A, 0x386F47E1, 0xEF7A1346, 0xC6156C7C, 0xB39A8633, 0x8D9B8F6A } } },
};
#else
extern const IdentityKey g_movieKeys[16] = {
    { { { 0xF5248332, 0x853A4F27, 0x46B9CAE3, 0x13D7C04C, 0x74F101E3, 0xF524CCCD, 0x46B9C9A3, 0x80694F23 } } },
    { { { 0xCE3D9360, 0x2F5524C3, 0xAD69A291, 0xE6559C19, 0x9871938B, 0xCE3E40C9, 0xAD69A1D0, 0x2A3164C7 } } },
    { { { 0xFB4E86C1, 0x6C87A1D9, 0x52316802, 0x5104AFFE, 0xBE64E217, 0xFB5EE14F, 0x52316B3E, 0x7992A1DD } } },
    { { { 0xAA6745EF, 0xE20C5CCD, 0x5C96D810, 0xE02E90DD, 0xD1277036, 0xAA663067, 0x5C96DB2F, 0xEF791CC9 } } },
    { { { 0xFA1F9E5E, 0x536F409D, 0xF496C49E, 0x8DCA8A5D, 0xB23276D3, 0xFA19E5AF, 0xF496C7DB, 0x50670099 } } },
    { { { 0xA2774D68, 0x5B77ECC0, 0x919E5521, 0x27816F4B, 0x4E1FE92F, 0xA27AD384, 0x919E5667, 0x59486CC4 } } },
    { { { 0x93B51720, 0xA36BF0A9, 0x0F49C87D, 0x392C04FD, 0xECDF8673, 0x93B28EFF, 0x0F49CB40, 0xA719B0AD } } },
    { { { 0x052890A7, 0x6DF00199, 0xF4B16A32, 0x80E128F7, 0x7029184B, 0x052D5A2B, 0xF4B1690C, 0x6FBB819D } } },
    { { { 0xEBD27ABC, 0x8EDE98E5, 0x385602E3, 0x6EDAD7CC, 0x3E572A20, 0xEBDD75D0, 0x385601A4, 0x8C1658E1 } } },
    { { { 0xE621B6AA, 0xE129CC90, 0x3B5A84E3, 0x80C4FB2F, 0x26950B04, 0xE622929B, 0x3B5A87AB, 0xE0A90C94 } } },
    { { { 0x078CF2E7, 0xCFBE2AE9, 0x50D22ECE, 0xF5E53F61, 0x0EF768D9, 0x07826A14, 0x50D22D8C, 0xCC0DEAED } } },
    { { { 0x6E916B53, 0xD7899E64, 0xB27D8190, 0xACE3EE23, 0x2E5415B6, 0x6E8167C1, 0xB27D82D3, 0xD50C9E60 } } },
    { { { 0x8E98A2D8, 0x464C9D9A, 0x15CB2951, 0xF0C350EB, 0xB464DC83, 0x8E95F9A5, 0x15CB2A67, 0x478B5D9E } } },
    { { { 0xB804419D, 0x66FAEFB7, 0x07841B81, 0xF7BE8C47, 0x3AF12C8A, 0xB81795B4, 0x078418BB, 0x63B7EFB3 } } },
    { { { 0x92E9986B, 0xD7FD98C1, 0x9A3D4AC0, 0x93483E1B, 0x6D268427, 0x92EF8F9B, 0x9A3D49FB, 0xD59D18C5 } } },
    { { { 0x1B7736BC, 0x08EA9779, 0x9ABAE153, 0x01F1543B, 0x48D846BE, 0x1B72254A, 0x9ABAE26B, 0x0D7F577D } } },
};
#endif
extern void* const g_screenElements[38] = {
    (void*)&g_letterboxElement,
    (void*)&g_binocucomScreen,
    (void*)&g_spinningSpriteElement,
    (void*)&g_livesCaption,
    (void*)&g_clueBottleCaption,
    (void*)&g_keyCountCaption,
    (void*)&g_coinCountCaption,
    (void*)&g_chestCountCaption,
    (void*)&g_minigameCountCaption,
    (void*)&g_raceLapCaption,
    (void*)&g_nitroCountCaption,
    (void*)&g_racePlaceCaption,
    (void*)&g_hackingCodeCaption,
    (void*)&g_hackingHitsCaption,
    (void*)&g_gaugeBarElement,
    (void*)&g_swampSkiffFuelCaption,
    (void*)&g_timerElement,
    (void*)&g_sprintCaption,
    (void*)&g_buttonHintElement,
    (void*)&g_pointerTextCaption,
    (void*)&g_copiedTextCaption,
    (void*)&g_replayPromptElement,
    (void*)&g_mapScreenList,
    (void*)&g_hideoutCaption,
    (void*)&g_movieSelector,
    (void*)&g_pauseMenuElement,
    (void*)&g_leftArcElement,
    (void*)&g_rightArcElement,
    (void*)&g_firstTallyCaption,
    (void*)&g_secondTallyCaption,
    (void*)&g_titleElement,
    (void*)&g_promptElement,
    (void*)&g_itemColumn,
    (void*)&g_mzRubyCallGlyphElement,
    (void*)&g_mzRubyResponseGlyphElement,
    (void*)&g_savingIconElement,
    (void*)&g_completionPercentCaption,
    NULL,
};
#ifdef VERSION_EU
// PAL: no record in the entries (level_entry.h).
extern const LevelEntry g_levelEntries[33] = {
    { 0x00000100, 77.0f, g_levelCredits0100 },
    { 0x00000102, 60.0f, g_levelCredits0102 },
    { 0x00000103, 139.0f, g_levelCredits0103 },
    { 0x00000104, 90.0f, g_levelCredits0104 },
    { 0x00000105, 92.0f, g_levelCredits0105 },
    { 0x00000106, 0.0f, g_levelCredits0106 },
    { 0x00000107, 70.0f, g_levelCredits0107 },
    { 0x00000200, 90.0f, g_levelCredits0200 },
    { 0x00000202, 135.0f, g_levelCredits0202 },
    { 0x00000203, 80.0f, g_levelCredits0106 },
    { 0x00000204, 0.0f, g_levelCredits0204 },
    { 0x00000205, 118.0f, g_levelCredits0205 },
    { 0x00000206, 77.0f, g_levelCredits0102 },
    { 0x00000207, 83.0f, g_levelCredits0207 },
    { 0x00000300, 95.0f, g_levelCredits0300 },
    { 0x00000302, 122.0f, g_levelCredits0302 },
    { 0x00000303, 138.0f, g_levelCredits0303 },
    { 0x00000304, 0.0f, g_levelCredits0304 },
    { 0x00000305, 128.0f, g_levelCredits0305 },
    { 0x00000306, 0.0f, g_levelCredits0306 },
    { 0x00000307, 0.0f, g_levelCredits0307 },
    { 0x00000400, 129.0f, g_levelCredits0400 },
    { 0x00000402, 135.0f, g_levelCredits0402 },
    { 0x00000403, 145.0f, g_levelCredits0403 },
    { 0x00000404, 165.0f, g_levelCredits0404 },
    { 0x00000405, 0.0f, g_levelCredits0405 },
    { 0x00000406, 162.0f, g_levelCredits0406 },
    { 0x00000407, 0.0f, g_levelCredits0407 },
    { 0x00000502, 0.0f, g_levelCredits0502 },
    { 0x00000503, 0.0f, g_levelCredits0503 },
    { 0x00000504, 0.0f, g_levelCredits0504 },
    { 0x00000505, 0.0f, g_levelCredits0505 },
    { 0x00000506, 0.0f, g_levelCredits0506 },
};
#else
extern const LevelEntry g_levelEntries[33] = {
    { 0x00000100, 77.0f, { 0xB4D572D8, 0xF825BBFB, 0xD81D7156, 0x397F5178, 0x728793AF, 0xB4DDCF33, 0xD81D73EC, 0xF8032CCB }, g_levelCredits0100 },
    { 0x00000102, 60.0f, { 0x2D97B868, 0x3B2491E4, 0x149B5E84, 0xED6063AB, 0xEC614227, 0x2D9472EA, 0x149B5C3C, 0x3B063804 }, g_levelCredits0102 },
    { 0x00000103, 139.0f, { 0x7EA0F65C, 0xD2337F06, 0xBE2AFC49, 0x12C36311, 0x7C279683, 0x7EA42098, 0xBE2AFEF0, 0xD22162E6 }, g_levelCredits0103 },
    { 0x00000104, 90.0f, { 0x43450000, 0x1BA9F623, 0xD50CE115, 0x2C1200AF, 0xCEA641C8, 0x4356A7CF, 0xD50CE3A2, 0x1B896FC3 }, g_levelCredits0104 },
    { 0x00000105, 92.0f, { 0x99CE9B7C, 0x71906A24, 0xF0C28B06, 0xEB485F8B, 0x53B61FF1, 0x99DD5CC8, 0xF0C289B0, 0x71B1D014 }, g_levelCredits0105 },
    { 0x00000106, 0.0f, { 0x2699F11C, 0x49A028DA, 0x4F211F07, 0x48124182, 0x178D0C5F, 0x269A54DB, 0x4F211DBC, 0x4984311A }, g_levelCredits0106 },
    { 0x00000107, 70.0f, { 0x58F37394, 0x1350631B, 0x01CBDC91, 0x44F71ECF, 0xDF5726B9, 0x58F33959, 0x01CBDE2D, 0x1372669B }, g_levelCredits0107 },
    { 0x00000200, 90.0f, { 0xD0F1FFA7, 0xC60FB906, 0xF6CBF1E8, 0xDBDFC7A2, 0x60C39D81, 0xD0F25069, 0xF6CBF340, 0xC62CF876 }, g_levelCredits0200 },
    { 0x00000202, 135.0f, { 0x8D75C2BA, 0x1C60DBC3, 0x87B409B3, 0xE1C1EC55, 0x1628B119, 0x8D73AF2A, 0x87B40B1A, 0x1C4054D3 }, g_levelCredits0202 },
    { 0x00000203, 80.0f, { 0xEFF2D448, 0xCD3CF9B6, 0x643C8676, 0xEE4BB37E, 0x5221084A, 0xEFFBDEE7, 0x643C84DA, 0xCD29D486 }, g_levelCredits0106 },
    { 0x00000204, 0.0f, { 0x085CFED8, 0x500DEAB1, 0x2D8244CE, 0x20D7E0BD, 0x7B9BF59A, 0x084F301B, 0x2D824663, 0x50119521 }, g_levelCredits0204 },
    { 0x00000205, 118.0f, { 0x34B8FDC0, 0xBA921EE9, 0xBC440B92, 0xF084CB5F, 0x9B5D7162, 0x34B8BB9E, 0xBC440938, 0xBAB16B39 }, g_levelCredits0205 },
    { 0x00000206, 77.0f, { 0x1C7E6EEE, 0x3905F736, 0x84C0AC66, 0xF3ECEA0D, 0xF49EA1A6, 0x1C7E59A4, 0x84C0AECD, 0x39225AD6 }, g_levelCredits0102 },
    { 0x00000207, 83.0f, { 0x22F88C24, 0x981BED54, 0xBE8B1621, 0xC6B35547, 0x244B7E13, 0x22FEE53D, 0xBE8B148F, 0x98385A04 }, g_levelCredits0207 },
    { 0x00000300, 95.0f, { 0x255C8D9D, 0xC67DD187, 0xB30FF9E1, 0xC0220E2F, 0x42968B68, 0x25585E92, 0xB30FFB5C, 0xC6607257 }, g_levelCredits0300 },
    { 0x00000302, 122.0f, { 0x95E88262, 0x256551E6, 0x4ADF2CC3, 0x3DB989E3, 0xB6A6B35A, 0x95EB4CBA, 0x4ADF2E00, 0x2543D296 }, g_levelCredits0302 },
    { 0x00000303, 138.0f, { 0x11AF8222, 0x4154CCCF, 0x0079AF5D, 0xE4F21BF0, 0x4D1A9134, 0x11BB038E, 0x0079ADE2, 0x414910EF }, g_levelCredits0303 },
    { 0x00000304, 0.0f, { 0x4E5C5D94, 0x9A873808, 0x96FFEFBF, 0x8BD43856, 0x4D5F0EF3, 0x4E53B0C4, 0x96FFED7E, 0x9A95DB18 }, g_levelCredits0304 },
    { 0x00000305, 128.0f, { 0xF98CB02D, 0xA283FC15, 0x25BB5DC0, 0xE157D974, 0x79983E9E, 0xF989BEEC, 0x25BB5F02, 0xA29D9135 }, g_levelCredits0305 },
    { 0x00000306, 0.0f, { 0xCD08BB18, 0xE7BF9B3F, 0xC95EE322, 0xE910E326, 0x9644F239, 0xCD09B122, 0xC95EE1E2, 0xE799CE4F }, g_levelCredits0306 },
    { 0x00000307, 0.0f, { 0x675AB398, 0xCDC3F75B, 0x04221B83, 0x8816DEE1, 0xC808ED2E, 0x675C5565, 0x0422193D, 0xCDD7A0DB }, g_levelCredits0307 },
    { 0x00000400, 129.0f, { 0x690D68D5, 0x91BE10E9, 0x53BEE0CB, 0x2DD4C53B, 0x34B03761, 0x691EC614, 0x53BEE264, 0x91A1B799 }, g_levelCredits0400 },
    { 0x00000402, 135.0f, { 0xCDE8339C, 0xA52C25B6, 0x7A1C3B47, 0x60EAC381, 0x5CCA62D2, 0xCDE6A0FA, 0x7A1C39F5, 0xA50AE286 }, g_levelCredits0402 },
    { 0x00000403, 145.0f, { 0x2E641117, 0x48B11069, 0x55A7DCBF, 0xBEE1993E, 0x68804E34, 0x2E651ED2, 0x55A7DE0F, 0x4894DAA9 }, g_levelCredits0403 },
    { 0x00000404, 165.0f, { 0x67AF3B57, 0xF492F4FB, 0x4582A324, 0x58A7E5D7, 0x19037D39, 0x67BCF0BB, 0x4582A197, 0xF48440DB }, g_levelCredits0404 },
    { 0x00000405, 0.0f, { 0x39FDBB59, 0x61874FF5, 0x431AA733, 0x1BF9BD2A, 0xD8FC45CE, 0x39E904E7, 0x431AA586, 0x619A0B55 }, g_levelCredits0405 },
    { 0x00000406, 162.0f, { 0x130F1A4B, 0xF165A43C, 0x1085A760, 0x7EF09D87, 0xEEDC6182, 0x130BC343, 0x1085A5D1, 0xF17A745C }, g_levelCredits0406 },
    { 0x00000407, 0.0f, { 0xAEE1B3B0, 0x23F21A5C, 0x2C5069FC, 0x69DA4B36, 0x2EFC59A8, 0xAEE1800D, 0x2C506B48, 0x23E4C85C }, g_levelCredits0407 },
    { 0x00000502, 0.0f, { 0xE03513A1, 0xDF69E228, 0xBCC1BC75, 0x66B59F20, 0x5603C88D, 0xE0251B60, 0xBCC1BED2, 0xDF776558 }, g_levelCredits0502 },
    { 0x00000503, 0.0f, { 0x10003460, 0x2357C8AB, 0x82DF6820, 0x9EA4EEF0, 0x67FFDE84, 0x101449AA, 0x82DF6A86, 0x2348C7EB }, g_levelCredits0503 },
    { 0x00000504, 0.0f, { 0xC0351F76, 0xAEA9D7A0, 0xA96A1A69, 0x5A238437, 0x525CDAB3, 0xC03D3461, 0xA96A18CA, 0xAE889780 }, g_levelCredits0504 },
    { 0x00000505, 0.0f, { 0x166B5E9F, 0xD83C11E9, 0x64ED4809, 0x9F137E03, 0x544B9C1C, 0x167F901D, 0x64ED4AAC, 0xD82147F9 }, g_levelCredits0505 },
    { 0x00000506, 0.0f, { 0x9CD62C23, 0x9AB39D3E, 0xEA6D2E63, 0xFEC5BF26, 0xC170A675, 0x9CD0481B, 0xEA6D2CC7, 0x9A96D39E }, g_levelCredits0506 },
};
#endif
extern const Vec4 g_unitXVector = { 1.0f, 0.0f, 0.0f, 0.0f };
extern const Vec4 g_unitYVector = { 0.0f, 1.0f, 0.0f, 0.0f };
extern const Vec4 g_unitZVector = { 0.0f, 0.0f, 1.0f, 0.0f };
extern const Vec4 g_zeroVector = { 0.0f, 0.0f, 0.0f, 0.0f };
extern const Vec4 g_unitScale = { 1.0f, 1.0f, 1.0f, 0.0f };
extern const f32 g_colliderBoundsStartMin[4] = { F32_MAX, F32_MAX, F32_MAX, 0.0f };
extern const u32 g_colliderBoundsStartMax[4] = { 0xFF7FFFFF, 0xFF7FFFFF, 0xFF7FFFFF, 0 };
// The words that bring the game's four code checks to zero, one each, in the order of the
// checks' ends: VerifyCodeChecksum's, the movie player's, the CodeChecksum object's and
// StepMemoryChecksum's (link/sly1.ld). The build writes them after the link (tools/checksums.py).
extern const u32 g_codeChecksumWords[4] = { 0, 0, 0, 0 };
// The file's data.
u8 g_unusedLeadingData[56] = { 0 };
// The descriptor of class 0x94, the last of g_classDescriptorTable: two zero words.
ClassHead g_emptyClass = { NULL, 0 };
// The method table patrol_stop.cpp's groups take (patrol_stop.h), zero in the image.
void* g_patrolStopGroupMethods[6] = { NULL };
