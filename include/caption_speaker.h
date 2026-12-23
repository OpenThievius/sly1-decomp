// SPDX-License-Identifier: CC0-1.0
// CaptionSpeaker: a speaker of caption scenes, the talking head that a portrait window shows. A step
// sequence's STEP_LEFT_SPEAKER and STEP_RIGHT_SPEAKER steps give it to the left or right window and
// send its state walker to its portrait state (SPEAKER_KEY_PORTRAIT); a STEP_LINE of its types the
// line in its color. The other fields place it in the window (QueuePortraitDraw) and in a cutscene's
// close-up (TARGET_CAMERA_MODE_CLOSE_UP).
#ifndef CAPTION_SPEAKER_H
#define CAPTION_SPEAKER_H

#include "placed_object.h"
#include "shapes.h"
#include "point2.h"

struct StateWalker;
struct CaptionSpeaker : PlacedObject {
    Rgba color;             // of its caption text; COLOR_UNTINTED at set-up
    f32 portraitFieldOfView; // the camera's field of view for the portrait; 0.5 at set-up
    f32 portraitDistance;   // the depth the portrait is drawn at, 400 at set-up; in a close-up the camera
                            // stands at 4/9 of it
    Point2 portraitPlace;   // where the speaker stands in the window's box, 0 to 1 across and down; (0.5, 0.5)
                            // at set-up
    Vec4 portraitLightOffset; // the window's light, along the camera's axes from the point beside the camera that the
                            // speaker looks at; (0, 0, 50) at set-up
    Vec4 closeUpLightOffset; // the window's light in a cutscene, in the frame of the speaker's body in the
                            // level; (100, 80, 50) at set-up
    Vec4 closeUpOffset;     // added to the place the close-up camera stands at
    f32 closeUpScreenX;     // where the speaker sits across the close-up's screen, 0 left to 1 right; 0.3 at set-up
    f32 closeUpScreenY;     // and up it; 0.5 at set-up
    f32 closeUpRoll;        // the close-up camera's roll about its forward axis
    s32 stateGraphId;       // among its descendants (SetCaptionSpeakerStateGraph); -1 at set-up
    BaseObject* unusedStateGraph; // the state graph found for stateGraphId
    StateWalker* stateWalker; // its walker on that state graph, or none
};

typedef char check_CaptionSpeaker[sizeof(CaptionSpeaker) == 0x340 ? 1 : -1];

#endif
