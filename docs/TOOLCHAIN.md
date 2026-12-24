# The toolchain

You bring the compilers yourself. They are proprietary: the repository never holds them and
copies nothing out of them. The tools look for them outside the tree.

## The compilers

All of them come from Sony's PlayStation 2 SDK, release 2.4. Each is a folder under the SDK's
`ee/gcc/lib/gcc-lib/ee/`:

| Folder | Banner | Builds |
|---|---|---|
| `2.95.3` | GCC 2.95.3 SN BUILD 1.14 (SN Systems) | the game's code (`src/game/`): C++ |
| `2.9-ee-991111` | GNU 2.9-ee-991111b (Sony's) | most of `src/sdk/`: Sony's libraries (the kernel calls, DMA and graphics, the IOP clients, the memory card, pad and CD libraries, the IPU and the MPEG decoder) and part of the C library |
| `2.9-ee-991111-01` | Sony's Linux build of the same release | the math library (`src/libm/`), and in `src/sdk/` the compiler's runtime (division, soft float, the unwinder), the C++ runtime and the rest of the C library |

`config/cflags.tsv` gives each file its compiler and flags: one row per file, never per function.
A C file (`.c`) goes through the release's `cc1`, a C++ file through its `cc1plus`.

## Flags

| Flags | Files |
|---|---|
| `-O2 -G0 -fno-exceptions -fno-rtti -mvu0-use-vf0-vf15` | the game's code (the `default` row) |
| `-O2 -G0 -fno-exceptions -fno-rtti -mvu0-use-vf0-vf30` | ten game files: particle_system.cpp, vehicle_effects.cpp, curve_segment.cpp, font.cpp, world_contacts.cpp, script_builtins.cpp, trail_ribbon.cpp, portrait_window.cpp, object_group.cpp, aim_reticle.cpp |
| the `default` row's and `-fconserve-space` | 17 game files that define large zeroed buffers and construct no global, to keep the buffers out of the executable's data ([BUILDING.md](BUILDING.md), "Where the code differs from retail's") |
| `-O2 -G0 -fno-exceptions` or `-O2 -G0` | the libraries, by file |
| `-O2 -G0 -fexceptions` | src/sdk/throw.c |

- `-fno-exceptions`: without it, each file gets C++ exception frame records in `.data`. Retail
  has just four, all in library code.
- `-fno-rtti`: retail's game vtables begin with a zero word, where RTTI would put the type
  descriptor. The libraries' vtables (the runtime's `bad_alloc` and its exception classes) do
  fill that word; they have their own rows.
- `-mvu0-use-vf0-vf15` lets the compiler keep 128-bit values in the VU0 registers $vf1 to $vf15:
  constraint `j` (class `VU_REGS`) names them, and the compiler loads, stores and moves such
  values itself (`lqc2`, `sqc2`, `qmtc2`, `qmfc2`). Without it the class has no registers, and the
  helpers of include/vu0.h do not compile. The range also sets the threshold at which the
  compiler hoists a loop invariant out of a loop that contains a call (64 + N for
  `-mvu0-use-vf0-vfN`), which is why ten files use `-mvu0-use-vf0-vf30`: retail's code in them
  needs the higher threshold.

## The pipeline

tools/compile.py runs the compiler driver's steps one by one: the release's preprocessor `cpp`
with the macros the driver would define, then `cc1plus` (or `cc1`), then the assembler,
`ee/bin/as` of 2.9-ee-991111 (GNU as 2.9-ee-991111b), with the driver's options (`-G0 -O2`).
2.9-ee-991111-01 takes the preprocessor of 2.9-ee-991111. Sony's libraries, the files compiled with
2.9-ee-991111, take Sony's June-2000 assembler instead where the toolchain has it ("Getting the
compilers"), as retail's did, all but the graphics library (src/sdk/graph.c). The assembler matters, because
the compiler leaves macro expansion and hazards to it:

- it expands `move` to `daddu`, as retail does (a current GNU as writes `or`);
- it puts no `nop` after `mtc1` before the register is used, as retail does
  (`bin/ee-as.exe`, another build of the same release, inserts one);
- it pads short loops for the R5900's short-loop erratum, putting nops before the backward
  branch until five instructions precede it.

Where a toolchain's assemblers differ from the ones that built retail, the matching build corrects
the text it gives them, each correction only where a probe of the assembler shows it is needed
(matching/docs/LAYOUT.md). The game's build makes no correction: without the June-2000 assembler
it still builds, with a `nop` in some delay slots of Sony's libraries that retail fills.

GNU objcopy then reorders the object's symbol table the way a modern linker expects; it does not
touch the code.

## Getting the compilers

The project does not distribute the compilers; you must obtain them yourself and keep them
outside the repository. `SLY1_TOOLCHAIN`, or a `toolchain` link in the repository's root, names
where they are: one folder, or several separated by `:` (`;` on Windows), each either

- a **toolchain tree**, a folder that holds `lib/gcc-lib/ee/RELEASE/` (`cpp`, `cc1`, `cc1plus`)
  and maybe `ee/bin/as`, such as the SDK's `ee/gcc` directory, which holds
  `lib/gcc-lib/ee/2.95.3/`, `lib/gcc-lib/ee/2.9-ee-991111/` and the assembler; or
- a **folder of toolchain trees**, one per release, such as a set of compilers built from
  source: every subfolder that is a tree is used.

```sh
ln -s /path/to/ee/gcc toolchain     # or: export SLY1_TOOLCHAIN=/path/to/ee/gcc
export SLY1_TOOLCHAIN=/path/to/trees  # a folder of trees (one per release)
```

The [OpenThievius](https://github.com/OpenThievius/OpenThievius) repository's
`tools/openthievius.py setup` creates the `toolchain` link for you.

How each program is found and run (tools/toolchain.py):

- A program may be a Windows one (`cc1plus.exe`) or a native one (`cc1plus`, executable). A
  native one is used first; the SDK's folders also hold old Linux builds of some programs, which
  are not executable and are skipped.
- The Windows programs run under [wibo](https://github.com/decompals/wibo) or Wine: the runner is
  `SLY1_RUNNER` if set, else a `wibo` link in the repository's root, else `wibo` or `wine` on
  `PATH`.
- A native program is a 32-bit x86 Linux one: on x86 Linux it runs directly, elsewhere in an
  i386 Docker container (`SLY1_LINUX_RUNNER` overrides this).
- Where two trees hold one release, the one whose compiler prints the banner of the table above
  is used (SN's GCC 2.95.3 exists in several builds; the game needs 1.14).
- The assembler is `ee/bin/as` of the tree that holds 2.9-ee-991111, whatever other trees hold.
- Optionally, Sony's own June-2000 build of 2.9-ee-991111-01's `ee/bin/as`, in any tree or
  package: `python3 tools/toolchain.py` lists it as `June-2000 as` when it finds it. That build
  moves the instruction before a jump or a return into its delay slot in reorder mode, where the
  build of its released source (the one most packages hold) and 2.9-ee-991111b's leave the
  slot empty, and a probe tells them apart. Both builds assemble Sony's libraries, all but the
  graphics library, with it; where it is missing, the matching build stands in for it
  (matching/docs/LAYOUT.md).

The toolchain and runner links are ignored by git, and `tests/check_repository.py` refuses them
if they are ever staged.

Sony's own package of the Linux build 2.9-ee-991111-01 also works where it is unpacked into a
folder of a tree (`ee-gcc-2.9-991111-01` or `ee-gcc-2.9-dtls13010`), or wherever
`SLY1_LINUX_TOOLCHAIN` points: its `cc1.bin` and `cc1plus.bin` run through the package's loader
`lib/ld-2.3.6.so`. Without any 2.9-ee-991111-01, the Windows 2.9-ee-991111 compiles those files:
the game still builds, but their code differs from retail's.

Check the setup with:

```sh
python3 tools/toolchain.py      # finds each release's programs and compiles a test unit with each
```

## GNU binutils

GNU binutils for MIPS assemble the files of `src/asm/` and the VU section and link the executable:
`mips-linux-gnu-as`, `-ld` and `-objcopy`, with `-march=r5900 -mabi=eabi`. Install
them with `brew install mips-linux-gnu-binutils` or your distribution's
`binutils-mips-linux-gnu`; `MIPS_PREFIX` sets another prefix.
