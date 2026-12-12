# The VU microprograms

The `.vutext` section of the executable holds the game's microprograms for the two vector units.
The build ([BUILDING.md](BUILDING.md)) assembles it from our own source in `src/vu/`. This page
is the map of that section: where each program sits, how the EE uploads and starts it, what it
reads and writes, which names and layouts the EE depends on, and the assembler that builds it.
It describes what the programs do, not retail's instructions, which are never committed.

    python3 tools/vu.py asm SOURCE.vsm -o OUT.bin [--version us] [-D NAME=EXPR] [--gas OUT.s] [--symbols OUT.sym]

## The section

The section is a stream for the DMA controller and the VIFs, not bare code: two DMA chains the EE
sends once at startup, then two blocks of VIF codes it sends by reference whenever a draw group
needs them. In order:

| EE name | Contents |
|---|---|
| `g_vu0ProgramChain` (D_00211E10) | a DMA chain for VIF0: a `cnt` tag whose two VIF codes are NOP and MPG (the VU0 program, at VU0 address 0), the program, MSCAL 0, NOPs to the next quadword, then an `end` tag |
| `g_vu1ProgramChain` (D_00212110) | the same for VIF1: MPG of the VU1 startup program at VU1 address 0, MSCAL 0, an `end` tag |
| `g_groupMicroprogram` (D_00212160) .. `g_groupMicroprogramEnd` (D_00215C50) | VIF codes only: the MPG codes (a NOP before each, so that each payload is 8-byte aligned) that upload the group program to VU1 address 0, in chunks of at most 256 pairs |
| `g_alternateMicroprogram` (D_00215C60) .. `g_alternateMicroprogramEnd` (D_00217348) | the same for the alternate program |

Each block is followed by zeros (VIF NOPs) up to the next quadword. In retail the section is
21,840 bytes (US 0x211E10..0x217360, PAL 0x2132D0..0x218820); ours is a different size, and the
names take the addresses of our labels.

### How the EE sends it

- **At startup.** Two startup initializers, SendVif0StartupPacket and SendVif1StartupPacket, set
  bit 0x40 (TTE: the tag's upper half is sent as VIF codes) in the VIF0 or VIF1 channel's control
  word, send the chain, wait for it and clear the bit. VU0 then holds its whole program; VU1 has run
  its startup program (below).
- **Per draw group.** Each group marker's prepare function (PrepareBasicGroup, PrepareBackgroundGroup,
  PreparePortraitGroup, PrepareStandardGroup, PrepareUnzoomedGroup; PrepareAlternateBlockGroup
  for marker rows 5, 9, 14 and 15) and WriteGsFinishPacket call AddDmaRefTagIfChanged(writer,
  start, end): when `start` differs from the last block sent, it adds a DMA `ref` tag of
  `(end - start + 15) >> 4` quadwords at `start`. Both blocks load at VU1 address 0: the alternate
  block overwrites the group program, and the next group block restores it.
- **Starting a program.** VU1 programs start from MSCAL or MSCALF codes in the VIF1 stream, written
  by WriteVifMscal and WriteVifMscalf (`address / 8 | 0x14000000` or `0x15000000`) and by
  VifPacketWriter::StartMicroprogram in DrawModelPart. The address is the value of an absolute
  symbol `D_0000XXXX` (config/names/data.tsv), whose name is retail's address of the entry and
  whose value, in the build, is our label's. The VU0 programs start from `vcallms` in two
  functions (below). No other MSCAL, MSCNT or `vcallms` exists in the executable's code or data.

### What the EE depends on

- The six section names: the two chain starts (sent as DMA chains: each must begin with a tag,
  16-byte aligned) and the two blocks' starts and ends (16-byte aligned starts; a block's size is
  rounded up to a quadword, so the bytes after its end up to the next 16-byte boundary are sent too
  and must be harmless VIF codes: zeros are NOPs).
- The 32 VU1 entries the EE passes to MSCAL (the `D_0000XXXX` symbols of the tables below), which
  `src/vu/section.vsm` exports under their readable names.
- The VU0 `vcallms` immediates 0x10, 0x60 and 0x168, which are in the C (include/vu0.h's helpers,
  used by FilterParticleVerticesVu0 and CollectLightsForSphere): VU0's entries must stay at those
  addresses.
- The group block and the alternate block are each a whole program image for VU1 address 0 and
  above, and each entry belongs to one of them (the tables below). A draw sends the block its
  entries need before them.
- The VU1 startup program leaves vf1 = (1, 1, 1, 1), and the group program reads vf1 without
  setting it (g_litBatchSecondProgram).
- VU1's data memory layout of the next sections, which the EE writes.

## VU0

The VU0 program is loaded once. Its entries:

| Entry | Started by | Inputs | Outputs |
|---|---|---|---|
| 0x000 | the startup chain's MSCAL 0 | | (ends at once) |
| 0x010 | FilterParticleVerticesVu0, `vcallms 0x10` once per particle (Vu0::ParticleFilter) | vf31..vf28 the rows of a matrix, vf27.x the time step, vf26 and vf25 the running minimum and maximum, vf24 the particle's velocity (w: its expiry time), vf23 its position | vf22 = the velocity transformed by the matrix's three rows plus its fourth row (w kept), vf21 = position + that velocity times the step (w kept), vf26 and vf25 widened by the new position |
| 0x060 | CollectLightsForSphere for a group of point lights (ConeVolume::mode 1), `vcallms 0x60` | vf31 the sphere (center, radius), vi3 the group's first slot, vi4 its count; VU0 data memory from slot vi3: one quadword per light (the light's position negated, its range), written by UploadLightVolumes with one V4-32 UNPACK through VIF0 at address 0 | vi2: bit (count-1-k) set when light k's range reaches the sphere (squared distance against the squared sum of range and radius) |
| 0x168 | the same for spot lights (modes 2 and 3), `vcallms 0x168` | the same, six quadwords per light (ConeVolume::planes: the cone's four sides, its far and its near plane) | vi2: bit (count-1-k) for each light whose volume the sphere touches |

The EE reads only the low `count` bits of the light tests' mask; the bits above may hold anything.
The particle filter keeps every register it does not output. The programs use the integer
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
| 0x00..0x0A | FlushVertexBatch (the batch's own first 0xB0 bytes) or DrawModelPart (the part's header) | the transform (0x00..0x03), its rigid inverse (0x04..0x07), the fog terms (0x08, ComputeCameraFogTerms: x is 2^23 plus the fog's constant term, a float whose low mantissa bits carry the integer; y the term multiplied by min(1, z / depth); z the fog's near distance; w x + 0x9000, the base of a vertex the clipper redraws), the alpha scale each vertex's alpha is multiplied by, lighting mode, light count and strongest light (0x09; lighting mode -1 unlit, 1..3, or 4 with lights), the world value (0x0A.w) |
| 0x0B..0x0D | the packet builders (V4-16) | the unpack header: the first array's address (0x0B.x), the second's or the first frame's (0x0B.y), the bone matrices' and weights' addresses (0x0B.z, w), up to four frame (GIF data) addresses (0x0C), the array stride (0x0D.x: 3 unlit, 4 lit); the programs keep flags in 0x0D.y..w |
| 0x0E..0x11 | the prologue programs | the transform combined with the camera (written by g_flushBatchProgram / g_outlineMode0Program) |
| 0x16..0x23 | per pass | the parameters of one pass: a light's color, falloff lines and its mode's data (RefreshConeVolumeShape), the node link's offset (V2 at 0x16), a morph weight's index (S-32 at 0x16 or 0x1D), an extra stream's matrix (0x16..0x19), the range record's uniforms (0x16..0x1B) |
| 0x24.. | the packet builders | the vertex arrays, interleaved with STCYCL: three quadwords a vertex unlit (UV, color, position; position w is the integer base plus 32768 for a strip restart, else 28672), four lit (normal or UV, color, second color, position); then the bones, weights, deltas and extra streams; then the frames: each a vertex GIF tag (NLOOP = the vertex count, EOP) and a state packet (a GIF tag of A+D writes and its data) |

The particle programs use their own layout in the same buffers (particle_system.cpp,
`ParticleVuAddress`): layout at TOP+0, four curves at 1..4, view at 5, draw parameters at 6, the
frame matrix at 7..0xA, fade at 0xB, texture register writes from 0xF, colors ending at 0x30, a GS
state packet at 0x30, points from 0x34 in ten-quadword slots.

### The startup program

Run once by the startup chain: it sets vf1 to (1, 1, 1, 1) and ends. The group program relies on
vf1 keeping that value; no program writes vf1.

### The group program (`g_groupMicroprogram`)

The same programs serve batches (game_progress.cpp) and model parts (placed_object_model.cpp); a
draw runs them in this order: a prologue, the optional passes, a tail, and a finishing program
started with MSCALF so that it waits for the GIF. "What it does" comes from the layout the EE's
builders give each program and from what the program reads, writes and kicks; [inference] marks
where it rests on the arithmetic alone. The address names are retail's entry addresses.

| Name | Address name | Started by | What it does |
|---|---|---|---|
| g_flushBatchProgram | D_000018C0 | FlushVertexBatch, WriteStripMeshMscal (mode 0) | prologue: multiplies the batch's transform (TOP+0..3) by the camera (4..7) into TOP+0xE..0x11 |
| g_stripMeshMode1Program | D_000018F8 | WriteStripMeshMscal (mode 1) | prologue of mode 1: writes a fixed header and transform (TOP+0..0xA, 0xE..0x15) without reading memory [inference: a part drawn in screen space] |
| g_nodeLinkProgram | D_000027C0 | BuildStripMeshPacket, BuildLitStripMeshPacket | adds the V2 at TOP+0x16 to the first array's x and y of every vertex [inference: a texture scroll] |
| g_skinWeightProgram | D_00002008 | the strip builders | blends each vertex position by its bone weights and the bone matrices (TOP+0xB.z, w) |
| g_litSkinWeightProgram | D_00002088 | BuildLitStripMeshPacket | the same for the normals, renormalizing them (ERLENG) |
| g_positionDeltaProgram | D_000023B8 | the strip builders, once per morph weight | adds a morph target's position deltas, scaled by its weight |
| g_normalDeltaProgram | D_000023D8 | BuildLitStripMeshPacket, once per weight | the same for normals |
| g_normalDeltaFinishProgram | D_000023F0 | the same, after the weights | renormalizes the normals |
| g_extraStreamFirstProgram | D_00003A80 | the strip builders | transforms an extra vertex stream by the matrix at TOP+0x16 and the camera |
| g_unlitExtraStreamSecondProgram | D_00003A90 | BuildStripMeshPacket | the second extra stream, unlit |
| g_litExtraStreamSecondProgram | D_00003AA0 | BuildLitStripMeshPacket | the second extra stream, lit |
| g_litBatchProgram | D_00000288 | BuildLitVertexPacket, BuildLitStripMeshPacket | starts the lighting: by the lighting mode (TOP+9.y) the vertex colors of modes 1..3, or the flags for the light passes of mode 4 |
| g_coneProgramMode0 | D_00000BF0 | a light's stored packet (RefreshConeVolumeShape) sent by DrawModelPart or a batch | [inference] adds a directional light's color to each vertex by its normal and the light's falloff lines |
| g_coneProgramMode1 | D_00000D30 | the same | [inference] a point light: distance falloff from the light's position |
| g_coneProgramMode23 | D_00000EF0 | the same | [inference] a spot light: projects each vertex through the cone's view (TOP+0x1C..0x1F) and applies its ramps |
| g_litBatchSecondProgram | D_00001210 | BuildLitVertexPacket, DrawModelPart | turns the accumulated light into the vertex colors (uses vf1) |
| g_unlitBatchProgram | D_00001A50 | BuildUnlitVertexPacket, BuildStripMeshPacket | tail: per vertex the clip-space position, its clip flags, 1/w and the screen position written back into the arrays |
| g_unlitKind4BatchProgram | D_00001A80 | BuildStripMeshPacket (mesh kind 4) | the same for kind 4 |
| g_litBatchThirdProgram | D_00001AB0 | BuildLitVertexPacket, BuildLitStripMeshPacket | the same for lit vertices |
| g_unlitBatchFinishProgram | D_000002F8 | BuildUnlitVertexPacket (MSCALF), BuildStripMeshPacket | finishing: kicks the frame's state packet, then the vertices as a GIF packet behind the frame's vertex tag; [inference] clips the triangles the tail flagged and kicks them as fans |
| g_unlitKind4BatchFinishProgram | D_000036D0 | BuildStripMeshPacket (kind 4) | the same for kind 4's three frames |
| g_litBatchFinishProgram | D_00000010 | BuildLitVertexPacket (MSCALF), BuildPartVifPackets, DrawModelPart | the same for lit batches, a pass per frame |
| g_litBatchSecondFinishProgram | D_000000F0 | BuildPartVifPackets | a lit part's second finishing pass |
| g_rangeRecordProgram | D_000003B0 | BuildRangeRecordPacket | draws a range record's slab: the linked mesh through the slab's own view-projection (uniforms at TOP+0x16..0x1B), clipped and kicked |

### The alternate program (`g_alternateMicroprogram`)

Sent by PrepareAlternateBlockGroup (marker rows 5, 9, 14, 15). Besides the particles, it holds the
programs of the models' outlines: the ink lines along a part's silhouette, drawn after its strips
(BuildOutlinePacket, DrawModelPart). They are unrelated to the finishing programs' outline mode
(group_finish.vsm, B_CollectOutline and B_FillOutline), the clipped polygon fan of kind-4 strips.

| Name | Address name | Started by | What it does |
|---|---|---|---|
| g_plainParticleProgram | D_00000000 | WriteParticlePacket (plain particles) | turns each point (ten-quadword slot) into a camera-facing sprite with its color and size from the curves, and kicks one packet |
| g_stretchedParticleProgram | D_00000398 | the same, stretched | the same, each sprite drawn along its velocity (cross products, ERLENG) |
| g_spinningParticleProgram | D_00000880 | the same, spinning | the same, each sprite turned by its spin (ESIN, ESQRT) |
| g_outlineMode0Program | D_00000FA0 | WriteOutlineMscal (mode 0) | the same prologue as g_flushBatchProgram |
| g_outlineMode1Program | D_00000FD8 | WriteOutlineMscal (mode 1) | the same as g_stripMeshMode1Program |
| g_outlineMorphProgram | D_00001298 | BuildOutlinePacket, once per morph weight | adds the weight's deltas, times the weight, to the outline's vertices |
| g_outlineEdgeProgram | D_00001368 | BuildOutlinePacket | skins and projects the outline's vertices, kicks the state packet (TOP+0x18), then for each edge record (a, b, c, d) whose far corners a and d lie on the same side of b-c on screen (the faces (a, b, c) and (d, c, b) turn opposite ways: a silhouette edge) writes the edge b-c, pushed out a little, into a pair of GS lines (an antialiased blended line, then a depth-only one; tags at TOP+0x1B and 0x23, alternating) and kicks them |
| g_outlineEndProgram | D_00000ED8 | BuildOutlinePacket | ends at once (the last MSCAL of the packet) |

### The versions

The two versions' sections differ in one value: the second guard-band constant the clipper's
setup loads into the I register, 18.1 in US and 15.8 in PAL [inference: the screen's height, 448
against 512 lines]. The section source sets it per version (`GUARD_BAND_Y`, below).

## Rules the programs follow

Retail's programs never do the following, and a program that does can work in a simulator and
still fail on the hardware or in an emulator:

- The upper and lower instructions of one pair must not write the same VF register, whatever
  the fields: one of the two writes is lost.
- The pair with the E bit and the pair after it must be empty (NOP and NOP, no I load).
- An XGKICK must come at least 4 cycles after the last store into the packet it kicks.
- A register field nothing has set since power-on (no program, the startup chain or the EE)
  holds an unknown value, which must not reach a kicked packet, a branch, a jump, an address or a
  VU0 output. vf0 is set from the start; vf1 is (1, 1, 1, 1) from the startup program.
- The EE reads the particle filter's outputs (vf21, vf22, vf25.xyz, vf26.xyz) with SQC2 and
  QMFC2 after its `vcallms` without waiting for the program to end, so each must be ready no
  later after the start than retail's (the light tests' mask is read after a CTC2.I, which
  waits).
- A conditional branch (IBEQ, IBNE, IBLTZ, IBGTZ, IBLEZ, IBGEZ) must not test a VI register that
  the lower instruction of the pair just before it wrote (retail does so only once, and the
  hardware's behavior there is not established).

The timing the programs rely on, from ps2tek and from retail's own programs: a reader of a vector
field written by an FMAC instruction less than four cycles before stalls; integer results are
ready the next cycle, integer loads after four; branches and the E bit have one delay slot; Q is
written 7 cycles after DIV and SQRT and 13 after RSQRT; MAC, status and clip flags become visible
four cycles after the instruction that sets them; the I register loaded by a pair is seen from
the next pair.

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
  opcodes and fields were read from retail's microcode, where every one is consistent: each of
  retail's 2,702 pairs decodes and encodes back to its own 64 bits under these tables. Of the EFU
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
names are); `--symbols` lists every symbol with its value.

### The section source

`src/vu/section.vsm` is the build's `.vutext`. It holds the section's layout, the per-version
guard-band constant (`GUARD_BAND_Y`, 18.1 or 15.8, which the clipper loads with
`loi GUARD_BAND_Y`) and the exports, and includes the programs: each part file holds only pairs,
labels and constants, its image starting at address 0 (`vu0.vsm` in `vu0_main`,
`vu1_startup.vsm` in `vu1_init`, `group_main.vsm` then `group_finish.vsm` in `vu1_group`,
`alternate.vsm` in `vu1_alternate`). All files share one namespace of labels; the entries are
labeled by their readable names from config/names/data.tsv, which the build turns into the EE's
address names.
