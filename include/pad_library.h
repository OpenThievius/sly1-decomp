/* SPDX-License-Identifier: CC0-1.0 */
/* The values the pad library (src/sdk/pad.c) reports about a port's slot, and the arguments its
 * callers (pad_input.cpp) pass it. */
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

/* What ReadPadModeTable tells of a controller (its kind argument). */
enum PadInfoKind {
    PAD_INFO_ID = 1,            /* the controller's id (its type byte's high nibble) */
    PAD_INFO_CURRENT_MODE_ID = 2, /* the id of its current mode (0 while only its type is known) */
    PAD_INFO_MODE_INDEX = 3,    /* the index of its current mode */
    PAD_INFO_MODE_ID = 4,       /* the id of the mode at an index (index -1: how many modes) */
};

/* The controller ids PAD_INFO_ID gives. */
enum PadControllerId {
    PAD_ID_DIGITAL = 4,         /* a digital pad */
    PAD_ID_ANALOG = 7,          /* an analog pad (DualShock) */
};

/* SendPadSetModeCommand's first word: the mode the pad connection code asks for. */
enum PadMainMode {
    PAD_MAIN_MODE_ANALOG = 1,   /* analog */
};

/* The actuator bytes a slot's DMA words carry (the map SendPadActuatorTableCommand sends). */
#define PAD_ACTUATOR_BYTES 6

/* What ReadPadActuatorTable tells of an actuator (its kind argument; the library returns byte
 * kind - 1 of the actuator's four-byte record). */
enum PadActuatorInfo {
    PAD_ACTUATOR_COUNT = 0,     /* with index -1: how many actuators */
    PAD_ACTUATOR_BYTE_0 = 1,
    PAD_ACTUATOR_BYTE_1 = 2,
    PAD_ACTUATOR_BYTE_2 = 3,
    PAD_ACTUATOR_BYTE_3 = 4,
};

#endif
