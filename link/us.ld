/* SPDX-License-Identifier: CC0-1.0 */
/* The NTSC-U build's linker script (Makefile): link/sly1.ld and link/aliases.ld, and the
   names the source gives to places inside a global another file defines, at their offsets in
   NTSC-U's layout of that global. */
INCLUDE sly1.ld
INCLUDE aliases.ld

g_charClassFlags = g_charClassTable + 0x1;

g_scriptEventArgKinds = g_classRootProperties + 0x2385C;

g_destructorFunctions = g_constructorList + 0x54;

g_hackingHitsCaptionShown = g_elementPlaces + 0x1E48;
g_sprintCaptionState = g_elementPlaces + 0x2878;
g_sprintCaptionActive = g_elementPlaces + 0x2880;
g_sprintHourglass = g_elementPlaces + 0x2888;
g_copiedTextCaptionMode = g_elementPlaces + 0x2FA8;
g_replayPromptSequence = g_elementPlaces + 0x3420;
g_mapScreenListOpen = g_elementPlaces + 0x3684;
g_currentWarpPage = g_elementPlaces + 0x3688;
g_hideoutCaptionHideout = g_elementPlaces + 0x3910;
g_hideoutCaptionVoicePlaying = g_elementPlaces + 0x3914;
g_pauseMenuMode = g_elementPlaces + 0x3DD8;
g_pauseMenuOpen = g_elementPlaces + 0x3DE4;
g_binocucomScreenOpen = g_elementPlaces + 0x4074;
g_binocucomScreenState = g_elementPlaces + 0x4078;
g_binocucomSubject = g_elementPlaces + 0x4114;
g_binocucomTargetZoom = g_elementPlaces + 0x4118;
g_binocucomReticlePalette = g_elementPlaces + 0x4138;
g_activeStepSequence = g_elementPlaces + 0x413C;
g_turretVanScreenPoint = g_elementPlaces + 0x44E0;
g_leftArcMode = g_elementPlaces + 0x4750;
g_leftArcSpeaker = g_elementPlaces + 0x4774;
g_rightArcMode = g_elementPlaces + 0x53C8;
g_rightArcSpeaker = g_elementPlaces + 0x53EC;
g_letterboxBlend = g_elementPlaces + 0x602C;
g_letterboxMode = g_elementPlaces + 0x6040;
g_elementBlendLimit = g_elementPlaces + 0x678C;

g_worldLoadFlags = g_followCameraMoveCooldown + 0x190;
g_loadedLevelKey = g_followCameraMoveCooldown + 0x194;

g_memoryCardNewestSlot = g_memoryCard + 0x4F48;

g_screenFadeMode = g_screenFade + 0x4;

g_scheduleScriptCallArgCount = g_scriptMathFunctions + 0x4B0;

g_padConnectionMode = g_stickDirectionAxes + 0x254;
g_padSecondStickMagnitude = g_stickDirectionAxes + 0x2BC;

g_gameTime = g_timeScale + 0xC;
g_frameDt = g_timeScale + 0x10;
g_elapsedTime = g_timeScale + 0x18;
g_frameStep = g_timeScale + 0x1C;
