// SPDX-License-Identifier: CC0-1.0
// A texture set of a material (Material::textureSets, cursor_animator.h): the image of each frame and the
// palettes it is drawn with, one for each frame, or one for each frame and pass of a lit material.
#ifndef TEXTURE_TABLE_H
#define TEXTURE_TABLE_H

#include "common.h"

struct Material;
struct ImageRecord;        // font.h
struct PaletteRecord;      // font.h

// TextureSet::flags: the axes its images clamp on (else they repeat).
enum TextureSetFlag {
    TEXTURE_SET_CLAMP_U = 0x1,
    TEXTURE_SET_CLAMP_V = 0x2,
};

// The first six bytes are the level data's (ReadTextureSet).
struct TextureSet {
    u8 reserved[2];
    u16 flags;              // TextureSetFlag bits
    u8 imageCount;
    u8 paletteCount;
    Material* material;     // the material it belongs to
    ImageRecord** images;   // imageCount of g_images
    PaletteRecord** palettes; // paletteCount of g_palettes, null for an image without one
};

#endif
