// SPDX-License-Identifier: CC0-1.0
// What the PAL definitions of src/eu/ that still include this header read through it: the screen
// element family (screen_element.h, which lays PAL's elements out under VERSION_EU), PAL's text
// reader and the screen's geometry. Its views of the element types are folded into
// screen_element.h; the header goes once no definition file includes it
// (matching/docs/VERSIONS.md). Written for this project from what PAL's code does.
#ifndef PAL_SCREEN_ELEMENT_H
#define PAL_SCREEN_ELEMENT_H

#include "common.h"
#include "screen_element.h"
#include "layout_builder.h"
#include "pal_text_reader.h"
#include "screen_to_gs.h"

#endif
