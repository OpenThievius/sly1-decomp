// SPDX-License-Identifier: CC0-1.0
// The modes of ControlFile (src/sdk/iop_file_client.cpp) that the file client answers itself. The others
// go to the IOP's file service.
#ifndef FILE_CONTROL_H
#define FILE_CONTROL_H

enum FileControlMode {
    FILE_CONTROL_PENDING = 1,               // *out: 1 while a request that does not wait is pending, else 0
    FILE_CONTROL_LAST_RESULT_WORD = 2,      // *out: the last reply's result
    FILE_CONTROL_LAST_RESULT_DOUBLEWORD = 3 // out as a u64: the last reply's 64-bit result
};

#endif
