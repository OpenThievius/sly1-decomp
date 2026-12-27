# Building the game

    make                  # build/us/SCUS_971.98, the NTSC-U version
    make VERSION=eu       # build/eu/SCES_509.17, the PAL version
    make check            # the source checks and the unit tests
    make clean            # removes build/

`make` compiles the C and C++ of `src/` that changed, assembles the files of `src/asm/` and the VU
microprograms of `src/vu/`, links everything into `build/us/SCUS_971.98` (with the `.elf` and the
linker's `.map` beside it) and prints `built: build/us/SCUS_971.98`. It needs no disc: the
repository and your compiler are enough. The result is the game, but not retail's executable byte
for byte: the functions retail wrote in assembly and the microprograms are our own here (below).
The byte-for-byte rebuild is the matching build's ([matching/README.md](../matching/README.md)).

## What you need

| Requirement | Notes |
|---|---|
| Python 3.9 or later, and `make` | |
| GNU binutils for MIPS | `brew install mips-linux-gnu-binutils`, or `binutils-mips-linux-gnu` from your distribution; another prefix through `MIPS_PREFIX` |
| The compiler, linked as `toolchain` | SN Systems' GCC 2.95.3, which built the game, and Sony's 2.9-ee-991111, which built its libraries, both from Sony's PlayStation 2 SDK 2.4 ([TOOLCHAIN.md](TOOLCHAIN.md)). They are proprietary: you must obtain them yourself |
| [wibo](https://github.com/decompals/wibo) or Wine, linked as `wibo` | runs the compiler where it is a Windows program (the SDK's); native Linux builds of the compilers need none ([TOOLCHAIN.md](TOOLCHAIN.md)) |

```sh
ln -s /path/to/ee/gcc toolchain
ln -s /path/to/wibo wibo
python3 tools/toolchain.py        # finds both and compiles a test unit
make                              # built: build/us/SCUS_971.98
```

To play it, a PS2 emulator boots it with your disc for the game's data ("Checking that it runs").

The Makefile's variables:

| Variable | Default | Use |
|---|---|---|
| `VERSION` | `us` | `us` or `eu` |
| `BUILD` | `build/$(VERSION)` | the output folder |
| `PYTHON` | `python3` | |
| `COMPILE` | `$(PYTHON) tools/compile.py` | the command that compiles one C or C++ file |
| `COMPILE_DEPS` | | more files that `COMPILE` is made of: a change to one compiles everything again, as a change to `tools/compile.py`, `config/cflags.tsv` or the toolchain does |
| `MIPS_PREFIX` | `mips-linux-gnu-` | the prefix of GNU as, ld and objcopy |

## How it works

- **The link lists.** `link/us.txt` and `link/eu.txt` list the files each version links, one
  path per line, in link order: C and C++ files, the files of `src/asm/`, and
  `src/vu/section.vsm` last. Lines starting with `#` are comments (the Makefile skips every line
  that starts with punctuation). PAL's list leaves out the one file PAL does not link
  (`src/sdk/substring.cpp`) and adds the files only PAL links
  (`src/eu/only/`). Neither lists `src/sdk/launch_patch.cpp`: `src/asm/launch_patch.cpp` stands in
  for it (below).
- **Compiling.** `tools/compile.py SRC OUT` compiles each C or C++ file with its compiler and
  flags from `config/cflags.tsv` ([TOOLCHAIN.md](TOOLCHAIN.md)): the preprocessor, `cc1` or
  `cc1plus`, the compiler's assembler, then objcopy. For PAL the Makefile adds `-D VERSION_EU`.
  It also writes `OUT.d`, the file's header dependencies, which the Makefile includes. The
  toolchain's programs, and GNU as and objcopy, are recorded in `build/<version>/toolchain.txt`,
  so that another toolchain compiles everything again.
- **Functions written in assembly.** Retail has functions its developers wrote in assembly. Their
  definitions here are the files of `src/asm/`, written from what each function does (below). A
  C or C++ file there is compiled like any other; a `.s` file is assembled with GNU as.
- **VU microprograms.** `tools/vu.py` assembles the `.vutext` section from `src/vu/section.vsm`
  ([VU_MICROCODE.md](VU_MICROCODE.md)): the two DMA chains sent at startup and the two blocks the
  draws send, around our own microprograms, which it includes from the files beside it. The C
  refers to the section's parts and the VU1 entries by the labels the source exports.
- **Linking.** Both versions link with `link/sly1.ld`, which lays out one load
  segment from the program's base address: `.text`, `.vutext`, `.rodata`, `.data`,
  `.gcc_except_table` and `.bss`, each object's sections in the list's order. Nothing else has a
  fixed address. The script sets the names the program entry uses (`_bss_start`, `_stack`,
  `_stack_size`, `_end`), the heap's start and `_gp`'s value. `link/aliases.ld` gives the names
  the compiler's runtime goes by.
- **Start-up lists.** The compiler emits no `.ctors` section: a file with static objects gets a
  static initializer (`_GLOBAL_$I$...`), one with exception handlers its frame information.
  `tools/constructors.py` writes the lists the start-up code walks (`g_constructorList`, the
  destructors after it, `g_frameInfoList`) from the objects, in link order, as a collect2 link
  would; a function whose prototype carries `__attribute__((constructor))` joins them.
- **The checksums.** The game checks its own code with four CRC-32 sums. After the link,
  `tools/checksums.py` writes the four words of `g_codeChecksumWords` so that each check comes to
  zero over its range, and writes the executable. An edited build therefore passes its checks.

## Editing the source

Edit files in `src/` and run `make`: it recompiles what changed, and what includes a changed
header, and links the executable again. Since only the program's start is fixed, code or data
that grows or shrinks moves everything after it, and the executable still runs; the checksums are
computed for the new code.

- **A new file** gets a line in `link/us.txt` (and `link/eu.txt` if PAL links it), where its code
  belongs, and a row in `config/cflags.tsv` if it needs flags or a compiler other than the `default` row's. Its static
  initializers run at start-up: the start-up lists take them from its object.
- **PAL's code** is written in the shared files under `VERSION_EU`, at the smallest unit that
  differs (matching/docs/VERSIONS.md, "PAL's own C"). The files of `src/asm/` and the VU section
  source are shared; the section is assembled with `--version eu`, which changes only the
  clipper's guard-band constant (15.8 in PAL, 18.1 in US).

## The files of src/asm/

They replace retail's assembly, and what binds them is doing what retail's function does. Plain C
where C can say it; assembly, inline or in a `.s` file, only for what C cannot express (system
calls, `di` and `ei`, cache operations, `eret`, COP0 and VU0 control registers, and the program
entry, which runs before any C can) or cannot do fast enough for the game (the movies' motion
compensation). Each function is written from what it does, never pasted from the disassembly,
with a comment saying so and why any assembly is needed. Only public sources are cited, never
Sony's manuals, which are confidential.

| File | Functions | How |
|---|---|---|
| memory_compare.c, memory_copy.c, memory_move.c, memory_set.c, string_compare.c, strncpy.c | CompareMemory, CopyBytes, MoveMemory, FillMemory, CompareStrings, CopyStringBounded | C on 8- and 16-byte words, with one-instruction helpers for the EE's multimedia instructions where C has no form (building a fill pattern, comparing 16 bytes); faster than retail's at the sizes and alignments the game uses, much faster on unaligned data |
| mpeg_motion_compensation.c | the 16 prediction routines, AddAndClampMacroblock, ClampMacroblock | C on 128-bit values with one-instruction helpers for the EE's multimedia instructions, as fast as retail's or faster. Written one pixel at a time in C, the movies ran several times too slowly to keep up with their sound |
| command_channel.cpp | WriteBackDataCacheRange | C around a one-instruction `cache` helper, eight lines between each pair of `sync`s |
| global_constructors.cpp | ResumeFromSavedContext, RunConstructorList | an exception return: a saved context in our own layout (a C struct), restored by a file-scope asm block generated from a register list, with its handler entry kept at +0x40 (where the kernel patch installs it); the constructor walk in C |
| iop_reset.s | two kernel calls | assembly |
| system_calls.s, alarm_patch.s, tlb_patch.s, tlb.s | the kernel call stubs | assembly |
| launch_patch.cpp | InstallLaunchPatch, in place of the whole of src/sdk/launch_patch.cpp | does nothing. Retail patches the kernel of the oldest consoles (those that do not keep a field of their settings, as BIOS 1.00) to end the running program's threads and handlers before it starts another. The game starts no other program, and on its way out the kernel ends them itself: in PCSX2 with BIOS 1.00 the game comes back to the console's menu without the patch too |
| alarm_patch.s | the patch src/sdk/alarm_patch.cpp copies into the kernel's memory (`g_alarmPatchCode`): the handlers of the four system calls on alarms, of timer 3's interrupt and of the call that ends an alarm's function, and the one that finds them; and the code that runs an alarm's function in user mode (`g_alarmHandlerCallerCode`) | assembly, for COP0's registers, `ei` and `eret`: a slot for each alarm's number and a list of the numbers in the order they are due, where retail moves whole records. It shares no run of four instructions with retail's, nops aside |
| tlb_patch.s | the patch src/sdk/tlb_patch.cpp copies into the kernel's memory (`g_tlbPatchCode`): the handlers of the five system calls on the TLB, and the one that finds them | assembly, for the TLB's instructions and COP0's registers: a table of handlers indexed by the call's number, and handlers that use no stack and call nothing. The longest runs it shares with retail's are two of nine instructions, in the two calls that write an entry: the moves of the arguments to COP0, the write between its two `sync.p` and what follows it |
| entry.cpp | EnterProgram, EndMainThread, ExitProgram | C, but for a six-instruction prologue that sets `$gp` and a boot stack (no C can run before it): the C clears `.bss` and the stack, creates the main thread and the heap with kernel calls, then runs the game |
| src/vu/: vu0.vsm, vu1_startup.vsm, group_main.vsm, group_finish.vsm, particle_outline.vsm | the VU0 programs, the VU1 startup, the group program (prologues, skinning, morphs, lighting, tails; finishing, clipper, projector) and the alternate program (particles, the models' outlines) | VU microcode of our own structure, assembled by tools/vu.py; compared with retail's `.vutext` as aligned 8-byte instruction pairs, the only runs of five or more that the two share are two runs of six, ours at 0x470 against retail's at 0x2D0 and 0x320 (US and PAL alike): a program's end (a NOP with the E bit and the NOP in its delay slot) followed by the packet's closing VIF MSCAL, its DMA end tag and their zero padding, none of it microcode of its own. The VU0 particle step keeps retail's arithmetic and timing: StepParticlesVu0 stores two of its results without waiting for it, so the EE races it |

Each replacement was checked against retail's function, for its results and for its speed.

## Where the code differs from retail's

Apart from `src/asm/` and the VU section, the game's build compiles the same source as the
matching build, so its functions must be retail's code at other addresses (AGENTS.md, "Rules").
`matching/tools/address_check.py` compares each with retail's, relocations aside, whatever its
size, and fails on any whose words differ unless `matching/config/other_code.tsv` gives the
reason. None does now. The three functions of `src/sdk/launch_patch.cpp` are not in the build at
all. (`-fconserve-space`, which keeps a file's large zeroed buffers out of the executable's data,
is not given to a file that constructs a global: with it, GCC 2.95 guards the construction with a
sentry retail does not have.)

Retail's globals are not always each its own memory. The game's largest buffers are one block
that loading a level, drawing the game and playing a movie take in turn (`g_sharedBuffers`,
`include/shared_buffers.h`), and the source defines it as one union of the three layouts, so the
game's build lays it out as retail does.

The compiler's choice between two equally good registers can depend on how a name is spelled.
The matching build spells every global and function by its address name
(`matching/include/names.h`, `D_00274720`), the game's build by its readable name, so a readable
name can give a function other registers than retail's while the matching build still matches.
Three did: `DrawBinocucomRim`, `SetupHideoutChoices` and `UnloadLevelMusic`, each with two
callee-saved registers traded (`s2` and `s3`, `s7` and `s8`, `s0` and `s1`), because of one
global each. Those globals are named `g_binocucomBlueColor`, `g_hideoutCaptionText` and
`g_levelMusicPlayState`, spellings that give retail's registers in US and PAL alike. Renaming one
of them can bring a swap back; `address_check.py` reports it as "compiled to other code than
retail's".

## Checking that it runs

In PCSX2, boot `build/us/SCUS_971.98` with your disc for its data
(`pcsx2-qt -elf build/us/SCUS_971.98 -- <disc image>`). On 2026-12-09, with the C replacements,
it reached the end of the boot videos in 19.5 s and frame 1000 in 36 s, ran at 60 frames a second
with the game's three code checks passing (`g_memoryChecksumFailed`, `g_codeChecksumFailed` and
`g_movieChecksumFailed` all 0), and played a movie with the right picture, speed and sound. With
our microprograms, the title screen, play in a level (lit and skinned characters, outlines,
particles, the HUD and menus) and a movie looked and played as in the real game, at 59.9 frames a
second, with the code checks passing.

The PAL build, `build/eu/SCES_509.17` with the PAL disc, was run the same way on 2026-12-10: the
title screen, a level and a movie looked and played as in the real game, at 50 frames a second,
with the code checks passing.

On 2026-12-18 both builds were run again in PCSX2 2.8.2: the US build ran at 60 frames a second
and the PAL build at 50, past the boot videos, with the three code checks passing. A build whose
data the linker lays out freely must give every buffer that goes to the IOP by SIF DMA its 64-byte
alignment in the source: without it (from 2026-12-10 to 2026-12-18) the sound library's command
buffers landed on 8-byte boundaries, and the game stopped on a black screen after its first
frame.

On 2026-12-21 both builds, with Sony's libraries assembled by the June-2000 assembler
([TOOLCHAIN.md](TOOLCHAIN.md), "The pipeline"), were played in PCSX2 2.8.2 and worked as they
should. The US build ran at 60 frames a second with the three code checks passing.

To repeat these runs: the frame rate is PCSX2's on-screen counter, and the three checks' flags
are words whose addresses `build/us/SCUS_971.98.map` (`build/eu/SCES_509.17.map` for PAL) gives;
read them in PCSX2's debugger (its memory view) once the title screen shows. Each is 0 when its
check passed.
