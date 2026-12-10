/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's signals, its own object in retail: the table of 32 handlers a state record
 * keeps at +0x1D4, made on first use, and the raising of a signal through it (0 the default,
 * which sends the signal to this process; 1 ignored; -1 an error; else the handler, reset to
 * the default before it is called). The linker stripped the object's other functions and left
 * two remnants of them. C, built by the Linux cc1 of 2.9-ee-991111 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"
#include "asm_func.h"

typedef void (*SignalHandler)(s32 sig);

/* The signals there are, and the handler table's special values (the C standard's SIG_DFL,
 * SIG_IGN and SIG_ERR). */
#define SIGNAL_COUNT 32
#define SIGNAL_HANDLER_DEFAULT 0
#define SIGNAL_HANDLER_IGNORE 1
#define SIGNAL_HANDLER_ERROR (-1)
/* The error code for a bad argument (errno's EINVAL). */
#define ERROR_INVALID_ARGUMENT 0x16

struct LibcState {
    s32 error;
    u8 pad4[0x1D0];
    s32* handlers;
};

extern struct LibcState* g_libraryState;

void* AllocateSignalTable(struct LibcState* state, s32 size);
s32 SendSignalFor(struct LibcState* state, s32 pid, s32 sig);
s32 GetProcessIdFor(struct LibcState* state);

/* Allocates the state record's table of 32 signal handlers on first use and fills it with 0 (the
 * default); returns 0, or -1 when the allocation fails. */
s32 MakeSignalTable(struct LibcState* state)
{
    s32 i;

    if (state->handlers == 0) {
        state->handlers = (s32*)AllocateSignalTable(state, SIGNAL_COUNT * sizeof(s32));
        if (state->handlers == 0)
            return -1;
        for (i = SIGNAL_COUNT - 1; i >= 0; i--)
            state->handlers[i] = SIGNAL_HANDLER_DEFAULT;
    }
    return 0;
}

LINKER_REMNANT(func_00201570);

/* Raises signal sig (0 to 31, else error 0x16 and -1) for a state record: the default handler (0)
 * sends it to this process, 1 ignores it, -1 is an error (0x16, returns 1), anything else is a
 * handler function, reset to the default before it is called with the signal number. */
s32 RaiseSignalFor(struct LibcState* state, s32 sig)
{
    s32 result = 0;
    SignalHandler handler;

    if ((u32)sig >= SIGNAL_COUNT) {
        state->error = ERROR_INVALID_ARGUMENT;
        return -1;
    }
    if (state->handlers == 0) {
        if (MakeSignalTable(state) != 0)
            return -1;
    }
    switch (state->handlers[sig]) {
    /* The default action: send the signal to this process */
    case SIGNAL_HANDLER_DEFAULT:
        return SendSignalFor(state, GetProcessIdFor(state), sig);
    /* Ignored */
    case SIGNAL_HANDLER_IGNORE:
        break;
    /* An error handler */
    case SIGNAL_HANDLER_ERROR:
        state->error = ERROR_INVALID_ARGUMENT;
        result = 1;
        break;
    /* A handler function, called once */
    default:
        handler = (SignalHandler)state->handlers[sig];
        state->handlers[sig] = SIGNAL_HANDLER_DEFAULT;
        handler(sig);
        break;
    }
    return result;
}

/* Raises a signal for the library's own state record (g_libraryState); abort calls it with 6. */
s32 RaiseSignal(s32 sig)
{
    return RaiseSignalFor(g_libraryState, sig);
}

LINKER_REMNANT(func_00201690);
