/* SPDX-License-Identifier: CC0-1.0 */
/* The values the pad library (src/sdk/pad.c) reports about a port's slot. */
#ifndef PAD_LIBRARY_H
#define PAD_LIBRARY_H

/* A slot's state (GetPadSlotState), named as the library's table of state names spells them. */
enum PadSlotState {
    PAD_SLOT_STATE_DISCONNECT = 0,  /* no controller */
    PAD_SLOT_STATE_FINDCTP1 = 2,    /* the controller is being identified */
    PAD_SLOT_STATE_EXECCMD = 5,     /* a request is running */
    PAD_SLOT_STATE_STABLE = 6,      /* connected and idle */
    PAD_SLOT_STATE_ERROR = 7,
    PAD_SLOT_STATE_CLOSED = 0x63,   /* the slot is not open */
};

/* The state of a slot's last request (ReadPadCommandResult), named as the library's table of result
 * names spells them. */
enum PadRequestState {
    PAD_REQUEST_COMPLETE = 0,   /* the last request is done */
    PAD_REQUEST_FAILED = 1,     /* it failed */
    PAD_REQUEST_BUSY = 2,       /* it is still in flight */
};

#endif
