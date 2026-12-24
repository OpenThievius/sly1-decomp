<!-- One of the toolchain notes; README.md is their index. -->
# Stack slots

### An inline function's frame is one temporary of its saved size (func_00125138)

How the frame's locals get their offsets (function.c, stmt.c, integrate.c of GCC 2.95.3):

- **Locals are temporaries.** expand_decl gives a BLKmode or address-taken local
  `assign_temp (type, 1, 1, 1)`: a temp slot kept until its block ends, then free for
  reuse. assign_stack_temp_for_type reuses a free slot only of the same machine mode, with
  room enough; a bigger BLKmode slot is split. Strict aliasing is off in SN's 2.95.3 (an
  inline's frame slot, alias set 0, is reused by the next call's), so the alias set never
  blocks reuse. The frame grows upward from 0 in allocation order (MIPS does not define
  FRAME_GROWS_DOWNWARD).
- **Vec4 is BLKmode, Vu0::Vec is TImode.** Vec4's `aligned(16)` comes after layout chose
  BLKmode for four floats at 4-byte alignment; Vu0::Vec has a u128 member. A Vec4 declared
  after a block can therefore take part of an earlier BLKmode slot (an inline's frame); a
  Vu0::Vec whose address is taken never can, and gets a new 16-byte slot at the frame's end.
- **An inline call's frame is one BLKmode temporary of DECL_FRAME_SIZE.** rest_of_compilation
  saves an inline function's RTL straight after RTL generation, with its frame size then
  (save_for_inline_nocopy, DECL_FRAME_SIZE). At each call copy_rtx_and_substitute gives the
  first reference to virtual_stack_vars `assign_stack_temp (BLKmode, size, 1)`: all of the
  inline's locals move together, at their own offsets, and every call in a later block reuses
  the slot. So the frame shows the inline's own locals, used or not: an unused local
  declared in the inline still takes its bytes in every call's copy of the frame.
- **No unused 16-byte slot from the caller.** An unused BLKmode local in a block after the
  inline's block splits the free slot (no new bytes); one at the function's top is allocated
  first, at 0, and moves everything up; a scalar that purge_addressof puts on the stack comes
  last but has accesses.

func_00125138 (ComputePlacedObjectWorldFrame): retail's locals are 112 bytes, the product's
x, y, z at 0, 0x10, 0x20 and its matrix at 0x30..0x60, then 16 bytes nothing touches; the
direction (a Vec4 at 0) and Scalar's slot (0x10) of the later block reuse the product's slot.
The other rotation products' frames are 96 bytes. A Vec4 declared after the matrix in this
product's inline (its fourth row, never set) gives a 112-byte saved frame and the function
matches. The 0x60 slot is the inline's own, not the caller's.

The same function's parent pointer: one variable assigned in both arms of the first if/else
and in the else arm is one pseudo across all three lives, which global-alloc gives a0 (r206,
the else arm's row pointer, took v1 in local-alloc first). Retail's v1 in the first arm and
a0 in the else arm are two variables: the else arm declares its own `parent`.

### Two free slots are no room for a helper of three vectors (func_0019ED58)

HandleEffectContact's search for the touching vertex has three Vec4 locals at 0, 0x10 and 0x20. As a helper that returns
the vertex, its code is retail's but the frame is 16 bytes bigger and the slots move: the helper's frame is one block of 48
bytes, the free slots before it (the liquid helper's 32 bytes) are too small for it, and it goes to 0x20. Declared in the
caller the three are allocated one by one, the first two in the free slots. The reverse holds too: locals that fill a
gap smaller than their sum were declared in the function itself.

### A by-value inline passed to a call: the call's return slot comes first (func_001DEBE8)

From calls.c and integrate.c of GCC 2.95.3 and the frames of func_001DEBE8 (2026-11-10):

- **expand_call allocates the return temporary before it expands the arguments.** For
  `rot = ComputeRotationInFrame(a, MulRotationByRow(m, a))`, the out-of-line call's
  hidden return slot (a 48-byte BLKmode temporary) is taken first; the inline argument's
  frame (its local `t` and its named return value `out`, one BLKmode temporary of its saved
  size) is taken while the argument is expanded, after it. Retail's frame shows exactly that:
  the result at 0xE0, the inline's rows at 0x110 and 0x140, the call passed 0x110.
- **Declared locals come in the other order.** `Mat3 p, q; RotateRowsBy(&q, ...); p = q;
  Mat3 r = Multiply(..., p);` puts p and q (declared at the top) before the call's slot, so
  the result lands after them (0x140) and the out-parameter product at 0xE0: same size, wrong
  offsets. Spot it: a call's return slot below an argument's rows means the argument was an
  expression (an inline returning by value), not a local.
- The call's slot is freed at the end of the statement, so a later Vec4 (the velocity at
  0xE0) and its Scalar slots (0xF0) reuse it.

### A block that fills freed slots piece by piece is no helper (func_001C57C8)

CollectCharacterContacts has a search loop whose block takes 0 and 16, then a loop whose block has three
Vec4 at 0, 16 and 32 and a Scalar's slot at 48. Declared in the function, each takes the best free slot in
turn, so the first two reuse the search's. As an inline helper the block is one 64-byte temporary, which
the 32 free bytes cannot hold: it goes to 32, and the frame grows by 32 bytes with nothing else changed
(18 forms). So a block whose slots begin inside those of an earlier, smaller block was written in the
function itself, or its first locals were.

The search cannot be a helper either, for another reason: both loops walk the same variable `row`. As one
variable it conflicts in the search with the value that has s2, and is s3 in both loops as in retail. With a
`row` of its own the second loop has no such conflict: that one takes s2, and the hoisted constant 1 gets s3.

### A helper's vector gives its slot to the next local (AimVehicleAlongPath)

The heading from one point to another is GetHeadingBetween (heading_direction.h) at most places, whose Vec4 is freed
at the end of the statement. AimVehicleAlongPath declares a Vec4 in a block after it: with the helper that local
takes the freed slot, and the frame is 128 bytes where retail has 144. So the difference was a local of
the function there, and so it is wherever retail's frame has a slot of its own for it before a later local.

### A local's dead first value can be an inline's frame in the same slot (func_001DEBE8)

Found 2026-12-24. ControlHoverBlaster stores the product of the tilt and the turn three times: into
headingMatrix (rows 1, 2, 0), into the 48 bytes at 0x80 and, behind the transposed rotation that
follows, into the 48 bytes at 0xB0. Both frame copies are written again before anything reads
them, the second as the rider's rotation. The source said so: `Mat3 lean = self->headingMatrix; ...
Mat3 riderRot = lean;` with a note that neither value is used.

- **Neither is a statement.** A block of its own, `{ Mat3 heading; MulRotationThenSet(&heading, tilt, turn);
  self->headingMatrix = heading; }`, makes the first copy (and the order of the rows in self: a struct
  copy whose first row CSE forwards); `Mat3 lean`, declared after the block, takes its slot. The second is
  MulRotationThenSet's own frame, the three
  `(s128)` temporaries of its rows. That frame is freed at the end of the statement ("An inline
  function's frame is one temporary of its saved size"), and `Mat3 riderRot`, declared later, takes it.
- **The dead stores sink.** Nothing reads them, so sched1 issues them last, among the next
  statement's instructions, where they look like a copy made by that statement. How far they sink depends
  on what that statement's loads wait for: with RotateTransposed they stay with the first copy (5
  instructions off), with RotateTransposedVecRows, whose rows are structure members, the code
  is retail's.
- **Spot it:** a local set to a value that is never read and set again later, of the size of a product's rows (48
  bytes) or of a Scalar's slot (16), stored after a call of an inline whose temporaries have that size.
  Delete the dead value, declare the local at its first real use, and try the inline's variants
  (mul_rotation.h) with both readings of the rows. A dead *computation* (an asm whose result goes
  nowhere else) is not of this kind: explosive_shot.cpp's facing and player_swing.cpp's place are real.

### A local's size is the frame (func_00203FD0)

Sony's 2.9-ee-991111, like SN's 2.95.3, adds nothing to the locals' area: mips.c's
compute_frame_size takes get_frame_size(), the sum of the locals' slots, and rounds it to 16.
The three other callers of StartIopDma have exactly their records' bytes below their saves
(0x10 for one record in func_0018E7C0 and func_001F9AD8, 0x20 for command_channel's
`recs[2]`). SendPadDma (src/sdk/pad.c) has 0x100, with its one record at 0: its local was
256 bytes. Ruled out, with dumps of the frame (2026-11-09):

- **A variable's alignment does nothing.** expand_decl allocates a BLKmode local from its
  size and then resets DECL_ALIGN to BIGGEST_ALIGNMENT, so `IopDmaTransfer t
  __attribute__((aligned(64)))` keeps a 0x60 frame.
- **A type's alignment changes its size.** `aligned(64)` on the record's typedef makes it 64
  bytes (a 0x90 frame); `aligned(256)` gives retail's 0x150 frame and the function matches,
  but nothing in retail asks for a 256-byte-aligned DMA record (the library's own DMA words
  and request buffer are 64-aligned in .bss).
- **No temporary or inline frame.** The function has no struct value, call returning a
  struct or inline call that could leave a 0xF0-byte temporary.

What matches, and is landed: a table of sixteen records (`IopDmaTransfer transfers[16]`),
of which the first is filled and `StartIopDma(transfers, 1)` sends one, as a sender written
for a record table of fixed capacity would. The failure message is a string literal in both
places (one .rodata copy, at D_0024F738, where the near miss's named global was).

The maintainer allowed this form (2026-11-09), and its limit matters: matching/AGENTS.md forbids a local
that exists only to size the frame. A local whose size a retail frame proves is accepted only as
an array of the real record type, passed through the callee's real interface (a pointer and a
count), with the other callers' frames showing nothing else is padded. A byte array, a scratch
array of an unrelated type, an invented wrapper type or an alignment attribute is still not
allowed.

### Best fit places a later block's locals: a 16-byte frame difference far above (func_00125C90)

assign_stack_temp_for_type takes the smallest free slot of the mode that is big enough, splits
off the rest of a BLKmode slot, and otherwise makes a new slot at the frame's end; freed
neighbors are combined at each block's end (combine_temp_slots, always at -O2). So the
offsets of a block's locals depend on how far earlier, finished blocks pushed the frame's end,
not only on their own sizes and order: with earlier blocks reaching 0x120, a block declaring
an 80-byte FadedTransform, a 64-byte Mat4A and an 80-byte one gets 0x50, 0xA0 and a new
0x120 (0xE0..0x120 is too small), where retail had 0x50, 0xA0, 0xE0. Retail's frame reached
0x130: the earlier block's rotation product is the 112-byte inline frame of the entry above
(SetWorldRotationToProduct's unset fourth row, in the same file). Read a shifted block's offsets
as "which earlier allocation was bigger", and simulate the free list before adding locals.

### A by-value result's slot is a movable; an address passed once is not (func_00125C90)

loop.c (scan_loop) deletes a movable set once and used once in a loop with a call: it
substitutes the source into the use (reg_single_usage), so a local's `&world` passed to one
call stays `addiu a0,sp,N` in the loop. A call returning a struct by value into a temporary
(`*(Mat4A*)&ct = MultiplyMatrices(a, b)`, matrix.cpp's by-value product) uses the temporary's
address twice, as the hidden first argument and for the copy, so loop.c moves it to the
preheader and it takes a saved register (retail's s7). Retail's child loop nests the products,
`MultiplyMatrices(MultiplyMatrices(*xf, inv), local)`, with const Mat4A& parameters; the
two arms' calls share one jal only when their temporaries share an offset (cross-jumping
needs the copies into ct that follow them to be identical).

Still open there: retail moves d, a spilled u128 that PlaneSigns read through a reload into
vf6, to the first call with `qmfc2 a1,$vf6`; ours reloads it (`lq a1`). The argument move
`(set a1 d)` takes movti's memory alternative, whose source class is NO_REGS, so find_reloads
makes no optional reload and inheritance never sees vf6: retail must have had a second pseudo
in vf6 for the asm and the first call. d as Vu0::Vec, as a Vec4, through Vu0::Q, and an inline
helper taking d for PlaneSigns and the call do not give it.

Read further from reload1.c, reload.c and the `-dF -dG -dt -dl -dg` dumps (2026-11-10, w15):

- **movti's alternatives.** The 2.95.3 cc1plus's constraint strings for movti_internal are
  `=d,j,j,d,d,d,R,m,j,j,R,m,d,d,d,d,d` and `d,j,d,j,R,m,d,d,R,m,j,j,J,K,L,M,i`: a GPR from a
  spilled pseudo wins on alternative 5 (`d` from `m`, no reload), so nothing inherits vf6. A
  copy into a GPR from a VU0 reload register (func_001841D0's `qmfc2 a0,$vf2; sq a0`) happens
  only where the move needs the value in a register (memory to memory): reload_override_in.
- **reload_cse does not do it either.** reload_cse_simplify_set swaps a load for a register
  that holds the same value only when REGISTER_MOVE_COST from that register's class is 2; ours
  keeps `lq a1` with vf6 known equal to the slot, so VU0 to GPR costs more.
  reload_cse_simplify_operands sorts the alternatives by the fewest substitutions (2.95's
  comparison), so it never substitutes in a move.
- **A frame variable instead of the spill slot.** d forced into the frame at purge_addressof
  time lands at 0x1C0, after fade (0x1B0), retail's offsets; but cse2 then forwards the
  stored value to the asm and the call (vsub straight into vf6, `qmfc2 a1,$vf6`, no reload),
  where retail reloads the slot. cse1 does not forward through `(mem (addressof))`; cse2 does
  once the variable is in the frame or a register again. A Vec4 d (expand-time slot 0x60)
  is forwarded by cse1; a Vu0::Vec d keeps its movti copies through gcse and cse2 folds them;
  a `const u128&` to d, local or an inline helper's parameter, is purged to the same pseudo.
- **What retail implies.** A pseudo in vf6 that the asm reads and the first call's move copies
  (`qmfc2` is then the move itself), set from the slot where reload would put the asm's input
  reload, or a frame store cse2 could not see when it reached the asm. Neither comes from a
  plain form tried so far.

Read again with matching/tools/globalalloc.py (2026-11-10, w19):

- **Not caller-saves.** d (r136) has 4 refs, 37 insns of life and crosses 2 calls, VU_REGS;
  global-alloc leaves it to the stack because caller-saves pays only when 4 * calls < refs.
  `--set 136:refs=9` puts it in vf6 by caller-saves, retail's register, and that is how
  func_00126270 (the same cull in a loop, where refs count four times) gets its `qmfc2
  a1,$vf6`: `vsub vf6` directly, then `sqc2 vf6`/`lqc2 vf6` around each call. Retail's
  func_00125C90 writes the difference to vf3, stores it at 0x1C0 and loads it into vf6, so its
  d is not a caller-saved register: the vf6 is a register read from the slot.
- **What fits every line.** d a memory variable at a purge_addressof-time slot (0x1C0, after
  fade's 0x1B0), the difference stored from vf3, one load of it (vf6, local, VU_REGS: the asm's
  `"j"`) shared by the asm and the first call's argument, and the second call's argument the
  memory itself (`lq a1`, after the first call invalidated memory). That needs cse1 and cse2
  both to leave the load alone; a scan of the whole executable for an `lqc2 vfN, X(sp)`
  followed by `qmfc2 aN, vfN` finds four functions: func_00126270 and func_0018F9D8 are
  caller-saved loops (their difference is written straight into the saved register),
  func_001841D0 a memory-to-memory copy (reload_override_in), so there is no other example of
  this one's form to learn it from.

Read again from stmt.c, function.c and cse.c (2026-11-12, w37):

- **An asm never writes a frame variable directly.** expand_asm_operands gives a register-only
  output (`"=j"`) whose lvalue is a MEM a fresh pseudo and copies it to the lvalue afterwards;
  fixup_var_refs_1 does the same to `(set var (asm_operands))` when purge_addressof moves var
  to the frame. Either way a register holds the stored value and cse2 forwards it to the next
  read (measured with the asm statement naming d itself as its output). So retail's
  `vsub vf3; sqc2 vf3,448(sp)` is an output reload and d a spilled pseudo, as in the near miss.
- **The vf6 value is then a second pseudo**, a copy of d read by the asm and the first call.
  make_regs_eqv keeps the register whose last use is later as the class's canonical one, and
  that is d (the second call), so cse1 and cse2 fold any plain copy; a copy survives them only
  if it is modified before its uses or its uses are behind a join. Neither was found in a form
  that keeps the frame (an input tied to an output forces a slot through its reference).

Read again with the brace initializer's CLOBBER (2026-11-12, w40-fa):

- **A CLOBBER between the store and the cull keeps the load.** cse's invalidate treats a
  `(clobber (mem:BLK frame))` as a store of unknown size, so it drops every frame MEM's
  equivalence. With d a Vec4 in the frame and the radius a union holding a Vec4, built in
  place after d is stored (`RadiusU r = { rq };`), cse1 does not forward the difference: the
  asm reads one load (vf6), the first call's argument is that register (`qmfc2 a1,$vf6`) and
  the second call's the memory (`lq a1`), which are retail's three lines. The same source
  without the union forwards (`vsub` into vf6). This is the first plain form that gives the
  shared load.
- **What it does not give.** A Vec4 d is allocated when declared (0x50; retail 0x1C0, after
  fade) and the stored difference is a local pseudo that takes vf1 from the dying input, where
  retail's vf3 is an output reload's register. A u128 d is a pseudo, which a CLOBBER does not
  touch. A u128 d forced to the frame at purge time (a probe reading one of its words) lands
  at 0x1C0 with the vsub in vf3, but the two reads are then separate loads: cse1 does not
  record `(mem (addressof))` and cse2 did not merge them. So retail's d is memory to cse1,
  is allocated after fade, and its stored value has no register of its own; no form found
  with all three.

### A pointer field's type picks its store's partner (func_002042C8)

Read from haifa-sched.c (priority, rank_for_schedule) and the `-dS -dl -dg -fsched-verbose-6`
dumps of OpenPadPort (src/sdk/pad.c, 2.9-ee-991111, 2026-11-09):

- **A store's priority is its type's next store.** In a run of stores into one struct through
  separate address computations, a store's only dependents in sched1 are the later stores of
  its own alias class (an output dependence, cost 1): different symbols (the slots, the DMA
  words, the request buffer) never conflict there, and other types never do at -O2. So a
  pointer field's store has priority 2 when no later store has its type and 1 + the next one's
  otherwise, and that priority reaches back to the load of its value (the reply's word) and the
  address it is stored through, which decides sched1's order and so local-alloc's registers.
- **sched2 sees the same chains, with longer ones after reload.** After reload the bases are
  hard registers and every int store and load of the block conflicts, so the int stores form
  one chain to the return value's load (priority 4 for the last one), while a pointer store
  still only chains to the next store of its type. The slot's last stores (the DMA id `= 0`
  and the IOP address from the reply) tie at sched2 when the address is a `u8*` like the
  buffer's (1 + the buffer store's 3); its store then goes first on insn order, two instructions off
  retail. With an `s32`, every int store and the reply's load chain together and the load is
  issued two cycles early (nine instructions differ); with `void*` the address's store is a leaf, its load
  and address lose priority in sched1 and the registers change (20 bytes differ in the best order).
- **Retail's: the type of the DMA words' pointer.** With the address field and the reply's
  word typed `u32*`, the pointer type of the DMA words that the slot also holds, the address's
  store chains to the DMA pointer's store (a leaf: priority 3, so sched1's order and registers
  are the `u8*` ones) and in sched2 it ranks below the DMA id's (4): retail's code. It is the
  natural type too: SendPadDma adds the frame's offset to that address and sends the slot's DMA
  words there. Writing the stores in any of the 5,040 orders (matching/tools/permute.py) never reached it
  with the other types: the order was right, the types were not.

### A stack record filled by an inline: only the constant-zero store loses the pointer (func_001A7800)

Read from integrate.c (expand_inline_function, try_constants) and cse.c (find_best_addr), with
the `-dr -ds` dumps of UpdateChestHuntKeyHolder (src/game/chest_hunt.cpp, 2026-11-09):

- **Retail's mark.** A local profile filled with three constants and passed by address: retail
  stores the first two fields frame-relative (`swc1 $f1,16(sp)`, `sw zero,20(sp)`) and the third
  through the register that also holds the call's argument (`addiu a1,sp,16`, `move a0,a1`,
  `swc1 $f0,8(a1)`). Written `ramp.f = k;` all three are frame-relative and the argument is made
  at the call (54 bytes differ); written through `RampProfile* p = &ramp;` the second store also
  goes through the pointer, which keeps it live past the `a1 = 0` argument move and moves it to
  `$v0` (17 lines differ).
- **CSE alone never mixes them.** find_best_addr returns at once for a frame-relative address,
  so a store written on the frame keeps it. A bare pointer address `(mem p)` is replaced by its
  class's `(plus fp 16)` (equal address cost, and the tie goes to the higher rtx cost), but
  `(plus p 4)` and `(plus fp 20)` cost the same both ways, so `p->endSpeed` keeps the pointer.
- **The inliner does.** A pointer parameter whose argument is a frame address
  (FIXED_BASE_PLUS_P) gets a pseudo with that address as its constant equivalent, and so do the
  constant float arguments. try_constants then substitutes every equivalent into each copied
  insn as one change group: all or nothing. The store of `3000.0f` and of `0.2f` cannot take an
  immediate (no SFmode store of a non-zero constant), so the whole group fails and the address
  keeps the pointer pseudo too; the store of `0.0f` is a valid `sw zero` with the address
  `(plus fp 20)`, so both substitutions stay. CSE then turns the first store's bare `(mem p)`
  into `16(sp)`, which gives retail's three addresses exactly.
- **The form.** A setter on the record, `void RampProfile::Set(f32 max, f32 end, f32 time)`
  (include/ramp_profile.h), called as `ramp.Set(3000.0f, 0.0f, 0.2f);`: the original filling
  its profile with one call. A free inline taking the record by pointer or by reference matches
  too. Spot it: in a record filled with constants, a zero store frame-relative among stores
  through the record's address register means an inline call's arguments.

### A context struct filled by its constructor (func_001CF158)

ChoosePlayerLeapTarget fills six small structs on the stack and passes each to a search
(2026-12-24, `passes.py` dumps). A constructor with an initializer list, called where the struct
is declared, has the code of the assignments written out, under these rules:

- **Read the members of an argument inside.** `GrabLeapScoreContext(Player* p, AimSpot* hook) :
  player(p), frame(hook->parent), point(hook->pos) {}` is retail's. With `spot->parent` as an
  argument by value, its load comes before the store of the first member (13 words). A
  `T* const&` parameter is exact too, being read at its use.
- **The same for a vector.** `velocity(player->velocity)` from the player is retail's, and
  `const Vec4&` fits a local (its address is a frame address, which the inliner writes in place).
- **The place of the declaration is the slot.** The struct has to be declared, and so built, in its
  place among the block's vectors.
- **Not a brace initializer.** `LandingScoreContext search = { self, rail, launchVel };` clears
  a temporary with memset, fills it and copies it, since the values are not constants.
- **Not a constructor that also samples a curve into the struct** (4 lines). The inliner writes
  the vector's address into the call's argument, where retail's has a register of its own (gotos.md,
  "Helpers that keep a register").

### One layout helper for three layouts, and what each difference was (func_001366A0)

DrawBinocucomScreen (src/game/binocucom.cpp, matched 2026-11-10) was a near miss 72 bytes too long,
with its registers off in every block. Each difference had its own cause, found from the bytes
and the `-dr -ds -dG -dl -dg` dumps:

- **The size: an inline layout helper.** Retail rebuilds the layout's address (`addiu a0,sp,N`)
  before each of the five setter calls and passes the color buffer from a fresh `addiu a1`.
  Written out at each layout, our `&box` stayed in a saved register (18 insns more over three
  layouts). One inline helper, `SetPlacedLayout(l, x, y, w, h, color)` (Pos, Size, the color
  through a four-word buffer, the two words cleared; as PAL func_001316E8's),
  substitutes the unchanged pointer parameter at each use ("Integration: an inline function's
  parameters and results"). The glyph's layout, whose two words are then set to 1 through the
  pointer retail keeps in v0 (`addiu v0,sp,80; sw v1,24(v0)`), takes the helper's result:
  `TextBoxLayout* l = SetPlacedLayout(&at, ...)`.
- **A constant color defeats the substitution.** The glyph's call passed `0xFF808080` as a
  literal; the color store `col.w[0] = color` cannot take that immediate, so try_constants's
  group fails for the insn and the inline frame's base pseudo stays its address; CSE then makes
  that pseudo the buffer's canonical register and it lives in s1 across the calls (retail's s1
  is the font). A variable (`s32 glyphColor = 0xFF808080;`, as the box's `gray`) keeps every
  substitution: the same mechanism as func_001A7800's record, from the other side.
- **The %hi of a pointer passed to an inline is live across the block before it.** The style's
  box (`drawBox` through the style's first word) written in place left the `lwl/lwr` copies of
  the colors (movstrsi with four scratches) choosing their scratches from {v0 .. a2}: retail
  uses a3 for several copies and a1/a0 for the style's, so a3 is one of retail's spill registers.
  The file's DrawFrameStyleBox (the inline other files use, `Draw(Font** h, out, tbl)`), called
  as `DrawFrameStyleBox(self->frame, &box, &g_gsPacketWriter)`, gives retail's `lui v0` before
  the frame word's reload and `addiu a3,v0,%lo` at the call, and with it every scratch register
  of the copies (reload's round robin, "The reload register's round robin"); 40 lines at once.
- **A two-character string from an aggregate initializer.** `char glyph[2] = { c, 0 };` builds a
  temporary and block-copies it (`sb; sb; lb; lb; sb; sb`), retail's code. A struct returned by
  an inline function (`PanelGlyph::Of(c)`) is BLKmode returned in registers by this compiler and
  packs the bytes through `and/or/dsll`; a constructor builds in place with no copy.
- **A search loop with `break`.** `for (row = 0; row < n; row++) if (shown < breaks[row]) break;`
  gives retail's copy of the count after the entry test (`move a0,v1`); the same test written as
  one `while (row < n && !(shown < breaks[row]))` keeps one register ("A search loop that leaves
  by `goto`").
- **The order of two divisions.** `start` declared before `end` loads `breaks[row]` first and
  computes `end - start` before `elapsed - start`, retail's order; the reverse order swaps both.
- **A flag set in both arms.** `s32 cursor; if (shown < total) cursor = 1; else cursor = .. & 1;`
  gives retail's v0 for both sets; `cursor = 1;` then a reassignment in an `if` gives v1.
- **A named zero for `>?`.** `f32 noScroll = 0.0f; noScroll >? (y - height)` loads the zero into
  the result's register (`mtc1 zero,$f13; max.s $f13,$f13,$f0`, retail); with the literal, the
  difference takes the result's register.
- **Constants the near miss had wrong.** The glyph's x in state 4 is 532.0 (`lui at,0x4405`), not
  533, and the cursor's string (D_00249D58) is `"&.~ffffff|"` with six f's: read both from the
  bytes (the `.word`s of a string are little-endian). The glyph's byte is a `char` (`lb` for the
  test), BinocucomScreen::buttonGlyph in include/binocucom.h.

### Reading a frame's slots back to the declarations (func_0019B378)

UpdateRat's near miss had a frame 0x10 too large, its locals in other slots, and
nine versions of the scopes had not moved them. assign_stack_temp_for_type (function.c) explains
retail's layout once its rules are applied:

- **Free slots are reused newest first, and adjacent free ones combine.** The search walks
  temp_slots from the head (the newest slot) and stops at the first free slot of the same mode,
  size and alignment; free_temp_slots and pop_temp_slots call combine_temp_slots, which merges
  adjacent free BLKmode slots, and a larger slot is split from its bottom. So a 16-byte local
  placed when 0x20 to 0x50 is free lands at 0x20, and one placed while 0x20 is still in use
  lands in the newest free slot, not the lowest.
- **A slot created last was created last.** On the R5900 the frame does not grow downward, so
  offsets follow creation order. Retail's side index at 0x40, above the weights' slot at 0x30
  that is used after it, cannot be a local placed at its declaration. It is an `s32` whose
  address is passed (FindColliderFloorContact's third argument, `s32* out`: func_001BB290
  stores the contact's side there), and purge_addressof gives it its slot after every
  temporary. The near miss's `u8 floor[0x10]` record took 0x30 at its declaration instead.
  Check a callee's real out-parameter type before giving a local a size.
- **A slot reused after a block means the block ended.** Retail's list frame of state 4 at
  0x20, the push vector's slot, shows the push vector is not live there: it is declared in each
  case's `if`, not in the switch's enclosing block.
- **The tail written twice.** Each case's push written in full (state 1 with `f614 * 0.7f`,
  state 2 with `f618 * 0.5f`) instead of a `goto` into state 2's code: jump2's cross-jumping
  merges the two tails after reload from the first insn after the lift constant, which leaves
  the `lui` of g_unitZVector in each case's own block. Retail's branch into the middle of the
  other case's block (`b .L0019B76C`, past its speed and lift) is that merge.
- **What was left.** A clamp of a cosine to 0..1 with both bounds named (`f32 lo = 0.0f;
  f32 hi = 1.0f;`): retail loads 1.0 before the first test and branches on both. And the
  position named before the weighted sum that reads it (`u128 pos = Q(act->worldPos);`), so its
  `lqc2` comes before the Scalar's slot store (the two-pass argument rule, func_00191570). A
  method called through descriptor() rather than a cast table, and an `if (any != 0)` written in
  retail's block order, finished it.

### A block's local slot taken by a Scalar's copy; a frame address named before a call (func_00158480)

func_00158480 (BuildVelocityStepMatrix) went from 86.6% to a match with three changes, each read from
retail's frame offsets and registers:

- **The weight's slot is the axis's.** Retail passes ScaleMatrix's scale as `mfc1 v0; por a2,
  zero, v0` with `sq v0, 128(sp)` in the call's delay slot, and 128 is the axis that
  TransformDirectionBetweenFrames fills in the `if`. Vu0::ScalarInGpr gives the mfc1 and the
  cast's copy (its `(s128)` temporary); declared at the function's top, the axis keeps its slot
  and the copy takes a new one (a 448-byte frame). Declared inside the `if`, its assign_temp slot
  is freed at the block's end and the copy reuses it (same mode, same size): retail's 432 bytes.
  A conversion written in C (`(u128)*(s32*)&f` into the axis) extends the int and costs three
  moves.
- **Locals declared where they are first needed.** With the axis in the `if`, the frame is in
  allocation order (it grows upward): the two matrices at the top, the axis, then the three
  declared after the `if`. Retail's 144, 208, 272 for the copy, the scaled matrix and the
  product mean they are declared in that order after the block (C++ declarations mid-block).
- **`&b` at each use, no pointer variable.** A `Mat4A* p = &b;` at the top makes CSE use p in the
  branch (`move a1, s2`); writing `&turn` at each use gives retail's fresh `addiu v0, sp, 64` in
  the branch and its copy to s2 in the call's delay slot.
- **A frame address in a saved register before a call.** Retail sets `addiu s1, sp, 208` (the
  scaled matrix) before MultiplyMatrices and passes s1 to ScaleMatrix after it. Written as
  `ScaleMatrix(&scaled, ...)`, the address is computed straight into a0 after the call: sched1
  does not move a pseudo's set above a call unless the pseudo already crosses one. Retail's
  register means the source named the address before the call: `Mat4A* result = &scaled;`
  above the MultiplyMatrices line, then `ScaleMatrix(result, ...)`. Placed after the call, the
  same pointer is propagated away (one use) and changes nothing.
- **What the pointer stood for (2026-12-23): ScaleMatrix returns its matrix by value**, as MultiplyMatrices does. A
  call's return slot is taken before its arguments are expanded, so `term = ScaleMatrix(MultiplyMatrices(turn, change),
  scale);` gives the slots, the early address and the copy with no pointer and no named temporary.

### Ramp copies live through a tail: a goto over function-scope locals (func_001C54D0, near miss)

func_001C54D0 (a character's contact push) had a frame 16 bytes short of retail's 208,
every frame offset after the ground push wrong, and 8 bytes too many. Read from function.c
(assign_stack_temp_for_type, combine_temp_slots, free_temp_slots), stmt.c (expand_decl) and
integrate.c (the inline frame's `assign_stack_temp (BLKmode, size, 1)`), with the -dr dumps
(2026-11-10, w13):

- **Retail's offsets, as allocations.** The ground push stores its difference at 0 and its
  Scalar weight at 32 (16 untouched bytes between); the push block stores two differences at 0
  and 16 and the ramp profiles at 32 and 48; the tail stores both weights at 64; the two
  out-parameters are at 80 and 84 (purge_addressof, after every expand-time slot). Every one of
  these is BLKmode (Vec4 and an inline's frame are BLKmode, the profile union too), so a
  later BLKmode request of 16 bytes takes any free slot: the tail's weight at 64 means 0..64 is
  still in use at the tail, and the profile at 32 reusing the ground push's freed weight slot
  means it was allocated after that block ended.
- **So the profiles are function-scope and declared after the ground push.** Declared in the
  else arm of `if (zero) push = 0; else { ... }` they are freed (and combined) at the arm's end
  and the tail's weight takes 0 (ours: 192 bytes). A function-scope declaration after the inner
  `if`, with the zero-push path jumping over it (`push = 0.0f; goto apply;`, legal since the
  locals have no initializers), gives retail's 208 bytes and every offset. The 16 untouched
  bytes of the ground push are the second difference vector, declared at the top with the
  first, which the ground push reuses for its own difference (C-style scratch locals).
- **An `if`/`else` has the same slots if the tail asks for another mode.** A free slot is reused
  only for its own machine mode, and only BLKmode slots are combined
  (assign_stack_temp_for_type, combine_temp_slots). An inline's frame is always BLKmode, so
  Vu0::Scalar's takes the freed profiles' slot. The same store and reload written in the function
  itself, `u128 backSlot = *(u128*)&(s128)back;`, is a TImode temporary: none is free, so it gets a
  new slot at 64, and the headingWeight's, in a statement of its own, uses it again. With both
  weights written so and the profiles in the `else` arm the function matches in us and eu
  (2026-12-22). The source keeps the `goto`, since the casts say nothing to a reader. A `const
  u128&`, a Vu0::Vec or an s128 local read through Vu0::Q gets its slot from purge_addressof
  instead, after the out-parameters.
- **No block, arm or helper keeps the slots.** expand_start_bindings (stmt.c) opens a level of temporaries
  (push_temp_slots) for every `{`, for the arms of an `if` with or without braces and for each inlined
  body, and expand_end_bindings frees that level. So with the profiles in an inline helper that returns 0
  early, its frame is free again at the tail too (measured: the weight at 0, a frame of 176 bytes). Slots that
  outlive the part some path skips are declared at the tail's own level, and what skips them is a jump.
- **Two copies of one address: an argument read first.** Retail's `addu a0,s3,s2; move a1,a0`
  (loads through a0, the store through a1) is the address expanded inside each memory reference
  (multiplication first) with the vector read into a named `u128 v = Q(c->end[e].point);` at the
  block's top; `ContactEnd* end = &c->end[e]` gives `addu a0,s2,s3` and one register. The read
  first also puts the load before the weight's computation, which gives the block's VU0
  registers.
- **A store of a vector's x from a GPR of reload's choosing.** The separation stored as bits:
  Vu0::StoreX (the compiler's qmfc2, a reload into a0 after the block's pseudos) where ToBits'
  own pseudo takes v0.
- **sched2's tie between profile loads and dot loads.** With the dots written before the
  profile copies (after them, the copies' BLKmode move kills CSE's knowledge of the
  differences and they are reloaded: 8 bytes), each dot's load ranks by its chain to the first
  call: an asm mtc1 (ToFpuFloat) costs 1, the compiler's (ToFloat's reload) 2, and the
  push's division waits for the call (anti dependence on $f0). Both conversions as
  ToFpuFloat give the dot loads priority 18 against the profile loads' 19, and the profile
  loads go first as retail's do; with either ToFloat one dot load ties at 19 and wins on its
  dependents count (six against five).
- **Still open: the tail's sched1 order.** Ours loads headingVelocity first (its Vec::Of argument is
  expanded before Rotate's rows, so its LUID is lower), then rows 2 and 1 (their address
  pseudo has no known base, so they conflict with the weight-slot stores and have four
  dependents against row 0's two), then row 0, and puts the headingWeight's qmtc2 early as
  filler. The lalloc2 emulator gives retail's VU0 registers for row 0 first, then row 2, then
  row 1 (v anywhere before row 1), with the -push weight's qmtc2 early and the headingWeight one after
  the dot. Row 0 has to beat v at the first cycle (rows 1 and 2 wait for the addiu of the
  matrix's address); Vec or u128 forms, RotateVecRows, RotateRowsKeepW over the rows, v named
  first, and LoadScalar or LoadScalar for the headingWeight do not give it.
- **The rows read before v: rows as Vec values through a pointer (2026-11-10, w15).** Rotate's
  `u128 v` is a register parameter, and integrate.c's process_reg_param copies any memory
  argument into a pseudo at the call, `const` or not, so headingVelocity's load always gets a lower LUID
  than the rows the asm reads (it was the LUID that let it beat row 0 in the first cycle; row 2
  wins the second on INSN_REG_WEIGHT, being the last use of the matrix's address). Written as
  `const Vu0::Vec* m = (const Vu0::Vec*)&self->headingMatrix;` and
  `RotateRowsKeepW(m[0], m[1], m[2], Vec::Of(self->headingVelocity))`, the rows are loaded first, keep
  retail's `addiu v0, s1, 0x660` (a reference local or `Vec::Of(m.r[k])` lets CSE fold every row
  into `s1` offsets), and as Vec values they no longer wait for the weight-slot stores (two
  dependents each, not four): sched1 takes row 0, row 2, row 1, v and local-alloc gives
  retail's vf5, vf3, vf4 and vf2 (97.6%).
- **Still open: the headingWeight's qmtc2 is ready at the block's start.** It is one insn (LoadX's
  memory operand, LoadScalar and LoadScalar alike, since combine folds the load back in),
  the block's last use of `self` (weight 0, as the -push weight's qmtc2, which kills the negated
  float), and has three dependents (its slot store, the sum, and an anti dependence on the
  end->velocity store, as parameters may alias) against the -push qmtc2's two, so it takes the free
  slot in the fourth cycle. The emulator wants it after the dot and before the end->velocity load.
  Passing worldRot.r[2] as a plain `*(const u128*)&` argument (evaluated after the weights' inline
  calls) lets the -push qmtc2 go first, but then `self` dies at worldRot's load, which wins the
  sixth cycle on weight; the headingWeight takes vf4 and its reload takes s1 (17 lines). Naming
  the weights as Vec locals changes the frame (224 bytes).

### Which induction variable loop.c keeps: combine_givs' totals (func_001575D8)

func_001575D8 adds particles to chunks of six parallel arrays (this frame's position, velocity
and record, and a copy of each for the frame before). Retail walks the record array in one
register (`s0`, the positions and velocities at -0x580 and -0x2C0 from it, and `s0` itself is
FillMemory's argument) and the copy in another (`s2`, from `addiu a2, s1, 0x840` before the
loop). Ours folded everything into one register based on the positions. The -dL dump's "Sorted
combine statistics" line says why:

- **combine_givs keeps the giv with the largest total.** Each giv's total is its own benefit
  (+1 for a zero addend, `no_const_addval`) plus, for every other giv it can absorb, that giv's
  benefit + 3. A DEST_ADDR giv (a memory reference) can be absorbed by any giv whose difference
  is a valid address; a DEST_REG giv (a pseudo) only by an identical one. Written as
  `chunk->pos[k]` everywhere, CSE makes one `k*16 + chunk` pseudo for the top of the body and,
  after the ifs' join, a second one for the copy; each absorbs the other (identical) and so
  totals 9 more than the record pointer `rec` (182 against 173): the position register wins and
  `rec` stays a register of its own (an extra spilled giv, 12 bytes).
- **One pointer per array.** `Quad16* p = &chunk->cur.pos[k]; Quad16* v = ...; Quad16* rec =
  ...;` at the top of the body, used for every access including the copy, leaves no CSE pseudo
  after the join; `rec` (benefit 10 against p's 7+1) then wins and absorbs every memory
  reference; p and v die.
- **A copy through a pointer of its own.** `ParticleBank* last = &chunk->prev;` before the inner
  loop makes `last + k*16` a giv whose addend is a register, not `chunk + constant`, so it
  cannot be combined with the record's: loop.c moves `chunk + 0x840` out and reduces a second
  register, retail's s2. Written as `chunk->prev.pos[k]`, get_inner_reference folds 0x840 into
  the constant offset and the copy joins the first register.
- **`while (a && b)`, not `if (a && b) do { } while (a && b)`.** The `while` is expanded with
  its test at the top and jump.c copies the whole exit test to the bottom (retail: both tests
  at the bottom, no jump into the loop); the do-while left a `b` into the second test (4 bytes).
- **The increments' order is the bivs' order.** `i++; k++;` (the counter of the inputs first)
  puts i's givs' initializations first in the preheader, so `i * 16` reuses the `lw v1` of the
  entry test as retail's does; `k++; i++;` reloads i.
- **`x & 0xFFFFFFFE` is `lui; ori`.** An unsigned constant above 0x7FFFFFFF is not a SMALL_INT
  here; `~1` gives `li -2`.
- **A 32-byte record taken by index.** `ParticleSecondEnd* x = &chunk->extra[k]; x->a = ..; x->b =
  ..;` gives retail's `addu a0, a0, v0` (base first); `chunk->extra[k].a = ..` repeated costs
  8 bytes, and the byte-offset form puts the index first.

### A running sum crossing calls is a spilled u128, loaded at each use (func_0017E088)

- **Retail's sign.** An edge-group case adds vectors in two call loops and normalizes the sum:
  `sq v0,272(sp)` (the zero vector copied through a GPR), `lqc2 vf2` then `lqc2 vf3` from
  272(sp) in the two loops, and in the normalization `lqc2 vf4,272(sp)` for the length and
  `lqc2 vf2,272(sp)` again in the divide's arm (bc1f's delay slot).
- **Why.** As a Vec4 local read and written through Q, the sum is memory that CSE reads once at
  the normalization (one register for both uses). As a `u128` variable it is a pseudo living
  across every call of both loops, which no VU register survives: global-alloc leaves it
  unallocated, reload gives it a slot after the locals and loads it at each use into the spill
  register of the moment, separately in the length's block and the divide's arm.
- **Rule.** A vector accumulated across calls whose loads land in changing registers, with a
  second load of the same slot inside NormalizeOr's divide, was a u128 variable, as the same
  function's other case keeps its own (`u128 acc`).

### A product written out in the caller: its matrix in the freed vector slots (func_0012CD78)

func_0012CD78 (the chain walk that samples positions, rotations, velocities and spins, in
animation.cpp) ends each step with the product of two rotations, as MulRotation does: each
row rotated, stored to a vector and then to a matrix. Retail's frame has the matrix at 0x130
and the three row vectors at 0x160, 0x170, 0x180, and the rotated vectors of the blocks before
it (0x130, 0x140, 0x150; the spin's at 0x130 again) in the matrix's bytes. With MulRotation
the frame is 0x30 bigger: the inline's frame is one 96-byte BLKmode temporary, and the freed
Vec4 slots of the earlier blocks combine to only 48 bytes, so it takes a new slot at 0x160
(no slot is extended, assign_stack_temp_for_type only reuses, splits or allocates). Retail's
offsets are the caller's own locals, each a temporary of its own in declaration order: the
matrix (48 bytes) fits the combined freed slots exactly, and the three vectors, declared after
it, are new slots above. Writing the product out in a block of the loop body
(`{ Mat3 r; Vec4 x, y, z; ... N = r; }`) matches. Spot it: an inline's locals split across
reused and new slots means they were not an inline's.

Two more differences of the same function, before the frame: the parameter `o` reused for
`o = chain[k]` in the second loop, and `k` reused as its counter (`for (k--; k >= 0; k--)`),
put both in saved registers from the first loop on (retail's s0 and s2, as func_00125750's
`self = chain[n]`); and `if (e) { a = e->mover; b = e->sub; } else { a = 0; b = 0; }` gives
retail's branch, where preset zeros give a delay-slot load in the other order. The prototype
is `(self, t, scale, o, top, n, pos, rot, vel, spin)`: the function itself matches with its
floats first, second or last, but SampleScriptAnimation's argument moves (func_00118988) match
only with the floats after self; the other three callers match with either.

### Two untouched 16-byte slots: which GCC objects can leave one (func_0017D5D8, near miss)

func_0017D5D8 (the player's steer and leap search) matches with two Vec4 locals nothing
touches, which the maintainer held. Read from function.c, stmt.c, cp/decl.c and cp/semantics.c
of GCC 2.95.3 (2026-11-10), with the frame dumped (`-dr`; virtual-stack-vars is sp+16 here):

- **Every statement's temporaries die with it.** g++ wraps each expression statement
  (cplus_expand_expr_stmt), each declaration's initializer (cp_finish_decl) and each return in
  expand_start_target_temps/expand_end_target_temps: two temp levels pushed and popped, and
  pop_temp_slots frees every slot of the level, kept or not. An inline's frame
  (`assign_stack_temp (BLKmode, size, 1)`, its by-value parameters and its locals), Scalar's
  copy and a call's return slot are therefore free again at the statement's end, and the next
  declaration of the same mode and size takes them: `u128 w = Scalar(...); Vec4 end;` puts end
  in w's slot (measured, a 0x160 frame). If and for conditions get their own binding level and
  are freed at its end. preserve_temp_slots (expand_assignment, calls.c) only moves a slot to the
  outer of the two statement levels.
- **What outlives a statement.** A declared local (expand_decl, keep 1 at its block's level),
  and a memory variable declared in a for-init, which cp_finish_decl preserves into the
  enclosing block (is_for_scope). A slot of another machine mode (a TImode temporary) is never
  taken by a BLKmode Vec4 either, but it is written where it is created.
- **So an untouched slot is a declared object.** Every slot that is created and then never
  stored to or read, while later locals are placed above it, is a local declared at that point
  that the surviving code never writes. In func_0017D5D8, retail's 0x50 is created after
  bestLand and stays allocated through both list walks (the second walk's position reuses the
  first walk's freed slots from 0x60): the walks' ListFrame, declared after the best values,
  which matching/AGENTS.md's list-walk rule allows (FreeEarliestStuckDart walks g_barrelList with one
  too). Retail's 0xA0 is created in the point-object walk after the relative velocity (0x90)
  and is still allocated when the segment end (0xB0) and the weight's Scalar frame (0xC0) are:
  only a local declared there gives that, and no walk frame belongs inside a loop's body. The
  near miss keeps the ListFrame and leaves that slot open (97.1%, the frame 0x170).

### A 4-byte slot nothing touches (func_00187F40)

Retail spills CollideColliderParts' sweep flag at 4(sp) and never touches 0(sp); without the
object below, ours spills it at 0(sp). Read from reload1.c, function.c and caller-save.c of
GCC 2.95.3 (w40-fc, 2026-11-12):

- reload gives the pseudos without a register their slots first, in register order (the
  alter_reg loop before the first pass over the insns), and the caller-save areas and
  secondary memory only later. The flag is the third parameter's pseudo, and the two before it
  have registers, so no spilled pseudo comes ahead of it: the slot at 0(sp) was allocated
  before reload, at RTL generation or by purge_addressof.
- A BLKmode object does not fit: a 4-byte `struct { u8 r, g, b, a; }` local takes a slot
  rounded to 16 bytes (the frame grows to 208). An unused `s32 x[1]`, an SImode struct or a
  union takes no slot at all. A scalar that lives in memory does: an unused `volatile s32` at
  the top is EXACT (a probe only), so the object is a scalar of at most 4 bytes homed on the
  stack whose every access is gone from the final code.

**The object is narrower than a word** (w44-fb, 2026-11-13). put_var_into_stack (function.c)
turns a register variable whose address is taken into `(mem (addressof (reg)))` and leaves the
decision to purge_addressof, which gives the register back when every use is a plain load or
store. That is why an address-taken `s32` or `bool` (4 bytes here) that nothing then uses gets
no slot. But it does so only when `decl_mode == promoted_mode` ("FIXME make it work for
promoted modes too"): PROMOTE_MODE widens every integer narrower than a word to SImode, so a
QImode or HImode variable whose address is taken after its declaration goes through
put_reg_into_stack at once, `assign_stack_local (decl_mode, GET_MODE_SIZE (decl_mode), 0)`:
one or two bytes at the frame's next offset, at RTL generation, before any other slot. The
next SImode slot is aligned to 4. If the address then goes nowhere (an inline that does not
use it), the copies of the frame address are dead and nothing is left but the slot. Measured:

| local at the top of the function | slot |
| --- | --- |
| `bool hit; bool* q = &hit;`, or passed to an empty inline by pointer or reference | none |
| `u8 hit; u8* q = &hit;` | 0(sp): EXACT |
| `s16 hit;` passed by pointer to an empty inline; `u8` by reference | 0(sp): EXACT |
| an empty class with no constructor, with an empty inline constructor only, or with an empty method called | none |
| an empty class with an empty inline destructor (with or without a constructor, or one taking a string) | 0(sp): EXACT |

An empty class is one byte, QImode. With a destructor the `-dr` dump has `(set (reg 123)
(reg 112))`, a `this` copied from virtual-stack-vars and deleted later as dead: the object is
on the stack at RTL generation. Why a constructor or a method alone does not do it is inferred,
not read from a dump: the constructor's call is built by cp_finish_decl before expand_decl
gives the variable its pseudo, so that address marks the tree only, where a class with a
destructor is put in memory when its cleanup is set up. The match declares such an object, `ScopeMarker
scope;` (include/scope_marker.h, the class four other functions already use for the same kind
of slot): a scope object whose body is compiled out, at the top of the collision's inner
routine. US and PAL are EXACT.

What this gives other functions: an untouched hole below a slot aligned to 4, 8 or 16 bytes
that no declared record explains may be a one-byte object of this kind; a u128 or record slot
after it starts at the next 16, so it reads as an untouched 16-byte slot.

### Which case of a switch can be a helper: read the holes (func_001CFFD0)

ControlPlayerInContext's two long cases cannot be inline helpers (2026-12-24). The sneak case has
its vectors at 0x00 to 0x50 and a Scalar's copy at 0x60. The rail case, after it, has 0x00 to
0x50, then 0x70: its seventh vector passes over 0x60, which is free but TImode. With the sneak
case as a helper, all of 0x00 to 0x6F is one BLKmode slot and the vector takes 0x60. With the rail
case as one, its frame is a single slot, larger than the free 0x60 bytes, and starts at 0x70.
Both were compiled and do so.
