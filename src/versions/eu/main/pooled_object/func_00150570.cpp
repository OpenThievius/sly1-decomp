// SPDX-License-Identifier: CC0-1.0
// PAL: case 3 calls func_eu_001387C8 (a 16-bit string reader) instead of ReadBufferedString.
void ReadBufferedWideString(BufferedStream* r, void* out);

void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr)
{
    s32 i = 0;
    *outCount = ReadBufferedS8(stream);
    *outArr = (SequenceStep*)AllocateZeroedFrontMemory(*outCount * 0x28);
    for (i = 0; i < *outCount; i++) {
        SequenceStep* step = (SequenceStep*)((u8*)*outArr + i * 0x28);
        step->type = ReadBufferedS8(stream);
        switch (step->type) {
        case 0:
        case 7:
            ReadOptionalBufferedBlock(stream, (u8**)&step->w4);
            break;
        case 1:
        case 2:
            step->w4 = ReadBufferedS16(stream);
            step->w8 = ReadBufferedS16(stream);
            break;
        case 3:
            *(f32*)&step->w4 = ReadBufferedFloat(stream);
            *(f32*)&step->w8 = ReadBufferedFloat(stream);
            step->wC = ReadBufferedU8(stream);
            step->w10 = ReadBufferedU8(stream);
            step->w18 = ReadBufferedS16(stream);
            step->w1C = ReadBufferedS16(stream);
            step->w20 = ReadBufferedS16(stream);
            step->w24 = ReadBufferedS16(stream);
            ReadBufferedWideString(stream, step->w14);
            break;
        case 4:
            step->w4 = ReadBufferedS16(stream);
            break;
        }
    }
}
