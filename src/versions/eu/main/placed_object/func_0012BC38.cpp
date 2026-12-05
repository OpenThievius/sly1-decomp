// SPDX-License-Identifier: CC0-1.0
// PAL: case 54 reads its third value as a plain integer instead of calling ReadBufferedString, and cases 38, 45 and 47 are written apart.
void ReadAnimationEvents(void* unused, Stream83* r, s32 flag, s32* count, AnimEvent** out)
{
    AnimEvent* e;
    s32 i;
    s32 merged;
    *count = ReadBufferedS8((BufferedStream*)r);
    *out = (AnimEvent*)AllocateZeroedFrontMemory(*count * 16);
    for (i = 0; i < *count; i++) {
        e = &(*out)[i];
        // Each event: its kind, its time when the list is timed, and its kind's payload
        e->kind = ReadBufferedS8((BufferedStream*)r);
        if (flag) e->time.f = (f32)ReadBufferedS16((BufferedStream*)r) * 0.016666668f;
        switch (e->kind) {
        case 44:
        case 51:
            ReadOptionalBufferedBlock((BufferedStream*)r, (u8**)&e->firstArg.i);
            break;
        case 0: {
            SoundChoice t;
            SoundChoice* g;
            s32 j;
            s32 k;
            AnimEvent* q;
            merged = 0;
            // A sound: its id joins the nearest earlier sound event at the same time (while that
            // one holds fewer than six), and this event is dropped
            t.ids[0] = ReadBufferedS16((BufferedStream*)r);
            t.target = ReadBufferedS16((BufferedStream*)r);
            t.nearRange = ReadBufferedS32((BufferedStream*)r);
            t.farRange = ReadBufferedS32((BufferedStream*)r);
            t.baseVolume = ReadBufferedFloat((BufferedStream*)r);
            t.pitch = ReadBufferedFloat((BufferedStream*)r);
            t.startParam = ReadBufferedFloat((BufferedStream*)r);
            t.count = 1;
            t.cur = 0;
            k = i - 1;
            do {
                j = k;
                goto test;
            ins:
                g->ids[g->count++] = t.ids[0];
                goto done;
            } while (0);
        test:
            q = &(*out)[j];
            if (q->time.f != e->time.f) goto done;
            if (j < 0) goto done;
            if (q->kind != 0) {
                j--;
                goto test;
            }
            *count = *count - 1;
            i = k;
            merged = 1;
            g = (SoundChoice*)q->firstArg.i;
            if (g->count < 6) goto ins;
        done:
            if (!merged) {
                e->firstArg.i = (s32)AllocateFrontMemory(0x28);
                *(SoundChoice*)e->firstArg.i = t;
            }
            break;
        }
        case 4:
        case 7:
            F32(e->firstArg.i) = (f32)ReadBufferedS16((BufferedStream*)r) * 0.016666668f;
            F32(e->secondArg.i) = ReadBufferedFloat((BufferedStream*)r);
            break;
        case 19:
        case 20:
            e->firstArg.i = ReadBufferedS16((BufferedStream*)r);
            e->secondArg.i = ReadBufferedU8((BufferedStream*)r);
            break;
        case 16:
            e->firstArg.i = ReadBufferedS16((BufferedStream*)r);
            H0(e->secondArg.i) = ReadBufferedS8((BufferedStream*)r);
            H2(e->secondArg.i) = ReadBufferedS8((BufferedStream*)r);
            break;
        case 21:
        case 23:
            e->firstArg.i = (s32)AllocateZeroedFrontMemory(0xC);
            ((EventAttachmentDrive*)e->firstArg.i)->owner = ReadBufferedS16((BufferedStream*)r);
            ((EventAttachmentDrive*)e->firstArg.i)->f4 = ReadBufferedFloat((BufferedStream*)r);
            ((EventAttachmentDrive*)e->firstArg.i)->f8 = ReadBufferedFloat((BufferedStream*)r);
            break;
        case 25:
        case 26:
            H0(e->firstArg.i) = ReadBufferedS16((BufferedStream*)r);
            e->secondArg.i = (s32)AllocateZeroedFrontMemory(0x14);
            // A level load: the fade request to the arrival key, with its 32 bytes of text
            ((FadeRequest*)e->secondArg.i)->kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            ((FadeRequest*)e->secondArg.i)->arrivalKeyA = ReadBufferedS16((BufferedStream*)r);
            ((FadeRequest*)e->secondArg.i)->arrivalKeyB = -1;
            ((FadeRequest*)e->secondArg.i)->flags = 0;
            ((FadeRequest*)e->secondArg.i)->text = (u8*)AllocateZeroedFrontMemory(0x20);
            ReadBufferedStreamBytes((BufferedStream*)r, 0x20, ((FadeRequest*)e->secondArg.i)->text);
            break;
        case 27:
            e->firstArg.i = ReadBufferedU8((BufferedStream*)r);
            e->secondArg.i = ReadBufferedS16((BufferedStream*)r);
            break;
        case 28:
            e->firstArg.i = (s32)AllocateZeroedFrontMemory(0x10);
            ((EventObjectPair*)e->firstArg.i)->animationId = ReadBufferedS16((BufferedStream*)r);
            ((EventObjectPair*)e->firstArg.i)->targetId = ReadBufferedS16((BufferedStream*)r);
            F32(((EventObjectPair*)e->firstArg.i)->f8) = ReadBufferedFloat((BufferedStream*)r);
            ((EventObjectPair*)e->firstArg.i)->fC = ReadBufferedFloat((BufferedStream*)r);
            break;
        case 37:
            H0(e->firstArg.i) = ReadBufferedS16((BufferedStream*)r);
            H2(e->firstArg.i) = ReadBufferedS16((BufferedStream*)r);
            break;
        case 38:
            e->firstArg.i = ReadBufferedS16((BufferedStream*)r);
            e->secondArg.i = ReadBufferedS16((BufferedStream*)r);
            break;
        case 6: case 12: case 13: case 17: case 18: case 22: case 24:
        case 29: case 30: case 31: case 32: case 35: case 36: case 39:
        case 41: case 59:
            e->firstArg.i = ReadBufferedS16((BufferedStream*)r);
            break;
        case 40:
            e->firstArg.i = ReadBufferedU16((BufferedStream*)r);
            break;
        case 45:
            e->firstArg.i = ReadBufferedS16((BufferedStream*)r);
            e->secondArg.i = ReadBufferedS16((BufferedStream*)r);
            break;
        case 47:
            e->firstArg.i = ReadBufferedS16((BufferedStream*)r);
            e->secondArg.i = ReadBufferedS16((BufferedStream*)r);
            break;
        case 48:
            e->firstArg.i = (s32)AllocateZeroedFrontMemory(0x10);
            ((EventObjectPair*)e->firstArg.i)->animationId = ReadBufferedS16((BufferedStream*)r);
            ((EventObjectPair*)e->firstArg.i)->targetId = ReadBufferedS16((BufferedStream*)r);
            ((EventObjectPair*)e->firstArg.i)->f8 = ReadBufferedS16((BufferedStream*)r);
            ((EventObjectPair*)e->firstArg.i)->fC = ReadBufferedFloat((BufferedStream*)r);
            break;
        case 9:
        case 10:
            e->firstArg.i = ReadBufferedS16((BufferedStream*)r);
            F32(e->secondArg.i) = ReadBufferedFloat((BufferedStream*)r);
            break;
        case 46:
        case 52:
            H0(e->firstArg.i) = ReadBufferedS16((BufferedStream*)r);
            H2(e->firstArg.i) = ReadBufferedS16((BufferedStream*)r);
            H0(e->secondArg.i) = ReadBufferedS16((BufferedStream*)r);
            break;
        case 54:
            H0(e->firstArg.i) = ReadBufferedS16((BufferedStream*)r);
            H2(e->firstArg.i) = ReadBufferedS16((BufferedStream*)r);
            e->secondArg.i = ReadBufferedS16((BufferedStream*)r);
            break;
        case 5:
        case 33:
        case 57:
        case 58:
            F32(e->firstArg.i) = ReadBufferedFloat((BufferedStream*)r);
            break;
        }
    }
}
