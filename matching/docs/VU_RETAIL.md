# Retail's VU microprograms

[docs/VU_MICROCODE.md](../../docs/VU_MICROCODE.md) maps the `.vutext` section: where each program
sits, how the EE starts it, what it reads and writes, and the rules a program must follow. This
page is the matching build's side: retail's own section measured with your disc, and the simulator
that runs retail's programs and ours side by side. A disassembly of retail's microcode is written
only under `matching/build/` and is never committed.

    python3 matching/tools/vu_retail.py disasm [--version eu]       # matching/build/us/vu/vutext.vsm
    python3 matching/tools/vu_retail.py roundtrip [--version eu]    # 2702 pairs, 0 failures
    python3 matching/tools/vu_retail.py analyze                     # per entry: code reached, memory, GIF packets
    python3 matching/tools/vu_retail.py scenarios [--source src/vu/section.vsm] [--coverage] [--variants]
    python3 matching/tools/vu_retail.py replay STATE.p2s ... [--source src/vu/section.vsm] [--coverage]

`roundtrip` decodes each of retail's 2,702 pairs and encodes it back to its own 64 bits; retail's
section disassembled and assembled again with `tools/vu.py` is identical to it. With retail's
programs in place of ours (a stand-in built from the disassembly), `src/vu/section.vsm` gives a
section that differs from retail's only in the two quadwords of zeros retail has after each
block, and in retail's layout the game's executable is then byte-identical to retail's.

## Retail's section

Both versions have the same layout, 0x5550 bytes (21,840; ours assembles to 23,136). Offsets are
from the section's start.

| Offset | Size | EE name | Contents |
|---|---|---|---|
| 0x0000 | 0x300 | `g_vu0ProgramChain` (D_00211E10) | the DMA chain for VIF0: NOP and MPG (90 pairs at VU0 address 0), the 720-byte program, MSCAL 0, three NOPs, an `end` tag |
| 0x0300 | 0x50 | `g_vu1ProgramChain` (D_00212110) | the same for VIF1: MPG of 4 pairs at VU1 address 0, MSCAL 0, an `end` tag |
| 0x0350 | 0x3AF0 | `g_meshMicroprogram` (D_00212160) .. `g_meshMicroprogramEnd` (D_00215C50) | eight MPG codes (a NOP before each, so that each payload is 8-byte aligned), uploading 1,878 pairs to VU1 0x0000..0x3AB0 in chunks of 256 pairs |
| 0x3E40 | 0x10 | | zeros (VIF NOPs) |
| 0x3E50 | 0x16E8 | `g_particleOutlineMicroprogram` (D_00215C60) .. `g_particleOutlineMicroprogramEnd` (D_00217348) | three MPG codes uploading 730 pairs to VU1 0x0000..0x16D0 |
| 0x5538 | 0x18 | | zeros |

The section's other metadata (`.DVP.ovlytab`, 13 entries of name, load address and VU address, one
per MPG payload, and the empty `.DVP.overlay..*` sections whose names carry the source's
identifiers) is not loaded and nothing reads it.

## Retail's programs, measured

Pairs are the code reachable from each entry, its routines included (`analyze`, which follows
calls through `bal` and `jalr` to constant addresses and returns); GIF packets count the XGKICKs
in that code. VU_MICROCODE.md says what each entry does.

VU0 (90 pairs at 0x000..0x2D0): the stub at 0x000, 2 pairs; the particle filter at 0x010, 10; the
light test of kind 1 at 0x060, 33 (four lights per loop); the light test of kind 2 at 0x168, 44.
The light tests' loop runs ahead by four lights, so it shifts the mask left once per light plus
four.

VU1's startup program: 4 pairs at VU1 0x0000.

The group program, 1,878 pairs at VU1 0x0000..0x3AB0. Every pair is reached from its entries but
the two-pair stub at 0x0000 and one pair at 0x3900.

| Entry | Name | Pairs | GIF packets |
|---|---|---:|---:|
| 0x18C0 | g_batchTransformProgram | 30 | |
| 0x18F8 | g_batchHeaderCopyProgram | 43 | |
| 0x27C0 | g_texCoordOffsetProgram | 15 | |
| 0x2008 | g_skinWeightProgram | 61 | |
| 0x2088 | g_litSkinWeightProgram | 75 | |
| 0x23B8 | g_positionMorphProgram | 31 | |
| 0x23D8 | g_normalMorphProgram | 30 | |
| 0x23F0 | g_normalizeNormalsProgram | 43 | |
| 0x3A80 | g_texCoordOscillationProgram | 70 | |
| 0x3A90 | g_unlitPositionOscillationProgram | 70 | |
| 0x3AA0 | g_litPositionOscillationProgram | 70 | |
| 0x0288 | g_startLightingProgram | 58 | |
| 0x0BF0 | g_directionalLightProgram | 108 | |
| 0x0D30 | g_pointLightProgram | 142 | |
| 0x0EF0 | g_spotLightProgram | 210 | |
| 0x1210 | g_finishLightingProgram | 50 | |
| 0x1A50 | g_unlitBatchProjectProgram | 157 | |
| 0x1A80 | g_unlitFourPassBatchProjectProgram | 144 | |
| 0x1AB0 | g_litBatchProjectProgram | 152 | |
| 0x02F8 | g_unlitBatchFinishProgram | 438 | 26 |
| 0x36D0 | g_unlitFourPassBatchFinishProgram | 507 | 40 |
| 0x0010 | g_litBatchFinishProgram | 444 | 58 |
| 0x00F0 | g_litBatchLightLayersProgram | 394 | 42 |
| 0x03B0 | g_textureProjectorProgram | 546 | 26 |

Retail's routines shared between the group program's entries:

| Address | Called from | Role |
|---|---|---|
| 0x1158 | the prologue, the spot light, the extra streams, the range record | 4x4 matrix product |
| 0x13A0, 0x1470, 0x14D8 | the tails | the per-vertex transform loops |
| 0x1EA0 | g_skinWeightProgram | the per-vertex weighted blend |
| 0x2548, 0x2608, 0x26E8 | the finishing programs | the vertex outputs of a frame (0x2608 and 0x26E8 per lit pass) |
| 0x2838, 0x2A28, 0x2A68, 0x2E90, 0x2F28, 0x2F78, 0x3138, 0x3388, 0x3630 | the finishing programs and the range record | the clipper [inference: from the CLIP and clip-flag tests, the divisions and the fans kicked]: 0x2A68 sets its guard-band constants, 0x2F78 and 0x3388 are the clip-and-kick loops (34 and 22 XGKICKs) |

The alternate program, 730 pairs at VU1 0x0000..0x16D0, every pair reached from its entries.
g_outlineTransformProgram has its own copy of the matrix routine, at 0x0EE8.

| Entry | Name | Pairs | GIF packets |
|---|---|---:|---:|
| 0x0000 | g_plainParticleProgram | 115 | 1 |
| 0x0398 | g_stretchedParticleProgram | 157 | 1 |
| 0x0880 | g_spinningParticleProgram | 203 | 1 |
| 0x0FA0 | g_outlineTransformProgram | 30 | |
| 0x0FD8 | g_outlineHeaderCopyProgram | 43 | |
| 0x1298 | g_outlineMorphProgram | 26 | |
| 0x1368 | g_outlineEdgeProgram | 154 | 6 |
| 0x0ED8 | g_outlineEndProgram | 2 | |

## The simulator

`VU` runs a program from an entry until the pair after the one with the E bit, cycle by cycle:
both halves of a pair read the registers as they were before it (the upper's write wins a
conflict); a reader of a vector field written by an FMAC instruction less than four cycles before
stalls (ps2tek); integer results are ready the next cycle, integer loads after four; branches and
the E bit have one delay slot; Q is written 7 cycles after DIV and SQRT and 13 after RSQRT, and
reads before then see the old value; P after the EFU latencies ps2tek lists; WAITQ and WAITP stall
until then, as does a second divide or EFU instruction. MAC and status flags (from each FMAC
result: zero, sign, underflow, overflow per field, and the sticky bits) and clip flags (each CLIP
shifts in six bits) become visible four cycles after the instruction that sets them (retail's own
programs test flags exactly four cycles after the FMAC, in both directions, which shows that
latency). A conditional branch on a VI register that the lower instruction of the pair just
before it wrote sees the register's old value: retail branches so only at 0x3918 (reached from
the extra-stream entries), where its code needs it; every writer of a VI register counts (the
integer ALU, IADDIU and ISUBIU, loads ILW, ILWR, MFIR, MTIR, the flag tests, the address register
of LQI, SQI, LQD, SQD, the link of BAL and JALR, XTOP, XITOP). The hardware's behavior there is
inferred, and each occurrence is reported as a warning.

The rules of VU_MICROCODE.md ("Rules the programs follow") come from rewrites that ran in the
simulator like retail but went wrong on an emulator's VU. The simulator reports a break of each
(below). For the power-on rule it follows every value computed from a field nothing has set,
field by field through the registers and data memory (an FMAC result's field from the fields it
was computed from, a load's from memory, a store's into memory, a VIF or EE write clearing it).
Data memory starts as known.

The I register loaded by a pair is seen from the next pair (retail's programs load it one pair
before they use it). XGKICK records the GIF packet at that moment (tags walked to EOP). XTOP and
XITOP read TOP and ITOP, which `Vif` sets: it runs a VIF code stream (MPG, UNPACK in every format
with STCYCL skipping and write masking, STROW, STCOL, STMASK, STMOD, BASE, OFFSET, ITOP, MSCAL,
MSCALF, MSCNT, DIRECT) into a VU, giving each MSCAL the current TOPS as TOP and switching TOPS to
the other buffer.

Assumptions not established by the allowed sources, applied alike to retail and a rewrite:

- Floats: no infinities or NaNs (an exponent of 255 is an ordinary exponent), results too large
  become the largest value of their sign, denormal operands are zero and results below the
  smallest normal become zero; results are rounded to nearest (the hardware's rounding is not
  known here; `ROUNDING = "zero"` truncates), MADD and MSUB round the product before adding.
- MAX, MINI, ITOF, FTOI, ABS and CLIP leave the MAC flags alone; FTOI truncates and saturates; a
  zero result sets only the zero flag.
- The flag tests: FMAND, FMOR, FSAND, FSOR are AND and OR, FMEQ and FSEQ give 1 on equality,
  FCAND gives 1 when any selected clip flag is set, FCEQ on equality, FCOR when the OR with the
  immediate sets all 24 bits; FCSET replaces the flags; FCGET reads the low 12. Retail's use
  (FMEQ results combined as bits, FCAND after CLIP) fits these.
- The EFU computes with Python's math (ESIN as sine, EEXP as e^-x, EATANxy as atan2(y, x)...),
  not the hardware's approximations; RNEXT's generator is unknown and raises.
- VIF: the moment TOPS switches (at each MSCAL). The write mask's layout (ps2tek names the MASK
  matrix without it): two bits per field, x lowest, eight per write cycle, 0 the data, 1 ROW, 2
  COL, 3 no write. The game uses only 0x40404040 with V3 and 0x50505050 with V2 elements, ROW
  zero (the fields the data lacks filled from ROW), which fits it; COL, write protection and the
  addition modes (ROW added as 32-bit integers) are not exercised. Unmasked V2 and V3 elements
  leave the other fields as they were (ps2tek: indeterminate). Filling writes raise.
- The simulator runs each program to its end at its MSCAL and only then goes on with the VIF
  stream, and captures a kicked packet at once. On the hardware the VIF goes on beside the
  program until a code that waits for it (MSCAL, MSCALF, MSCNT, MPG, FLUSHE, FLUSH, FLUSHA), and
  the GIF reads a kicked packet while the program goes on, until the next XGKICK waits for it
  (or MSCALF, FLUSH, FLUSHA). The order the simulator picks hides what the hazards below report.

## Checking a rewrite

`scenarios` (and matching/tests/test_vu_retail.py with the disc) builds the VIF stream the EE's
packet builders write, from small plausible data (vertices in front of a simple perspective
camera, the game's own projection constants, one light of each mode, every lighting mode with
and without lights, particles of each kind with their options, points out of view and spinning
both ways, an outline, strips crossing the view's planes and passing behind the camera, a
range record), and runs retail's programs on it. Every entry runs to its end. Together they
execute 89 of VU0's 89 reachable pairs, 1,440 of the group program's 1,875 (77%) and 680 of the
alternate program's 730 (93%); `--coverage` lists the rest.

`replay STATE.p2s ...` runs real frames: a PCSX2 savestate is a zip whose `eeMemory.bin` is the
EE's main memory, where each of the two frames' VIF1 DMA chains starts at its RenderFrame's vifPacket
(g_renderFrames). The chain is walked as the DMA controller sends it (without TTE), its
references to retail's blocks replaced by the programs under test, and fed to the simulator: 1,900
to 4,900 programs a frame. Four states of the US game (in a level, a key flying to a lock with
particles, particles just gone, the pause menu over a level) execute 1,594 of the group program's
pairs, the clipper among them, and 501 of the alternate program's; with the scenarios, 1,843 of
1,875 (98%) and all 730. Savestates hold the game's memory and are never committed.

Both take `--source src/vu/section.vsm` (or a stand-in of the same shape): our programs then run
on the same inputs, each MSCAL turned to our address of the same entry, and each run is compared
with retail's (`compare_runs`). An output must be equal: the GIF packets kicked, VU0's results
(the particle filter's vf21, vf22, vf25.xyz, vf26.xyz; the light tests' mask, its low `count`
bits) and no VU0 register changed that retail leaves alone. An input should be equal: each
register and data-memory quadword retail's program reads before writing must hold the same value
when ours starts (what one program leaves for the next). Each run shows both pair and cycle
counts. The exit status is 1 when an output differs or a finding below fails.

What the simulator's order hides is reported after the runs, per entry, with the quadwords
absolute and relative to TOP and the pairs involved, for our programs and for retail's apart:

- **Footprint.** Every data-memory quadword ours writes, or reads before writing, that retail's
  run of the same program on the same input does not. On the hardware the VIF unpacks the next
  batch while a program runs, so memory outside retail's footprint may hold other data, or be
  overwritten, there.
- **Hazards** (`VU.hazard`): a store to a quadword of a kicked packet before the next XGKICK
  (with the cycles since the kick and the quadword's place in the packet), and a VIF write to
  one; a VIF write, while the program may still run, to a quadword the program reads or writes;
  DIRECT while the program may still kick (the GS may get the two in either order); an address
  of 1,024 quadwords or more, which wraps; a flag test whose result changes if the flags arrive
  one cycle earlier or later; a conditional branch on a VI register the pair before wrote; the
  upper and lower instructions of a pair writing the same register; work in the E-bit pair or
  the pair after it; an XGKICK less than 4 cycles after a store into the packet; a value from
  a power-on register field reaching a kicked packet, a branch or an address. The same-register
  and E-bit checks also run over every pair of each image, run or not, listed as `(any pair)`.
  The startup programs are checked too. Findings are listed per image, ours named by retail's
  entry of the same run.

Retail's own programs show some hazards in real frames: the lit finishing programs write vertex
data of a packet they kicked about 150 cycles before, the VIF writes the second pass's colors
into the batch the first finishing program is kicking from, and the outline edge program
loads from addresses that wrap. A hazard of ours is a failure unless retail's run of the same
entry shows the same kind; flag-edge and branch hazards are warnings. Every footprint finding is
a failure.

`scenarios --variants` runs the comparison again under each of `MODEL_VARIANTS`: flags visible
one cycle earlier or later, Q and P one cycle earlier or later, results truncated toward zero. A
rewrite whose outputs equal retail's under the model but not under a variant depends on a
detail of the hardware that retail's programs do not.

The simulator alone was not enough: the first rewrite was equal to retail in it and drew garbage
in PCSX2. The hazards above were learned by comparing, in PCSX2, builds that take one part of
`.vutext` from retail's disassembly: `python3 matching/tools/build.py --vu-source FILE` builds the game
with another section source, such as one including parts of `matching/build/us/vu/vutext.vsm`.

## Our programs against retail's

The microprograms of `src/vu/` were run side by side with retail's on the 133 scenarios and on
two real frames of four PCSX2 savestates (`scenarios --variants`, `replay`): equal output
everywhere but the unused w word of some particle packets' ST quadwords, which the GS ignores,
and none of the hazards above in our code that retail lacks. By the simulator's cycles over the
programs of the savestates' frames, the group program's first part (transform, skinning,
lighting) runs 0.96 times retail's cycles per frame, its second (finishing, clipping) 0.78 times,
the alternate program 0.85 times, all of VU1's programs together 0.89 times, and the VU0 light
tests 0.90 times per call on the savestates' light groups.
