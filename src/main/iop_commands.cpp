// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "remote_call_client.h"
#include "asm_func.h"
#include "anim_curve.h"
#include "world.h"
#include "entry_pool.h"
#include "buffered_stream.h"
#include "script_value.h"
#include "functions/remote_call.h"
#include "functions/text_format.h"

// The IOP command and sound channel file, 0x11CBB8-0x11E560: its .rodata (the strings, among
// them those of functions the linker stripped) runs from 0x249428 to 0x249868, its .data from
// 0x25C340 to 0x260E60. Its assert strings name it "989snd.c".

extern const char g_rpcBindErrorFormat[40] = "error: sceSifBindRpc in %s, at line %d\n";
extern const char g_sndSourceName[16] = "989snd.c";
extern const char g_rpcNotBusyMessage[136] = "989snd.c: Sif says RPC isn't busy, but we still don't have returns from the IOP!\n\000\000\000\000\000\000\000snd_BankLoad: Load already in progress!\n";
extern const char g_rpcCollisionMessage[136] = "989snd.c: RPC collision!\n\000\000\000\000\000\000\000989snd.c: RPC call has failed inside snd_BankLoad\n\000\000\000\000\000\000snd_BankLoad_CB: Load already in progress!\n";
extern const char g_bankLoadInProgressMessage[48] = "snd_BankLoadByLoc: Load already in progress!\n";
extern const char g_bankLoadCdBusyMessage[32] = "snd_BankLoadByLoc: CD BUSY!\n";
extern const char g_bankLoadFailureMessages[536] = "989snd.c: RPC call has failed inside snd_BankLoadByLoc\n\000snd_BankLoadFromEE: Load already in progress!\n\000\000snd_BankLoadFromEE: CD BUSY!\n\000\000\000989snd.c: RPC call has failed inside snd_BankLoadFromEE\n\000\000\000\000\000\000\000\000snd_BankLoadFromEE_CB: Load already in progress!\n\000\000\000\000\000\000\000snd_BankLoadFromEE_CB: CD BUSY!\n\000\000\000\000\000\000\000\000snd_BankLoadFromIOP: Load already in progress!\n\000snd_BankLoadFromIOP: CD BUSY!\n\000\000989snd.c: RPC call has failed inside snd_BankLoadFromIOP\n\000\000\000\000\000\000\000snd_BankLoadFromIOP_CB: Load already in progress!\n\000\000\000\000\000\000snd_BankLoadFromIOP_CB: CD BUSY!\n";
extern const char g_iopBufferFullMessage[96] = "snd_SendIOPCommandNoWait: BUFFER %d FULL(%d)! Sound stalled waiting for IOP comands to finish!\n";
extern const char g_iopContinueMessage[56] = "snd_SendIOPCommandNoWait: continueing (%d).\n";

// g_iopCommandBuffers and g_iopReplyTables are arrays of buffer pointers, one per IOP command buffer.
extern s32 g_iopCommandBuffer0[1024];
extern s32 g_iopCommandBuffer1[1024];
extern s32 g_iopCallbackTable0[1024];
extern s32 g_iopCallbackTable1[1024];
extern s32 g_iopReplyTable0[272];
extern s32 g_iopReplyTable1[272];

struct LoadBusyFlag { s32 busy; s32 pad; };
typedef void (*IopCallbackFn)(s32 reply, s64 arg);
// A callback and its argument, as the callback tables and the bank load keep them.
struct IopCallback { IopCallbackFn fn; s32 pad; u64 arg; };
struct ReplyCallback { s32 fn; s32 pad; };
struct IopCommandReply { s32 head; s32 result; s32 pad[14]; };
struct IopRpcResult { s32 result; s32 pad[15]; };
// The packet the IOP shares with the EE: a busy word the IOP clears and a result.
struct IopSharedPacket { s32 busy; u8 pad[0xC]; s32 result; u8 pad2[0x2C]; };

s32* g_iopReplyBuffer = 0;
s32 g_iopReplyWordCount = 0;
s32 g_soundBankLoadError = 0;
s32 g_iopDiscAccess = 0;
s32 g_discReadDoneCallback = 0;
s32 g_discReadPending = 0;
s32 g_discReadDone = 0;
s32 g_iopReplyCallbackPending = 0;
s32* g_iopCommandBuffers[2] = { g_iopCommandBuffer0, g_iopCommandBuffer1 };
s32 g_iopCommandSpace[2] = { 0xFFC, 0xFFC };
s32* g_iopCallbackTables[2] = { g_iopCallbackTable0, g_iopCallbackTable1 };
s32* g_iopReplyTables[2] = { g_iopReplyTable0, g_iopReplyTable1 };
s32 g_iopBufferIndex = 0;
s32 g_iopFlushDeferred = 0;
LoadBusyFlag g_soundBankLoadBusy = { 0, 0 };
IopCallback g_soundBankLoadCallback = { 0, 0, 0 };
ReplyCallback g_iopReplyCallback = { 0, 0 };
u64 g_iopReplyCallbackArg[3] = { 0, 0, 0 };
IopCommandReply g_iopCommandReply = { 0 };
u8 g_iopCommandArgs[320] = { 0 };
s32 g_iopCommandBuffer0[1024] = { 0 };
s32 g_iopCommandBuffer1[1024] = { 0 };
s32 g_iopCallbackTable0[1024] = { 0 };
s32 g_iopCallbackTable1[1024] = { 0 };
s32 g_iopReplyTable0[272] = { 0 };
s32 g_iopReplyTable1[272] = { 0 };
volatile IopSharedPacket g_iopSharedPacket = { 0 };
IopRpcResult g_iopChannel2Result = { 0 };
s32 g_iopChannel2Args[8] = { 0 };

// The RPC clients of the IOP: InitIopCommandChannels binds the two (BindRemoteService) and waits for
// the client's server word, which the bind fills in once the IOP's server answers; IsRemoteCallPending
// tells whether a call is still in progress and CallRemoteService makes one.
extern RemoteCallClient g_iopCommandRpc;
extern RemoteCallClient g_iopBankLoadRpc;

s32 SendIopCommandAndWait(s32 id, s32 size, void* data);

#define REQUIRE_RPC_BIND(cond, line) \
    if (!(cond)) { \
        PrintFormatted(g_rpcBindErrorFormat, g_sndSourceName, line); \
        for (;;) { \
        } \
    }

// Sets up the channels to the IOP: the two command buffers with their reply and callback tables,
// the remote services for commands (0x123456) and sound bank loads (0x123457), each bound by
// retrying until the server answers, and the shared packet, whose address is then sent to the IOP
// with command 0.
void InitIopCommandChannels(void)
{
    s32 n;

    g_iopCommandBuffers[0] = (s32*)g_iopCommandBuffer0;
    g_iopCommandBuffers[1] = (s32*)g_iopCommandBuffer1;
    g_iopReplyTables[0] = g_iopReplyTable0;
    g_iopReplyTables[1] = g_iopReplyTable1;
    g_iopCallbackTables[0] = g_iopCallbackTable0;
    g_iopCallbackTables[1] = g_iopCallbackTable1;
    InitRemoteCalls(0);
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopCommandRpc, 0x123456, 0) >= 0, 0x6E);
        for (n = 10000; --n != -1;) {
        }
    } while (g_iopCommandRpc.server == 0);
    g_soundBankLoadBusy.busy = 0;
    g_soundBankLoadCallback.fn = 0;
    g_soundBankLoadCallback.arg = 0;
    g_iopChannel2Result.result = 0;
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopBankLoadRpc, 0x123457, 0) >= 0, 0x83);
        for (n = 10000; --n != -1;) {
        }
    } while (g_iopBankLoadRpc.server == 0);
    g_iopSharedPacket.busy = 0;
    g_iopCommandBuffer0[0] = 0;
    g_iopCommandBuffer1[0] = 0;
    g_iopCommandSpace[0] = 0xFFC;
    g_iopCommandSpace[1] = 0xFFC;
    g_iopSharedPacket.result = 0;
    n = (s32)&g_iopSharedPacket;
    SendIopCommandAndWait(0, 4, &n);
}

typedef void (*IopNotifyFn)(s32 a0);
s32 IsIopReplyReady(void);
void FlushIopCommandBuffer(void);
s32 SyncDiscRead(s32 flag);
extern "C" void SyncDataCache(s32 a0);

// Services the IOP traffic and gives 1 while anything is still outstanding: runs the callbacks of
// the replies that have arrived (the single reply's or each of the last buffer's), finishes a sound
// bank load when its result is in, flushes the command buffer that is waiting, and finishes a disc
// read that has completed with its callback.
s32 PollIopCommands(void)
{
    s32 i;
    s32 idx;
    s32 k;
    IopCallbackFn f;
    if (g_iopReplyBuffer != 0 && IsIopReplyReady() != 0) {
        if (g_iopReplyCallbackPending != 0) {
            if (g_iopReplyCallback.fn != 0)
                ((IopCallbackFn)g_iopReplyCallback.fn)(g_iopCommandReply.result, g_iopReplyCallbackArg[0]);
            g_iopReplyCallback.fn = 0;
            g_iopReplyCallbackPending = 0;
        } else {
            idx = g_iopBufferIndex != 1;
            i = 0;
            if (g_iopCommandBuffers[idx][0] > 0) {
                do {
                    IopCallback* e = (IopCallback*)(i * 16 + (s32)g_iopCallbackTables[idx]);
                    if (e->fn != 0)
                        ((IopCallbackFn)e->fn)(g_iopReplyTables[idx][i + 1], e->arg);
                    i++;
                } while (i < g_iopCommandBuffers[idx][0]);
            }
        }
    }
    if (g_soundBankLoadBusy.busy != 0) {
        SyncDataCache(0);
        k = g_iopChannel2Result.result;
        if ((u32)k != 0xFFFFFFFFu) {
            if (g_soundBankLoadCallback.fn != 0) {
                u64 a = g_soundBankLoadCallback.arg;
                IopCallbackFn g = (IopCallbackFn)g_soundBankLoadCallback.fn;
                g_soundBankLoadCallback.fn = 0;
                g_soundBankLoadCallback.arg = 0;
                g(k, a);
            }
            g_iopChannel2Result.result = 0;
            g_soundBankLoadBusy.busy = 0;
        }
    }
    if (g_iopReplyBuffer == 0) {
        s32* p = g_iopCommandBuffers[g_iopBufferIndex];
        if (p[0] != 0 && g_iopFlushDeferred == 0)
            FlushIopCommandBuffer();
    }
    if (g_discReadPending != 0) {
        SyncDiscRead(1);
        if (g_discReadDone != 0) {
            g_discReadPending = 0;
            f = (IopCallbackFn)g_discReadDoneCallback;
            g_discReadDone = 0;
            if (f != 0)
                ((IopNotifyFn)f)(1);
        }
    }
    if (g_iopReplyBuffer != 0 || g_soundBankLoadBusy.busy != 0)
        return 1;
    return 0;
}

LINKER_REMNANT(func_0011D060);

extern "C" void SyncDataCache(s32 a);

// True when no reply buffer is armed or the IOP has filled the armed one (both marker words changed
// from 0xFFFFFFFF); the buffer is then disarmed. Prints a message while the RPC is idle but the
// reply has not arrived.
s32 IsIopReplyReady(void)
{
    u32* table;

    SyncDataCache(0);
    if (g_iopReplyBuffer == 0) {
        return 1;
    }
    if (IsRemoteCallPending(&g_iopCommandRpc) != 0) {
        return 0;
    }
    table = (u32*)g_iopReplyBuffer;
    if (table[0] == 0xFFFFFFFF) {
        if (table[g_iopReplyWordCount + 1] == table[0]) {
            g_iopReplyBuffer = 0;
            return 1;
        }
    }
    PrintFormatted(g_rpcNotBusyMessage);
    return 0;
}

// Arms a reply buffer for the IOP: remembers it and its word count and zeroes its first word and
// the word after the count, which IsIopReplyReady waits to see filled.
void ArmIopReplyBuffer(s32* ptr, s32 count)
{
    g_iopReplyWordCount = count;
    g_iopReplyBuffer = ptr;
    ptr[count + 1] = 0;
    ptr[0] = 0;
}

LINKER_REMNANT(func_0011D138);

s32 PollIopCommands(void);

// Loads a sound bank into the IOP from the disc location (two words) and waits for it to finish:
// gives the bank's handle, or 0 when another load or a disc read is under way or the call fails
// (error 0x106 is then recorded).
s32 LoadSoundBankAtLocation(s32 a0, s32 a1)
{
    s32 v;
    s32 w;
    s32 v1;
    u32 m;

    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy.busy != 0) {
        PrintFormatted(g_bankLoadInProgressMessage);
        return 0;
    }
    v = SyncDiscRead(1);
    if (v == 1) {
        PrintFormatted(g_bankLoadCdBusyMessage);
        return 0;
    }
    s32* p = &g_iopChannel2Result.result;
    m = 0xFFFFFFFFu;
    *p = (s32)m;
    g_iopChannel2Args[1] = a1;
    g_iopChannel2Args[0] = a0;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        PrintFormatted(g_rpcCollisionMessage);
        PollIopCommands();
        SyncDataCache(0);
    }
    w = CallRemoteService(&g_iopBankLoadRpc, 3, 1, g_iopChannel2Args, 8, &g_iopChannel2Result.result, 4, 0, 0);
    v1 = g_iopChannel2Result.result;
    if (w < 0) {
        PrintFormatted(g_bankLoadFailureMessages);
        g_soundBankLoadError = 0x106;
        return 0;
    }
    if ((u32)v1 == 0xFFFFFFFFu) {
        do {
            SyncDataCache(0);
        } while ((u32)g_iopChannel2Result.result == 0xFFFFFFFFu);
    }
    return g_iopChannel2Result.result;
}

// Two argument words.
struct WordPairArgs { s32 a; s32 b; };
extern "C" void SyncDataCache(s32 a);

// Starts loading a sound bank into the IOP from the disc location (two words) without waiting:
// records the callback and its argument for PollIopCommands to call with the result, and gives up
// with a message when a load or a disc read is already going on.
void StartSoundBankLoad(s32 a0, s32 a1, IopCallbackFn a2, s64 a3)
{
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy.busy != 0) {
        PrintFormatted(g_bankLoadInProgressMessage);
        return;
    }
    if (SyncDiscRead(1) == 1) {
        PrintFormatted(g_bankLoadCdBusyMessage);
        return;
    }
    (*(u32*)&g_iopChannel2Result.result) = 0xFFFFFFFF;
    (*(WordPairArgs*)&g_iopChannel2Args).a = a0;
    (*(WordPairArgs*)&g_iopChannel2Args).b = a1;
    g_soundBankLoadCallback.fn = a2;
    g_soundBankLoadCallback.arg = a3;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        PrintFormatted(g_rpcCollisionMessage);
        PollIopCommands();
        SyncDataCache(0);
    }
    g_soundBankLoadBusy.busy = 1;
    CallRemoteService(&g_iopBankLoadRpc, 3, 1, ((WordPairArgs*)&g_iopChannel2Args), 8, ((u32*)&g_iopChannel2Result.result), 4, 0, 0);
}

LINKER_REMNANT(func_0011D3E8);

void QueueIopCommand(s32 cmd, s32 len, void* data, IopCallbackFn arg, u64 val);

// Queues IOP command 8 (no data): tells the IOP the loaded sound banks changed.
void NotifyIopBanksChanged(void)
{
    QueueIopCommand(0x8, 0, 0, 0, 0);
}

// Queues IOP command 6: unloads a sound bank by handle.
void UnloadSoundBank(s32 arg)
{
    s32 local = arg;
    QueueIopCommand(6, 4, &local, 0, 0);
}

// Queues IOP command 9: sets a volume channel's value (callers scale by 1024).
void SetIopVolumeChannel(s32 a0, s32 a1)
{
    s32 buf[2];
    buf[0] = a0;
    buf[1] = a1;
    QueueIopCommand(0x9, 0x8, buf, 0, 0);
}

// Asks the IOP (command 10) for a volume channel's value.
s32 GetIopVolumeChannel(s32 arg)
{
    s32 local = arg;
    return SendIopCommandAndWait(10, 4, &local);
}

// Queues IOP command 11 with a flag taken from the save data's option bit 0x40.
void SetIopSoundOptionFlag(s32 arg)
{
    s32 local = arg;
    QueueIopCommand(11, 4, &local, 0, 0);
}

LINKER_REMNANT(func_0011D510);

void QueueIopCommand(s32 cmd, s32 len, void* data, IopCallbackFn arg, u64 val);

// Queues IOP command 0xD with two values (sound start-up sends 0 and 1).
void QueueIopCommandD(s32 x, s32 y)
{
    s32 args[2];
    args[0] = x;
    args[1] = y;
    QueueIopCommand(0xD, 8, args, 0, 0);
}

// The argument words of a command that takes an address and two words.
struct AddressCommandArgs
{
    s32 a0;
    s32 a1;
    s32 a2;
};

// Queues IOP command 0x4E: a channel index and two values (sound start-up sends it for channels 0
// to 3).
void QueueIopChannelConfig(s32 a0, s32 a1, s32 a2)
{
    AddressCommandArgs args;
    args.a0 = a0;
    args.a1 = a1;
    args.a2 = a2;
    QueueIopCommand(0x4E, 0xC, &args, 0, 0);
}

s32 SendIopCommandAndWait(s32 id, s32 size, void* data);

// Starts a sound voice (IOP command 0x11) from a bank handle, a sound index and four parameters;
// returns the voice handle the other voice functions take.
s32 StartSoundVoice(s32 a0, s32 a1, s32 a2, s32 a3, s32 a4, s32 a5)
{
    s32 args[6];
    args[0] = a0;
    args[1] = a1;
    args[2] = a2;
    args[3] = a3;
    args[4] = a4;
    args[5] = a5;
    return SendIopCommandAndWait(0x11, 0x18, args);
}

LINKER_REMNANT(func_0011D5D8);

// Queues IOP command 0x15: stops a voice.
void StopSoundVoice(s32 value)
{
    s32 buf = value;
    QueueIopCommand(0x15, 4, &buf, 0, 0);
}

LINKER_REMNANT(func_0011D630);

// Queues IOP command 0x13: pauses a voice; the menus and panels call it when they open,
// ResumeIopVoice when they close.
void PauseIopVoice(s32 value)
{
    s32 local = value;
    QueueIopCommand(0x13, 4, &local, 0, 0);
}

struct AddressArg
{
    s32 a0;
};

// Queues IOP command 0x14: resumes a voice paused with PauseIopVoice.
void ResumeIopVoice(s32 a0)
{
    AddressArg args;
    args.a0 = a0;
    QueueIopCommand(0x14, 4, &args, 0, 0);
}

LINKER_REMNANT(func_0011D6A0);

// Queues IOP command 0x16 for a mask of voices (all of them before the disc is synced).
void SuspendIopVoices(u32 a0)
{
    s32 buf = a0;
    QueueIopCommand(0x16, 4, &buf, 0, 0);
}

// Queues IOP command 0x17 for a mask of voices, undoing SuspendIopVoices.
void ResumeIopVoices(u32 a0)
{
    s32 buf = a0;
    QueueIopCommand(0x17, 4, &buf, 0, 0);
}

// Asks the IOP (command 0x19) whether a voice is still playing; returns the reply (0 when
// finished).
s32 IsVoiceBusy(s32 a0)
{
    s32 buf = a0;
    return SendIopCommandAndWait(0x19, 4, &buf);
}

// Queues IOP command 0x19 for a voice with a callback function and a 64-bit argument that
// PollIopCommands calls when the reply comes.
void RequestVoiceCallback(s32 value, IopCallbackFn a1, u64 a2)
{
    s32 local = value;
    QueueIopCommand(0x19, 4, &local, a1, a2);
}

// Asks the IOP (command 0x1A) whether a sound of a bank loops (goes on until stopped); returns the reply.
s32 TestSoundLoops(s32 a0, s32 a1)
{
    s32 local[2];
    local[0] = a0;
    local[1] = a1;
    return SendIopCommandAndWait(0x1A, 8, local);
}

LINKER_REMNANT(func_0011D790);

// Queues IOP command 0x1B: voice volume (scaled by 1024) and pan.
void SetVoiceVolumePan(s32 a0, s32 a1, s32 a2)
{
    AddressCommandArgs args;
    args.a0 = a0;
    args.a1 = a1;
    args.a2 = a2;
    QueueIopCommand(0x1B, 0xC, &args, 0, 0);
}

s32 SendIopCommandAndWait(s32 id, s32 size, void* data);

// Asks the IOP (command 0x1C) for a sound's base pitch from its bank handle and index.
s32 GetSoundPitchBase(s32 a, s32 b)
{
    WordPairArgs w;
    w.a = a;
    w.b = b;
    return SendIopCommandAndWait(0x1C, 8, &w);
}

LINKER_REMNANT(func_0011D808);

// Queues IOP command 0x1E: sets a voice's pitch (callers clamp it to -0x8000..0x7FFF).
void SetVoicePitch(s32 x, s32 y)
{
    s32 args[2];
    args[0] = x;
    args[1] = y;
    QueueIopCommand(0x1E, 8, args, 0, 0);
}

LINKER_REMNANT(func_0011D848);

// Queues IOP command 0x22: fades a voice out, with its fade parameters; StopSoundRecord uses it
// when the fade time is not 0.
void FadeOutSoundVoice(s32 a0, s32 a1, s32 a2, s32 a3)
{
    s32 local[4];
    local[0] = a0;
    local[1] = a1;
    local[2] = a2;
    local[3] = a3;
    QueueIopCommand(0x22, 16, local, 0, 0);
}

LINKER_REMNANT(func_0011D8A0);

// Queues IOP command 0x29: sets one parameter (by index) of a voice.
void SetVoiceParam(s32 a0, s32 a1, s32 a2)
{
    AddressCommandArgs args;
    args.a0 = a0;
    args.a1 = a1;
    args.a2 = a2;
    QueueIopCommand(0x29, 0xC, &args, 0, 0);
}

// Asks the IOP (command 0x28) for one parameter of a voice and returns the reply.
s32 GetVoiceParam(s32 a, s32 b)
{
    WordPairArgs w;
    w.a = a;
    w.b = b;
    return SendIopCommandAndWait(0x28, 8, &w);
}

LINKER_REMNANT(func_0011D920);

struct WordArg { s32 a; };

// Queues IOP command 0x27 with a sound level (callers pass the level plus 0x14).
void SendIopSoundLevel(s32 a)
{
    WordArg w;
    w.a = a;
    QueueIopCommand(0x27, 4, &w, 0, 0);
}

LINKER_REMNANT(func_0011D958);

void ArmIopReplyBuffer(s32* ptr, s32 count);

// Sends one command (id with size bytes of data) to the IOP and waits for the reply, polling the
// other traffic meanwhile, then flushes a waiting command buffer. Gives the reply's result.
s32 SendIopCommandAndWait(s32 id, s32 size, void* data)
{
    s32 i;
    s32 r;
    for (i = 0; i < size; i++)
        g_iopCommandArgs[i] = ((u8*)data)[i];
    while ((s32)g_iopReplyBuffer) {
        PollIopCommands();
        SyncDataCache(0);
    }
    ArmIopReplyBuffer((s32*)&g_iopCommandReply, 1);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        PrintFormatted(g_rpcCollisionMessage);
        PollIopCommands();
        SyncDataCache(0);
    }
    if (size)
        CallRemoteService(&g_iopCommandRpc, id, 1, g_iopCommandArgs, size, &g_iopCommandReply, 0xC, 0, 0);
    else
        CallRemoteService(&g_iopCommandRpc, id, 1, 0, 0, &g_iopCommandReply, 0xC, 0, 0);
    while (!IsIopReplyReady()) {
    }
    r = g_iopCommandReply.result;
    if (*g_iopCommandBuffers[g_iopBufferIndex] != 0 && g_iopFlushDeferred == 0)
        FlushIopCommandBuffer();
    return r;
}

void ArmIopReplyBuffer(s32* ptr, s32 count);
void CommitQueuedIopCommand(void);

// Queues a command for the IOP (the sound processor): with nothing in flight and no data or
// callback it is sent at once as a remote call; otherwise the command and its data go into the
// current command buffer (waiting while it is full) with the callback and its argument in the
// buffer's callback table, and the buffer is committed.
void QueueIopCommand(s32 cmd, s32 len, void* data, IopCallbackFn arg, u64 val)
{
    s32 flag = 0;
    s32 i;

    if (g_iopFlushDeferred == 0 && g_iopReplyBuffer == 0 && len == 0 && arg == 0) {
        ArmIopReplyBuffer((s32*)&g_iopCommandReply, 1);
        while (IsRemoteCallPending(&g_iopCommandRpc) != 0) {
            PrintFormatted(g_rpcCollisionMessage);
            PollIopCommands();
            SyncDataCache(0);
        }
        CallRemoteService(&g_iopCommandRpc, cmd, 1, 0, 0, (&g_iopCommandReply), 12, 0, 0);
        return;
    }

    s32 size = len + 4;
    i = 0;
    if ((size & 3) != 0)
    {
        s32 t = len + 8;
        size = t - size % 4;
    }

    for (;; i++) {
        if (*g_iopCommandBuffers[g_iopBufferIndex] != 0x100 && g_iopCommandSpace[g_iopBufferIndex] >= size)
            break;
        if (g_iopFlushDeferred != 0) {
            g_iopFlushDeferred = 0;
            flag = 1;
        }
        PollIopCommands();
        if (i == 1)
            PrintFormatted(g_iopBufferFullMessage, g_iopBufferIndex, *g_iopCommandBuffers[g_iopBufferIndex]);
    }
    if (i != 0)
        PrintFormatted(g_iopContinueMessage, i);
    if (flag != 0)
        g_iopFlushDeferred = 1;

    {
        s16* p = (s16*)(((u8*)g_iopCommandBuffers[g_iopBufferIndex]) - (g_iopCommandSpace[g_iopBufferIndex] - 0x1000));
        s32 j;
        *p = cmd;
        p++;
        *p = len;
        p++;
        for (j = 0; j < len; j++)
            ((u8*)p)[j] = ((u8*)data)[j];
    }
    {
        s32 k = g_iopBufferIndex;
        g_iopCommandSpace[k] -= size;
        *(IopCallbackFn*)(((u8**)g_iopCallbackTables)[k] + *g_iopCommandBuffers[k] * 16) = arg;
        *(u64*)(((u8**)g_iopCallbackTables)[k] + *g_iopCommandBuffers[k] * 16 + 8) = val;
    }
    CommitQueuedIopCommand();
}

// Counts the command just written into the current command buffer and polls the IOP; the last step
// of queueing a command.
void CommitQueuedIopCommand()
{
    s32* p = g_iopCommandBuffers[g_iopBufferIndex];
    p[0]++;
    PollIopCommands();
}

void ArmIopReplyBuffer(s32* ptr, s32 count);

// Sends the current IOP command buffer (as far as it is filled) as one remote call (service 0x4D),
// expecting its replies in the reply table, then switches to the other buffer and empties it.
void FlushIopCommandBuffer(void)
{
    ArmIopReplyBuffer(g_iopReplyTables[g_iopBufferIndex], *g_iopCommandBuffers[g_iopBufferIndex]);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        PrintFormatted(g_rpcCollisionMessage);
        SyncDataCache(0);
    }
    (void)CallRemoteService(&g_iopCommandRpc, 0x4D, 1, g_iopCommandBuffers[g_iopBufferIndex],
                  0x1000 - g_iopCommandSpace[g_iopBufferIndex], g_iopReplyTables[g_iopBufferIndex],
                  *g_iopCommandBuffers[g_iopBufferIndex] * 4 + 8, 0, 0);
    s32 n = (g_iopBufferIndex ^ 1) != 0;
    g_iopBufferIndex = n;
    *g_iopCommandBuffers[n] = 0;
    g_iopCommandSpace[n] = 0xFFC;
}

// Asks the IOP (command 0x2A) to take over disc reads, after draining pending sound bank commands
// and syncing any read; the reply is kept as the flag that routes the disc functions through the
// IOP. Returns 0 when already enabled.
s32 EnableIopDiscAccess(s32 a, s32 b, s32 c, s32 d)
{
    s32 buf[4];
    s32 r;
    if (g_iopDiscAccess == 1)
        return 0;
    if (g_soundBankLoadBusy.busy) {
        do {
        } while (PollIopCommands());
    }
    SyncDiscRead(0);
    buf[0] = a;
    buf[1] = b;
    buf[2] = c;
    buf[3] = d;
    r = SendIopCommandAndWait(0x2A, 0x10, buf);
    g_iopDiscAccess = r;
    return r;
}

// Queues IOP command 0x34: stops every sound.
void StopAllIopSounds()
{
    QueueIopCommand(0x34, 0, 0, 0, 0);
}

LINKER_REMNANT(func_0011E040);

struct PackedCommandArgs { s32 w0; s32 w1; s32 w2; s32 w3; s32 w4; s32 w5; s32 w6; };

// Starts a streamed voice (IOP command 0x2C) from a location, two packed halfword pairs and three
// flags and returns its voice handle.
s32 StartStreamedVoice(s32 a0, s32 a1, s32 a2, s32 a3, s32 a4, s32 a5, s32 a6, s32 a7, s32 a8)
{
    PackedCommandArgs buf;
    buf.w0 = a0;
    buf.w1 = a1;
    buf.w2 = (a4 << 16) | (a2 & 0xFFFF);
    buf.w3 = (a5 << 16) | (a3 & 0xFFFF);
    buf.w4 = a6;
    buf.w5 = a7;
    buf.w6 = a8;
    return SendIopCommandAndWait(0x2C, 0x1C, &buf);
}

LINKER_REMNANT(func_0011E0A8);

// Queues IOP command 0x2E for a stream voice; CheckStreamVoicePending sends it while no reply is
// pending.
void QueryIopStreamVoice(s32 a0)
{
    s32 buf = a0;
    QueueIopCommand(0x2E, 4, &buf, 0, 0);
}

// Queues IOP command 0x4F for a stream handle with a callback function and a 64-bit argument.
void RequestStreamCallback(s32 a0, IopCallbackFn a1, u64 a2)
{
    s32 buf = a0;
    QueueIopCommand(0x4F, 4, &buf, a1, a2);
}

// Sends IOP command 0x36 and waits; follows StopAllIopSounds.
void WaitForIopSoundStop(s32 a0)
{
    s32 buf = a0;
    SendIopCommandAndWait(0x36, 4, &buf);
}

typedef struct ReadMode ReadMode;
extern "C" s32 ReadDiscSectors(s32 lsn, s32 sectors, void* buffer, ReadMode* mode);

// Starts a disc read (sector, count, buffer, mode): without IOP disc access it uses the direct
// read; otherwise, when the IOP is idle, it marks the shared packet busy and queues IOP command
// 0x38. Returns 1 when started, 0 when the caller must retry.
s32 StartDiscRead(s32 a0, s32 a1, void* a2, ReadMode* a3)
{
    if (g_iopDiscAccess == 0) {
        return ReadDiscSectors(a0, a1, a2, a3);
    }
    if (SyncDiscRead(1) == 1) {
        return 0;
    }
    s32 args[3];
    args[0] = a0;
    g_iopSharedPacket.busy = 1;
    g_iopSharedPacket.result = 0;
    args[1] = a1;
    args[2] = (s32)a2;
    QueueIopCommand(0x38, 0xC, args, 0, 0);
    g_discReadPending = 1;
    g_discReadDone = 0;
    return 1;
}

extern "C" s32 SyncDiscNCommand(s32 mode);
extern "C" void SyncDataCache(s32 value);

// Waits for the running disc read: without IOP disc access it uses the direct sync; otherwise it
// polls until the IOP clears the shared packet's busy word. With flag 1 it only tests and returns 1
// while still busy.
s32 SyncDiscRead(s32 flag)
{
    if (g_iopDiscAccess == 0) {
        return SyncDiscNCommand(flag);
    }
    SyncDataCache(0);
    u32 ready = (*(volatile u32*)&g_iopSharedPacket) < 1;
    (*(u32*)&g_discReadDone) = ready;
    if (ready == 1) {
        return 0;
    }
    if (flag == 1) {
        return 1;
    }
    while ((*(u32*)&g_discReadDone) == 0) {
        PollIopCommands();
        SyncDataCache(0);
        (*(u32*)&g_discReadDone) = (*(volatile u32*)&g_iopSharedPacket) < 1;
    }
    return 0;
}

extern "C" s32 StopDiscRead();

// Closes the disc stream: the direct stop without IOP disc access, otherwise IOP command 0x37
// (returns 1).
s32 CloseDiscStream()
{
    if (g_iopDiscAccess == 0)
        return StopDiscRead();
    QueueIopCommand(0x37, 0, 0, 0, 0);
    return 1;
}

// g_iopSharedPacket is the RPC packet shared with the IOP, declared volatile above; the volatile
// access keeps lui+addiu+lw 16(base).
extern "C" s32 GetDiscError();

// The error of the last disc read: the direct one without IOP disc access, else the result word the
// IOP wrote in the shared packet.
s32 GetDiscReadError()
{
    if (g_iopDiscAccess == 0)
        return GetDiscError();
    return g_iopSharedPacket.result;
}

// Queues IOP command 0xE: a channel number and a value (used for channel 2's setting).
void SetIopChannelValue(s32 a0, s32 a1)
{
    s32 local[2];
    local[0] = a0;
    local[1] = a1;
    QueueIopCommand(0xE, 8, local, 0, 0);
}

// Queues IOP command 0xF: a channel number and two values.
void SetIopChannelValuePair(s32 a0, s32 a1, s32 a2)
{
    s32 local[3];
    local[0] = a0;
    local[1] = a1;
    local[2] = a2;
    QueueIopCommand(0xF, 12, local, 0, 0);
}

// Queues IOP command 0x51 with two values (sound start-up sends 2 and 4).
void QueueIopCommand51(s32 a0, s32 a1)
{
    s32 local[2];
    local[0] = a0;
    local[1] = a1;
    QueueIopCommand(0x51, 8, local, 0, 0);
}

LINKER_REMNANT(func_0011E3D8);

s32 SendIopCommandAndWait(s32 id, s32 size, void* data);

// Opens the IOP's ring buffer for the movie stream (command 0x3B, five words) and returns the
// reply, the ring's address.
s32 OpenIopRing(s32 a0, s32 a1, s32 a2, s32 a3, s32 a4)
{
    s32 args[5];
    args[0] = a0;
    args[1] = a1;
    args[2] = a2;
    args[3] = a3;
    args[4] = a4;
    return SendIopCommandAndWait(0x3B, 0x14, args);
}

// Sends IOP command 0x3D and waits: resets the movie ring buffer.
void ResetIopRing(void)
{
    SendIopCommandAndWait(0x3D, 0, 0);
}

LINKER_REMNANT(func_0011E488);

// Sends IOP command 0x3C and waits: stops the movie stream.
void StopIopMovieStream(void)
{
    SendIopCommandAndWait(0x3C, 0, 0);
}

// Sends IOP command 0x3E with five words and waits; UpdateMovieStream calls it.
void UpdateIopMovieStream(s32 a0, s32 a1, s32 a2, s32 a3, s32 a4)
{
    s32 args[5];
    args[0] = a0;
    args[1] = a1;
    args[2] = a2;
    args[3] = a3;
    args[4] = a4;
    SendIopCommandAndWait(0x3E, 0x14, args);
}

s32 SendIopCommandAndWait(s32 id, s32 size, void* data);

// Asks the IOP (command 0x40) for its position in the movie ring buffer.
s32 GetIopRingPosition()
{
    return SendIopCommandAndWait(0x40, 0, 0);
}

LINKER_REMNANT(func_0011E520);

// Converts a relative speed to a pitch offset (speed * 1524 / 741) for the Doppler effect.
s32 ConvertSpeedToPitchOffset(s32 a0)
{
    return (a0 * 0x5F4) / 0x2E5;
}
