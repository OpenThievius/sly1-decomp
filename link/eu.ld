/* SPDX-License-Identifier: CC0-1.0 */
/* The PAL build's linker script (Makefile): link/sly1.ld and link/aliases.ld, and the
   names the source gives to places inside a global another file defines, at their offsets in
   PAL's layout of that global. */
INCLUDE sly1.ld
INCLUDE aliases.ld

g_charClassFlags = g_charClassTable + 0x1;

g_scriptEventArgKinds = g_classRootProperties + 0x2385C;

g_destructorFunctions = g_constructorList + 0x54;

g_hackingHitsCaptionShown = g_elementPlaces + 0x3FF8;
g_sprintCaptionState = g_elementPlaces + 0x5668;
g_sprintCaptionActive = g_elementPlaces + 0x5670;
g_sprintHourglass = g_elementPlaces + 0x5678;
g_copiedTextCaptionMode = g_elementPlaces + 0x66C8;
g_replayPromptSequence = g_elementPlaces + 0x7050;
g_mapScreenListOpen = g_elementPlaces + 0x75C4;
g_currentWarpPage = g_elementPlaces + 0x75C8;
g_hideoutCaptionHideout = g_elementPlaces + 0x7B60;
g_hideoutCaptionVoicePlaying = g_elementPlaces + 0x7B64;
g_pauseMenuMode = g_elementPlaces + 0x8648;
g_pauseMenuOpen = g_elementPlaces + 0x8654;
g_binocucomScreenOpen = g_elementPlaces + 0x8BF4;
g_binocucomScreenState = g_elementPlaces + 0x8BF8;
g_binocucomSubject = g_elementPlaces + 0x8C10;
g_binocucomTargetZoom = g_elementPlaces + 0x8C14;
g_binocucomReticlePalette = g_elementPlaces + 0x8C34;
g_activeStepSequence = g_elementPlaces + 0x8C38;
g_turretVanScreenPoint = g_elementPlaces + 0x92F0;
g_leftArcMode = g_elementPlaces + 0x9870;
g_leftArcSpeaker = g_elementPlaces + 0x9894;
g_rightArcMode = g_elementPlaces + 0xAA08;
g_rightArcSpeaker = g_elementPlaces + 0xAA2C;
g_letterboxBlend = g_elementPlaces + 0xBB8C;
g_letterboxMode = g_elementPlaces + 0xBBA0;
g_elementBlendLimit = g_elementPlaces + 0xCC1C;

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

/* Names PAL's code calls, through code it shares with NTSC-U, for what PAL writes as another
   function: its 16-bit text functions in place of the 8-bit ones, and the text layout's setter
   of the line record, the inline method SetHorizontalAlign (include/text_box_layout.h). */
ReadTextChar__FP10TextReader = ReadTextCharAnyWidth__FP13PalTextReader;
RewindTextReader__FP10TextReader = RewindTextReader__FP13PalTextReader;
SetElementTextFromEntry__FP13ScreenElementii = SetElementWideTextFromEntry__FP13ScreenElementii;
SetScreenElementText__FP13ScreenElementPCc = SetScreenElementWideText__FP13ScreenElementPUs;
UppercaseString__FPc = UppercaseByteString__FPUc;
SetTextLayoutHorizontalAlign__FP13TextBoxLayoutP12PalTextLines = SetHorizontalAlign__13TextBoxLayouti;
