/* SPDX-License-Identifier: CC0-1.0 */
/* The toolchain runtime's unwinder, the whole object, 0x1FF048-0x1FFFD0: the readers of the frame
 * tables' encoded numbers, the sort of each registered table's records, the lookup of a code
 * address's record, the reading of its common record and instructions, and the registration of a
 * table, which throw (src/lib/throw.c) relies on to unwind each frame. C, built by the Linux cc1
 * of 2.9-ee-991111 (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's
 * code. */
#include "common.h"
#include "asm_func.h"

/* A frame description record: its length, the distance back to its common record, its range. */
typedef struct FrameDesc {
    u32 length;
    s32 commonDelta;
    void* start;
    u32 range;
} FrameDesc;

/* What the common record says: its augmentation string, the handler data, the return column
 * (read as a halfword by the caller, written as a word where the record is parsed). */
typedef struct CommonInfo {
    char* augmentation;
    void* handlerData;
    s32 codeAlign;
    s32 dataAlign;
    u16 returnColumn;
    u16 pad12;
    s32 pad14[3];
} CommonInfo;

/* A frame's unwind state as the caller gets it, 0x2F0 bytes: how the frame's address is
 * computed, and for each register how it was saved and where. */
typedef struct UnwindState {
    s32 cfa;
    void* handlerData;
    s64 cfaOffset;
    s64 cfaReg;
    s64 value[0x50];
    s16 cfaColumn;
    s16 returnColumn;
    u8 how[0x54];
} UnwindState;

/* The interpreter's state: the caller's, and the saved one. */
typedef struct UnwindWork {
    UnwindState state;
    struct UnwindWork* saved;
    s32 pad2F4;
} UnwindWork;

/* A registered block of frame descriptions: the code it covers, its records, its sorted table
 * of them, and the next block. */
typedef struct FrameTable {
    u32 start;
    u32 end;
    FrameDesc* records;
    FrameDesc** sorted;
    u32 count;
    struct FrameTable* next;
} FrameTable;

/* The records of a table being listed: the list, the room for a second one, and the range. */
typedef struct FrameList {
    FrameDesc** items;
    s32 count;
    FrameDesc** other;
    s32 otherCount;
    u32 lo;
    s32 hi;
} FrameList;

/* An unaligned word and halfword in the instruction stream. */
typedef struct __attribute__((packed)) Unaligned32 {
    u32 value;
} Unaligned32;

typedef struct __attribute__((packed)) Unaligned16 {
    u16 value;
} Unaligned16;

/* A record's length word, which its length does not count, and where a common record's
 * augmentation string starts (after the length, the id and the version byte). */
#define FRAME_LENGTH_SIZE 4
/* The end of SplitOutOfOrderFrames' chain of records. */
#define FRAME_CHAIN_END 0xFFFFFFFFu
#define COMMON_AUGMENTATION_OFFSET 9

/* How UnwindState.how says a register was saved: unchanged, at an offset from the frame
 * address, in another register. */
enum UnwindSaveRule {
    UNWIND_RULE_SAME = 0,
    UNWIND_RULE_OFFSET = 1,
    UNWIND_RULE_REGISTER = 2
};

/* The unwind instructions (DWARF's call frame opcodes): the three with an operand in their low
 * six bits, then the plain ones. */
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

/* A LEB128 byte: seven value bits, the continuation bit, and the last byte's sign bit. */
#define LEB128_VALUE_MASK 0x7F
#define LEB128_MORE 0x80
#define LEB128_SIGN 0x40

/* A table's elements, as MergeFrameLists and SplitOutOfOrderFrames merge them by key. */
typedef struct KeyedElem {
    s32 length;
    s32 commonDelta;
    s32 key;
} KeyedElem;

typedef struct KeyedArray {
    KeyedElem** data;
    u32 count;
} KeyedArray;

/* The head of the blocks of frame descriptions. */
static FrameTable* g_frameTableList;
/* The lock of the list, in a runtime built for one thread: its functions do nothing. It sits in the
 * word after the list (nothing reads it), and its inline functions keep FindFrameDescription's check of
 * the walk's result where retail has it. */
static s32 g_frameTableLock;

static inline s32 LockFrameTables(s32* lock) { return 0; }
static inline s32 UnlockFrameTables(s32* lock) { return 0; }

s32 CompareStrings(const char* a, const char* b);
s32 GetStringLength(const char* text);
void* EnterRuntimeLock(u32 size);
void LeaveRuntimeLock(void* block);
void AbortProgram(void) __attribute__((noreturn));
void* FillMemory(void* p, s32 value, s32 size);
FrameDesc* FindFrameDescription(void* pc);
u8* ParseCommonFrameRecord(FrameDesc* desc, CommonInfo* info);
u8* RunUnwindInstruction(u8* insn, UnwindWork* work, CommonInfo* info, u32* pc);
u8* ReadUnsignedLeb128(u8* input, u32* output);
FrameDesc** FinishFrameTableSort(FrameList* list, s32 count);
s32 CountFrameDescriptions(FrameDesc* desc);
void CollectFrameDescriptions(FrameDesc* cur, FrameList* list, s32* lo, s32* hi);
void SplitOutOfOrderFrames(KeyedArray* self, KeyedArray* out);

/* Reads an unsigned number of 7-bit groups (the top bit marks a continuation) from the unwind
 * tables and returns the position after it. */
u8* ReadUnsignedLeb128(u8* input, u32* output)
{
    u8 byte = *input;
    u32 shift = 0;
    u32 value;

    input++;
    value = byte & LEB128_VALUE_MASK;
    if (byte & LEB128_MORE) {
        do {
            byte = *input;
            shift += 7;
            input++;
            value |= (byte & LEB128_VALUE_MASK) << shift;
        } while (byte & LEB128_MORE);
    }
    *output = value;
    return input;
}

/* Reads a signed number of 7-bit groups, extending the sign from bit 6 of the last byte, and
 * returns the position after it. */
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

    if (shift < 32) {
        s32 signMask = -1;
        if (byte & LEB128_SIGN) {
            value |= signMask << shift;
        }
    }
    *output = (s32)value;
    return input;
}

/* Merges the second sorted array of frame descriptions into the first, from the back, ordered by
 * key. */
void MergeFrameLists(KeyedArray* self, KeyedArray* other)
{
    s32 j = other->count;
    if (j != 0) {
        s32 firstCount = self->count;
        s32 i = firstCount;
        do {
            KeyedElem* elem = other->data[--j];
            if (i != 0 && self->data[i - 1]->key - elem->key > 0) {
                do {
                    self->data[i + j] = self->data[i - 1];
                    i--;
                } while (i != 0 && self->data[i - 1]->key - elem->key > 0);
            }
            self->data[i + j] = elem;
        } while (j != 0);
        self->count = firstCount + other->count;
    }
}

/* The order of two records: by key. */
static inline s32 CompareFrames(KeyedElem* x, KeyedElem* y)
{
    return x->key - y->key;
}

/* The runtime's swap is a statement macro: retail's sift loops need its do-while form (a plain
 * block of the same three statements changes them). */
#define SWAP_FRAMES(x, y) do { KeyedElem* tmp = x; x = y; y = tmp; } while (0)

/* A heap sort of the records that came out of order. The two sift loops stay written out: one
 * inline sift helper (with the index as its parameter, or copied to a local) makes the
 * function 24 bytes longer. */
static inline void SortFrames(KeyedArray* erratic)
{
    KeyedElem** items = erratic->data;
    u32 count = erratic->count;
    u32 root = count;
    u32 i;

    /* Build a max-heap: sift each parent down, the larger child moving up. */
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
            } else
                break;
        }
    }
    /* Move the largest to the end, one at a time, and sift the new root down. */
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
            } else
                break;
        }
    }
}

/* The end of a table's sort: the records in order split from those out of it, these sorted and
 * merged back; the second list is freed. */
FrameDesc** FinishFrameTableSort(FrameList* list, s32 count)
{
    if (list->count != count)
        AbortProgram();
    SplitOutOfOrderFrames((KeyedArray*)list, (KeyedArray*)&list->other);
    if (list->count + list->otherCount != count)
        AbortProgram();
    SortFrames((KeyedArray*)&list->other);
    MergeFrameLists((KeyedArray*)list, (KeyedArray*)&list->other);
    LeaveRuntimeLock(list->other);
    return list->items;
}

/* Counts the frame descriptions of a block that have a common record and a start address. */
s32 CountFrameDescriptions(FrameDesc* desc)
{
    s32 count = 0;
    s32 length = desc->length;

    /* The block ends at a record of length 0. */
    if (length != 0) {
        for (;;) {
            if (desc->commonDelta != 0 && desc->start != 0)
                count++;
            desc = (FrameDesc*)((u8*)desc + length + FRAME_LENGTH_SIZE);
            if (desc->length == 0)
                break;
            length = desc->length;
        }
    }
    return count;
}

/* Appends a block's usable frame descriptions to a list and widens the lowest and highest code
 * address it has seen. */
void CollectFrameDescriptions(FrameDesc* cur, FrameList* list, s32* lo, s32* hi)
{
    s32 lowest = *lo;
    s32 highest = *hi;
    if (cur->length != 0) {
        do {
            if (cur->commonDelta != 0 && cur->start != 0) {
                list->items[list->count++] = cur;
                {
                    s32 start = (s32)cur->start;
                    s32 end = start + cur->range;
                    if ((u32)start < (u32)lowest)
                        lowest = start;
                    if ((u32)highest < (u32)end)
                        highest = end;
                }
            }
            cur = (FrameDesc*)((u8*)cur + cur->length + FRAME_LENGTH_SIZE);
        } while (cur->length != 0);
    }
    *lo = lowest;
    *hi = highest;
}

/* Counts and collects a registered block's frame descriptions, sorts them and stores the sorted
 * table with the code range it covers. */
void BuildFrameTableIndex(FrameTable* self)
{
    s32 count;
    FrameDesc** block;
    FrameList list;

    /* Count the descriptions: of every block of a list of blocks, or of the one block. */
    if (self->sorted != 0) {
        block = self->sorted;
        count = 0;
        if (*block != 0) {
            do {
                count += CountFrameDescriptions(*block);
                block++;
            } while (*block != 0);
        }
    } else {
        count = CountFrameDescriptions(self->records);
    }
    self->count = count;
    /* Collect them into a list with the code range they cover, then sort the list. */
    list.items = (FrameDesc**)EnterRuntimeLock(count << 2);
    list.other = (FrameDesc**)EnterRuntimeLock(count << 2);
    list.lo = 0xFFFFFFFF;
    list.count = 0;
    list.otherCount = 0;
    list.hi = 0;
    if (self->sorted != 0) {
        block = self->sorted;
        if (*block != 0) {
            do {
                CollectFrameDescriptions(*block, &list, (s32*)&list.lo, &list.hi);
                block++;
            } while (*block != 0);
        }
    } else {
        CollectFrameDescriptions(self->records, &list, (s32*)&list.lo, &list.hi);
    }
    self->sorted = FinishFrameTableSort(&list, count);
    self->start = list.lo;
    self->end = list.hi;
}

/* Finds the frame description holding a code address: picks the registered block covering it
 * (building its index on first use), then binary-searches its sorted table. */
FrameDesc* FindFrameDescription(void* pc)
{
    FrameTable* table;
    u32 lo, hi, mid;
    FrameDesc* desc;

    LockFrameTables(&g_frameTableLock);
    for (table = g_frameTableList; table != 0; table = table->next) {
        if (table->start == 0)
            BuildFrameTableIndex(table);
        if ((u32)pc >= table->start && (u32)pc < table->end)
            break;
    }
    UnlockFrameTables(&g_frameTableLock);
    if (table == 0)
        return 0;

    /* Binary search of the sorted descriptions by code range. */
    lo = 0;
    hi = table->count;
    while (lo < hi) {
        mid = (lo + hi) / 2;
        desc = table->sorted[mid];
        if (pc < desc->start)
            hi = mid;
        else if ((u32)pc >= (u32)desc->start + desc->range)
            lo = mid + 1;
        else
            return desc;
    }
    return 0;
}

/* Reads a frame description's common record: its augmentation string, handler data, code and data
 * alignment and return column, and returns where its instructions start; 0 for an unknown
 * augmentation. */
u8* ParseCommonFrameRecord(FrameDesc* desc, CommonInfo* info)
{
    CommonInfo* common = (CommonInfo*)((char*)&desc->commonDelta - desc->commonDelta);
    u8* cursor;
    u32 len;

    info->augmentation = (char*)common + COMMON_AUGMENTATION_OFFSET;
    if (CompareStrings(info->augmentation, "") != 0 &&
        CompareStrings(info->augmentation, "eh") != 0 &&
        info->augmentation[0] != 'z') {
        return 0;
    }
    cursor = (u8*)info->augmentation + GetStringLength(info->augmentation) + 1;
    if (CompareStrings(info->augmentation, "eh") == 0) {
        info->handlerData = (void*)((Unaligned32*)cursor)->value;
        cursor += 4;
    } else {
        info->handlerData = 0;
    }
    cursor = ReadUnsignedLeb128(cursor, (u32*)&info->codeAlign);
    cursor = ReadSignedLeb128(cursor, &info->dataAlign);
    *(s32*)&info->returnColumn = *cursor++;
    if (info->augmentation[0] == 'z') {
        cursor = ReadUnsignedLeb128(cursor, &len);
        cursor += len;
    }
    return cursor;
}

/* Runs one unwind instruction (advance the location, record a register saved at an offset, set
 * the frame address rule, push or pop the rule state) on an unwind state and returns the next
 * instruction. */
u8* RunUnwindInstruction(u8* insn, UnwindWork* work, CommonInfo* info, u32* pc)
{
    s32 offset;
    u32 reg;
    u32 reg2;
    u8 op = *insn++;

    /* The opcodes with an operand in their low six bits: advance the location, a register saved
     * at an offset. The test for restore is never reached, its advance bit being tested first. */
    if (op & CFA_ADVANCE_LOC) {
        *pc += (op & CFA_OPERAND_MASK) * info->codeAlign;
    } else if (op & CFA_OFFSET) {
        reg = op & CFA_OPERAND_MASK;
        insn = ReadUnsignedLeb128(insn, (u32*)&offset);
        offset *= info->dataAlign;
        work->state.how[reg] = UNWIND_RULE_OFFSET;
        work->state.value[reg] = offset;
    } else if (op & CFA_RESTORE) {
        reg = op & CFA_OPERAND_MASK;
        work->state.how[reg] = UNWIND_RULE_SAME;
    } else {
        switch (op) {
        case CFA_NOP:
            break;
        case CFA_SET_LOC:
            *pc = ((Unaligned32*)insn)->value;
            insn += 4;
            break;
        case CFA_ADVANCE_LOC1: /* advance the location by a byte, a half-word, a word */
            *pc += *insn;
            insn += 1;
            break;
        case CFA_ADVANCE_LOC2:
            *pc += ((Unaligned16*)insn)->value;
            insn += 2;
            break;
        case CFA_ADVANCE_LOC4:
            *pc += ((Unaligned32*)insn)->value;
            insn += 4;
            break;
        case CFA_OFFSET_EXTENDED: /* the register as an operand */
            insn = ReadUnsignedLeb128(insn, &reg);
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            offset *= info->dataAlign;
            work->state.how[reg] = UNWIND_RULE_OFFSET;
            work->state.value[reg] = offset;
            break;
        case CFA_RESTORE_EXTENDED: /* back to the rule of no change */
            insn = ReadUnsignedLeb128(insn, &reg);
            work->state.how[reg] = UNWIND_RULE_SAME;
            break;
        case CFA_UNDEFINED: /* no record */
        case CFA_SAME_VALUE:
            break;
        case CFA_REGISTER:
            insn = ReadUnsignedLeb128(insn, &reg);
            insn = ReadUnsignedLeb128(insn, &reg2);
            work->state.how[reg] = UNWIND_RULE_REGISTER;
            work->state.value[reg] = reg2;
            break;
        case CFA_DEF_CFA:
            insn = ReadUnsignedLeb128(insn, &reg);
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            work->state.cfaColumn = reg;
            work->state.cfaOffset = offset;
            break;
        case CFA_DEF_CFA_REGISTER:
            insn = ReadUnsignedLeb128(insn, &reg);
            work->state.cfaColumn = reg;
            break;
        case CFA_DEF_CFA_OFFSET:
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            work->state.cfaOffset = offset;
            break;
        case CFA_REMEMBER_STATE: {
            UnwindWork* copy = (UnwindWork*)EnterRuntimeLock(sizeof(UnwindWork));
            *copy = *work;
            work->saved = copy;
            break;
        }
        case CFA_RESTORE_STATE: {
            UnwindWork* copy = work->saved;
            *work = *copy;
            LeaveRuntimeLock(copy);
            break;
        }
        case CFA_GNU_WINDOW_SAVE: /* registers 16 to 31 at consecutive words */
            for (reg = 16; reg < 32; reg++) {
                work->state.how[reg] = UNWIND_RULE_OFFSET;
                work->state.value[reg] = (reg - 16) * 4;
            }
            break;
        case CFA_GNU_ARGS_SIZE:
            insn = ReadUnsignedLeb128(insn, (u32*)&offset);
            work->state.cfaReg = offset;
            break;
        default:
            AbortProgram();
            break;
        }
    }
    return insn;
}

/* Adds an object's frame information to the runtime's list g_frameTableList
 * (RegisterProgramFrameInfo calls it at startup). */
void RegisterFrameInfo(void* begin, FrameTable* table)
{
    table->records = begin;
    table->start = table->end = 0;
    table->count = 0;
    table->next = g_frameTableList;
    g_frameTableList = table;
    table->sorted = (FrameDesc**)begin;
}

/* Removes an object's frame information from the runtime's list g_frameTableList, freeing its sorted
 * table, and aborts when it is not there (ReleaseProgramFrameInfo calls it at exit). */
FrameTable* DeregisterFrameInfo(void* begin)
{
    FrameTable** slot = &g_frameTableList;
    FrameTable* table;

    if (g_frameTableList != 0) {
        do {
            table = *slot;
            if (table->records == begin) {
                *slot = table->next;
                if (table->start != 0)
                    LeaveRuntimeLock(table->sorted);
                return table;
            }
            slot = &table->next;
        } while (table->next != 0);
    }
    AbortProgram();
}

/* Finds the frame description of a code address and runs its unwind instructions into a state
 * record (the throw and rethrow entries call it). */
UnwindState* FindFrameUnwindState(void* target, UnwindState* out)
{
    FrameDesc* desc;
    u8* insn;
    u8* end;
    void* pc;
    CommonInfo info;
    UnwindWork work;

    desc = FindFrameDescription(target);
    if (desc == 0)
        return 0;
    insn = ParseCommonFrameRecord(desc, &info);
    if (insn == 0)
        return 0;

    FillMemory(&work, 0, sizeof(work));
    work.state.returnColumn = info.returnColumn;
    work.state.handlerData = info.handlerData;

    {
        FrameDesc* common = (FrameDesc*)((char*)&desc->commonDelta - desc->commonDelta);
        end = (u8*)common + common->length + FRAME_LENGTH_SIZE;
    }
    /* The common record's initial instructions, then the description's own up to the target
     * address. */
    while (insn < end)
        insn = RunUnwindInstruction(insn, &work, &info, 0);

    insn = (u8*)(desc + 1);
    if (info.augmentation[0] == 'z') {
        u32 skip;
        insn = ReadUnsignedLeb128(insn, &skip);
        insn += skip;
    }

    end = (u8*)desc + desc->length + FRAME_LENGTH_SIZE;
    pc = desc->start;
    while (insn < end && pc <= target)
        insn = RunUnwindInstruction(insn, &work, &info, (u32*)&pc);

    *out = work.state;
    return out;
}

/* Moves the frame descriptions that break the key order out of an array into a second one and
 * closes the gaps. */
void SplitOutOfOrderFrames(KeyedArray* self, KeyedArray* out)
{
    u32 count = self->count;
    u32 next[count];
    u32 head = FRAME_CHAIN_END;
    u32 i;
    u32 cur;
    /* Keep a chain of the records still in order (each linked to the last one not above it);
     * a record lower than the chain's head pushes those above it out to the second array. */
    for (i = 0; i < count; i++) {
        for (cur = head; cur != FRAME_CHAIN_END; cur = next[cur]) {
            KeyedElem* elem = self->data[i];
            KeyedElem* earlier = self->data[cur];
            if (elem->key - earlier->key >= 0) break;
            out->data[out->count++] = self->data[cur];
            self->data[cur] = 0;
        }
        head = i;
        next[i] = cur;
    }
    /* Close the gaps the moved records left. */
    cur = 0;
    for (i = 0; i < count; i++) {
        KeyedElem* elem = self->data[i];
        if (elem != 0) {
            self->data[cur++] = elem;
        }
    }
    self->count = cur;
}
