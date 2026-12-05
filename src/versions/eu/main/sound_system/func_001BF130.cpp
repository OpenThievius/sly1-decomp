// SPDX-License-Identifier: CC0-1.0
// PAL passes 2 to InitIopCommandChannels.
void InitIopCommandChannels(s32 a);
void InitSoundSystem(void)
{
    FillMemory(g_soundBankHandles, 0, sizeof(g_soundBankHandles));
    InitIopCommandChannels(2);
    EnsureSoundBankLoaded(0);
    EnableIopDiscAccess(1, 0x2000, 1, 1);
    SendIopSoundLevel(SOUND_LEVEL_IOP_BIAS);
    ResetVolumeChannelFactors();
    QueueIopCommandD(0, 1);
    QueueIopChannelConfig(0, 0, 0x2F);
    QueueIopChannelConfig(1, 0x18, 0x2F);
    QueueIopChannelConfig(3, 0x18, 0x2F);
    QueueIopChannelConfig(2, 0x18, 0x2F);
    QueueIopCommand51(2, 4);
}
