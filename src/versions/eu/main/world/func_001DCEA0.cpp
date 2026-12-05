// SPDX-License-Identifier: CC0-1.0
// PAL's copy of LoadWorld (US LoadWorld, src/main/world.cpp): it also reads the text table
// (LoadTextTable) after SkipBufferedBlocks and the 14 entries of D_eu_0027EEA0 after the staged
// bank, and finds the map screen's current page at 0x570 (US 0x260).
extern const char* D_eu_0027EEA0[];
void LoadTextTable(void* a0);
struct MapScreen_eu { u8 pad0[0x570]; WarpPage* current; };

void LoadWorld(World* self, BufferedStream* stream)
{
    Rgba4 clearColor;
    ListFrame unusedFrame;   // retail reserves the stack room of a second list frame
    ListFrame frame;
    s32 i;
    // 1. Script state and the stream's header
    ResetAssistForLevel(&g_assistController);
    InitScriptValuePools();
    g_scriptStreamExtras = ReadBufferedU8(stream);
    self->soundBank = ReadBufferedS16(stream);
    SkipBufferedBlocks(stream);
    LoadTextTable(stream);
    // 2. The camera and the pooled helper records
    g_camera = (Camera*)CreateTypedRecord(CLASS_CAMERA, self, 0, 4, -1);
    for (i = 0; i < 10; i++) {
        BaseObject* pooled = (BaseObject*)CreateTypedRecord(CLASS_EFFECT_OWNER, self, 0, 0xA, -1);
        pooled->desc->removeFromParent(pooled);
    }
    for (i = 0; i < 0x28; i++) {
        BaseObject* pooled = (BaseObject*)CreateTypedRecord(CLASS_WORLD_LISTED_OBJECT, self, 0, 0xB, -1);
        pooled->desc->removeFromParent(pooled);
    }
    // 3. The world's data
    LoadScriptEntryTable(self, stream);
    ReadPropertyRecords(self, stream);
    ReadOptionalBufferedBlock(stream, (u8**)&self->commentaryRecord);
    ReadBufferedString(stream, (u8**)&self->creditsText);
    ReadOptionalBufferedBlock(stream, (u8**)&self->stagedBank);
    for (s32 k = 0; k < 14; k++) {
        ReadOptionalBufferedBlock(stream, (u8**)&D_eu_0027EEA0[k]);
    }
    LoadScreenResources(stream);
    ReadSlotObjects(self, 0, stream);
    ReadBufferedBlockBody(stream);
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
    clearColor = self->fillColor;
    FillScreenColor(g_screenClearPacketA, &clearColor, 0);
    // the two lighting parameters are stored as 0 to 255
    self->lightingParamB *= 1.0f / 255.0f;
    self->lightingParamA *= 1.0f / 255.0f;
    // 6. Set every object up and start it, running the calls each step queues
    SpawnListedObjectCopies(self);
    RunQueuedCalls(self);
    for (BaseObject* object = (BaseObject*)self->rootObjects.head; object != 0; object = object->next) {
        if (object->desc->postLoad != 0) {
            object->desc->postLoad(object);
        }
    }
    RunQueuedCalls(self);
    // Start every object, walking under a list frame so that the list may change meanwhile (the
    // frame is written out: a ColliderListWalker in its own scope gives other code)
    ObjectList* list = &self->rootObjects;
    frame.list = list;
    frame.offset = list->offset;
    frame.prev = g_activeListFrames;
    g_activeListFrames = &frame;
    BaseObject* head = *(BaseObject**)frame.list;
    frame.link = (u8*)head + frame.offset;
    BaseObject* object = head;
    while (object != 0) {
        object->desc->start(object);
        BaseObject* next = *(BaseObject**)frame.link;
        frame.link = (u8*)next + frame.offset;
        object = next;
    }
    g_activeListFrames = frame.prev;
    RunQueuedCalls(self);
    // 7. and 8. The assist level, the element stack, the camera and the world's sounds
    ApplyLevelEntryAssist(&g_assistController);
    ResumeElementStackState(&g_elementStack);
    if (((MapScreen_eu*)&g_mapScreenList)->current == 0 && g_saveData->episodeIndex != 0) {
        AllocateZeroedFrontMemory(0x80000);  // 512 KiB, zeroed, for the level's use [inference]
    }
    UpdateCameraLocation(g_camera);
    UpdateWorldContacts(self, 0);
    PlayStagedBank(self->stagedBank);
    StartWorldSoundEntries(self);
}
