// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's exception handling, the whole object 0x1FE8F0-0x1FF048: terminate and
// unexpected and their setters, the routines the compiler's throw, catch and exception
// specifications call (the current exception, its allocation, push and pop, the handler entry,
// the specification check), the throws of bad_cast and bad_typeid, uncaught_exception and
// exception::what; the compiler writes out (`#pragma implementation`) the inline members of
// include/exception.h, the vtables of exception and bad_exception and their type information.
// C++, built by the Linux cc1plus of 2.9-ee-991111 (config/cflags.tsv, docs/TOOLCHAIN.md); the
// functions the compiler makes keep retail's names (config/us/generated.tsv). Written for this
// project from retail's code.
#include "common.h"
#pragma implementation "exception.h"
#include "exception.h"
#include "typeinfo.h"

// The argument GetActiveExceptionRecord passes through to the slot lookup, which ignores it.
struct ExceptionLookupArg;

typedef void (*TerminateHandler)(void) __attribute__((noreturn));
typedef void (*UnexpectedHandler)(void) __attribute__((noreturn));

// The 0x30-byte record of a thrown exception (PushThrownException makes it and puts it on the
// slot's chain, GetActiveExceptionSlot): the function that tests whether a handler takes it
// (MatchPendingThrowType), the object a handler matched, the type it carries, the function that
// destroys the thrown object, whether a handler has caught it, the next record, how many
// handlers hold it, and the copy of the thrown value.
struct ThrownException {
    void* matchFn;          // 0x00: MatchPendingThrowType
    u16 kind;               // 0x04: THROWN_KIND_CXX
    u16 revision;           // 0x06: 1 [inference: the record layout's revision]
    void* object;           // 0x08: the object the handler matched (set by MatchPendingThrowType)
    const type_info* type;  // 0x0C: the thrown type
    void (*cleanup)(void*, s32); // 0x10: destroys the thrown object
    s32 caught;             // 0x14: 1 while a handler runs (BeginCatchHandler), 0 before and after
    ThrownException* next;  // 0x18: the next record in the chain
    u8 pad1C[4];
    s64 refs;               // 0x20: the handlers that hold the record
    void* value;            // 0x28: the thrown value
    u8 pad2C[4];
};

// ThrownException::kind and ThrowMatchHeader::kind of an exception this runtime threw
// [inference: a C++ exception, the only kind the game throws].
#define THROWN_KIND_CXX 4

// What MatchPendingThrowType is handed instead of a handler's type function to ask for the match
// already found.
#define MATCH_PREVIOUS ((void*)-1)

// The second argument the record's cleanup gets: destroy the thrown object without freeing it
// [inference: the destructor's in-charge flag].
#define CLEANUP_DESTROY_ONLY 2

// What GetActiveExceptionSlot returns: the record of the exception in flight.
struct ExceptionSlot {
    ThrownException* active;
};

typedef char check_ThrownException[sizeof(ThrownException) == 0x30 ? 1 : -1];

// What MatchPendingThrowType is handed with the handler: a record whose kind, at 0x04 as in
// ThrownException's, must be THROWN_KIND_CXX.
struct ThrowMatchHeader {
    u8 pad0[4];
    s16 kind;
};

// The function a handler gives, which returns the type it takes.
typedef const type_info* (*HandlerTypeFn)();

extern void (*g_terminateHandler)();
// The unexpected handler, at first DefaultUnexpectedHandler (defined at the end of the file, after
// its first use).
extern s32 g_unexpectedHandler;

extern "C" u8* GetActiveExceptionSlot();
extern "C" void* EnterRuntimeLock(u32 size);
extern "C" void LeaveRuntimeLock(void* p);
extern "C" void* MatchThrownType(const type_info* want, const type_info* have, void* object);
extern "C" bool IsPointerType(const type_info* type);
void InvokeTerminateHandler(void) __attribute__((noreturn));
void DefaultUnexpectedHandler(void) __attribute__((noreturn));
void InvokeUnexpectedHandler(void) __attribute__((noreturn));

// Calls the terminate hook g_terminateHandler and never returns.
void InvokeTerminateHandler(void)
{
    ((TerminateHandler)g_terminateHandler)();
}

// The first value of the unexpected handler g_unexpectedHandler: calls InvokeTerminateHandler.
void DefaultUnexpectedHandler(void)
{
    InvokeTerminateHandler();
}

// Stores a new terminate hook in g_terminateHandler and returns the old one.
TerminateHandler ReplaceTerminateHandler(TerminateHandler handler)
{
    TerminateHandler old = (TerminateHandler)g_terminateHandler;
    g_terminateHandler = (void (*)())handler;
    return old;
}

// Stores a new unexpected handler in g_unexpectedHandler and returns the old one.
s32 ReplaceUnexpectedHandler(s32 value)
{
    s32 previous = g_unexpectedHandler;
    g_unexpectedHandler = value;
    return previous;
}

// Calls the unexpected handler g_unexpectedHandler and never returns; CheckExceptionSpecification calls it.
void InvokeUnexpectedHandler(void)
{
    ((UnexpectedHandler)g_unexpectedHandler)();
}

// Returns the address of the object the handler matched in the active exception record.
void* GetThrownObjectAddress(void)
{
    return &(*(ThrownException**)GetActiveExceptionSlot())->object;
}

// Returns the active exception record from the exception context.
void* GetActiveExceptionRecord(ExceptionLookupArg* self)
{
    return *(void**)GetActiveExceptionSlot();
}

// Marks the active exception record as caught, counts the handler in its 64-bit count and returns
// it; the compiler calls it on entering a catch.
ThrownException* BeginCatchHandler(void)
{
    ThrownException* record = *(ThrownException**)GetActiveExceptionSlot();
    record->caught = 1;
    record->refs++;
    return record;
}

// Allocates a block under the runtime lock and calls InvokeTerminateHandler when that fails;
// PushThrownException allocates its record with it.
void* AllocateRuntimeBlockOrTerminate(u32 size)
{
    void* block = EnterRuntimeLock(size);
    if (block == 0)
        InvokeTerminateHandler();
    return block;
}

// Releases a block through LeaveRuntimeLock; PopThrownException frees its record and buffer with
// it.
void FreeRuntimeBlock(void* block)
{
    LeaveRuntimeLock(block);
}

// Exception record callback: with MATCH_PREVIOUS returns the type match already found; otherwise
// gets the handler's type from the given function, matches it with MatchThrownType against the
// record's type and value and remembers a hit.
void* MatchPendingThrowType(ThrownException* self, void* handlerTypeFn, ThrowMatchHeader* header)
{
    if (header != 0 && header->kind != THROWN_KIND_CXX) {
        return 0;
    }
    if (handlerTypeFn == MATCH_PREVIOUS) {
        return self->object;
    }
    void* match = MatchThrownType(((HandlerTypeFn)handlerTypeFn)(), self->type, self->value);
    if (match != 0) {
        self->object = match;
    }
    return match;
}

// Allocates an exception record holding the thrown object, its type and its destructor, sets
// MatchPendingThrowType as its callback and links it at the head of the active chain; the
// compiler's throw calls it.
void PushThrownException(void* object, const type_info* type, void* destructor)
{
    ThrownException* record = (ThrownException*)AllocateRuntimeBlockOrTerminate(sizeof(ThrownException));
    record->type = type;
    record->cleanup = (void (*)(void*, s32))destructor;
    record->object = object;
    record->value = object;
    record->refs = 0;
    record->caught = 0;
    record->matchFn = (void*)MatchPendingThrowType;
    record->kind = THROWN_KIND_CXX;
    record->revision = 1;
    ThrownException** chain = (ThrownException**)GetActiveExceptionSlot();
    record->next = *chain;
    *chain = record;
}

// Drops one reference of an exception record and, at the last, unlinks it, runs its destructor
// callback, frees its buffer and the record; terminates when it is not on the chain.
void PopThrownException(ThrownException* self)
{
    ThrownException** link = (ThrownException**)GetActiveExceptionSlot();
    if (--self->refs != 0) {
        return;
    }
    // The record on top of the chain that no handler has caught stays for a rethrow
    if (self == *link && self->caught == 0) {
        return;
    }
    // Unlink it from the chain, then destroy the object and free both blocks
    for (; *link != 0; link = &(*link)->next) {
        if (*link == self) {
            break;
        }
    }
    if (*link == 0) {
        InvokeTerminateHandler();
    }
    *link = self->next;
    if (self->cleanup != 0) {
        self->cleanup(self->object, CLEANUP_DESTROY_ONLY);
    }
    if (IsPointerType((const type_info*)self->type) == 0) {
        FreeRuntimeBlock(self->value);
    }
    FreeRuntimeBlock(self);
}

// Clears the caught flag of the active exception record; terminates when none is active; the
// compiler calls it on leaving a handler without catching.
void AbandonCatchHandler(void)
{
    ThrownException* record = ((ExceptionSlot*)GetActiveExceptionSlot())->active;
    if (record == 0)
        InvokeTerminateHandler();
    record->caught = 0;
}

// Checks the active exception against a list of allowed types: rethrows when one matches, otherwise
// runs the unexpected handler and rethrows what it throws if allowed, or throws bad_exception if
// that is allowed, else terminates.
void CheckExceptionSpecification(s32 count, void** allowed)
{
    ThrownException* info = *(ThrownException**)GetActiveExceptionSlot();
    s32 i;

    // A type the specification allows passes the exception on unchanged
    for (i = 0; i < count; i++) {
        if (MatchThrownType((const type_info*)allowed[i], info->type, info->object)) {
            throw;
        }
    }
    // Otherwise the unexpected handler runs; whatever it throws must be allowed too, or else
    // bad_exception, or the program terminates
    try {
        InvokeUnexpectedHandler();
    } catch (...) {
        if (info != (ThrownException*)__exception_info) {
            info = (ThrownException*)__exception_info;
            for (i = 0; i < count; i++) {
                if (MatchThrownType((const type_info*)allowed[i], info->type, info->object)) {
                    throw;
                }
            }
        }
        const type_info* type = &typeid(bad_exception);
        for (i = 0; i < count; i++) {
            if (MatchThrownType((const type_info*)allowed[i], type, info->object)) {
                throw bad_exception();
            }
        }
        InvokeTerminateHandler();
    }
}

// Throws the exception a failed cast to a reference raises.
void ThrowCastError()
{
    throw bad_cast();
}

// Throws the exception typeid of a null pointer raises.
void ThrowTypeidError()
{
    throw bad_typeid();
}

// Returns 1 when an exception record is active and no handler has caught it yet.
s32 HasUncaughtException(void)
{
    ThrownException* record = ((ExceptionSlot*)GetActiveExceptionSlot())->active;
    s32 uncaught = 0;
    if (record != 0) {
        uncaught = record->caught == 0;
    }
    return uncaught;
}

// The exception base class's description: the name of the object's own type information (typeid of
// *this).
const char* exception::what() const
{
    return typeid(*this).name();
}

s32 g_unexpectedHandler = (s32)DefaultUnexpectedHandler;
