/* SPDX-License-Identifier: CC0-1.0 */
/* The values the pad library (src/sdk/pad.c) reports about a port's slot, and the arguments its
 * callers (pad_input.cpp) pass it. */
#ifndef PAD_LIBRARY_H
#define PAD_LIBRARY_H

/* A slot's state (GetPadSlotState). */
enum PadSlotState {
    PAD_SLOT_STATE_DISCONNECTED = 0, /* no controller */
    PAD_SLOT_STATE_IDENTIFYING = 2,  /* the controller is being identified */
    PAD_SLOT_STATE_BUSY = 5,         /* a request is running */
    PAD_SLOT_STATE_STABLE = 6,       /* connected and idle */
    PAD_SLOT_STATE_ERROR = 7,
    PAD_SLOT_STATE_CLOSED = 0x63,    /* the slot is not open */
};

/* The state of a slot's last request (GetPadRequestState). */
enum PadRequestState {
    PAD_REQUEST_COMPLETE = 0,   /* the last request is done */
    PAD_REQUEST_FAILED = 1,     /* it failed */
    PAD_REQUEST_BUSY = 2,       /* it is still in flight */
};

/* What GetPadModeInfo tells of a controller (its kind argument). */
enum PadModeInfo {
    PAD_MODE_INFO_TYPE = 1,             /* the controller's id (its type byte's high nibble) */
    PAD_MODE_INFO_CURRENT_ID = 2,       /* the id of its current mode (0 while only its type is known) */
    PAD_MODE_INFO_CURRENT_INDEX = 3,    /* the index of its current mode */
    PAD_MODE_INFO_ID_AT_INDEX = 4,      /* the id of the mode at an index (index -1: how many modes) */
};

/* The controller ids PAD_MODE_INFO_TYPE gives. */
enum PadControllerId {
    PAD_ID_DIGITAL = 4,         /* a digital pad */
    PAD_ID_ANALOG = 7,          /* an analog pad (DualShock) */
};

/* The modes RequestPadMode asks for. */
enum PadMainMode {
    PAD_MAIN_MODE_ANALOG = 1,
};

/* The bytes that drive the actuators, and of the map that assigns them (RequestPadActuatorMap). */
#define PAD_ACTUATOR_BYTES 6

/* What GetPadActuatorInfo tells of an actuator (its kind argument). */
enum PadActuatorInfo {
    PAD_ACTUATOR_COUNT = 0,     /* with index -1: how many actuators */
    PAD_ACTUATOR_FUNCTION = 1,
    PAD_ACTUATOR_SUBFUNCTION = 2,
    PAD_ACTUATOR_DATA_SIZE = 3,
    PAD_ACTUATOR_CURRENT = 4,
};

/* GetPadActuatorInfo's answers for a DualShock's two motors: the function of both, then the subfunction of each. */
#define PAD_ACTUATOR_FUNCTION_VIBRATE 1
#define PAD_ACTUATOR_LARGE_MOTOR 1      /* driven at the speed its byte gives */
#define PAD_ACTUATOR_SMALL_MOTOR 2      /* only on or off */

#endif
