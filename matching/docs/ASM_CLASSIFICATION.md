# Original assembly

Some retail code was not made from C, and some words are what the linker left of a function it
stripped. Compiling C to match those bytes would misrepresent where they come from, and the
build already keeps them from the disassembly. `matching/layout/us/original_asm.tsv` lists them, and
`matching/tools/progress.py` counts them as finished, apart from the exact C matches.

The rules below are ours, from the evidence in this game's bytes.

## What is counted

The progress report's `matched_functions` and `matched_code` include the listed functions of
kinds `handwritten` and `remnant`; the kind `inline` is C still to match (below).
The progress table of matching/README.md and `matching/tools/progress.py` show the two apart:

    4,807 of 4,807 functions, 100.00% of code (4,547 exact C, 260 original assembly; 0 C with inline assembly to match)

A function is exact C when `src/` defines it and the build links it and still prints `MATCH`
(`matching/tools/version_check.py` for PAL). A function cannot be both: `matching/tools/progress.py` stops if
`src/` defines a listed function, and `matching/tests/test_matching_tools.py` checks the table.

A PAL function is original assembly when its US counterpart (`matching/layout/eu/map.tsv`) is: the
same source, built for the other region.

Data can be original assembly too. `matching/config/<version>/original_data.tsv` (by hand) lists the
data no compiler made, and the reports count its bytes as matched data, as they count
original-assembly functions as matched code. The first row in each version is the `.vutext`
section (0x5550 bytes; US 0x211E10, PAL 0x2132D0): the VU microprograms, an executable section
(flags `AX` in both executables' section headers) made by the VU assembler, since cc1plus
cannot emit VU micro instructions. Its bytes still come from the disassembly. Decided by the
maintainer on 2026-11-11; `matching/tests/test_matching_tools.py` checks that each row is a whole
data unit, or a whole label of one, with no C global inside it.

The other rows are machine code for the kernel, which this program holds as bytes and never runs
where it is linked. They are the same bytes in both versions:

| Global | Bytes | US | PAL | Copied to | By |
|---|---|---|---|---|---|
| `g_alarmPatchCode` | 1856 | 0x276980 | 0x2800E0 | 0x80076000 | InstallAlarmPatch |
| `g_alarmHandlerCallerCode` | 40 | 0x2770C0 | 0x280820 | 0x82000 | InstallAlarmPatch |
| `g_launchPatchCode` | 1960 | 0x2771F0 | 0x280950 | 0x80074000 | InstallLaunchPatch |
| `g_tlbPatchCode` | 880 | 0x2779C0 | 0x281120 | 0x80075000 | InstallTlbPatch |

The three patches are programs of their own, linked there (their call tables hold addresses of the
copies). Parts are assembly, for the TLB's instructions, COP0, `ei` and `eret`; the rest, and most of
the launch patch, reads as compiled C [inference]. But no C of this program can give their bytes other
than as numbers, which is retail's code in the source: until 2026-12-24 src/sdk/alarm_patch.cpp,
launch_patch.cpp and tlb_patch.cpp held them so, as arrays. Now this build takes them from the
disassembly, and the game's build has its own alarm and TLB patches (src/asm/alarm_patch.s and
tlb_patch.s) and no launch patch (src/asm/launch_patch.cpp). The arrays begin their files' `.data` in
retail, so the files' rows in `files.tsv` start their data at the next global, `g_alarmPatchCalls`,
`g_launchPatchCalls` and `g_tlbPatchCalls`: the labels before it, which no C covers, come from the
disassembly like any other.

**Changing what the report counts is a policy change and needs the maintainers' review.** The
exact C count is kept visible so that nothing is hidden by it.

## The table

`matching/layout/us/original_asm.tsv`, written by `python3 matching/tools/classify_asm.py` and checked with
`--check` (both need `matching/asm/us/`; CI only reads the committed table). Columns: name, address,
size, kind, why.

Game code and Sony's libraries are both classified; a function matched in C is C and is left
out.

PAL's functions that US has count through their US counterpart. The game-code functions only PAL
has (matching/docs/VERSIONS.md) have no counterpart, so the same rules run over PAL's own code
(`matching/asm/eu/`) and write `matching/config/eu/original_asm.tsv` for them: today 6 remnants
(stray stack increments and lone words, like US's; the 2 `handwritten` of 2026-11-05, `max.s`
and `min.s`, are plain C since the rule for those changed, below).
`matching/tools/version_src.py todo` leaves them out. The library functions only PAL has (a `-` row of
`matching/layout/eu/map.tsv`; `version_src.only_here` lists game code only) go through the same rules
after the test for US's bytes: on 2026-11-13 one more remnant, func_0020A870 (68 bytes after PAL's
own "rom0:ROMVER" routines, `insn; nop` pairs of stack increments, stores and an `andi`, like US's
func_001F9638 and func_0020B208).

The US table holds 260 functions today: 109 `handwritten` and 151 `remnant`.

### handwritten

The function holds an instruction the compiler cannot emit, or other evidence says it was
written as assembly. The rules, with the functions each holds today:

- a VU0 macro-mode instruction (COP2: `vaddx`, `lqc2`, `ctc2`, ...): none (563 on 2026-11-01;
  they became leftovers on 2026-11-13, see "remnant", or were matched in C, see "inline"; the
  last two, the graphics library's ResetGsPaths and WaitGsPaths, on 2026-12-13, see "Two
  graphics-library functions examined");
- a 128-bit multimedia (MMI) instruction that no function matched in C contains: 19 (40 at
  first), all in the libraries (game code's last two, ComputeJetpackAnchor and
  ConvertRgbToHsv, matched in C on 2026-12-07 over `Vu0::FromFloats`). `mult1`
  is not one: the compiler issues the second of two multiplies to the EE's second pipeline as
  `mult1` (the 64-bit product, func_001FE890 in src/sdk/multiply.c, and the pad library's slot
  readers in src/sdk/pad.c matched with it), so matching/tools/todo.py counts it among the
  instructions the compiler emits, and the functions that held only it are code to match.
  The 19 left were examined on 2026-12-09 and are assembly on other evidence too. The 18
  motion-compensation routines of the MPEG library (src/sdk/mpeg_motion_compensation.cpp) each
  count their loop with a trapping `addi`, which neither compiler emits (no function of the 4,541
  matched in C has one; GCC writes `addiu`), return with `jr $ra; nop` though the delay slot could
  hold their last instruction, and AddAndClampMacroblock and ClampMacroblock load their clamp
  constant from `.text` (0x20DED0). ResumeFromSavedContext (func_001FAC00) reloads every
  register from the frame at `$k0` with `lq` and returns with `eret`: an exception return no C
  function can be;
- the disassembler's own "handwritten" mark: 83 (103 on 2026-11-01), among them the crt0 entry
  (func_00100008), func_001000C0 at the start of game code and the library's kernel call stubs
  (EnableInterrupts and WriteBackDataCacheRangeByTag, which it marked too, were matched in C on
  2026-12-13: "Three more library functions examined"; DisableInterrupts on 2026-12-18);
- a kernel, cache or system-control instruction (`syscall`, `ei`, `di`, `eret`, `mfc0`, `mtc0`,
  `cache`, `sync`) or a paired-pipeline instruction (`multu1`, `mtsa`, ...): none (35 on
  2026-11-01; the last, FillClearSpritePacket, matched in C on 2026-12-13). Neither compiler emits them from plain C; a function matched in C holds one only
  through a helper of `include/` (include/system.h);
- stores and `nop`s before the stack frame is set up (`swc1`, `nop`, then `addiu $sp`): none
  today (5 on 2026-11-01). Neither compiler ever schedules a store before its prologue, and no
  function matched in C does;
- a function whose code is, word for word apart from its relocations, a member of the
  toolchain's `libc.a` that was assembled from a `.S` source: 6 (the library's block copy and
  fill routines). The member's `.mdebug` section names its source file; only whether it ends
  in `.S` or `.c` is read, never its code, names or anything else (`sdk_assembly()`);
- a tail jump in game code, which the game's compiler never writes: 1 (func_001000B8).

The evidence these rules count (kernel and system instructions such as `ei`, stores and nops
scheduled before the stack frame, and the source names in the toolchain's `libc.a`) was decided
by the maintainers on #18. Three other possible signs are measured here and do not count:
`max.s`/`min.s` (g++'s `<?` and `>?` emit them; func_001EAC68 is word for word one, below),
`sqrt.s` (both compilers emit it for `__builtin_sqrtf`, so it is no proof of assembly; but always
followed by a NaN check that calls `sqrtf`, which no retail function has: retail's bare `sqrt.s`
is the helper `Fpu::Sqrt`, include/fpu.h) and a `nop` outside a delay slot (462 functions matched
in C had one on 2026-11-01).
`break 0, 7`, the compiler's divide-by-zero trap after a division, is plain C as well.

The MMI rule is evidence-based. Six functions that are matched in C contain `por`, the
compiler's 128-bit `|`, so `por` proves nothing and is in `COMPILER_EMITS`. An instruction is
added there only together with a function that is matched in C and contains it.

### inline

C with inline assembly (2026-11-07). An instruction the compiler cannot emit does not by itself
make a function hand-written: in most of these functions it sits in code GCC shaped. The function
has the compiler's own stack frame (`addiu $sp, $sp, -N` among its first four instructions, the
same N freed at its return), saves and restores registers, calls with filled delay slots, and
schedules the special instruction among its loads and stores; the special instructions are 1 to
5% of it. The same short sequences recur across hundreds of functions (`lqc2`/`sqc2` around a
vector, the three-term dot product `vmul.xyz vaddw.x vadday.x vmaddz.x`, `vwaitq vaddq.x
qmfc2.ni`): a library of small inline-assembly helpers, called from C. So these functions were
written in C, as retail's bare `sqrt.s` is (include/fpu.h's `Fpu::Sqrt`, matching/AGENTS.md).

- A function the rules above would call hand-written for a VU0, MMI or system instruction, or the
  disassembler's mark, is `inline` when it has the compiler's frame. A frameless leaf stays
  hand-written: its shape does not tell. Matching tells, though: on 2026-12-07, all 42 of game
  code's frameless VU0 leaves were matched as plain C over include/vu0.h's helpers and, as
  functions matched in C, left the table. One of them, AddWeightedVectors, first needed a helper
  of its own (MulXSumWeightsFirst); on 2026-12-10 MulXSum took that operand order instead, and
  the helper went.
- `max.s` and `min.s` are not evidence at all. g++ 2.95's GNU minimum and maximum operators
  (`a <? b`, `a >? b`) emit them as ordinary instructions under the files' own flags, which the
  scheduler moves and puts in branch delay slots as retail's are; func_001EAC68 is word for word
  `scale = scale >? __builtin_fabsf(a)`. (`-ffast-math` also emits them from `?:`, but it changes
  the bytes of functions already matched in 11 of the 18 files that hold them, so retail was not
  built with it.) A function whose only special instructions are these is plain C.
- The toolchain's `.S` members, a game-code tail jump and stores scheduled before the frame stay
  hand-written.

On 2026-11-07 this rule moved 547 functions in US (533 of game code, 14 of the libraries) and one
of PAL's own out of `handwritten`, and the 31 functions whose only special instructions were
`max.s` and `min.s` became plain C. All of them have since been matched in C over the shared
helpers of `include/` (matching/AGENTS.md, "Helpers"), and the table holds no `inline` row today. A
function of this kind is C to match, not finished: `matching/tools/progress.py` leaves it out of
the count, its file includes it with `INCLUDE_ASM` (not `ASM_FUNC`), and `matching/tools/todo.py`
lists it with the tag `inline`.

### remnant

A run of words the linker left of a function it stripped. It counts when:

1. it starts on an 8-byte boundary, where a stripped function began;
2. it holds no jump or branch;
3. nothing refers to it: no instruction or data in `matching/asm/us/` names it;
4. the code before it is finished: going back over earlier remnants, there is a `jr` and its
   delay slot, a tail `j`, or the start of game code.

The leftover rules come before the instruction rules (VU0, MMI, system): a run that has no entry,
no return and no caller is what the linker left, whatever its words are. On 2026-11-13 nine VU0
fragments moved from `handwritten` to `remnant` this way (func_0012B6A0, func_00159668,
func_001782A8, func_001A3AC8, func_001B8FE0, func_001CC3F8, func_001D70E8, func_001DB448,
func_001ED638: a stripped vector function's `addiu $sp` / `sq $a1` / `qmfc2.ni $v0, $vf1` tail, one
a lone `sqc2`; each after the `jr` of the function before, with no caller and no label in code or
data). No other row changed. They keep their address names and are written `LINKER_REMNANT(...)`.

A fragment that fails a test would stay unmatched, with the `fragment` blocker in
`matching/tools/todo.py`, as a boundary for a person to look at; none is left. 151 remnants are
in the table today.

### Two kernel-library functions examined (2026-11-08)

func_001FAA00 (src/sdk/tlb.cpp) and func_001F71D0 (src/sdk/request_thread.cpp) were `inline`
only through the disassembler's mark, and each has a feature no other function has, so they were
examined for whether they are assembly or C, for the maintainers to decide. The experiments were
kept in `matching/build/swarm/handwritten-research/` (not committed), each a copy
of the whole file with the function written in C, checked with
`SLY1_COMPILER=2.9-ee-991111 python3 matching/tools/check.py FILE FUNC --flags "-O2 -G0 -fno-exceptions"`,
the files' own row in config/cflags.tsv.

What the disassembler's mark means: spimdisasm marks a function "Handwritten" when any one of
its instructions is one rabbitizer's `isLikelyHandwritten()` accepts (COP0 moves, `syscall`,
`cache`, `eret`, ...). Checked with the project's rabbitizer 1.16.2: `mtc0 $zero, $6` and
`syscall` are flagged, `sync.p` and `daddu $t9, $zero, $zero` are not. The mark is about one
instruction, says nothing of the code around it, and an inline `__asm__` gives the same
instruction and the same mark. The kernel library has no archive in the toolchain (only libc.a
and libm.a, `ARCHIVES` in matching/tools/classify_asm.py), so the `.S`/`.c` test does not apply to
either function.

**func_001FAA00, 500 bytes: compiled C with a local register variable for its counter and two
inline `mtc0 $6; sync.p` (the TLB's Wired register), high confidence.**

For assembly:

- the counter lives in `$t9`, caller-saved, across all four loops' `jal func_001FA9B0` and, on
  the overflow paths, across `PrintToOutputHook` and `TerminateProgram` (`daddu $t9, $zero,
  $zero` in the delay slot at 0x1FAA64, read at 0x1FAA7C after those calls). GCC never
  allocates a caller-saved register to a value live across a call;
- `mtc0 $x, $6` and `sync.p` occur nowhere else in retail;
- the same library's assembly uses `$t9` freely (func_001FA7D8, the cache routine, keeps its
  mask in it), so the register is in its authors' style. Weak: that routine is a leaf.

For C:

- the C below, compiled with the file's flags, is **EXACT** (all 125 words), and its
  neighbor func_001FA9C0 stays EXACT in the same unit. Its only unusual line is
  `register s32 i __asm__("$25");`. The same C with a plain `s32 i;` gives the compiler's own
  choice: the counter in `$s2`, a fourth saved register (`$s3`), a 0x50 frame and 504 bytes. So
  `$t9` is exactly what a register variable gives, and nothing else the compiler does differs;
- every shape is GCC 2.95's: the frame (0x40, `$s0`/`$s1`/`$s2` at 0/0x10/0x20, `$ra` at 0x30,
  the saves interleaved with the first `lui`/`addiu`), the record's high half kept in `$s2` and
  `addiu $s0, $s2, %lo(D_00277FE0)` rematerialized before each block (-G0), each loop rotated to
  `bnezl` with its first load duplicated in the likely slot, `slt $v0, $t9, $s1` recomputed after
  the overflow calls, the last loop's `0xE0000000 + (j << 13)` strength-reduced to `addiu $s1,
  $s1, 0x2000`, and a `nop` before a loop label only where the label would not otherwise be
  8-byte aligned (0x1FAA8C and 0x1FAAF4, not before 0x1FAB70): the compiler's loop alignment,
  which the C reproduces;
- a compiler artifact, not a choice anyone writes: retail returns `$t9` after `sll $t9, $t9, 13`
  in the last loop's guard (0x1FABA4), i.e. the count shifted by 13. The C that matches says
  `return i;` (`return i << 13;` adds a second `sll`): GCC does not reserve a local register
  variable's register, and its loop optimizer computed the address's starting value into `$25`
  itself. An author of assembly who wanted the shifted value would not get it this way;
- a single helper, `mtc0 %z0, $6; sync.p` with the operand constraint `"dJ"`, gives both writes
  (`$zero` for 0, `$t9` for the count), also EXACT;
- the file is one object (matching/layout/us/files.tsv) whose other function, func_001FA9C0, is matched C,
  with a file-local copy of the 0x56 system call stub (func_001FA9B0) that only this function
  calls; the kernel library's C also uses inline COP0 helpers (system_calls.cpp's four wrappers,
  `ReadCop0Status`, matched in C).

The remaining doubt is compiler output edited by hand, which the bytes cannot tell from C; the
register variable is the simpler account of every instruction. Matching it in `src/` needed that
register variable, which matching/AGENTS.md did not allow then ("no register pins"): the choice was between
allowing it here as the original's own declaration, or leaving the function as it was.

```c++
s32 func_001FAA00(void)
{
    register s32 i __asm__("$25");
    TlbEntry* e;
    s32 n, j;
    PrintToOutputHook(D_0024EC30, t.n0 - 1, t.n0, t.n0 + t.n1 - 1, t.n0 + t.n1,
                      t.n0 + t.n1 + t.n2 - 1);              // t is D_00277FE0's record
    SetTlbWired(0);                                         // mtc0 $zero, $6; sync.p
    i = 0;
    n = t.n0;
    if (n > 0x30) { PrintToOutputHook(D_0024EC68); TerminateProgram(1); }
    for (e = t.t0; i < n; i++, e++) func_001FA9B0(i, e->mask, e->hi, e->lo0, e->lo1);
    n = i + t.n1;
    if (n > 0x30) { PrintToOutputHook(D_0024EC80); TerminateProgram(1); }
    for (e = t.t1; i < n; i++, e++) func_001FA9B0(i, e->mask, e->hi, e->lo0, e->lo1);
    t.wired = i;
    SetTlbWired(i);
    if (t.n2 > 0) {
        n = i + t.n2;
        if (n > 0x30) { PrintToOutputHook(D_0024EC98); TerminateProgram(1); }
        for (e = t.t2; i < n; i++, e++) func_001FA9B0(i, e->mask, e->hi, e->lo0, e->lo1);
    }
    for (j = i; j < 0x30; j++) func_001FA9B0(j, 0, 0xE0000000 + (j << 13), 0, 0);
    return i;
}
```

**func_001F71D0, 148 bytes: compiled C with an inline system call, very high confidence.**

For assembly:

- it is retail's only `syscall` outside the 16-byte stubs and the program's entry; every other
  system call goes through a stub (`addiu $v1, $zero, N; syscall; jr $ra; nop`);
- no stub for -0x2F exists in retail (0x2F's is func_001F6A90). Weak: the linker strips unused
  functions (the remnants above), so the library may have had one.

For C:

- the C below is **EXACT** (all 37 words), with func_001F7020 and func_001F70F8 still EXACT in
  the same unit. The system call is one inline `__asm__("li $3, -0x2F\n\tsyscall")` whose output
  is a `register s32 r __asm__("$2")` (or, equally EXACT, a `move %0, $2` inside the asm). With
  an unbound `"=r"` output the compiler drops `daddu $s0, $v0, $zero` and differs, so that move
  is the compiler copying a `$v0`-bound result into the register that keeps it across the call;
- the frame is the compiler's (0x20, `$s0` at 0, `$ra` at 0x10), the `(u32)self < 0x100` test
  is hoisted into the `beq`'s delay slot (0x1F71EC), the early return is `b 0x1F7258` with
  `ld $ra` taken from its target into the slot and the branch moved past it (reorg's delay-slot
  filling from the target), `-1` is set in a `b`'s slot, and the ring's address is copied for no
  reason (`daddu $v1, $a1, $zero` at 0x1F7240, then `sb` through both): artifacts of GCC's CSE
  and scheduling that nobody writes by hand;
- `beq $s0, $a0` reads the argument after the `syscall`: C that tells the compiler only `$3`
  is clobbered gives exactly that;
- it sits inside a C object between func_001F70F8 and the linker's leftover word at 0x1F7268, and
  uses that object's static ring, semaphore and thread id.

```c++
s32 func_001F71D0(s32 tid)
{
    s32 self = CurrentThreadIdFromInterrupt();   // li $3, -0x2F; syscall, result in $2
    if (self != tid) {
        return WakeThreadFromInterrupt(tid);
    }
    if ((u32)self >= 0x100 || g_requestThreadId == 0) {
        return -1;
    }
    u32 t = g_requestRing.tail & 0x1FF;
    g_requestRing.tail = t + 1;
    g_requestRing.e[t].kind = 0;
    g_requestRing.e[t].arg = self;
    PostSemaphoreFromInterrupt(g_requestSemaphore);
    return self;
}
```

Both are against what the classes above say of the disassembler's mark: here it was raised by
one system instruction in code the compiler shaped, which is the `inline` rule's case. The 169
functions then classified `handwritten` looked different: 87 were marked by the disassembler (80 of them
16-byte system call stubs, the others frameless routines of 8 to 172 bytes such as the program's
entry and func_001FA7D8's unscheduled `sync; cache; sync` with a hand-placed `nop`), the rest
were VU0/MMI leaves, `.S` members of libc.a, a tail jump and one `sync` routine. None of the 169
set up a stack frame in its first four instructions, as these two do.

Decision (2026-11-08, the maintainer): both are matched as the C they were, with the original's
own forms allowed for these two functions only (matching/AGENTS.md, "Plain C++"): func_001FAA00's
register variable in $t9, and the two system sequences as helpers in include/system.h
(`SetTlbWired`, `CurrentThreadIdFromInterrupt`). They are out of the table.

### Two graphics-library functions examined (2026-12-13)

func_002018E8 (ResetGsPaths, 160 bytes) and func_00201988 (WaitGsPaths, 140 bytes) of
src/sdk/graph.c were `handwritten` for their VU0 macro instructions (`cfc2`, `ctc2`) and as
frameless leaves, which the `inline` rule cannot judge. Both are compiled C, around one
function-specific asm statement each, by experiment: the file's own flags (`-O2 -G0`,
2.9-ee-991111) give EXACT in US and in PAL (func_00202C28, func_00202CC8).

For C:

- WaitGsPaths loads its four register addresses into `$t0`-`$t2` and `$a3`, and the constant 1
  into `$t3`, once before its loop, puts a `nop` before the loop label where the label would
  not otherwise be 8-byte aligned (the compiler's loop alignment), turns each status test into a
  conditional move (`movz`, then four `movn`) and fills the loop branch's slot with `return 0`'s
  `move $v0,$zero`. The C is five
  `if`s on the statuses; the first must be `busy = 1` after `busy = 0`, not `busy |= 1` nor a
  `?:` (other conditional-move orders), and the read of VPU-STAT is the helper
  `cfc2 %0,$vi29; nop` (`ReadVpuStat`, include/system.h): neither assembler puts the `nop` after
  `cfc2` itself.
- ResetGsPaths keeps the constant 1 in `$a3` from its first register store (VIF1_FBRST) to its
  last (GIF_CTRL), across the asm, and interleaves the two quadword copies to VIF1's FIFO with
  the `lui`/`addiu` of their sources, as the scheduler does.

For one asm statement in ResetGsPaths:

- the loop that waits for VU1 has no alignment `nop` before its label (0x201924 is not 8-byte
  aligned), and three `nop`s after its `cfc2`; the compiler aligns its own loops (as in
  WaitGsPaths). Written with one-instruction helpers and a C loop, 34 of 43 words differ;
- the statement begins with retail's `move $a0,$zero`: given to the asm as an input instead
  (`"0"(0)`, an initialized variable, a register variable), that move is scheduled before the
  store to VIF1_ERR, 2 words off. The statement is `ResetVu1` in include/system.h.

The return of ResetGsPaths is `sw $a3,0($a0); jr $ra; nop`: a volatile store left before a
reorder-mode return. The toolchain's as.exe, its bin/ee-as.exe and the released source of
2.9-ee-991111-01's assembler leave that slot empty; Sony's own June-2000 ee-as and
matching/tools/volatile_slots.py move the store into it. So the graphics library went through
an assembler that, unlike the one volatile_slots.py stands for, moves no volatile store:
src/sdk/graph.c takes the toolchain's own assembler and no rewrite (`SLOTS_LEFT_EMPTY` in tools/compile.py),
and the file's other code is the same either way.

Decision (2026-12-13, the maintainer): both are matched as C, with `ResetVu1` and `ReadVpuStat`
allowed for these two functions only (matching/AGENTS.md, "Plain C++"). They are out of the
table.

### Three more library functions examined (2026-12-13)

The same day, every `handwritten` function was looked at again for code the compiler shaped
around its special instructions. Three are compiled C over include/system.h's helpers, EXACT in
US and in PAL under their files' own flags (2.9-ee-991111, `-O2 -G0`):

- FillClearSpritePacket (func_00202660, src/sdk/graph.c; PAL func_002039A0), held for its one
  `sync`, is FillDrawRegisterWrites' sibling: sign extensions, a scheduled run of stores and
  `Sync()` before the return. Each register's address is written before its value, as in
  FillDrawRegisterWrites, and the corners are computed in 12.4 fixed point first (shifting them
  inside the XYZ2 words swaps two `sll`s).
- EnableInterrupts (func_001F9DA8, src/sdk/iop_reset.cpp; PAL func_001FB138): `mfc0`, the mask,
  `ei`, and the compare in the return's delay slot. The mask must be its own statement before
  the `ei` (`(status & EIE) != 0` in one expression folds to a shift and `andi`). It uses
  `SetStatusEie`.
- WriteBackDataCacheRangeByTag (func_00204E20, src/sdk/pad.c; PAL func_00206160): a C loop over
  the cache's sets, with `LoadDataCacheTag`, `ReadCop0TagLo` and
  `WriteBackInvalidateDataCacheIndex`, each cache operation between two `sync`s, and the loop's
  alignment `nop` is the compiler's. It matched as first written.

Two stayed `handwritten` that day:

- DisableInterrupts (func_001F9D60), EnableInterrupts' sibling, has the compiler's shape (the
  compare in a delay slot, the loop's alignment `nop`, the two returns) but loads its mask
  again inside its loop, and every C loop tried then moved the constant out of the loop. It was
  matched on 2026-12-18 (below).
- WriteBackDataCacheRange (func_001FA7D8, src/sdk/command_channel.cpp) puts a label on a branch's
  delay slot (its eight-line loop starts in the slot of the test before it) and keeps its mask
  in `$t9`, which neither compiler does.

The kernel call stubs (`li $v1, N; syscall; jr $ra; nop`), the crt0 entry, the toolchain's
`.S` members and the MPEG library's routines show nothing of a compiler and stay too.

Decision (2026-12-13, the maintainer): the three are matched as C, with the helpers each needs
(matching/AGENTS.md, "Plain C++"). They are out of the table; src/asm/graph.c and src/asm/pad.c
are gone.

### DisableInterrupts matched (2026-12-18)

DisableInterrupts (func_001F9D60, src/sdk/iop_reset.cpp; PAL func_001FB0F0) is C over
include/system.h's `ReadCop0Status`, `ClearStatusEie` (`di`) and `SyncPipeline` (`sync.p`),
EXACT in US and in PAL under the file's own flags. The form that keeps the mask's `lui` inside
the loop returns `enabled != 0` after the `if` that holds the loop:

    u32 enabled = ReadCop0Status();
    enabled &= COP0_STATUS_EIE;
    if (enabled) {
        do { ClearStatusEie(); SyncPipeline(); } while (ReadCop0Status() & COP0_STATUS_EIE);
    }
    return enabled != 0;

Global CSE moves the comparison to the loop's entry, between its start note and its first
label; the loop optimizer then finds no label to start its scan at, takes the loop for one it
cannot scan, and moves nothing out of it, while the label keeps its alignment. Reorg puts the
comparison (`sltu`) in the delay slot of the first branch. Computing the result before the `if`,
or returning from inside it, leaves the loop to the optimizer, which hoists the constant.
src/asm/iop_reset.s keeps the two kernel calls.

## What is not classified

- **Multimedia instructions the compiler emits** (`por`, `pref`): 9 functions hold only those;
  they are C.
- **`break 1023, 1023`**: not the divide trap. Its one occurrence is in ResumeFromSavedContext
  (func_001FAC00), which its MMI instructions classify as `handwritten`.

## Keeping it right

- `python3 matching/tools/classify_asm.py --check` after `matching/tools/setup_asm.py`: fails if a rule or the
  disassembly changed what the table should hold.
- A function in the table is not work for `matching/tools/todo.py` (blocker `asm`).
- If a function in the table is ever matched in C, remove it from the rules (an instruction
  that is `COMPILER_EMITS`), not from the check.
