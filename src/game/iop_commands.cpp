// SPDX-License-Identifier: CC0-1.0
// The IOP command and sound channel file, 0x11CBB8-0x11E560: its .rodata (the strings, among
// them those of functions the linker stripped) runs from 0x249428 to 0x249868, its .data from
// 0x25C340 to 0x260E60. Its assert strings name it "989snd.c".
#include "common.h"
#include "remote_call_client.h"
#include "asm_func.h"
#include "anim_curve.h"
#include "world.h"
#include "entry_pool.h"
#include "buffered_stream.h"
#include "script_value.h"
#include "disc_read_mode.h"
#include "functions/remote_call.h"
#include "functions/text_format.h"

// Set while a sound bank load is under way (g_soundBankLoadBusy), and the rest of its label.
struct LoadBusyFlag { s32 busy; s32 pad; };
typedef void (*IopCallbackFn)(s32 reply, s64 callbackArg);
// A callback and its argument, as the callback tables and the bank load keep them.
struct IopCallback { IopCallbackFn fn; s32 pad; u64 arg; };
// The callback of the queued commands' reply (g_iopReplyCallback); its argument has its own label.
struct ReplyCallback { IopCallbackFn fn; s32 pad; };
// The buffer the IOP writes a command's reply into (g_iopCommandReply): a marker and the result.
struct IopCommandReply { s32 head; s32 result; s32 pad[14]; };
// The bank load service's reply: IOP_RESULT_PENDING until the IOP writes the bank's handle.
struct IopRpcResult { u32 result; s32 pad[15]; };
// The packet the IOP shares with the EE: a busy word the IOP clears and a result.
struct IopSharedPacket { s32 busy; u8 pad[0xC]; s32 result; u8 pad2[0x2C]; };
typedef void (*IopNotifyFn)(s32 status);

// The argument words of the commands: two words, three words (a voice or channel and two
// values), one value (a voice or a level), and the seven words of a streamed voice (PAL's eight).
struct WordPairArgs { s32 first; s32 second; };
struct WordTripleArgs
{
    s32 first;
    s32 second;
    s32 third;
};
struct WordArg { s32 value; };
// The words of command 0x2C (StartStreamedVoice), named for what that function puts in them.
#ifdef VERSION_EU
struct PackedCommandArgs { s32 location; s32 word1; s32 volumeWord; s32 word3; s32 volumeChannel; s32 word5; s32 word6; s32 word7; };
#else
struct PackedCommandArgs { s32 location; s32 word1; s32 volumeWord; s32 word3; s32 volumeChannel; s32 word5; s32 word6; };
#endif

// The ids of the commands the IOP's sound server takes, each named for what the function sending
// it does ([inference] where only the sound start-up sends it with fixed values).
enum IopCommandId
{
    IOP_CMD_SET_SHARED_PACKET = 0x0,
    IOP_CMD_UNLOAD_BANK = 0x6,
    IOP_CMD_BANKS_CHANGED = 0x8,
    IOP_CMD_SET_VOLUME_CHANNEL = 0x9,
    IOP_CMD_GET_VOLUME_CHANNEL = 0xA,
    IOP_CMD_SET_MONO_OUTPUT = 0xB,   // the Speakers option
    IOP_CMD_STARTUP_0D = 0xD,
    IOP_CMD_SET_CHANNEL_VALUE = 0xE,
    IOP_CMD_SET_CHANNEL_VALUE_PAIR = 0xF,
    IOP_CMD_START_VOICE = 0x11,
    IOP_CMD_PAUSE_VOICE = 0x13,
    IOP_CMD_RESUME_VOICE = 0x14,
    IOP_CMD_STOP_VOICE = 0x15,
    IOP_CMD_SUSPEND_VOICES = 0x16,
    IOP_CMD_RESUME_VOICES = 0x17,
    IOP_CMD_VOICE_BUSY = 0x19,
    IOP_CMD_SOUND_LOOPS = 0x1A,
    IOP_CMD_SET_VOICE_VOLUME_PAN = 0x1B,
    IOP_CMD_GET_SOUND_PITCH_BASE = 0x1C,
    IOP_CMD_SET_VOICE_PITCH = 0x1E,
    IOP_CMD_FADE_OUT_VOICE = 0x22,
    IOP_CMD_SET_SOUND_LEVEL = 0x27,
    IOP_CMD_GET_VOICE_PARAM = 0x28,
    IOP_CMD_SET_VOICE_PARAM = 0x29,
    IOP_CMD_ENABLE_DISC_ACCESS = 0x2A,
    IOP_CMD_START_STREAMED_VOICE = 0x2C,
    IOP_CMD_QUERY_STREAM_VOICE = 0x2E,
    IOP_CMD_STOP_ALL_SOUNDS = 0x34,
    IOP_CMD_WAIT_SOUND_STOP = 0x36,
    IOP_CMD_CLOSE_DISC_STREAM = 0x37,
    IOP_CMD_READ_DISC = 0x38,
    IOP_CMD_OPEN_RING = 0x3B,
    IOP_CMD_STOP_MOVIE_STREAM = 0x3C,
    IOP_CMD_RESET_RING = 0x3D,
    IOP_CMD_START_MOVIE_STREAM = 0x3E,
    IOP_CMD_GET_RING_POSITION = 0x40,
    IOP_CMD_RUN_BUFFER = 0x4D,  // a whole command buffer, one reply word per command
    IOP_CMD_CHANNEL_CONFIG = 0x4E,
    IOP_CMD_STREAM_CALLBACK = 0x4F,
    IOP_CMD_STARTUP_51 = 0x51,
    IOP_CMD_SET_RING_BLOCK_SLOT = 0x5A,   // PAL only
    IOP_CMD_GET_RING_BLOCK_INDEX = 0x5B,  // PAL only
};

// The two remote services of the sound server, and the bank load service's one function.
#define IOP_COMMAND_SERVICE_ID 0x123456
#define IOP_BANK_LOAD_SERVICE_ID 0x123457
#define IOP_BANK_LOAD_FUNCTION 3
// CallRemoteService's mode: return at once, the reply arriving later.
#define REMOTE_CALL_NO_WAIT 1
// The busy-wait between bind attempts.
#define RPC_BIND_RETRY_SPINS 10000
// What a result word holds until the IOP writes the real one.
#define IOP_RESULT_PENDING 0xFFFFFFFFu
// A command buffer: a count word, then the commands, at most IOP_BUFFER_MAX_COMMANDS of them.
#define IOP_BUFFER_BYTES 0x1000
#define IOP_BUFFER_FREE_BYTES (IOP_BUFFER_BYTES - 4)
#define IOP_BUFFER_MAX_COMMANDS 0x100
// The error LoadSoundBankAtLocation records when the remote call fails.
#define SOUND_BANK_ERROR_RPC_FAILED 0x106
// The bytes of g_iopCommandReply a single command's call takes back: the marker, the result and
// the closing marker.
#define IOP_COMMAND_REPLY_BYTES 12

// g_iopCommandBuffers and g_iopReplyTables are arrays of buffer pointers, one per IOP command buffer.
extern s32 g_iopCommandBuffer0[1024];
extern s32 g_iopCommandBuffer1[1024];
extern IopCallback g_iopCallbackTable0[IOP_BUFFER_MAX_COMMANDS];
extern IopCallback g_iopCallbackTable1[IOP_BUFFER_MAX_COMMANDS];
extern s32 g_iopReplyTable0[272];
extern s32 g_iopReplyTable1[272];

// The RPC clients of the IOP: InitIopCommandChannels binds the two (BindRemoteService) and waits for
// the client's server word, which the bind fills in once the IOP's server answers; IsRemoteCallPending
// tells whether a call is still in progress and CallRemoteService makes one.
extern RemoteCallClient g_iopCommandRpc;
extern RemoteCallClient g_iopBankLoadRpc;

// The kernel's and the disc library's calls.
extern "C" void SyncDataCache(s32 mode);
extern "C" s32 ReadDiscSectors(s32 lsn, s32 sectors, void* buffer, DiscReadMode* mode);
extern "C" s32 SyncDiscNCommand(s32 mode);
extern "C" s32 StopDiscRead();
extern "C" s32 GetDiscError();

// This file's functions, called before their definitions.
s32 SendIopCommandAndWait(s32 id, s32 size, void* data);
s32 IsIopReplyReady(void);
void FlushIopCommandBuffer(void);
s32 SyncDiscRead(s32 pollOnly);
s32 PollIopCommands(void);
void QueueIopCommand(s32 cmd, s32 len, void* data, IopCallbackFn callback, u64 callbackArg);
void ArmIopReplyBuffer(s32* buffer, s32 wordCount);
void CommitQueuedIopCommand(void);

extern const char g_rpcBindErrorFormat[40] = "error: sceSifBindRpc in %s, at line %d\n";
extern const char g_sndSourceName[16] = "989snd.c";
extern const char g_rpcNotBusyMessage[136] = "989snd.c: Sif says RPC isn't busy, but we still don't have returns from the IOP!\n\000\000\000\000\000\000\000snd_BankLoad: Load already in progress!\n";
extern const char g_rpcCollisionMessage[136] = "989snd.c: RPC collision!\n\000\000\000\000\000\000\000989snd.c: RPC call has failed inside snd_BankLoad\n\000\000\000\000\000\000snd_BankLoad_CB: Load already in progress!\n";
extern const char g_bankLoadInProgressMessage[48] = "snd_BankLoadByLoc: Load already in progress!\n";
extern const char g_bankLoadCdBusyMessage[32] = "snd_BankLoadByLoc: CD BUSY!\n";
#ifdef VERSION_EU
// PAL's sound library has no "CD BUSY!" texts for the bank loads from EE and IOP and adds those of
// the MMD loads; 640 bytes, to PAL's next label (0x24C060).
extern const char g_bankLoadFailureMessages[640] = "989snd.c: RPC call has failed inside snd_BankLoadByLoc\n\000snd_BankLoadFromEE: Load already in progress!\n\000\000989snd.c: RPC call has failed inside snd_BankLoadFromEE\n\000\000\000\000\000\000\000\000snd_BankLoadFromEE_CB: Load already in progress!\n\000\000\000\000\000\000\000snd_BankLoadFromIOP: Load already in progress!\n\000989snd.c: RPC call has failed inside snd_BankLoadFromIOP\n\000\000\000\000\000\000\000snd_BankLoadFromIOP_CB: Load already in progress!\n\000\000\000\000\000\000snd_MMDLoad: Load already in progress!\n\000snd_MMDLoad_CB: Load already in progress!\n\000\000\000\000\000\000snd_MMDLoadByLoc: Load already in progress!\n\000\000\000\000snd_MMDLoadByLoc: CD BUSY!\n\000\000\000\000\000snd_MMDLoadByLoc_CB: Load already in progress!\n\000snd_MMDLoadByLoc_CB: CD BUSY!\n";
#else
extern const char g_bankLoadFailureMessages[536] = "989snd.c: RPC call has failed inside snd_BankLoadByLoc\n\000snd_BankLoadFromEE: Load already in progress!\n\000\000snd_BankLoadFromEE: CD BUSY!\n\000\000\000989snd.c: RPC call has failed inside snd_BankLoadFromEE\n\000\000\000\000\000\000\000\000snd_BankLoadFromEE_CB: Load already in progress!\n\000\000\000\000\000\000\000snd_BankLoadFromEE_CB: CD BUSY!\n\000\000\000\000\000\000\000\000snd_BankLoadFromIOP: Load already in progress!\n\000snd_BankLoadFromIOP: CD BUSY!\n\000\000989snd.c: RPC call has failed inside snd_BankLoadFromIOP\n\000\000\000\000\000\000\000snd_BankLoadFromIOP_CB: Load already in progress!\n\000\000\000\000\000\000snd_BankLoadFromIOP_CB: CD BUSY!\n";
#endif
extern const char g_iopBufferFullMessage[96] = "snd_SendIOPCommandNoWait: BUFFER %d FULL(%d)! Sound stalled waiting for IOP comands to finish!\n";
#ifdef VERSION_EU
// PAL spells "continuing" right; 48 bytes, to PAL's next label (0x24C0F0).
extern const char g_iopContinueMessage[48] = "snd_SendIOPCommandNoWait: continuing (%d).\n";
#else
extern const char g_iopContinueMessage[56] = "snd_SendIOPCommandNoWait: continueing (%d).\n";
#endif

s32* g_iopReplyBuffer = NULL;
s32 g_iopReplyWordCount = 0;
s32 g_soundBankLoadError = 0;
s32 g_iopDiscAccess = 0;
IopNotifyFn g_discReadDoneCallback = NULL;
s32 g_discReadPending = 0;
s32 g_discReadDone = 0;
s32 g_iopReplyCallbackPending = 0;
s32* g_iopCommandBuffers[2] = { g_iopCommandBuffer0, g_iopCommandBuffer1 };
s32 g_iopCommandSpace[2] = { IOP_BUFFER_FREE_BYTES, IOP_BUFFER_FREE_BYTES };
IopCallback* g_iopCallbackTables[2] = { g_iopCallbackTable0, g_iopCallbackTable1 };
s32* g_iopReplyTables[2] = { g_iopReplyTable0, g_iopReplyTable1 };
s32 g_iopBufferIndex = 0;
s32 g_iopFlushDeferred = 0;
LoadBusyFlag g_soundBankLoadBusy = { 0, 0 };
IopCallback g_soundBankLoadCallback = { NULL, 0, 0 };
ReplyCallback g_iopReplyCallback = { NULL, 0 };
u64 g_iopReplyCallbackArg[3] = { 0, 0, 0 };
IopCommandReply g_iopCommandReply = { 0 };
u8 g_iopCommandArgs[320] = { 0 };
s32 g_iopCommandBuffer0[1024] = { 0 };
s32 g_iopCommandBuffer1[1024] = { 0 };
IopCallback g_iopCallbackTable0[IOP_BUFFER_MAX_COMMANDS] = { NULL };
IopCallback g_iopCallbackTable1[IOP_BUFFER_MAX_COMMANDS] = { NULL };
s32 g_iopReplyTable0[272] = { 0 };
s32 g_iopReplyTable1[272] = { 0 };
volatile IopSharedPacket g_iopSharedPacket = { 0 };
IopRpcResult g_soundBankLoadResult = { 0 };
s32 g_soundBankLoadArgs[8] = { 0 };

// Halts with the message of a failed bind; line is the source line the message names.
#define REQUIRE_RPC_BIND(cond, line) \
    if (!(cond)) { \
        PrintFormatted(g_rpcBindErrorFormat, g_sndSourceName, line); \
        for (;;) { \
        } \
    }

#ifdef VERSION_EU
// PAL only: InitIopCommandChannels sets it from bit 1 of its flags; the debug messages are printed
// only while it is 0.
extern s32 g_iopDebugPrintsOff;
// Prints one of the file's debug messages; PAL only while g_iopDebugPrintsOff is 0. A statement
// that differs between the versions the same way at many sites, defined once per version
// (matching/docs/VERSIONS.md, rule 3): each expands to exactly that version's statement, and no
// `else` may follow a use, since PAL's unbraced `if` would take it.
#define PRINT_IOP_DEBUG(args...) if (g_iopDebugPrintsOff == 0) PrintFormatted(args)
#else
#define PRINT_IOP_DEBUG(args...) PrintFormatted(args)
#endif

// Sets up the channels to the IOP: the two command buffers with their reply and callback tables,
// the remote services for commands and sound bank loads, each bound by retrying until the server
// answers, and the shared packet, whose address is then sent to the IOP.
#ifdef VERSION_EU
// PAL takes a flags word: bit 1 turns the debug prints off, and the IOP is sent the flags with the
// shared packet's address.
void InitIopCommandChannels(s32 flags)
{
    s32 spin;
    s32 args[2];

    // The two command buffers, each with its reply and callback table: one fills while the other is
    // with the IOP.
    g_iopCommandBuffers[0] = g_iopCommandBuffer0;
    g_iopCommandBuffers[1] = g_iopCommandBuffer1;
    g_iopReplyTables[0] = g_iopReplyTable0;
    g_iopReplyTables[1] = g_iopReplyTable1;
    g_iopCallbackTables[0] = g_iopCallbackTable0;
    g_iopCallbackTables[1] = g_iopCallbackTable1;
    if (flags & 2) {
        g_iopDebugPrintsOff = 1;
    } else {
        g_iopDebugPrintsOff = 0;
    }
    // Bind the command service, waiting until the IOP's server answers, then the bank load service.
    InitRemoteCalls(0);
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopCommandRpc, IOP_COMMAND_SERVICE_ID, 0) >= 0, 175);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopCommandRpc.server == 0);
    g_soundBankLoadBusy.busy = 0;
    g_soundBankLoadCallback.fn = NULL;
    g_soundBankLoadCallback.arg = 0;
    g_soundBankLoadResult.result = 0;
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_SERVICE_ID, 0) >= 0, 196);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopBankLoadRpc.server == 0);
    // Empty both buffers and send the shared packet's address with the flags.
    g_iopSharedPacket.busy = 0;
    g_iopCommandBuffer0[0] = 0;
    g_iopCommandBuffer1[0] = 0;
    g_iopCommandSpace[0] = IOP_BUFFER_FREE_BYTES;
    g_iopCommandSpace[1] = IOP_BUFFER_FREE_BYTES;
    g_iopSharedPacket.result = 0;
    args[0] = (s32)&g_iopSharedPacket;
    args[1] = flags;
    SendIopCommandAndWait(IOP_CMD_SET_SHARED_PACKET, sizeof(args), args);
}
#else
void InitIopCommandChannels(void)
{
    s32 spin;

    // The two command buffers, each with its reply and callback table: one fills while the other is
    // with the IOP.
    g_iopCommandBuffers[0] = g_iopCommandBuffer0;
    g_iopCommandBuffers[1] = g_iopCommandBuffer1;
    g_iopReplyTables[0] = g_iopReplyTable0;
    g_iopReplyTables[1] = g_iopReplyTable1;
    g_iopCallbackTables[0] = g_iopCallbackTable0;
    g_iopCallbackTables[1] = g_iopCallbackTable1;
    // Bind the command service, waiting until the IOP's server answers, then the bank load service.
    InitRemoteCalls(0);
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopCommandRpc, IOP_COMMAND_SERVICE_ID, 0) >= 0, 110);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopCommandRpc.server == 0);
    g_soundBankLoadBusy.busy = 0;
    g_soundBankLoadCallback.fn = NULL;
    g_soundBankLoadCallback.arg = 0;
    g_soundBankLoadResult.result = 0;
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_SERVICE_ID, 0) >= 0, 131);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopBankLoadRpc.server == 0);
    // Empty both buffers and tell the IOP where the shared packet is.
    g_iopSharedPacket.busy = 0;
    g_iopCommandBuffer0[0] = 0;
    g_iopCommandBuffer1[0] = 0;
    g_iopCommandSpace[0] = IOP_BUFFER_FREE_BYTES;
    g_iopCommandSpace[1] = IOP_BUFFER_FREE_BYTES;
    g_iopSharedPacket.result = 0;
    // The IOP is sent the shared packet's address.
    spin = (s32)&g_iopSharedPacket;
    SendIopCommandAndWait(IOP_CMD_SET_SHARED_PACKET, sizeof(spin), &spin);
}
#endif

// Services the IOP traffic and gives 1 while anything is still outstanding: runs the callbacks of
// the replies that have arrived (the single reply's or each of the last buffer's), finishes a sound
// bank load when its result is in, flushes the command buffer that is waiting, and finishes a disc
// read that has completed with its callback.
s32 PollIopCommands(void)
{
    s32 i;
    s32 bufferIndex;
    s32 bankResult;
    IopNotifyFn discCallback;
    // Replies in: the callback of a single command's reply, or of each command of the buffer the
    // IOP was given (the one not being filled).
    if (g_iopReplyBuffer != NULL && IsIopReplyReady() != 0) {
        if (g_iopReplyCallbackPending != 0) {
            if (g_iopReplyCallback.fn != NULL)
                g_iopReplyCallback.fn(g_iopCommandReply.result, g_iopReplyCallbackArg[0]);
            g_iopReplyCallback.fn = NULL;
            g_iopReplyCallbackPending = 0;
        } else {
            bufferIndex = g_iopBufferIndex != 1;  // the other buffer
            for (i = 0; i < g_iopCommandBuffers[bufferIndex][0]; i++) {
                IopCallback* entry = (IopCallback*)(i * sizeof(IopCallback) + (u32)g_iopCallbackTables[bufferIndex]);
                if (entry->fn != NULL)
                    entry->fn(g_iopReplyTables[bufferIndex][i + 1], entry->arg);
            }
        }
    }
    // A bank load whose result is in: call its callback and free the load.
    if (g_soundBankLoadBusy.busy != 0) {
        SyncDataCache(0);
        bankResult = g_soundBankLoadResult.result;
        if ((u32)bankResult != IOP_RESULT_PENDING) {
            if (g_soundBankLoadCallback.fn != NULL) {
                u64 callbackArg = g_soundBankLoadCallback.arg;
                IopCallbackFn bankCallback = g_soundBankLoadCallback.fn;
                g_soundBankLoadCallback.fn = NULL;
                g_soundBankLoadCallback.arg = 0;
                bankCallback(bankResult, callbackArg);
            }
            g_soundBankLoadResult.result = 0;
            g_soundBankLoadBusy.busy = 0;
        }
    }
    // Nothing in flight: send the buffer being filled, unless flushing is deferred.
    if (g_iopReplyBuffer == NULL) {
        if (g_iopCommandBuffers[g_iopBufferIndex][0] != 0 && g_iopFlushDeferred == 0)
            FlushIopCommandBuffer();
    }
    // A disc read through the IOP that has finished calls its callback.
    if (g_discReadPending != 0) {
        SyncDiscRead(1);
        if (g_discReadDone != 0) {
            g_discReadPending = 0;
            discCallback = g_discReadDoneCallback;
            g_discReadDone = 0;
            if (discCallback != NULL)
                discCallback(1);
        }
    }
    if (g_iopReplyBuffer != NULL || g_soundBankLoadBusy.busy != 0)
        return 1;
    return 0;
}

LINKER_REMNANT(func_0011D060);

// True when no reply buffer is armed or the IOP has filled the armed one (both marker words now
// IOP_RESULT_PENDING's all-ones); the buffer is then disarmed. Prints a message while the RPC is
// idle but the reply has not arrived.
s32 IsIopReplyReady(void)
{
    u32* reply;

    SyncDataCache(0);
    if (g_iopReplyBuffer == NULL) {
        return 1;
    }
    if (IsRemoteCallPending(&g_iopCommandRpc) != 0) {
        return 0;
    }
    reply = (u32*)g_iopReplyBuffer;
    if (reply[0] == IOP_RESULT_PENDING) {
        if (reply[g_iopReplyWordCount + 1] == reply[0]) {
            g_iopReplyBuffer = NULL;
            return 1;
        }
    }
    PRINT_IOP_DEBUG(g_rpcNotBusyMessage);
    return 0;
}

// Arms a reply buffer for the IOP: remembers it and its word count and zeroes its first word and
// the word after the count, which IsIopReplyReady waits to see filled.
void ArmIopReplyBuffer(s32* buffer, s32 wordCount)
{
    g_iopReplyWordCount = wordCount;
    g_iopReplyBuffer = buffer;
    buffer[wordCount + 1] = 0;
    buffer[0] = 0;
}

LINKER_REMNANT(func_0011D138);

// Loads a sound bank into the IOP from the disc location (two words) and waits for it to finish:
// gives the bank's handle, or 0 when another load or a disc read is under way or the call fails
// (SOUND_BANK_ERROR_RPC_FAILED is then recorded).
s32 LoadSoundBankAtLocation(s32 location, s32 word1)
{
    s32 callResult;
    s32 result;

    // Only one load at a time, and not while the disc is busy.
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy.busy != 0) {
        PRINT_IOP_DEBUG(g_bankLoadInProgressMessage);
        return 0;
    }
    if (SyncDiscRead(1) == 1) {
        PRINT_IOP_DEBUG(g_bankLoadCdBusyMessage);
        return 0;
    }
    // Mark the result pending, wait out any call in flight on the bank service, call it and spin
    // until the IOP writes the result.
    g_soundBankLoadResult.result = IOP_RESULT_PENDING;
    g_soundBankLoadArgs[1] = word1;
    g_soundBankLoadArgs[0] = location;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        PollIopCommands();
        SyncDataCache(0);
    }
    callResult = CallRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_FUNCTION, REMOTE_CALL_NO_WAIT, g_soundBankLoadArgs,
                                   2 * sizeof(s32), &g_soundBankLoadResult.result, sizeof(s32), NULL, NULL);
    result = g_soundBankLoadResult.result;
    if (callResult < 0) {
        PRINT_IOP_DEBUG(g_bankLoadFailureMessages);
        g_soundBankLoadError = SOUND_BANK_ERROR_RPC_FAILED;
        return 0;
    }
    if ((u32)result == IOP_RESULT_PENDING) {
        do {
            SyncDataCache(0);
        } while (g_soundBankLoadResult.result == IOP_RESULT_PENDING);
    }
    return g_soundBankLoadResult.result;
}

// Starts loading a sound bank into the IOP from the disc location (two words) without waiting:
// records the callback and its argument for PollIopCommands to call with the result, and gives up
// with a message when a load or a disc read is already going on.
void StartSoundBankLoad(s32 location, s32 word1, IopCallbackFn callback, s64 callbackArg)
{
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy.busy != 0) {
        PRINT_IOP_DEBUG(g_bankLoadInProgressMessage);
        return;
    }
    if (SyncDiscRead(1) == 1) {
        PRINT_IOP_DEBUG(g_bankLoadCdBusyMessage);
        return;
    }
    g_soundBankLoadResult.result = IOP_RESULT_PENDING;
    g_soundBankLoadArgs[0] = location;
    g_soundBankLoadArgs[1] = word1;
    g_soundBankLoadCallback.fn = callback;
    g_soundBankLoadCallback.arg = callbackArg;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        PollIopCommands();
        SyncDataCache(0);
    }
    g_soundBankLoadBusy.busy = 1;
    CallRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_FUNCTION, REMOTE_CALL_NO_WAIT, g_soundBankLoadArgs, 2 * sizeof(s32),
                      &g_soundBankLoadResult.result, sizeof(s32), NULL, NULL);
}

LINKER_REMNANT(func_0011D3E8);

// Queues IOP command 8 (no data): tells the IOP the loaded sound banks changed.
void NotifyIopBanksChanged(void)
{
    QueueIopCommand(IOP_CMD_BANKS_CHANGED, 0, NULL, NULL, 0);
}

// Queues IOP command 6: unloads a sound bank by handle.
void UnloadSoundBank(s32 bank)
{
    s32 args = bank;
    QueueIopCommand(IOP_CMD_UNLOAD_BANK, sizeof(args), &args, NULL, 0);
}

// Queues IOP command 9: sets a volume channel's value (callers scale by 1024).
void SetIopVolumeChannel(s32 channel, s32 value)
{
    s32 args[2];
    args[0] = channel;
    args[1] = value;
    QueueIopCommand(IOP_CMD_SET_VOLUME_CHANNEL, sizeof(args), args, NULL, 0);
}

// Asks the IOP (command 10) for a volume channel's value.
s32 GetIopVolumeChannel(s32 channel)
{
    s32 args = channel;
    return SendIopCommandAndWait(IOP_CMD_GET_VOLUME_CHANNEL, sizeof(args), &args);
}

#ifdef VERSION_EU
LINKER_REMNANT(func_eu_0011D540);
#endif

// Queues IOP command 11: the Speakers option, 1 for mono and 0 for stereo (the save data's
// GAME_OPTION_SPEAKERS_MONO, through ApplySpeakersOption).
void SetIopMonoOutput(s32 flag)
{
    s32 args = flag;
    QueueIopCommand(IOP_CMD_SET_MONO_OUTPUT, sizeof(args), &args, NULL, 0);
}

LINKER_REMNANT(func_0011D510);

// Queues IOP command 0xD with two values (sound start-up sends 0 and 1).
void QueueIopCommandD(s32 word0, s32 word1)
{
    s32 args[2];
    args[0] = word0;
    args[1] = word1;
    QueueIopCommand(IOP_CMD_STARTUP_0D, sizeof(args), args, NULL, 0);
}

// Queues IOP command 0x4E: a channel index and two values (sound start-up sends it for channels 0
// to 3).
void QueueIopChannelConfig(s32 channel, s32 word1, s32 word2)
{
    WordTripleArgs args;
    args.first = channel;
    args.second = word1;
    args.third = word2;
    QueueIopCommand(IOP_CMD_CHANNEL_CONFIG, sizeof(args), &args, NULL, 0);
}

// Starts a sound voice (IOP command 0x11) from a bank handle and a sound index, with a volume in
// 1/1024ths and a pitch in 1524ths of an octave (StartSoundEffect's bare voices pass both; the
// records start at 0 and set them after) and two more words (word3 is -1 for the level music,
// otherwise 0); returns the voice handle the other voice functions take.
s32 StartSoundVoice(s32 bank, s32 sound, s32 volume, s32 word3, s32 pitch, s32 word5)
{
    s32 args[6];
    args[0] = bank;
    args[1] = sound;
    args[2] = volume;
    args[3] = word3;
    args[4] = pitch;
    args[5] = word5;
    return SendIopCommandAndWait(IOP_CMD_START_VOICE, sizeof(args), args);
}

LINKER_REMNANT(func_0011D5D8);

// Queues IOP command 0x15: stops a voice.
void StopSoundVoice(s32 voice)
{
    s32 args = voice;
    QueueIopCommand(IOP_CMD_STOP_VOICE, sizeof(args), &args, NULL, 0);
}

LINKER_REMNANT(func_0011D630);

// Queues IOP command 0x13: pauses a voice; the menus and panels call it when they open,
// ResumeIopVoice when they close.
void PauseIopVoice(s32 voice)
{
    s32 args = voice;
    QueueIopCommand(IOP_CMD_PAUSE_VOICE, sizeof(args), &args, NULL, 0);
}

// Queues IOP command 0x14: resumes a voice paused with PauseIopVoice.
void ResumeIopVoice(s32 voice)
{
    WordArg args;
    args.value = voice;
    QueueIopCommand(IOP_CMD_RESUME_VOICE, sizeof(args), &args, NULL, 0);
}

LINKER_REMNANT(func_0011D6A0);

// Queues IOP command 0x16 for a mask of voices (all of them before the disc is synced).
void SuspendIopVoices(u32 voiceMask)
{
    s32 args = voiceMask;
    QueueIopCommand(IOP_CMD_SUSPEND_VOICES, sizeof(args), &args, NULL, 0);
}

// Queues IOP command 0x17 for a mask of voices, undoing SuspendIopVoices.
void ResumeIopVoices(u32 voiceMask)
{
    s32 args = voiceMask;
    QueueIopCommand(IOP_CMD_RESUME_VOICES, sizeof(args), &args, NULL, 0);
}

// Asks the IOP (command 0x19) whether a voice is still playing; returns the reply (0 when
// finished).
s32 IsVoiceBusy(s32 voice)
{
    s32 args = voice;
    return SendIopCommandAndWait(IOP_CMD_VOICE_BUSY, sizeof(args), &args);
}

// Queues IOP command 0x19 for a voice with a callback function and a 64-bit argument that
// PollIopCommands calls when the reply comes.
void RequestVoiceCallback(s32 voice, IopCallbackFn callback, u64 callbackArg)
{
    s32 args = voice;
    QueueIopCommand(IOP_CMD_VOICE_BUSY, sizeof(args), &args, callback, callbackArg);
}

// Asks the IOP (command 0x1A) whether a sound of a bank loops (goes on until stopped); returns the reply.
s32 TestSoundLoops(s32 bank, s32 sound)
{
    s32 args[2];
    args[0] = bank;
    args[1] = sound;
    return SendIopCommandAndWait(IOP_CMD_SOUND_LOOPS, sizeof(args), args);
}

LINKER_REMNANT(func_0011D790);

// Queues IOP command 0x1B: voice volume (scaled by 1024) and pan.
void SetVoiceVolumePan(s32 voice, s32 volume, s32 pan)
{
    WordTripleArgs args;
    args.first = voice;
    args.second = volume;
    args.third = pan;
    QueueIopCommand(IOP_CMD_SET_VOICE_VOLUME_PAN, sizeof(args), &args, NULL, 0);
}

// Asks the IOP (command 0x1C) for a sound's base pitch from its bank handle and index.
s32 GetSoundPitchBase(s32 bank, s32 sound)
{
    WordPairArgs args;
    args.first = bank;
    args.second = sound;
    return SendIopCommandAndWait(IOP_CMD_GET_SOUND_PITCH_BASE, sizeof(args), &args);
}

LINKER_REMNANT(func_0011D808);

// Queues IOP command 0x1E: sets a voice's pitch (callers clamp it to -0x8000..0x7FFF).
void SetVoicePitch(s32 voice, s32 pitch)
{
    s32 args[2];
    args[0] = voice;
    args[1] = pitch;
    QueueIopCommand(IOP_CMD_SET_VOICE_PITCH, sizeof(args), args, NULL, 0);
}

LINKER_REMNANT(func_0011D848);

// Queues IOP command 0x22: fades a voice out, with its fade parameters; StopSoundRecord uses it
// when the fade time is not 0.
void FadeOutSoundVoice(s32 voice, s32 word1, s32 fadeTime, s32 word3)
{
    s32 args[4];
    args[0] = voice;
    args[1] = word1;
    args[2] = fadeTime;
    args[3] = word3;
    QueueIopCommand(IOP_CMD_FADE_OUT_VOICE, sizeof(args), args, NULL, 0);
}

LINKER_REMNANT(func_0011D8A0);

// Queues IOP command 0x29: sets one parameter (by index) of a voice.
void SetVoiceParam(s32 voice, s32 index, s32 value)
{
    WordTripleArgs args;
    args.first = voice;
    args.second = index;
    args.third = value;
    QueueIopCommand(IOP_CMD_SET_VOICE_PARAM, sizeof(args), &args, NULL, 0);
}

// Asks the IOP (command 0x28) for one parameter of a voice and returns the reply.
s32 GetVoiceParam(s32 voice, s32 index)
{
    WordPairArgs args;
    args.first = voice;
    args.second = index;
    return SendIopCommandAndWait(IOP_CMD_GET_VOICE_PARAM, sizeof(args), &args);
}

LINKER_REMNANT(func_0011D920);

// Queues IOP command 0x27 with a sound level (callers pass the level plus 0x14).
void SendIopSoundLevel(s32 level)
{
    WordArg args;
    args.value = level;
    QueueIopCommand(IOP_CMD_SET_SOUND_LEVEL, sizeof(args), &args, NULL, 0);
}

LINKER_REMNANT(func_0011D958);

// Sends one command (id with size bytes of data) to the IOP and waits for the reply, polling the
// other traffic meanwhile, then flushes a waiting command buffer. Gives the reply's result.
s32 SendIopCommandAndWait(s32 id, s32 size, void* data)
{
    s32 i;
    s32 result;
    // Copy the arguments, wait for any reply in flight, then call and spin until this reply
    // arrives.
    for (i = 0; i < size; i++)
        g_iopCommandArgs[i] = ((u8*)data)[i];
    while (g_iopReplyBuffer != NULL) {
        PollIopCommands();
        SyncDataCache(0);
    }
    ArmIopReplyBuffer((s32*)&g_iopCommandReply, 1);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        PollIopCommands();
        SyncDataCache(0);
    }
    if (size != 0)
        CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, g_iopCommandArgs, size, &g_iopCommandReply, IOP_COMMAND_REPLY_BYTES, NULL, NULL);
    else
        CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, NULL, 0, &g_iopCommandReply, IOP_COMMAND_REPLY_BYTES, NULL, NULL);
    while (!IsIopReplyReady()) {
    }
    result = g_iopCommandReply.result;
    if (*g_iopCommandBuffers[g_iopBufferIndex] != 0 && g_iopFlushDeferred == 0)
        FlushIopCommandBuffer();
    return result;
}

// Queues a command for the IOP (the sound processor): with nothing in flight and no data or
// callback it is sent at once as a remote call; otherwise the command and its data go into the
// current command buffer (waiting while it is full) with the callback and its argument in the
// buffer's callback table, and the buffer is committed.
void QueueIopCommand(s32 cmd, s32 len, void* data, IopCallbackFn callback, u64 callbackArg)
{
    s32 restoreDeferred = 0;
    s32 waitCount;

    // Nothing in flight and nothing to carry: send it alone at once.
    if (g_iopFlushDeferred == 0 && g_iopReplyBuffer == NULL && len == 0 && callback == NULL) {
        ArmIopReplyBuffer((s32*)&g_iopCommandReply, 1);
        while (IsRemoteCallPending(&g_iopCommandRpc) != 0) {
            PRINT_IOP_DEBUG(g_rpcCollisionMessage);
            PollIopCommands();
            SyncDataCache(0);
        }
        CallRemoteService(&g_iopCommandRpc, cmd, REMOTE_CALL_NO_WAIT, NULL, 0, &g_iopCommandReply, IOP_COMMAND_REPLY_BYTES, NULL, NULL);
        return;
    }

    // The command's size in the buffer: a halfword id and a halfword length, then the data, padded
    // to a word.
    s32 size = len + 4;
    waitCount = 0;
    if (size % 4 != 0)
        size += 4 - size % 4;

    // Wait (polling, deferred flushing allowed again) until the buffer has room and fewer than
    // IOP_BUFFER_MAX_COMMANDS commands, complaining once.
    for (; *g_iopCommandBuffers[g_iopBufferIndex] == IOP_BUFFER_MAX_COMMANDS || g_iopCommandSpace[g_iopBufferIndex] < size; waitCount++) {
        if (g_iopFlushDeferred != 0) {
            g_iopFlushDeferred = 0;
            restoreDeferred = 1;
        }
        PollIopCommands();
        if (waitCount == 1)
            PRINT_IOP_DEBUG(g_iopBufferFullMessage, g_iopBufferIndex, *g_iopCommandBuffers[g_iopBufferIndex]);
    }
    if (waitCount != 0)
        PRINT_IOP_DEBUG(g_iopContinueMessage, waitCount);
    if (restoreDeferred != 0)
        g_iopFlushDeferred = 1;

    // Write the command after the buffer's used bytes, and its callback in the callback table at
    // its index.
    {
        s16* cursor = (s16*)((u8*)g_iopCommandBuffers[g_iopBufferIndex] + IOP_BUFFER_BYTES - g_iopCommandSpace[g_iopBufferIndex]);
        s32 byte;
        *cursor = cmd;
        cursor++;
        *cursor = len;
        cursor++;
        for (byte = 0; byte < len; byte++)
            ((u8*)cursor)[byte] = ((u8*)data)[byte];
    }
    {
        s32 bufferIndex = g_iopBufferIndex;
        g_iopCommandSpace[bufferIndex] -= size;
        g_iopCallbackTables[bufferIndex][*g_iopCommandBuffers[bufferIndex]].fn = callback;
        g_iopCallbackTables[bufferIndex][*g_iopCommandBuffers[bufferIndex]].arg = callbackArg;
    }
    CommitQueuedIopCommand();
}

// Counts the command just written into the current command buffer and polls the IOP; the last step
// of queueing a command.
void CommitQueuedIopCommand()
{
    g_iopCommandBuffers[g_iopBufferIndex][0]++;
    PollIopCommands();
}

// Sends the current IOP command buffer (as far as it is filled) as one remote call, expecting its
// replies in the reply table (two marker words around one word per command), then switches to the
// other buffer and empties it.
void FlushIopCommandBuffer(void)
{
    ArmIopReplyBuffer(g_iopReplyTables[g_iopBufferIndex], *g_iopCommandBuffers[g_iopBufferIndex]);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        SyncDataCache(0);
    }
    CallRemoteService(&g_iopCommandRpc, IOP_CMD_RUN_BUFFER, REMOTE_CALL_NO_WAIT, g_iopCommandBuffers[g_iopBufferIndex],
                      IOP_BUFFER_BYTES - g_iopCommandSpace[g_iopBufferIndex], g_iopReplyTables[g_iopBufferIndex],
                      *g_iopCommandBuffers[g_iopBufferIndex] * sizeof(s32) + 2 * sizeof(s32), NULL, NULL);
    // Fill the other buffer from now on.
    s32 next = g_iopBufferIndex != 1;
    g_iopBufferIndex = next;
    *g_iopCommandBuffers[next] = 0;
    g_iopCommandSpace[next] = IOP_BUFFER_FREE_BYTES;
}

// Asks the IOP (command 0x2A) to take over disc reads, after draining pending sound bank commands
// and syncing any read; the reply is kept as the flag that routes the disc functions through the
// IOP. Returns 0 when already enabled.
s32 EnableIopDiscAccess(s32 word0, s32 word1, s32 word2, s32 word3)
{
    s32 args[4];
    if (g_iopDiscAccess == 1)
        return 0;
    // Let a sound bank load finish first.
    if (g_soundBankLoadBusy.busy) {
        while (PollIopCommands()) {
        }
    }
    SyncDiscRead(0);
    args[0] = word0;
    args[1] = word1;
    args[2] = word2;
    args[3] = word3;
    g_iopDiscAccess = SendIopCommandAndWait(IOP_CMD_ENABLE_DISC_ACCESS, sizeof(args), args);
    return g_iopDiscAccess;
}

#ifdef VERSION_EU
LINKER_REMNANT(func_eu_0011E0C0);
#endif

// Queues IOP command 0x34: stops every sound.
void StopAllIopSounds()
{
    QueueIopCommand(IOP_CMD_STOP_ALL_SOUNDS, 0, NULL, NULL, 0);
}

LINKER_REMNANT(func_0011E040);

// Starts a streamed voice (IOP command 0x2C) from a disc location and returns its voice handle.
// Word 2 packs the volume (1/1024ths, its high half) with word2Low, word 3 two more halfwords;
// volumeChannel is the IOP volume channel [inference: the game's callers pass 2, the voices'
// channel]; the last word is 1 from StartStreamVoice, which then asks for the stream's callback,
// and 0 from StartLockedStreamVoice. PAL adds a word before it.
#ifdef VERSION_EU
s32 StartStreamedVoice(s32 location, s32 word1, s32 word2Low, s32 word3Low, s32 volume, s32 word3High, s32 volumeChannel, s32 word5, s32 word6, s32 word7)
{
    PackedCommandArgs args;
    args.location = location;
    args.word1 = word1;
    args.volumeWord = (volume << 16) | (word2Low & 0xFFFF);
    args.word3 = (word3High << 16) | (word3Low & 0xFFFF);
    args.volumeChannel = volumeChannel;
    args.word5 = word5;
    args.word6 = word6;
    args.word7 = word7;
    return SendIopCommandAndWait(IOP_CMD_START_STREAMED_VOICE, sizeof(args), &args);
}
#else
s32 StartStreamedVoice(s32 location, s32 word1, s32 word2Low, s32 word3Low, s32 volume, s32 word3High, s32 volumeChannel, s32 word5, s32 word6)
{
    PackedCommandArgs args;
    args.location = location;
    args.word1 = word1;
    args.volumeWord = (volume << 16) | (word2Low & 0xFFFF);
    args.word3 = (word3High << 16) | (word3Low & 0xFFFF);
    args.volumeChannel = volumeChannel;
    args.word5 = word5;
    args.word6 = word6;
    return SendIopCommandAndWait(IOP_CMD_START_STREAMED_VOICE, sizeof(args), &args);
}
#endif

LINKER_REMNANT(func_0011E0A8);

// Queues IOP command 0x2E for a stream voice; CheckStreamVoicePending sends it while no reply is
// pending.
void QueryIopStreamVoice(s32 voice)
{
    s32 args = voice;
    QueueIopCommand(IOP_CMD_QUERY_STREAM_VOICE, sizeof(args), &args, NULL, 0);
}

// Queues IOP command 0x4F for a stream handle with a callback function and a 64-bit argument.
void RequestStreamCallback(s32 stream, IopCallbackFn callback, u64 callbackArg)
{
    s32 args = stream;
    QueueIopCommand(IOP_CMD_STREAM_CALLBACK, sizeof(args), &args, callback, callbackArg);
}

// Sends IOP command 0x36 and waits; follows StopAllIopSounds.
void WaitForIopSoundStop(s32 value)
{
    s32 args = value;
    SendIopCommandAndWait(IOP_CMD_WAIT_SOUND_STOP, sizeof(args), &args);
}

// Starts a disc read (sector, count, buffer, mode): without IOP disc access it uses the direct
// read; otherwise, when the IOP is idle, it marks the shared packet busy and queues IOP command
// 0x38. Returns 1 when started, 0 when the caller must retry.
s32 StartDiscRead(s32 sector, s32 count, void* buffer, DiscReadMode* mode)
{
    if (g_iopDiscAccess == 0) {
        return ReadDiscSectors(sector, count, buffer, mode);
    }
    if (SyncDiscRead(1) == 1) {
        return 0;
    }
    // The IOP clears the shared packet's busy word when the read is done.
    s32 args[3];
    args[0] = sector;
    g_iopSharedPacket.busy = 1;
    g_iopSharedPacket.result = 0;
    args[1] = count;
    args[2] = (s32)buffer;
    QueueIopCommand(IOP_CMD_READ_DISC, sizeof(args), args, NULL, 0);
    g_discReadPending = 1;
    g_discReadDone = 0;
    return 1;
}

// Waits for the running disc read: without IOP disc access it uses the direct sync; otherwise it
// polls until the IOP clears the shared packet's busy word. With pollOnly 1 it only tests and
// returns 1 while still busy.
s32 SyncDiscRead(s32 pollOnly)
{
    if (g_iopDiscAccess == 0) {
        return SyncDiscNCommand(pollOnly);
    }
    SyncDataCache(0);
    u32 done = g_iopSharedPacket.busy == 0;
    g_discReadDone = done;
    if (done == 1) {
        return 0;
    }
    if (pollOnly == 1) {
        return 1;
    }
    while (g_discReadDone == 0) {
        PollIopCommands();
        SyncDataCache(0);
        g_discReadDone = g_iopSharedPacket.busy == 0;
    }
    return 0;
}

// Closes the disc stream: the direct stop without IOP disc access, otherwise IOP command 0x37
// (returns 1).
s32 CloseDiscStream()
{
    if (g_iopDiscAccess == 0)
        return StopDiscRead();
    QueueIopCommand(IOP_CMD_CLOSE_DISC_STREAM, 0, NULL, NULL, 0);
    return 1;
}

// The error of the last disc read: the direct one without IOP disc access, else the result word the
// IOP wrote in the shared packet.
s32 GetDiscReadError()
{
    if (g_iopDiscAccess == 0)
        return GetDiscError();
    return g_iopSharedPacket.result;
}

// Queues IOP command 0xE: a channel number and a value (PushIopChannel2Setting and the others send
// channel 2 an entry of g_iopChannel2Values).
void SetIopChannelValue(s32 channel, s32 value)
{
    s32 args[2];
    args[0] = channel;
    args[1] = value;
    QueueIopCommand(IOP_CMD_SET_CHANNEL_VALUE, sizeof(args), args, NULL, 0);
}

// Queues IOP command 0xF: a channel number and two values.
void SetIopChannelValuePair(s32 channel, s32 first, s32 second)
{
    s32 args[3];
    args[0] = channel;
    args[1] = first;
    args[2] = second;
    QueueIopCommand(IOP_CMD_SET_CHANNEL_VALUE_PAIR, sizeof(args), args, NULL, 0);
}

// Queues IOP command 0x51 with two values (sound start-up sends 2 and 4).
void QueueIopCommand51(s32 word0, s32 word1)
{
    s32 args[2];
    args[0] = word0;
    args[1] = word1;
    QueueIopCommand(IOP_CMD_STARTUP_51, sizeof(args), args, NULL, 0);
}

LINKER_REMNANT(func_0011E3D8);

// Opens the IOP's ring buffer for the movie stream (command 0x3B, five words; PAL's six) and returns
// the reply, the ring's address.
#ifdef VERSION_EU
s32 OpenIopRing(s32 word0, s32 word1, s32 word2, s32 word3, s32 word4, s32 word5)
{
    s32 args[6];
    args[0] = word0;
    args[1] = word1;
    args[2] = word2;
    args[3] = word3;
    args[4] = word4;
    args[5] = word5;
    return SendIopCommandAndWait(IOP_CMD_OPEN_RING, sizeof(args), args);
}
#else
s32 OpenIopRing(s32 word0, s32 word1, s32 word2, s32 word3, s32 word4)
{
    s32 args[5];
    args[0] = word0;
    args[1] = word1;
    args[2] = word2;
    args[3] = word3;
    args[4] = word4;
    return SendIopCommandAndWait(IOP_CMD_OPEN_RING, sizeof(args), args);
}
#endif

// Sends IOP command 0x3D and waits: resets the movie ring buffer.
void ResetIopRing(void)
{
    SendIopCommandAndWait(IOP_CMD_RESET_RING, 0, NULL);
}

LINKER_REMNANT(func_0011E488);

// Sends IOP command 0x3C and waits: stops the movie stream.
void StopIopMovieStream(void)
{
    SendIopCommandAndWait(IOP_CMD_STOP_MOVIE_STREAM, 0, NULL);
}

// Sends IOP command 0x3E with five words and waits: starts the IOP playing the movie's audio from
// its ring, once UpdateMovieStream has filled the ring. US passes the ring's address and size, the
// address again and two zeros; PAL's channel blocks pass the address, 0x1000, a zero, and the
// audio header's sample rate and channel count.
void StartIopMovieStream(s32 ringBase, s32 capacity, s32 word2, s32 sampleRate, s32 channels)
{
    s32 args[5];
    args[0] = ringBase;
    args[1] = capacity;
    args[2] = word2;
    args[3] = sampleRate;
    args[4] = channels;
    SendIopCommandAndWait(IOP_CMD_START_MOVIE_STREAM, sizeof(args), args);
}

// Asks the IOP (command 0x40) for its position in the movie ring buffer.
s32 GetIopRingPosition()
{
    return SendIopCommandAndWait(IOP_CMD_GET_RING_POSITION, 0, NULL);
}

#ifdef VERSION_EU
// Only in PAL: sends IOP command 0x5A with a block's size and its place in the ring, and waits.
void SendIopRingBlockSlot(s32 blockSize, s32 ringPlace)
{
    s32 args[2];
    args[0] = blockSize;
    args[1] = ringPlace;
    (void)SendIopCommandAndWait(IOP_CMD_SET_RING_BLOCK_SLOT, sizeof(args), args);
}

// Only in PAL: asks the IOP (command 0x5B) for the block of the ring it plays
// (UpdateIopRingSinkByFormat reads it).
s32 GetIopRingBlockIndex(void)
{
    return SendIopCommandAndWait(IOP_CMD_GET_RING_BLOCK_INDEX, 0, NULL);
}

LINKER_REMNANT(func_eu_0011E650);
#else

LINKER_REMNANT(func_0011E520);
#endif

// Converts a relative speed to a pitch offset (speed * 1524 / 741) for the Doppler effect.
s32 ConvertSpeedToPitchOffset(s32 speed)
{
    return (speed * 0x5F4) / 0x2E5;
}
