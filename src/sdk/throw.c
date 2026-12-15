/* SPDX-License-Identifier: CC0-1.0 */
/* The C++ runtime's exception support:
 * the terminate hook, the per-thread exception context, the handler chain's throw and unwind, the
 * unwind tables' range lookup and the throw and rethrow entry points.
 * C, built with -fexceptions (config/cflags.tsv): the throw and rethrow entries save every register
 * and return into the handler through __builtin_unwind_init and __builtin_eh_return, which only
 * GCC's C front end has. Written for this project. */
#include "common.h"
#include "exception_record.h"
#include "handler_span_table.h"

/* The end marker of a range table (FindInnermostRangeValue) and of a handler span table. */
#define UNWIND_TABLE_END 0xFFFFFFFFu
/* An unwind table entry's first word when the entry is a handler span table
 * (FindHandlerInSpanTable); a range table starts with its first range instead. */
#define UNWIND_ENTRY_SPAN_TABLE 0xFFFFFFFEu

/* UnwindFrame::how: how a frame keeps a register. */
enum RegisterSaveKind {
    REGISTER_UNSAVED = 0,
    REGISTER_SAVED_IN_MEMORY = 1,   /* at the frame address plus the register's value */
    REGISTER_SAVED_AS_ALIAS = 2,    /* in the register its value names */
};

/* The registers the unwinder restores (0 to 0x4E). */
#define UNWIND_REGISTER_COUNT 0x4F
/* The saved registers' sizes by number: 16 bytes below the first (the 128-bit general registers),
 * 4 from it to the last, 8 above. */
#define UNWIND_FIRST_WORD_REGISTER 0x1F
#define UNWIND_LAST_WORD_REGISTER 0x3F

/* The reason a handler's cleanup is called with when a throw runs it. [inference] */
#define CLEANUP_REASON_THROW 2

/* A frame's unwind table entry: its first word is UNWIND_ENTRY_SPAN_TABLE for a span table. */
typedef struct UnwindEntry {
    u32 word;
} UnwindEntry;

/* A frame's unwind state, 0x2F0 bytes: its canonical frame address, the unwind table entry of
 * its code, then the registers it saved: a table of 8-byte values (what each register held)
 * and, from 0x29C, how each is kept (1: in memory at the address above, 2: as another
 * register), read by ResolveSavedRegisterSlot. The 4-byte words from 0x10 are the same bytes
 * (FindHandlerAndRestoreRegisters reads the alias of a register that way). It is the record
 * unwind.c fills as its UnwindState (FindFrameUnwindState), kept apart because this file reads it
 * with other types: the save kinds as signed bytes (unsigned ones, as unwind.c has them, change
 * three of its functions), the offset at 0x08 by its low word, the slots from 0x10 also as words. */
typedef struct __attribute__((aligned(8))) UnwindFrame {
    s32 cfa;                /* 0x00 */
    UnwindEntry* entry;     /* 0x04 */
    s32 cfaAdjust;          /* 0x08 */
    s32 cfaAdjustHigh;      /* 0x0C: the high word of the 64-bit offset unwind.c writes at 0x08 */
    union {
        s32 words[0xA2];    /* 0x10 */
        struct {
            s32 reserved[2]; /* 0x10: words[0] and words[1] */
            s64 tbl[80];    /* 0x18 */
        } wide;
    } saved;
    u16 cfaReg;             /* 0x298: the register the frame address is kept relative to */
    u16 returnReg;          /* 0x29A: the register holding the return address */
    s8 how[0x54];           /* 0x29C: a RegisterSaveKind for each register */
} UnwindFrame;

typedef char check_UnwindFrame[sizeof(UnwindFrame) == 0x2F0 ? 1 : -1];

/* The runtime's exception context, one per thread (GetExceptionContext): the handler found at 0,
 * the chain of handlers at 4, the record of the exception being handled at 8
 * (include/exception_record.h) and the index a throw recorded at 0xC. */
typedef struct EhContext {
    s32 handler;            /* 0x00 */
    void** chain;           /* 0x04 */
    ExceptionRecordHeader* active; /* 0x08 */
    s32 pending;            /* 0x0C */
} EhContext;

typedef struct CodeAddress CodeAddress;

#include "functions/abort.h"
#include "functions/heap.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "functions/string_compare.h"
#include "functions/throw.h"

/* unwind.c's FindFrameUnwindState, with the record it fills as this file reads it (UnwindFrame). */
UnwindFrame* FindFrameUnwindState(void* pc, UnwindFrame* frame);

void ThrowToTopHandler(void) __attribute__((noreturn));

/* The terminate hook, and the function that returns the exception context. */
void (*g_terminateHandler)(void) = AbortOnTerminate;
EhContext* (*g_exceptionContextGetter)(void) = (EhContext* (*)(void))InstallExceptionContextGetter;

/* The default terminate hook g_terminateHandler: calls AbortProgram. */
void AbortOnTerminate(void)
{
    AbortProgram();
}

/* Calls the function the terminate hook g_terminateHandler holds (the exception runtime and
 * HandleAbstractCall call it). */
void RunTerminateHook(void)
{
    (*g_terminateHandler)();
}

/* Compares a type's name with a given one through CompareStrings: returns its
 * third argument when they are equal, 0 otherwise; it sits in the exception runtime's unwind
 * table with no direct caller. */
s32 SelectArgumentIfTypeNamesEqual(const char* typeName, const char* name, s32 fallback)
{
    s32 result = fallback;
    if (CompareStrings(typeName, name) != 0) {
        result = 0;
    }
    return result;
}

/* Empty, with no caller: only the exception runtime's unwind table names it. */
void DoNothingForExceptionRuntime(void) {}

/* The 0x18-byte block the runtime allocates zeroed, its word at 4 pointing to its own last 8
 * bytes. */
typedef struct ExceptionBlock {
    s32 reserved;
    u8* storage;            /* 0x04: points to inlineStorage */
    s32 reserved2[2];
    s32 inlineStorage[2];   /* 0x10 */
} ExceptionBlock;

typedef char check_ExceptionBlock[sizeof(ExceptionBlock) == 0x18 ? 1 : -1];

/* Allocates a 0x18-byte node with AllocateRuntimeMemory, calls RunTerminateHook when that fails,
 * zeroes it and points its field at +4 to its own +0x10; it sits in the exception runtime's
 * unwind table with no direct caller. */
ExceptionBlock* AllocateZeroedNodeOrTerminate(void)
{
    ExceptionBlock* block = (ExceptionBlock*)AllocateRuntimeMemory(sizeof(ExceptionBlock));
    if (block == NULL) {
        RunTerminateHook();
    }
    FillMemory(block, 0, sizeof(ExceptionBlock));
    block->storage = (u8*)block->inlineStorage;
    return block;
}

/* Returns the exception context by calling the getter in g_exceptionContextGetter. */
s32 GetExceptionContext(void)
{
    return (s32)(*g_exceptionContextGetter)();
}

/* Returns the address of the active exception pointer, at +8 of the exception context; the
 * exception entry points read it. */
ExceptionRecordHeader** GetActiveExceptionSlot(void)
{
    return &(*g_exceptionContextGetter)()->active;
}

/* First call of g_exceptionContextGetter: replaces it with GetStaticExceptionContext and calls
   that. */
void InstallExceptionContextGetter(void)
{
    g_exceptionContextGetter = GetStaticExceptionContext;
    g_exceptionContextGetter();
}

static EhContext g_staticExceptionContext;
static s32 g_staticExceptionContextReady;
static void* g_staticHandlerChain[2];

/* Returns the single static exception context, zeroing it and giving it a handler buffer on first
 * use; the runtime has one thread. */
EhContext* GetStaticExceptionContext(void)
{
    if (g_staticExceptionContextReady == 0) {
        g_staticExceptionContextReady = 1;
        FillMemory(&g_staticExceptionContext, 0, sizeof(EhContext));
        g_staticExceptionContext.chain = g_staticHandlerChain;
    }
    return &g_staticExceptionContext;
}

/* Returns the address of the handler chain head, at +4 of the exception context. */
u8* GetHandlerChainSlot(void)
{
    return (u8*)&(*g_exceptionContextGetter)()->chain;
}

/* Pops and calls each cleanup of a handler's list (a cleanup: the next one, the function, its
 * argument). */
static inline void RunCleanupList(void*** cleanups)
{
    while (cleanups[0] != NULL) {
        void (*fn)(void*, s32) = (void (*)(void*, s32))cleanups[0][1];
        void* cleanupArg = cleanups[0][2];
        cleanups[0] = (void**)cleanups[0][0];
        fn(cleanupArg, CLEANUP_REASON_THROW);
    }
}

/* Throws: runs the cleanups registered in the top handler, then jumps to that handler. */
void ThrowToTopHandler(void)
{
    EhContext* ctx = (EhContext*)(*g_exceptionContextGetter)();
    void*** chain = &ctx->chain;
    void*** cleanups = (void***)&(*chain)[1];
    void* buf;

    /* Run the top handler's cleanups under a handler of their own: a cleanup that throws ends the
     * program */
    if (cleanups[0] != NULL) {
        double space[200];
        void** frame = (void**)space;
        frame[1] = NULL;
        frame[0] = *chain;
        if (!__builtin_setjmp(&frame[2])) {
            *chain = frame;
            RunCleanupList(cleanups);
            *chain = (void**)frame[0];
        } else {
            RunTerminateHook();
        }
    }

    /* No exception or no handler left: terminate */
    if (ctx->active == NULL || (*chain)[0] == NULL) {
        RunTerminateHook();
    }

    /* Pop the top handler and jump into it */
    buf = &(*chain)[2];
    *chain = (void**)(*chain)[0];
    __builtin_longjmp(buf, 1);
}

/* Pops the top handler after running its cleanups, then throws again. */
void PopHandlerAndThrow(void)
{
    EhContext* ctx = (EhContext*)(*g_exceptionContextGetter)();
    void*** chain = &ctx->chain;
    void*** cleanups = (void***)&(*chain)[1];

    /* Run the top handler's cleanups as ThrowToTopHandler does */
    if (cleanups[0] != NULL) {
        double space[200];
        void** frame = (void**)space;
        frame[1] = NULL;
        frame[0] = *chain;
        if (!__builtin_setjmp(&frame[2])) {
            *chain = frame;
            RunCleanupList(cleanups);
            *chain = (void**)frame[0];
        } else {
            RunTerminateHook();
        }
    }

    *chain = (void**)(*chain)[0];
    ThrowToTopHandler();
}

/* Asks the active exception's type information, through its type-test callback, whether the
 * exception is of a given type, and returns the answer. */
s32 ActiveExceptionMatches(void* type)
{
    ExceptionRecordHeader* info = *GetActiveExceptionSlot();
    s32 (*match)(ExceptionRecordHeader*, void*, void*) = info->match;
    if (match == NULL) {
        return 0;
    }
    return match(info, type, NULL) != 0;
}

/* Reads an exception record's subkind. */
s16 GetExceptionRecordSubkind(void* object)
{
    return ((ExceptionRecordHeader*)object)->subkind;
}

/* Reads an exception record's kind. */
s16 GetExceptionRecordKind(void* object)
{
    return ((ExceptionRecordHeader*)object)->kind;
}

/* A range of a range table: the code it covers and its value. */
typedef struct UnwindRange {
    u32 lo;
    u32 hi;
    s32 value;
} UnwindRange;

/* Looks a code address up in a table of (low, high, value) ranges ended by 0xFFFFFFFF and returns
 * the value of the narrowest range holding it, else 0; FindHandlerAndRestoreRegisters calls it. */
s32 FindInnermostRangeValue(u32 key, UnwindRange* ranges)
{
    s32 best, i;
    if (ranges != NULL) {
        /* The ranges are sorted by their start: past the key's ranges, nothing else holds it */
        best = -1;
        for (i = 0; ranges[i].lo != UNWIND_TABLE_END; i++) {
            if (key >= ranges[i].lo && key < ranges[i].hi) {
                if (best == -1 || (ranges[best].hi >= ranges[i].hi && ranges[best].lo <= ranges[i].lo)) {
                    best = i;
                }
            } else if (best >= 0 && key < ranges[i].lo) {
                break;
            }
        }
        if (best != -1) {
            return ranges[best].value;
        }
    }
    return 0;
}

/* The pending record the context's word at 0xC points to: its count is the key to resume from. */
typedef struct PendingHandlerRecord {
    s32 reserved;
    s32 count;
} PendingHandlerRecord;

/* Walks a table of code spans with handler callbacks, asks each matching span's callback whether
 * it takes the exception, and returns the span's value, flagging cleanup-only matches. */
s32 FindHandlerInSpanTable(s32 where, void* table, ExceptionRecordHeader* exception, s32 resuming, s32* cleanupOnly)
{
    s32 result = 0;
    s32 key = where;
    HandlerSpan* base;
    s32 idx;
    s32 taken;

    /* Resuming starts after the span the last search stopped at, with the key it kept */
    *cleanupOnly = 1;
    if (table != NULL) {
        idx = 0;
        base = ((HandlerSpanTable*)table)->spans;
        if (resuming != 0) {
            idx = (HandlerSpan*)where - base;
            key = ((PendingHandlerRecord*)where)->count - 1;
            if (base[idx].lo != UNWIND_TABLE_END) {
                idx++;
            }
        } else {
            key = key - 1;
        }
        /* The first span holding the key gives the value; the search stops at a span whose
         * matcher takes the exception, which makes it a handler and not only a cleanup */
        while (base[idx].lo != UNWIND_TABLE_END) {
            if ((u32)key >= base[idx].lo && (u32)key < base[idx].hi) {
                if (base[idx].typeFn != NULL) {
                    if (exception->match != NULL) {
                        taken = exception->match(exception, base[idx].typeFn, table);
                        if (taken != 0) {
                            if (result == 0) {
                                result = base[idx].value;
                            }
                            *cleanupOnly = 0;
                            return result;
                        }
                    }
                } else {
                    if (result == 0) {
                        result = base[idx].value;
                    }
                }
            }
            idx++;
        }
    }
    return result;
}

/* Follows a register's redirections in an unwind state until it reaches a saved register, and
 * returns its storage; aborts when it was not saved. */
u8* ResolveSavedRegisterSlot(u32 idx, UnwindFrame* self, UnwindFrame* other)
{
    while (self->how[idx] == REGISTER_SAVED_AS_ALIAS) {
        idx = self->saved.wide.tbl[idx];
    }
    if (self->how[idx] == REGISTER_SAVED_IN_MEMORY) {
        return (u8*)self->cfa + self->saved.wide.tbl[idx];
    }
    AbortProgram();
}

/* Copies one saved register from one unwind state's storage to another's: 16 bytes for those
 * below 0x1F (the 128-bit general registers), 4 for 0x1F to 0x3F, 8 above. */
void* CopySavedRegister(s32 reg, UnwindFrame* fromFrame, UnwindFrame* toFrame)
{
    u8* src = ResolveSavedRegisterSlot(reg, fromFrame, NULL);
    u8* dst = ResolveSavedRegisterSlot(reg, toFrame, NULL);
    s32 size;
    if (reg >= UNWIND_FIRST_WORD_REGISTER) {
        size = reg <= UNWIND_LAST_WORD_REGISTER ? 4 : 8;
    } else {
        size = 16;
    }
    return CopyBytes(dst, src, size);
}

/* Finds the unwind state of a code address, then works out the frame's own address from the
 * caller's state and the frame's offset; the handler search calls it for each frame. */
UnwindFrame* UnwindOneFrame(CodeAddress* pc, UnwindFrame* inner, UnwindFrame* buffer)
{
    UnwindFrame* frame = FindFrameUnwindState(pc, buffer);
    u16 cfaReg;
    if (frame == NULL) {
        return NULL;
    }
    cfaReg = frame->cfaReg;
    /* The caller's frame address register, as the inner frame saved it or as it still is */
    if (inner->how[cfaReg] != REGISTER_UNSAVED) {
        s64 savedCfa = *(s64*)ResolveSavedRegisterSlot(cfaReg, inner, NULL);
        frame->cfa = (s32)savedCfa;
    } else {
        frame->cfa = inner->cfa;
    }
    frame->cfa += frame->cfaAdjust;
    return frame;
}

/* Does nothing: the search calls it when the only handler found is a cleanup. [inference] A hook
 * for a debugger's breakpoint. */
void NoteCleanupOnlyHandler(void) {}

/* The return address of an unwind frame: the 8-byte saved value of its return register, followed
 * through the unwind state's redirections (ResolveSavedRegisterSlot), narrowed to an address. */
static inline CodeAddress* FrameReturnAddress(UnwindFrame* frame, UnwindFrame* other)
{
    s64 saved = *(s64*)ResolveSavedRegisterSlot(frame->returnReg, frame, other);
    return (CodeAddress*)(s32)saved;
}

/* Always 0: the placeholder of a register-window test the runtime has no use for on this CPU. */
static inline s32 RegisterInWindow(s32 reg, UnwindFrame* frame)
{
    return 0;
}

/* Walks frames outwards from a code address until a handler takes the exception, then unwinds the
 * saved registers up to that frame; terminates when there is none; the throw and rethrow entries
 * call it. */
void* FindHandlerAndRestoreRegisters(EhContext* context, void* startAddress, UnwindFrame* registerFrame, UnwindFrame** outFrame)
{
    CodeAddress* pc = (CodeAddress*)startAddress;
    UnwindFrame scratchFrame;
    UnwindFrame saved;
    UnwindFrame* frame = *outFrame;
    UnwindFrame* scratch = &scratchFrame;
    CodeAddress* startPc = pc;
    s32 res = 0;
    s32 pending = context->pending != 0;
    ExceptionRecordHeader* exception = context->active;
    s32 cleanup;
    s32 savedRes;
    CodeAddress* savedPc;
    s32 onlyCleanup;
    s32 savedState;
    s32 i;

    /* Walk outwards one frame at a time, looking the address up in the frame's handler table (a
     * span table for new-style entries, a range table otherwise); keep the first cleanup and stop
     * at the first frame with a real handler */
    onlyCleanup = 0;
    savedState = 0;
    cleanup = 0;
    for (;;) {
        UnwindFrame* previous = frame;
        s32 isNew;
        frame = UnwindOneFrame(pc, frame, scratch);
        scratch = previous;
        if (frame == NULL) {
            break;
        }
        if (frame->entry == NULL) {
            isNew = 0;
        } else {
            isNew = frame->entry->word == UNWIND_ENTRY_SPAN_TABLE;
        }
        if (pending) {
            pending = 0;
            res = FindHandlerInSpanTable(context->pending, frame->entry, exception, 1, &cleanup);
            context->pending = 0;
        } else if (isNew) {
            res = FindHandlerInSpanTable((s32)pc, frame->entry, exception, 0, &cleanup);
        } else {
            res = FindInnermostRangeValue((u32)pc, (UnwindRange*)frame->entry);
        }
        if (res != 0) {
            if (cleanup != 0) {
                if (savedState == 0) {
                    saved = *frame;
                    savedPc = pc;
                    savedRes = res;
                    savedState = 1;
                    onlyCleanup = 1;
                }
            } else {
                onlyCleanup = 0;
                break;
            }
        }
        pc = (CodeAddress*)((s8*)FrameReturnAddress(frame, scratch) - 1);
    }
    /* Only cleanups found: land in the first of them */
    if (savedState != 0) {
        frame = &saved;
        res = savedRes;
        pc = savedPc;
        if (onlyCleanup != 0) {
            NoteCleanupOnlyHandler();
        }
    }
    if (res == 0) {
        RunTerminateHook();
    }
    context->handler = res;
    /* Unwind the register state from the throw's frame up to the handler's, copying each saved
     * register into the caller's register frame */
    if (pc == startPc) {
        frame = registerFrame;
    } else {
        CodeAddress* handlerPc = pc;
        pc = startPc;
        *frame = *registerFrame;
        while (pc != handlerPc) {
            UnwindFrame* previous = frame;
            frame = UnwindOneFrame(pc, frame, scratch);
            scratch = previous;
            for (i = 0; i < UNWIND_REGISTER_COUNT; i++) {
                if (i != frame->returnReg && frame->how[i] != REGISTER_UNSAVED) {
                    CopySavedRegister(i, frame, registerFrame);
                }
            }
            pc = (CodeAddress*)((s8*)FrameReturnAddress(frame, scratch) - 1);
        }
        if (frame->how[frame->returnReg] == REGISTER_SAVED_AS_ALIAS) {
            i = frame->saved.words[frame->returnReg];
            if (RegisterInWindow(i, frame)) {
                CopySavedRegister(i, frame, registerFrame);
            }
        }
    }
    *outFrame = frame;
    return (void*)res;
}

/* Rethrow: unwind from the caller to the handler of the exception being handled. */
void RethrowActiveException(void)
{
    EhContext* ctx = (*g_exceptionContextGetter)();
    UnwindFrame mine, copy;
    UnwindFrame* cur = &mine;
    UnwindFrame* cp = &copy;
    void* handler;
    s32 offset;

    if (ctx->active == NULL)
        RunTerminateHook();

    __builtin_unwind_init();
here:
    cur = FindFrameUnwindState(&&here, cur);
    if (cur == NULL)
        RunTerminateHook();
    cur->cfa = (s32)__builtin_dwarf_cfa();
    *cp = *cur;
    handler = FindHandlerAndRestoreRegisters(ctx, (char*)__builtin_return_address(0) - 1, cp, &cur);
    offset = cur->cfa - cp->cfa;
    __builtin_eh_return(ctx, offset, handler);
}

/* Throw: the same, after recording the index the thrower passes. */
void ThrowException(void* index)
{
    EhContext* ctx = (*g_exceptionContextGetter)();
    UnwindFrame mine, copy;
    UnwindFrame* cur = &mine;
    UnwindFrame* cp = &copy;
    void* handler;
    s32 offset;

    if (ctx->active == NULL)
        RunTerminateHook();
    ctx->pending = (s32)index;

    __builtin_unwind_init();
here:
    cur = FindFrameUnwindState(&&here, cur);
    if (cur == NULL)
        RunTerminateHook();
    cur->cfa = (s32)__builtin_dwarf_cfa();
    *cp = *cur;
    handler = FindHandlerAndRestoreRegisters(ctx, (char*)__builtin_return_address(0) - 1, cp, &cur);
    offset = cur->cfa - cp->cfa;
    __builtin_eh_return(ctx, offset, handler);
}
