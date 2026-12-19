# For whoever ports the game

The source is written for the PS2 and for the compilers that built the game
([TOOLCHAIN.md](TOOLCHAIN.md)), so a portable implementation of anything below belongs in a port,
not here. This page says where the PS2-specific parts are; it does not say how
to port.

## The vector seam: include/vu0.h

Every vector operation of the game's code goes through the helpers of include/vu0.h
(`Vu0::Vec`, `Vu0::Add`, `Vu0::Dot`, `Vu0::Rotate`, `Vu0::Transform`, ...) and a few of
include/fpu.h (`Fpu::Sqrt`). They exist so that retail's VU0 macro-mode instructions come out
of plain C++; the body of each is one `__asm__` statement of VU0 instructions.

- Each helper's comment ends in a "Computes:" line: the result per lane (x, y, z, w), which lanes
  are not defined, which lane a broadcast form uses, the accumulator expression, and the
  behavior of `vdiv` and `vsqrt` at zero and negative inputs. The header's top comment
  lists the VU0 float conventions (no infinity or NaN, rounding toward zero, denormals as zero).
- A port replaces the header: the same names and signatures with portable bodies. Callers pass
  vectors as `u128`/`Vu0::Vec` values and as 16-aligned 16-byte objects in memory, so the
  replacement also decides what a vector value is (four floats, a SIMD register).
- Not everything in it is arithmetic. The `ToFloat*`, `ToBits`, `FromFloat*`, `Scalar*`,
  `Splat`, `FromFloats`, `Transpose` and `StoreX` helpers are moves between GPRs, FPU and VU0
  registers or MMI shuffles; several of them (`Scalar`, `ScalarInGpr`, `ScalarAt*`) exist only
  to place a stack store or a load as retail did, and in meaning are plain float-to-vector
  conversions.
- Two interfaces are not arithmetic at all: `Vu0::ParticleFilter` (the microprogram at 0x10)
  and `Vu0::NextLightGroup` with `LoadVf`, `CallMs`, `MoveToVi` and `ReadViWait` (the light
  test microprograms at 0x60 and 0x168). Each is used by one function
  (`FilterParticleVerticesVu0`, `CollectLightsForSphere`); a port reimplements the
  microprograms' work in those two functions.
- A few other helpers serve one function each: `Vu0::ScalarInGprAt`, `ScalarGprMove` and
  `ScalarGprMoveSlot` (conversions of a float to a vector), `SetTlbWired` and
  `CurrentThreadIdFromInterrupt` (include/system.h, system calls of the kernel library), and
  `ResetVu1` and `ReadVpuStat` (include/system.h, VU1's reset and status for the graphics
  library's ResetGsPaths and WaitGsPaths). None changes what its function computes. The one
  register variable of the source (`index` in SetUpTlbEntries, src/sdk/tlb.cpp) is the same
  kind of exception.

## The other PS2-specific parts

| What | Where |
| --- | --- |
| VU microprograms (VU0 and VU1 microcode) | `src/vu/`, our own ([VU_MICROCODE.md](VU_MICROCODE.md) maps what each program reads, writes and draws); a port reimplements their work |
| Functions retail wrote in assembly | defined in `src/asm/` ([BUILDING.md](BUILDING.md)), in C where C can say it, and declared for their callers in include/asm_functions.h |
| Graphics: GS and VIF packet building, DMA chains | game code writes the packets with the packet writer (`g_vifPacketWriter`, include/globals.h; `AddDmaEndTag`, `SubmitPacketBuffer` in src/game) and the DMA helpers of src/sdk (`dma.c`, `graph.c`); the packets' contents are the PS2's GIF, VIF and DMA formats |
| Sony libraries (kernel calls, IOP clients, memory card, pad, CD, IPU and MPEG, the C and C++ runtime) | `src/sdk/` (`system_calls.cpp`, `iop_*`, `memory_card_client.cpp`, `cdvd.c`, `pad.c`, `ipu_*`, `mpeg_*`, `exception.cpp`, `unwind.c`...), built with Sony's compiler; the IOP side's modules are on the disc and are not here |
| The math library | `src/libm/`, the toolchain's own C library functions; a port uses its platform's |
| Hardware registers and scratchpad | `volatile` accesses at fixed addresses (`*(volatile u32*)0x10002010`), DMA channel blocks, the scratchpad transfers (`StartToSprChain`, `StartFromSprChain`) |
| Inline-assembly helpers other than vu0.h | include/system.h (system and MMI instructions), include/mul_wide.h (`MUL_WIDE`, the runtime's multiply with hi and lo), include/fpu.h |
| A stand-in statement | AllocatePictureBuffers (src/sdk/mpeg_decoder.cpp): a test that is never true and produces no instruction, there only because retail's code needs what it leaves behind in the compiler; it is not the original's statement |
| A local retail reads unset | UpdateColliderBounds (src/game/collider.cpp): `radiusSquared` is compared before it is set when the first part it measures has no reach, as in retail, whose code an initializer would change; a port initializes it to 0 |

## Data and types a port meets

- **32-bit pointers.** The PS2's pointers are 32 bits, and the structures keep retail's layouts,
  so their `sizeof` checks (`check_X` typedefs) assume 4-byte pointers. Where the code keeps an
  address in an integer, because a pointer type would change retail's code, the integer is
  `sptr` or `uptr` (include/common.h): `s32` and `u32` here, `intptr_t` and `uintptr_t` in a port
  on 64-bit pointers, which changes only those two lines. They hold the property descriptors'
  getters and setters (include/property_descriptor.h), the list walks' frames (`WordListFrame`,
  include/list_iter.h), the stream readers' buffer addresses (include/stream_reader.h,
  include/buffered_stream.h), the spawners' arrays (`SpawnSetup`, src/game/effect_spawner.cpp),
  the plane trees' children (`PlaneNode`, include/plane_node.h) and the node a point falls in
  (FindPlaneTreeNodeForPoint), and the address arithmetic that aligns a buffer or indexes an array
  of pointers (`i * sizeof(void*) + (uptr)arr`). A pointer stored at an address the code does not
  trust to be aligned is `PtrP` (include/shapes.h).
  What still carries an address in 32 bits:
  - **script values.** The script machine's integer (`ScriptValue::i`, tag 0x14) holds object
    and sound-level handles (PushSoundLevelBuiltin, ReadPropertyValue's property references):
    a port makes the value's word pointer-sized or hands scripts a handle table;
  - **the hardware's words**: DMA tags and channel addresses (`g_vif0Channel` and the other
    channels in src/game/packet_writer.cpp, `dma.c`), the uncached `0x20000000` segment, the
    IOP request words and the VU microcode addresses, all of which a port replaces with its own
    graphics, sound and file layers.
- **128-bit values** are `u128` (`unsigned int` with `mode(TI)`, include/vu0.h): four 32-bit
  lanes in one register, with the 16-byte alignment `lqc2`, `sqc2`, `lq` and `sq` need. The
  structures that hold vectors are 16-aligned; a port keeps the alignment if it uses SIMD loads.
- **Names** are the source's real symbols ([NAMING.md](NAMING.md)).
- **Floats** follow the EE's and VU0's rules (rounding toward zero, no infinity or NaN,
  denormals as zero): see the top of include/vu0.h and `Fpu::Sqrt`. Where the game's behavior
  depends on them (saturating divisions, the square root of a negative), the "Computes:" lines
  say so. These rules come from public descriptions of the hardware and are not proved by the
  source, which reproduces retail's instructions, not its arithmetic: test them before relying on
  them.
- **`s64` and `u64`** are 64-bit machine-mode integers (include/common.h), so they stay 64 bits
  where `long` is 32.

## Sound

The game's sound runs on the IOP, in Sony's sound driver, which is not part of the executable and
is not decompiled. The game's side: it loads a bank by its start sector, starts a sound by bank
handle and record number with a volume and pitch word, and adjusts and stops the voice the driver
returns ([DISC.md](DISC.md), "Sound banks", lists the calls and the banks' layout). A port answers
those calls with its own sound engine, which reads the banks and decodes their SPU ADPCM samples
itself, and it must answer every call the game waits on: src/game/iop_commands.cpp loops until a
call is no longer pending or its reply word is no longer -1, and hangs on a call no one answers.

## A modern compiler

`tools/modern_check.py` compiles every unit with a current Clang (syntax only, the PS2's 32-bit
target), and `make check` fails if code a modern compiler rejects comes back
(`config/modern_baseline.tsv`, zero port errors). What it reports separately, and what a port must
change:

- **g++ 2.95's named return values**, `T F(args) return r { ... }`: nine matrix functions
  (`Vu0::Transpose` in include/vu0.h, `MultiplyMatrices` and `MultiplyByTransposedMatrix3x3` in
  src/game/matrix.cpp, and small inline helpers in two_bone_chain.cpp, player_aim.cpp,
  collider.cpp and hover_blaster.cpp) need them to keep retail's code. A port declares `r`
  at the top of the body and returns it.
- **g++'s minimum and maximum operators**, `a <? b` and `a >? b`: the code calls `MinF`, `MaxF`,
  `Lesser`, `Greater` and `MaxInt` (include/scalar_math.h), which a port defines as
  `a < b ? a : b` and the like; three uses remain in explosive.cpp and portrait_arc.cpp.
- **Functions defined `inline` in one file and called from others**: the text layout's five
  setters (`TextBoxLayout::Pos` to `SetVerticalAlign`, written out by src/game/binocucom.cpp under
  `#pragma implementation`) and PAL's SetTextLayoutVerticalPlacement
  (src/game/binocucom.cpp, under `VERSION_EU`). g++ 2.95 writes them out after the file's static
  initializer, where retail has them, and the other files call that copy. Standard C++ requires an
  inline function's definition in every file that uses it, so a modern compiler may inline every
  call in the defining file, emit no copy, and leave the other files' calls unresolved. A port
  drops their `inline`.
- **The old compiler's internals**: its variable-argument builtins (`__builtin_next_arg`,
  `__builtin_args_info`) behind include/varargs.h's `VA_START`, which the formatted-output and
  script-argument code use, the C++ runtime's exception records
  (src/sdk/exception.cpp, throw.c) and its three-argument `__builtin_eh_return`. A port uses its
  own compiler's `<stdarg.h>` and C++ runtime.
- **The PS2-only helpers** (include/vu0.h, system.h, fpu.h, mul_wide.h), which a port replaces
  anyway (above).
