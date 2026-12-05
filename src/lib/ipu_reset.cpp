// SPDX-License-Identifier: CC0-1.0
// The IPU library's initialisation, from 0x211B40 to 0x211DE0, built whole (config/us/files.tsv):
// the start of the transfer to the IPU (StartIpuInputForReset, a copy of src/lib/ipu_transfer.cpp's
// StartIpuInputTransfer for channel 4, so a helper each file has of its own) and the reset of the IPU
// with its default quantiser matrices and colour table (ResetIpu, which the MPEG library's
// initialisation calls). Its .data is the library's identification string, the matrices and the
// table. Its start is chosen: the two copies of the helper put a boundary at 0x211AD8 or here, and
// the helper opening the file, as StartIpuOutputTransfer opens the file before, puts it here. Its end is
// the frame-information object at 0x211DE0. Written for this
// project from retail's code.
#include "common.h"
#include "asm_functions.h"
#include "ee_registers.h"

struct IpuQuadword { u64 lo; u64 hi; } __attribute__((aligned(16)));

extern "C" s32 DisableInterrupts(void);
extern "C" s32 EnableInterrupts(void);

// The library's identification string, 16 characters without a terminator.
char g_ipuLibraryVersion[16] = { 'P', 's', 'I', 'I', 'l', 'i', 'b', 'i', 'p', 'u', ' ', ' ', '2', '4', '0', '0' };

// The default quantiser matrices: intra, then one row of the non-intra (all 16), sent four times.
volatile IpuQuadword g_ipuQuantiserMatrices[5] = {
    { 0x1616131013101008ULL, 0x1B1A181A16161616ULL },
    { 0x1B1B1A1A1A1A1B1BULL, 0x1D2222221D1D1D1BULL },
    { 0x20201D1D1B1B1D1DULL, 0x2223232526252222ULL },
    { 0x3030282828262623ULL, 0x5345453A38382E2EULL },
    { 0x1010101010101010ULL, 0x1010101010101010ULL },
};

// The colour table the reset loads.
IpuQuadword g_ipuColourTable[2] = {
    { 0x03E0084204210000ULL, 0x1CE718C614A51084ULL },
    { 0x7C00294A2529001FULL, 0x39CE7FFF35AD318CULL },
};

// The IPU initialisation's own copy of StartIpuInputTransfer: writes channel 4's (into the IPU)
// control register with every DMA channel suspended.
void StartIpuInputForReset(u32 control)
{
    DisableInterrupts();
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) | DMA_ENABLE_SUSPEND;
    EE_REGISTER(DMA_TO_IPU_CHCR) = control;
    EE_REGISTER(DMA_ENABLEW) = EE_REGISTER(DMA_ENABLER) & ~DMA_ENABLE_SUSPEND;
    EnableInterrupts();
}

// Waits while the IPU runs a command (IPU_CTRL's BUSY bit is its sign).
static inline void WaitIpuIdle(void)
{
    while ((s32)EE_REGISTER(IPU_CTRL) < 0) {
    }
}

// Sends the IPU a command and waits for it to finish.
static inline void RunIpuCommand(u32 command)
{
    EE_REGISTER(IPU_CMD) = command;
    WaitIpuIdle();
}

// Resets the IPU and clears its input FIFO.
static inline void ResetIpuAndClearInput(void)
{
    EE_REGISTER(IPU_CTRL) = IPU_CTRL_RST;
    WaitIpuIdle();
    RunIpuCommand(IPU_COMMAND_BCLR);
}

// Queues a quadword in the IPU's input FIFO.
#define IPU_FIFO_WRITE(quadword) (*(volatile u128*)IPU_IN_FIFO = (quadword))

// Resets the IPU and loads its default quantiser matrices and colour table (InitMpegLibrary calls
// it).
void ResetIpu(void)
{
    StartIpuInputForReset(DMA_CHCR_FROM_MEMORY);
    ResetIpuAndClearInput();
    // SETIQ: the intra matrix (four quadwords), then the non-intra one (all 16s:
    // one row sent four times; a loop over the four is not unrolled and changes the code).
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[0]);
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[1]);
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[2]);
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[3]);
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[4]);
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[4]);
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[4]);
    IPU_FIFO_WRITE(*(volatile u128*)&g_ipuQuantiserMatrices[4]);
    RunIpuCommand(IPU_COMMAND_SETIQ);
    RunIpuCommand(IPU_COMMAND_SETIQ | IPU_SETIQ_NON_INTRA);
    // SETVQ: the colour table; SETTH: both thresholds 0; then a last reset and clear.
    IPU_FIFO_WRITE(*(u128*)&g_ipuColourTable[0]);
    IPU_FIFO_WRITE(*(u128*)&g_ipuColourTable[1]);
    RunIpuCommand(IPU_COMMAND_SETVQ);
    RunIpuCommand(IPU_COMMAND_SETTH);
    ResetIpuAndClearInput();
}
