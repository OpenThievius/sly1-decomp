/* SPDX-License-Identifier: CC0-1.0 */
/* The runtime's reader of the frame tables, which say how to undo each function's stack frame: the list
 * of the tables, the search for the description of a code address, and its instructions, a small
 * language for how the frame changes from one address to the next (the call frame information of the
 * DWARF debugging format). */
#include "common.h"
#include "unaligned_word.h"
#include "frame_table.h"
#include "unwind_state.h"

/* What frame descriptions share, as the table holds it up to its augmentation string. */
typedef struct CommonRecord {
    u32 length;
    s32 id;
    u8 version;
    char augmentation[1];
} CommonRecord;

/* A common record's contents. */
typedef struct CommonInfo {
    char* augmentation;             /* "", "eh" or "z...": which other fields the record has */
    void* handlerTable;
    s32 codeAlign;                  /* what the instructions' distances and offsets are multiples of */
    s32 dataAlign;
    u32 returnRegister;
    s32 reserved[3];
} CommonInfo;

/* The state the instructions change, and the one a remember instruction kept. */
typedef struct UnwindWork {
    UnwindState state;
    struct UnwindWork* saved;
} UnwindWork;

/* A list of frame descriptions. */
typedef struct FrameArray {
    FrameDesc** items;
    u32 count;
} FrameArray;

/* What a table is sorted with: its descriptions, a second array of the same size for those found out of
 * order, and the code they cover. */
typedef struct FrameSort {
    FrameArray frames;
    FrameArray outOfOrder;
    u32 codeStart;
    u32 codeEnd;
} FrameSort;

#define FRAME_LENGTH_SIZE 4             /* a record's length does not count its own field */
#define FRAME_CHAIN_END 0xFFFFFFFFu     /* the end of SplitOutOfOrderFrames' chain */

/* The common record of a frame description. */
#define COMMON_RECORD_OF(desc) ((CommonRecord*)((char*)&(desc)->commonDelta - (desc)->commonDelta))
/* The record after one. */
#define NEXT_FRAME_DESC(desc) ((FrameDesc*)((u8*)(desc) + (desc)->length + FRAME_LENGTH_SIZE))

/* The instructions: three with an operand in their low six bits, then the others. */
enum CallFrameOpcode {
    CFA_ADVANCE_LOC = 0x40,
    CFA_OFFSET = 0x80,
    CFA_RESTORE = 0xC0,
    CFA_OPERAND_MASK = 0x3F,
    CFA_NOP = 0,
    CFA_SET_LOC = 1,
    CFA_ADVANCE_LOC1 = 2,
    CFA_ADVANCE_LOC2 = 3,
    CFA_ADVANCE_LOC4 = 4,
    CFA_OFFSET_EXTENDED = 5,
    CFA_RESTORE_EXTENDED = 6,
    CFA_UNDEFINED = 7,
    CFA_SAME_VALUE = 8,
    CFA_REGISTER = 9,
    CFA_REMEMBER_STATE = 10,
    CFA_RESTORE_STATE = 11,
    CFA_DEF_CFA = 12,
    CFA_DEF_CFA_REGISTER = 13,
    CFA_DEF_CFA_OFFSET = 14,
    CFA_GNU_WINDOW_SAVE = 45,
    CFA_GNU_ARGS_SIZE = 46
};

/* A byte of a LEB128 number: seven bits of it, the lowest first, and whether more follow. The top bit
 * of the last seven is a signed number's sign. */
#define LEB128_VALUE_MASK 0x7F
#define LEB128_MORE 0x80
#define LEB128_SIGN 0x40

/* The registered tables. */
static FrameTable* g_frameTableList;
/* Their lock, which does nothing in a runtime for one thread. */
static s32 g_frameTableLock = 0;

static inline s32 LockFrameTables(s32* lock) { return 0; }
static inline s32 UnlockFrameTables(s32* lock) { return 0; }

#include "functions/string_helpers.h"
#include "functions/abort.h"
#include "functions/heap.h"
#include "functions/memory_set.h"
#include "functions/string_compare.h"
#include "functions/unwind.h"

/* Reads an unsigned LEB128 number. Returns the position after it. */
u8* ReadUnsignedLeb128(u8* input, u32* output)
{
    u8 byte = *input;
    u32 shift = 0;
    u32 value;

    input++;
    value = byte & LEB128_VALUE_MASK;
    while (byte & LEB128_MORE) {
        byte = *input;
        shift += 7;
        input++;
        value |= (byte & LEB128_VALUE_MASK) << shift;
    }
    *output = value;
    return input;
}

/* Reads a signed LEB128 number. Returns the position after it. */
u8* ReadSignedLeb128(u8* input, s32* output)
{
    u32 shift = 0;
    u32 value = 0;
    u8 byte;

    do {
        byte = *input++;
        value |= (u32)(byte & LEB128_VALUE_MASK) << shift;
        shift += 7;
    } while (byte & LEB128_MORE);

    if (shift < 32 && (byte & LEB128_SIGN)) {
        value |= -1 << shift;
    }
    *output = (s32)value;
    return input;
}

/* The order of two descriptions, by their code. */
static inline s32 CompareFrames(FrameDesc* a, FrameDesc* b)
{
    return (s32)a->codeStart - (s32)b->codeStart;
}

/* Merges a second sorted array into a sorted array with room for both. */
void MergeFrameLists(FrameArray* frames, FrameArray* added)
{
    s32 j = added->count;
    if (j != 0) {
        s32 count = frames->count;
        s32 i = count;
        do {
            FrameDesc* desc = added->items[--j];
            while (i != 0 && CompareFrames(frames->items[i - 1], desc) > 0) {
                frames->items[i + j] = frames->items[i - 1];
                i--;
            }
            frames->items[i + j] = desc;
        } while (j != 0);
        frames->count = count + added->count;
    }
}

#define SWAP_FRAMES(a, b) do { FrameDesc* held = a; a = b; b = held; } while (0)

/* Sorts an array: a heap sort. */
static inline void SortFrames(FrameArray* frames)
{
    FrameDesc** items = frames->items;
    u32 count = frames->count;
    u32 root = count;
    u32 i;

    while (root > 0) {
        --root;
        for (i = root; 2 * i + 1 < count;) {
            if (2 * i + 2 < count && CompareFrames(items[2 * i + 2], items[2 * i + 1]) > 0
                && CompareFrames(items[2 * i + 2], items[i]) > 0) {
                SWAP_FRAMES(items[i], items[2 * i + 2]);
                i = 2 * i + 2;
            } else if (CompareFrames(items[2 * i + 1], items[i]) > 0) {
                SWAP_FRAMES(items[i], items[2 * i + 1]);
                i = 2 * i + 1;
            } else {
                break;
            }
        }
    }
    while (count > 1) {
        --count;
        SWAP_FRAMES(items[0], items[count]);
        for (i = 0; 2 * i + 1 < count;) {
            if (2 * i + 2 < count && CompareFrames(items[2 * i + 2], items[2 * i + 1]) > 0
                && CompareFrames(items[2 * i + 2], items[i]) > 0) {
                SWAP_FRAMES(items[i], items[2 * i + 2]);
                i = 2 * i + 2;
            } else if (CompareFrames(items[2 * i + 1], items[i]) > 0) {
                SWAP_FRAMES(items[i], items[2 * i + 1]);
                i = 2 * i + 1;
            } else {
                break;
            }
        }
    }
}

/* Sorts the descriptions collected, count of them, and returns them. They come almost sorted, so only
 * those out of order are sorted, and merged back. */
FrameDesc** SortCollectedFrames(FrameSort* sort, s32 count)
{
    if (sort->frames.count != count) {
        AbortProgram();
    }
    SplitOutOfOrderFrames(&sort->frames, &sort->outOfOrder);
    if (sort->frames.count + sort->outOfOrder.count != count) {
        AbortProgram();
    }
    SortFrames(&sort->outOfOrder);
    MergeFrameLists(&sort->frames, &sort->outOfOrder);
    FreeRuntimeMemory(sort->outOfOrder.items);
    return sort->frames.items;
}

/* The number of frame descriptions of functions in a list of records. */
s32 CountFrameDescriptions(FrameDesc* desc)
{
    s32 count = 0;

    for (; desc->length != 0; desc = NEXT_FRAME_DESC(desc)) {
        if (desc->commonDelta != 0 && desc->codeStart) {
            count++;
        }
    }
    return count;
}

/* Adds the frame descriptions of functions in a list of records to a sort, and widens the code range to
 * theirs. */
void CollectFrameDescriptions(FrameDesc* desc, FrameSort* sort, u32* codeStart, u32* codeEnd)
{
    u32 lowest = *codeStart;
    u32 highest = *codeEnd;

    for (; desc->length != 0; desc = NEXT_FRAME_DESC(desc)) {
        if (desc->commonDelta != 0 && desc->codeStart) {
            u32 start;
            u32 end;
            sort->frames.items[sort->frames.count++] = desc;
            start = (u32)desc->codeStart;
            end = start + desc->codeSize;
            if (start < lowest) {
                lowest = start;
            }
            if (end > highest) {
                highest = end;
            }
        }
    }
    *codeStart = lowest;
    *codeEnd = highest;
}

/* Sorts a registered table for the search. */
void SortFrameTable(FrameTable* table)
{
    s32 count;
    FrameDesc** list;
    FrameSort sort;

    /* The table is either a list of lists of records, ended by NULL, or one list. */
    if (table->sorted) {
        list = table->sorted;
        count = 0;
        while (*list) {
            count += CountFrameDescriptions(*list);
            list++;
        }
    } else {
        count = CountFrameDescriptions(table->records);
    }
    table->count = count;
    sort.frames.items = (FrameDesc**)AllocateRuntimeMemory(count * sizeof(FrameDesc*));
    sort.outOfOrder.items = (FrameDesc**)AllocateRuntimeMemory(count * sizeof(FrameDesc*));
    sort.codeStart = 0xFFFFFFFF;
    sort.frames.count = 0;
    sort.outOfOrder.count = 0;
    sort.codeEnd = 0;
    if (table->sorted) {
        for (list = table->sorted; *list; list++) {
            CollectFrameDescriptions(*list, &sort, &sort.codeStart, &sort.codeEnd);
        }
    } else {
        CollectFrameDescriptions(table->records, &sort, &sort.codeStart, &sort.codeEnd);
    }
    table->sorted = SortCollectedFrames(&sort, count);
    table->codeStart = sort.codeStart;
    table->codeEnd = sort.codeEnd;
}

/* The frame description of the function that holds a code address, or NULL. */
FrameDesc* FindFrameDescription(void* pc)
{
    FrameTable* table;
    u32 lo, hi, mid;
    FrameDesc* desc;

    LockFrameTables(&g_frameTableLock);
    for (table = g_frameTableList; table; table = table->next) {
        if (table->codeStart == 0) {
            SortFrameTable(table);
        }
        if ((u32)pc >= table->codeStart && (u32)pc < table->codeEnd) {
            break;
        }
    }
    UnlockFrameTables(&g_frameTableLock);
    if (!table) {
        return NULL;
    }

    lo = 0;
    hi = table->count;
    while (lo < hi) {
        mid = (lo + hi) / 2;
        desc = table->sorted[mid];
        if (pc < desc->codeStart) {
            hi = mid;
        } else if ((u32)pc >= (u32)desc->codeStart + desc->codeSize) {
            lo = mid + 1;
        } else {
            return desc;
        }
    }
    return NULL;
}

/* Reads the common record of a description. Returns its instructions, or NULL for a record of an unknown
 * kind. */
u8* ParseCommonFrameRecord(FrameDesc* desc, CommonInfo* info)
{
    CommonRecord* common = COMMON_RECORD_OF(desc);
    u8* cursor;
    u32 length;

    info->augmentation = common->augmentation;
    if (CompareStrings(info->augmentation, "") != 0
        && CompareStrings(info->augmentation, "eh") != 0
        && info->augmentation[0] != 'z') {
        return NULL;
    }
    cursor = (u8*)info->augmentation + GetStringLength(info->augmentation) + 1;
    if (CompareStrings(info->augmentation, "eh") == 0) {
        info->handlerTable = (void*)LOAD_WORD(cursor);
        cursor += 4;
    } else {
        info->handlerTable = NULL;
    }
    cursor = ReadUnsignedLeb128(cursor, (u32*)&info->codeAlign);
    cursor = ReadSignedLeb128(cursor, &info->dataAlign);
    info->returnRegister = *cursor++;
    if (info->augmentation[0] == 'z') {
        cursor = ReadUnsignedLeb128(cursor, &length);
        cursor += length;
    }
    return cursor;
}

/* Runs one instruction on a state. *pc is the address the state is for; an instruction that changes it
 * ends the instructions of the address before. Returns the next instruction. */
u8* RunUnwindInstruction(u8* insn, UnwindWork* work, CommonInfo* info, u32* pc)
{
    s32 offset;
    u32 reg;
    u32 reg2;
    u8 op = *insn++;

    /* Bug: CFA_RESTORE holds the bits of CFA_ADVANCE_LOC and is taken for it. */
    if (op & CFA_ADVANCE_LOC) {
        *pc += (op & CFA_OPERAND_MASK) * info->codeAlign;
    } else if (op & CFA_OFFSET) {
        reg = op & CFA_OPERAND_MASK;
        insn = ReadUnsignedLeb128(insn, (u32*)&offset);
        offset *= info->dataAlign;
        work->state.rule[reg] = UNWIND_IN_FRAME;
        work->state.value[reg] = offset;
    } else if (op & CFA_RESTORE) {
        reg = op & CFA_OPERAND_MASK;
        work->state.rule[reg] = UNWIND_UNCHANGED;
    } else {
        switch (op) {
        case CFA_NOP:
            break;
        case CFA_SET_LOC:
            *pc = LOAD_WORD(insn);
            insn += 4;
            break;
        case CFA_ADVANCE_LOC1:
            *pc += *insn;
            insn += 1;
            break;
        case CFA_ADVANCE_LOC2:
            *pc += ((UnalignedHalfword*)insn)->value;
            insn += 2;
            break;
        case CFA_ADVANCE_LOC4:
            *pc += LOAD_WORD(insn);
            insn += 4;
            break;
        case CFA_OFFSET_EXTENDED:
            insn = ReadUnsignedLeb128(insn, &reg);
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            offset *= info->dataAlign;
            work->state.rule[reg] = UNWIND_IN_FRAME;
            work->state.value[reg] = offset;
            break;
        case CFA_RESTORE_EXTENDED:
            insn = ReadUnsignedLeb128(insn, &reg);
            work->state.rule[reg] = UNWIND_UNCHANGED;
            break;
        case CFA_UNDEFINED:
        case CFA_SAME_VALUE:
            break;
        case CFA_REGISTER:
            insn = ReadUnsignedLeb128(insn, &reg);
            insn = ReadUnsignedLeb128(insn, &reg2);
            work->state.rule[reg] = UNWIND_IN_REGISTER;
            work->state.value[reg] = reg2;
            break;
        case CFA_DEF_CFA:
            insn = ReadUnsignedLeb128(insn, &reg);
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            work->state.cfaRegister = reg;
            work->state.cfaOffset = offset;
            break;
        case CFA_DEF_CFA_REGISTER:
            insn = ReadUnsignedLeb128(insn, &reg);
            work->state.cfaRegister = reg;
            break;
        case CFA_DEF_CFA_OFFSET:
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            work->state.cfaOffset = offset;
            break;
        case CFA_REMEMBER_STATE: {
            UnwindWork* copy = (UnwindWork*)AllocateRuntimeMemory(sizeof(UnwindWork));
            *copy = *work;
            work->saved = copy;
            break;
        }
        case CFA_RESTORE_STATE: {
            UnwindWork* copy = work->saved;
            *work = *copy;
            FreeRuntimeMemory(copy);
            break;
        }
        case CFA_GNU_WINDOW_SAVE:   /* a register window: 16 to 31, in consecutive words */
            for (reg = 16; reg < 32; reg++) {
                work->state.rule[reg] = UNWIND_IN_FRAME;
                work->state.value[reg] = (reg - 16) * 4;
            }
            break;
        case CFA_GNU_ARGS_SIZE:
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            work->state.argsSize = offset;
            break;
        default:
            AbortProgram();
            break;
        }
    }
    return insn;
}

/* Registers a list of lists of frame descriptions; `table` is the runtime's record of it. */
void RegisterFrameInfo(void* lists, FrameTable* table)
{
    table->records = lists;
    table->codeStart = table->codeEnd = 0;
    table->count = 0;
    table->next = g_frameTableList;
    g_frameTableList = table;
    table->sorted = (FrameDesc**)lists;
}

/* Takes a registered list back, and returns the record of it. */
FrameTable* DeregisterFrameInfo(void* lists)
{
    FrameTable** slot = &g_frameTableList;
    FrameTable* table;

    if (g_frameTableList) {
        do {
            table = *slot;
            if (table->records == lists) {
                *slot = table->next;
                if (table->codeStart != 0) {
                    FreeRuntimeMemory(table->sorted);
                }
                return table;
            }
            slot = &table->next;
        } while (table->next);
    }
    AbortProgram();
}

/* Reads how to undo the frame of the function that holds an address, at that address. Returns `out`, or
 * NULL when the function has no frame description. */
UnwindState* FindFrameUnwindState(void* target, UnwindState* out)
{
    FrameDesc* desc;
    CommonRecord* common;
    u8* insn;
    u8* end;
    void* pc;
    CommonInfo info;
    UnwindWork work;

    desc = FindFrameDescription(target);
    if (!desc) {
        return NULL;
    }
    insn = ParseCommonFrameRecord(desc, &info);
    if (!insn) {
        return NULL;
    }

    FillMemory(&work, 0, sizeof(work));
    work.state.returnRegister = info.returnRegister;
    work.state.handlerTable = info.handlerTable;

    /* The common instructions, for the function's start. */
    common = COMMON_RECORD_OF(desc);
    end = (u8*)common + common->length + FRAME_LENGTH_SIZE;
    while (insn < end) {
        insn = RunUnwindInstruction(insn, &work, &info, NULL);
    }

    /* The function's own, up to the address. */
    insn = (u8*)(desc + 1);
    if (info.augmentation[0] == 'z') {
        u32 length;
        insn = ReadUnsignedLeb128(insn, &length);
        insn += length;
    }
    end = (u8*)desc + desc->length + FRAME_LENGTH_SIZE;
    pc = desc->codeStart;
    while (insn < end && pc <= target) {
        insn = RunUnwindInstruction(insn, &work, &info, (u32*)&pc);
    }

    *out = work.state;
    return out;
}

/* Moves the descriptions that are out of order from an array to another, in linear time: it keeps a chain
 * of those in order so far, and one lower than the chain's end pushes out those above it. */
void SplitOutOfOrderFrames(FrameArray* frames, FrameArray* outOfOrder)
{
    u32 count = frames->count;
    u32 previous[count];
    u32 last = FRAME_CHAIN_END;
    u32 i;
    u32 k;

    for (i = 0; i < count; i++) {
        for (k = last; k != FRAME_CHAIN_END; k = previous[k]) {
            if (CompareFrames(frames->items[i], frames->items[k]) >= 0) {
                break;
            }
            outOfOrder->items[outOfOrder->count++] = frames->items[k];
            frames->items[k] = NULL;
        }
        last = i;
        previous[i] = k;
    }
    k = 0;
    for (i = 0; i < count; i++) {
        if (frames->items[i]) {
            frames->items[k++] = frames->items[i];
        }
    }
    frames->count = k;
}
