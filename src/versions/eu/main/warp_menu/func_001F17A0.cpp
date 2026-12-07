// SPDX-License-Identifier: CC0-1.0
// PAL: the y scale and offset are 234.30508 where US has 246.4.
void ProjectWarpEntryToScreen(WarpPage* self, s32 entry, s32 useSecond, f32* out)
{
    Vec4 point;
    BaseObject* anchor;
    if (useSecond != 0) {
        anchor = (BaseObject*)self->entries[entry].secondAnchor;
    } else {
        anchor = (BaseObject*)self->entries[entry].firstAnchor;
    }
    if (anchor != 0) {
        TransformPointBetweenFrames((PlacedObject*)anchor->parent, self, (Vec4*)((u8*)anchor + 0x40), &point);
        Camera* camera = g_camera;
        Vu0::Q(point) = Vu0::Rotate(camera->rotationMatrix, Vu0::Q(point));
        Vu0::Q(point) = Vu0::Add(Vu0::Q(camera->position), Vu0::Q(point));
        ProjectPointToCamera(camera, &point, out);
        // From -1..1 (y up) to pixels (y down).
        out[0] = out[0] * 320.0f + 320.0f;
        out[1] = out[1] * -234.30508f + 234.30508f;
    } else {
        out[0] = 320.0f;
        out[1] = 234.30508f;
    }
}
