# Instructions for agents: the matching build

These are the rules for any AI agent (Claude, Codex or another) that matches functions or changes
anything the matching build reads. They add to the repository's rules in
[AGENTS.md](../AGENTS.md) (licensing, sources, names, English, commits), which hold here too.
Read both to the end before you change a file, then [matching/README.md](README.md) for the
setup, and [matching/docs/AGENT_WORKFLOW.md](docs/AGENT_WORKFLOW.md) before you match anything:
it describes the full matching method.

The matching build rebuilds each version's retail executable byte for byte from the disassembly of
your own disc and the shared C of `src/`. The game's build (`make`,
[docs/BUILDING.md](../docs/BUILDING.md)) never needs it, but `src/` is its source too: **every
change to `src/` outside `src/asm/` and `src/vu/` follows the rules below, and the matching build
must still print `MATCH` after it.**

## Where things live

Everything of the matching build is under `matching/`. Paths in this file are relative to the
repository's root, as in AGENTS.md. Its tools import the shared modules of `tools/` and take
their own paths from `matching/tools/paths.py`. Tools accept `--version us|eu|may19` wherever it
applies.

`src/` is the game's source as an ordinary program: its readable names are its symbols, and it
holds no address and no assembly marker. This build compiles it through
`matching/tools/mcompile.py`, which wraps `tools/compile.py` with what retail's layout needs
(matching/README.md, "What this build adds to the source"):

- `matching/include/names.h`, included before every unit, turns each readable name into its
  address name, so that the objects name every symbol as the disassembly does. It is generated
  from `matching/config/names/` by `python3 matching/tools/names.py header`; never edit it.
- The markers (`ASM_FUNC(func_X);`, `LINKER_REMNANT(func_X);` and the others, "Assembly at file
  scope" below) are in `matching/config/markers.tsv`, one row per run of markers with the code
  line it follows and the one that follows it. `matching/tools/markers.py` puts them back into
  the unit this build compiles (`matching/build/<version>/units/`). To add, move or remove a
  marker, edit that table, never `src/`; `python3 matching/tools/markers.py check` checks that
  every row still finds its place. When an edit to `src/` changes a row's anchor or the line
  after it, update the row.
- The files of retail that hold nothing but markers are under `matching/src/`, at their `src/`
  paths, with their flags in `matching/config/cflags.tsv` (`config/cflags.tsv` gives the
  others'), and so is `src/sdk/constructor_list.cpp`, which the game's build writes from its
  objects. `matching/config/commons.txt` lists the globals retail leaves to the linker as common
  symbols, which `src/` defines where they are used: `mcompile.py` drops those definitions.

| Path | Contents | Written by |
| --- | --- | --- |
| `matching/config/splat/<version>.yaml` | the splat configuration; its paths are relative to `matching/` | by hand |
| `matching/config/<version>/symbol_addrs.txt` | names given to retail addresses | by hand |
| `matching/layout/us/functions.tsv`, `matching/layout/eu/functions.tsv`, `matching/layout/eu/map.tsv` | the list of all functions, and how PAL's pair with US's | `matching/tools/inventory.py` |
| `matching/layout/us/layout.tsv`, `matching/layout/eu/layout.tsv` | the role of each region of the executable: game code, libraries, data sections | by hand |
| `matching/config/decls_expected.tsv` | declarations that disagree with their definition on purpose, because retail's code requires it (for example a by-value result that GCC 2.95 calls without reading `$v0`, or a pointer a script passes along as an integer); each row gives its reason. matching/tools/decls.py reports all other disagreements and fails when a row has stopped applying | by hand, rarely |
| `matching/config/<version>/c_data.tsv` | all globals the version's build links from C, taken from its most recent full build that printed `MATCH`; they count as complete data | `matching/tools/verify.py` |
| `matching/config/eu/c_status.tsv` | the result of checking each C function at its PAL counterpart | `matching/tools/version_check.py` |
| `matching/config/eu/c_data_status.tsv` | the result of checking each global in `matching/config/us/c_data.tsv` at its PAL address | `matching/tools/version_check.py` (`matching/tools/data_check.py`) |
| `matching/config/eu/data_map.tsv` | hand pairings, each with its evidence, of globals both versions have whose PAL address no paired code yields (matching/docs/VERSIONS.md) | by hand |
| `matching/layout/us/original_asm.tsv`, `matching/config/eu/original_asm.tsv` | game-code functions that are original assembly or linker leftovers; they count as finished, shown apart from exact C (matching/docs/ASM_CLASSIFICATION.md). The PAL table lists only functions that exist only in PAL | `matching/tools/classify_asm.py` |
| `matching/config/<version>/padding.tsv` | zero bytes the linker puts between C data to align the next section; they count as matched data | `matching/tools/verify.py` (through `matching/tools/padding.py`) |
| `matching/config/<version>/link_align.tsv` | sections retail starts further on than their object's own alignment asks, with the alignment they had and the evidence; the layout build (`matching/tools/build.py`), which moves the original assembly at their start to `src/asm/`, does not use it | by hand, rarely |
| `matching/layout/<version>/script.ld`, `symbols.tsv`, `labels.tsv`, `program.tsv`; and for PAL `names.tsv`, `files.tsv`, `libcalls.tsv`, `generated.tsv`, `checksums.tsv` | retail's layout as the layout build (`matching/tools/build.py`), the compile (`matching/tools/mcompile.py`) and `matching/tools/address_check.py` read it, written from splat's output (and for PAL from the pairing of its code with US's) | `matching/tools/layout.py [--version eu]` |
| `matching/layout/us/files.tsv`, `generated.tsv`, `statics.tsv`, `libcalls.tsv`, `checksums.tsv` | US's source files with their code range and the start of each data section (matching/docs/FILE_EDGES.md for the edges retail does not prove); retail's names for what the compiler makes and for function-local statics; the runtime's routines and vtables; the game's code checksums | by hand |
| `matching/config/names/`, `matching/include/names.h` | readable names with their evidence, one table per source file and `data.tsv` for globals (docs/NAMING.md), and the header made from them | by hand; the header by `matching/tools/names.py header` |
| `matching/config/unnamed.tsv` | the globals and fields still named by address or offset, each with the reason | by hand |
| `matching/config/markers.tsv`, `matching/include/asm_func.h` | the assembly markers of the whole files and where each goes in `src/`, and their macros | by hand |
| `matching/src/`, `matching/config/cflags.tsv`, `matching/config/commons.txt` | the files of retail only this build compiles (the markers-only files and the constructor list), with their flags, and retail's flags of the files the game builds with `-fconserve-space`; the globals retail leaves to the linker as common symbols | by hand |
| `matching/config/versions.json` | each version's serial, role, and disc and executable checksums | by hand, rarely |
| `matching/config/asm_files.tsv` | which shared file's original assembly functions each file of `src/asm/` defines, in link order | by hand |
| `matching/config/eu/files_only.tsv`, `map_fixes.tsv` | the whole files only PAL links (`src/eu/only/`) with their sections' PAL addresses, and the pairings of PAL's functions with US's that position gets wrong, each with its evidence | by hand |
| `matching/config/<version>/original_data.tsv` | data units that are original assembly (the `.vutext` VU microprograms); they count as matched data (matching/docs/ASM_CLASSIFICATION.md) | by hand |
| `matching/config/us/classes.tsv`, `methods.tsv`, `creators.tsv` | the class map read from retail's class descriptors: per class its parent, id, flags, size and method slots (own or inherited); per function the classes it is a method of; and the functions that create objects of each class | `matching/tools/classes.py` |
| `matching/config/us/tables.tsv`, `members.tsv`, `installers.tsv`, `dispatch.tsv` | all remaining function-pointer tables in retail's data (method tables, GCC vtables, callback records), which tables each function appears in, which functions install each table, and calls made through an object's table by slot | `matching/tools/tables.py` |
| `matching/nonmatching/` | near misses that are never linked, each with a verdict line; `README.md` indexes them | you; verdicts and index by `matching/tools/nonmatching.py` |
| `matching/progress/<version>/report.json`, the progress table in matching/README.md | the ByteMatch data (committed, where CI reads and publishes them) | `matching/tools/progress.py` |
| `matching/tools/`, `matching/tests/` | the matching build's tools and their unit tests | by hand |
| `matching/docs/` | the matching method, the compiler's behavior (`matching/docs/toolchain/`), the original assembly, the versions, retail's VU microprograms and the simulator (`VU_RETAIL.md`) | by hand |
| `matching/baserom/`, `matching/asm/`, `matching/assets/`, `matching/build/` | your own discs and everything generated from them | never committed |

The disassembly's label macros are the project's own `matching/include/macro.inc` (2026-11-11): splat's
generated copies are off (`generate_asm_macros_files: False` in `matching/config/splat/`), and
since the toolchain's own 1999 assembler never reads that file, `matching/tools/asm_func.py`
writes the macros out for the functions a whole file includes.

## Commands

| Command | Purpose |
| --- | --- |
| `python3 matching/tools/setup.py [PATH ...]` | identifies disc images and writes `matching/baserom/<version>/<executable>` |
| `python3 matching/tools/levels.py [--version eu [--lang N]] list\|read LEVEL [--tree]\|check\|census [--class 0xNN] [--levels] [--positions]` | reads the disc's levels (PAL: one language's copies) as retail's loaders do (docs/DISC.md, "Reading the levels"): the level table, one level's parts or object tree, every level checked to its end, and which levels hold which classes; unpacked levels are cached in `matching/build/levels/<version>/` |
| `venv/bin/python matching/tools/setup_asm.py --version us` | runs splat to produce `matching/asm/us/`, `matching/assets/us/` and `matching/build/us/` |
| `python3 matching/tools/rebuild.py [--version eu]` | builds what changed and links it with what is left of the disassembly, edited or not (an edit moves what follows; the game's code checksums are computed again); prints `built: matching/build/us/SCUS_971.98` |
| `python3 matching/tools/verify.py [--version eu]` | runs the rebuild, then compares it with retail: prints `MATCH ... with N functions from C`, or notes on what no longer has retail's shape and `DIFFER` (exit 1); on `MATCH` writes `matching/config/<version>/c_data.tsv` and `matching/config/<version>/padding.tsv` |
| `python3 matching/tools/rebuild.py --game --retail-asm FILE` | builds the game in retail's layout with the original assembly of FILE (a shared file, repeatable) taken from the disassembly instead of `src/asm/`, into `matching/build/game/SCUS_971.98`: to find which hand-written replacement a difference in behavior comes from (matching/README.md, "Checking the game's build against retail") |
| `python3 matching/tools/build.py [--version eu] [--vu-source FILE]` | the layout build: the game's source and `src/asm/` linked in retail's layout (`matching/layout/<version>/`), into `matching/build/layout/<version>/`; `--vu-source` takes another section source for the VU microprograms |
| `python3 matching/tools/markers.py check` | checks that every row of `matching/config/markers.tsv` still finds its place in `src/` |
| `python3 matching/tools/names.py header\|check\|apply` | readable names: `header` turns `matching/config/names/` into `matching/include/names.h` (moving each row to its proper table), `check` checks the tables' rules, and `apply [--dry-run] [FILE ...]` puts the readable names into declarations and definitions (docs/NAMING.md) |
| `python3 matching/tools/vu_retail.py scenarios\|replay --source src/vu/section.vsm [--variants]` | runs retail's VU microprograms and ours side by side in the simulator, on scenarios or on frames of PCSX2 savestates, and compares their output and the hardware hazards (matching/docs/VU_RETAIL.md) |
| `python3 matching/tools/todo.py [--max-size N] [--exclude vu,jtbl,...]` | lists unmatched functions with their tags |
| `python3 matching/tools/check.py FILE.cpp FUNC [--version eu]` | compiles one file and compares one function against retail |
| `python3 matching/tools/version_check.py` | checks every C function at its PAL counterpart and writes `matching/config/eu/c_status.tsv` |
| `python3 matching/tools/check.py src/FILE.cpp FUNC --version eu` | checks a function in PAL's unit of its file (`VERSION_EU` defined, the code the file writes for PAL selected), against PAL |
| `python3 matching/tools/check.py COPY.cpp FUNC --version eu` | checks a candidate (a worker's copy of a shared file, a near miss) in PAL's unit of the file that holds FUNC, against PAL |
| `python3 matching/tools/version_src.py todo` | lists PAL-only functions not defined yet, with tags and file |
| `python3 matching/tools/sitesearch.py GENERATOR [--eu] [--summary]` | tries candidate statements at one site of a function (one generator per site), compiling and scoring each; can resume; output in `matching/build/sitesearch/` |
| `python3 matching/tools/permute.py FILE FUNC [--auto]` | tries all orderings of the lines marked `/*P*/` (or of each run of simple statements), compiling and scoring each; stops on EXACT |
| `python3 matching/tools/permuter_setup.py FILE FUNC` | prepares a near miss for decomp-permuter (downloaded into the gitignored `matching/tools/ext/`, never committed) |
| `python3 matching/tools/permute_night.py FUNC ...` | runs decomp-permuter on a series of near misses without supervision, with the barrier-producing rewrites turned off; every zero is spliced back, checked and kept in `matching/build/permute_night/` |
| `python3 matching/tools/tsearch.py FUNC [--minutes N] [--beam N]` | beam search over plain C++ rewrites of `matching/nonmatching/FUNC.cpp` (loop shapes, ternaries, early returns, switch/if, order of statements and declarations, local types, temporaries, helpers, ...; `--transforms` prints the list), compiling and scoring each; improvements and any EXACT go to `matching/build/tsearch/FUNC/` |
| `python3 matching/tools/regdiff.py FILE FUNC` (or `--all`) | tells whether an attempt differs from retail only in registers (`registers`), also in instruction order (`order`), or in the code itself (`code`) |
| `python3 matching/tools/regalloc.py FILE FUNC [--version eu]` | for each register that differs from retail, uses the compiler's `.lreg`/`.greg` dumps to show the value (pseudo) in it, where that value starts and ends, which allocator placed it, what occupied retail's register, and the probable lever |
| `python3 matching/tools/decls.py` | finds declarations whose return type disagrees with the function's C definition or with retail's callers (a wrong `void` shows up as a register tie in the caller), and pointers declared as integers or the other way round (a pointer is 8 bytes on a 64-bit port), except those `matching/config/decls_expected.tsv` explains |
| `python3 matching/tools/params.py [--file game/x.cpp] [--summary] [--version eu]` | finds declarations whose parameters disagree with the function's C definition, using the mangled symbols of the latest rebuild, and names the kind of mismatch (count, linkage, pointer against integer, `void*`, pointee, scalar, float order). The rebuild links by address and misses these; a port's linker would not |
| `python3 matching/tools/nonmatching.py check` | scores the near misses in `matching/nonmatching/` again and writes the index (`--check` checks it is current) |
| `python3 matching/tools/progress.py [--check]` | ByteMatch reports and the progress table of matching/README.md |
| `python3 matching/tools/padding.py [--check]` | alignment padding between C data, in `matching/config/<version>/padding.tsv` (`--check` requires the disc, `matching/asm/us/` and the latest rebuild) |
| `python3 matching/tools/layout.py [--version eu] [--check]` | retail's layout facts, in `matching/layout/<version>/` (requires `matching/asm/<version>/` and splat's output in `matching/build/<version>/`; for PAL also US's, both retail executables and `matching/config/eu/c_data_status.tsv`) |
| `python3 matching/tools/address_check.py [--version eu] [--own]` | builds the game as the Makefile does, with `COMPILE` set to `matching/tools/exact_compile.py`, into `matching/build/game/<version>/`, and checks it against retail: every address it uses, mapped back to retail's, is what retail uses at the same place, every other word is retail's, no word holds a retail function's address as a plain number, and every function outside `src/asm/` is retail's code unless `matching/config/other_code.tsv` gives the reason (AGENTS.md, "Rules"); prints `0 problems` (matching/README.md, "Checking the game's build against retail") |
| `make COMPILE="python3 matching/tools/exact_compile.py" BUILD=matching/build/game/us` | the game's build with retail's assemblers (the short-loop and volatile-slot rewrites alone, each only where the toolchain's assembler needs it), as `address_check.py` runs it |
| `python3 matching/tools/inventory.py [--check]` | function tables and the PAL pairing |
| `python3 matching/tools/classify_asm.py [--check]` | decides which game-code functions are original assembly (requires `matching/asm/us/` and the SDK's `ee/lib` archives in a tree of `SLY1_TOOLCHAIN`) |
| `python3 matching/tools/classes.py [--check]` | the class map: classes, methods and creators (requires `matching/asm/us/`) |
| `python3 matching/tools/tables.py [--check]` | the remaining function-pointer tables, with members and installers (requires `matching/asm/us/`) |
| `python3 -m unittest discover -s matching/tests -t matching/tests` | unit tests for the matching tools (CI) |

## Matching rules

### What counts as a match

Only retail's bytes inside a build that is identical to retail. An object file compiled alone does
not count. A masked comparison does not count. A model saying so does not count. The May 2002
prototype is never evidence for a match (`matching/tools/setup.py` recognizes its disc and
extracts nothing from it; matching/docs/PROTOTYPE.md). When you report, give the exact commands you ran
and their exact output.

### Plain C++

Functions are written in plain C++. Inline assembly inside a function, register pins and
artificial barriers are all forbidden. Every exception is listed below, and nothing outside this
list may contain inline assembly. (`src/asm/` is not the matching build's source: its files
may use assembly for what C cannot express, docs/BUILDING.md.)

**Helpers.** The original developers called small inline-assembly helpers from C for instructions
the compiler cannot produce. We use the same kind of helper.

- A helper is a single instruction, or one short sequence, that the compiler cannot emit and that
  recurs across retail's functions.
- It is written once, in a shared header in `include/`, for all functions that need it. Its name
  says what it does.
- A function never contains inline assembly of its own. A helper never reproduces the code of one
  function; that would be assembly disguised as C.
- Retail's bare `sqrt.s` counts as such a helper, and no C form produces it
  (matching/docs/toolchain/still-to-qualify.md, "The square root"):
  use `Fpu::Sqrt` from include/fpu.h.
- `max.s` and `min.s` are not helpers. They come from g++'s own minimum and maximum operators,
  `a >? b` and `a <? b`, which are plain C++ for this compiler.
- Functions that matching/layout/us/original_asm.tsv classifies as `inline` (matching/docs/ASM_CLASSIFICATION.md:
  compiled C around VU0, MMI or system instructions) are matched with helpers of this kind.

**VU0 microprogram interfaces.** This is the only place a helper may name a fixed register. The
compiler allocates only $vf1 to $vf15. Retail calls its microprograms (`vcallms`) through $vf16 to
$vf31 and the control registers $vi0 to $vi15.

- Each such helper is still one instruction: a load into one named register, a store from one, a
  read or write of one control register, `vcallms` itself, or the `vnop` retail puts before it.
- It is named for the register it uses and lives in include/vu0.h.
- The surrounding C sets and reads those registers in the same order as retail.

**Named exceptions.** Each of these is allowed only where its row says, and nowhere else.

| Function | What it may do | Why, and who allowed it |
| --- | --- | --- |
| func_001FAA00 (library) | declare its counter as `register s32 i __asm__("$25")`. This is the only register variable any function body may contain | Proved compiled C by experiment (matching/docs/ASM_CLASSIFICATION.md, "Two kernel-library functions examined"); it keeps the original's form. Retail keeps the counter in a caller-saved register across calls, and nothing else achieves that. No other function may do this |
| the library functions issuing `SetTlbWired` and `CurrentThreadIdFromInterrupt` (include/system.h) | use these two system sequences as helpers, though each appears in only one function | The same two kernel-library functions, proved compiled C by experiment (same section). Only they issue these sequences. No other function may do this |
| func_002018E8 (ResetGsPaths) and func_00201988 (WaitGsPaths) (library, src/sdk/graph.c) | use `ResetVu1` and `ReadVpuStat` (include/system.h), helpers that each serve one function and name VU0's control registers 28 (FBRST) and 29 (VPU-STAT) | Proved compiled C by experiment (matching/docs/ASM_CLASSIFICATION.md, "Two graphics-library functions examined"): the compiler's scheduling, constant reuse, loop alignment and conditional moves around them are retail's, and the C is EXACT in both versions. `ResetVu1` is one asm statement of 16 instructions with its own loop: retail's loop has no alignment nop and three nops after its read, which no C loop around smaller helpers gives. Allowed by name by the maintainer on 2026-12-13. No other function may use them |
| func_001F9DA8 (EnableInterrupts) (library, src/sdk/iop_reset.cpp) and func_00204E20 (WriteBackDataCacheRangeByTag) (library, src/sdk/pad.c) | use `SetStatusEie` (`ei`), and `LoadDataCacheTag` and `WriteBackInvalidateDataCacheIndex` (`sync; cache 0x10` or `0x14, way(index); sync`) with `ReadCop0TagLo` (`mfc0 $28`) (include/system.h), helpers that each serve one function | Proved compiled C by experiment (matching/docs/ASM_CLASSIFICATION.md, "Three more library functions examined"): the compiler's delay slots, scheduling and loop alignment around them are retail's, and the C is EXACT in both versions. Each helper is one instruction, or one cache operation between the two `sync`s the libraries always put around it (WriteBackDataCacheRange, still assembly, has the same). Allowed by name by the maintainer on 2026-12-13. No other function may use them without a row of its own |
| func_001F9D60 (DisableInterrupts) (library, src/sdk/iop_reset.cpp) | use `ClearStatusEie` (`di`) and `SyncPipeline` (`sync.p`) (include/system.h), helpers that each serve one function | Proved compiled C by experiment (matching/docs/ASM_CLASSIFICATION.md, "DisableInterrupts matched"): the compiler's delay slots, loop alignment and the mask reloaded inside the loop are retail's, and the C is EXACT in both versions. Each helper is one instruction. No other function may use them without a row of its own |
| func_00112C38 (MultiplyScriptValues) | use `Vu0::ScalarInGprAt` (include/vu0.h), a helper with a single site | It is compiled C around a load the compiler cannot emit: a float's word loaded by `lw` directly into a 128-bit GPR as the weight for a VU0 routine. A scan of retail proved the sequence exists only here (matching/docs/toolchain/cse.md). Allowed by name by the maintainer on 2026-11-12. No other function may use it |
| func_0013A498 (FilterParticleVerticesVu0) | run the VU0 microprogram at 0x10 through `Vu0::ParticleFilter` (include/vu0.h), the interface of that microprogram | Its small inline helpers (`Start`, `Next`, `Wait`, `Results`, `Bounds`) keep the vectors in local register variables for $vf21 to $vf31, the registers the microprogram reads and writes, and start it with a `vcallms` that names the nine it reads as inputs. The loads and stores are then the compiler's own moves, as retail's code shows they were. Only this function starts that microprogram (matching/docs/toolchain/vu0-helpers.md). The maintainer allowed an interface for one function, in the form its programmer plausibly wrote, on 2026-11-12. No other function may use it |
| func_00185150 (CollectLightsForSphere) | prepare each pass of its light test with `Vu0::NextLightGroup` (include/vu0.h) | Under the same 2026-11-12 decision. It is one asm statement of four instructions (`ctc2.i` to $vi3, `ctc2.ni` to $vi4, `cfc2.ni` from $vi2, `vnop`) whose output is the mask the function reads; retail's schedule and delay slots show it was one statement and not volatile (matching/docs/toolchain/vu0-helpers.md). Only this function writes $vi3 and $vi4. No other function may use it |
| func_00125C90 (ApplyPlacedObjectTransform) | contain two dead stores | Its copy of the camera offset is assigned again, and never read, after each fade's transform is rebuilt. This makes the compiler keep the copy separate from its source, as in retail (matching/docs/toolchain/cse.md, "A copy that must outlive its source"). No live form was found. The maintainer allowed the two stores for this function on 2026-11-12. No other function may contain a dead store for this reason |
| func_00191AC8 (FitStepToPointGraph) | use `Vu0::ScalarGprMove` and `Vu0::ScalarGprMoveSlot` (include/vu0.h), helpers for one function | Each is one `move` between GPRs that puts a float the compiler has placed in a GPR into a 128-bit value (the second also keeps its copy in a slot, like `Vu0::ScalarInGpr`'s). A scan of retail proved that only this function moves a float to a GPR once and copies it at every use (matching/docs/toolchain/loops.md, "An asm kept in its loop"). Allowed by name by the lead on 2026-11-13, under the maintainer's delegation. No other function may use them |
| func_0020BB18 (AllocatePictureBuffers, src/sdk/mpeg_decoder.cpp, library) | contain one statement known not to be the original's: a test that reads a pointer variable before it is assigned, is never true and produces no instruction | Retail needs, at that point, a USE that combine leaves behind when it folds a test holding the last reference to a variable that later lives on the stack (matching/docs/toolchain/sched1.md, "A block whose first cycle holds one insn"). The test stands in for an unknown statement of the original. Eight passes, an independent re-decompilation and a sweep of the build settings found no other form. The comment at the site says the test is never true and has no effect; matching/docs/toolchain/README.md, "The exceptions' uses in src/", lists it. No other function may contain a stand-in |
| the toolchain's runtime C | use `MUL_WIDE` (include/mul_wide.h): one `multu` whose halves are read from lo and hi | The runtime multiplied this way and no C product gives it. Only that runtime's C may use it |

**The toolchain's runtime.** `libgcc` (matching/layout/us/libcalls.tsv) was compiled as C. Its C is
therefore a `.c` file under `src/sdk/`, compiled by Sony's Linux `cc1`, with its own row in
config/cflags.tsv (docs/TOOLCHAIN.md; matching/docs/toolchain/still-to-qualify.md, "The toolchain's runtime is C"). Its statement macros (`do { } while (0)`) are allowed, as in
the math library: they are that runtime's helpers of that shape, and retail's code needs them.

**Assembly at file scope.** A whole file (`matching/layout/us/files.tsv`) keeps the original
assembly functions in its range (`matching/layout/us/original_asm.tsv`) at file scope, with bytes
taken from the disassembly. This is not inline assembly inside a function. The markers, with
their macros in matching/include/asm_func.h, are rows of `matching/config/markers.tsv`, never
lines of `src/` ("Where things live"):

- `ASM_FUNC(func_X);` marks hand-written assembly. Final.
- `LINKER_REMNANT(func_X);` marks a linker leftover. Final.
- `LINKER_REMNANT_AFTER_INIT(func_X);` goes after the file's last definition. It marks a leftover
  that retail has between GCC's generated static initializer and its `_GLOBAL_$I$`.
- `INCLUDE_ASM(func_X);` marks a function of the range whose C does not match yet. It is never
  counted as matched (it is not in `matching/layout/us/original_asm.tsv` and not in the build's
  count of functions from C). Once the exact C matches, it goes into `src/` at that place and the
  marker's row leaves the table.
- The build fails if a marker disagrees with `matching/layout/us/original_asm.tsv`.

**`volatile`.** It counts as a barrier wherever it only serves to stop the compiler. It is
allowed where the original had it:

- a hardware register, at a fixed address (`*(volatile u32*)0x10002010`) or through a pointer to
  a register block (such as a DMA channel's);
- data shared with hardware, an interrupt handler or another thread (a library's semaphore ids
  and state flags, a field set by an interrupt handler), where retail reads and writes it as
  volatile;
- a copy of such data declared with that data's own volatile type, where retail is proved to read
  the copy as volatile and no plain form gives the same code. The one case is func_001FA6B0's
  stack copy of a packet written by DMA (matching/docs/toolchain/alias-classes.md), by the maintainer's
  decision of 2026-11-12.

A volatile cast on an otherwise ordinary local is not allowed.

**`do { } while (0)`.** It is also a barrier, with these exceptions:

- The math library's bit-access macros in include/float_bits.h: `FLOAT_TO_BITS`, `BITS_TO_FLOAT`
  for a float's bits, and `DOUBLE_TO_WORDS`, `WORDS_TO_DOUBLE`, `DOUBLE_HIGH`, `SET_DOUBLE_HIGH`
  for a double's words. Retail's math library was written with macros of this shape, as its
  8-byte-aligned labels show (matching/docs/toolchain/still-to-qualify.md). src/libm uses them.
- In game code, only where the original developers wrote it: a macro grouping statements, in the
  usual C form (`#define NAME(...) do { ... } while (0)`), that the original plausibly had and
  that retail's code needs. Never a wrapper whose only purpose is to move instructions.
- `ASSERT(cond)` (include/debug_assert.h), the debug build's assertion as compiled in a release
  build. It expands to an empty `do { } while (0)`. GCC 2.95 keeps the loop notes of an empty
  loop that runs once, so retail's code shows where an assertion was. It is allowed only when all
  three conditions hold:
  1. retail's code is proved to need those notes, with the mechanism shown from the compiler's
     dumps in matching/docs/toolchain/;
  2. the site is a plausible place for an assertion (an unreachable check after branches that all
     return, or a check of an argument or state);
  3. the use is listed, with its file and function, in matching/docs/toolchain/README.md, "The
     exceptions' uses in src/", which points to that docs section. A comment in `src/` never
     points into `matching/`.

  It is never tried as a variant across functions, and no statements go inside it: a
  run-once loop wrapped around statements is still a barrier.
- One statement macro around statements, by the maintainer's decision of 2026-11-13:
  `BEGIN_WINDOW_SCAN` in func_00130C58 (src/game/curve_segment.cpp). It sets a search's count and
  cursor. Retail is proved to need its loop notes, and every other form was measured or ruled out
  (matching/docs/toolchain/loops.md, "Where a loop's notes count"). Any other function that needs such a
  macro requires a new decision.

### Unused locals

An unused local is allowed only as a type the original plausibly declared. GCC 2.95 gives an
unused struct local a stack slot, so retail's frames show where the original had one. When a list
walk has an unused 16-byte gap in its frame, declare the walk's frame: `ListFrame frame;`
(include/list_iter.h). Not allowed: a padding array (`s32 scratch[4];`), a made-up type, or a field
that only exists to size the frame.

### Flags

**One flag set per source file**, never per function.

### Pragmas

Only `#pragma interface` and `#pragma implementation`, always as a pair; no other pragma. GCC 2.95
emits a class's inline functions at the end of the single file that has
`#pragma implementation "header.h"` for a header in `include/` that has `#pragma interface`. Use
the pair only where retail shows that emission (a class's small methods placed after the file's
static initializer; matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Nothing else of the
kind.

### Globals

Define a global in C only where its initial value equals retail's bytes at its address.

- One file defines it, under its eight-digit `D_XXXXXXXX` name. Every other file declares it
  `extern`.
- Until then it stays `extern`, and its bytes come from the disassembly.
- A global that retail holds as zeros and fills at run time is defined with `= {0}` (or `= {}`,
  `= 0`) over its whole label, up to the next label. Use the type its readers give it if they show
  one (fields at their offsets, padding up to the end of the label); otherwise a byte array the
  size of the label.
- A size the code shows (a clear of N bytes, a loop bound, a class size) takes precedence over the
  label's size.

### Near misses

If an attempt is close but not exact, save it in `matching/nonmatching/` with a note of what still differs,
and go on to something else. Give up on a function after roughly ten compiles that bring it no
closer.

### Version differences

PAL's code is written in the shared file, under `VERSION_EU`, at the smallest unit that holds the
difference (matching/docs/VERSIONS.md, "PAL's own C"): a type laid out per version in its header,
then a constant named per version (in a shared header only by the owner the migration plan names
for it, and only where every PAL reader already builds PAL's value; anyone else at the top of their
own file), then a few whole statements of a body (or, for a statement that differs the same way at
many sites, a function-like macro defined once per version that expands to exactly that version's
statement: never a loop, block or `do`-`while`, and no `else` after a use), then a whole definition
(`#ifdef VERSION_EU`, PAL's, `#else`, US's, `#endif`); what only one version has goes under
`#ifdef` or `#ifndef VERSION_EU` where that version has it, and a run PAL orders differently is
written in each version's order. A function PAL defines for itself is declared by its file's
header (`tools/headers.py`: only PAL's, or PAL's own signature, under `#ifdef VERSION_EU`), which
its callers include, and a cast the folded types make a same-type cast is dropped as PAL's text
moves. A conditional tests the macro alone, with an optional `#else` (`tools/units.py`
refuses `#elif` and compound tests). Moving PAL's text into the shared file is the only
restructuring allowed: a body is shared only where the US text, with the types and constants per
version, is EXACT in PAL (`matching/tools/check.py FILE FUNC --version eu`), and the US text stays
EXACT in US, with `verify.py` and `verify.py --version eu` printing `MATCH` with no fewer functions
from C. A function PAL lacks is left out under `#ifndef VERSION_EU`
(`matching/tools/version_check.py --check` fails where it is not). Nothing of PAL's goes in a file
of its own but a whole object only PAL links (`src/eu/only/`).

### Readable names

Readable names (docs/NAMING.md) are the symbols of `src/`, and they change no byte here:
`matching/include/names.h`, included first in every unit, turns each back into its address name.
A new name is a row of its table in `matching/config/names/`, with its evidence, followed by
`python3 matching/tools/names.py header`. The matching tools accept either name:
`matching/tools/check.py`, `permute.py`, `permuter_setup.py`, `permute_night.py`, `regdiff.py`,
`regalloc.py`, `globalalloc.py` and `sched1.py` take either as FUNC, and `todo.py`, `decls.py`,
`version_check.py` and `version_src.py` read a definition written either way (through
`matching/tools/symbols.py`). Some names stay address
names: the markers that name the disassembly (`INCLUDE_ASM`, `ASM_FUNC`, `LINKER_REMNANT`,
`LINKER_REMNANT_AFTER_INIT`, `INCLUDE_RODATA`, `INCLUDE_DATA`) in `matching/config/markers.tsv`,
which the build checks against `matching/layout/us/original_asm.tsv`, and file names
(`matching/nonmatching/func_X.cpp`). `matching/tools/names.py apply` also rewrites the near
misses in `matching/nonmatching/`. After any naming change, the full build must still print
`MATCH` and `matching/tools/version_check.py` give the same counts.

### Shared headers

Lines added to or removed from a header can change the compiled code of a function that includes
it, comments too: three comment lines inserted near the top of include/vu0.h made func_001D7778
(StepPathFollower) differ, and the same text folded into existing lines did not (2026-11-13; the
cause is not traced, line positions reach some pass through the inline helpers' expansion). Run
`matching/tools/verify.py` after any edit to include/vu0.h.

## Which model does what

Use `matching/tools/todo.py` to sort functions by size (matching/docs/AGENT_WORKFLOW.md).

| Model | Work |
| --- | --- |
| Haiku | functions of 400 bytes or less, with many workers running together |
| Sonnet | 401 to 1,000 bytes, plus whatever Haiku gave up on. Near misses go to Sonnet: on those nearest to retail, Sonnet workers matched 40 of 92 (43%), while Haiku retries matched 28 of 420 (7%) |
| Opus | over 1,000 bytes, complex functions, near misses in `matching/nonmatching/`, and the lead role (full build, landing, reports) |

Workers write only in `matching/build/swarm/<worker>/` and never edit `src/`. Only the lead lands work, and
only after a full build. An EXACT from a worker is not a match until `matching/tools/verify.py`, with that
function linked, prints `MATCH`.

