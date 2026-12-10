// SPDX-License-Identifier: CC0-1.0
// PAL: the escape keys are followed by their full-width forms, data only PAL has (PAL's
// FindFontByKeyChar at 0x15C4B8 matches a key against either form; its UpdatePauseMenu at 0x195010
// reads key 1's), which moves the rest of the file's .data 12 bytes on.
s8 g_fontEscapeKeys[8] = "02134";
u16 g_fontEscapeWideKeys[6] = { 0xFF10, 0xFF12, 0xFF11, 0xFF13, 0xFF14, 0 };
