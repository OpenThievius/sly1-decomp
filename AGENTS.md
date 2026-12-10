# Instructions for agents

These are the rules for any AI agent (Claude, Codex or another) that works here. Read this page
to the end before you change a file. After it, read README.md, CONTRIBUTING.md, LEGAL.md and
docs/ROADMAP.md.

## The project in brief

- The game: *Sly Cooper and the Thievius Raccoonus* for the PS2. This is a matching decompilation.
- First target: NTSC-U, `SCUS_971.98`. Second target: PAL, `SCES_509.17`.
- The May 2002 prototype: the tools can identify it, but we never take anything from it
  (docs/PROTOTYPE.md).
- Language and compiler: the game is **C++**, compiled with SN Systems' GCC 2.95.3 for the PS2
  (docs/TOOLCHAIN.md).
- State: both versions rebuild from their assembly to identical bytes. The US build links the C
  in `src/` and what is left of the disassembly in retail's order, with no address in its linker
  script but the program's base: every function lands at its retail address by order and
  alignment alone.
- Before you match anything, read docs/AGENT_WORKFLOW.md. It describes the full matching method.

### Where things live

| Path | Contents | Written by |
| --- | --- | --- |
| `config/versions.json` | each version's serial, role, and disc and executable checksums | by hand, rarely |
| `config/splat/<version>.yaml` | the splat configuration | by hand |
| `config/<version>/symbol_addrs.txt` | names given to retail addresses | by hand |
| `config/<version>/functions.tsv`, `config/eu/map.tsv` | the list of all functions, and how PAL's pair with US's | `tools/inventory.py` |
| `config/<version>/layout.tsv` | the role of each region of the executable: game code, libraries, data sections | by hand |
| `config/cflags.tsv` | the compiler and the flags for each source file | by hand |
| `config/decls_expected.tsv` | declarations that disagree with their definition on purpose, because retail's code requires it (for example a by-value result that GCC 2.95 calls without reading `$v0`, or a pointer a script passes along as an integer); each row gives its reason. tools/decls.py reports all other disagreements and fails when a row has stopped applying | by hand, rarely |
| `config/us/c_data.tsv` | all globals the C defines, taken from the most recent full build that printed `MATCH`; they count as matched data | `tools/verify.py` |
| `config/us/generated.tsv` | compiler-made functions of a file (a static initializer, and the constructor that calls it), under retail's names | by hand |
| `config/us/statics.tsv` | retail's labels for a function's `static` variables and their guards (docs/AGENT_WORKFLOW.md) | by hand |
| `config/eu/c_status.tsv` | the result of checking each C function at its PAL counterpart | `tools/version_check.py` |
| `config/eu/c_data_status.tsv` | the result of checking each global in `config/us/c_data.tsv` at its PAL address; they count as PAL's matched data | `tools/version_check.py` (`tools/data_check.py`) |
| `config/eu/data_map.tsv` | hand pairings, each with its evidence, of globals both versions have whose PAL address no paired code yields (docs/VERSIONS.md) | by hand |
| `config/us/original_asm.tsv`, `config/eu/original_asm.tsv` | game-code functions that are original assembly or linker leftovers; they count as finished, shown apart from exact C (docs/ASM_CLASSIFICATION.md). The PAL table lists only functions that exist only in PAL | `tools/classify_asm.py` |
| `config/us/padding.tsv` | zero bytes the linker puts between C data to align the next section; they count as matched data | `tools/verify.py` (through `tools/padding.py`) |
| `config/us/link_align.tsv` | sections retail starts further on than their object's own alignment asks, with the alignment they had and the evidence | by hand, rarely |
| `config/us/clean/` | retail's layout as the clean build needs it, so that it builds from the repository alone: splat's linker script (`script.ld`), the names splat gives addresses outside its labels (`symbols.tsv`), and every data label with its address, alignment and, where it is all zeros, size (`labels.tsv`); never retail's bytes (docs/CLEAN_BUILD.md) | `tools/clean_layout.py` |
| `config/<version>/original_data.tsv` | data units that are original assembly (the `.vutext` VU microprograms); they count as matched data (docs/ASM_CLASSIFICATION.md) | by hand |
| `config/us/classes.tsv`, `methods.tsv`, `creators.tsv` | the class map read from retail's class descriptors: per class its parent, id, flags, size and method slots (own or inherited); per function the classes it is a method of; and the functions that create objects of each class | `tools/classes.py` |
| `tools/symbols.py` | the common name map that lets source-reading tools use either name of a symbol | by hand |
| `config/names/`, `include/names.h` | readable names for functions and globals that are named by address, each with evidence. One table per source file (`config/names/game/value.tsv`), one for globals (`data.tsv`), and the macros made from them (docs/NAMING.md) | by hand; `names.h` by `tools/names.py header` |
| `config/us/tables.tsv`, `members.tsv`, `installers.tsv`, `dispatch.tsv` | all remaining function-pointer tables in retail's data (method tables, GCC vtables, callback records), which tables each function appears in, which functions install each table, and calls made through an object's table by slot | `tools/tables.py` |
| `include/functions/<file>.h` | prototypes of all functions a source file defines, spelled as in the definition. Game files include these and do not declare other files' functions themselves | `tools/headers.py write` |
| `src/game/XXXXXXXX.cpp` | matched game C++, one file for each 16 KiB window of `.text` | you |
| `src/game/<name>.cpp`, `config/us/files.tsv` | a real source file, found in retail and proved by building it as a whole (docs/AGENT_WORKFLOW.md). The table gives its code range and the start of its data | you, by hand |
| `src/sdk/XXXXXXXX.cpp` | matched library code in the same windows, compiled with Sony's 2.9-ee-991111, named per file in `config/cflags.tsv` (docs/TOOLCHAIN.md) | you |
| `src/libm/XXXXXXXX.cpp` | the math library (0x204F68–0x2093F0) in the same windows, compiled with Sony's Linux 2.9-ee-991111-01 when the toolchain includes it (docs/TOOLCHAIN.md) | you |
| `include/` | headers of our own | by hand |
| `src/versions/eu/<file>/<function>.cpp` | a PAL-only definition of a function whose PAL bytes are different, compiled in the unit of the file it shares (docs/VERSIONS.md) | you |
| `src/asm/<file>.{c,cpp,s}`, `config/asm_files.tsv` | the clean build's definitions of a file's original assembly functions, written from what they do; not the matching build's source (docs/CLEAN_BUILD.md). The table names the shared file each completes, in link order | you |
| `src/vu/*.vsm` | the clean build's VU microprograms, our own, and the `.vutext` section around them (docs/VU_MICROCODE.md) | you |
| `nonmatching/` | near misses that are never linked, each with a verdict line; `README.md` indexes them | you; verdicts and index by `tools/nonmatching.py` |
| `progress/<version>/report.json`, the README table | the ByteMatch data | `tools/progress.py` |
| `tools/`, `tests/` | setup, splitting and checks | by hand |
| `docs/` | research and decisions | by hand |
| `include/macro.inc` | label macros for the disassembly, for GNU as (splat's built-in ones are turned off) | by hand |
| `baserom/`, `asm/`, `assets/`, `build/`, `include/labels.inc`, `include/include_asm.h` | your own discs and everything generated from them (the last two are left over from older splat runs) | never committed |

Tools accept `--version us|eu|may19` wherever it applies. They take their paths from
`tools/versions.py`.

## Commands

| Command | Purpose |
| --- | --- |
| `python3 tools/setup.py [PATH ...]` | identifies disc images and writes `baserom/<version>/<executable>` |
| `venv/bin/python tools/setup_asm.py --version us` | runs splat to produce `asm/us/` and `build/us/` |
| `python3 tools/toolchain.py` | locates the compiler (`SLY1_TOOLCHAIN`) and the runner for it (`SLY1_RUNNER`, wibo, wine), then compiles a test unit |
| `python3 tools/build.py [--version eu]` | builds what changed and links it, edited or not (an edit moves what follows; the game's code checksums are computed again); prints `built: build/us/SCUS_971.98` |
| `python3 tools/verify.py [--version eu]` | runs the build, then compares it with retail: prints `MATCH ... with N functions from C`, or notes on what no longer has retail's shape and `DIFFER` (exit 1); on `MATCH` writes `config/us/c_data.tsv` and `config/us/padding.tsv` |
| `python3 tools/build.py --clean` | builds `build/us/clean/SCUS_971.98`, the game with no code from the disassembly: the original assembly from `src/asm/`, the VU microprograms from `src/vu/`, the linker remnants left out (docs/CLEAN_BUILD.md) |
| `python3 tools/vu.py scenarios\|replay --source src/vu/section.vsm [--variants]` | runs retail's VU microprograms and ours side by side in the simulator, on scenarios or on frames of PCSX2 savestates, and compares their output and the hardware hazards (docs/VU_MICROCODE.md) |
| `python3 tools/todo.py [--max-size N] [--exclude vu,jtbl,...]` | lists unmatched functions with their tags |
| `python3 tools/check.py FILE.cpp FUNC [--version eu]` | compiles one file and compares one function against retail |
| `python3 tools/version_check.py` | checks every C function at its PAL counterpart and writes `config/eu/c_status.tsv` |
| `python3 tools/check.py src/versions/eu/FILE/FUNC.cpp FUNC` | checks a PAL-only definition, compiled in the unit of its shared file, against PAL |
| `python3 tools/version_src.py todo` | lists PAL-only functions not defined yet, with tags and file |
| `python3 tools/sitesearch.py GENERATOR [--eu] [--summary]` | tries candidate statements at one site of a function (one generator per site), compiling and scoring each; can resume; output in `build/sitesearch/` |
| `python3 tools/permute.py FILE FUNC [--auto]` | tries all orderings of the lines marked `/*P*/` (or of each run of simple statements), compiling and scoring each; stops on EXACT |
| `python3 tools/permuter_setup.py FILE FUNC` | prepares a near miss for decomp-permuter (downloaded into the gitignored `tools/ext/`, never committed) |
| `python3 tools/permute_night.py FUNC ...` | runs decomp-permuter on a series of near misses without supervision, with the barrier-producing rewrites turned off; every zero is spliced back, checked and kept in `build/permute_night/` |
| `python3 tools/tsearch.py FUNC [--minutes N] [--beam N]` | beam search over plain C++ rewrites of `nonmatching/FUNC.cpp` (loop shapes, ternaries, early returns, switch/if, order of statements and declarations, local types, temporaries, helpers, ...; `--transforms` prints the list), compiling and scoring each; improvements and any EXACT go to `build/tsearch/FUNC/` |
| `python3 tools/regdiff.py FILE FUNC` (or `--all`) | tells whether an attempt differs from retail only in registers (`registers`), also in instruction order (`order`), or in the code itself (`code`) |
| `python3 tools/regalloc.py FILE FUNC [--version eu]` | for each register that differs from retail, uses the compiler's `.lreg`/`.greg` dumps to show the value (pseudo) in it, where that value starts and ends, which allocator placed it, what occupied retail's register, and the probable lever |
| `python3 tools/headers.py write\|check` | generates the headers in include/functions/ from the definitions, or checks that they agree (CI, via tests/test_headers.py) |
| `python3 tools/modern_check.py [--check]` | syntax-only compile of the source with a modern Clang, finding code a port's compiler would refuse (CI holds this at zero; docs/PORTING.md lists what a port must still rewrite) |
| `python3 tools/decls.py` | finds declarations whose return type disagrees with the function's C definition or with retail's callers (a wrong `void` shows up as a register tie in the caller), and pointers declared as integers or the other way round (a pointer is 8 bytes on a 64-bit port), except those `config/decls_expected.tsv` explains |
| `python3 tools/params.py [--file main/x.cpp] [--summary] [--version eu]` | finds declarations whose parameters disagree with the function's C definition, using the mangled symbols of the latest build, and names the kind of mismatch (count, linkage, pointer against integer, `void*`, pointee, scalar, float order). The build links by address and misses these; a port's linker would not |
| `python3 tools/nonmatching.py check` | scores the near misses in `nonmatching/` again and writes the index (`--check` checks it is current) |
| `python3 tools/progress.py [--check]` | ByteMatch reports and the README table |
| `python3 tools/padding.py [--check]` | alignment padding between C data, in `config/us/padding.tsv` (`--check` requires the disc, `asm/us/` and the latest build) |
| `python3 tools/clean_layout.py [--check]` | the clean build's layout facts, in `config/us/clean/` (requires `asm/us/` and splat's output in `build/us/`) |
| `python3 tools/inventory.py [--check]` | function tables and the PAL pairing |
| `python3 tools/classify_asm.py [--check]` | decides which game-code functions are original assembly (requires `asm/us/`) |
| `python3 tools/classes.py [--check]` | the class map: classes, methods and creators (requires `asm/us/`) |
| `python3 tools/tables.py [--check]` | the remaining function-pointer tables, with members and installers (requires `asm/us/`) |
| `python3 tools/names.py header\|check\|apply` | readable names: `header` turns `config/names/` into `include/names.h` (moving each row to its proper table), `check` checks the tables' rules, and `apply [--dry-run] [FILE ...]` puts the readable names into declarations and definitions (docs/NAMING.md) |
| `python3 -m unittest discover -s tests` | unit tests for the tools (CI) |
| `python3 tools/proprietary.py` | searches everything git would commit for game data or proprietary material |
| `python3 tests/check_repository.py` | runs `proprietary.py` and the license-header check (CI) |

## Matching rules (from the first matched function on)

These apply from the very first matched function.

### What counts as a match

Only retail's bytes inside a build that is identical to retail. An object file compiled alone does
not count. A masked comparison does not count. A model saying so does not count. When you report,
give the exact commands you ran and their exact output.

### Plain C++

Functions are written in plain C++. Inline assembly inside a function, register pins and
artificial barriers are all forbidden. Every exception is listed below, and nothing outside this
list may contain inline assembly. (`src/asm/` is not the matching build's source: its files
may use assembly for what C cannot express, docs/CLEAN_BUILD.md.)

**Helpers.** The original developers called small inline-assembly helpers from C for instructions
the compiler cannot produce. We use the same kind of helper.

- A helper is a single instruction, or one short sequence, that the compiler cannot emit and that
  recurs across retail's functions.
- It is written once, in a shared header in `include/`, for all functions that need it. Its name
  says what it does.
- A function never contains inline assembly of its own. A helper never reproduces the code of one
  function; that would be assembly disguised as C.
- Retail's bare `sqrt.s` counts as such a helper, and no C form produces it (docs/TOOLCHAIN.md):
  use `Fpu::Sqrt` from include/fpu.h.
- `max.s` and `min.s` are not helpers. They come from g++'s own minimum and maximum operators,
  `a >? b` and `a <? b`, which are plain C++ for this compiler.
- Functions that config/us/original_asm.tsv classifies as `inline` (docs/ASM_CLASSIFICATION.md:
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
| func_001FAA00 (library) | declare its counter as `register s32 i __asm__("$25")`. This is the only register variable any function body may contain | Proved compiled C by experiment (docs/ASM_CLASSIFICATION.md, "Two kernel-library functions examined"); it keeps the original's form. Retail keeps the counter in a caller-saved register across calls, and nothing else achieves that. No other function may do this |
| the library functions issuing `SetTlbWired` and `CurrentThreadIdFromInterrupt` (include/system.h) | use these two system sequences as helpers, though each appears in only one function | The same two kernel-library functions, proved compiled C by experiment (same section). Only they issue these sequences. No other function may do this |
| func_00112C38 (MultiplyScriptValues) | use `Vu0::ScalarInGprAt` (include/vu0.h), a helper with a single site | It is compiled C around a load the compiler cannot emit: a float's word loaded by `lw` directly into a 128-bit GPR as the weight for a VU0 routine. A scan of retail proved the sequence exists only here (docs/toolchain/cse.md). Allowed by name by the maintainer on 2026-11-12. No other function may use it |
| func_0013A498 (FilterParticleVerticesVu0) | run the VU0 microprogram at 0x10 through `Vu0::ParticleFilter` (include/vu0.h), the interface of that microprogram | Its small inline helpers (`Start`, `Next`, `Wait`, `Results`, `Bounds`) keep the vectors in local register variables for $vf21 to $vf31, the registers the microprogram reads and writes, and start it with a `vcallms` that names the nine it reads as inputs. The loads and stores are then the compiler's own moves, as retail's code shows they were. Only this function starts that microprogram (docs/toolchain/vu0-helpers.md). The maintainer allowed an interface for one function, in the form its programmer plausibly wrote, on 2026-11-12. No other function may use it |
| func_00185150 (CollectLightsForSphere) | prepare each pass of its light test with `Vu0::NextLightGroup` (include/vu0.h) | Under the same 2026-11-12 decision. It is one asm statement of four instructions (`ctc2.i` to $vi3, `ctc2.ni` to $vi4, `cfc2.ni` from $vi2, `vnop`) whose output is the mask the function reads; retail's schedule and delay slots show it was one statement and not volatile (docs/toolchain/vu0-helpers.md). Only this function writes $vi3 and $vi4. No other function may use it |
| func_00125C90 (ApplyPlacedObjectTransform) | contain two dead stores | Its copy of the camera offset is assigned again, and never read, after each fade's transform is rebuilt. This makes the compiler keep the copy separate from its source, as in retail (docs/toolchain/cse.md, "A copy that must outlive its source"). No live form was found. The maintainer allowed the two stores for this function on 2026-11-12. No other function may contain a dead store for this reason |
| func_00191AC8 (FitStepToPointGraph) | use `Vu0::ScalarMovedReg` and `Vu0::ScalarMoved` (include/vu0.h), helpers for one function | Each is one `move` between GPRs that puts a float the compiler has placed in a GPR into a 128-bit value (the second also keeps its copy in a slot, like `Vu0::ScalarInGpr`'s). A scan of retail proved that only this function moves a float to a GPR once and copies it at every use (docs/toolchain/loops.md, "An asm kept in its loop"). Allowed by name by the lead on 2026-11-13, under the maintainer's delegation. No other function may use them |
| func_0020BB18 (AllocatePictureBuffers, src/sdk/mpeg_decoder.cpp, library) | contain one statement known not to be the original's: a test that reads a pointer variable before it is assigned, is never true and produces no instruction | Retail needs, at that point, a USE that combine leaves behind when it folds a test holding the last reference to a variable that later lives on the stack (docs/toolchain/sched1.md, "A block whose first cycle holds one insn"). The test stands in for an unknown statement of the original. Eight passes, an independent re-decompilation and a sweep of the build settings found no other form. A comment at the site says so. No other function may contain a stand-in |
| the toolchain's runtime C | use `MUL_WIDE` (include/mul_wide.h): one `multu` whose halves are read from lo and hi | The runtime multiplied this way and no C product gives it. Only that runtime's C may use it |

**The toolchain's runtime.** `libgcc` (config/us/libcalls.tsv) was compiled as C. Its C is
therefore a `.c` file under `src/sdk/`, compiled by Sony's Linux `cc1`, with its own row in
config/cflags.tsv (docs/TOOLCHAIN.md). Its statement macros (`do { } while (0)`) are allowed, as in
the math library: they are that runtime's helpers of that shape, and retail's code needs them.

**Assembly at file scope.** A whole file (`config/us/files.tsv`) keeps the original assembly
functions in its range (`config/us/original_asm.tsv`) at file scope, with bytes taken from the
disassembly. This is not inline assembly inside a function. The markers:

- `ASM_FUNC(func_X);` marks hand-written assembly. Final source.
- `LINKER_REMNANT(func_X);` marks a linker leftover (include/asm_func.h). Final source.
- `LINKER_REMNANT_AFTER_INIT(func_X);` goes after the file's last definition. It marks a leftover
  that retail has between GCC's generated static initializer and its `_GLOBAL_$I$`.
- `INCLUDE_ASM(func_X);` marks a function of the range whose C does not match yet. It is never
  counted as matched (it is not in `config/us/original_asm.tsv` and not in the build's count of
  functions from C). The exact C replaces the line once it matches.
- The build fails if a marker disagrees with `config/us/original_asm.tsv`.

**`volatile`.** It counts as a barrier wherever it only serves to stop the compiler. It is
allowed where the original had it:

- a hardware register, at a fixed address (`*(volatile u32*)0x10002010`) or through a pointer to
  a register block (such as a DMA channel's);
- data shared with hardware, an interrupt handler or another thread (a library's semaphore ids
  and state flags, a field set by an interrupt handler), where retail reads and writes it as
  volatile;
- a copy of such data declared with that data's own volatile type, where retail is proved to read
  the copy as volatile and no plain form gives the same code. The one case is func_001FA6B0's
  stack copy of a packet written by DMA (docs/toolchain/alias-classes.md), by the maintainer's
  decision of 2026-11-12.

A volatile cast on an otherwise ordinary local is not allowed.

**`do { } while (0)`.** It is also a barrier, with these exceptions:

- The math library's bit-access macros in include/float_bits.h: `FLOAT_TO_BITS`, `BITS_TO_FLOAT`
  for a float's bits, and `DOUBLE_TO_WORDS`, `WORDS_TO_DOUBLE`, `DOUBLE_HIGH`, `SET_DOUBLE_HIGH`
  for a double's words. Retail's math library was written with macros of this shape, as its
  8-byte-aligned labels show (docs/TOOLCHAIN.md). src/libm uses them.
- In game code, only where the original developers wrote it: a macro grouping statements, in the
  usual C form (`#define NAME(...) do { ... } while (0)`), that the original plausibly had and
  that retail's code needs. Never a wrapper whose only purpose is to move instructions.
- `ASSERT(cond)` (include/debug_assert.h), the debug build's assertion as compiled in a release
  build. It expands to an empty `do { } while (0)`. GCC 2.95 keeps the loop notes of an empty
  loop that runs once, so retail's code shows where an assertion was. It is allowed only when all
  three conditions hold:
  1. retail's code is proved to need those notes, with the mechanism shown from the compiler's
     dumps in docs/toolchain/;
  2. the site is a plausible place for an assertion (an unreachable check after branches that all
     return, or a check of an argument or state);
  3. a comment at the use names that docs section.

  It is never tried as a variant across functions, and no statements go inside it: a
  run-once loop wrapped around statements is still a barrier.
- One statement macro around statements, by the maintainer's decision of 2026-11-13:
  `BEGIN_WINDOW_SCAN` in func_00130C58 (src/game/curve_segment.cpp). It sets a search's count and
  cursor. Retail is proved to need its loop notes, and every other form was measured or ruled out
  (docs/toolchain/loops.md, "Where a loop's notes count"). Any other function that needs such a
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
static initializer; docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Nothing else of the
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

### Our own names and types

Retail is stripped, so we choose every function, type, field and file name ourselves, from what
retail's code does.

- Functions and globals keep their address names. Readable names are macros from `config/names/`,
  each with evidence; docs/NAMING.md describes the convention.
- Never use an internal name you remember from the original game's source, its prototype or
  another project. A Hungarian prefix such as `psw`, `plo` or `grf` is a sign of one.
- Names of the game's public content (characters, items, levels, moves and modes, as players know
  them) are allowed for what the code is shown to be, with evidence tying the code to it, marked
  `[inference]` where it rests on behavior alone (docs/NAMING.md, "Where a name comes from").
- The single exception is a name spelled by retail's own bytes: the type-name strings of the C++
  runtime's type information in retail's `.rodata` (`9bad_alloc` is the class `bad_alloc`). Use it
  only where a proved file needs it, since the compiler writes that string from the class name
  (docs/NAMING.md). Never a name recalled from the game or another project.

### Near misses

If an attempt is close but not exact, save it in `nonmatching/` with a note of what still differs,
and go on to something else. Give up on a function after roughly ten compiles that bring it no
closer.

## Coordinating work

The pinned [Contributor coordination](https://github.com/OpenThievius/sly1-decomp/issues/1) issue
coordinates matching work. It is a noticeboard. It is not a task queue and not a record of what is
done: `master` is the authority.

- **One comment per contributor.** Before you match anything or give work to agents, check that
  your contributor has exactly one comment in the issue, and add it if missing. Edit that comment
  in place. Never edit another person's comment.
- **Your own reservations only.** Put the scope first: one or a few source files
  (`src/game/00118000.cpp`), then single functions where a file scope would be too large. Do not
  copy or summarize other people's reservations.
- **A cap of 500 unfinished functions per contributor**, counting all branches, worktrees and
  agents. Functions already on `master` are not counted; local matches and open pull requests are.
- **Read the other comments first** and do not overlap. Another person's scope belongs to them;
  ask in a comment if you need it.
- **A reservation ends** once its functions are on `master`, or when you release them in your
  comment.
- **Agents** check their contributor's comment and the remaining allowance before they start or
  assign work. They never grow a reservation beyond 500, and never touch any other comment.

## Which model does what

Use `tools/todo.py` to sort functions by size (docs/AGENT_WORKFLOW.md).

| Model | Work |
| --- | --- |
| Haiku | functions of 400 bytes or less, with many workers running together |
| Sonnet | 401 to 1,000 bytes, plus whatever Haiku gave up on. Near misses go to Sonnet: on those nearest to retail, Sonnet workers matched 40 of 92 (43%), while Haiku retries matched 28 of 420 (7%) |
| Opus | over 1,000 bytes, complex functions, near misses in `nonmatching/`, and the lead role (full build, landing, reports) |

Workers write only in `build/swarm/<worker>/` and never edit `src/`. Only the lead lands work, and
only after a full build. An EXACT from a worker is not a match until `tools/verify.py`, with that
function linked, prints `MATCH`.

## Rules

- **Everything is our own derivation.** Everything here is derived from the retail executable of
  your own disc and from public hardware documentation; nothing is taken from anyone else's work:
  no code, symbol maps, splits, names or notes from other decompilations or ports of this game,
  and no third-party code. Never use Sony's SDK source, samples or headers, or any leaked or NDA
  material, even as a reference.
- **The toolchain's archives have two uses, and only these.** `tools/classify_asm.py` reads the
  source-file name (`.S` or `.c`) recorded by a member of the toolchain's `libc.a` or `libm.a`, to
  classify a function as original assembly (docs/ASM_CLASSIFICATION.md). For the compiler's
  runtime, a member of the toolchain's `libgcc.a` may be read for the same source-file kind and
  compared word for word with retail (relocations masked) to confirm where one of the runtime's
  files ends (docs/toolchain/still-to-qualify.md, "The runtime's files"). Nothing else is read
  from the archives, and nothing from them enters the repository.
- **Nothing from the prototype.** No code, data, symbol names, signatures, types, field names or
  file lists from it, and no tool that extracts them. You may look at it to understand a function
  only if what you then write is wholly your own, reasoned from retail's bytes (docs/PROTOTYPE.md).
  If unsure, treat it as copied and leave it out.
- **No proprietary material, ever**: disc images, executables, `asm/`, `assets/`, build output,
  dumps, the compiler or any SDK binary, SDK headers, or symbolic links to a toolchain or disc.
  Not in a commit, on a branch or in a pull request. `tools/proprietary.py` checks this (it runs
  from `tests/check_repository.py` and in CI). Never weaken it to let a file through.
- **License.** The whole repository is CC0 1.0 Universal (LICENSE). Every source file carries
  `SPDX-License-Identifier: CC0-1.0` at its top, and the check enforces it.
- **English, in American spelling,** for everything that lands here: docs, comments, commit
  messages, tool output and readable names (`color`, `center`, `gray`, `initializer`, `normalize`,
  `behavior`, `license`, `canceled`, `labeled`; docs/NAMING.md). The game's own text and quoted
  legal text stay as they are.
- **Do not delete what you did not create**, and do not touch other people's uncommitted work.
- **The branch is `master`.** Never rewrite its history and never force-push to it.

## Commits

The rules (CONTRIBUTING.md, "Commits"):

- Use Conventional Commits with a scope: `feat(us): ...`, `fix(tools): ...`, `docs: ...`,
  `build: ...`, `chore: ...`. The summary states what the change does or what is now true, in lower
  case and with no full stop.
- Write a prose body wrapped at 72 columns, covering what changed, why, and what you verified (the
  commands and their output).
- Make each commit one logical change, and leave the tools and checks working after each.
- Add no `Co-authored-by:` trailers or other attribution lines for AI tools.
- Push or open pull requests only when asked to.
