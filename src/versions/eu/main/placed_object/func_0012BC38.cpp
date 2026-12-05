// SPDX-License-Identifier: CC0-1.0
// PAL: case 54 (ANIM_EVENT_POST_CAPTION) reads its third value as a plain integer instead of calling ReadBufferedString, and cases 38, 45 and 47 are written apart.
void ReadAnimationEvents(void* animation, BufferedStream* stream, s32 timed, s32* count, AnimEvent** out)
{
    AnimEvent* event;
    s32 i;
    s32 merged;
    *count = ReadBufferedS8(stream);
    *out = (AnimEvent*)AllocateZeroedFrontMemory(*count * 16);
    for (i = 0; i < *count; i++) {
        event = &(*out)[i];
        // Each event: its kind, its time when the list is timed, and its kind's payload
        event->kind = ReadBufferedS8(stream);
        if (timed) event->time.f = (f32)ReadBufferedS16(stream) * ANIMATION_SECONDS_PER_TICK;
        switch (event->kind) {
        case ANIM_EVENT_OPEN_KEY_RECORD:
        case ANIM_EVENT_QUEUE_MOVIE:
            ReadOptionalBufferedBlock(stream, (u8**)&event->firstArg.i);
            break;
        case ANIM_EVENT_PLAY_SOUND: {
            SoundChoice choice;
            SoundChoice* joined;
            s32 j;
            s32 previous;
            AnimEvent* earlier;
            merged = 0;
            // A sound: its id joins the nearest earlier sound event at the same time and this
            // event is dropped (dropped too, without its id, when that one already holds six)
            choice.ids[0] = ReadBufferedS16(stream);
            choice.target = ReadBufferedS16(stream);
            choice.nearRange = ReadBufferedS32(stream);
            choice.farRange = ReadBufferedS32(stream);
            choice.baseVolume = ReadBufferedFloat(stream);
            choice.pitch = ReadBufferedFloat(stream);
            choice.startParam = ReadBufferedFloat(stream);
            choice.count = 1;
            choice.cur = 0;
            // The search for that earlier event, written with retail's jumps: the loops that say it
            // plainly change the register allocation and the block order.
            previous = i - 1;
            do {
                j = previous;
                goto test;
            join:
                joined->ids[joined->count++] = choice.ids[0];
                goto done;
            } while (0);
        test:
            earlier = &(*out)[j];
            if (earlier->time.f != event->time.f) goto done;
            if (j < 0) goto done;
            if (earlier->kind != ANIM_EVENT_PLAY_SOUND) {
                j--;
                goto test;
            }
            *count = *count - 1;
            i = previous;
            merged = 1;
            joined = (SoundChoice*)earlier->firstArg.i;
            if (joined->count < 6) goto join;
        done:
            if (!merged) {
                event->firstArg.i = (s32)AllocateFrontMemory(0x28);
                *(SoundChoice*)event->firstArg.i = choice;
            }
            break;
        }
        case ANIM_EVENT_SET_TIME_AND_SPEED:
        case ANIM_EVENT_SET_TIME_AND_SPEED_2:
            event->firstArg.f = (f32)ReadBufferedS16(stream) * ANIMATION_SECONDS_PER_TICK;
            event->secondArg.f = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_SCRIPTED_ON:
        case ANIM_EVENT_SCRIPTED_OFF:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.i = ReadBufferedU8(stream);
            break;
        case ANIM_EVENT_SET_COLLIDER_ANCHORS:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.h.lo = ReadBufferedS8(stream);
            event->secondArg.h.hi = ReadBufferedS8(stream);
            break;
        case ANIM_EVENT_DRIVE_POSITION:
        case ANIM_EVENT_DRIVE_ROTATION:
            event->firstArg.i = (s32)AllocateZeroedFrontMemory(0xC);
            ((EventAttachmentDrive*)event->firstArg.i)->owner = ReadBufferedS16(stream);
            ((EventAttachmentDrive*)event->firstArg.i)->f4 = ReadBufferedFloat(stream);
            ((EventAttachmentDrive*)event->firstArg.i)->f8 = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_SCREEN_FADE:
        case ANIM_EVENT_FADE_SKIP:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->secondArg.i = (s32)AllocateZeroedFrontMemory(0x14);
            // A level load: the fade request to the arrival key, with its 32 bytes of text
            ((FadeRequest*)event->secondArg.i)->kind = FADE_REQUEST_KIND_LOAD_LEVEL;
            ((FadeRequest*)event->secondArg.i)->arrivalKeyA = ReadBufferedS16(stream);
            ((FadeRequest*)event->secondArg.i)->arrivalKeyB = -1;
            ((FadeRequest*)event->secondArg.i)->flags = 0;
            ((FadeRequest*)event->secondArg.i)->text = (u8*)AllocateZeroedFrontMemory(0x20);
            ReadBufferedStreamBytes(stream, 0x20, ((FadeRequest*)event->secondArg.i)->text);
            break;
        case ANIM_EVENT_LEVEL_EXIT:
            event->firstArg.i = ReadBufferedU8(stream);
            event->secondArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_START_ANIMATION:
            event->firstArg.i = (s32)AllocateZeroedFrontMemory(0x10);
            ((EventObjectPair*)event->firstArg.i)->animationId = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->targetId = ReadBufferedS16(stream);
            F32(((EventObjectPair*)event->firstArg.i)->f8) = ReadBufferedFloat(stream);
            ((EventObjectPair*)event->firstArg.i)->fC = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_PAD_RECORD_PATTERN:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->firstArg.h.hi = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_NOTIFY_OBJECT:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_CHOOSE_STEP_STATE:
        case ANIM_EVENT_PUSH_CAMERA_CONTROLLER:
        case ANIM_EVENT_REMOVE_CAMERA_CONTROLLER:
        case ANIM_EVENT_FREEZE_ATTACHMENT:
        case ANIM_EVENT_RELEASE_ATTACHMENT:
        case ANIM_EVENT_UNDRIVE_POSITION:
        case ANIM_EVENT_UNDRIVE_ROTATION:
        case ANIM_EVENT_SCALE_ON:
        case ANIM_EVENT_SCALE_OFF:
        case ANIM_EVENT_MORPHS_ON:
        case ANIM_EVENT_MORPHS_OFF:
        case ANIM_EVENT_APPLY_TRACK_POSITION:
        case ANIM_EVENT_APPLY_TRACK_ROTATION:
        case ANIM_EVENT_MARKER:
        case ANIM_EVENT_OBJECT_CALLBACK:
        case ANIM_EVENT_BIND_ENTRY_QUEUE:
            event->firstArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_SCRIPT_EVENT:
            event->firstArg.i = ReadBufferedU16(stream);
            break;
        case ANIM_EVENT_SELECT_VALUE_ENTRY:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_DESTROY_STATE_WALKER:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_SEND_REQUEST:
            event->firstArg.i = (s32)AllocateZeroedFrontMemory(0x10);
            ((EventObjectPair*)event->firstArg.i)->animationId = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->targetId = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->f8 = ReadBufferedS16(stream);
            ((EventObjectPair*)event->firstArg.i)->fC = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_SHOW_OBJECT:
        case ANIM_EVENT_HIDE_OBJECT:
            event->firstArg.i = ReadBufferedS16(stream);
            event->secondArg.f = ReadBufferedFloat(stream);
            break;
        case ANIM_EVENT_CREATE_STATE_WALKER:
        case ANIM_EVENT_RESIZE_CAPTIONS:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->firstArg.h.hi = ReadBufferedS16(stream);
            event->secondArg.h.lo = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_POST_CAPTION:
            event->firstArg.h.lo = ReadBufferedS16(stream);
            event->firstArg.h.hi = ReadBufferedS16(stream);
            event->secondArg.i = ReadBufferedS16(stream);
            break;
        case ANIM_EVENT_SET_SPEED:
        case ANIM_EVENT_START_TIMER:
        case ANIM_EVENT_SET_WORLD_VALUE:
        case ANIM_EVENT_SET_WORLD_VALUE_TARGET:
            event->firstArg.f = ReadBufferedFloat(stream);
            break;
        }
    }
}
