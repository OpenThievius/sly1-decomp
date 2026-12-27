# How the compiler builds retail's code

The research behind the matching: how the compilers and flags were chosen, what the assemblers do
to the bytes, and how GCC 2.95's passes turn C++ into retail's code. [docs/TOOLCHAIN.md](../../../docs/TOOLCHAIN.md)
has the compilers, flags and pipeline the build uses; this folder has the evidence, one file per
compiler pass. When a comment or a note cites a section of docs/TOOLCHAIN.md that it no longer
has, the section is in one of these files: search this folder for its title.

- [The VU0 helpers](vu0-helpers.md)
- [The MMI and system helpers](mmi-system-helpers.md)
- [Reloads and stores](reloads-and-stores.md)
- [Loops](loops.md)
- [CSE](cse.md)
- [GCSE](gcse.md)
- [sched1](sched1.md)
- [Conditional moves (jump.c)](conditional-moves.md)
- [Jumps: what compiles like a goto](gotos.md)
- [Alias classes in the schedule](alias-classes.md)
- [Stack slots](stack-slots.md)
- [Shapes of large functions](large-functions.md)
- [Constants in one very long block](long-block-constants.md)
- [Still to qualify](still-to-qualify.md)

## The compiler the game was built with

The game is C++ compiled by **SN Systems' GCC 2.95.3 for the PlayStation 2**,
with `-O2 -G0 -fno-exceptions -fno-rtti -mvu0-use-vf0-vf15` (a few files
`-vf30`). The EE GNU assembler of the same period assembled the output.

The test, run on 2026-10-28: seven retail functions of `SCUS_971.98`. They are
a list push, a loop that adds an item only when it is missing, a pop, two calls
that pass a data address, a float update, and one function with saved registers
and a local object. All seven come out EXACT with this compiler, for US and PAL.

Every candidate is a folder under `lib/gcc-lib/ee/` of Sony's PlayStation 2 SDK:

| Folder | Banner | Result on the seven |
|---|---|---|
| `2.95.3` (SDK 2.4) | GCC 2.95.3 SN BUILD 1.14 | 7 EXACT; config/cflags.tsv uses this one |
| `2.96-ee-001003-1` (SDK 2.4) | GCC 2.95.3 SN BUILD v1.07 | 7 EXACT |
| `2.95.2` (SDK 2.4) | GCC 2.95.2 SN BUILD v2.74 | 7 EXACT |
| `2.9-ee-991111` (SDK 2.4) | GNU 2.9-ee-991111b/r4 (Sony's) | 2 EXACT. It emits tail calls (`j`, not `jal`) and saves registers in 8 bytes; retail saves 16 (`sq`) |

The seven cannot separate the three SN builds. SN BUILD 1.14 was the working
choice because other 2002 games of the time used it; the near misses confirmed
it on 2026-11-11. Of the 48 functions then in `matching/nonmatching/`:

- 30 got the same score under all three builds;
- 18 got worse under v2.74 and v1.07, mostly by changing size. Examples:
  func_001D5678 was 99.9% under 1.14 and `size differs` under both others;
  func_001930B8 dropped from 77.2% to 54.2%;
- none got better under another build.

So the walls left then did not come from a file compiled with a different
release; all of those functions have matched since.

### Flags and options

| Option | What it does here |
|---|---|
| `-fno-exceptions` | Without it, each file gets C++ exception frame records in `.data`. Retail has just four, all in library code. |
| `-fno-rtti` | Retail's game vtables (method tables of its C++ classes) begin with a zero word, where RTTI would put the type descriptor. GCC 2.95 with RTTI fills that word and emits descriptors, so a whole file with classes stops matching. Matched game files build identically either way. The library's vtables (the runtime's `bad_alloc` and its exception classes) do fill the word; they use their own compiler and rows. |
| `-fdata-sections` | Added where a tool compiles a file to check its functions one by one (matching/tools/check.py, a worker's attempt, a near miss), so that it can find each global the file defines by its section. The build compiles each whole file of `matching/layout/us/files.tsv` without it, as the original was. No compile gets `-ffunction-sections`: functions share one `.text`, as in the original, and the tools find each by its symbol. |
| `-mvu0-use-vf0-vf15` | Opens the VU0 registers to the compiler; details below. |

The preprocessor is `cpp.exe` from the toolchain. tools/compile.py passes it
the macros the compiler driver would define.

#### `-mvu0-use-vf0-vf15`

- With it, constraint `j` (class `VU_REGS`) assigns $vf1..$vf15 to 128-bit
  values. The compiler then loads, stores and moves them on its own (lqc2,
  sqc2, qmtc2, qmfc2).
- Without it the class has no registers, and an asm naming it fails to compile.
- It also moves register choices in a few functions that have no VU0 code.
  That is how it got pinned to every file. Only one game function differed:
  DetectFloorSensorTouch. It had a local that stood for a constant. Written
  plainly, it matches with the option and fails without it.
- Retail's compiled C goes up to $vf13 ([The VU0 helpers](vu0-helpers.md)).

The range also feeds loop.c's threshold: 64 + N for a loop containing a call.
Some files therefore have their own row with `-mvu0-use-vf0-vf30`:

| File | Why |
|---|---|
| src/game/particle_system.cpp | func_0013AD80's frame loop matches retail only at a threshold of 87 to 94. Nothing else in the file changes with the range. |
| src/game/vehicle_effects.cpp | Split out on 2026-11-12 for func_001D9488 (retail only at a threshold of 94 to 96). It sat between two files whose functions need thresholds of 79 to 83 and 79 to 88. |
| src/game/curve_segment.cpp | Split from placed_object.cpp for func_00130C58. |
| src/game/font.cpp | Since 2026-12-05. The font classes' methods are real virtual functions, and the compiler writes both of the file's vtables (include/font.h). A virtual call keeps the vtable entry's address in a register of its own: one insn per call more than the explicit-table form it replaced. That puts DrawAlignedText's draw loop at 80 insns, and retail hoists the loop's constant 2, which needs a threshold of 80 or more. func_0015C638 needs 86 or more and func_0015E318 83 or more, so the whole file is retail's from vf22 to vf30. DrawAlignedText and DrawFontString no longer need locals standing in for their constants. |
| src/game/world_contacts.cpp | Since 2026-12-23. Two functions match in plain C++ only above the default. UpdateWorldContacts (func_00138C00): the loop over a body's contact rows has 79 insns, and retail hoists its four constants (the settled state and three flag masks), each lowering the threshold by 3; it needs vf24 or more. SortSweepAxes (func_001389D0): retail hoists the stride of `self->sweepAxes[axis]`; it needs vf21 or more. At the default range they matched only with locals standing in for the constants. The file's other functions are the same at both ranges, in US and PAL. |
| src/game/trail_ribbon.cpp | Since 2026-12-23. With it DrawTrailRibbon indexes the ring's points and writes its constants in place; under vf15 it matched only with the point size, the 0 and the 255 in locals. The file's other functions are the same either way. |
| src/game/script_builtins.cpp | Since 2026-12-23, for SampleScriptAnimation's inner loop (67 insns in pass 1, a call: threshold 64 + N). The `48` of `&rotations[i]` (sizeof(Mat3)) is its sixth invariant, after five moves of 3 each, with life 1 and savings 1: at vf17 the threshold is 81 - 15 = 66, under 67, and the `.loop` dump says `not desirable`, so the multiplication is no giv until pass 2 and its registers come after the other three; from vf18 (82 - 15 = 67) it moves in pass 1, `giv reg 173 ... mult 48` is reduced there with the others, and the code is retail's. The `.gcse` dumps of vf17 and vf18 are the same, and every function of the file is EXACT in US and PAL at vf18 and vf30. At vf15 only a byte offset kept in a local gave retail's code. |
| src/game/portrait_window.cpp | InitPortraitWindow's loop over the scan lines hoists two constants, which needs a threshold of 92 or more (vf28 to vf31); below that it matched only with locals standing in for them. Every other function of the file is the same with either range. |
| src/game/object_group.cpp | Since 2026-12-23, for LoadObjectGroup's loop over the overrides (75 insns in loop.c's pass 2, a call: threshold 64 + N). Retail loads `DEFAULT_OUTER_FADE_DISTANCE` before the loop. The constant has life 1 and savings 1 and comes after two moves of 3 each: at vf15 the threshold is 79 - 6 = 73, under 75, and the `.loop` dump says `not desirable`; at vf17 (81 - 6 = 75) it moves. That one move is all the plain form lacks at vf15, where it matched only with the constant in a local. The file's other functions are the same either way, in US and PAL. |
| src/game/aim_reticle.cpp | Since 2026-12-23, for DrawAimReticle's loop over the corners (66 insns in pass 1, a call: threshold 64 + N). The 1728 of `ScreenToGs::X` (GS_FIELD_LEFT) is its seventh invariant, after six moves of 3 each, with life 1 and savings 1: at vf19 the threshold is 83 - 18 = 65, under 66, and the `.loop` dump says `not desirable`, so it moves only in pass 2, behind the 16 of GS_SUBPIXELS (life 12), and the two saved registers change places; from vf20 (84 - 18 = 66) it moves in pass 1 ahead of the 16, and the code is retail's (exact at vf20 to vf31). The `.gcse` dumps of vf19 and vf20 are the same. At the default range it matched only with GS_FIELD_LEFT in a local inside the loop. The file's other function is EXACT either way, in US and PAL. |

The threshold work is in [loops.md](loops.md), "A threshold of 94" and
"The splits on the threshold".

### The assembler matters

cc1plus does not expand macros or fix hazards; it leaves both to the
assembler, so the choice of assembler shows in the bytes. Compiled C is fed to
`ee/bin/as.exe`, which is what the compiler driver calls, with the driver's
options (`-G0 -O2`). Its behavior:

- It turns `move` into `daddu`, like retail. A current GNU as emits `or`.
- It puts no `nop` after `mtc1` before the register's use (`li.s`,
  `cvt.s.w`), like retail. `bin/ee-as.exe` is the same release
  (`2.9-ee-991111b`) in another build and does insert one. func_00158108 and
  func_001A7290 are EXACT with `ee/bin/as.exe` and with nothing else.
- It pads short loops for the R5900's short-loop erratum: nops go before the
  backward branch until five instructions precede it. This holds under
  `.set noreorder` too. `bin/ee-as.exe` adds no padding.
  - cc1 of both compilers already emits the four nops of a one-instruction
    delay loop (`for (i = 0x100000; i != -1; i--) {}`) by itself.
  - Retail's short loops, in the game and in Sony's libraries, carry the same
    padding. The CD library's waits (func_002030C0, func_002033D8) match with
    nothing added.
  - matching/tools/check.py shows every zero word (`objdump -z`). Without that, a run of
    nops folded into `...` and the padding looked absent on both sides.

GNU objcopy then reorders the object's symbol table the way modern ld expects.
It does not touch the code.

#### Its fragment-list miscount

Found 2026-11-08: this assembler counts wrongly where its fragment list
breaks. Retail's assembler did not.

- Code fragments live on an obstack. One chunk holds roughly 3992 bytes of
  straight-line code.
- When a chunk fills up inside the five instructions after a loop label, the
  assembler counts only the instructions in the label's fragment. It then pads
  any loop there, of five instructions or of ten, with up to five nops.
- A sweep put 0 to 3000 filler instructions in front of a 5-instruction `bne`
  loop. Nops appeared at 994 to 998, 1992 to 1996 and 2990 to 2994 only.
- Any earlier directive that closes a fragment (`.p2align`, even when there is
  nothing to pad) shifts the breaks. So a function's C can be EXACT on its own
  and still displace its file. Cases: func_001BC0E0, where StartSoundEffect's
  16-byte copy loop got five nops and func_001BFFC8 ended up 0x18 late; and
  func_001579B0, with three nops in func_00158F80's loop.

Retail shows none of it. In retail .text, a backward branch whose loop has no
other branch or jump never has two or more nops before it unless the loop is
short, and no short loop has more nops than its count needs. A loop with an FPU
operation (`neg.s`) gets no padding at all: func_00153A50's 4-instruction list
walk at 0x153B18. A call or another branch inside the loop also prevents it.
The rule therefore belongs to the assembler, and the project does not
reimplement it.

matching/tools/short_loops.py keeps the assembler in charge but avoids the miscount:

1. Each loop of compiled code is assembled by itself, in its own section, so
   it starts a fresh fragment list.
2. The nops it receives there are written into the text before its branch.
3. The branch is pointed at a forward alias of its label (`$LSLk = $Ln`, placed
   after it). The assembler cannot measure that distance, so it adds no nops of
   its own.

The matching build runs this on every compiled file whose assembler miscounts.
Both builds match with it, and it is what let func_001BC0E0 be linked.

A build of the assembler that counts across a fragment break, as retail's did,
needs none of it. short_loops.miscounts assembles a probe once per assembler, a
5-instruction loop 996 instructions into a section, where this one puts three
nops before the branch; with none there, the text goes to the assembler as the
compiler wrote it (2026-12-18: US and PAL MATCH with such builds of
2.9-ee-991111b's and Sony's June-2000 assemblers, and neither rewrite).

### Sony's library assembler

Sony's libraries went through a different assembler: Sony's own June-2000 build of
2.9-ee-991111-01's GNU as, which tests the flag of the instruction before a jump with `&`
where its released source has `&&`, and so fills slots that the source's build and
2.9-ee-991111b's leave empty. Every file compiled with 2.9-ee-991111, assembled by it with no
rewrite, is retail's (2026-12-13 and 2026-12-18, US and PAL MATCH). The matching
build uses it where tools/toolchain.py finds it (slot_filling_assembler, a probe of a store
before a return); elsewhere matching/tools/volatile_slots.py makes its moves in the text given
to 2.9-ee-991111b's, and both builds match either way. The build of the released source (the
`ee/bin/as` of the 2023 Linux package) behaves as 2.9-ee-991111b's here and is no substitute.

- **Volatile stores before a call.** 2.9-ee-991111 never puts a volatile store
  in a delay slot itself. It marks the store `.set volatile` (kept as a comment)
  and leaves the following `jal` to the assembler in reorder mode. Our
  assembler puts a `nop` in that slot. Retail's moved the store into it and left
  a store macro's `lui $at` ahead of the `jal` (func_0020FAF0, func_00210E00,
  func_00211348).
- **Return slots** (2026-11-08). In reorder mode, retail's assembler filled the
  slot of `j $31` with the single real instruction before it; ours leaves a
  nop. That instruction was a volatile store (func_001F7270 writing the serial
  port) or the `dsra $r,$r,32` that closes the compiler's two-instruction
  64-to-32-bit truncation, which the compiler never places in a slot on its own
  (func_002115F8, func_001F7390).
- **What stays put.** A load or a macro (`li`) is not moved; retail keeps a
  volatile load and a `li` ahead of a call (func_00202DA0, func_001F9AD8).
- **Volatile loads before a call** (2026-11-08). A volatile load just before a
  reorder-mode `jal` was moved into the slot too (func_00203B18's semaphore).
  The exception is a load that follows a label or a branch's slot (an
  instruction emitted under noreorder). GNU as never swaps a branch with an
  instruction after a label or after a noreorder one, so both loads in
  func_00202DA0 stay before their calls.

## The mpeg library's flags

Question, settled on 2026-11-13 (w52-c): was func_0020BB18, then the last unmatched
function (its near miss differed in 102 words), built with
settings different from the row shared by the six mpeg files (`-O2 -G0
-fno-exceptions`, 2.9-ee-991111)?

### Method

- Each setting compiled all of src/sdk/mpeg_decoder.cpp, using a scratch copy
  with the near miss in place of its INCLUDE_ASM. The other five files were
  compiled unchanged. Every function was scored against retail.
- Counting differing words by position inflates a one-instruction shift. So
  func_0020BB18 was also scored by instruction edits (difflib over the
  disassembly). Under the row it has 15 edits.
- Scripts and results: matching/build/swarm/w52-c/ (sweep.py, run.py, dd.py), the
  worker's scratch folder.

What was tried:

- every `-f` option listed by this cc1plus's `--help`, on and off (about 70
  pairs);
- -O0, -O1, -O2, -O3, -Os, and -G1 to -G64;
- the MIPS target switches in its option table: int64, long64, long32,
  split-addresses, mips-as, gas, rnames, gpOPT, stats, memcpy, soft-, hard-,
  single-, double-float, fp32/64, gp32/64, abicalls, half-pic, long-calls,
  embedded-pic and -data, mad, fix4300, 4650, 3900, 5900, 5400, check-zero- and
  check-range-division, debug and debuga to debugi, entry,
  align-loops/-jumps/-functions, -mips1 to 4, -mabi= and every -mcpu= it
  accepts, -mvu0-use-vf0-vf15/30/31;
- -g in seven forms, -p, -a, and -ffixed- and -fcall-saved/used- of free
  registers.

That is 252 single settings. The ten that moved the function at all were then
each paired with every other one (1995 pairs). The singles were also run with:

- the Linux 2.9-ee-991111-01 cc1plus;
- SN's 2.95.3 as a control (2.95.2 and 2.96-ee-001003-1 at the row only);
- `cc1` of both 2.9 builds, compiling the function alone as C (with typedefs
  for its structs). The whole file is not valid C without rewriting most of it:
  it declares after statements and uses distinct struct types in prototypes.

### Findings

**The matched functions fix the row.** The library has 104 matched C
functions: 38 in mpeg_decoder.cpp, 48 in mpeg_ipu_decode.cpp, 7 in
mpeg_bit_reader.cpp, 7 in mpeg_demultiplexer.cpp, 4 in mpeg_macroblock.cpp.
mpeg_motion_compensation.cpp is assembly only. 66 settings alter at least one
of the 104. Among them: the -O level, the schedulers, delayed branches, the
frame pointer, -mcpu, -mlong-calls, -fpic, -G16 and higher, gcse and edge-lcm,
strict aliasing and the argument-alias family, expensive-optimizations,
force-mem, regmove, the cse jump-following options, rerun-cse-after-loop,
thread-jumps, inline and inline-functions, -fvolatile and -fvolatile-global,
sched-interblock and sched-spec. mpeg_ipu_decode.cpp reacts to nearly all of
them, so the row is well fixed for the library as a whole. The functions of
mpeg_decoder.cpp react to fewer (not to -fno-gcse, -fno-edge-lcm, -O3,
-finline-functions).

**Settings they leave open.** 137 settings change none of the 104. Apart from
restated defaults these are -G1 to -G8, -fno-peephole, -fno-caller-saves,
-fno-function-cse, -fno-defer-pop, -fno-strength-reduce, -fno-rerun-loop-opt,
-fno-edge-lm/-sm, -fno-move-all-movables, -ffast-math, -ffloat-store,
-fno-live-range, -mlong64, -mgp64, -mfp32, -mips4, -mabi=64, -msingle-float,
-mno-mad, the VU0 range and -g. Under each of these func_0020BB18 has exactly
the row's bytes, so it cannot vouch for any of them either.

**func_0020BB18 itself.**

- It is identical to the row's output under 176 single settings.
- Under all others it moves further from retail. The best is 16 edits
  (-fstack-check and -malign-jumps=3), then 19 (-fno-gcse and -fno-edge-lcm).
  No pair does better than the row.
- An earlier note called some settings closer by differing words. By edits they
  are further: -fno-expensive-optimizations (42 words, 32 edits), -mcpu=r3900
  (49, 28), -fno-schedule-insns2 (56, 48), -Os (61, 37). Each removes one
  instruction, which realigns the listing, and puts the `li s0,384` into the
  `bne` slot instead of the address.
- Retail's distinctive feature is `addiu v0,s8,1320` alone in the body's first
  cycle and copied into the slots of both the `bne` and the `beq`. No setting,
  single or paired, of either 2.9 build produces it, in C++ or in C.
- The Linux -01 build and the Windows build give the same bytes under every
  setting both accept. SN's builds stay at 63 edits with any flags.

**Conclusion.** The cause is not a build setting. The library's matched
functions fix the row; the settings they leave free do not affect
func_0020BB18; the settings that do affect it break matched functions and move
it away from retail. Its wall lies in the source ([sched1.md](sched1.md),
"A block whose first cycle holds one insn"); it matched with one stand-in statement, a named
exception in [matching/AGENTS.md](../../AGENTS.md).

## The exceptions' uses in src/

Every use of `ASSERT` (include/debug_assert.h) and every stand-in statement that
[matching/AGENTS.md](../../AGENTS.md) allows, with the section that shows why retail's code needs
it. The source's comments name no doc of `matching/`, so this list is where each use is
recorded; a new use adds its row.

| File | Function | What | Section |
| --- | --- | --- | --- |
| src/game/base_object.cpp | SuppressScriptEvent (func_00183668) | `ASSERT(0);` after the chain of returns in the queued-call walk | [cse.md](cse.md), "A reload after an if whose body returns" |
| src/game/binocucom.cpp | DrawBinocucomScreen (func_001366A0), PAL's definition under `VERSION_EU` | `ASSERT(p->count <= PAL_TEXT_LINE_CAPACITY);` before the walk over the copied line record | [gcse.md](gcse.md), "A frame address computed after a block move" |
| src/sdk/mpeg_decoder.cpp | AllocatePictureBuffers (func_0020BB18) | the stand-in test `if ((u32)firstTopField & (w & 15)) { handle->pictureWidth = 0; }`, never true | [sched1.md](sched1.md), "A block whose first cycle holds one insn" |

## Index of the techniques that matched

About 80 functions matched overnight on 2026-11-08/09. The techniques are
sorted below by the compiler pass they act on. The method: locate the pass in
the dumps and in GCC's source first, then write ordinary C++ that has retail's
property. Each item gives a function where it worked and, in quotes, the
section explaining it; search for the title or the function name.

### Signatures and declarations

- **Missing parameters are the most common hidden difference.** A parameter
  forwarded to a base method or a virtual slot adds a pseudo before the call.
  Reload removes its moves, but sched1 and global-alloc still count it. Check
  the callers' argument registers and the sibling methods' signatures
  (func_001EBF40 "A Load method's reader", func_00143418 "A time step passed
  on", func_0018AD88, func_00161B10, func_001719E8).
- **A surplus parameter is the reverse error** (func_001F5268). A near miss gave
  CollectFaceTreeSpans a seventh argument: the base pointer its two vertex
  addresses come from, since retail keeps that pointer in $t2. The copy
  `$t2 = verts` kills `verts`, giving it INSN_REG_WEIGHT 0, so sched1 schedules
  it before the two `verts + index` sums. `verts` then dies at the second sum
  and is tied to $a1 there, leaving a stray move to $t2 (4 bytes). Without the
  argument, local-alloc just finds $t2 free for `verts`. The other callers
  (collider_contact.cpp, camera.cpp) pass six. A register that retail sets only
  counts as an argument once the callers agree.
- **A prototype's parameter order** decides the order of the argument moves,
  because ints and floats go in separate registers. The callee cannot reveal
  it; the callers can (func_0013A128, func_0012C9E8, func_001E4888,
  func_00131198).
- **A `void` callee that really sets v0** alters sched2's dependents
  (func_00131198 "A call's result register ends a use's dependences"). A
  function whose return value no caller reads may still be the original
  (func_00211618).
- **A matrix returned by value** is g++'s named return value: every row goes to
  a local and then to the result (func_0018A040, func_00188B48, func_001BA5B0,
  func_001C6028).
- **An aligned field stored with `swl; swr`** is the file's first use of a global declared ahead of
  its type ([reloads-and-stores.md](reloads-and-stores.md), "An object declared before its type is
  complete").
- **A zeroed global at another place in `.data`** was first declared at another place in the file, by a
  header perhaps ([reloads-and-stores.md](reloads-and-stores.md), "Globals without an initializer
  lie in the order of their first declaration").
- **Use the file's true struct and pointer types.** A member load of a record
  carries an alias flag that a load from a cast array lacks (func_00191C78
  "Corner pointers read as a record's members"). Sony's compiler keeps stores
  of different types apart (func_001F7BE8 "A run of stores in two alias
  classes").

### Alias classes and memory (sched1, sched2)

- **The weight slot is a cast's copy.** `Vu0::Scalar`, `LoadScalar`,
  `FromFloats` and `ScalarInGpr` finish with `return Q((s128)r)`. g++ 2.95
  copies the register into a temporary flagged as scalar, which member loads
  never wait for (func_001D87C8, func_001C75B0, func_0017ABE8, func_001A00A0,
  func_0015BC78 "The weight slot is a cast's copy"). If a near miss stores into
  its own `Vec4 k` or `Slot`, pass `Vu0::Scalar(...)` straight through instead.
- **Call through the descriptor member** (`self->descriptor()->setVelocity(...)`), not
  through a cast array of function pointers. Then both sides of the alias test
  have a flag (func_001EB698). `RotateVecRows` and `Vec::LoadScalar` read
  rows and members as members (func_001980B0, func_001C75B0, func_001719E8).
- **A global read as `D[0]`** is a word of an aggregate and waits behind
  pointer stores (func_001CDB70; PAL func_eu_001AEC90 "A pointer global read as
  an aggregate's word").
- **Load a pointer or vector at its use**, or ahead of the frame stores. Then no
  register carries an address across a test, and no store delays the load
  (func_00199698, func_001A2D88 "A pointer read before the frame stores").
- **An extern const float, or FLT_MAX, becomes a second .rodata word.** Write
  the literal (func_00186BA8, func_001C57C8, func_0013BF68). check.py does not
  catch this; the full build does.

### Scheduling order (sched1, sched2)

- **Birthing rule.** adjust_priority boosts a pseudo that is set once and live
  at the end of the block (func_00179A68). Ties go to INSN_REG_WEIGHT, then
  the number of dependents, then INSN_LUID, which reflects where the insn was
  expanded.
- **Operands in insn order.** Name each weight next to its vector, or pass the
  vectors as `Vec::Of`, so the loads precede the slot stores (func_001A15D8
  "Operands in insn order", func_00191570). Declare a weight right before its
  use, not at the top; retail stores it late (func_001C3EB0, func_0018DDD8,
  func_0014A8F8).
- **Weight-first helpers.** The parameter order of a sum helper decides when
  slot stores are emitted (`MulAddX3WeightFirst`, `MulAddX2WeightFirst`; func_001DDE90,
  func_001218C0).
- **A store after a call at the end of a block** makes the jump depend on every
  insn. Write the store once, after the join, so the call ends the block
  (func_0017B8C0). The same shape lets a call end its arm, and flow's nop then
  takes an issue slot (func_0013BF68 "A call that ends an arm leaves flow's
  nop").
- **Conversion helpers** (`ToFloat`, `ToFpuFloat`; the notes also name `ToFloatViaBits`,
  `ToFloatFused` and `NormalizeOrMoved`, earlier forms that include/vu0.h no longer has) differ
  in latency, in unit, and in where the GPR comes from. Try
  another one (func_001D4348, func_00186230, func_00141D88).
- **Store, then scale in place** (`Q(*o) = Sum(..); Q(*o) = MulX(Q(*o), w)`).
  The dead store survives until flow2 and keeps the product out of the sum's
  register (func_00130540, func_001C6028).
- **sched1's weight schedules the store of a dying value first** (Sony's
  compiler, func_001F8290).
- **After reload, a tie goes to the store with more dependents.** A union
  member's store (alias set 0) has every class's stores behind it
  (func_001F8290; matching/docs/toolchain/alias-classes.md, "A store that conflicts with
  two classes").

### Register allocation (local-alloc, global-alloc, reload)

- **Global ranking = log2(refs) x refs / live length.** To change the counts,
  split an expression into two statements or name an intermediate
  (func_001F7390, func_0012C9E8 "A named operand of `>?`", func_00144BE8).
- **One variable used for two values or two loops** merges their conflicts and
  preferences (func_0016E738, func_00186568, func_001BBC38, func_0018AE38).
- **A block-local variable live across a call** grabs s0 first and evicts a
  long-lived value from it (func_001C9DE0 "A load hoisted over a conditional
  move takes a register from it").
- **A literal initial value, or equal constants at the start,** double a
  lifetime through REG_EQUAL (func_001BB290, func_0017C428 "a switch's default
  first", PAL func_eu_0015DF58).
- **Named local or literal** shifts a lifetime by one insn. A float constant in
  a named local is a user-variable pseudo and is scheduled early. Use the
  literal where the matched twin does (PAL func_eu_0015C5C0, func_eu_001AB2B0).
- **Two variables in one register:** read the near key before the call inside
  its arm (func_00185498).
- **A Vec named from a Vec result** adds a movti copy and one more reference
  (func_0016C528).
- **Reload's round robin one step off, with no extra reload in sight:** the
  original had repeated code that cross-jumping merged after reload. Write the
  tail twice rather than falling through (func_001F2840).
- **A dot product held in a saved GPR across calls is a float, not a vector**
  (func_00171238). Retail's `qmfc2 s0, vfN` after a Dot, followed by `mtc1 s0`
  for one FPR use and `qmtc2 s0` for each weight, is
  `f32 x = ToFloat(Dot(..))` used as `FromFloat(x)`. ToFloat's "=r" output and
  FromFloat's "r" inputs outweigh the single FPR use, so regclass prefers
  GR_REGS. A u128 Dot result kept across calls shows "VU_REGS or none" in the
  .lreg dump (set once or twice, ToFpuFloat included) and gets spilled.
- **A frame address passed to an inline function is not a GCSE expression,**
  so PRE does not keep it in a saved register across a guarded call
  (func_00171238, "A frame address passed by an inline call").
- **A ToBits store right before a load takes the load's register.**
  local-alloc's widened lifetimes keep the next value out of the qmfc2's GPR;
  `Vu0::StoreX` turns the qmfc2 into a reload. Two loops over the same three
  corners that share one counter variable get one register for their reversed
  counters (func_00191290 "A frame address PRE copies, StoreX's reload and one
  counter for two loops").

### Loops (loop.c, jump.c)

- **loop.c hoists an invariant when 80 x savings x lifetime >= insns.** For a
  loop with a call the threshold is 79, and it drops by 3 per move. A
  `const f32&` local at the top of the body, a named constant, or Vec versus
  u128 operands change what gets hoisted and in which pass (func_001CF158,
  func_001389D0, func_001D8E40).
- **Pass a weight by value** (`LoadScalar`) so loop.c does not hoist its
  address (func_0017E3C8).
- **`for (i = n; --i >= 0; )`** stops PRE from taking `n - 1` and reloads `n`
  ahead of each of several loops (func_00186568). `&recs[n++]` and `q[-1]`
  reduce differently (func_00148938).
- **A `continue`** leaves a label among the rolled tests, which keeps jump.c
  from copying the loop's exit test (func_001388A0).
- **Vec values in the body** keep cse_around_loop from folding the loop bound
  into a second register (func_001C4D60, func_00191C78).
- **Declaring a loop variable before its loop** puts its set in the preheader
  (func_001E4888).

### CSE, GCSE, jump and reorg

- **GCSE's hash table has (n+3)/2|1 buckets,** n being the insn count. PRE's
  pseudos come out in bucket order, which decides spill slots and callee-saved
  registers. Take T from the second "hash table (N buckets" line of the -dG
  dump, and tune the count with Vec/u128 forms or extra statements
  (func_001841D0, PAL func_0016AB38, func_00211618).
- **A loop test that reads a point through `Q`** leaves an address pseudo. CSE
  reuses it for the body's `&c` and PRE hoists it into a saved register. Use
  `Vu0::Vec::Of` in the test instead (func_001C8590).
- **One store in each arm** avoids a pointer copy and keeps a value that is read
  after the join. Cross-jumping merges the stores after reload (func_00126CB8,
  func_001D8E40).
- **A set written in the target's arm** lets reorg copy it into the delay slot
  (func_001CD870). jump.c lifts `x = 1` above a test when the else arm starts by
  setting x; write the set later (func_001C4D60).
- **A return in each branch** lets the tails merge ahead of the epilogue
  (func_0014DA98).
- **Assignments written once after an if/else** stop PRE from copying them into
  the arms (func_0013BF68, PAL func_eu_0015DF58).
- **A `b` over one load, with a copy of that load in the delay slot**
  (`b join; lw a0, N(s2)`, then `lw a0, N(s2)` at the else label), is an else
  arm whose set reorg moved into the first test's slot. The source is
  `if (..) { mode = 2; .. } else { mode = -1; }`, not `mode = -1;` ahead of the
  if (func_00171238).
- **A chained struct assignment reloads its middle operand** in C++, since
  `b->v = a->v = zero;` is an lvalue. The left pointer is loaded first
  (expand_assignment expands the target before the value), then `a`'s pointer
  again for the copy. Retail's early `lw a1` followed by `lw v1` shows this
  (func_00171238).

### Inlining

- **Constants of an inline setter** are substituted insn by insn. That yields
  retail's mixture of frame-relative and register-relative stores
  (func_001A7800 "A stack record filled by an inline").
- **Frame-address parameters of an inline layout helper** produce a new
  `addiu` at every call and take the buffer from a spill slot (PAL func_001316E8
  "Integration: an inline function's parameters and results"; func_00134B48).
- **A constant argument that is not an immediate** (a color literal) makes
  try_constants keep the inline frame's base pseudo, and CSE then holds it in a
  saved register. Pass a variable (func_001366A0 "One layout helper for three
  layouts"). In the same section: a pointer argument to an inline
  (`DrawFrameStyleBox(.., &g_gsPacketWriter)`) keeps its %hi live across the
  code before the call, which changes reload's spill registers.
- **A small struct copied into a local before every call of one function** is a class with
  its own copy constructor passed by value; a `const` record that one function copies is
  its local's initializer ([reloads-and-stores.md](reloads-and-stores.md), the last
  sections).
- **An inline's frame** is a single BLKmode temporary per call. Locals declared
  in an inner block release their slots when the block ends (func_00125138,
  func_001E4888). A Scalar's copy reuses an inner block's slot of the same mode
  (func_00158480 "A block's local slot taken by a Scalar's copy").

### Library code (Sony's 2.9-ee-991111)

- **Stores of different types never conflict.** Use the file's true pointer
  types (func_001F7BE8).
- **The frame is exactly the locals' size,** so a 256-byte frame means a
  256-byte local (func_00203FD0).
- **Use `volatile` only for words shared with an interrupt or another
  thread;** retail reloads those (func_00203548).
- The GCSE bucket order matches SN's (func_00211618 "Sony's compiler: the same
  bucket order").
- **A flag tested twice and recomputed at the second test** came from a
  variable copied from a loaded temporary. GCSE's copy propagation makes the two
  tests two separate expressions (func_001F8DB8, func_001F9028).
- **A local used by two loops gets one register.** Where retail's loops use
  different registers, they had separate variables.
- **A record cleared by a memset call and then filled with constants is a brace
  initializer.** The compiler clears it and stores the members in declaration
  order. A non-zero initializer for a union member adds a CLOBBER around which
  sched1 orders all the record's stores (reload then deletes it). A member with
  a constructor makes the initializer run at run time
  ([large-functions.md](large-functions.md), "A brace initializer's union member is a
  CLOBBER": the five ring records, func_001930B8, func_001549C8 and the two
  locals of func_001A1030).

### How to work

- Identify the mechanism first: find the pass in the dumps (-dS, -dl, -dg,
  -dL, -dG, -fsched-verbose-6) and in GCC 2.95.3's source. Only then try
  variants.
- Score again before you start; notes go out of date (constants, prototypes,
  a fix dropped in a merge).
- Predict before you compile, with the local-alloc and sched1 emulators and the
  GCSE table-size formula.
- A diagnostic probe that gives EXACT without being plain C++ (an empty
  `asm volatile`, a dead `else`, a volatile slot) proves a mechanism. Probes
  are never landed.

