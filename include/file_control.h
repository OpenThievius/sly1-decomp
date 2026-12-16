// SPDX-License-Identifier: CC0-1.0
// ControlFile's modes (src/sdk/iop_file_client.cpp) that the file client answers from its own
// state; any other mode goes to the file service with the handle and a block of control data.
#ifndef FILE_CONTROL_H
#define FILE_CONTROL_H

enum FileControlMode {
    FILE_CONTROL_PENDING = 1,               // *out: 1 while a request that does not wait is still pending, else 0
    FILE_CONTROL_LAST_RESULT_WORD = 2,      // *out: the last reply's result word
    FILE_CONTROL_LAST_RESULT_DOUBLEWORD = 3 // out as a u64: the last reply's result doubleword
};

#endif
