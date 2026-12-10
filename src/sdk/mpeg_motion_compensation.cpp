// SPDX-License-Identifier: CC0-1.0
// The MPEG library's motion compensation, written in the EE's 128-bit multimedia instructions
// (config/us/original_asm.tsv): sixteen routines that fetch a prediction block from the reference
// picture into the prediction buffer, whole or half pixel in either direction, for luma or
// chroma, either as the prediction (Fetch...) or averaged with the one already there for a second
// prediction (Blend...); g_lumaBlockFunctions and g_chromaBlockFunctions list them and
// PredictMacroblock calls through those tables. The last two pack a macroblock's halfwords to
// bytes clamped to 0..255: AddAndClampMacroblock after adding the decoded residual to the
// prediction, ClampMacroblock for an intra or skipped macroblock. Their clamp constant is kept in
// .text after them.
#include "asm_func.h"

ASM_FUNC(func_0020D138);   // FetchLumaBlock

ASM_FUNC(func_0020D1B0);   // FetchChromaBlock

ASM_FUNC(func_0020D248);   // FetchLumaBlockHalfVertical

ASM_FUNC(func_0020D300);   // FetchChromaBlockHalfVertical

ASM_FUNC(func_0020D3D0);   // FetchLumaBlockHalfHorizontal

ASM_FUNC(func_0020D480);   // FetchChromaBlockHalfHorizontal

ASM_FUNC(func_0020D538);   // FetchLumaBlockHalfBoth

ASM_FUNC(func_0020D630);   // FetchChromaBlockHalfBoth

ASM_FUNC(func_0020D730);   // BlendLumaBlock

ASM_FUNC(func_0020D7D0);   // BlendChromaBlock

ASM_FUNC(func_0020D880);   // BlendLumaBlockHalfVertical

ASM_FUNC(func_0020D960);   // BlendChromaBlockHalfVertical

ASM_FUNC(func_0020DA48);   // BlendLumaBlockHalfHorizontal

ASM_FUNC(func_0020DB20);   // BlendChromaBlockHalfHorizontal

ASM_FUNC(func_0020DBF0);   // BlendLumaBlockHalfBoth

ASM_FUNC(func_0020DD10);   // BlendChromaBlockHalfBoth

ASM_FUNC(func_0020DE28);   // AddAndClampMacroblock

ASM_FUNC(func_0020DE88);   // ClampMacroblock
