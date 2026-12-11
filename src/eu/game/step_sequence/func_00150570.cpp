// SPDX-License-Identifier: CC0-1.0
// PAL: a line's text is a 16-bit string (func_eu_001387C8) instead of ReadBufferedString's.
void ReadBufferedWideString(BufferedStream* self, void** out);

// Reads a step list from the stream: a count byte, then each step's type byte and the fields
// that type has (SequenceMessage names them).
void ReadSequenceSteps(void* unused, BufferedStream* stream, s32* outCount, SequenceStep** outArr)
{
    *outCount = ReadBufferedS8(stream);
    *outArr = (SequenceStep*)AllocateZeroedFrontMemory(*outCount * sizeof(SequenceMessage));
    for (s32 i = 0; i < *outCount; i++) {
        SequenceMessage* step = &((SequenceMessage*)*outArr)[i];
        step->type = ReadBufferedS8(stream);
        switch (step->type) {
        case STEP_OPEN_KEY_RECORD:
        case STEP_MOVIE:
            ReadOptionalBufferedBlock(stream, (u8**)&step->arg1.p);
            break;
        case STEP_LEFT_SPEAKER:
        case STEP_RIGHT_SPEAKER:
            // The speaker's id and its partner's.
            step->arg1.i = ReadBufferedS16(stream);
            step->arg2.i = ReadBufferedS16(stream);
            break;
        case STEP_LINE:
            step->arg1.f = ReadBufferedFloat(stream);
            step->arg2.f = ReadBufferedFloat(stream);
            step->waitsForKey = ReadBufferedU8(stream);
            step->waitKey = ReadBufferedU8(stream);
            step->speakerId = ReadBufferedS16(stream);
            step->animationId = ReadBufferedS16(stream);
            step->subjectId = ReadBufferedS16(stream);
            step->anchorId = ReadBufferedS16(stream);
            ReadBufferedWideString(stream, (void**)&step->text);
            break;
        case STEP_SCRIPT_EVENT:
            // The event's payload.
            step->arg1.i = ReadBufferedS16(stream);
            break;
        }
    }
}
