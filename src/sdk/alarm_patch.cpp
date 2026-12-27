// SPDX-License-Identifier: CC0-1.0
// The kernel library's patch of the kernel's alarms: ScheduleAlarm and its kind.
#include "common.h"
#include "syscall_patch_slot.h"
#include "kernel_calls.h"
#include "ee_registers.h"

// Where the patch and the code that runs an alarm's handler go in the kernel's memory, and the bytes
// copied there.
#define ALARM_PATCH_CODE_ADDRESS 0x80076000
#define ALARM_PATCH_CODE_SIZE 1856
#define ALARM_HANDLER_CALLER_ADDRESS 0x82000
#define ALARM_HANDLER_CALLER_SIZE 40

// Timer 3's mode register, which the kernel runs the alarms on, and its bit that enables the
// interrupt at the compare value.
#define TIMER3_MODE 0x10001810
#define TIMER_MODE_COMPARE_INTERRUPT 0x100

// The system calls the patch replaces. The last is past the end of the table of system calls, where
// the handler of timer 3's interrupt is.
#define SYSCALL_SCHEDULE_ALARM 0xFC
#define SYSCALL_CANCEL_ALARM 0xFD
#define SYSCALL_SCHEDULE_ALARM_FROM_INTERRUPT 0xFE
#define SYSCALL_CANCEL_ALARM_FROM_INTERRUPT 0xFF
#define SYSCALL_TIMER3_INTERRUPT 0x12C
#define SYSCALL_END_ALARM_HANDLER 0x8

// The patch, and this file's own stubs (src/asm/alarm_patch.s). The patch begins with the handler of
// SYSCALL_FIND_PATCHED_HANDLER, which gives those of the calls it replaces. The other code runs an
// alarm's handler outside the kernel: it sets a stack up, calls the handler and returns to the kernel
// with system call -8.
extern u32 g_alarmPatchCode[];
extern u32 g_alarmHandlerCallerCode[];
extern "C" void SetSystemCallHandlerForAlarmPatch(s32 number, u32 handler);
extern "C" void CopyIntoKernelForAlarmPatch(u32 dst, void* src, s32 size);
extern "C" u32 FindHandlerForAlarmPatch(s32 number);

// Copies size bytes of words; the handler of SYSCALL_COPY_KERNEL_WORDS. Returns 0.
s32 CopyWordsForAlarmPatch(s32* dst, const s32* src, u32 size)
{
    u32 wordCount = size >> 2;
    for (u32 i = 0; i < wordCount; i++) {
        *dst++ = *src++;
    }
    return 0;
}

SyscallPatchSlot g_alarmPatchCalls[] = {
    { SYSCALL_COPY_KERNEL_WORDS, (u32)CopyWordsForAlarmPatch },
    { SYSCALL_FIND_PATCHED_HANDLER, ALARM_PATCH_CODE_ADDRESS },
    { SYSCALL_SCHEDULE_ALARM, 0 },
    { SYSCALL_SCHEDULE_ALARM_FROM_INTERRUPT, 0 },
    { SYSCALL_CANCEL_ALARM, 0 },
    { SYSCALL_CANCEL_ALARM_FROM_INTERRUPT, 0 },
    { SYSCALL_TIMER3_INTERRUPT, 0 },
    { SYSCALL_END_ALARM_HANDLER, 0 },
};

// Installs the patch, unless an alarm is running.
void InstallAlarmPatch(void)
{
    if ((EE_REGISTER(TIMER3_MODE) & TIMER_MODE_COMPARE_INTERRUPT) != 0) {
        return;
    }
    SetSystemCallHandlerForAlarmPatch(g_alarmPatchCalls[0].number, g_alarmPatchCalls[0].handler);
    CopyIntoKernelForAlarmPatch(ALARM_PATCH_CODE_ADDRESS, g_alarmPatchCode, ALARM_PATCH_CODE_SIZE);
    CopyIntoKernelForAlarmPatch(ALARM_HANDLER_CALLER_ADDRESS, g_alarmHandlerCallerCode, ALARM_HANDLER_CALLER_SIZE);
    SyncCache(CACHE_WRITE_BACK_DATA);
    SyncCache(CACHE_INVALIDATE_INSTRUCTIONS);
    SetSystemCallHandlerForAlarmPatch(g_alarmPatchCalls[1].number, g_alarmPatchCalls[1].handler);
    for (u32 i = 2; i < ARRAY_COUNT(g_alarmPatchCalls); i++) {
        SetSystemCallHandlerForAlarmPatch(g_alarmPatchCalls[i].number, FindHandlerForAlarmPatch(g_alarmPatchCalls[i].number));
    }
}
