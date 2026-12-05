// SPDX-License-Identifier: CC0-1.0
// PAL's copy of LoadWorld (US LoadWorld, src/main/world.cpp): it also reads the text table
// (LoadTextTable) after SkipBufferedBlocks and the 14 entries of D_eu_0027EEA0 after the staged
// bank, and finds the map screen's current page at 0x570 (US 0x260).
extern const char* D_eu_0027EEA0[];
void LoadTextTable(void* a0);
struct MapScreen_eu { u8 pad0[0x570]; WarpPage* current; };

void LoadWorld(World* self, BufferedStream* s)
{
    Rgba4 color;
    ListFrame walk;
    ListFrame frame;
    s32 i;
    // 1. Script state and the stream's header
    ResetAssistForLevel(&g_assistController);
    InitScriptValuePools();
    g_scriptStreamExtras = ReadBufferedU8(s);
    self->soundBank = ReadBufferedS16(s);
    SkipBufferedBlocks(s);
    LoadTextTable(s);
    // 2. The camera and the pooled helper records
    g_camera = (Camera*)CreateTypedRecord(0x6D, self, 0, 4, -1);
    for (i = 0; i < 10; i++) {
        BaseObject* o = (BaseObject*)CreateTypedRecord(0x1E, self, 0, 0xA, -1);
        o->desc->removeFromParent(o);
    }
    for (i = 0; i < 0x28; i++) {
        BaseObject* o = (BaseObject*)CreateTypedRecord(0x4D, self, 0, 0xB, -1);
        o->desc->removeFromParent(o);
    }
    // 3. The world's data
    LoadScriptEntryTable(self, s);
    ReadPropertyRecords(self, s);
    ReadOptionalBufferedBlock(s, (u8**)&self->commentaryRecord);
    ReadBufferedString(s, (u8**)&self->creditsText);
    ReadOptionalBufferedBlock(s, (u8**)&self->stagedBank);
    for (s32 k = 0; k < 14; k++) {
        ReadOptionalBufferedBlock(s, (u8**)&D_eu_0027EEA0[k]);
    }
    LoadScreenResources(s);
    ReadSlotObjects(self, 0, s);
    ReadBufferedBlockBody(s);
    // 4. Sounds and the resident images
    if (self->soundBank >= 0) {
        EnsureSoundBankLoaded(self->soundBank);
    }
    if (self->volumeChannel2On == 0) {
        SilenceVolumeChannel2();
    }
    RequestStagedBank(self->stagedBank);
    SendResidentImages();
    // 5. Cone volumes and lighting defaults
    if (IsListEmpty(&self->coneVolumes) != 0) {
        CreateConeVolumes(self);
    }
    self->fillAlpha = 0x80;
    color = self->fillColor;
    FillScreenColor(g_screenClearPacketA, &color, 0);
    self->lightingParamB *= 0.003921569f;
    self->lightingParamA *= 0.003921569f;
    // 6. Set every object up and start it, running the calls each step queues
    SpawnListedObjectCopies(self);
    RunQueuedCalls(self);
    for (BaseObject* o = (BaseObject*)self->rootObjects.head; o != 0; o = o->next) {
        if (o->desc->postLoad != 0) {
            o->desc->postLoad(o);
        }
    }
    RunQueuedCalls(self);
    ObjectList* list = &self->rootObjects;
    frame.list = list;
    frame.offset = list->offset;
    frame.prev = g_activeListFrames;
    g_activeListFrames = &frame;
    BaseObject* head = *(BaseObject**)frame.list;
    frame.link = (u8*)head + frame.offset;
    BaseObject* h = head;
    while (h != 0) {
        h->desc->start(h);
        BaseObject* nx = *(BaseObject**)frame.link;
        frame.link = (u8*)nx + frame.offset;
        h = nx;
    }
    g_activeListFrames = frame.prev;
    RunQueuedCalls(self);
    // 7. and 8. The assist level, the element stack, the camera and the world's sounds
    ApplyLevelEntryAssist(&g_assistController);
    ResumeElementStackState(&g_elementStack);
    if (((MapScreen_eu*)&g_mapScreenList)->current == 0 && g_saveData->episodeIndex != 0) {
        AllocateZeroedFrontMemory(0x80000);
    }
    UpdateCameraLocation(g_camera);
    UpdateWorldContacts(self, 0);
    PlayStagedBank(self->stagedBank);
    StartWorldSoundEntries(self);
}
