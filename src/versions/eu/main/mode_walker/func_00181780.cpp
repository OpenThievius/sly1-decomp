// SPDX-License-Identifier: CC0-1.0
// PAL: the g_spinningSpriteElement aim at 0x580 (US 0x270; PAL's ScreenElement is 0x310 bytes longer).

// Activates the path follower, then switches the spinning sprite element to its active look and
// aims it at (0, 0, 2000); on deactivation it resets the element and clears the pulse flag.
void HandleModeWalkerActivation(ModeWalker* self, void* active)
{
    HandlePathFollowerActivation(self, active);
    if (active) {
        AimReticle* e = &g_spinningSpriteElement;
        e->vt->setMode(e, 2);
        Vu0::Q(*(Vec4*)((u8*)e + 0x580)) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 0);
        self->pulseActive = 0;
    }
}
