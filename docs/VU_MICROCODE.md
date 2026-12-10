# The VU microprograms

The `.vutext` section of the executable holds the game's microprograms for the two vector units
(21,840 bytes; US 0x211E10..0x217360, PAL 0x2132D0..0x218820). The game's build
(docs/BUILDING.md) assembles it from our own source (`src/vu/`, below). This page is the
map a rewrite needs: where each program sits, how the EE uploads and starts it, what it reads and
writes, and which addresses and sizes the EE depends on. It describes what the programs do, never
their instructions: a disassembly of retail's microcode is written only under build/
(`python3 matching/tools/vu_retail.py disasm`, which writes matching/build/us/vu/vutext.vsm) and is never committed.

    python3 matching/tools/vu_retail.py roundtrip [--version eu]   # 2702 pairs, 0 failures
    python3 matching/tools/vu_retail.py analyze                    # per entry: code reached, memory, GIF packets
    python3 matching/tools/vu_retail.py scenarios [--source src/vu/section.vsm] [--coverage]
    python3 matching/tools/vu_retail.py replay STATE.p2s ... [--source src/vu/section.vsm] [--coverage]
    python3 tools/vu.py asm SOURCE.vsm -o OUT.bin --gas OUT.s --symbols OUT.sym

## The section

The section is a stream for the DMA controller and the VIFs, not bare code: two DMA chains the EE
sends once at startup, then two blocks of VIF codes it sends by reference whenever a draw group
needs them. Offsets are from the section's start; both versions have the same layout.

| Offset | Size | EE name | Contents |
|---|---|---|---|
| 0x0000 | 0x300 | `g_vu0ProgramChain` (D_00211E10) | a DMA chain for VIF0: a `cnt` tag whose two VIF codes are NOP and MPG (90 pairs at VU0 address 0), the 720-byte program, MSCAL 0, three NOPs, then an `end` tag |
| 0x0300 | 0x50 | `g_vu1ProgramChain` (D_00212110) | the same for VIF1: MPG of 4 pairs at VU1 address 0, MSCAL 0, an `end` tag |
| 0x0350 | 0x3AF0 | `g_groupMicroprogram` (D_00212160) .. `g_groupMicroprogramEnd` (D_00215C50) | VIF codes only: eight MPG codes (NOP before each, so that each payload is 8-byte aligned), uploading 1,878 pairs to VU1 0x0000..0x3AB0 in chunks of 256 pairs |
| 0x3E40 | 0x10 | | zeros (VIF NOPs) |
| 0x3E50 | 0x16E8 | `g_alternateMicroprogram` (D_00215C60) .. `g_alternateMicroprogramEnd` (D_00217348) | three MPG codes uploading 730 pairs to VU1 0x0000..0x16D0 |
| 0x5538 | 0x18 | | zeros |

The section's other metadata (`.DVP.ovlytab`, 13 entries of name, load address and VU address, one
per MPG payload, and the empty `.DVP.overlay..*` sections whose names carry the source's
identifiers) is not loaded and nothing reads it.

### How the EE sends it

- **At startup.** Two startup initializers, SendVif0StartupPacket and SendVif1StartupPacket, set
  bit 0x40 (TTE: the tag's upper half is sent as VIF codes) in the VIF0 or VIF1 channel's control
  word, send the chain, wait for it and clear the bit. VU0 then holds its whole program; VU1 has run
  its four-pair startup program (below).
- **Per draw group.** Each group marker's prepare function (PrepareBasicGroup, PrepareFlushedGroup,
  PrepareGroupWithoutCamera, PrepareStandardGroup, PrepareUnzoomedGroup; PrepareAlternateBlockGroup
  for marker rows 5, 9, 14 and 15) and WriteGsFinishPacket call AddDmaRefTagIfChanged(writer,
  start, end): when `start` differs from the last block sent, it adds a DMA `ref` tag of
  `(end - start + 15) >> 4` quadwords at `start`. Both blocks load at VU1 address 0: the alternate
  block overwrites the group program and the next group block restores it.
- **Starting a program.** VU1 programs start from MSCAL or MSCALF codes in the VIF1 stream, written
  by WriteVifMscal and WriteVifMscalf (`address / 8 | 0x14000000` or `0x15000000`) and by
  VifPacketWriter::StartMicroprogram in DrawModelPart. The address is the value of an absolute
  symbol `D_0000XXXX` (config/names/data.tsv; the build's linker script defines it). The VU0
  programs start from `vcallms` in two functions (below). No other MSCAL, MSCNT or `vcallms`
  exists in the executable's code or data.

### What a rewrite must keep

- The EE names six section addresses: the two chain starts (sent as DMA chains: each must begin
  with a tag, 16-byte aligned) and the two blocks' starts and ends (16-byte aligned starts; a
  block's size is rounded up to a quadword, so the bytes after its end up to the next 16-byte
  boundary are sent too and must be harmless VIF codes: zeros are NOPs). The addresses themselves
  can move when the section is built from source and the symbols go with it.
- The VU1 entry addresses the EE passes to MSCAL (the 31 `D_0000XXXX` symbols below) and the VU0
  `vcallms` immediates 0x10, 0x60 and 0x168, which are in the instruction words of
  func_0013A498 (FilterParticleVerticesVu0) and func_00185150 (CollectLightsForSphere). The
  symbols can take new values if the linker script gets them from the assembled source; the three
  immediates are in C (include/vu0.h's helpers) and would change with it.
- The group block and the alternate block are each a whole program image for VU1 0x0000 and
  above, and each entry belongs to one of them (the tables below). A draw sends the block its
  entries need before them.
- The VU1 startup program's register: it leaves vf1 = (1, 1, 1, 1), and the group program reads vf1
  without setting it (g_litBatchSecondProgram).
- VU1's data memory layout of the next sections, which the EE writes.

## VU0

The VU0 program is 90 pairs (720 bytes) at 0x000..0x2D0 of VU0 micro memory, loaded once. Its
entries:

| Entry | Started by | Inputs | Outputs | Pairs |
|---|---|---|---|---|
| 0x000 | the startup chain's MSCAL 0 | | (ends at once) | 2 |
| 0x010 | FilterParticleVerticesVu0, `vcallms 0x10` once per particle (Vu0::ParticleFilter) | vf31..vf28 the rows of a matrix, vf27.x the time step, vf26 and vf25 the running minimum and maximum, vf24 the particle's velocity (w: its expiry time), vf23 its position | vf22 = the velocity transformed by the matrix's three rows plus its fourth row (w kept), vf21 = position + that velocity times the step (w kept), vf26 and vf25 widened by the new position | 10 |
| 0x060 | CollectLightsForSphere for a group of kind 1, `vcallms 0x60` | vf31 the sphere (center, radius), vi3 the group's first slot, vi4 its count; VU0 data memory from slot vi3: one quadword per light (the light's position negated, its range), written by UploadLightVolumes with one V4-32 UNPACK through VIF0 at address 0 | vi2: bit (count-1-k) set when light k's range reaches the sphere (squared distance against the squared sum of range and radius; four lights per loop) | 33 |
| 0x168 | the same for kind 2, `vcallms 0x168` | the same, six quadwords per light (LightVolume, 24 floats [inference: six planes]) | vi2: bit (count-1-k) for each light whose volume the sphere touches | 44 |

The light tests shift the mask left once per light plus four (their loop runs ahead by four
lights), so the bits above the group's count are left over from before; the EE reads only the low
`count` bits. The particle filter keeps every register it does not output. They use the integer
registers vi2..vi15 as scratch; nothing in VU0's data memory is written.

## VU1

### Data memory

VU1's data memory (1,024 quadwords) is split by the EE as follows. Addresses are quadwords.

| Address | Written by | Contents |
|---|---|---|
| 0x00 | UploadProjectionConstants | the projection's scale (V3-32: g_projectionScale) |
| 0x01 | the same | its offset (g_projectionOffset) |
| 0x02 | the programs | scratch (the finishing programs) |
| 0x03 | UploadProjectionConstants | the world's lightingParamB (V2-32) |
| 0x04..0x07 | WriteCameraMatricesPacket | the camera's view-projection matrix |
| 0x08..0x0B | the same | its inverse |
| 0x0C | UploadProjectionConstants | a GIF tag (g_projectionExtraConstants: textured, fogged, blended gouraud triangle fans of ST, RGBAQ, XYZF2); the finishing programs write its count [inference: and kick it with the clipped polygons they build after it] |
| 0x0D..0x18 | the programs | the finishing programs' scratch [inference: clipped polygons and the clipper's constants] |
| 0x28.. and 0x214.. | the draws | two batch buffers: BASE alternates between 0x28 and 0x214 (FlipVifBaseOffset: `0x23C - base`; SubmitDeferredRequests starts at 0x214) with OFFSET 0, so TOP is the buffer of the current batch |

The constants are sent with BASE 0 and OFFSET 0 before each batch's BASE, so their UNPACKs (all
of them TOPS-relative and unsigned, WriteVifUnpackHeader) land at the absolute addresses. A
batch, relative to TOP:

| TOP+ | Written by | Contents |
|---|---|---|
| 0x00..0x0A | FlushVertexBatch (the batch's own first 0xB0 bytes) or DrawModelPart (the part's header) | the transform (0x00..0x03), its rigid inverse (0x04..0x07), the camera's fog terms (0x08: x is the float whose low mantissa bits carry an integer, 1.5 x 2^23, added to the coordinates), scale, lighting mode, light count and strongest light (0x09; lighting mode -1 unlit, 1..3, or 4 with lights), the world value (0x0A.w) |
| 0x0B..0x0D | the packet builders (V4-16) | the unpack header: the first array's address (0x0B.x), the second's or the first frame's (0x0B.y), the bone matrices' and weights' addresses (0x0B.z, w), up to four frame (GIF data) addresses (0x0C), the array stride (0x0D.x: 3 unlit, 4 lit); the programs keep flags in 0x0D.y..w |
| 0x0E..0x11 | the prologue programs | the transform combined with the camera (written by g_flushBatchProgram / g_morphTargetMode0Program) |
| 0x16..0x23 | per pass | the parameters of one pass: a light's color, falloff lines and its mode's data (RefreshConeVolumeShape), the node link's offset (V2 at 0x16), a morph weight's index (S-32 at 0x16 or 0x1D), an extra stream's matrix (0x16..0x19), the range record's uniforms (0x16..0x1B) |
| 0x24.. | the packet builders | the vertex arrays, interleaved with STCYCL: three quadwords a vertex unlit (UV, color, position; position w is the integer base plus 32768 for a strip restart, else 28672), four lit (normal or UV, color, second color, position); then the bones, weights, deltas and extra streams; then the frames: each a vertex GIF tag (NLOOP = the vertex count, EOP) and a state packet (a GIF tag of A+D writes and its data) |

The particle programs use their own layout in the same buffers (world_listed_object.cpp,
`ListedVuAddress`): layout at TOP+0, four curves at 1..4, view at 5, draw parameters at 6, the
frame matrix at 7..0xA, fade at 0xB, texture register writes from 0xF, colors ending at 0x30, a GS
state packet at 0x30, points from 0x34 in ten-quadword slots.

### The startup program

Four pairs at VU1 0x0000, run once by the startup chain: sets vf1 to (1, 1, 1, 1) and ends. The
group program relies on vf1 keeping that value; no program writes vf1.

### The group program (`g_groupMicroprogram`)

1,878 pairs at VU1 0x0000..0x3AB0. Every pair is reached from the entries below (the static
analysis of `matching/tools/vu_retail.py analyze`, which follows calls through `bal`, `jalr` to constant addresses
and returns), except the two-pair stub at 0x0000 and one pair at 0x3900. The same programs serve
batches (game_progress.cpp) and model parts (placed_object_model.cpp); a draw runs them in this
order: a prologue, the optional passes, a tail, and a finishing program started with MSCALF so
that it waits for the GIF. "What it does" comes from the layout the EE's builders give each
program and from what the program reads, writes and kicks (`analyze`, `scenarios`); a mark
[inference] says where it rests on the arithmetic seen alone.

| Entry | Name | Started by | What it does | Reached pairs | GIF packets |
|---|---|---|---|---|---|
| 0x18C0 | g_flushBatchProgram | FlushVertexBatch, WriteStripMeshMscal (mode 0) | prologue: multiplies the batch's transform (TOP+0..3) by the camera (4..7) into TOP+0xE..0x11 | 30 | |
| 0x18F8 | g_stripMeshMode1Program | WriteStripMeshMscal (mode 1) | prologue of mode 1: writes a fixed header and transform (TOP+0..0xA, 0xE..0x15) without reading memory [inference: a part drawn in screen space] | 43 | |
| 0x27C0 | g_nodeLinkProgram | BuildStripMeshPacket, BuildLitStripMeshPacket | adds the V2 at TOP+0x16 to the first array's x and y of every vertex [inference: a texture scroll] | 15 | |
| 0x2008 | g_skinWeightProgram | the strip builders | blends each vertex position by its bone weights and the bone matrices (TOP+0xB.z, w) | 61 | |
| 0x2088 | g_litSkinWeightProgram | BuildLitStripMeshPacket | the same for the normals, renormalizing them (ERLENG) | 75 | |
| 0x23B8 | g_positionDeltaProgram | the strip builders, once per morph weight | adds a morph target's position deltas, scaled by its weight | 31 | |
| 0x23D8 | g_normalDeltaProgram | BuildLitStripMeshPacket, once per weight | the same for normals | 30 | |
| 0x23F0 | g_normalDeltaFinishProgram | the same, after the weights | renormalizes the normals | 43 | |
| 0x3A80 | g_extraStreamFirstProgram | the strip builders | transforms an extra vertex stream by the matrix at TOP+0x16 and the camera | 70 | |
| 0x3A90 | g_unlitExtraStreamSecondProgram | BuildStripMeshPacket | the second extra stream, unlit | 70 | |
| 0x3AA0 | g_litExtraStreamSecondProgram | BuildLitStripMeshPacket | the second extra stream, lit | 70 | |
| 0x0288 | g_litBatchProgram | BuildLitVertexPacket, BuildLitStripMeshPacket | starts the lighting: by the lighting mode (TOP+9.y) the vertex colors of modes 1..3, or the flags for the light passes of mode 4 | 58 | |
| 0x0BF0 | g_coneProgramMode0 | a light's stored packet (RefreshConeVolumeShape) sent by DrawModelPart or a batch | [inference] adds a directional light's color to each vertex by its normal and the light's falloff lines | 108 | |
| 0x0D30 | g_coneProgramMode1 | the same | [inference] a point light: distance falloff from the light's position | 142 | |
| 0x0EF0 | g_coneProgramMode23 | the same | [inference] a spot light: projects each vertex through the cone's view (TOP+0x1C..0x1F) and applies its ramps | 210 | |
| 0x1210 | g_litBatchSecondProgram | BuildLitVertexPacket, DrawModelPart | turns the accumulated light into the vertex colors (uses vf1) | 50 | |
| 0x1A50 | g_unlitBatchProgram | BuildUnlitVertexPacket, BuildStripMeshPacket | tail: per vertex the clip-space position, its clip flags, 1/w and the screen position written back into the arrays | 157 | |
| 0x1A80 | g_unlitKind4BatchProgram | BuildStripMeshPacket (mesh kind 4) | the same for kind 4 | 144 | |
| 0x1AB0 | g_litBatchThirdProgram | BuildLitVertexPacket, BuildLitStripMeshPacket | the same for lit vertices | 152 | |
| 0x02F8 | g_unlitBatchFinishProgram | BuildUnlitVertexPacket (MSCALF), BuildStripMeshPacket | finishing: kicks the frame's state packet, then the vertices as a GIF packet behind the frame's vertex tag; [inference] clips the triangles the tail flagged and kicks them as fans | 438 | 26 |
| 0x36D0 | g_unlitKind4BatchFinishProgram | BuildStripMeshPacket (kind 4) | the same for kind 4's three frames | 507 | 40 |
| 0x0010 | g_litBatchFinishProgram | BuildLitVertexPacket (MSCALF), BuildPartVifPackets, DrawModelPart | the same for lit batches, a pass per frame | 444 | 58 |
| 0x00F0 | g_litBatchSecondFinishProgram | BuildPartVifPackets | a lit part's second finishing pass | 394 | 42 |
| 0x03B0 | g_rangeRecordProgram | BuildRangeRecordPacket | draws a range record's slab: the linked mesh through the slab's own view-projection (uniforms at TOP+0x16..0x1B), clipped and kicked | 546 | 26 |

"Reached pairs" counts the code reachable from the entry, its routines included; "GIF packets"
counts the XGKICKs in it. The routines shared between entries:

| Address | Called from | Role |
|---|---|---|
| 0x1158 | the prologue, the spot light, the extra streams, the range record | 4x4 matrix product |
| 0x13A0, 0x1470, 0x14D8 | the tails | the per-vertex transform loops |
| 0x1EA0 | g_skinWeightProgram | the per-vertex weighted blend |
| 0x2548, 0x2608, 0x26E8 | the finishing programs | the vertex outputs of a frame (0x2608 and 0x26E8 per lit pass) |
| 0x2838, 0x2A28, 0x2A68, 0x2E90, 0x2F28, 0x2F78, 0x3138, 0x3388, 0x3630 | the finishing programs and the range record | the clipper [inference: from the CLIP and clip-flag tests, the divisions and the fans kicked]: 0x2A68 sets its guard-band constants, 0x2F78 and 0x3388 are the clip-and-kick loops (34 and 22 XGKICKs) |

### The alternate program (`g_alternateMicroprogram`)

730 pairs at VU1 0x0000..0x16D0, sent by PrepareAlternateBlockGroup (marker rows 5, 9, 14, 15).
Every pair is reached from its entries.

| Entry | Name | Started by | What it does | Reached pairs | GIF packets |
|---|---|---|---|---|---|
| 0x0000 | g_listedParticleProgram0 | WriteListedObjectParticlePacket (plain particles) | turns each point (ten-quadword slot) into a camera-facing sprite with its color and size from the curves, and kicks one packet | 115 | 1 |
| 0x0398 | g_listedParticleProgram1 | the same, stretched | the same, each sprite drawn along its velocity (cross products, ERLENG) | 157 | 1 |
| 0x0880 | g_listedParticleProgram2 | the same, spinning | the same, each sprite turned by its spin (ESIN, ESQRT) | 203 | 1 |
| 0x0FA0 | g_morphTargetMode0Program | WriteMorphTargetMscal (mode 0) | the same prologue as g_flushBatchProgram (its own copy of the matrix routine, 0x0EE8) | 30 | |
| 0x0FD8 | g_morphTargetMode1Program | WriteMorphTargetMscal (mode 1) | the same as g_stripMeshMode1Program | 43 | |
| 0x1298 | g_morphTargetBlendProgram | BuildMorphTargetPacket, once per weight | adds a morph weight's deltas to the target's vectors | 26 | |
| 0x1368 | g_morphTargetTailProgram | BuildMorphTargetPacket | transforms the target's vectors and kicks its GIF packets (tags at TOP+0x18..0x28) [inference: lines or outlines, from its GIF tags] | 154 | 6 |
| 0x0ED8 | g_morphTargetEndProgram | BuildMorphTargetPacket | ends at once (the last MSCAL of the packet) | 2 | |

### The versions

The two versions' sections differ in one word: an immediate the clipper's setup (0x2A68) loads
into the I register, 18.1 in US and 15.8 in PAL (VU1 group program, the pair at 0x2A98: the
second guard-band constant [inference: the screen's height, 448 against 512 lines]). A rewrite
needs that value per version.

## The tools

### Where the encodings come from

- **Shared with the EE.** The upper instructions and the lower instructions of the second table
  (IADD, ISUB, IADDI, IAND, IOR, MOVE, MR32, LQI, SQI, LQD, SQD, DIV, SQRT, RSQRT, WAITQ, MTIR,
  MFIR, ILWR, ISWR, RNEXT, RGET, RINIT, RXOR) are the EE's VU0 macro instructions with other bits
  above bit 24. tests/test_vu.py assembles every one with GNU as (`mips-linux-gnu-as
  -march=r5900`) and compares bits 0-24. GNU as writes VADDA's and VMSUBA's two sources in each
  other's fields (the sum and the product are the same), and repeats SQRT's field select in the
  unused bits 21-22; tools/vu.py does the latter too.
- **The flags.** The upper word's bits 27-31 (T, D, M, E, I) are ps2tek's (VU Instruction Format
  and Decoding). Upper bits 25-26 are zero in every retail word; the lower word of the second
  table has 0x40 in bits 25-31, as the canonical lower NOP 0x8000033C shows.
- **The rest of the lower instructions** (LQ, SQ, ILW, ISW, IADDIU, ISUBIU, the flag tests,
  the branches, JR, JALR, MFP, XTOP, XITOP, XGKICK, WAITP and the EFU) have no macro form. Their
  opcodes and fields are read from retail's microcode, where every one is consistent: each of
  the 2,702 pairs decodes and encodes back to its own 64 bits under these tables, branch targets
  fall on pairs in the same program, the subroutine calls return, and run on the EE's data
  layouts the programs produce well-formed GIF packets (tags whose NLOOP and register lists match
  the data the builders wrote, screen coordinates in the GS's integer format). Of the EFU
  instructions retail uses only ESIN, ESQRT, ERSQRT and ERLENG; the encodings of ESADD, ERSADD,
  ELENG, EATAN, EATANXY, EATANXZ, ESUM, ERCPR and EEXP, and of RNEXT's and RGET's use on VU1,
  are tabled but not confirmed by any retail word.

### The assembler

`tools/vu.py` reads our own syntax (its docstring has the reference): one pair per line,
`upper | lower`, flags as a suffix (`nop[e]`), `loi VALUE` for the I bit (a float, bits, or a
symbol), labels, expressions, `.micro NAME, ORG` blocks for each micro-memory image, and outside
them the section's stream: `.dma cnt/end`, `.vif CODE`, `.mpg IMAGE` (MPG chunks of at most 256
pairs, each payload 8-byte aligned), `.align`, `.word`, `.global`; `.include "FILE"` and
`.if EXPR / .else / .endif` anywhere, with `VERSION_<KEY>` set to 1 for the version assembled for
(`asm --version`, `-D NAME=EXPR`). `--gas` writes a GNU as file with the section's words, its
exported labels and each exported image label as an absolute symbol (what the EE's `D_0000XXXX`
names are). Retail's section disassembled and assembled again is identical to it (`roundtrip`).

### The section source

`src/vu/section.vsm` is the build's `.vutext` (docs/BUILDING.md). It holds the
section's layout, the per-version guard-band constant (`GUARD_BAND_Y`, 18.1 or 15.8, which the
clipper loads with `loi GUARD_BAND_Y`) and the exports, and wraps the programs, which it
includes: each part file holds only pairs, labels and constants, its image starting at address
0 (`vu0.vsm` in `vu0_main`, `vu1_startup.vsm` in `vu1_init`, `group_main.vsm` then
`group_finish.vsm` in `vu1_group`, `alternate.vsm` in `vu1_alternate`). All files share one
namespace of labels; the entries are labeled by their names in config/names/data.tsv, which the
build turns into the EE's address names. With retail's programs in its place (a stand-in built
from the disassembly under build/), the section it gives differs from retail's only in two
quadwords of zeros retail has after each block, and in retail's layout the game's executable is
byte-identical to the one built from retail's section.

### The simulator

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
latency). A conditional branch (IBEQ, IBNE, IBLTZ, IBGTZ, IBLEZ, IBGEZ) whose VI register the
lower instruction of the pair just before it wrote sees the register's old value: retail never
branches so except at 0x3918 (reached from the extra-stream entries), where its code needs it;
every writer of a VI register counts (the integer ALU, IADDIU and ISUBIU, loads ILW, ILWR, MFIR,
MTIR, the flag tests, the address register of LQI, SQI, LQD, SQD, the link of BAL and JALR, XTOP,
XITOP); the hardware's behavior there is inferred, and each occurrence is reported as a warning.

Five more rules come from rewrites that ran in the simulator like retail but went wrong on an
emulator's VU, each a thing retail's programs never do; the simulator reports them (below):

- The upper and lower instructions of one pair must not write the same VF register, whatever
  the fields: one of the two writes is lost.
- The pair with the E bit and the pair after it must be empty (NOP and NOP, no I load).
- An XGKICK must come at least 4 cycles after the last store into the packet it kicks.
- A register field nothing has set since power-on (no program, the startup chain or the EE)
  holds an unknown value. The simulator follows every value computed from one, field by field
  through the registers and data memory (an FMAC result's field from the fields it was computed
  from, a load's from memory, a store's into memory, a VIF or EE write clearing it), and reports
  one that reaches a kicked packet, a branch, a jump or an address, or a VU0 output. vf0 is set
  from the start; vf1 is (1, 1, 1, 1) from the startup program. Data memory starts as known.
- The EE reads the particle filter's outputs (vf21, vf22, vf25.xyz, vf26.xyz) with SQC2 and
  QMFC2 after its `vcallms` without waiting for the program to end, so each must be readable no
  later after the start than retail's (the light tests' mask is read after a CTC2.I, which
  waits).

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
  (or MSCALF, FLUSH, FLUSHA). The order the simulator picks hides what the next section's
  hazards report.

### Checking a rewrite

`matching/tools/vu_retail.py scenarios` (and matching/tests/test_vu_retail.py with the disc) builds the VIF stream the EE's packet
builders write, from small plausible data (vertices in front of a simple perspective camera, the
game's own projection constants, one light of each mode, every lighting mode with and without
lights, particles of each kind with their options, points out of view and spinning both ways, a
morph target, strips crossing the view's planes and passing behind the camera, a range record),
and runs retail's programs on it. Every entry above runs to its end. Together they execute 89 of
VU0's 89 reachable pairs, 1,440 of the group program's 1,875 (77%) and 680 of the alternate
program's 730 (93%); `--coverage` lists the rest.

`matching/tools/vu_retail.py replay STATE.p2s ...` runs real frames: a PCSX2 savestate is a zip whose
`eeMemory.bin` is the EE's main memory, where each of the two frames' VIF1 DMA chains starts at
its RenderFrame's bufB (g_renderFrames). The chain is walked as the DMA controller sends it
(without TTE), its references to retail's blocks replaced by the programs under test, and fed to
the simulator: 1,900 to 4,900 programs a frame. Four states of the US game (in a level, a key
flying to a lock with particles, particles just gone, the pause menu over a level) execute 1,594
of the group program's pairs, the clipper among them, and 501 of the alternate program's; with
the scenarios, 1,843 of 1,875 (98%) and all 730. Savestates hold the game's memory and are never
committed.

Both take `--source src/vu/section.vsm` (or a stand-in of the same shape): our programs
then run on the same inputs, each MSCAL turned to our address of the same entry, and each run is
compared with retail's (`compare_runs`). An output must be equal: the GIF packets kicked, VU0's
results (the particle filter's vf21, vf22, vf25.xyz, vf26.xyz; the light tests' mask, its low
`count` bits) and no VU0 register changed that retail leaves alone. An input should be equal:
each register and data-memory quadword retail's program reads before writing must hold the same
value when ours starts (what one program leaves for the next). Each run shows both pair and
cycle counts. The exit status is 1 when an output differs or a finding below fails.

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
into the batch the first finishing program is kicking from, and the morph-target tail program
loads from addresses that wrap. A hazard of ours is a failure unless retail's run of the same
entry shows the same kind; flag-edge and branch hazards are warnings. Every footprint finding is
a failure.

`scenarios --variants` runs the comparison again under each of `MODEL_VARIANTS`: flags visible
one cycle earlier or later, Q and P one cycle earlier or later, results truncated toward zero. A
rewrite whose outputs equal retail's under the model but not under a variant depends on a
detail of the hardware that retail's programs do not.

## Rewriting them: an estimate

The rewrite keeps the entries and the data layouts and replaces the code. Measured in pairs of
retail's code each part takes (a rewrite of the same work is likely within a third of it):

| Part | Retail pairs | Notes |
|---|---|---|
| VU0: startup, particle filter, two light tests | 90 | small; fully run by the scenarios |
| VU1 startup | 4 | vf1 = (1, 1, 1, 1) |
| Prologues, node link, skinning, morph deltas, extra streams | about 350 | straight loops over the arrays |
| Lighting: g_litBatchProgram and its mode routines, three light kinds, the color pass | about 410 | EFU square roots; the lighting modes 1..3 |
| Tails (clip-space transform and flags) | about 310 | three variants of one loop |
| Finishing programs, range record and the clipper | about 800 | the largest and least exercised part: GIF packet assembly per frame and the guard-band clipper |
| Alternate: three particle kinds, morph target prologue, blend and tail | 730 | each particle kind is its own loop |

Retail's 2,702 pairs in all; a rewrite of the same work is likely between 2,000 and 3,000.
