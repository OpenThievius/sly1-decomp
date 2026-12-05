// SPDX-License-Identifier: CC0-1.0
// PAL's fixed zoom for the last group.
#define PAL_UNZOOMED_GROUP_ZOOM 0.975f

// Prepares the last draw group: the group's microprogram and projection constants, the mask
// image upload when there is one, and the camera matrices with the zoom set for the draw and
// restored; PAL sets the zoom to 0.975 where US sets 1.0.
void PrepareUnzoomedGroup(void)
{
    PacketWriter* writer = &g_vifPacketWriter;
    AddDmaRefTagIfChanged(writer, g_groupMicroprogram, g_groupMicroprogramEnd);
    UploadProjectionConstants();
    UploadCameraOncePerFrame();

    // On a warp page, call the page's mask image upload chain (a DMA CALL tag), when it has one.
    if (g_currentWarpPage != 0) {
        void* maskUpload = g_maskImageUploads[g_currentWarpPage->slot];
        if (maskUpload != 0) {
            *(u64*)writer->cur = ((u64)(u32)maskUpload << 32) | DMA_TAG_CALL;
            writer->cur = writer->cur + 0x10;
        }
    }

    // Send the camera matrices at the fixed zoom, then put the zoom and its goal back.
    {
        Camera* camera = g_camera;
        f32 savedZoom = camera->zoom;
        f32 savedZoomGoal = camera->zoomGoal;
        SnapCameraZoom(camera, PAL_UNZOOMED_GROUP_ZOOM);
        WriteCameraMatricesPacket(g_camera);
        SnapCameraZoom(g_camera, savedZoom);
        g_camera->zoomGoal = savedZoomGoal;
    }
}
