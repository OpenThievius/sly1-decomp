<!-- One of the toolchain notes; README.md is their index. -->
# Reloads and stores

When retail reads a word again that the compiler could have kept, or keeps one
the compiler reads again, the cause is in how each memory reference is written
(2026-11-07, func_001590A0):

- **A store to a stack struct's member makes the compiler reload.** GCC 2.95
  (without `-fstrict-aliasing`) marks each memory reference as a structure's
  (`a.f`, `p->f`, an aggregate) or a scalar's (`*(T*)((u8*)&a + o)` of a
  scalar T, which is not a member access), and assumes that a scalar reference
  at a fixed address (the frame plus a constant) never overlaps a structure's
  through a varying pointer (alias.c, `fixed_scalar_and_varying_struct_p`). So a
  store into a stack record through a byte offset leaves CSE free to keep
  `m->flags` in a register, and a store to `rec.field` does not: the compiler
  reads `m->flags` again after it. func_001590A0 reloads the message's flags
  (`lw v0, 0(s2)`) before every test after a store into its copy of the
  0x200-byte record: one store rewritten as a member access brought that
  reload back, and the record as a struct written member by member gave every
  one. The same rule reloads a field read twice around a member store
  (`rec.output.effects.scaleRange.hi = m->scale; rec.output.effects.scaleRange.lo = m->scale;` reads it twice, retail's
  `rec.output.effects.scaleRange.hi = rec.output.effects.scaleRange.lo = m->scale` once). It is not a call or a pointer: the
  offset store was through a pointer as well. It does not reach a value stored
  and loaded back with nothing between (func_001C8920's `sqc2`/`lqc2`): with no
  store between them, CSE forwards the stored value whatever the type.
- **A call that seems not to get its argument gets the function's own.** `jal` with no `move a0,s0` before it, in
  a function whose first parameter is the object: the source passes it, and reload_cse_regs deletes the move, since
  a0 still holds the parameter. It forgets that at each label, so no label stands between the function's entry
  and the call: the arms that come before it in the source are laid out after it. In SetEffectSpawnerLimit
  `if (UNSET) .. else if (STEADY) { stop }` keeps the move, and `switch (mode) { case STEADY: stop ..; case UNSET: .. }`
  is EXACT (2026-12-25). Before, the call had a cast to a function without parameters.
- **An inline function's argument goes straight into the call's register.**
  `FillMemory(&frame, 0, 0x60)` puts `&frame` in a pseudo the later uses share
  (`move a0, s0`, s0 set before the call); called from an inline member
  (`frame.Clear()`, `FillMemory(this, 0, sizeof(*this))`) the address is
  computed into a0 and again into s0 after the call, as retail's func_001590A0.
- **A word loaded for a qmtc2 is the qmtc2's own operand, loaded by reload.**
  Retail loads a word into the register that held its address (`lw s0, 0(s0)`,
  `lui v1; lw v1, %lo(D)(v1)`) before a qmtc2 in about 25 functions, and where the
  address lives on, into a register no allocation explains (`lw a0, 0(s0)` with
  v0 free) (2026-11-08, func_00120700, func_001D4698, func_001DF600). Both are
  reload's: push_reload (reload.c) gives an input reload the register of a REG
  that dies in the insn and is mentioned only in that operand, and otherwise
  allocate_reload_reg (reload1.c) takes the spill registers round-robin from the
  last one used. So the qmtc2's operand was the memory reference itself when
  reload ran. Nothing else gives either register: local allocation tries each
  quantity first with a lifetime one insn longer at each end (INSN_SCHEDULING,
  block_alloc), so a load's result never takes the register of the address
  that dies at the load, and ties a result only to a REG operand (a MEM's
  address only under 'p'); global allocation frees a dying input before the
  output is set (a word loaded before an if and used after it takes its
  address's register), but func_001EB698 is one basic block; and no pseudo is
  spilled where nothing else wants the registers. A plain "r" never leaves the
  memory reference there: expand_asm_operands copies an operand that fails its
  constraint into a pseudo, combine and update_equiv_regs put one back only if
  check_asm_operands accepts it ("r" takes no MEM), an inline function's
  argument is copied into a register (process_reg_param), and combine turns
  `(subreg (mem))` into a narrower MEM. A constraint that admits memory before
  reload and not in it does: "rV" ('V', non-offsettable memory, takes any MEM in
  asm_operand_ok; reload finds the reference offsettable and loads it into a GPR
  for 'r'), as "<r" and ">r" do (but those form a global's address with addiu
  and load at 0, where "rV" keeps retail's `lw X, %lo(D)(X)`). Every plain
  letter tried (r d y b e t; m o g X R) and "r,m" with `!` or `?` gives v0 or
  prints the MEM. Vu0::LoadX passes the float's bits as "rV": the five
  functions that matched with "r" still do, and func_00120700, func_00120470,
  func_0013D0B0, func_0014F270, func_00150008, func_00172EE0, func_0018E040,
  func_001A31A0, func_001D8BD0, func_001D4698 and func_001DF600 match with it
  (and func_001DF520, whose callee takes the caller's own a1). What the
  original wrote is not known; this reproduces what it compiled to.

### The reload register's round robin (func_001E31F0)

Which GPR reloads a spilled pseudo is not decided at that insn alone
(reload1.c, read 2026-11-08 for UpdateFollowCameraController):

- **The spill registers are the function's, in register order.** Each insn
  that needs reloads picks spill registers from `order_regs_for_reload` (the
  hard registers no live pseudo holds there); finish_spills then gathers every
  register spilled anywhere into `spill_regs`, sorted by number (v0, v1, a0,
  ..., then FPRs and VU0 registers), and gives each insn all of them that no
  pseudo live there occupies.
- **allocate_reload_reg rotates.** It starts the search one past
  `last_spill_reg`, the index of the register the previous reload took, so
  consecutive reloads walk v0, v1, a0, ... and wrap. A spill register that one
  insn anywhere in the function needs shifts the choice of every reload after
  it in the rotation: with a0 in the set, the reload after one in v1 takes a0;
  without it, it wraps to v0.
- **func_001E31F0.** The spilled `limit = object->returnDriftEnabled` was reloaded into a0
  where retail uses v0, and every reload after it was shifted (lw a0/v1,
  260(sp) for the spilled camera, the qmfc2 temporaries). The cause was 400
  instructions later: the stick from FromFloats (an asm with an "=&r" output)
  went to a VU0 register, because its three "j" uses (Length's two operands,
  DivX's) outweigh the one "=&r" in regclass, so the asm's output needed a GPR
  reload and a0 became a spill register. Retail keeps the stick in a0 (qmtc2
  a0 to vf1 and vf3 before each use). Copying the value through a Vu0::Vec
  local and normalizing the Vec values, `n.q = FromFloats(...); *(Vec*)&stick
  = n; *(Vec*)&stick = NormalizeOr(Vec::Of(stick), Vec::Of(g_unitXVector))`
  (clockwerk_boss.cpp's form), gives the pseudo equal costs (`TI_REGS` in the
  .lreg dump), global-alloc puts it in a0, and no reload needs a0. The .greg
  dump's `Spilling for insn N. / Spilling reg R.` lines list every insn's
  spill registers: one `Spilling reg 4` in a function shows where a0 came
  from.
- **Fields against fixed stack slots.** The same function read its camera
  parameters (the 0x90 bytes at object+0x2F0) through an `f32*` as `block[n]`.
  Such a MEM is not marked as a structure's (no `/s` in the dumps), so sched2
  could not move the reads above the stores to the address-taken
  `placeDist`/`placeHeight` (scalars at fixed frame addresses), and jump2
  cross-jumped the identical tails of two switch cases. Read as fields of a
  struct (`block->screenOffsetX`), the MEMs are `mem/s` and
  `fixed_scalar_and_varying_struct_p` separates them from the scalar slots:
  sched2 then hoists the reads as retail does, and every case, written in
  source order, matches.
- **func_001F2840: the order of the insns decides the rotation (2026-11-08).** In the else
  branch, retail reloads the spilled mesh into v0 for `mesh->matrix` and the Transform's 1.0 into
  v1 (mfc1), ours the other way. Ours reaches the qmtc2's reload first, after the case blocks'
  VU0 reloads (vf3) left the rotation past the GPRs, so it wraps to v0 and the mesh takes v1.
  The mesh's load came after the qmtc2 because sched1 kept it behind the Scalar slot's store
  (`[sp+96]`, neither MEM flag) that it may alias. Reading the pointer before the Transform
  (`void* skin = mesh->matrix;` then `if (skin != 0)`) puts the load first in the insn order, so
  it no longer depends on the store, takes v0 in the wrap, and the qmtc2 takes v1: retail's
  registers and its order (the slot store in the branch's delay slot).
- **What the rotation shows when the final code is the same.** In the same function's vertex
  loop the three Length cases' qmfc2 reloads are v0, v1, a0 in ours and v1, a0, v0 in retail
  (a1, holding `&obj->worldPos` across the loop, is skipped), and every reload after the loop is
  one step behind too (mesh in a1 for v1, obj in v0 for a1). Before them ours and retail agree
  (the loop head's mfc1 a0). An offset of exactly one with v0 free means retail allocated one
  more GPR reload, landing on v0, between the loop head and case 1, and no instruction of the
  final code shows it: the dispatch (`lw v0, 32(s4)` for the mode) and the case -1 block are
  the same bytes in both. A candidate is a reload whose value an insn already had, such as a
  pseudo with a REG_EQUIV memory left without a hard register, whose load reload then makes
  in its use's reload register (the same `lw v0`). Ruled out: the conversion helper of each
  case (ToFloat, ToFpuFloat, ToFloatFused, ToFloatViaBits: one helper for all three changes
  nothing, mixing them is not plausible), the weight stored once after the switch, default
  apart from case -1, the matrix read as rows, `Vec::Of(p)`, `d` declared outside the loop, and
  the mode read into a local before the loop (it takes a1 and moves &obj->worldPos).
- **The hidden reload was a case that cross-jumping deleted (func_001F2840, matched
  2026-11-09).** Reload allocates every block that exists when it runs, and jump2's
  cross-jumping (jump.c, after reload) deletes a block whose insns, registers included, equal
  the tail of another block that jumps to the same place. Retail's switch had case 0 as a
  block of its own, written before case 1 (`case 0: d = Length(p); goto curve;`), and case 3
  its own copy (`p.x = 0; d = Length(p); goto curve;`) instead of falling into case 0. Reload
  gave case 0's qmfc2 v0 (the extra reload), cases 1, 2 and 3 v1, a0 and v0; case 3's tail
  then equals case 0's block, cross-jumping keeps one copy, and the jump table's case 0 points
  into case 3 after its `sw zero`. The final code is the same as the fall-through form's, but
  the rotation is retail's from there on: every difference after the loop head goes. When
  reload's rotation is one step off with no visible extra reload, look for code the original
  repeated that jump2 merged. The skin pointer's early read (above) is no longer needed since
  Vu0::Scalar's slot became MEM_SCALAR_P: `if (mesh->matrix != 0)` read at its use matches too.

- **func_00187260.** One `madd` in a loop preheader (a strength-reduced address, loops.md, "A
  pointer set in an inner loop too is no giv of the outer loop") made a1 a spill register and
  shifted every qmfc2 temporary of the function's first loop, 1,400 bytes before it.

### A reload where ours had a pseudo: the rotation's hidden step (func_0017ECE8)

A reload register that differs from retail's (`lq v0,32(sp); sq v0,0(sp)` for retail's v1,
the copy of a spilled vector after a call) with every other instruction equal looks like a
value held in v0 across the insn. It need not be: order_regs_for_reload only decides which
registers become spill registers; the register a reload gets is allocate_reload_reg's
rotation over all of them that are free at the insn ("The reload register's round robin"
above). So the question is which reload came last before it, and a reload leaves no mark in
the final code when ours computes the same value into the same register as a pseudo.

Here the two loops before the call stored a dot product's bits. Written `bits =
Vu0::ToBits(dot); *(u32*)p++ = bits;` the qmfc2's target is a pseudo, in v0. Written
`Vu0::StoreX(*p, dot); p++;` the vector is the asm store's "*r" input and the qmfc2 is its
input reload, in v0 as well (the first spill register free there). The code of the loops is
identical; `last_spill_reg` is not. With StoreX the last reload before the copy took v0 and
the copy takes v1 (w44-fb, 2026-11-13; the .greg dump's `Spilling reg` lines show the spill
registers but not the rotation, so list the reloads in insn order by hand: every asm operand
that reaches its class through a move, every spilled pseudo's use).

To check on a near miss whose only difference is a reload register: find the previous
reload in insn order in retail's code (an asm input moved to a GPR by qmfc2 or mfc1, a
spilled value's load) and ask whether ours makes that move as a pseudo's set (ToBits,
ToFloatViaBits, a named local) where a helper with an "r" input would make it a reload, or
the reverse.

### Which dot reaches a GPR through local-alloc (func_001BC978)

Read from the `-dS -dl -dg -fsched-verbose-6` dumps (2026-11-10, w15):

- **A TI_REGS pseudo takes a GPR unless it has a suggestion.** A Dot whose result only feeds
  ToFpuFloat (asm "=j" out, "r" in) costs the same in GPRs and VU0 registers, so regclass
  gives it TI_REGS (`TI_REGS or none` in .lreg). local-alloc tries the suggested registers
  first: d's dot (r368), whose input rn dies in the asm, takes rn's vf1, and its qmfc2 is then
  the mtc1 asm's input reload (v0, reload's turn). offsetSq's dot (r393) has none (the offset
  lives on to worldOffset's Rotate), and the register order gives it v0 itself; retail's v1 is what
  reload's round robin (above) would give a second qmfc2 reload after d's v0, i.e. offsetSq's
  dot in a VU0 register. Neither the conversion helper (ToFloat gives v1 but its mtc1 has the
  compiler's latency and moves), the member read inside the expression (o->mass) nor
  ToFloatViaBits gives it.

Read further with matching/tools/globalalloc.py, matching/tools/sched1.py, reload1.c and `-dR` sched2 dumps
(2026-11-10, w19):

- **Reload's rotation, worked through.** finish_spills lists the spill registers in register
  order (v0, v1, a0, then the VU0 ones spilled anywhere, vf1/vf3), and allocate_reload_reg
  starts each reload one past the last one handed out, skipping a register live in the insn
  (a0 holds the next call's first argument here). d's mtc1 input reload takes v0; a second
  GPR reload in the next reloading insn takes v1 (retail's offsetSq), and the one after wraps
  past a0 and vf3 to v0 (retail's worldOffsetSq). So retail's offsetSq qmfc2 is a reload, its dot in a
  VU0 register at the conversion.
- **Probe: the product made VU_REGS.** A test-only ToFpuFloat whose asm also takes the
  product as a dummy `"j"` gives v1 at once (the rotation above), but the third reference ranks
  the dot first in local-alloc (vf1 for the product, vf3 for the 1.0: retail has them the
  other way round). Retail's product has two references and the VU0 class.
- **The second difference is worldOffsetSq's conversion.** sched2 issues the t store (`sqc2 vf7`) in the
  same cycle as worldOffsetSq's qmfc2 when the qmfc2 is ToFloat's asm (no function unit); with the
  compiler's qmfc2 (a movti reload, unit vu0) the store waits a cycle and the mtc1 goes first,
  retail's order. Every form with the compiler's qmfc2 for worldOffsetSq (ToFpuFloat, the probe
  below) gives retail's order; with ToFloat it never changes, whatever offsetSq does. But then
  worldOffsetSq's dot is TI_REGS in v0 and reload takes vf1 for the asm's output, where retail has vf5,
  the register local-alloc gives the dot as a VU0 pseudo (ToFloat's): vel and the cross then
  take vf6 for retail's vf7. So retail has both products in VU_REGS with compiler qmfc2s: the
  wall of func_00186230 ("A compiler's qmfc2 of a VU0 product", sched1.md), twice.
- **Probe: a 64-bit conversion.** An mtc1 helper taking `u64`, called with `(u64)` of the
  dot, makes the asm's operand `(subreg:DI (reg:TI))`. The dot stays TI_REGS in v0, but the
  subreg forces an input reload, reload inherits the value from the asm's output reload
  register (vf3) and deletes the now dead output reload into v0: `qmfc2 v1,$vf3` by the
  rotation, every offsetSq line retail's (four differing lines down to two). For worldOffsetSq it gives
  retail's order but the dot's output reload register is vf1 again (no local VU0 placement).
  Not landed: no evidence the original wrote such a helper, and on func_00186230 the same probe
  adds a `por` (the reload copies the GPR instead of inheriting).
- **Resolved (2026-11-10, w20).** Both products are VU_REGS when the conversion's operand adds
  no class preference: ToFpuFloat's `"*r"` (matching/docs/toolchain/vu0-helpers.md, "A GPR operand
  that leaves the class to the producer"). func_001BC978 is EXACT with ToFpuFloat for worldOffsetSq
  (and with every conversion as ToFpuFloat).


### A second spill register from a rematerialized constant (func_0014C858)

ChickenHuntManager's agent placement (src/game/chicken_hunt.cpp), read from `-dL -dS -dl -dg` dumps
(2026-11-10):

- **The sign: four reloads in v1 where ours has v0.** Retail's posp output reload, the first
  Length's qmfc2, the pick's `li v1,20` and the clock address after RandomFloatInRange are v1;
  every other reload is v0 in both. The .greg dump of ours spills only reg 2 (`Spilling reg 2`
  on every line): with one spill register every reload is v0, so retail had a second one, and
  the rotation ("The reload register's round robin") alternates v0/v1 through the function.
- **Where v1 came from.** `li v1,20; mult v0,s4,v1`: the constant and the product apart, the
  untied product of "A constant the loop does not own" (cse.md, func_001389D0). In ours the
  `li 20` is a block-local pseudo that dies in the multiply and local-alloc ties the product to
  it. loop.c would not hoist it: life 1 (expand_binop forces the constant right before the
  mult) in an outer loop of 158 insns (144 in pass 2), so 80 < insns. A named stride
  (`s32 slotSize = sizeof(ChickenHuntSpawn);` before the loop, `(u8*)self->slots + best * slotSize`,
  as DrawTrailRibbon did under vf15; since 2026-12-24 the plain `&self->spawns[best]`, see
  [loops.md](loops.md), "An inner loop of 80 insns") is a pseudo live over the loop with
  no free saved register; reload rematerializes its REG_EQUIV 20 before the multiply, and the
  product, a local pseudo in v0, is live after the insn, so the reload spills v1. From then on
  the rotation is retail's everywhere after the prologue.
- **The prologue's order.** With two spill registers, retail's posp v1, wait v0, rotp v0 is the
  reload order wait, posp, rotp (v0, v1, v0; its stores at 104, 96, 100 keep that order). The
  spill slots follow pseudo numbers (posp, rotp, wait at 96, 100, 104), so the declarations
  keep that order. Set at the top, posp outranks wait in sched1: GCSE's copy of `&pos` for the
  search loop's call (`r239 = r117`) gives it a dependent in block 0 (priority 2), and LUIDs
  break the rest. Assigning `posp = &pos; rotp = &rot[0];` inside the loop, before their calls,
  removes the copy, and loop.c hoists both to the preheader, after the wait pointer's address
  set at its declaration: the order wait, posp, rotp, and the match.

### Three adds of one address: reload_cse deletes one and copies another (func_001C3C98, matched 2026-11-13, w47-e)

- **Retail's code.** `addu v0,v1,a1` (the end's address from its index), the velocity read at
  0x30(v0), `move v1,v0`, the position read at 0x10(v0) after the weight's slot store, the
  result stored at 0x30(v1). Local-alloc gives the address v0 ahead of `p->anim` (a0).
- **What the dumps of the matched form show.** Three adds of the same sum at local-alloc,
  one for each reference to `c->end[end]` through `Vu0::Q`: the reference parameter of an
  inline is a user variable, and cse does not replace one user variable's sum with
  another's. .lreg: `Register 121 used 2 times across 3 insns` (the velocity's address),
  `Register 131 used 2 times across 5 insns` (`p->anim`), `Register 139 used 2 times across
  7 insns` (the position's), `Register 148 used 2 times across 11 insns` (the store's).
  121 outranks 131 and takes $2, 131 takes $4 with $2 and $3 (the index) busy, 139 takes $2
  again once 121 is dead, and 148 is tied to the index, which dies in its add, in $3.
  reload_cse then finds `$2 = $3 + $5` while $2 still holds that sum and deletes it, and
  turns `$3 = $3 + $5` into `$3 = $2`: retail's `move v1,v0`.
- **The source fact.** The velocity is read into a local before the weight is made, so its
  load is first in the block and sched1 issues it straight after its add: the first address
  dies after two insns, which is what puts it ahead of `p->anim`. With the velocity read
  inside the store's statement the first address lives to the position's load behind the
  slot store (3 references over 9 insns) and loses, the near miss's 11 instructions.
  The grid that found it: the position, the velocity and the store each through Q, a u128
  cast, a Vec cast or Vec::Of, the velocity named before the weight: the 16 forms with both
  loads through Q or Vec::Of are EXACT, whatever the store's form; with the velocity named
  after the weight none is.
- **Carries over.** A `move` between two registers that hold one address is reload_cse's
  rewrite of a repeated add; count the adds retail needs from its registers' lives before
  looking for a copy that cse keeps.


### A SUBREG of a 128-bit register always takes a reload register (func_00191AC8)

A TImode value sits in one GPR here (`HARD_REGNO_NREGS` 1) though it is two words wide. reload.c
(`find_reloads` and `push_reload`) forces a reload for any `(subreg:DI (reg:TI hard) n)`: the
inner register is reloaded whole, in and out, into a register of its own. So the first insn of a
64-to-128-bit zero extension, `(set (subreg:DI T 0) kg)`, never becomes a plain move into T:

| T | Code for `T = (u128)kg; k = T` (kg in s6, k at 304) |
| --- | --- |
| a GPR (v0) | `move v1,s6; por v0,zero,v1; sq v0,304(sp)` |
| a VU0 register | `move v0,s6; qmtc2 v0,$vf6` |
| no register (T is k) | `move v0,s6; sd v0,304(sp); move v0,zero; sd v0,312(sp)` |

(The second word's insn is `(set (reg:DI regno+1) 0)` after reload, a write to the next
register; it is dead and deleted where T has a register.) Retail's `move v0,s6; sq v0,304(sp)`
is none of them, so its conversion is not `(u128)` of a 64-bit value, and a low-doubleword store
(`*(u64*)&k = kg`, one such insn) gives `sd` as well.

What gives it is an asm whose output is the 128-bit value and whose input is the float in a GPR:
`__asm__("" : "=r"(r) : "0"(f))` (or `"move %0, %1"` with `"r"(f)`: the same bytes). With the
output spilled, reload takes v0 for it, copies the input there (`move v0,s6`, movsf between
GPRs) and stores it (`sq v0,304(sp)`). Two things follow from the float being a GPR operand:
regclass gives the float parameter GR_REGS, so its copy from `$f12` is an `mfc1` into a saved
GPR, issued last in the first block; and it has 3 references (the copy and the asm at depth 2),
the lowest priority of the function's saved registers. An asm with two outputs holds its inputs
once per SET and counts them twice (5 references).

The matched form is that asm with its instruction written (`Vu0::ScalarFromGpr`,
`"move %0, %1"` with `"r"`, as Splat takes its float), at each of the function's two uses of the
scale: loops.md, "An asm kept in its loop", says why the first stays in the loop and where the
second goes.

One more reload fact from the same function: an input reload for a GPR class finds a spilled
value in a VU0 register and copies it (`qmfc2 v0,$vf4`) where retail loads the slot
(`lq v0,304(sp)`). Retail's VU0 register had been set again by then: the statement that loads it
(`pc = *pos`) is written before the copy, not after.

### An object declared before its type is complete: its first field access is unaligned (2026-12-24)

Retail stores 19 aligned words with `swl; swr` (one only in PAL), all fields of global objects (screen elements,
`g_elementStack.resumeState`, `g_memoryCard.saveSlot`), while the next line stores the next field
with `sw`, and other functions store the same field with `sw`. Each is the file's first use of its
object, and the object's type was incomplete where the header declared it:

```cpp
struct CounterCaption;
extern CounterCaption g_coinCountCaption;
struct CounterCaption : ScreenElement { ... };
```

- **Why.** An `extern` of an incomplete type gets no layout, so its DECL_ALIGN stays at a byte.
  Completing the type does not go back to it. expand_expr's VAR_DECL case (expr.c) lays the
  variable out when it is first expanded. expand_assignment calls get_inner_reference, which reads
  DECL_ALIGN, before it expands the object, so the first `g_x.field = v` of the file still sees the
  byte: store_field takes store_bit_field, and that `insv`, the unaligned store. Every later access finds the
  object laid out.
- **What counts as a use.** Any expansion of the object in the file's order, `&g_x` too. An inline
  function that touches it comes at its definition, and its own code keeps the `swl` in each of its
  callers (SetChestHuntState and PAL's SetScreenFadeMode need the object's first use in themselves, so no
  inline helper before them may touch it).
- **A second declaration ends it.** An `extern` after the type is complete lays the object out: one
  declaration ahead of the type, and none after it. tools/headers.py leaves out the globals a
  header of include/ declares itself.
- **It holds for the whole game.** With each of the 451 struct globals declared ahead of its type,
  only the uses of `g_threadIds` (memory_card.cpp, movie_player.cpp) and InstallScreenElements differ
  from retail in both versions. The second fills all 37 elements' `vt` with `sw`: its code comes
  right before screen_element.cpp's, which defines them, so the original had them defined by then.
  Here it stores through an inline function's pointer.

The macros that stored these fields through a packed struct matched because they gave that one
store the byte alignment by hand.

### Globals without an initializer lie in the order of their first declaration (binocucom.cpp, 2026-12-24)

A C++ file compiled without `-fconserve-space` has its zeroed globals in `.data`, after all the ones
with an initializer. Among themselves they come in the order the file first declares them, an
`extern` included, not in the order of their definitions.

binocucom.cpp ends with four: `g_binocucomTopEdge`, `g_binocucomBottomEdge`, `g_binocucomReticleEdge`
and `g_binocucomCompassLabelWidth`, which retail has in that order, the last at 0x280 of the file's
`.data`. The type of the first three is the file's own, so include/functions/binocucom.h declares the
fourth alone. With that header included, or that one `extern` written, the fourth comes first, at
0x1E8, and the file's `.data` is 4 bytes shorter. So binocucom.cpp does not include its own header, and
writes the prototypes of the three functions it calls ahead of their definitions
(`SetBinocucomState`, `SetBinocucomSubject`, `GetBinocucomReticleCenter`).

### A word store without the structure flag: `*(u32*)&color` (func_0016B4A0, 2026-12-24)

InitHideoutCaption and InitSprintCaption store a caption's color, a constant, where `color.word = ...`
schedules it elsewhere. The member store's MEM has the structure flag (`mem/s`), the store through a
`u32*` has not; every pass before sched1 is the same. The plain helper that takes the element and
writes `*(u32*)&self->color` (SetElementColor) is EXACT at all seven set-up methods, the ones that also match
with the member.

### A class with its own copy constructor passed by value: the caller makes the copy (func_001AE3B8, func_001626A8 and 7 others, 2026-12-24)

g++ passes a class whose copy constructor the user wrote by address: the caller builds a copy in its
own frame and passes that copy's address, and the callee reads through a pointer. `f(GsColor color)`
called as `f(g_lineColor)` therefore compiles to the same bytes as `f(const Rgba* color)` called as
`Rgba color = g_lineColor; f(&color);`.

- **The tell.** Every caller of one function copies a small struct, or builds a constant one, into a
  local that only that call reads, and builds it again for the next call.
- With `GsColor` parameters in the line, spline, text-color, vertex-color, screen-clear and load-screen
  functions, all the copies before their calls are gone, and a constant color is written in
  the call: `SetVertexColor(&batch, GsColor(0x80FFFFFF))`.
- A record that must stay a plain copy (`RingParams params = defaults`) cannot hold such a class: its
  copy would run member by member.

### A constant record in .rodata that one function copies is that local's initializer (func_00136040 and 4 others, 2026-12-24)

`RampProfileHead ramp = { 80.0f, 50.0f, 0.5f };` puts the record in .rodata without a name and copies it
into the frame. It had been written as a `const` global and a local copied from it. The local's
own initializer is EXACT in HandleBinocucomInput, ControlSubmarine, InitChestHuntManager, InitChickenHuntManager
and PAL's SelectLanguageFromSystem. A global with zeros after its value can be the same thing:
`f32 best = F32_MAX;` loads its constant from .rodata, and the zeros are the alignment of what follows. A string used once is a literal in
its call the same way; the strings of the memory card's paths are not, because an inline function's
literals come out ahead of its first caller's, and the image has them after.

### The address of an element, not of its field (func_001A4538, 2026-12-24)

ResolveSubmarineContact kept `Vec4* velocity = &contact->end[index].velocity` beside plain uses of the same
end, and copied the old velocity before the store. A pointer to the end
(`ContactEnd* end = &contact->end[index]`) is EXACT with neither: the field's offset is folded into each access.

### Two fields tested by one masked compare: the type's alignment (func_00201D60, func_002023B0, 2026-12-25)

Retail tests the video settings' `interlace` and `field`, two `s16` of one doubleword, with one `ld`, an `and` with
0x0000FFFF0000FFFF and one compare. The source is the plain `settings->interlace == 1 && settings->field == 0`: the compiler
joins compares of neighboring fields with constants into one masked compare of a wider word. It does so only if the struct's
type is aligned for the wide load. `VideoModeSettings` holds nothing wider than an `s32`, so without
`__attribute__((aligned(8)))` on the type the same source gives two `lh` and two branches. Measured with 2.9-ee-991111 in graph.c.

CountFrameBufferPages gives the same lesson on its result: `sll 16; sra 16` on one return and `sll 17; sra 16` on the other are
`return n;` and `return n * 2;` of a function that returns `s16`.
