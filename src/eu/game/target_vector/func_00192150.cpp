// SPDX-License-Identifier: CC0-1.0
// PAL: calls ReadBufferedWideString (func_eu_001387C8) where US calls ReadBufferedString
void ReadBufferedWideString(BufferedStream* self, void** out);
// Loads the point and then reads its text, a 16-bit string in PAL.
void LoadTextPointObject(TextPointObject* self, void* other)
{
    LoadPointObject(self, other);
    ReadBufferedWideString((BufferedStream*)other, (void**)&self->text);
}
