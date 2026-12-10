// SPDX-License-Identifier: CC0-1.0
// PAL: the title is "Sly Raccoon" (its own g_saveTitle and the other names in this directory's
// D_ files carry SCES-50917).
// Creates the game's save on the card: checks the card has the blocks needed, then makes the
// directory, the title file, the icon header and icon, and the three slot files from the object's
// three slots, and finally asks for the loaded state. Gives MEMORY_CARD_NO_SPACE when the card is
// too full, or the first card error.
s32 CreateMemoryCardSaveFiles(MemoryCard* self)
{
    char name[0x50];
    s32 freeEntries[4];
    s32 result = FinishMemoryCardCall(RequestCardSpaceForPath(self->port, self->slot, g_cardRootPath), MEMORY_CARD_CALL_SPACE_FOR_PATH, freeEntries);
    if (result != MEMORY_CARD_OK) return result;
    // Refuse a card without the blocks the save needs: one for the directory's entry (two when the
    // root has no free entry left), the directory's files, the icon and the three slots
    s32 needBlocks = freeEntries[0] == 0 ? 2 : 1;
    s32 iconSize = GetKeyedDataSize((KeyRecord*)g_memoryCardIconKey);
    needBlocks += SAVE_FILE_BLOCKS;
    needBlocks += (iconSize + CARD_BLOCK_SIZE - 1) / CARD_BLOCK_SIZE;
    needBlocks += SAVE_SLOTS_BLOCKS;
    if (self->freeBlocks < needBlocks) return MEMORY_CARD_NO_SPACE;
    // The directory, the title, icon header and icon files, then the three slots
    const char* dir = g_saveDirectoryPath;
    result = CreateMemoryCardDirectory(self, (void*)dir);
    if (result == MEMORY_CARD_OK) {
        const char* title = g_saveTitle;
        result = CreateMemoryCardFile(self, (void*)g_saveFilePath, (void*)title, sizeof("Sly Raccoon") - 1);
        if (result == MEMORY_CARD_OK) {
            result = WriteMemoryCardSaveHeader(self, (void*)dir, (void*)title);
            if (result == MEMORY_CARD_OK) {
                result = WriteMemoryCardIcon(self, dir);
                if (result == MEMORY_CARD_OK) {
                    for (s32 i = 0; i < 3; i++) {
                        FormatToString(name, g_saveSlotPathFormat, g_saveDirectoryName, g_saveSlotBaseName, i + 1);
                        result = WriteMemoryCardSlot(self, name, &self->slots[i], self->slots[i].info);
                        if (result != MEMORY_CARD_OK) return result;
                    }
                    if (self->targetState < MEMORY_CARD_STATE_SLOTS_LOADED) self->targetState = MEMORY_CARD_STATE_SLOTS_LOADED;
                }
            }
        }
    }
    return result;
}
