// SPDX-License-Identifier: CC0-1.0
// Prepares the last draw group: the group's microprogram and projection constants, the mask
// image upload when there is one, and the camera matrices with the zoom set for the draw and
// restored; PAL sets the zoom to 0.975 where US sets 1.0.
void PrepareUnzoomedGroup(void)
{
    PacketWriter* self = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(self, g_groupMicroprogram, g_groupMicroprogramEnd);
    UploadProjectionConstants();
    UploadCameraOncePerFrame();

    if (g_currentWarpPage != 0) {
        void* v = g_maskImageUploads[g_currentWarpPage->slot];
        if (v != 0) {
            *(u64*)self->cur = ((u64)(u32)v << 32) | 0x50000000;
            self->cur = self->cur + 0x10;
        }
    }

    {
        Camera* o = g_camera;
        f32 keep20 = o->zoom;
        f32 keep21 = o->zoomGoal;
        SnapCameraZoom(o, 0.975f);
        WriteCameraMatricesPacket(g_camera);
        SnapCameraZoom(g_camera, keep20);
        g_camera->zoomGoal = keep21;
    }
}
