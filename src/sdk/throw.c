/* SPDX-License-Identifier: CC0-1.0 */
/* The C++ runtime's throw: the search for the handler of an exception up the stack and the jump to
 * it, with the registers as the handler's function left them; and the older kind of throw, which
 * jumps to the top of a chain of handlers. */
#include "common.h"
#include "exception_record.h"
#include "handler_span_table.h"
#include "unwind_state.h"

/* The registers an unwind restores, and their sizes by number: 16 bytes for the general registers, 4
 * from the first word register to the last, 8 above. */
#define UNWIND_REGISTER_COUNT 79
#define UNWIND_FIRST_WORD_REGISTER 0x1F
#define UNWIND_LAST_WORD_REGISTER 0x3F

/* A destructor's argument: destroy the object but do not free it. */
#define DESTROY_ONLY 2

/* What a handler frame runs when a throw passes it: a destructor and its object. */
typedef struct Cleanup {
    void* next;
    void (*destroy)(void* object, s32 flags);
    void* object;
} Cleanup;

/* A handler of the chain. */
typedef struct HandlerFrame {
    void* next;                     /* NULL at the bottom of the chain */
    void* cleanups;
    void* jumpBuffer[1];            /* for __builtin_longjmp; longer than this */
} HandlerFrame;

/* The bottom of a chain, which has no handler. */
typedef struct HandlerChainEnd {
    HandlerFrame* next;
    Cleanup* cleanups;
} HandlerChainEnd;

/* The state of a thread's exceptions. */
typedef struct EhContext {
    void* handler;                  /* the handler a throw found */
    void* chain;
    ExceptionRecordHeader* active;  /* the exception being thrown or handled */
    HandlerSpan* resumeSpan;        /* where a throw resumes the search, NULL for a new one */
} EhContext;

/* A context allocated for a thread, with its chain. */
typedef struct EhThreadContext {
    EhContext context;
    HandlerChainEnd lowerSegment;
} EhThreadContext;

typedef struct CodeAddress CodeAddress;

#include "functions/abort.h"
#include "functions/heap.h"
#include "functions/memory_copy.h"
#include "functions/memory_set.h"
#include "functions/string_compare.h"
#include "functions/unwind.h"
#include "functions/throw.h"

void ThrowToTopHandler(void) __attribute__((noreturn));

void (*g_terminateHandler)(void) = AbortOnTerminate;
/* Gives the running thread's context. */
EhContext* (*g_exceptionContextGetter)(void) = (EhContext* (*)(void))InstallExceptionContextGetter;

/* The terminate handler a program starts with. */
void AbortOnTerminate(void)
{
    AbortProgram();
}

/* Ends the program through its terminate handler. */
void RunTerminateHook(void)
{
    (*g_terminateHandler)();
}

/* The object an exception carries when its type's name is the one a handler takes, else NULL: the
 * match of types from before type information. */
void* MatchTypeNames(const char* handlerType, const char* thrownType, void* object)
{
    void* match = object;
    if (CompareStrings(handlerType, thrownType) != 0) {
        match = NULL;
    }
    return match;
}

/* Does nothing. */
void DoNothingInExceptionRuntime(void) {}

/* Makes the context of a thread. */
EhThreadContext* AllocateExceptionContext(void)
{
    EhThreadContext* thread = (EhThreadContext*)AllocateRuntimeMemory(sizeof(EhThreadContext));
    if (!thread) {
        RunTerminateHook();
    }
    FillMemory(thread, 0, sizeof(EhThreadContext));
    thread->context.chain = (HandlerFrame*)&thread->lowerSegment;
    return thread;
}

/* The running thread's context. */
EhContext* GetExceptionContext(void)
{
    return (*g_exceptionContextGetter)();
}

/* Where the running thread keeps its active exception. */
ExceptionRecordHeader** GetActiveExceptionSlot(void)
{
    return &(*g_exceptionContextGetter)()->active;
}

/* What g_exceptionContextGetter starts with: chooses the getter, the one for a program whose threads
 * share a context, and calls it. */
void InstallExceptionContextGetter(void)
{
    g_exceptionContextGetter = GetStaticExceptionContext;
    g_exceptionContextGetter();
}

static EhContext g_staticExceptionContext;
static s32 g_staticExceptionContextReady;
static HandlerChainEnd g_staticHandlerChain;

/* The one context all threads share. */
EhContext* GetStaticExceptionContext(void)
{
    if (g_staticExceptionContextReady == 0) {
        g_staticExceptionContextReady = 1;
        FillMemory(&g_staticExceptionContext, 0, sizeof(EhContext));
        g_staticExceptionContext.chain = (HandlerFrame*)&g_staticHandlerChain;
    }
    return &g_staticExceptionContext;
}

/* Where the running thread keeps the top of its handler chain. */
void** GetHandlerChainSlot(void)
{
    return &(*g_exceptionContextGetter)()->chain;
}

/* Runs and removes the cleanups of a handler. */
static inline void RunCleanupList(void** cleanups)
{
    while (cleanups[0]) {
        Cleanup* cleanup = cleanups[0];
        void (*destroy)(void*, s32) = cleanup->destroy;
        void* object = cleanup->object;
        cleanups[0] = cleanup->next;
        destroy(object, DESTROY_ONLY);
    }
}

/* Runs the top handler's cleanups and jumps to it. */
void ThrowToTopHandler(void)
{
    EhContext* context = (*g_exceptionContextGetter)();
    void** chain = &context->chain;
    HandlerFrame* top = *chain;
    void** cleanups = &top->cleanups;
    void* jumpBuffer;

    /* The cleanups run under a handler of their own: one that throws ends the program. */
    if (cleanups[0]) {
        double space[200];
        HandlerFrame* frame = (HandlerFrame*)space;
        frame->cleanups = NULL;
        frame->next = top;
        if (!__builtin_setjmp(frame->jumpBuffer)) {
            *chain = frame;
            RunCleanupList(cleanups);
            *chain = frame->next;
        } else {
            RunTerminateHook();
        }
    }

    if (!context->active || !((HandlerFrame*)*chain)->next) {
        RunTerminateHook();
    }

    jumpBuffer = ((HandlerFrame*)*chain)->jumpBuffer;
    *chain = ((HandlerFrame*)*chain)->next;
    __builtin_longjmp(jumpBuffer, 1);
}

/* Leaves the top handler, which has not taken the exception, and throws to the next. */
void PopHandlerAndThrow(void)
{
    EhContext* context = (*g_exceptionContextGetter)();
    void** chain = &context->chain;
    HandlerFrame* top = *chain;
    void** cleanups = &top->cleanups;

    /* As in ThrowToTopHandler. */
    if (cleanups[0]) {
        double space[200];
        HandlerFrame* frame = (HandlerFrame*)space;
        frame->cleanups = NULL;
        frame->next = top;
        if (!__builtin_setjmp(frame->jumpBuffer)) {
            *chain = frame;
            RunCleanupList(cleanups);
            *chain = frame->next;
        } else {
            RunTerminateHook();
        }
    }

    *chain = ((HandlerFrame*)*chain)->next;
    ThrowToTopHandler();
}

/* Whether a handler of a type takes the active exception. */
s32 ActiveExceptionMatches(void* type)
{
    ExceptionRecordHeader* exception = *GetActiveExceptionSlot();
    ExceptionMatchFn match = exception->match;
    if (!match) {
        return 0;
    }
    return match(exception, type, NULL) != 0;
}

/* The version of an exception record's layout. */
s16 GetExceptionRecordVersion(void* exception)
{
    return ((ExceptionRecordHeader*)exception)->version;
}

/* The language an exception was thrown in. */
s16 GetExceptionRecordLanguage(void* exception)
{
    return ((ExceptionRecordHeader*)exception)->language;
}

/* An entry of the older kind of handler table, which does not tell a handler from a cleanup. */
typedef struct HandlerRange {
    u32 start;                      /* HANDLER_SPAN_END in the entry after the last */
    u32 end;
    s32 handler;
} HandlerRange;

/* The handler of the innermost range that holds a code address, or 0. The ranges are in order of
 * their starts. */
s32 FindInnermostRangeHandler(u32 pc, HandlerRange* ranges)
{
    s32 best, i;
    if (ranges) {
        best = -1;
        for (i = 0; ranges[i].start != HANDLER_SPAN_END; i++) {
            if (pc >= ranges[i].start && pc < ranges[i].end) {
                if (best == -1 || (ranges[best].end >= ranges[i].end && ranges[best].start <= ranges[i].start)) {
                    best = i;
                }
            } else if (best >= 0 && pc < ranges[i].start) {
                break;
            }
        }
        if (best != -1) {
            return ranges[best].handler;
        }
    }
    return 0;
}

/* The handler, in a function's span table, for an exception thrown at a code address; 0 when there is
 * none. *cleanupOnly tells whether only cleanups were found. When resuming, `where` is the span whose
 * handler threw the exception on, and the search goes on after it. */
s32 FindHandlerInSpanTable(void* where, void* table, ExceptionRecordHeader* exception, s32 resuming, s32* cleanupOnly)
{
    s32 handler = 0;
    u32 pc = (u32)where;
    HandlerSpan* spans;
    s32 i;
    s32 taken;

    *cleanupOnly = 1;
    if (table) {
        i = 0;
        spans = ((HandlerSpanTable*)table)->spans;
        if (resuming != 0) {
            i = (HandlerSpan*)where - spans;
            pc = ((HandlerSpan*)where)->end - 1;
            if (spans[i].start != HANDLER_SPAN_END) {
                i++;
            }
        } else {
            pc--;
        }
        /* The innermost span gives the handler; those around it are still searched for one that
         * takes the exception, so that the caller knows whether anyone does. */
        while (spans[i].start != HANDLER_SPAN_END) {
            if (pc >= spans[i].start && pc < spans[i].end) {
                if (spans[i].type) {
                    if (exception->match) {
                        taken = exception->match(exception, spans[i].type, table);
                        if (taken != 0) {
                            if (handler == 0) {
                                handler = spans[i].handler;
                            }
                            *cleanupOnly = 0;
                            return handler;
                        }
                    }
                } else if (handler == 0) {
                    handler = spans[i].handler;
                }
            }
            i++;
        }
    }
    return handler;
}

/* Where a frame saved a register of its caller. */
u8* ResolveSavedRegisterSlot(u32 reg, UnwindState* frame, UnwindState* unused)
{
    while (frame->rule[reg] == UNWIND_IN_REGISTER) {
        reg = frame->value[reg];
    }
    if (frame->rule[reg] == UNWIND_IN_FRAME) {
        return frame->cfa + frame->value[reg];
    }
    AbortProgram();
}

/* Copies a register from where one frame saved it to where another did. */
void* CopySavedRegister(s32 reg, UnwindState* fromFrame, UnwindState* toFrame)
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

/* The frame of a code address, given the frame it called. NULL when the address has no frame table
 * entry. */
UnwindState* UnwindOneFrame(CodeAddress* pc, UnwindState* inner, UnwindState* buffer)
{
    UnwindState* frame = FindFrameUnwindState(pc, buffer);
    u16 cfaRegister;
    if (!frame) {
        return NULL;
    }
    /* The register the frame is found from is as the inner frame saved it, or, when it did not, the
     * stack pointer at the call. */
    cfaRegister = frame->cfaRegister;
    if (inner->rule[cfaRegister] != UNWIND_UNCHANGED) {
        s64 saved = *(s64*)ResolveSavedRegisterSlot(cfaRegister, inner, NULL);
        frame->cfa = (u8*)(s32)saved;
    } else {
        frame->cfa = inner->cfa;
    }
    frame->cfa += frame->cfaOffset;
    return frame;
}

/* Runs when nothing takes an exception and only cleanups will run: a place for a debugger to stop. */
void StopBeforeUncaughtException(void) {}

/* The address a frame returns to. */
static inline CodeAddress* FrameReturnAddress(UnwindState* frame, UnwindState* unused)
{
    s64 saved = *(s64*)ResolveSavedRegisterSlot(frame->returnRegister, frame, unused);
    return (CodeAddress*)(s32)saved;
}

/* Whether a register is one of a register window; this processor has none. */
static inline s32 IsWindowRegister(s32 reg, UnwindState* frame)
{
    return 0;
}

/* Finds the handler of the active exception, from a code address up the stack, and makes the registers
 * saved in registerFrame what they are in the handler's function. *frameSlot is the frame the address
 * called, and becomes the handler's. Ends the program when there is no handler. */
void* FindHandlerAndRestoreRegisters(EhContext* context, void* startAddress, UnwindState* registerFrame, UnwindState** frameSlot)
{
    CodeAddress* pc = (CodeAddress*)startAddress;
    UnwindState scratchState;
    UnwindState cleanupFrame;
    UnwindState* frame = *frameSlot;
    UnwindState* scratch = &scratchState;
    CodeAddress* startPc = pc;
    s32 handler = 0;
    s32 resuming = context->resumeSpan != NULL;
    ExceptionRecordHeader* exception = context->active;
    s32 isCleanup;
    s32 cleanupHandler;
    CodeAddress* cleanupPc;
    s32 onlyCleanups;
    s32 cleanupFound;
    s32 i;

    /* Look for a frame whose function has a handler that takes the exception, and keep the first with a
     * cleanup on the way. */
    onlyCleanups = 0;
    cleanupFound = 0;
    isCleanup = 0;
    for (;;) {
        UnwindState* inner = frame;
        s32 isSpanTable;
        frame = UnwindOneFrame(pc, frame, scratch);
        scratch = inner;
        if (!frame) {
            break;
        }
        if (!frame->handlerTable) {
            isSpanTable = 0;
        } else {
            isSpanTable = ((HandlerSpanTable*)frame->handlerTable)->marker == HANDLER_SPAN_TABLE_MARKER;
        }
        if (resuming) {
            resuming = 0;
            handler = FindHandlerInSpanTable(context->resumeSpan, frame->handlerTable, exception, 1, &isCleanup);
            context->resumeSpan = NULL;
        } else if (isSpanTable) {
            handler = FindHandlerInSpanTable(pc, frame->handlerTable, exception, 0, &isCleanup);
        } else {
            handler = FindInnermostRangeHandler((u32)pc, (HandlerRange*)frame->handlerTable);
        }
        if (handler != 0) {
            if (isCleanup != 0) {
                if (cleanupFound == 0) {
                    cleanupFrame = *frame;
                    cleanupPc = pc;
                    cleanupHandler = handler;
                    cleanupFound = 1;
                    onlyCleanups = 1;
                }
            } else {
                onlyCleanups = 0;
                break;
            }
        }
        pc = (CodeAddress*)((s8*)FrameReturnAddress(frame, scratch) - 1);
    }
    /* The first cleanup runs before the handler, and then throws the exception on. */
    if (cleanupFound != 0) {
        frame = &cleanupFrame;
        handler = cleanupHandler;
        pc = cleanupPc;
        if (onlyCleanups != 0) {
            StopBeforeUncaughtException();
        }
    }
    if (handler == 0) {
        RunTerminateHook();
    }
    context->handler = (void*)handler;
    if (pc == startPc) {
        frame = registerFrame;
    } else {
        /* Walk again, up to the handler's frame, and restore what each frame on the way saved. */
        CodeAddress* handlerPc = pc;
        pc = startPc;
        *frame = *registerFrame;
        while (pc != handlerPc) {
            UnwindState* inner = frame;
            frame = UnwindOneFrame(pc, frame, scratch);
            scratch = inner;
            for (i = 0; i < UNWIND_REGISTER_COUNT; i++) {
                if (i != frame->returnRegister && frame->rule[i] != UNWIND_UNCHANGED) {
                    CopySavedRegister(i, frame, registerFrame);
                }
            }
            pc = (CodeAddress*)((s8*)FrameReturnAddress(frame, scratch) - 1);
        }
        if (frame->rule[frame->returnRegister] == UNWIND_IN_REGISTER) {
            i = frame->value[frame->returnRegister];
            if (IsWindowRegister(i, frame)) {
                CopySavedRegister(i, frame, registerFrame);
            }
        }
    }
    *frameSlot = frame;
    return (void*)handler;
}

/* Throws the active exception: finds its handler above the caller and returns there, instead of to the
 * caller. What a throw expression calls. */
void ThrowActiveException(void)
{
    EhContext* context = (*g_exceptionContextGetter)();
    UnwindState ownState, registerState;
    UnwindState* frame = &ownState;
    UnwindState* registerFrame = &registerState;
    void* handler;
    s32 offset;

    if (!context->active) {
        RunTerminateHook();
    }

    /* This function's own frame, where all registers are saved. */
    __builtin_unwind_init();
here:
    frame = FindFrameUnwindState(&&here, frame);
    if (!frame) {
        RunTerminateHook();
    }
    frame->cfa = __builtin_dwarf_cfa();
    *registerFrame = *frame;
    handler = FindHandlerAndRestoreRegisters(context, (char*)__builtin_return_address(0) - 1, registerFrame, &frame);
    offset = frame->cfa - registerFrame->cfa;
    __builtin_eh_return(context, offset, handler);
}

/* Throws the active exception on from a handler or a cleanup: the search resumes after the handler's
 * span. */
void ResumeThrow(void* span)
{
    EhContext* context = (*g_exceptionContextGetter)();
    UnwindState ownState, registerState;
    UnwindState* frame = &ownState;
    UnwindState* registerFrame = &registerState;
    void* handler;
    s32 offset;

    if (!context->active) {
        RunTerminateHook();
    }
    context->resumeSpan = (HandlerSpan*)span;

    /* As in ThrowActiveException. */
    __builtin_unwind_init();
here:
    frame = FindFrameUnwindState(&&here, frame);
    if (!frame) {
        RunTerminateHook();
    }
    frame->cfa = __builtin_dwarf_cfa();
    *registerFrame = *frame;
    handler = FindHandlerAndRestoreRegisters(context, (char*)__builtin_return_address(0) - 1, registerFrame, &frame);
    offset = frame->cfa - registerFrame->cfa;
    __builtin_eh_return(context, offset, handler);
}
