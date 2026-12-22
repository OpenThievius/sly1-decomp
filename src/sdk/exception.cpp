// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's exceptions: what throw expressions, catch clauses and exception specifications
// call, and the handlers for exceptions nothing takes. The search for a handler is in throw.c.
#include "common.h"
#include "functions/throw.h"
#pragma implementation "exception.h"
#include "exception.h"
#include "typeinfo.h"
#include "exception_record.h"
#include "handler_span_table.h"

typedef void (*TerminateHandler)(void) __attribute__((noreturn));
typedef void (*UnexpectedHandler)(void) __attribute__((noreturn));

// A thrown exception. The exceptions being thrown or handled form a chain, the last one first.
struct ThrownException {
    ExceptionRecordHeader header;
    void* object;                       // the exception as its handler sees it: the thrown object, or a base in it
    const type_info* type;              // the thrown type
    void (*destroy)(void* object, s32 flags); // its destructor, NULL for none
    s32 caught;                         // 1 while its handler runs
    ThrownException* next;
    s64 handlers;                       // how many handlers are handling it
    void* value;                        // the thrown object; for a thrown pointer, the pointer itself
};

typedef char check_ThrownException[sizeof(ThrownException) == 0x30 ? 1 : -1];

#define THROWN_EXCEPTION_VERSION 1

// Given to a record's match instead of a handler's type, asks for the object of the last match.
#define MATCH_PREVIOUS ((void*)-1)

// A destructor's argument: destroy the object but do not free it.
#define DESTROY_ONLY 2

// The head of the chain.
static inline ThrownException*& ActiveException() { return *(ThrownException**)GetActiveExceptionSlot(); }

// What a handler gives for the type it takes (HandlerSpan::type).
typedef const type_info* (*HandlerTypeFn)();

extern TerminateHandler g_terminateHandler;
extern UnexpectedHandler g_unexpectedHandler;

#include "functions/heap.h"
#include "functions/type_info_kinds.h"
void InvokeTerminateHandler(void) __attribute__((noreturn));
void DefaultUnexpectedHandler(void) __attribute__((noreturn));
void InvokeUnexpectedHandler(void) __attribute__((noreturn));

// Ends the program through its terminate handler.
void InvokeTerminateHandler(void)
{
    g_terminateHandler();
}

// The unexpected handler a program starts with.
void DefaultUnexpectedHandler(void)
{
    InvokeTerminateHandler();
}

// Sets the terminate handler (set_terminate). Returns the last one.
TerminateHandler ReplaceTerminateHandler(TerminateHandler handler)
{
    TerminateHandler previous = g_terminateHandler;
    g_terminateHandler = handler;
    return previous;
}

// Sets the handler of exceptions a function's specification does not allow (set_unexpected). Returns
// the last one.
UnexpectedHandler ReplaceUnexpectedHandler(UnexpectedHandler handler)
{
    UnexpectedHandler previous = g_unexpectedHandler;
    g_unexpectedHandler = handler;
    return previous;
}

// Calls the unexpected handler, which ends the program or throws.
void InvokeUnexpectedHandler(void)
{
    g_unexpectedHandler();
}

// Where the active exception's record keeps its object.
void* GetThrownObjectAddress(void)
{
    return &ActiveException()->object;
}

// The active exception's record.
void* GetActiveExceptionRecord(void)
{
    return ActiveException();
}

// Runs on entry to a catch clause.
ThrownException* BeginCatchHandler(void)
{
    ThrownException* exception = ActiveException();
    exception->caught = 1;
    exception->handlers++;
    return exception;
}

// Allocates memory for an exception.
void* AllocateRuntimeBlockOrTerminate(u32 size)
{
    void* block = AllocateRuntimeMemory(size);
    if (!block) {
        InvokeTerminateHandler();
    }
    return block;
}

// Frees memory of an exception.
void FreeRuntimeBlock(void* block)
{
    FreeRuntimeMemory(block);
}

// The match of a C++ exception's record (ExceptionMatchFn): the object the handler gets, or NULL when it
// does not take the exception.
void* MatchPendingThrowType(ThrownException* self, void* handlerTypeFn, HandlerSpanTable* table)
{
    if (table && table->language != EXCEPTION_LANGUAGE_CXX) {
        return NULL;
    }
    if (handlerTypeFn == MATCH_PREVIOUS) {
        return self->object;
    }
    void* match = MatchThrownType(((HandlerTypeFn)handlerTypeFn)(), self->type, self->value);
    if (match) {
        self->object = match;
    }
    return match;
}

// Makes an object the active exception. A throw expression calls it, and then ThrowActiveException.
void PushThrownException(void* object, const type_info* type, void* destructor)
{
    ThrownException* exception = (ThrownException*)AllocateRuntimeBlockOrTerminate(sizeof(ThrownException));
    exception->type = type;
    exception->destroy = (void (*)(void*, s32))destructor;
    exception->object = object;
    exception->value = object;
    exception->handlers = 0;
    exception->caught = 0;
    exception->header.match = (ExceptionMatchFn)MatchPendingThrowType;
    exception->header.language = EXCEPTION_LANGUAGE_CXX;
    exception->header.version = THROWN_EXCEPTION_VERSION;
    ThrownException** chain = &ActiveException();
    exception->next = *chain;
    *chain = exception;
}

// Runs on leaving a catch clause: the last handler to leave destroys the exception, unless it is being
// thrown on.
void PopThrownException(ThrownException* self)
{
    ThrownException** link = &ActiveException();
    if (--self->handlers != 0) {
        return;
    }
    if (self == *link && self->caught == 0) {
        return;
    }
    for (; *link; link = &(*link)->next) {
        if (*link == self) {
            break;
        }
    }
    if (!*link) {
        InvokeTerminateHandler();
    }
    *link = self->next;
    if (self->destroy) {
        self->destroy(self->object, DESTROY_ONLY);
    }
    if (!IsPointerType(self->type)) {
        FreeRuntimeBlock(self->value);
    }
    FreeRuntimeBlock(self);
}

// Runs when a catch clause throws its exception on.
void AbandonCatchHandler(void)
{
    ThrownException* exception = ActiveException();
    if (!exception) {
        InvokeTerminateHandler();
    }
    exception->caught = 0;
}

// Runs when an exception leaves a function that lists the types it may throw. One of them goes on; for
// another the unexpected handler runs, and may throw one of them in its place. Failing that,
// bad_exception is thrown when it is listed, or the program ends.
void CheckExceptionSpecification(s32 count, void** allowed)
{
    ThrownException* exception = ActiveException();

    for (s32 i = 0; i < count; i++) {
        if (MatchThrownType((const type_info*)allowed[i], exception->type, exception->object)) {
            throw;
        }
    }
    try {
        InvokeUnexpectedHandler();
    } catch (...) {
        if (exception != (ThrownException*)__exception_info) {
            exception = (ThrownException*)__exception_info;
            for (s32 i = 0; i < count; i++) {
                if (MatchThrownType((const type_info*)allowed[i], exception->type, exception->object)) {
                    throw;
                }
            }
        }
        const type_info* type = &typeid(bad_exception);
        for (s32 i = 0; i < count; i++) {
            if (MatchThrownType((const type_info*)allowed[i], type, exception->object)) {
                throw bad_exception();
            }
        }
        InvokeTerminateHandler();
    }
}

// Runs when a dynamic_cast to a reference fails.
void ThrowCastError()
{
    throw bad_cast();
}

// Runs for the typeid of a null pointer.
void ThrowTypeidError()
{
    throw bad_typeid();
}

// Whether an exception is being thrown that no handler has caught yet (uncaught_exception).
s32 HasUncaughtException(void)
{
    ThrownException* exception = ActiveException();
    s32 uncaught = 0;
    if (exception) {
        uncaught = exception->caught == 0;
    }
    return uncaught;
}

// The name of the exception's type.
const char* exception::what() const
{
    return typeid(*this).name();
}

UnexpectedHandler g_unexpectedHandler = DefaultUnexpectedHandler;
