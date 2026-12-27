/* SPDX-License-Identifier: CC0-1.0 */
/* The system calls of the C library's signals. */
#include "common.h"
#include "library_state.h"
#include "functions/command_channel.h"
#include "functions/signal_calls.h"

s32 g_systemCallError;

/* Sends a signal to a process, and keeps the error in the library's state. */
s32 SendSignalFor(LibraryState* state, s32 processId, s32 signal)
{
    s32 result;

    g_systemCallError = 0;
    result = SignalProcess(processId, signal);
    if (result == -1 && g_systemCallError != 0) {
        state->error = g_systemCallError;
    }
    return result;
}

/* This process's id. */
s32 GetProcessIdFor(LibraryState* state)
{
    return GetProcessId();
}
