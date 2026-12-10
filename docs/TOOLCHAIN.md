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
| `-O2 -G0 -fno-exceptions -fno-rtti -mvu0-use-vf0-vf30` | four game files: world_listed_object.cpp, path_follower_helpers.cpp, curve_segment.cpp, font.cpp |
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
  `-mvu0-use-vf0-vfN`), which is why four files use `-mvu0-use-vf0-vf30`: retail's code in them
  needs the higher threshold.

## The pipeline

tools/compile.py runs the compiler driver's steps one by one: the toolchain's `cpp.exe` with the
macros the driver would define, then `cc1plus` (or `cc1`), then the assembler, `ee/bin/as.exe`
(GNU as 2.9-ee-991111b), with the driver's options (`-G0 -O2`). That assembler matters, because
the compiler leaves macro expansion and hazards to it:

- it expands `move` to `daddu`, as retail does (a current GNU as writes `or`);
- it puts no `nop` after `mtc1` before the register is used, as retail does
  (`bin/ee-as.exe`, another build of the same release, inserts one);
- it pads short loops for the R5900's short-loop erratum, putting nops before the backward
  branch until five instructions precede it.

Two of tools/compile.py's steps correct for differences between this assembler and the ones that
built retail:

- **tools/short_loops.py**, on every compiled file. This assembler miscounts a loop's length where
  its internal list of code fragments breaks (roughly every 4 KB of code) and then pads loops
  that need no padding. The tool assembles each loop by itself, writes the nops it gets there
  into the text, and points the branch at a forward alias of its label so that the assembler adds
  none of its own.
- **tools/volatile_slots.py**, on every file compiled with 2.9-ee-991111. Sony's libraries went
  through an assembler that moved a volatile store or load (or the end of a 64-to-32-bit
  truncation) into the delay slot of the next call or return; this assembler leaves a `nop`
  there. The tool makes the same moves.

GNU objcopy then reorders the object's symbol table the way a modern linker expects; it does not
touch the code.

## Getting the compilers

The project does not distribute the compilers, link to them or say where to get them; you must
obtain them yourself. Keep them outside the repository and link the SDK's `ee/gcc` directory,
which holds `lib/gcc-lib/ee/2.95.3/` and `lib/gcc-lib/ee/2.9-ee-991111/`:

```sh
ln -s /path/to/ee/gcc toolchain     # or: export SLY1_TOOLCHAIN=/path/to/ee/gcc
```

The [OpenThievius](https://github.com/OpenThievius/OpenThievius) repository's
`tools/openthievius.py setup` creates the `toolchain` link for you.

On macOS and Linux the Windows tools run under [wibo](https://github.com/decompals/wibo) or Wine.
The runner is `SLY1_RUNNER` if set, else a `wibo` link in the repository's root, else `wibo` or
`wine` on `PATH`. The `toolchain` and `wibo` links are ignored by git, and
`tests/check_repository.py` refuses them if they are ever staged.

The Linux build 2.9-ee-991111-01 is found in a folder of the toolchain directory
(`ee-gcc-2.9-991111-01` or `ee-gcc-2.9-dtls13010`), or wherever `SLY1_LINUX_TOOLCHAIN` points. It
is a 32-bit x86 Linux program: on x86 Linux it runs directly, elsewhere in an i386 Docker container
(`SLY1_LINUX_RUNNER` overrides this). Its preprocessor and assembler are the Windows ones of the
same release. Without it, the Windows 2.9-ee-991111 compiles those files: the game still builds,
but their code differs from retail's.

Check the setup with:

```sh
python3 tools/toolchain.py      # finds the tools and compiles a test unit
```

## GNU binutils

GNU binutils for MIPS assemble the files of `src/asm/` and the data runs and link the executable:
`mips-linux-gnu-as`, `-ld`, `-objcopy` and `-objdump`, with `-march=r5900 -mabi=eabi`. Install
them with `brew install mips-linux-gnu-binutils` or your distribution's
`binutils-mips-linux-gnu`; `MIPS_PREFIX` sets another prefix.
