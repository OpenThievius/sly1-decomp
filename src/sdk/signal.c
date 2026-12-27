/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's signals. */
#include "common.h"
#include "library_state.h"
#include "functions/heap.h"
#include "functions/library_state.h"
#include "functions/signal.h"
#include "functions/signal_calls.h"

#define SIGNAL_COUNT 32

/* The values of a handler that are not functions. */
#define SIGNAL_HANDLER_DEFAULT 0
#define SIGNAL_HANDLER_IGNORE 1
#define SIGNAL_HANDLER_ERROR (-1)

#define ERROR_INVALID_ARGUMENT 0x16     /* EINVAL */

/* Allocates the handlers of a state, all the default. Returns 0, or -1 when out of memory. */
s32 MakeSignalTable(LibraryState* state)
{
    s32 i;

    if (!state->signalHandlers) {
        state->signalHandlers = (SignalHandler*)AllocateSignalTable(state, SIGNAL_COUNT * sizeof(SignalHandler));
        if (!state->signalHandlers) {
            return -1;
        }
        for (i = SIGNAL_COUNT - 1; i >= 0; i--) {
            state->signalHandlers[i] = (SignalHandler)SIGNAL_HANDLER_DEFAULT;
        }
    }
    return 0;
}

/* Raises a signal. The default is to send it to this process, which ends it; a handler function runs
 * once, and the next signal of the kind gets the default. Returns 0, or another number for an error. */
s32 RaiseSignalFor(LibraryState* state, s32 signal)
{
    s32 result = 0;
    SignalHandler handler;

    if ((u32)signal >= SIGNAL_COUNT) {
        state->error = ERROR_INVALID_ARGUMENT;
        return -1;
    }
    if (!state->signalHandlers) {
        if (MakeSignalTable(state) != 0) {
            return -1;
        }
    }
    switch ((s32)state->signalHandlers[signal]) {
    case SIGNAL_HANDLER_DEFAULT:
        return SendSignalFor(state, GetProcessIdFor(state), signal);
    case SIGNAL_HANDLER_IGNORE:
        break;
    case SIGNAL_HANDLER_ERROR:
        state->error = ERROR_INVALID_ARGUMENT;
        result = 1;
        break;
    default:
        handler = state->signalHandlers[signal];
        state->signalHandlers[signal] = (SignalHandler)SIGNAL_HANDLER_DEFAULT;
        handler(signal);
        break;
    }
    return result;
}

/* Raises a signal (raise). */
s32 RaiseSignal(s32 signal)
{
    return RaiseSignalFor(g_libraryState, signal);
}
