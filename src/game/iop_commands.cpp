// SPDX-License-Identifier: CC0-1.0
// The game's end of the IOP's sound server: the commands for its voices, volume channels, sound
// banks, streams and disc reads, sent one at a time or gathered in a buffer, and their replies.
//
// What some words of the commands mean is not known, for the game always sends them the same values. A
// parameter named for its place (word1) is such a word, and the commands whose whole purpose is not known are
// named for their numbers (IOP_CMD_STARTUP_0D, IOP_CMD_STARTUP_51, IOP_CMD_STREAM_VOICE_2E).
#include "common.h"
#include "iop_callback.h"
#include "remote_call_client.h"
#include "disc_read_mode.h"
#include "functions/remote_call.h"
#include "functions/text_format.h"
#include "functions/cdvd.h"
#include "functions/iop_commands.h"
#include "kernel_calls.h"
#include "disc_sync.h"

typedef void (*IopNotifyFn)(s32 status);

// The function to call with a command's reply, and the argument to hand it.
struct IopCallback {
    IopCallbackFn fn;
    u64 arg;
};

// The buffers below go to or from the IOP by SIF DMA, which moves whole 64-byte cache lines, so
// each takes whole lines of its own.
//
// The reply to a single command: the result between two markers the IOP sets to all ones.
struct IopCommandReply {
    s32 startMarker;
    s32 result;
    s32 endMarker;
} __attribute__((aligned(64)));

// The bank load service's reply: IOP_RESULT_PENDING until the IOP writes the bank's handle.
struct IopRpcResult { u32 result; } __attribute__((aligned(64)));

// The packet the IOP shares with the EE, about the disc read it runs.
struct IopSharedPacket {
    s32 busy;           // set by the EE, cleared by the IOP when the read is done
    u8 reserved[12];
    s32 result;         // the read's error
} __attribute__((aligned(64)));

// The words of IOP_CMD_START_STREAMED_VOICE (StartStreamedVoice).
struct StreamedVoiceArgs {
    s32 sector;         // the stream's first sector
    s32 word1;
    s32 volumeWord;     // the volume in the high half, word2Low in the low
    s32 word3;          // word3High and word3Low
    s32 volumeChannel;
    s32 word5;
#ifdef VERSION_EU
    s32 word6;
#endif
    s32 startAwaited;   // set when the game waits for the voice to start (RequestStreamCallback)
};

// The commands the IOP's sound server takes.
enum IopCommandId {
    IOP_CMD_SET_SHARED_PACKET = 0x0,
    IOP_CMD_UNLOAD_BANK = 0x6,
    IOP_CMD_BANKS_CHANGED = 0x8,
    IOP_CMD_SET_VOLUME_CHANNEL = 0x9,
    IOP_CMD_GET_VOLUME_CHANNEL = 0xA,
    IOP_CMD_SET_MONO_OUTPUT = 0xB,              // the Speakers option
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
    IOP_CMD_STREAM_VOICE_2E = 0x2E,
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
    IOP_CMD_SET_RING_BLOCK_SLOT = 0x5A,         // PAL's
    IOP_CMD_GET_RING_CHANNEL_POSITION = 0x5B,   // PAL's
};

// The two remote services of the sound server, and the bank load service's one function.
#define IOP_COMMAND_SERVICE_ID 0x123456
#define IOP_BANK_LOAD_SERVICE_ID 0x123457
#define IOP_BANK_LOAD_FUNCTION 3
// The busy-wait between bind attempts.
#define RPC_BIND_RETRY_SPINS 10000
// What a result word holds until the IOP writes the real one.
#define IOP_RESULT_PENDING 0xFFFFFFFFu
// What the IOP sets the two markers around a reply to.
#define IOP_REPLY_MARKER 0xFFFFFFFFu
// The size of a command buffer, the room it has for commands, and the most of them it takes.
#define IOP_BUFFER_BYTES 0x1000
#define IOP_BUFFER_FREE_BYTES (IOP_BUFFER_BYTES - 4)
#define IOP_BUFFER_MAX_COMMANDS 0x100
// The head of each command in a buffer: its halfword id and halfword data length.
#define IOP_COMMAND_HEADER_BYTES 4
// A buffer's reply table: a reply word for each command between two markers, in whole cache lines.
#define IOP_REPLY_TABLE_WORDS 272
// The error LoadSoundBankAtLocation records when the remote call fails.
#define SOUND_BANK_ERROR_RPC_FAILED 0x106
// The units of a voice's pitch, and the speed ConvertSpeedToPitchOffset takes for sound's.
#define PITCH_UNITS_PER_OCTAVE 1524
#define SPEED_OF_SOUND_MPH 741
// The bytes of g_iopCommandReply a single command's call takes back: the marker, the result and
// the closing marker.
#define IOP_COMMAND_REPLY_BYTES 12

// The commands gathered for one remote call, one after another, each padded to a word.
struct IopCommandBuffer {
    s32 count;          // how many commands
    u8 commands[IOP_BUFFER_FREE_BYTES];
} __attribute__((aligned(64)));

extern IopCommandBuffer g_iopCommandBuffer0;
extern IopCommandBuffer g_iopCommandBuffer1;
extern IopCallback g_iopCallbackTable0[IOP_BUFFER_MAX_COMMANDS];
extern IopCallback g_iopCallbackTable1[IOP_BUFFER_MAX_COMMANDS];

// The clients of the sound server's two remote services: the commands and the bank loads.
RemoteCallClient g_iopCommandRpc;
RemoteCallClient g_iopBankLoadRpc;

extern const char g_rpcBindErrorFormat[] = "error: sceSifBindRpc in %s, at line %d\n";
extern const char g_sndSourceName[] = "989snd.c";
extern const char g_rpcNotBusyMessage[] =
    "989snd.c: Sif says RPC isn't busy, but we still don't have returns from the IOP!\n\0\0\0\0\0\0\0"
    "snd_BankLoad: Load already in progress!\n";
extern const char g_rpcCollisionMessage[] =
    "989snd.c: RPC collision!\n\0\0\0\0\0\0\0"
    "989snd.c: RPC call has failed inside snd_BankLoad\n\0\0\0\0\0\0"
    "snd_BankLoad_CB: Load already in progress!\n";
extern const char g_bankLoadInProgressMessage[] = "snd_BankLoadByLoc: Load already in progress!\n";
extern const char g_bankLoadCdBusyMessage[] = "snd_BankLoadByLoc: CD BUSY!\n";
#ifdef VERSION_EU
// PAL's sound library has no "CD BUSY!" texts for the bank loads from EE and IOP and adds those of
// the MMD loads.
extern const char g_bankLoadFailureMessages[] =
    "989snd.c: RPC call has failed inside snd_BankLoadByLoc\n\0"
    "snd_BankLoadFromEE: Load already in progress!\n\0\0"
    "989snd.c: RPC call has failed inside snd_BankLoadFromEE\n\0\0\0\0\0\0\0\0"
    "snd_BankLoadFromEE_CB: Load already in progress!\n\0\0\0\0\0\0\0"
    "snd_BankLoadFromIOP: Load already in progress!\n\0"
    "989snd.c: RPC call has failed inside snd_BankLoadFromIOP\n\0\0\0\0\0\0\0"
    "snd_BankLoadFromIOP_CB: Load already in progress!\n\0\0\0\0\0\0"
    "snd_MMDLoad: Load already in progress!\n\0"
    "snd_MMDLoad_CB: Load already in progress!\n\0\0\0\0\0\0"
    "snd_MMDLoadByLoc: Load already in progress!\n\0\0\0\0"
    "snd_MMDLoadByLoc: CD BUSY!\n\0\0\0\0\0"
    "snd_MMDLoadByLoc_CB: Load already in progress!\n\0"
    "snd_MMDLoadByLoc_CB: CD BUSY!\n";
#else
extern const char g_bankLoadFailureMessages[] =
    "989snd.c: RPC call has failed inside snd_BankLoadByLoc\n\0"
    "snd_BankLoadFromEE: Load already in progress!\n\0\0"
    "snd_BankLoadFromEE: CD BUSY!\n\0\0\0"
    "989snd.c: RPC call has failed inside snd_BankLoadFromEE\n\0\0\0\0\0\0\0\0"
    "snd_BankLoadFromEE_CB: Load already in progress!\n\0\0\0\0\0\0\0"
    "snd_BankLoadFromEE_CB: CD BUSY!\n\0\0\0\0\0\0\0\0"
    "snd_BankLoadFromIOP: Load already in progress!\n\0"
    "snd_BankLoadFromIOP: CD BUSY!\n\0\0"
    "989snd.c: RPC call has failed inside snd_BankLoadFromIOP\n\0\0\0\0\0\0\0"
    "snd_BankLoadFromIOP_CB: Load already in progress!\n\0\0\0\0\0\0"
    "snd_BankLoadFromIOP_CB: CD BUSY!\n";
#endif
extern const char g_iopBufferFullMessage[] =
    "snd_SendIOPCommandNoWait: BUFFER %d FULL(%d)! Sound stalled waiting for IOP comands to finish!\n";
#ifdef VERSION_EU
// PAL spells "continuing" right.
extern const char g_iopContinueMessage[] = "snd_SendIOPCommandNoWait: continuing (%d).\n";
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
IopCommandBuffer* g_iopCommandBuffers[] = { &g_iopCommandBuffer0, &g_iopCommandBuffer1 };
s32 g_iopCommandSpace[] = { IOP_BUFFER_FREE_BYTES, IOP_BUFFER_FREE_BYTES };
IopCallback* g_iopCallbackTables[] = { g_iopCallbackTable0, g_iopCallbackTable1 };
s32* g_iopReplyTables[] = { g_iopReplyTable0, g_iopReplyTable1 };
s32 g_iopBufferIndex = 0;
s32 g_iopFlushDeferred = 0;
s32 g_soundBankLoadBusy = 0;
IopCallback g_soundBankLoadCallback = { NULL, 0 };
IopCallbackFn g_iopReplyCallback = NULL;
u64 g_iopReplyCallbackArg = 0;
IopCommandReply g_iopCommandReply = { 0 };
u8 g_iopCommandArgs[320] __attribute__((aligned(64))) = { 0 };
IopCommandBuffer g_iopCommandBuffer0 = { 0 };
IopCommandBuffer g_iopCommandBuffer1 = { 0 };
IopCallback g_iopCallbackTable0[IOP_BUFFER_MAX_COMMANDS] = { NULL };
IopCallback g_iopCallbackTable1[IOP_BUFFER_MAX_COMMANDS] = { NULL };
s32 g_iopReplyTable0[IOP_REPLY_TABLE_WORDS] __attribute__((aligned(64))) = { 0 };
s32 g_iopReplyTable1[IOP_REPLY_TABLE_WORDS] __attribute__((aligned(64))) = { 0 };
volatile IopSharedPacket g_iopSharedPacket = { 0 };
IopRpcResult g_soundBankLoadResult = { 0 };
s32 g_soundBankLoadArgs[8] __attribute__((aligned(64))) = { 0 };

// The source lines the messages of a failed bind name.
#ifdef VERSION_EU
#define COMMAND_BIND_LINE 175
#define BANK_LOAD_BIND_LINE 196
#else
#define COMMAND_BIND_LINE 110
#define BANK_LOAD_BIND_LINE 131
#endif
// Halts with the message of a failed bind; line is the source line the message names.
#define REQUIRE_RPC_BIND(cond, line) \
    if (!(cond)) { \
        PrintFormatted(g_rpcBindErrorFormat, g_sndSourceName, line); \
        for (;;) { \
        } \
    }

#ifdef VERSION_EU
// The debug messages are not printed (IOP_CHANNELS_DEBUG_PRINTS_OFF).
s32 g_iopDebugPrintsOff;
// Prints a debug message. No else may follow a use.
#define PRINT_IOP_DEBUG(args...) if (g_iopDebugPrintsOff == 0) PrintFormatted(args)
#else
#define PRINT_IOP_DEBUG(args...) PrintFormatted(args)
#endif

// Sets up the tables of the two buffers' parts. One command buffer fills while the other is with the IOP.
static inline void SetUpCommandBuffers(void)
{
    g_iopCommandBuffers[0] = &g_iopCommandBuffer0;
    g_iopCommandBuffers[1] = &g_iopCommandBuffer1;
    g_iopReplyTables[0] = g_iopReplyTable0;
    g_iopReplyTables[1] = g_iopReplyTable1;
    g_iopCallbackTables[0] = g_iopCallbackTable0;
    g_iopCallbackTables[1] = g_iopCallbackTable1;
}

// Empties both command buffers and the shared packet.
static inline void ClearCommandBuffers(void)
{
    g_iopSharedPacket.busy = 0;
    g_iopCommandBuffer0.count = 0;
    g_iopCommandBuffer1.count = 0;
    g_iopCommandSpace[0] = IOP_BUFFER_FREE_BYTES;
    g_iopCommandSpace[1] = IOP_BUFFER_FREE_BYTES;
    g_iopSharedPacket.result = 0;
}

// Sets up the channels to the IOP: the two command buffers with their reply and callback tables,
// the remote services for commands and sound bank loads, and the shared packet, whose address is
// then sent to the IOP. PAL sends its flags (IopChannelsFlag) with it.
#ifdef VERSION_EU
void InitIopCommandChannels(s32 flags)
{
    struct {
        volatile IopSharedPacket* packet;
        s32 flags;
    } args;
    s32 spin;

    SetUpCommandBuffers();
    if (flags & IOP_CHANNELS_DEBUG_PRINTS_OFF) {
        g_iopDebugPrintsOff = 1;
    } else {
        g_iopDebugPrintsOff = 0;
    }
    InitRemoteCalls(0);
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopCommandRpc, IOP_COMMAND_SERVICE_ID, REMOTE_CALL_WAIT) >= 0,
                         COMMAND_BIND_LINE);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopCommandRpc.server == 0);
    g_soundBankLoadBusy = 0;
    g_soundBankLoadCallback.fn = NULL;
    g_soundBankLoadCallback.arg = 0;
    g_soundBankLoadResult.result = 0;
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_SERVICE_ID, REMOTE_CALL_WAIT) >= 0,
                         BANK_LOAD_BIND_LINE);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopBankLoadRpc.server == 0);
    ClearCommandBuffers();
    args.packet = &g_iopSharedPacket;
    args.flags = flags;
    SendIopCommandAndWait(IOP_CMD_SET_SHARED_PACKET, sizeof(args), &args);
}
#else
void InitIopCommandChannels(void)
{
    s32 spin;

    SetUpCommandBuffers();
    InitRemoteCalls(0);
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopCommandRpc, IOP_COMMAND_SERVICE_ID, REMOTE_CALL_WAIT) >= 0,
                         COMMAND_BIND_LINE);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopCommandRpc.server == 0);
    g_soundBankLoadBusy = 0;
    g_soundBankLoadCallback.fn = NULL;
    g_soundBankLoadCallback.arg = 0;
    g_soundBankLoadResult.result = 0;
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_SERVICE_ID, REMOTE_CALL_WAIT) >= 0,
                         BANK_LOAD_BIND_LINE);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopBankLoadRpc.server == 0);
    ClearCommandBuffers();
    spin = (s32)&g_iopSharedPacket;
    SendIopCommandAndWait(IOP_CMD_SET_SHARED_PACKET, sizeof(spin), &spin);
}
#endif

// Services the IOP traffic and returns 1 while anything is still outstanding: runs the callbacks of
// the replies that have arrived (the single reply's or each of the last buffer's), finishes a sound
// bank load when its result is in, flushes the command buffer that is waiting, and finishes a disc
// read that has completed with its callback.
s32 PollIopCommands(void)
{
    // Replies in: call back for the single command, or for each command of the buffer the IOP was
    // given (the one not being filled).
    if (g_iopReplyBuffer && IsIopReplyReady()) {
        if (g_iopReplyCallbackPending != 0) {
            if (g_iopReplyCallback) {
                g_iopReplyCallback(g_iopCommandReply.result, g_iopReplyCallbackArg);
            }
            g_iopReplyCallback = NULL;
            g_iopReplyCallbackPending = 0;
        } else {
            s32 bufferIndex = g_iopBufferIndex != 1;  // the other buffer
            for (s32 i = 0; i < g_iopCommandBuffers[bufferIndex]->count; i++) {
                if (g_iopCallbackTables[bufferIndex][i].fn) {
                    g_iopCallbackTables[bufferIndex][i].fn(g_iopReplyTables[bufferIndex][i + 1],
                                                           g_iopCallbackTables[bufferIndex][i].arg);
                }
            }
        }
    }
    // A bank load whose result is in: call its callback and free the load.
    if (g_soundBankLoadBusy != 0) {
        SyncCache(CACHE_WRITE_BACK_DATA);
        u32 bankResult = g_soundBankLoadResult.result;
        if (bankResult != IOP_RESULT_PENDING) {
            if (g_soundBankLoadCallback.fn) {
                u64 callbackArg = g_soundBankLoadCallback.arg;
                IopCallbackFn bankCallback = g_soundBankLoadCallback.fn;
                g_soundBankLoadCallback.fn = NULL;
                g_soundBankLoadCallback.arg = 0;
                bankCallback(bankResult, callbackArg);
            }
            g_soundBankLoadResult.result = 0;
            g_soundBankLoadBusy = 0;
        }
    }
    // Nothing in flight: send the buffer being filled, unless flushing is deferred.
    if (!g_iopReplyBuffer && g_iopCommandBuffers[g_iopBufferIndex]->count != 0 && g_iopFlushDeferred == 0) {
        FlushIopCommandBuffer();
    }
    // A disc read through the IOP that has finished calls its callback.
    if (g_discReadPending != 0) {
        SyncDiscRead(DISC_SYNC_POLL);
        if (g_discReadDone != 0) {
            g_discReadPending = 0;
            IopNotifyFn discCallback = g_discReadDoneCallback;
            g_discReadDone = 0;
            if (discCallback) {
                discCallback(1);
            }
        }
    }
    if (g_iopReplyBuffer || g_soundBankLoadBusy != 0) {
        return 1;
    }
    return 0;
}

// Whether the reply waited for has arrived (true when none is waited for): the IOP sets the two
// marker words around it to all ones. The buffer is then disarmed. Prints a message when the call
// has ended without the reply.
s32 IsIopReplyReady(void)
{
    SyncCache(CACHE_WRITE_BACK_DATA);
    if (!g_iopReplyBuffer) {
        return 1;
    }
    if (IsRemoteCallPending(&g_iopCommandRpc)) {
        return 0;
    }
    u32* reply = (u32*)g_iopReplyBuffer;
    if (reply[0] == IOP_REPLY_MARKER && reply[g_iopReplyWordCount + 1] == IOP_REPLY_MARKER) {
        g_iopReplyBuffer = NULL;
        return 1;
    }
    PRINT_IOP_DEBUG(g_rpcNotBusyMessage);
    return 0;
}

// Arms a reply buffer of wordCount results for the IOP: clears the two markers around them, which
// IsIopReplyReady waits to see set.
void ArmIopReplyBuffer(s32* buffer, s32 wordCount)
{
    g_iopReplyWordCount = wordCount;
    g_iopReplyBuffer = buffer;
    buffer[wordCount + 1] = 0;
    buffer[0] = 0;
}

// Loads a sound bank into the IOP from a disc sector on and waits for it to finish. Returns the
// bank's handle, or 0 when another load or a disc read is under way or the call fails
// (SOUND_BANK_ERROR_RPC_FAILED is then recorded).
s32 LoadSoundBankAtLocation(s32 sector, s32 word1)
{
    // Only one load at a time, and not while the disc is busy.
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy != 0) {
        PRINT_IOP_DEBUG(g_bankLoadInProgressMessage);
        return 0;
    }
    if (SyncDiscRead(DISC_SYNC_POLL) == 1) {
        PRINT_IOP_DEBUG(g_bankLoadCdBusyMessage);
        return 0;
    }
    // Mark the result pending, wait out any call in flight on the bank service, call it and spin
    // until the IOP writes the result.
    g_soundBankLoadResult.result = IOP_RESULT_PENDING;
    g_soundBankLoadArgs[0] = sector;
    g_soundBankLoadArgs[1] = word1;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        PollIopCommands();
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    s32 callResult = CallRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_FUNCTION, REMOTE_CALL_NO_WAIT,
                                       g_soundBankLoadArgs, 2 * sizeof(s32), &g_soundBankLoadResult.result,
                                       sizeof(s32), NULL, NULL);
    if (callResult < 0) {
        PRINT_IOP_DEBUG(g_bankLoadFailureMessages);
        g_soundBankLoadError = SOUND_BANK_ERROR_RPC_FAILED;
        return 0;
    }
    while (g_soundBankLoadResult.result == IOP_RESULT_PENDING) {
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    return g_soundBankLoadResult.result;
}

// Starts loading a sound bank into the IOP from a disc sector on without waiting: records the
// callback and its argument for PollIopCommands to call with the result. It gives up
// with a message when a load or a disc read is already going on.
void StartSoundBankLoad(s32 sector, s32 word1, IopCallbackFn callback, s64 callbackArg)
{
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy != 0) {
        PRINT_IOP_DEBUG(g_bankLoadInProgressMessage);
        return;
    }
    if (SyncDiscRead(DISC_SYNC_POLL) == 1) {
        PRINT_IOP_DEBUG(g_bankLoadCdBusyMessage);
        return;
    }
    g_soundBankLoadResult.result = IOP_RESULT_PENDING;
    g_soundBankLoadArgs[0] = sector;
    g_soundBankLoadArgs[1] = word1;
    g_soundBankLoadCallback.fn = callback;
    g_soundBankLoadCallback.arg = callbackArg;
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        PollIopCommands();
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    g_soundBankLoadBusy = 1;
    CallRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_FUNCTION, REMOTE_CALL_NO_WAIT, g_soundBankLoadArgs,
                      2 * sizeof(s32), &g_soundBankLoadResult.result, sizeof(s32), NULL, NULL);
}

// Tells the IOP the loaded sound banks changed.
void NotifyIopBanksChanged(void)
{
    QueueIopCommand(IOP_CMD_BANKS_CHANGED, 0, NULL, NULL, 0);
}

// Unloads a sound bank by its handle.
void UnloadSoundBank(s32 bank)
{
    QueueIopCommand(IOP_CMD_UNLOAD_BANK, sizeof(bank), &bank, NULL, 0);
}

// Sets a volume channel's volume, in 1/1024ths.
void SetIopVolumeChannel(s32 channel, s32 value)
{
    s32 args[2];
    args[0] = channel;
    args[1] = value;
    QueueIopCommand(IOP_CMD_SET_VOLUME_CHANNEL, sizeof(args), args, NULL, 0);
}

// Returns a volume channel's volume, in 1/1024ths.
s32 GetIopVolumeChannel(s32 channel)
{
    return SendIopCommandAndWait(IOP_CMD_GET_VOLUME_CHANNEL, sizeof(channel), &channel);
}

// Sets the output to mono, or to stereo when mono is 0 (the Speakers option).
void SetIopMonoOutput(s32 mono)
{
    QueueIopCommand(IOP_CMD_SET_MONO_OUTPUT, sizeof(mono), &mono, NULL, 0);
}

// Queues IOP_CMD_STARTUP_0D, part of the sound system's startup (InitSoundSystem).
void QueueIopStartupCommandD(s32 word0, s32 word1)
{
    s32 args[2];
    args[0] = word0;
    args[1] = word1;
    QueueIopCommand(IOP_CMD_STARTUP_0D, sizeof(args), args, NULL, 0);
}

// Sends the configuration of a volume channel, 0 to 3, at the sound system's startup (InitSoundSystem): probably
// the first and the last of the sound chip's 48 voices that its sounds may use.
void QueueIopChannelConfig(s32 channel, s32 firstVoice, s32 lastVoice)
{
    s32 args[3];
    args[0] = channel;
    args[1] = firstVoice;
    args[2] = lastVoice;
    QueueIopCommand(IOP_CMD_CHANNEL_CONFIG, sizeof(args), args, NULL, 0);
}

// Starts a voice playing a sound of a bank, with a volume in 1/1024ths and a pitch in 1524ths of an
// octave. The pan is -1 for the level music, else 0. Returns the voice's handle,
// which the other voice functions take, or 0.
s32 StartSoundVoice(s32 bank, s32 sound, s32 volume, s32 pan, s32 pitch, s32 word5)
{
    s32 args[6];
    args[0] = bank;
    args[1] = sound;
    args[2] = volume;
    args[3] = pan;
    args[4] = pitch;
    args[5] = word5;
    return SendIopCommandAndWait(IOP_CMD_START_VOICE, sizeof(args), args);
}

// Stops a voice.
void StopSoundVoice(s32 voice)
{
    QueueIopCommand(IOP_CMD_STOP_VOICE, sizeof(voice), &voice, NULL, 0);
}

// Pauses a voice; the menus and panels call it when they open, ResumeIopVoice when they close.
void PauseIopVoice(s32 voice)
{
    QueueIopCommand(IOP_CMD_PAUSE_VOICE, sizeof(voice), &voice, NULL, 0);
}

// Resumes a voice paused with PauseIopVoice.
void ResumeIopVoice(s32 voice)
{
    QueueIopCommand(IOP_CMD_RESUME_VOICE, sizeof(voice), &voice, NULL, 0);
}

// Suspends the voices of a mask, until ResumeIopVoices.
void SuspendIopVoices(u32 voiceMask)
{
    QueueIopCommand(IOP_CMD_SUSPEND_VOICES, sizeof(voiceMask), &voiceMask, NULL, 0);
}

// Resumes the voices of a mask, undoing SuspendIopVoices.
void ResumeIopVoices(u32 voiceMask)
{
    QueueIopCommand(IOP_CMD_RESUME_VOICES, sizeof(voiceMask), &voiceMask, NULL, 0);
}

// Whether a voice is still playing.
s32 IsVoiceBusy(s32 voice)
{
    return SendIopCommandAndWait(IOP_CMD_VOICE_BUSY, sizeof(voice), &voice);
}

// Asks whether a voice is still playing without waiting: PollIopCommands calls the callback with
// the reply (0 when the voice has ended) and the argument.
void RequestVoiceCallback(s32 voice, IopCallbackFn callback, u64 callbackArg)
{
    QueueIopCommand(IOP_CMD_VOICE_BUSY, sizeof(voice), &voice, callback, callbackArg);
}

// Whether a sound of a bank loops (goes on until stopped).
s32 TestSoundLoops(s32 bank, s32 sound)
{
    s32 args[2];
    args[0] = bank;
    args[1] = sound;
    return SendIopCommandAndWait(IOP_CMD_SOUND_LOOPS, sizeof(args), args);
}

// Sets a voice's volume, in 1/1024ths, and pan, in degrees (ApplyPlayingSoundVolumePan).
void SetVoiceVolumePan(s32 voice, s32 volume, s32 pan)
{
    s32 args[3];
    args[0] = voice;
    args[1] = volume;
    args[2] = pan;
    QueueIopCommand(IOP_CMD_SET_VOICE_VOLUME_PAN, sizeof(args), args, NULL, 0);
}

// Returns the pitch a sound of a bank plays at by itself.
s32 GetSoundPitchBase(s32 bank, s32 sound)
{
    s32 args[2];
    args[0] = bank;
    args[1] = sound;
    return SendIopCommandAndWait(IOP_CMD_GET_SOUND_PITCH_BASE, sizeof(args), args);
}

// Sets a voice's pitch, a 16-bit value.
void SetVoicePitch(s32 voice, s32 pitch)
{
    s32 args[2];
    args[0] = voice;
    args[1] = pitch;
    QueueIopCommand(IOP_CMD_SET_VOICE_PITCH, sizeof(args), args, NULL, 0);
}

// Fades a voice out over a time in 1/240ths of a second (EndPlayingSound).
void FadeOutSoundVoice(s32 voice, s32 word1, s32 fadeTime, s32 word3)
{
    s32 args[4];
    args[0] = voice;
    args[1] = word1;
    args[2] = fadeTime;
    args[3] = word3;
    QueueIopCommand(IOP_CMD_FADE_OUT_VOICE, sizeof(args), args, NULL, 0);
}

// Sets one of a voice's parameters, which level music reacts to (SetMusicParam).
void SetVoiceParam(s32 voice, s32 index, s32 value)
{
    s32 args[3];
    args[0] = voice;
    args[1] = index;
    args[2] = value;
    QueueIopCommand(IOP_CMD_SET_VOICE_PARAM, sizeof(args), args, NULL, 0);
}

// Reads one of a voice's parameters.
s32 GetVoiceParam(s32 voice, s32 index)
{
    s32 args[2];
    args[0] = voice;
    args[1] = index;
    return SendIopCommandAndWait(IOP_CMD_GET_VOICE_PARAM, sizeof(args), args);
}

// Tells the IOP the sound level, 0 to 127 (sound_level.h).
void SendIopSoundLevel(s32 level)
{
    QueueIopCommand(IOP_CMD_SET_SOUND_LEVEL, sizeof(level), &level, NULL, 0);
}

// Sends one command (id with size bytes of data) to the IOP and waits for the reply, polling the
// other traffic meanwhile, then flushes a waiting command buffer. Returns the reply's result.
s32 SendIopCommandAndWait(s32 id, s32 size, void* data)
{
    // Copy the arguments, wait for any reply in flight, then call and spin until this reply
    // arrives.
    for (s32 i = 0; i < size; i++) {
        g_iopCommandArgs[i] = ((u8*)data)[i];
    }
    while (g_iopReplyBuffer) {
        PollIopCommands();
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    ArmIopReplyBuffer(&g_iopCommandReply.startMarker, 1);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        PollIopCommands();
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    if (size != 0) {
        CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, g_iopCommandArgs, size, &g_iopCommandReply,
                          IOP_COMMAND_REPLY_BYTES, NULL, NULL);
    } else {
        CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, NULL, 0, &g_iopCommandReply,
                          IOP_COMMAND_REPLY_BYTES, NULL, NULL);
    }
    while (!IsIopReplyReady()) {
    }
    s32 result = g_iopCommandReply.result;
    if (g_iopCommandBuffers[g_iopBufferIndex]->count != 0 && g_iopFlushDeferred == 0) {
        FlushIopCommandBuffer();
    }
    return result;
}

// Queues a command for the IOP: with nothing in flight and no data or callback it is sent at once
// as a remote call; otherwise the command and its data go into the current command buffer (waiting
// while it is full), and the callback and its argument into the buffer's callback table.
void QueueIopCommand(s32 id, s32 size, void* data, IopCallbackFn callback, u64 callbackArg)
{
    s32 restoreDeferred = 0;

    // Nothing in flight and nothing to carry: send it alone at once.
    if (g_iopFlushDeferred == 0 && !g_iopReplyBuffer && size == 0 && !callback) {
        ArmIopReplyBuffer(&g_iopCommandReply.startMarker, 1);
        while (IsRemoteCallPending(&g_iopCommandRpc)) {
            PRINT_IOP_DEBUG(g_rpcCollisionMessage);
            PollIopCommands();
            SyncCache(CACHE_WRITE_BACK_DATA);
        }
        CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, NULL, 0, &g_iopCommandReply,
                          IOP_COMMAND_REPLY_BYTES, NULL, NULL);
        return;
    }

    // The command's size in the buffer: a halfword id and a halfword length, then the data, padded
    // to a word.
    s32 paddedSize = size + IOP_COMMAND_HEADER_BYTES;
    s32 waitCount = 0;
    if (paddedSize % 4 != 0) {
        paddedSize += 4 - paddedSize % 4;
    }

    // Wait (polling, deferred flushing allowed again) until the buffer has room and fewer than
    // IOP_BUFFER_MAX_COMMANDS commands, complaining once.
    while (g_iopCommandBuffers[g_iopBufferIndex]->count == IOP_BUFFER_MAX_COMMANDS
           || g_iopCommandSpace[g_iopBufferIndex] < paddedSize) {
        if (g_iopFlushDeferred != 0) {
            g_iopFlushDeferred = 0;
            restoreDeferred = 1;
        }
        PollIopCommands();
        if (waitCount == 1) {
            PRINT_IOP_DEBUG(g_iopBufferFullMessage, g_iopBufferIndex, g_iopCommandBuffers[g_iopBufferIndex]->count);
        }
        waitCount++;
    }
    if (waitCount != 0) {
        PRINT_IOP_DEBUG(g_iopContinueMessage, waitCount);
    }
    if (restoreDeferred != 0) {
        g_iopFlushDeferred = 1;
    }

    // Write the command after the buffer's used bytes, and its callback in the callback table at
    // its index.
    s16* cursor = (s16*)((u8*)g_iopCommandBuffers[g_iopBufferIndex] + IOP_BUFFER_BYTES - g_iopCommandSpace[g_iopBufferIndex]);
    *cursor++ = id;
    *cursor++ = size;
    for (s32 byte = 0; byte < size; byte++) {
        ((u8*)cursor)[byte] = ((u8*)data)[byte];
    }
    g_iopCommandSpace[g_iopBufferIndex] -= paddedSize;
    g_iopCallbackTables[g_iopBufferIndex][g_iopCommandBuffers[g_iopBufferIndex]->count].fn = callback;
    g_iopCallbackTables[g_iopBufferIndex][g_iopCommandBuffers[g_iopBufferIndex]->count].arg = callbackArg;
    CommitQueuedIopCommand();
}

// Counts the command just written into the current command buffer and polls the IOP; the last step
// of queueing a command.
void CommitQueuedIopCommand()
{
    g_iopCommandBuffers[g_iopBufferIndex]->count++;
    PollIopCommands();
}

// Sends the current IOP command buffer (as far as it is filled) as one remote call, expecting its
// replies in the reply table (two marker words around one word per command), then switches to the
// other buffer and empties it.
void FlushIopCommandBuffer(void)
{
    ArmIopReplyBuffer(g_iopReplyTables[g_iopBufferIndex], g_iopCommandBuffers[g_iopBufferIndex]->count);
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        PRINT_IOP_DEBUG(g_rpcCollisionMessage);
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    CallRemoteService(&g_iopCommandRpc, IOP_CMD_RUN_BUFFER, REMOTE_CALL_NO_WAIT,
                      g_iopCommandBuffers[g_iopBufferIndex],
                      IOP_BUFFER_BYTES - g_iopCommandSpace[g_iopBufferIndex],
                      g_iopReplyTables[g_iopBufferIndex],
                      g_iopCommandBuffers[g_iopBufferIndex]->count * sizeof(s32) + 2 * sizeof(s32), NULL, NULL);
    // Fill the other buffer from now on.
    g_iopBufferIndex = g_iopBufferIndex != 1;
    g_iopCommandBuffers[g_iopBufferIndex]->count = 0;
    g_iopCommandSpace[g_iopBufferIndex] = IOP_BUFFER_FREE_BYTES;
}

// Hands the disc to the sound server, which also streams voices from it, once any bank load and read
// have ended; from then on the disc functions below go through it. Returns whether it took over, 0
// when it already had.
s32 EnableIopDiscAccess(s32 word0, s32 word1, s32 word2, s32 word3)
{
    if (g_iopDiscAccess == 1) {
        return 0;
    }
    // Let a sound bank load finish first.
    if (g_soundBankLoadBusy) {
        while (PollIopCommands()) {
        }
    }
    SyncDiscRead(DISC_SYNC_WAIT);
    s32 args[4];
    args[0] = word0;
    args[1] = word1;
    args[2] = word2;
    args[3] = word3;
    g_iopDiscAccess = SendIopCommandAndWait(IOP_CMD_ENABLE_DISC_ACCESS, sizeof(args), args);
    return g_iopDiscAccess;
}

// Stops the IOP's sounds; WaitForIopSoundStop waits for the end.
void StopAllIopSounds()
{
    QueueIopCommand(IOP_CMD_STOP_ALL_SOUNDS, 0, NULL, NULL, 0);
}

// Starts a voice that streams from the disc, from a sector on, with a volume in 1/1024ths, on a
// volume channel; returns the voice's handle. startAwaited is 1 when the game waits for the voice to start
// (StartStreamVoice), 0 when it does not (StartLockedStreamVoice).
#ifdef VERSION_EU
s32 StartStreamedVoice(s32 sector, s32 word1, s32 word2Low, s32 word3Low, s32 volume, s32 word3High,
                       s32 volumeChannel, s32 word5, s32 word6, s32 startAwaited)
{
    StreamedVoiceArgs args;
    args.sector = sector;
    args.word1 = word1;
    args.volumeWord = (volume << 16) | (word2Low & 0xFFFF);
    args.word3 = (word3High << 16) | (word3Low & 0xFFFF);
    args.volumeChannel = volumeChannel;
    args.word5 = word5;
    args.word6 = word6;
    args.startAwaited = startAwaited;
    return SendIopCommandAndWait(IOP_CMD_START_STREAMED_VOICE, sizeof(args), &args);
}
#else
s32 StartStreamedVoice(s32 sector, s32 word1, s32 word2Low, s32 word3Low, s32 volume, s32 word3High,
                       s32 volumeChannel, s32 word5, s32 startAwaited)
{
    StreamedVoiceArgs args;
    args.sector = sector;
    args.word1 = word1;
    args.volumeWord = (volume << 16) | (word2Low & 0xFFFF);
    args.word3 = (word3High << 16) | (word3Low & 0xFFFF);
    args.volumeChannel = volumeChannel;
    args.word5 = word5;
    args.startAwaited = startAwaited;
    return SendIopCommandAndWait(IOP_CMD_START_STREAMED_VOICE, sizeof(args), &args);
}
#endif

// Sends IOP_CMD_STREAM_VOICE_2E for a stream voice that has started, without taking the reply. The game does
// so each time it checks on the voice (CheckStreamVoicePending).
void SendIopStreamVoiceCommand2E(s32 voice)
{
    QueueIopCommand(IOP_CMD_STREAM_VOICE_2E, sizeof(voice), &voice, NULL, 0);
}

// Asks for the callback to be called with the argument once the IOP has answered for a stream just
// started.
void RequestStreamCallback(s32 stream, IopCallbackFn callback, u64 callbackArg)
{
    QueueIopCommand(IOP_CMD_STREAM_CALLBACK, sizeof(stream), &stream, callback, callbackArg);
}

// Waits until the sounds StopAllIopSounds stopped have ended.
void WaitForIopSoundStop(s32 value)
{
    SendIopCommandAndWait(IOP_CMD_WAIT_SOUND_STOP, sizeof(value), &value);
}

// Starts a read of count sectors into a buffer, through the sound server when it holds the disc,
// else straight through the CD/DVD library. Returns 1 when started, 0 when the caller must retry.
s32 StartDiscRead(s32 sector, s32 count, void* buffer, const DiscReadMode* mode)
{
    if (g_iopDiscAccess == 0) {
        return ReadDiscSectors(sector, count, buffer, mode);
    }
    if (SyncDiscRead(DISC_SYNC_POLL) == 1) {
        return 0;
    }
    // The IOP clears the shared packet's busy word when the read is done.
    g_iopSharedPacket.busy = 1;
    g_iopSharedPacket.result = 0;
    struct {
        s32 sector;
        s32 count;
        void* buffer;
    } args;
    args.sector = sector;
    args.count = count;
    args.buffer = buffer;
    QueueIopCommand(IOP_CMD_READ_DISC, sizeof(args), &args, NULL, 0);
    g_discReadPending = 1;
    g_discReadDone = 0;
    return 1;
}

// Waits for the running disc read to end (DISC_SYNC_WAIT), or returns whether one is still running
// (DISC_SYNC_POLL).
s32 SyncDiscRead(s32 mode)
{
    if (g_iopDiscAccess == 0) {
        return SyncDiscNCommand(mode);
    }
    SyncCache(CACHE_WRITE_BACK_DATA);
    g_discReadDone = g_iopSharedPacket.busy == 0;
    if (g_discReadDone == 1) {
        return 0;
    }
    if (mode == DISC_SYNC_POLL) {
        return 1;
    }
    while (g_discReadDone == 0) {
        PollIopCommands();
        SyncCache(CACHE_WRITE_BACK_DATA);
        g_discReadDone = g_iopSharedPacket.busy == 0;
    }
    return 0;
}

// Stops the running read when a stream is closed before its end (CloseBufferedStream).
s32 CloseDiscStream()
{
    if (g_iopDiscAccess == 0) {
        return StopDiscRead();
    }
    QueueIopCommand(IOP_CMD_CLOSE_DISC_STREAM, 0, NULL, NULL, 0);
    return 1;
}

// Returns the error of the last disc read, 0 for none.
s32 GetDiscReadError()
{
    if (g_iopDiscAccess == 0) {
        return GetDiscError();
    }
    return g_iopSharedPacket.result;
}

// Sets a channel to one of the values of g_iopChannel2Values (SendIopChannel2Setting).
void SetIopChannelValue(s32 channel, s32 value)
{
    s32 args[2];
    args[0] = channel;
    args[1] = value;
    QueueIopCommand(IOP_CMD_SET_CHANNEL_VALUE, sizeof(args), args, NULL, 0);
}

// Sets a channel's pair of values (SendIopChannel2Setting).
void SetIopChannelValuePair(s32 channel, s32 first, s32 second)
{
    s32 args[3];
    args[0] = channel;
    args[1] = first;
    args[2] = second;
    QueueIopCommand(IOP_CMD_SET_CHANNEL_VALUE_PAIR, sizeof(args), args, NULL, 0);
}

// Queues IOP_CMD_STARTUP_51, part of the sound system's startup (InitSoundSystem).
void QueueIopStartupCommand51(s32 word0, s32 word1)
{
    s32 args[2];
    args[0] = word0;
    args[1] = word1;
    QueueIopCommand(IOP_CMD_STARTUP_51, sizeof(args), args, NULL, 0);
}

// Opens the ring buffer in the IOP's memory that a movie's audio plays from and returns its address there,
// negative on failure. The game sends it the ring's data blockSize bytes at a time. `size` is the ring's; for PAL's
// audio in channel blocks it is one block's, and channelBytes the size of one channel's slots (0 otherwise).
#ifdef VERSION_EU
s32 OpenIopRing(s32 size, s32 channelBytes, s32 blockSize, s32 word3, s32 word4, s32 word5)
{
    s32 args[6];
    args[0] = size;
    args[1] = channelBytes;
    args[2] = blockSize;
    args[3] = word3;
    args[4] = word4;
    args[5] = word5;
    return SendIopCommandAndWait(IOP_CMD_OPEN_RING, sizeof(args), args);
}
#else
s32 OpenIopRing(s32 size, s32 blockSize, s32 word2, s32 word3, s32 word4)
{
    s32 args[5];
    args[0] = size;
    args[1] = blockSize;
    args[2] = word2;
    args[3] = word3;
    args[4] = word4;
    return SendIopCommandAndWait(IOP_CMD_OPEN_RING, sizeof(args), args);
}
#endif

// Resets the movie audio's ring.
void ResetIopRing(void)
{
    SendIopCommandAndWait(IOP_CMD_RESET_RING, 0, NULL);
}

// Stops the movie's audio.
void StopIopMovieStream(void)
{
    SendIopCommandAndWait(IOP_CMD_STOP_MOVIE_STREAM, 0, NULL);
}

// Starts playing the movie's audio from its ring, once UpdateMovieAudio has filled it. word2 is the ring's address
// again, with a sample rate and channel count of 0; PAL's audio in channel blocks passes 0 and the real two.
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

// Returns the address in the IOP's memory that the movie's audio plays from, in the low 24 bits.
s32 GetIopRingPosition()
{
    return SendIopCommandAndWait(IOP_CMD_GET_RING_POSITION, 0, NULL);
}

#ifdef VERSION_EU
// Tells the IOP where the channel block just sent goes among the channels' slots.
void SendIopRingBlockSlot(s32 blockSize, s32 ringPlace)
{
    s32 args[2];
    args[0] = blockSize;
    args[1] = ringPlace;
    SendIopCommandAndWait(IOP_CMD_SET_RING_BLOCK_SLOT, sizeof(args), args);
}

// Returns how far the IOP has played in one channel's slots, in bytes.
s32 GetIopRingChannelPosition(void)
{
    return SendIopCommandAndWait(IOP_CMD_GET_RING_CHANNEL_POSITION, 0, NULL);
}

#endif

// Converts the speed at which a sound closes in, in miles an hour, to a pitch offset in 1524ths of an
// octave: an octave at the speed of sound.
s32 ConvertSpeedToPitchOffset(s32 speed)
{
    return (speed * PITCH_UNITS_PER_OCTAVE) / SPEED_OF_SOUND_MPH;
}
