// SPDX-License-Identifier: CC0-1.0
// The EE's hardware registers, from the public EE documentation: the IPU, the DMA controller and its
// channels, the GIF and VIF1, with the codes and tags they take, and the address segments.
#ifndef EE_REGISTERS_H
#define EE_REGISTERS_H

#include "common.h"

// A register's contents at an address.
#define EE_REGISTER(address) (*(volatile u32*)(address))

// The IPU's registers.
#define IPU_CMD 0x10002000          // a write sends a command; a read gives its result (negative while busy)
#define IPU_CTRL 0x10002010         // the control and status register
#define IPU_BP 0x10002020           // the bit stream's position (its low 7 bits: the bit within the FIFO)
#define IPU_TOP 0x10002030          // the next 32 bits of the stream (negative while not yet valid)
#define IPU_IN_FIFO 0x10007010      // the input FIFO: a 128-bit write queues a quadword of stream

// IPU_BP's fields.
#define IPU_BP_BP 0x7F                      // the bit offset in the current quadword
#define IPU_BP_IFC_SHIFT 8                  // bits 8-11: the quadwords queued in the input FIFO
#define IPU_BP_IFC_MASK 0xF
#define IPU_BP_FP_SHIFT 16                  // bits 16-17: the quadwords held in the bit decoder
#define IPU_BP_FP_MASK 3

// IPU_CTRL's fields.
#define IPU_CTRL_OFC 0xF0                   // the quadwords waiting in the output FIFO
#define IPU_CTRL_ECD 0x4000                 // an error code was detected
#define IPU_CTRL_IDP_SHIFT 16               // bits 16-17: the intra DC precision
#define IPU_CTRL_IVF_SHIFT 20               // bit 20: the intra VLC format
#define IPU_CTRL_AS_SHIFT 21                // bit 21: the alternate scan
#define IPU_CTRL_QST_SHIFT 22               // bit 22: the quantizer scale type
#define IPU_CTRL_MP1_SHIFT 23               // bit 23: MPEG-1 bit stream
#define IPU_CTRL_PCT_SHIFT 24               // bits 24-26: the picture coding type
#define IPU_CTRL_RST 0x40000000             // a write resets the IPU
#define IPU_CTRL_BUSY 0x80000000            // a command is running

// The IPU's commands: the code in bits 28-31, the operands below it.
#define IPU_COMMAND_BCLR 0x00000000         // clear the input FIFO
#define IPU_COMMAND_BDEC 0x20000000         // decode a macroblock's blocks
#define IPU_COMMAND_VDEC 0x30000000         // decode a variable-length code
#define IPU_COMMAND_FDEC 0x40000000         // read fixed-length bits (the operand: how many to skip)
#define IPU_COMMAND_SETIQ 0x50000000        // load the intra quantizer matrix from the stream
#define IPU_COMMAND_SETVQ 0x60000000        // load the color table (VQ CLUT) from the stream
#define IPU_COMMAND_CSC 0x70000000          // convert macroblocks' colors (the operand: how many)
#define IPU_COMMAND_SETTH 0x90000000        // set the transparency thresholds (the operand)
#define IPU_COMMAND_SHIFT 28                // the command code's position
#define IPU_SETIQ_NON_INTRA 0x08000000      // SETIQ loads the non-intra matrix instead
#define IPU_BDEC_INTRA_SHIFT 27             // BDEC: an intra macroblock
#define IPU_BDEC_DC_RESET_SHIFT 26          // BDEC: reset the DC predictors
#define IPU_BDEC_FIELD_DCT_SHIFT 25         // BDEC: field DCT
#define IPU_BDEC_QUANTIZER_SHIFT 16         // BDEC: the quantizer scale code
#define IPU_VDEC_TABLE_SHIFT 26             // VDEC: which table

// The tables of VDEC.
enum IpuVdecTable {
    IPU_VDEC_ADDRESS_INCREMENT = 0,     // macroblock_address_increment
    IPU_VDEC_MACROBLOCK_TYPE = 1,       // macroblock_type
    IPU_VDEC_MOTION_CODE = 2,           // motion_code
    IPU_VDEC_DMVECTOR = 3,              // dmvector
};

// The GIF's and VIF1's control registers.
#define GIF_MODE 0x10003010                 // GIF_MODE: the PATH3 transfer mode
#define GIF_MODE_IMT 0x4                    // PATH3 in intermittent mode (it yields to PATH1/PATH2)
#define VIF1_FBRST 0x10003C10               // VIF1_FBRST: reset, force break, stop, cancel stall
#define VIF_FBRST_STC 0x8                   // cancels the stall an interrupt bit raised; VIF goes on

// VIF codes: the command in bits 24-31 of a code word, the code's immediate value below it.
enum VifCode {
    VIF_CODE_STCYCL = 0x01000000,    // the unpacks' cycle: write length (bits 8-15), cycle length (bits 0-7)
    VIF_CODE_OFFSET = 0x02000000,    // the second buffer starts at BASE plus this
    VIF_CODE_BASE = 0x03000000,      // the double buffer's base in VU1 memory
    VIF_CODE_ITOP = 0x04000000,      // the value the microprogram reads with XITOP
    VIF_CODE_STMOD = 0x05000000,     // the unpacks' addition mode (0: none)
    VIF_CODE_MSKPATH3 = 0x06000000,  // masks PATH3 (bit 15 set) or unmasks it
    VIF_CODE_FLUSHE = 0x10000000,    // wait for the microprogram to end
    VIF_CODE_FLUSH = 0x11000000,
    VIF_CODE_FLUSHA = 0x13000000,
    VIF_CODE_MSCAL = 0x14000000,     // start the microprogram at the address / 8
    VIF_CODE_MSCALF = 0x15000000,    // the same after waiting for the GIF
    VIF_CODE_STMASK = 0x20000000,    // the next word is the unpacks' write mask
    VIF_CODE_STROW = 0x30000000,
    VIF_CODE_DIRECT = 0x50000000,
    VIF_CODE_UNPACK = 0x60000000,    // its format in bits 24-27 (VifUnpackFormat)
};
#define VIF_CODE_INTERRUPT 0x80000000 // a code's interrupt bit

// The INTC's interrupt causes.
#define INTC_CAUSE_GS 0                     // the GS raised an interrupt (FINISH, signal...)
#define INTC_CAUSE_VBLANK_START 2           // the vertical blank began
#define INTC_CAUSE_VIF1 5                   // a VIFcode with its interrupt bit reached the VIF1

// The DMA channels' registers.
#define DMA_VIF0_CHCR 0x10008000            // channel 0, into VIF0
#define DMA_VIF1_CHCR 0x10009000            // channel 1, into VIF1
#define DMA_GIF_CHCR 0x1000A000             // channel 2, into the GIF (to the GS)
#define DMA_GIF_MADR 0x1000A010
#define DMA_GIF_QWC 0x1000A020
#define DMA_FROM_IPU_CHCR 0x1000B000        // channel 3, out of the IPU
#define DMA_FROM_IPU_MADR 0x1000B010
#define DMA_FROM_IPU_QWC 0x1000B020
#define DMA_TO_IPU_CHCR 0x1000B400          // channel 4, into the IPU
#define DMA_TO_IPU_MADR 0x1000B410
#define DMA_TO_IPU_QWC 0x1000B420
#define DMA_TO_IPU_TADR 0x1000B430
#define DMA_FROM_SIF0_CHCR 0x1000C000       // channel 5, from the IOP (SIF0)
#define DMA_TO_SIF1_CHCR 0x1000C400         // channel 6, to the IOP (SIF1)
#define DMA_SIF2_CHCR 0x1000C800            // channel 7, SIF2
#define DMA_FROM_SPR_CHCR 0x1000D000        // channel 8, out of the scratchpad
#define DMA_FROM_SPR_MADR 0x1000D010
#define DMA_FROM_SPR_QWC 0x1000D020
#define DMA_FROM_SPR_SADR 0x1000D080
#define DMA_TO_SPR_CHCR 0x1000D400          // channel 9, into the scratchpad
#define DMA_TO_SPR_MADR 0x1000D410
#define DMA_TO_SPR_QWC 0x1000D420
#define DMA_TO_SPR_TADR 0x1000D430
#define DMA_TO_SPR_SADR 0x1000D480
#define DMA_CTRL 0x1000E000                 // D_CTRL: enable, cycle release, memory FIFO, stall
#define DMA_STAT 0x1000E010                 // D_STAT: writing a channel's bit clears its interrupt
#define DMA_PCR 0x1000E020                  // D_PCR: priority control
#define DMA_SQWC 0x1000E030                 // D_SQWC: interleave skip and transfer counts
#define DMA_RBSR 0x1000E040                 // D_RBSR: ring buffer size
#define DMA_RBOR 0x1000E050                 // D_RBOR: ring buffer address
#define DMA_ENABLER 0x1000F520              // D_ENABLER: reads the enable word
#define DMA_ENABLEW 0x1000F590              // D_ENABLEW: writes it

// The DMA channels by number.
enum DmaChannelNumber {
    DMA_CHANNEL_VIF0 = 0,
    DMA_CHANNEL_VIF1 = 1,
    DMA_CHANNEL_GIF = 2,
    DMA_CHANNEL_FROM_IPU = 3,
    DMA_CHANNEL_TO_IPU = 4,
    DMA_CHANNEL_FROM_SIF0 = 5,
    DMA_CHANNEL_FROM_SPR = 8,
    DMA_CHANNEL_TO_SPR = 9,
};
#define DMA_CHANNEL_COUNT 10

// A channel's control register (CHCR).
#define DMA_CHCR_FROM_MEMORY 0x1            // the direction: memory to the device (written with STR clear: stops the channel)
#define DMA_CHCR_CHAIN 0x4                  // chain mode (source chain tags)
#define DMA_CHCR_STR 0x100                  // start; reads set while running
#define DMA_CHCR_STR_SHIFT 8
#define DMA_CHCR_MODE_MASK 0xC              // the mode field (0 normal, 4 chain)
#define DMA_CHCR_TTE 0x40                   // tag transfer: the chain's tags are sent with the data

#define DMA_ENABLE_SUSPEND 0x10000          // D_ENABLE's bit that holds every channel
#define DMA_MADR_SPR 0x80000000             // MADR's bit: the address is in the scratchpad
#define EE_PHYSICAL_MASK 0x0FFFFFFF         // an address without its segment bits
#define DMA_PHYSICAL_ADDRESS(p) ((void*)((uptr)(p) & EE_PHYSICAL_MASK))  // memory at p, as the DMA controller takes it
#define EE_UNCACHED 0x20000000              // the uncached segment
#define UNCACHED(p) ((void*)((uptr)(p) | EE_UNCACHED))  // memory at p, read and written past the data cache
#define EE_SCRATCHPAD 0x70000000            // the scratchpad's address
#define SPR_BUFFER_SIZE 0x2000              // half the scratchpad, one transfer buffer's room
#define VU1_DATA_MEMORY 0x1100C000          // VU1's data memory as the EE sees it

// The first dword of a DMA source-chain tag: the quadword count in the low 16 bits, the tag's id in bits 28 to 30
// and the address in the high word. The second dword is zero or a VIF code.
#define DMA_TAG(id, qwc, address) ((u64)(qwc) | (u64)(id) | (u64)(sptr)(address) << 32)
#define DMA_TAG_ID_SHIFT 28
#define DMA_TAG_REFE 0x00000000      // the data is at the tag's address, and the chain ends after it
#define DMA_TAG_CNT 0x10000000       // the data follows the tag
#define DMA_TAG_REF 0x30000000       // the data is at the tag's address
#define DMA_TAG_REFS 0x40000000      // the data is at the tag's address (sent with stall control)
#define DMA_TAG_CALL 0x50000000      // the tag's address holds a chain ending in a RET tag
#define DMA_TAG_RET 0x60000000       // back after the CALL tag
#define DMA_TAG_END 0x70000000       // the chain ends after this tag's data

// Waits while the IPU runs a command (IPU_CTRL's BUSY bit is its sign).
static inline void WaitIpuIdle(void)
{
    while ((s32)EE_REGISTER(IPU_CTRL) < 0) {
    }
}

#endif
