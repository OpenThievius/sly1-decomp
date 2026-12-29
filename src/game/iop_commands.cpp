// SPDX-License-Identifier: CC0-1.0
// The game's end of the IOP's sound server: the commands for its voices, volume channels, sound
// banks, streams and disc reads, sent one at a time or gathered in a buffer, and their replies.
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

// The buffers below go to or from the IOP by DMA, past the data cache, which works in whole 64-byte
// lines, so each takes whole lines of its own.
//
// The reply to a single command: the result between two markers the IOP sets to all ones.
struct IopCommandReply {
    s32 startMarker;
    s32 result;
    s32 endMarker;
} __attribute__((aligned(64)));

// The bank load service's reply: IOP_RESULT_PENDING until the IOP writes the bank's handle.
struct IopRpcResult { u32 result; } __attribute__((aligned(64)));

// The packet the IOP shares with the EE, about the disc read it runs, for the EE or for a sound bank.
struct IopSharedPacket {
    s32 busy;           // set by the EE for its read, by the IOP for a bank's; the IOP clears it when the read is done
    u8 reserved[12];
    s32 result;         // the read's error
} __attribute__((aligned(64)));

// The words of IOP_CMD_START_STREAMED_VOICE (StartStreamedVoice).
struct StreamedVoiceArgs {
    s32 sector;         // the stream's first sector
    s32 secondSector;   // the first sector of the right channel's stream, 0 for a single stream
    s32 volumeWord;     // the volume in the high half, the stream's byte offset in its sector in the low
    s32 panWord;        // the pan in the high half, the second stream's byte offset in the low
    s32 volumeChannel;
    s32 queueBehind;    // the voice of a stream to play after, or 0
#ifdef VERSION_EU
    s32 fileTag;        // a number for the file, which the game does not use
#endif
    s32 flags;
};

// The commands the IOP's sound server takes.
enum IopCommandId {
    IOP_CMD_SET_SHARED_PACKET = 0x0,
    IOP_CMD_UNLOAD_BANK = 0x6,
    IOP_CMD_LINK_BANKS = 0x8,
    IOP_CMD_SET_VOLUME_CHANNEL = 0x9,
    IOP_CMD_GET_VOLUME_CHANNEL = 0xA,
    IOP_CMD_SET_MONO_OUTPUT = 0xB,              // the Speakers option
    IOP_CMD_SET_CORE_ROUTING = 0xD,
    IOP_CMD_SET_REVERB_TYPE = 0xE,
    IOP_CMD_SET_REVERB_DEPTH = 0xF,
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
    IOP_CMD_FADE_VOICE = 0x22,
    IOP_CMD_SET_SOUND_LEVEL = 0x27,
    IOP_CMD_GET_VOICE_PARAM = 0x28,
    IOP_CMD_SET_VOICE_PARAM = 0x29,
    IOP_CMD_ENABLE_DISC_ACCESS = 0x2A,
    IOP_CMD_START_STREAMED_VOICE = 0x2C,
    IOP_CMD_PLAY_STREAM_VOICE = 0x2E,
    IOP_CMD_STOP_STREAMS = 0x34,
    IOP_CMD_WAIT_DISC_IDLE = 0x36,
    IOP_CMD_STOP_DISC_READ = 0x37,
    IOP_CMD_READ_DISC = 0x38,
    IOP_CMD_OPEN_RING = 0x3B,
    IOP_CMD_CLOSE_RING = 0x3C,
    IOP_CMD_STOP_RING = 0x3D,
    IOP_CMD_START_RING = 0x3E,
    IOP_CMD_GET_RING_POSITION = 0x40,
    IOP_CMD_RUN_BUFFER = 0x4D,  // a whole command buffer, one reply word per command
    IOP_CMD_SET_CHANNEL_VOICES = 0x4E,
    IOP_CMD_STREAM_CALLBACK = 0x4F,
    IOP_CMD_RESERVE_REVERB_MEMORY = 0x51,
    IOP_CMD_SEND_RING_BLOCK = 0x5A,             // PAL's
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
// What the game takes for an octave in a voice's pitch, whose units are 128ths of a semitone, and the speed
// ConvertSpeedToPitchOffset takes for sound's.
// Bug: an octave is 1536 of them, so each octave asked for falls a tenth of a semitone short.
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
        PrintFormatted("error: sceSifBindRpc in %s, at line %d\n", "989snd.c", line); \
        for (;;) { \
        } \
    }

// The message of a command that has waited for room in the buffer; PAL spells it right.
#ifdef VERSION_EU
#define IOP_CONTINUE_FORMAT "snd_SendIOPCommandNoWait: continuing (%d).\n"
#else
#define IOP_CONTINUE_FORMAT "snd_SendIOPCommandNoWait: continueing (%d).\n"
#endif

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

// Starts without a sound bank load or a callback for one.
static inline void ResetSoundBankLoad(void)
{
    g_soundBankLoadBusy = 0;
    g_soundBankLoadCallback.fn = NULL;
    g_soundBankLoadCallback.arg = 0;
    g_soundBankLoadResult.result = 0;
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
    ResetSoundBankLoad();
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
    s32 spin;       // the wait's counter, and at the end the packet's address

    SetUpCommandBuffers();
    InitRemoteCalls(0);
    do {
        REQUIRE_RPC_BIND(BindRemoteService(&g_iopCommandRpc, IOP_COMMAND_SERVICE_ID, REMOTE_CALL_WAIT) >= 0,
                         COMMAND_BIND_LINE);
        for (spin = RPC_BIND_RETRY_SPINS; --spin != -1;) {
        }
    } while (g_iopCommandRpc.server == 0);
    ResetSoundBankLoad();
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

// Calls back for each command of the buffer sent last, the one not being filled. The single command's branch is
// never taken.
// Bug: the reply to a command sent at once also comes here, and runs that buffer's callbacks a second time.
static inline void RunIopReplyCallbacks(void)
{
    if (g_iopReplyCallbackPending != 0) {
        if (g_iopReplyCallback) {
            g_iopReplyCallback(g_iopCommandReply.result, g_iopReplyCallbackArg);
        }
        g_iopReplyCallback = NULL;
        g_iopReplyCallbackPending = 0;
    } else {
        s32 sent = g_iopBufferIndex != 1;   // the other buffer
        for (s32 i = 0; i < g_iopCommandBuffers[sent]->count; i++) {
            if (g_iopCallbackTables[sent][i].fn) {
                g_iopCallbackTables[sent][i].fn(g_iopReplyTables[sent][i + 1], g_iopCallbackTables[sent][i].arg);
            }
        }
    }
}

// Ends the sound bank load under way if its result is in: calls its callback and lets the next load start.
static inline void FinishSoundBankLoad(void)
{
    SyncCache(CACHE_WRITE_BACK_DATA);
    u32 result = g_soundBankLoadResult.result;
    if (result != IOP_RESULT_PENDING) {
        if (g_soundBankLoadCallback.fn) {
            u64 callbackArg = g_soundBankLoadCallback.arg;
            IopCallbackFn callback = g_soundBankLoadCallback.fn;
            g_soundBankLoadCallback.fn = NULL;
            g_soundBankLoadCallback.arg = 0;
            callback(result, callbackArg);
        }
        g_soundBankLoadResult.result = 0;
        g_soundBankLoadBusy = 0;
    }
}

// Ends the disc read under way through the IOP if it is done, calling its callback.
static inline void FinishDiscRead(void)
{
    SyncDiscRead(DISC_SYNC_POLL);
    if (g_discReadDone != 0) {
        g_discReadPending = 0;
        IopNotifyFn callback = g_discReadDoneCallback;
        g_discReadDone = 0;
        if (callback) {
            callback(1);
        }
    }
}

// Services the IOP traffic and returns 1 while a reply or a sound bank load is still outstanding: calls back for
// what has arrived, and sends the buffer being filled once nothing is in flight, unless flushing is deferred.
s32 PollIopCommands(void)
{
    if (g_iopReplyBuffer && IsIopReplyReady()) {
        RunIopReplyCallbacks();
    }
    if (g_soundBankLoadBusy != 0) {
        FinishSoundBankLoad();
    }
    if (!g_iopReplyBuffer && g_iopCommandBuffers[g_iopBufferIndex]->count != 0 && g_iopFlushDeferred == 0) {
        FlushIopCommandBuffer();
    }
    if (g_discReadPending != 0) {
        FinishDiscRead();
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
    PRINT_IOP_DEBUG("989snd.c: Sif says RPC isn't busy, but we still don't have returns from the IOP!\n");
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

// The messages of the library's bank loads. The game only loads banks by their place on the disc (ByLoc): the
// messages of the other loads are unused. g_rpcCollisionMessage is for any call that has to wait.
extern const char g_bankLoadInProgressMessage[] = "snd_BankLoad: Load already in progress!\n";
extern const char g_rpcCollisionMessage[] = "989snd.c: RPC collision!\n";
extern const char g_bankLoadFailedMessage[] = "989snd.c: RPC call has failed inside snd_BankLoad\n";
extern const char g_bankLoadCbInProgressMessage[] = "snd_BankLoad_CB: Load already in progress!\n";
extern const char g_bankLoadByLocInProgressMessage[] = "snd_BankLoadByLoc: Load already in progress!\n";
extern const char g_bankLoadByLocCdBusyMessage[] = "snd_BankLoadByLoc: CD BUSY!\n";
extern const char g_bankLoadByLocFailedMessage[] = "989snd.c: RPC call has failed inside snd_BankLoadByLoc\n";
extern const char g_bankLoadFromEeInProgressMessage[] = "snd_BankLoadFromEE: Load already in progress!\n";
#ifndef VERSION_EU
extern const char g_bankLoadFromEeCdBusyMessage[] = "snd_BankLoadFromEE: CD BUSY!\n";
#endif
extern const char g_bankLoadFromEeFailedMessage[] = "989snd.c: RPC call has failed inside snd_BankLoadFromEE\n";
extern const char g_bankLoadFromEeCbInProgressMessage[] = "snd_BankLoadFromEE_CB: Load already in progress!\n";
#ifndef VERSION_EU
extern const char g_bankLoadFromEeCbCdBusyMessage[] = "snd_BankLoadFromEE_CB: CD BUSY!\n";
#endif
extern const char g_bankLoadFromIopInProgressMessage[] = "snd_BankLoadFromIOP: Load already in progress!\n";
#ifndef VERSION_EU
extern const char g_bankLoadFromIopCdBusyMessage[] = "snd_BankLoadFromIOP: CD BUSY!\n";
#endif
extern const char g_bankLoadFromIopFailedMessage[] = "989snd.c: RPC call has failed inside snd_BankLoadFromIOP\n";
extern const char g_bankLoadFromIopCbInProgressMessage[] = "snd_BankLoadFromIOP_CB: Load already in progress!\n";
#ifndef VERSION_EU
extern const char g_bankLoadFromIopCbCdBusyMessage[] = "snd_BankLoadFromIOP_CB: CD BUSY!\n";
#else
// Only PAL's library has loads of MMD files.
extern const char g_mmdLoadInProgressMessage[] = "snd_MMDLoad: Load already in progress!\n";
extern const char g_mmdLoadCbInProgressMessage[] = "snd_MMDLoad_CB: Load already in progress!\n";
extern const char g_mmdLoadByLocInProgressMessage[] = "snd_MMDLoadByLoc: Load already in progress!\n";
extern const char g_mmdLoadByLocCdBusyMessage[] = "snd_MMDLoadByLoc: CD BUSY!\n";
extern const char g_mmdLoadByLocCbInProgressMessage[] = "snd_MMDLoadByLoc_CB: Load already in progress!\n";
extern const char g_mmdLoadByLocCbCdBusyMessage[] = "snd_MMDLoadByLoc_CB: CD BUSY!\n";
#endif

// One turn of waiting for a service's call in flight to end: serves the IOP's other traffic.
static inline void ServeIopDuringCall(void)
{
    PRINT_IOP_DEBUG(g_rpcCollisionMessage);
    PollIopCommands();
    SyncCache(CACHE_WRITE_BACK_DATA);
}

// Waits for the bank load service's call in flight to end.
static inline void WaitForBankLoadCall(void)
{
    while (IsRemoteCallPending(&g_iopBankLoadRpc)) {
        ServeIopDuringCall();
    }
}

// Prepares the call that loads a sound bank, its result pending until the IOP writes it.
static inline void PrepareSoundBankLoad(s32 sector, s32 offset)
{
    g_soundBankLoadResult.result = IOP_RESULT_PENDING;
    g_soundBankLoadArgs[0] = sector;
    g_soundBankLoadArgs[1] = offset;
}

// Calls the bank load service with what PrepareSoundBankLoad prepared. Returns a negative number if the call fails.
static inline s32 CallSoundBankLoad(void)
{
    return CallRemoteService(&g_iopBankLoadRpc, IOP_BANK_LOAD_FUNCTION, REMOTE_CALL_NO_WAIT, g_soundBankLoadArgs,
                             2 * sizeof(s32), &g_soundBankLoadResult.result, sizeof(s32), NULL, NULL);
}

// Loads the sound bank `offset` bytes after the start of a disc sector into the IOP and waits for it to finish.
// Returns the bank's handle, or 0 when another load or a disc read is under way or the call fails
// (SOUND_BANK_ERROR_RPC_FAILED is then recorded).
s32 LoadSoundBankAtLocation(s32 sector, s32 offset)
{
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy != 0) {
        PRINT_IOP_DEBUG(g_bankLoadByLocInProgressMessage);
        return 0;
    }
    if (SyncDiscRead(DISC_SYNC_POLL) == 1) {
        PRINT_IOP_DEBUG(g_bankLoadByLocCdBusyMessage);
        return 0;
    }
    PrepareSoundBankLoad(sector, offset);
    WaitForBankLoadCall();
    if (CallSoundBankLoad() < 0) {
        PRINT_IOP_DEBUG(g_bankLoadByLocFailedMessage);
        g_soundBankLoadError = SOUND_BANK_ERROR_RPC_FAILED;
        return 0;
    }
    while (g_soundBankLoadResult.result == IOP_RESULT_PENDING) {
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    return g_soundBankLoadResult.result;
}

// Starts loading a sound bank into the IOP, as LoadSoundBankAtLocation, without waiting: PollIopCommands calls the
// callback with the bank's handle and callbackArg. Gives up with a message when another load or a disc read is
// under way.
void StartSoundBankLoad(s32 sector, s32 offset, IopCallbackFn callback, s64 callbackArg)
{
    g_soundBankLoadError = 0;
    if (g_soundBankLoadBusy != 0) {
        PRINT_IOP_DEBUG(g_bankLoadByLocInProgressMessage);
        return;
    }
    if (SyncDiscRead(DISC_SYNC_POLL) == 1) {
        PRINT_IOP_DEBUG(g_bankLoadByLocCdBusyMessage);
        return;
    }
    PrepareSoundBankLoad(sector, offset);
    g_soundBankLoadCallback.fn = callback;
    g_soundBankLoadCallback.arg = callbackArg;
    WaitForBankLoadCall();
    g_soundBankLoadBusy = 1;
    CallSoundBankLoad();
}

// Has the IOP connect the loaded music banks to their sequences, without which their music does not start. Sent after a
// bank's load, and after a bank of sound effects is unloaded.
void LinkIopSoundBanks(void)
{
    QueueIopCommand(IOP_CMD_LINK_BANKS, 0, NULL, NULL, 0);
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

// Sets the output to mono, or to stereo when mono is 0 (the Speakers option). In stereo a sound behind the listener has
// one of its two sides inverted, which a surround decoder plays at the back.
void SetIopMonoOutput(s32 mono)
{
    QueueIopCommand(IOP_CMD_SET_MONO_OUTPUT, sizeof(mono), &mono, NULL, 0);
}

// Sets how the sound chip's two cores share the work. splitChannels gives the music channel the first core's voices
// and the others the second's; 0 gives every channel all voices. Either undoes SetIopChannelVoices. firstCoreReverb
// has the first core's sounds go through the second core's reverb too.
void SetIopCoreRouting(s32 splitChannels, s32 firstCoreReverb)
{
    s32 args[2];
    args[0] = splitChannels;
    args[1] = firstCoreReverb;
    QueueIopCommand(IOP_CMD_SET_CORE_ROUTING, sizeof(args), args, NULL, 0);
}

// Sets the first and the last of the sound chip's 48 voices that the sounds of a volume channel, 0 to 3, may use. The
// chip's first core has the voices 0 to 23, its second the rest.
void SetIopChannelVoices(s32 channel, s32 firstVoice, s32 lastVoice)
{
    s32 args[3];
    args[0] = channel;
    args[1] = firstVoice;
    args[2] = lastVoice;
    QueueIopCommand(IOP_CMD_SET_CHANNEL_VOICES, sizeof(args), args, NULL, 0);
}

// Starts a voice playing a sound of a bank, with a volume in 1/1024ths and a pitch in 128ths of a semitone above
// the sound's own. The pan is -1 for the level music, else 0. pitchBend, -0x8000 to 0x7FFF, bends the pitch as far as
// the sound allows; the game never does. Returns the voice's handle, which the other voice functions take, or 0.
s32 StartSoundVoice(s32 bank, s32 sound, s32 volume, s32 pan, s32 pitch, s32 pitchBend)
{
    s32 args[6];
    args[0] = bank;
    args[1] = sound;
    args[2] = volume;
    args[3] = pan;
    args[4] = pitch;
    args[5] = pitchBend;
    return SendIopCommandAndWait(IOP_CMD_START_VOICE, sizeof(args), args);
}

// Stops a voice.
void StopSoundVoice(s32 voice)
{
    QueueIopCommand(IOP_CMD_STOP_VOICE, sizeof(voice), &voice, NULL, 0);
}

// Pauses a voice until ResumeIopVoice: the level music, the stream voice or the Binocucom's zoom loop.
void PauseIopVoice(s32 voice)
{
    QueueIopCommand(IOP_CMD_PAUSE_VOICE, sizeof(voice), &voice, NULL, 0);
}

// Resumes a voice paused with PauseIopVoice.
void ResumeIopVoice(s32 voice)
{
    QueueIopCommand(IOP_CMD_RESUME_VOICE, sizeof(voice), &voice, NULL, 0);
}

// Suspends the voices of the volume channels in a mask (bit 0 for channel 0), until ResumeIopVoices.
void SuspendIopVoices(u32 channelMask)
{
    QueueIopCommand(IOP_CMD_SUSPEND_VOICES, sizeof(channelMask), &channelMask, NULL, 0);
}

// Resumes the voices of the volume channels in a mask, undoing SuspendIopVoices, and PauseIopVoice too; it also starts
// streams that are cued.
void ResumeIopVoices(u32 channelMask)
{
    QueueIopCommand(IOP_CMD_RESUME_VOICES, sizeof(channelMask), &channelMask, NULL, 0);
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

// Returns the pitch a sound of a bank plays at by itself, as SetVoicePitch takes it: 7680, note 60, for every sound
// effect.
s32 GetSoundPitchBase(s32 bank, s32 sound)
{
    s32 args[2];
    args[0] = bank;
    args[1] = sound;
    return SendIopCommandAndWait(IOP_CMD_GET_SOUND_PITCH_BASE, sizeof(args), args);
}

// Sets a voice's pitch: a note times 128, and 128ths of a semitone. The sound server keeps the note in 8 bits, so from
// 0x4000 on the pitch wraps to far below, though the game lets it go up to 0x7FFF (SetSoundPitch).
void SetVoicePitch(s32 voice, s32 pitch)
{
    s32 args[2];
    args[0] = voice;
    args[1] = pitch;
    QueueIopCommand(IOP_CMD_SET_VOICE_PITCH, sizeof(args), args, NULL, 0);
}

// Fades a voice to a volume, in 1/1024ths; VOICE_FADE_OUT_AND_STOP fades it to silence and ends it (EndPlayingSound).
// `mode` is VOICE_FADE_FROM_PRESENT_VOLUME. The time is in 1/240ths of a second, but the sound server rounds the volume
// down at every step, so a sound effect fades out in a tenth to a half of it.
void FadeSoundVoice(s32 voice, s32 volume, s32 fadeTime, s32 mode)
{
    s32 args[4];
    args[0] = voice;
    args[1] = volume;
    args[2] = fadeTime;
    args[3] = mode;
    QueueIopCommand(IOP_CMD_FADE_VOICE, sizeof(args), args, NULL, 0);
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

// Waits for the command service's call in flight to end.
static inline void WaitForCommandCall(void)
{
    while (IsRemoteCallPending(&g_iopCommandRpc)) {
        ServeIopDuringCall();
    }
}

// Calls the command service with a single command, whose reply goes to g_iopCommandReply.
static inline void CallIopCommand(s32 id, s32 size, void* data)
{
    CallRemoteService(&g_iopCommandRpc, id, REMOTE_CALL_NO_WAIT, data, size, &g_iopCommandReply,
                      IOP_COMMAND_REPLY_BYTES, NULL, NULL);
}

// Waits for the traffic in flight, polling it, then sends one command (id with size bytes of data) to the IOP and waits
// for its reply, then flushes a waiting command buffer. Returns the reply's result.
s32 SendIopCommandAndWait(s32 id, s32 size, void* data)
{
    for (s32 i = 0; i < size; i++) {
        g_iopCommandArgs[i] = ((u8*)data)[i];
    }
    while (g_iopReplyBuffer) {
        PollIopCommands();
        SyncCache(CACHE_WRITE_BACK_DATA);
    }
    ArmIopReplyBuffer(&g_iopCommandReply.startMarker, 1);
    WaitForCommandCall();
    if (size != 0) {
        CallIopCommand(id, size, g_iopCommandArgs);
    } else {
        CallIopCommand(id, 0, NULL);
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

    if (g_iopFlushDeferred == 0 && !g_iopReplyBuffer && size == 0 && !callback) {
        ArmIopReplyBuffer(&g_iopCommandReply.startMarker, 1);
        WaitForCommandCall();
        CallIopCommand(id, 0, NULL);
        return;
    }

    // The command's size in the buffer: its header, then the data, padded to a word
    s32 paddedSize = size + IOP_COMMAND_HEADER_BYTES;
    s32 waitCount = 0;
    if (paddedSize % 4 != 0) {
        paddedSize += 4 - paddedSize % 4;
    }

    // Wait until the buffer has room, polling with flushing allowed and complaining once
    while (g_iopCommandBuffers[g_iopBufferIndex]->count == IOP_BUFFER_MAX_COMMANDS
           || g_iopCommandSpace[g_iopBufferIndex] < paddedSize) {
        if (g_iopFlushDeferred != 0) {
            g_iopFlushDeferred = 0;
            restoreDeferred = 1;
        }
        PollIopCommands();
        if (waitCount == 1) {
            PRINT_IOP_DEBUG("snd_SendIOPCommandNoWait: BUFFER %d FULL(%d)! "
                            "Sound stalled waiting for IOP comands to finish!\n",
                            g_iopBufferIndex, g_iopCommandBuffers[g_iopBufferIndex]->count);
        }
        waitCount++;
    }
    if (waitCount != 0) {
        PRINT_IOP_DEBUG(IOP_CONTINUE_FORMAT, waitCount);
    }
    if (restoreDeferred != 0) {
        g_iopFlushDeferred = 1;
    }

    // Write the command after the buffer's used bytes, and its callback in the buffer's callback table
    s16* cursor = (s16*)((u8*)g_iopCommandBuffers[g_iopBufferIndex] + IOP_BUFFER_BYTES
                         - g_iopCommandSpace[g_iopBufferIndex]);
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
// have ended; from then on the disc functions below go through it. streamCount is how many streams it can play at
// once, bufferSize the bytes of a stream's buffer, and driveSpeed the speed it reads at (DiscReadMode::speed).
// allowDataReads has it set a buffer aside for StartDiscRead's reads, which fail without one.
// Returns whether it took over, 0 when it already had.
s32 EnableIopDiscAccess(s32 streamCount, s32 bufferSize, s32 driveSpeed, s32 allowDataReads)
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
    args[0] = streamCount;
    args[1] = bufferSize;
    args[2] = driveSpeed;
    args[3] = allowDataReads;
    g_iopDiscAccess = SendIopCommandAndWait(IOP_CMD_ENABLE_DISC_ACCESS, sizeof(args), args);
    return g_iopDiscAccess;
}

// Stops all streams from the disc. The sound server holds up the commands behind this one until they have ended.
void StopIopStreams()
{
    QueueIopCommand(IOP_CMD_STOP_STREAMS, 0, NULL, NULL, 0);
}

// Starts a voice that streams a file from the disc, `offset` bytes after the start of a sector, with a volume in
// 1/1024ths, on a volume channel, with a pan in degrees; returns the voice's handle, or 0. With secondSector it plays
// two files, one on the left and one on the right, which takes a server set up for more than one stream
// (EnableIopDiscAccess). With queueBehind, a stream voice, the file plays after that voice's own instead, and the
// result is 1. Of the flags the game only gives STREAM_VOICE_CUED.
#ifdef VERSION_EU
s32 StartStreamedVoice(s32 sector, s32 secondSector, s32 offset, s32 secondOffset, s32 volume, s32 pan,
                       s32 volumeChannel, s32 queueBehind, s32 fileTag, s32 flags)
{
    StreamedVoiceArgs args;
    args.sector = sector;
    args.secondSector = secondSector;
    args.volumeWord = (volume << 16) | (offset & 0xFFFF);
    args.panWord = (pan << 16) | (secondOffset & 0xFFFF);
    args.volumeChannel = volumeChannel;
    args.queueBehind = queueBehind;
    args.fileTag = fileTag;
    args.flags = flags;
    return SendIopCommandAndWait(IOP_CMD_START_STREAMED_VOICE, sizeof(args), &args);
}
#else
s32 StartStreamedVoice(s32 sector, s32 secondSector, s32 offset, s32 secondOffset, s32 volume, s32 pan,
                       s32 volumeChannel, s32 queueBehind, s32 flags)
{
    StreamedVoiceArgs args;
    args.sector = sector;
    args.secondSector = secondSector;
    args.volumeWord = (volume << 16) | (offset & 0xFFFF);
    args.panWord = (pan << 16) | (secondOffset & 0xFFFF);
    args.volumeChannel = volumeChannel;
    args.queueBehind = queueBehind;
    args.flags = flags;
    return SendIopCommandAndWait(IOP_CMD_START_STREAMED_VOICE, sizeof(args), &args);
}
#endif

// Starts a cued stream voice playing (StartStreamedVoice), or has it play as soon as it has loaded. It does nothing to
// one that plays, so the game sends this each time it checks on the voice (CheckStreamVoicePending).
void PlayIopStreamVoice(s32 voice)
{
    QueueIopCommand(IOP_CMD_PLAY_STREAM_VOICE, sizeof(voice), &voice, NULL, 0);
}

// Asks whether a stream just started has loaded, and has the callback called with the answer (1 when it has, 0 when it
// has not yet, -1 when there is no such stream) and the argument.
void RequestStreamCallback(s32 stream, IopCallbackFn callback, u64 callbackArg)
{
    QueueIopCommand(IOP_CMD_STREAM_CALLBACK, sizeof(stream), &stream, callback, callbackArg);
}

// Waits until the sound server has no disc read under way or waiting. With `wait` 0 it would only ask.
void WaitForIopDiscIdle(s32 wait)
{
    SendIopCommandAndWait(IOP_CMD_WAIT_DISC_IDLE, sizeof(wait), &wait);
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
    QueueIopCommand(IOP_CMD_STOP_DISC_READ, 0, NULL, NULL, 0);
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

// Sets the type of reverb of the sound chip's cores in coreMask (1 the first, 2 the second), one of g_reverbTypes
// (SendReverb).
void SetIopReverbType(s32 coreMask, s32 type)
{
    s32 args[2];
    args[0] = coreMask;
    args[1] = type;
    QueueIopCommand(IOP_CMD_SET_REVERB_TYPE, sizeof(args), args, NULL, 0);
}

// Sets the depth of the reverb of the cores in coreMask, left and right (SendReverb).
void SetIopReverbDepth(s32 coreMask, s32 left, s32 right)
{
    s32 args[3];
    args[0] = coreMask;
    args[1] = left;
    args[2] = right;
    QueueIopCommand(IOP_CMD_SET_REVERB_DEPTH, sizeof(args), args, NULL, 0);
}

// Sets sound memory aside for the reverb of the cores in coreMask, enough for the type given (SetIopReverbType). Any
// type that needs no more can then be set without looking for memory.
void ReserveIopReverbMemory(s32 coreMask, s32 type)
{
    s32 args[2];
    args[0] = coreMask;
    args[1] = type;
    QueueIopCommand(IOP_CMD_RESERVE_REVERB_MEMORY, sizeof(args), args, NULL, 0);
}

// Opens the ring buffer of `size` bytes in the IOP's memory that a movie's audio plays from and returns its address
// there. The audio plays with a volume in 1/1024ths and a pan in degrees, on a volume channel. The format is
// MOVIE_RING_PCM or PAL's MOVIE_RING_ADPCM; the latter's buffer only takes one block at a time on its way to the sound
// chip's memory, where each channel has a ring of channelBytes.
// Bug: a ring that does not open goes unnoticed. The sound server then answers 0, while the callers look for a negative
// number, so the movie's audio is written over the IOP's memory from address 0 on.
#ifdef VERSION_EU
s32 OpenIopRing(s32 size, s32 channelBytes, s32 volume, s32 pan, s32 volumeChannel, s32 format)
{
    s32 args[6];
    args[0] = size;
    args[1] = channelBytes;
    args[2] = volume;
    args[3] = pan;
    args[4] = volumeChannel;
    args[5] = format;
    return SendIopCommandAndWait(IOP_CMD_OPEN_RING, sizeof(args), args);
}
#else
s32 OpenIopRing(s32 size, s32 volume, s32 pan, s32 volumeChannel, s32 format)
{
    s32 args[5];
    args[0] = size;
    args[1] = volume;
    args[2] = pan;
    args[3] = volumeChannel;
    args[4] = format;
    return SendIopCommandAndWait(IOP_CMD_OPEN_RING, sizeof(args), args);
}
#endif

// Stops the movie's audio, whose ring stays open.
void StopIopRing(void)
{
    SendIopCommandAndWait(IOP_CMD_STOP_RING, 0, NULL);
}

// Stops the movie's audio and closes its ring.
void CloseIopRing(void)
{
    SendIopCommandAndWait(IOP_CMD_CLOSE_RING, 0, NULL);
}

// Starts playing the movie's audio from its ring, once UpdateMovieAudio has filled it. PCM plays from startAddress on
// and takes no sample rate or channel count; PAL's ADPCM takes those two and no address.
void StartIopRing(s32 ringBase, s32 capacity, s32 startAddress, s32 sampleRate, s32 channels)
{
    s32 args[5];
    args[0] = ringBase;
    args[1] = capacity;
    args[2] = startAddress;
    args[3] = sampleRate;
    args[4] = channels;
    SendIopCommandAndWait(IOP_CMD_START_RING, sizeof(args), args);
}

// Returns the address in the IOP's memory that the movie's audio plays from, in the low 24 bits.
s32 GetIopRingPosition()
{
    return SendIopCommandAndWait(IOP_CMD_GET_RING_POSITION, 0, NULL);
}

#ifdef VERSION_EU
// Has the IOP copy the channel block just sent to it into the sound chip's memory, ringPlace bytes into the channels'
// slots, and waits for it.
void SendIopRingBlock(s32 blockSize, s32 ringPlace)
{
    s32 args[2];
    args[0] = blockSize;
    args[1] = ringPlace;
    SendIopCommandAndWait(IOP_CMD_SEND_RING_BLOCK, sizeof(args), args);
}

// Returns how far the IOP has played in one channel's slots, in bytes.
s32 GetIopRingChannelPosition(void)
{
    return SendIopCommandAndWait(IOP_CMD_GET_RING_CHANNEL_POSITION, 0, NULL);
}

#endif

// Converts the speed at which a sound closes in, in miles an hour, to a pitch offset in 128ths of a semitone:
// PITCH_UNITS_PER_OCTAVE at the speed of sound.
s32 ConvertSpeedToPitchOffset(s32 speed)
{
    return (speed * PITCH_UNITS_PER_OCTAVE) / SPEED_OF_SOUND_MPH;
}
