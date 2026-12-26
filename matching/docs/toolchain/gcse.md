<!-- One of the toolchain notes; README.md is their index. -->
# GCSE

What GCC 2.95's gcse.c does with a load, read from its source and `-dG` dumps (2026-11-08,
func_001F0AE0):

- **PRE is lazy code motion on blocks, with no cost test.** Every pseudo set whose source is
  not a register or constant is an expression, a load included (hash_scan_set). An occurrence
  is deleted when it comes before any kill in its block (ANTLOC) and is neither "latest" nor
  "isolated" there (lcm.c); the value then comes from a copy made where the expression was
  last computed, and that pseudo lives across the blocks between. A store or a call that is
  not `const` kills every memory expression: there is no alias analysis, and the alias set,
  which expr_equiv_p does compare, is 0 for every MEM, since the files' flags do not include
  `-fstrict-aliasing`. In this release `latein` is `delayin` for every block but the last
  (compute_latein only computes the intersection over successors for the last block).
- **One read as 64 bits is another expression.** A field read into an `s64` (`s64 cursor =
  self->cursor;`) is `(sign_extend:DI (mem:SI ...))`, which gcse hashes as a different
  expression from `(mem:SI ...)`. Its `lw` is the same instruction, and the comparison of the
  64-bit register the same `bne`, but that read no longer makes a later `self->cursor` in
  another block redundant: the kill before it (a call on one path) makes the later load the
  earliest place, and it stays a load. func_001F0AE0 reads its cursor once for a test and
  again for the selected entry; retail loads it twice (`lw v1` in a `bnezl` delay slot, then
  `b; lw s3`), which only the `s64` read gives (with `s32`, PRE substitutes the second load
  with the first, which keeps the value in a1). `(s64)self->cursor != 1` is not enough: the
  front end shortens the comparison back to 32 bits.
- **Diagnosing it.** cc1plus given `-dG` writes `unit.ii.gcse`: the blocks with their
  predecessors and successors, the expression table (`Index N`), and one line per PRE deletion
  (`PRE: redundant insn I (expression N) in bb B, reaching reg is R`) and per copy it inserts.
  A load that retail repeats and ours takes from a register is one of these lines.
- **Ruled out for that load** (func_001F0AE0): about 25 statement shapes of the test and the
  selection, byte-offset reads, a local copy, a reference-returning inline accessor (cse
  folds the address back to `self + 732`), and a `long` cast in the comparison.
- **The table's size is the function's insn count, and it orders the pseudos PRE makes.**
  alloc_expr_hash_table sizes the expression table `n_insns / 2`, made odd, with `n_insns` the
  number of insns when gcse starts (the `.addressof` dump: count the `(insn`, `(jump_insn` and
  `(call_insn` lines; this compiler's table is the public formula's for that count plus 3, so
  824 gives 413 buckets and 825 gives 415). The table is walked bucket by bucket, so its size
  sets the order of the reaching registers PRE creates, and reload gives spilled pseudos their
  stack slots in pseudo order. One insn more or less anywhere in a big function can reorder
  its spill slots (func_00179A68: a statement that adds one insn put one slot at the end of
  eight). Each Vu0::Vec value passed to or returned from an inline is a `movti` copy at that
  point (vu0.h), so the Vec and u128 forms of one expression are the knob: write the form whose
  count keeps the table retail's. `-dG` prints the size: `Expression hash table (N buckets`.
- **The bucket is the hash of the expression's registers too, so pseudo numbers move slots**
  (2026-11-08, func_00162890). hash_expr_1 adds a register's number and a constant's value, so
  in this build `(plus (reg R) (const_int C))` falls in bucket (13258 + R + C) mod T and
  `(and (reg R) (const_int C))` in (13266 + R + C) mod T; a frame address is R = 1 (the soft
  frame pointer). pre_delete walks the buckets in order and gives each redundant expression
  its reaching register with gen_reg_rtx as it meets it, so the PRE pseudos, and through
  reload the spill slots of those that spill, come in bucket order. Both T and the pseudo
  numbers of the loop counters and pointers in those expressions decide it. Sorting the 13
  slots retail's ReadPlacedObjectModel spills by these formulas, over T and the pseudo
  numbers, needed T = 483 (ours 481: one insn more) and its morph-loop pointer 53 to 56
  pseudos later. Unused locals and an extra call proved the model (retail's slot order
  exactly) before any real source was found; then each candidate form was scored by its
  insn count and pseudo numbers from the `-dF` and `-dG` dumps before its bytes.
- **What costs pseudos and not insns.** Pseudos are numbered as the front end expands, and
  cse deletes the copies that leave no use, so a source form can add pseudos and leave the
  insn count alone: a count read into its own named local and its byte size written at each
  use (`s32 nverts = ReadStreamU16(stream);` and `nverts * 12` twice, +6 each against one
  reused `size`), a multiplication by an element size where we had a shift (`n * 16` against
  `n << 4`: +1 each), and an inline's body (each call copies its arguments into new pseudos
  and every pseudo of the body: `u32& v = *(u32*)p; ... v += d;` costs 4 more per call than
  `u32 v = *p; ... *p = v + d;`). A value read twice where we had a local for it
  (`if (strip->extra != 0) { StripOscillation* e = strip->extra;`) adds the one insn the table
  needed: cse leaves the second load, and later passes delete it.
- **A set of rewrites that is exact only together** (2026-12-25, ReadPlacedObjectModel). Helpers
  for its allocate-and-read pairs left the code alone but for the 13 spill slots, whichever were
  used: each moves the insn count or the pseudo numbers. The last expression before the table
  wraps is the outline pointer's, `(plus R 24)`, and the first after it `(plus R 28)`, so R must
  lie in a window of four: 721 to 724 for T = 483 (gcse insns 1014 to 1017), 779 to 782 for
  T = 485. Measured alone, each candidate gave its change of the count and of R: a typed
  allocate helper or a read helper +0 insns and about +1 a call, a vector-list reader through an
  out pointer +8 and +10, a guard moved into FixMovedOscillation -1 and -1, FixMovedPointer with
  its value in a local +0 and -24. The sums picked the set, and a random product of the same
  candidates found the exact members of it. What cannot move: `j` (R + 1 must lie between two
  frame addresses' hashes, so it is declared ahead of the inline readers) and the strip's first
  four lists (their slots come before vertexCount's, so they are declared before it).
- **Two spill slots swapped, read off the formula before any compile** (2026-11-08,
  func_001841D0). RebuildLightPacket's last FitFalloffLine call spills two
  addresses PRE hoists above an earlier call: `&self->range`, (plus (reg 116) 816), and
  `&ramp[1][3]`, (plus (reg 1) 300). Ours had 319 insns at gcse, T = 161, buckets 22 and 35,
  so range's pseudo came first and took the lower slot (0x140); retail has it at 0x144.
  The formula, (13258 + R + C) mod T, puts the frame address first for T in 145..157 and
  167..171 (and 183..187), so retail had 5 or more insns fewer or 10 to 21 more. Each
  expression written with Vu0::Vec values instead of u128 adds 6 or 7 movti copies and leaves
  the code alone; the six plane distances in Vec form (the loop's four, far, near: +20, T =
  171) give retail's slots, as do the three MulX scalings (+18, T = 169); converting all seven
  (T = 181) or four (T = 173) does not, as predicted. The six distances as Vec values landed.
- **The order of an inline's parameters orders loop.c's invariants.** In that function the
  three Fix calls in the inner loop hoist `&strip->qwc[n]` and `&starts[n]` out of the loop;
  global-alloc then takes the one of higher priority first, and their priorities differ only
  by one insn of life: the one born first lives longer and is placed second. With the size before the start in
  the helper's parameters (RebasePacketCopies's own order), the qwc address is computed
  first and the two take retail's registers.
- **Bucket order also picks callee-saved registers, not only spill slots** (2026-11-08,
  func_001E4578). A call between two loops takes `&lo`, `&hi`, `&count` and `&list`; PRE finds
  each frame address partially redundant and hoists it, with a reaching register of its own,
  before the first loop, so each lives across a call and gets a saved register. Those
  pseudos tie in global-alloc's priority (2 refs over the same life, 0.067 each), and a tie
  falls to the allocno number, which is the pseudo number: bucket order. With T = 75 (149
  insns, the u128 form) `&hi` (offset 16) is in bucket 0 and takes s0 before `&count` (176)
  and `&list` (180); retail has them in s0, s1 and s5 the other way round, which needs a T
  where (13258 + 1 + 16) mod T is after the other two (71, 73, 83, 85, 91 to 97, 101; not 75,
  77, 79, 89, 99). Shortening our function by three insns (deleting a statement) gave
  retail's three registers at once, which proved the model; the source that has it is the
  project's Vec form throughout (each inline's argument and result a `movti`): 200 insns,
  T = 101. The intermediate mixes (199 insns, T = 99) and a pointer walk for the second loop
  (T = 97, retail's Gather registers but a tie lost in that loop) told the forms apart before
  their bytes. A `Vu0::Set(x, v.q)` store against `*(Vu0::Vec*)&x = v` is one insn, so a
  function that mixes the two can land on any of several sizes; the uniform Vec form is the
  plausible one, and it is retail's here.

- **A tie of two hoisted frame addresses, read off the hash values** (2026-11-08,
  func_001BA5B0). PRE hoists seven frame addresses (`&target2`, `&spin`, `&spinAlong`, ...)
  before the first of four gain loops; `&spin` (sp+48) and `&spinAlong` (sp+176) live over the
  same 54 insns with 2 refs each, so global-alloc takes the lower pseudo first. The gcse dump
  prints each expression's hash value: (plus at N) hashes to 13259 + N, so with T = 191 (377
  insns) &spinAlong is bucket 65 and &spin bucket 128, and &spinAlong takes s4. Retail has
  &spin in s4, which needs no multiple of T between 13307 and 13435: T = 187, 195, 201, 207, ...
  not 189, 191, 193. Over these sizes T came out as (insns + 4) / 2 | 1. The dot product of
  the last block written with Vec operands (`Dot(Vec::Of(a), Vec::Of(b))`, the project's form)
  is seven insns more: 384, T = 195, retail's two registers and nothing else changed.

- **Two hoisted symbol halves, placed in index order and numbered in bucket order** (2026-11-09,
  PAL's func_0016AB38). PRE hoists the `lui` of both arguments of the last call,
  `PushStackElement(g_elementStack, &D_0026FA90)`, to the entry. pre_edge_insert places the
  copies in expression-index order (the order the expressions first appear: the first
  argument's first), pre_delete numbers their reaching registers in bucket order, and both
  live to the call's argument moves, made in argument order, so the two lives tie and the
  lower pseudo takes s7. A `(high (symbol_ref "NAME"))` hashes to 7933 + h (HIGH 119, SImode
  6, SYMBOL_REF 61 << 7), h the name's characters folded as `h += (h << 7) + c` in 32 bits:
  D_00275BC0 comes before D_0026FA90 only for T = 77, 81, 85, 91, 99, 103, 113, 115, ... and
  ours had T = 95, so D_0026FA90's half took s7. Retail has D_00275BC0's first and in s7; the
  old near miss read FA90's address into a local first, which put that half first and gave
  the right registers in the wrong order. Three extra stores proved T = 99 before any real
  source; the form that lands is the switch with each case's own `v &= 1` (no shared tail),
  the previous level's index read in the condition, and each TeleportStateWalker's key read
  into its own local (T = 99). Read the size from `-dG` ("hash table (N buckets", the
  expression table is the second): the `.addressof` count was up to 5 short of it here.

### A helper that misses only by its spill slots (MovePickup)

Taking the animation's motion out of MovePickup as an inline helper gave retail's code but for the slots
of four addresses PRE hoists in the orbit's case, far from the helper (2026-12-24). The inliner writes the
helper's stack addresses at their uses, which is 5 insns fewer at gcse: 440 for 445, T = 221 for 223.

- **T from the count.** Over the forms measured here T = (n / 2 + 1) | 1, n the insns of the
  `.addressof` dump: 442 to 445 give 223, 446 to 449 give 225.
- **Which T are right** follows from the slots: the four hashes, 13387, 13291 and 13339 for the frame
  addresses at 128, 32 and 80 and 13258 + 116 + 864 for `&self->spinAxis`, must come in that order mod T.
  From 201 to 279 only 219 and 223 do it. So the form needed 2 to 5 insns more, and nothing in the
  helper could give them: its Vec forms add 8, 9 or 13.
- **Where they came from.** `g_gameClock.time` read in place of a `const f32& now` adds 1, and each
  parameter of a call named in a local first (`f32 angle = self->motionPos.x;`) adds 1. The reference had
  been there for the count alone. Three named parameters and the plain read are 444, and exact.
- **So before giving a split up,** look whether only `sp` offsets differ. If so, count the insns, work
  out T, and change plain statements anywhere in the function. matching/tools/tsearch.py finds them
  with `name-arg` (its `arguments` rewrite).

### A copy that stood in for one plain read (ControlJetpack, func_00179A68)

The tilt's axis was written through a `Vu0::Vec` local (`side.q = FromFloats(...); V(axis) = side;`) because the plain
`Vu0::Set(axis, Vu0::Vec::Of(Vu0::FromFloats(...)))` moved spill slots only (2026-12-24). It has 759 insns for
755. The speed just above read the velocity as `Vu0::Vec::Of`; read with `Vu0::Q` it is 4 insns fewer, and the
plain axis is EXACT. Of 2,400 combinations of Vec and u128 in the function's vector statements and of named arguments, many are
EXACT: when a form misses by its slots, toggle the neighboring statements before giving it up.

### Sony's compiler: the same bucket order, and what it hashes (func_00211618)

The libraries' compiler (2.9-ee-991111) has the same PRE and the same tie. In the MPEG bit
reader's advance (src/sdk/mpeg_bit_reader.cpp, 2026-11-08), the update after the refill loop,
`self->consumed += n`, joins the loop's exit and the branch around it; PRE copies the load of
`consumed` and `(s64)n` (a `sign_extend:DI` of n's pseudo) into both arms, and their reaching
registers tie in global-alloc (4 refs over 24 insns each: sched1 puts the load first in one arm
and the extension first in the other, so the lives are equal). The tie falls to bucket order:
with 34 to 35 insns at gcse, T = 17, the load is in bucket 2 and the extension in bucket 15,
so the load takes $t1 and n $t2; retail has them the other way round. What was measured:

- **T is `max_cuid / 2`, made odd, at least 11** (gcse.c's `alloc_expr_hash_table`; the cuid
  count is every insn of the `.addressof` dump): 34 and 35 insns give 17, 36 to 39 give 19.
  For this function the `(n+3)/2|1` of the section above does not hold; read T from `-dG`.
- **This compiler does not hash a MEM's alias set.** A unit that gave `unsigned long` alias set
  24 instead of 6 left the load's bucket unchanged. Alias sets here are numbered as types are
  first used (1 to 5 are taken before the first function: `int` is 5), but they do not move
  buckets.
- **The two buckets, measured for T from 11 to 77** (one test function per size): the
  extension comes first for T = 11, 13, 21, 23, 25, 29, 33, 35, 37, 39, 43, 47, ... and the load
  for T = 15, 17, 19, 27, 31, 41, 45, 49, ... So retail's function had at least 40 insns at gcse
  (6 more than the plain form, all gone by the end) or a different pseudo in the extension.
- **The pseudo in the extension moves its bucket by one per number.** `s32 count = n;` used for
  the update, declared as the function's third to fifth pseudo (119 to 121), gives retail's
  bytes exactly; declared first (118) it is bucket 16, still after; copied later, cse
  substitutes n back. The only way found to put it there was unused locals before it, which the
  rules forbid, so it is not landed.
- **What adds insns that vanish:** a `u32` byte widened to `u64` (`dsll32`/`dsrl32` that combine
  folds into the `lbu`, +2), `self->loaded += 8` re-reading the field after the join (+1, PRE
  deletes it), returning the new count (`return self->consumed += n;`, +2: the copy to $v0 and
  its use). Together they reach 39, still T = 19; the loop's shape (`while`, `if` and
  `do`/`while`, `for`, `<= 56`) and locals for the first statements add nothing more, because
  cse1 removes every other copy. Inline helpers for the refill or the update keep n's pseudo.
- **The copy cse keeps: a local the loop tests, set from the field** (2026-11-09, matched). cse1
  substitutes a copy's source within its path and deletes the copy only when no use is left; a
  variable the loop's test reads across the back edge keeps a use outside the path, so `loaded = self->loaded += 8;` at the end of the body (the
  chained assignment's copy into the local) survives to gcse, and cprop and flow delete it
  afterwards. With the byte read into a `u8` local (a QImode load and its widening, which combine
  folds into the `lbu`, +1) and the new count returned (+2), the advance has 40 insns at gcse,
  T = 21, the extension's bucket comes first and n takes $t1: retail's bytes. The body still reads
  `self->loaded` for the shift, as retail reloads it each pass; the local only carries the test.
  Count `(insn/i` lines too when measuring: an inline's insns are marked `insn/i`.

### Three spilled array addresses and a dot helper's copies (func_00186BA8)

The contacts between two colliders' edge hits (2026-11-09) spill three frame addresses PRE
hoists out of the GroupEdgeSpansByVertex loop, `&groupCounts` (sp+28688), `&keys` (sp+28704) and
`&groups` (sp+29216); retail's slots hold them in the order groupCounts, groups, keys. By
(13259 + C) mod T that order needs T = 103, 105, 129, 131, 171 to 175, 257, 261 or 263 (none
from 201 to 255), and the near miss had 463 insns (T = 233), the path loop's operands named
479 (T = 241). Three extra calls at the end (511 insns, T = 257) gave retail's slots before
any source did. What landed first is the uniform Vec form of every dot product: a file-local
`DotFloat(Vu0::Vec a, Vu0::Vec b)` (and its ToFpuFloat twin for the last contact, whose
conversion retail schedules as the compiler's own) costs 4 insns a call over
`ToFloat(Dot(Vec::Of(x), Vec::Of(y)))` (two movti parameter copies), and the edge test's
differences named as Vec locals 2 each: 511 insns, T = 257, and the build matches. A float dot
of two vectors is the ordinary helper of such code; the per-call cost is the knob. Measured
deltas on the way, each with the same final code: a Vec param for the point only (+2 a call),
a named Vec operand (+2), `*(Vu0::Vec*)&x = v` against `Vu0::Set(x, v.q)` (+2), a pointer
local read twice instead (+0 to +1). The source now has one `DotProduct` (ToFpuFloat) for all of
them, a Vec overload that a Vec4 one calls (the call within the call keeps the count, one level
does not), and `DistanceFromPlane` for the differences, exact in both versions (2026-12-25).

- **The path loop's blends** (`pts[k] = seg[2k] * (1 - t) + seg[2k+1] * t`) are func_00191570's
  shape: retail stores the 1 - t weight, loads the first end, stores t, loads the second, so
  the operands are named in that order (`Vec s0 = Scalar(1 - params[0]); Vec a0 = Of(*seg[0]);
  Vec t0 = Scalar(params[0]); Vec b0 = Of(*seg[1]);`). Written as MulXSum's arguments, the
  first pair's weights were computed before the second pair's loads and every VU register of
  the block differed.
- **The lowest float was the compiler's literal.** With `extern const f32 D = -FLT_MAX` defined
  in the file, g++ folds the read into a literal of its own and emits a second word, which
  moved the next data by 4 in the full build (check.py's literal check passes it). Written as
  the literal `-3.40282347e+38f`, the constant is retail's word at 0x24B258.

### A store after the join copies its pointer into a pseudo (func_00126CB8)

`if (c) rate = a; else rate = b; p->node->rate = rate;` and the same store written in each arm
give the same final code (cross-jumping merges the two stores after reload, and reorg fills the
branch's delay slot with the load both arms share), but not the same registers. With one store
after the join, GCSE's copy propagation leaves each arm's load of `p->node` in its own pseudo and a
copy into the pseudo the join's store reads (`r133 = r125`). sched1 places that copy in the arm's
block, here between the float load of `node->level` and its use: the level's span in local-alloc
grows from 2 insns to 3, the constant's (2) is now shorter, local-alloc places the constant first
and gives it `$f1`. With a store in each arm there is no copy; the two spans tie and the value born
first, the level, takes `$f1`, as retail has it. A swap of two short-lived temporaries in one arm of
an if/else whose result is stored after the join points at retail storing in each arm. (The
sibling func_00126D60, the same shape, has its store after the join: the original wrote both.)

### A call that ends an arm leaves flow's nop, which takes an issue slot (func_0013BF68)

`if (m) { Collect(&n, &list); ... } else { Gather(r, w, 0, &self->hitPos, ..., &n, &list); }`
followed by `pos = &self->hitPos; rot = &self->hitRot; ...` once after the join gives retail's code;
the same four assignments written at the end of each arm put the else arm's `move s5, s0` (pos,
copied from the call's argument address) in the call's delay slot where retail has the last
argument (`addiu t2, sp, 116`) and the copy after the call. Everything else is the same, registers
included.

- **The nop.** With the assignments after the join, the else arm ends with the call when gcse
  builds its flow graph, so find_basic_blocks (flow.c) emits `(use (const_int 0))` after the
  call ("so that the CALL_INSN itself is not at basic_block_end"). PRE then copies the four
  addresses into each arm's end (the else arm's `self + 0x610` is its argument's pseudo, so
  pos becomes a copy of it), after the nop.
- **The issue slot.** The nop stays in the block through reload and sched2. It has no unit
  (`none` in the dependence table) but counts against the issue rate (2) like any insn
  (schedule_block's `can_issue_more--`). Before the call there are 11 insns that the call
  depends on and pos's copy (priority 1, ready from cycle 2): without the nop the copy takes the
  one free slot, in cycle 6 beside the last argument, and reorg's backward fill puts the copy
  in the delay slot. With the nop, the nop (priority 1, earlier insn order) takes that slot, the
  copy issues with the call in cycle 7 (the call first, priority 4), and reorg fills the slot
  with the last argument, as retail.
- **Reading it.** A call whose delay slot holds the last argument move, with a copy that does
  not depend on the call just after it, where ours puts the copy in the slot: count the insns
  before the call in sched2's table. One short means retail had flow's nop, so the call ended
  its block when gcse ran; the statements after it were after a join in the source.

### Three loops over one count: `--i >= 0` keeps PRE off `n - 1` (func_00186568)

- **What differed.** Three loops run down the same list of n records. Retail spills n itself
  (`sw a2,0(sp)` in the prologue) and each loop starts from a reload, `lw v1,0(sp); addiu
  a2,v1,-1`. Written `for (i = n - 1; i >= 0; i--)` three times, the gcse dump shows PRE taking
  the third loop's `(plus n -1)` as redundant with the second's ("PRE: redundant insn ...
  reaching reg is 237", a copy inserted after the second loop's init): the pseudo holding
  `n - 1` lives across the second loop's call and is the spilled one, n dies early, and the
  counters and stack slots all move (50 lines differ).
- **The form.** `for (i = n; --i >= 0; )`: the init is `i = n` and the decrement is a
  computation of i, which every loop kills, so no expression of n alone is left for PRE to
  share; n stays live to the last loop and is spilled as retail's. 50 lines to 14.
- **The rest: one variable reused.** Retail keeps the record's face in t0 in all three loops,
  where three loop-local pointers took three registers: one `MeshFace* f;` declared with i at
  the top and assigned in each loop (a user variable set more than once is global-alloc's,
  docs above: func_0018AE38). And `addu v0,t3,v0` (base first) is a pointer set from the sum,
  `MeshFace* far = &faces[e->face[1]]; if (!(far->flags & 1))`, not the index inside the
  memory reference (expr.c puts the index first there; a pointer set from a sum keeps the
  source order). EXACT.
- **Reading it.** A loop bound retail reloads from the stack before each of several loops,
  where ours reloads `n - 1` (or keeps it in a register): the original counted with
  `--i >= 0` (or another form whose init is not an expression of the bound).

### Pointer copies for an inner loop: CSE2 makes them canonical for PRE's increments (func_001C4C20)

- **What differed.** An outer loop over three vertex arrays (`src++, cur++, dst++` at its end)
  holds an inner loop over a vertex's three floats. Written with walking pointer copies
  (`f32* c = (f32*)cur; ... c++`), the near miss stood at 56.9%: retail's `addiu s6,a0,16`
  (cur's next value, which PRE hoists from the outer loop's end into the block before the inner
  loop) became `addiu s8,s0,16`, read from the copy c. The gcse and loop dumps still show
  `(plus (reg cur) 16)`; the sched dump shows `(plus (reg c) 16)`: CSE after loop
  (-frerun-cse-after-loop) put c, the copy made just before and live longer, first in the
  equivalence class (make_regs_eqv), so the hoisted increments depend on the copies. That
  raised the copies' sched1 priority (2 against 1), moved every hoisted increment and the
  counter's `i - 1` later in the block, shortened the `i - 1` pseudo's life and ranked it above
  the rotation's address in global-alloc: retail spills the counter's slot and keeps the address
  in s8; ours spilled the address.
- **The form.** The inner loop indexes the floats, `(&cur->x)[k]`, `(&world.x)[k]`,
  `(&dst->x)[k]` with `for (k = 0; k < 3; k++)`: loop.c reduces the indexes to walking pointers
  and reverses k (retail's `li s3,2 ... bgez s3`), its pointer inits coming after PRE's copies,
  so no copy precedes the increments when CSE2 runs. 11 lines left; the outer count written
  `for (i = n; --i >= 0; )` (above) instead of `i = n - 1; i >= 0; i--` gave the rest. EXACT.
- **Reading it.** Retail's hoisted pointer increments reading the outer pointers while the inner
  loop walks registers of its own: the inner loop was written with an index, not with copies.

### Where PRE puts a loop's `i + 1`: the skip edge's block (func_001F3140, matched 2026-11-10)

`for (i = 0; i < n; i++) { e = &entries[i]; if (e->used == 0) { inner loop; sum += span; } }`.
Retail's `addiu v0,a3,1` in the `bnez` delay slot and `move a3,v0` at the latch are PRE's: the
latch's `i + 1` is deleted (`i = r181`) and r181 is computed before the skipped body. The
difference is only where r181 is born, and it decides every GPR of the loop (2026-11-09):

- **The insertion points.** With lcm.c's `latein = delayin` (above), PRE inserts the
  expression at the end of every block on the delayed chain from the loop top whose
  successors are not all isolated. The skip from the loop top to the latch is a critical edge,
  so the loop-top block itself gets `r181 = i + 1` before its `bnez` (and the inner loop's
  preheader a second copy, which cse2 turns into `r181 = r181`).
- **sched1 hoists it.** In the loop-top block the add depends on nothing but `i`, so it issues
  in cycle 1 beside the `mult` of `i * 0xD0`. r181 is then live across the `mult`/`addiu`
  temporaries that local-alloc put in v0, so it conflicts with v0, loses its v0 preference
  (the latch's `slt` into v0, carried through `i = r181` by expand_preferences) to
  prune_preferences, and the entry pointer, first in global-alloc's order, takes v0. Every
  other register follows (21 lines differ).
- **What retail had.** Retail's r181 is born after the entry pointer's add: with the add held
  after the load (a diagnostic `asm volatile("")` between the load and the test), or with a
  transparent block on the skip edge (a diagnostic `else { k = 0; }`, a dead set that flow
  deletes after gcse), the function is EXACT. In the second, ISOOUT of the loop-top block
  becomes true (the skip block is "isolated"), so PRE inserts at the end of the skip block and
  the preheader, never in the loop-top block; reorg then steals the skip block's add into the
  `bnez` slot and retargets the branch to the latch, which is retail's code.
- **Ruled out** (all give the same 21 lines or worse): `continue`, `else continue`, a one-case
  `switch`, `goto next`, a `while` loop, the cast address, no entry pointer, a post-increment
  index (loop.c then strength-reduces the `mult` away), an inline helper returning a flag or
  adding the span, a flag variable (not threaded), and the increment written in both arms
  (12 lines: the else arm's `i++` is in place and the latch's `move` falls into the vadd
  block).
- **Spotting it.** A loop index's `i + 1` in a branch delay slot, held in a register whose
  number the body's temporaries also use: retail's add was born late, so the skip edge of the
  original had a block of its own when gcse ran.
- **The form: a switch with a second, empty case.** `switch (e->kind) { case 0: { ... break; }
  case 1: break; }` (the file's EvaluateOscillator switches on the same kind, a sine 0 and a
  noise blend 1; the noise blend has no fixed amplitude to add). The two cases' compares share
  their targets, so by gcse only `beq kind,0,Lcase0; j Lend; barrier; Lcase0:` is left: the
  unconditional jump is a block of its own on the skip path, the skip edge is no longer
  critical, and PRE inserts `r178 = i + 1` at the end of that jump block and of the inner
  loop's preheader (the -dG dump: "end of bb 2", "end of bb 3"), never in the loop-top block.
  jump.c later inverts the pair into one `bnez` to the latch, and reorg fills its delay slot
  with the add. EXACT. A one-case switch (or an `if`) gives jump1 the plain `bne` at once,
  hence the 21 lines.
- **Spotting it:** a test whose skip edge PRE treats as having a block (the add born after the
  test's operands) was a `switch` whose other case did nothing.

### A copy in each arm is propagated into the join (func_00114BB0, matched 2026-11-10)

- **What differed.** AppendScriptLists links each list it appends after the last node and
  walks to the new end: `while (last->next) last = last->next;`. Written with `last = c;` in
  both arms of `if (head == 0)`, gcse's copy propagation (the -dG dump: "1 copy props") finds
  the copy `(set last c)` available at the join on both paths and rewrites the walk's first
  test (jump.c's copy of the exit test) to read `c->next`. Retail tests `last->next` (`lw
  v0,8(s2)`), and the PRE'd `n->next` load and the exit's `move` land differently (8 bytes
  short).
- **The form.** One `last = c;` after the if/else (each arm keeps only what differs: the new
  head's chain, or the store into the old end). The join's block then sets `last` itself and
  the copy is not "available" from the predecessors, so the walk reads `last`; reorg still
  copies the join's first load into the head arm's `b` delay slot.
- **Also needed:** the function returns its ScriptValue by value (as func_00118198
  and func_00119218): its `args->tag == 0` return keeps its own copy, destruction and return
  only so; with explicit calls jump2 cross-jumps that return into the last one. With the class
  alone the code was 8 bytes short and n took s1 instead of args' s0; the single copy after the
  join gave both (retail's registers follow from the walk's lives).
- **Spotting it.** A walk or test after a join that reads, in ours, the variable each arm
  copied from, and in retail the variable the arms copied to: write the copy once after the
  join.

### A frame address passed by an inline call is not GCSE's (func_00171238)

- **What differed.** After a guarded curve sample (`if (c->vt->sampleAtLength) sampleAtLength(c, t, 0, &vel);`)
  and `TransformDirectionBetweenFrames(frame, 0, &vel, &vel)`, ours kept `sp + 32` in a saved
  register across the sample's call; retail forms it again in the call's delay slot and at the
  join (`addiu a2, sp, 0x20` twice). The saved register pushed a value retail keeps in s0
  into a spill slot: 16 more bytes of frame and every register after it renumbered.
- **Why.** An argument written in the call expands to `(set (reg P) (plus fp 32))` and then
  a move into the argument register: P's set is in gcse's expression table. The expression
  is anticipated at the end of the test block (both successors compute it before any call),
  so PRE inserts it there (`-dG`: "PRE/HOIST: end of bb 30 ... expression 66") and after
  the arm's call, and cse2 then folds the arm's own computation into the hoisted pseudo,
  which now lives across the call. Passed to an inline function instead, the address is the
  inline's unmodified parameter: integrate.c substitutes it as a constant at each use, so
  each argument move is `(set (reg a2) (plus fp 32))` straight into the hard register,
  which gcse never records (hash_scan_set takes only sets of pseudos). No expression, no
  PRE.
- **The form.** The sample and its transform as one inline helper (`SampleCurveDirection(c,
  frame, t, &vel)`): the direction of a path curve at t in the world, a step the original
  plausibly had as a function of its own. The same function's first sample (`m01` with
  `&pos`) is PRE'd in retail (its address in s0), so that one stays written out.
- **Spotting it.** A frame address in a saved register (`addiu sN, sp, n` in a branch's delay
  slot before a guarded call) where retail forms it at each call: try the calls through an
  inline function taking the pointer.
- **Both uses in one block need the inline (func_001701B0, StepPlayer).** `StoreQuadword(&m.r[1],
  v)` followed by `SteerColliderTowardRotation(self, 0, 0, &m.r[0], &m.r[1], t)` kept `sp + 16`
  in s0 across the store's call; retail forms it in each call's delay slot. With only the steer
  call through an inline the address is still shared (cse1 replaces the hard register's
  constant source with the store's pseudo in the same block); with both calls in one inline
  taking `dir` (`SteerAlongDirection(self, &m.r[0], &m.r[1], v, t)`) neither use makes a
  pseudo: EXACT. The same function's prologue order (`mov.s $f20, $f12` before `sq ra`) came
  from a missing argument: StepCollider reads $f12 (`mov.s $f20, $f12` in its first insns), so
  the call is `StepCollider(self, t)`, as its other callers declare it.

### A rotation product's rows read after the stores (func_0016FD70)

func_0016FD70 (the player's upright torque) was 24 bytes short with every register after the
product renumbered. Four separate causes, found from `-dl -dS -dF -dG` dumps (2026-11-10):

- **The rows of b must have no alias base.** Retail loads row 0 of the player's matrix at
  `0xD0(s2)` and rows 1 and 2 at `0x10(s1)`, `0x20(s1)` (s1 = s2 + 0xD0), each after the two
  stores of the row before. find_base_term of `(plus R 16)` gives R's base only when R has
  REGNO_POINTER_FLAG; without it (and with an argument's VOIDmode base) the address has no base
  and base_alias_check lets it conflict with the frame stores. A pointer variable of the
  function (`Mat3* cur`), a reference variable, a pointer parameter's copy (integrate.c marks
  it) and a pointer an inline returns into a variable are all flagged, and their loads move to
  the top; a product helper's own `q = (const u128*)&b`, indexed for the rows, comes out unflagged in the
  caller's RTL (`.lreg`: `user var`, no `pointer`) and its loads wait. But that q is set after
  the two calls that build the turn, where retail sets s1 in the first call's delay slot (it
  lives across both). Only a pointer variable of an inline, set at the inline's top before
  those calls, has both properties: an inline that reads m's rows through q from its first line
  (the angle from row 2, then the product) matched. The source now has
  `TiltRotationUpright(&upright, &turn, self->rot, goal->r[2], &tiltAxis)`, which takes m by
  reference and leaves the product to MulRotationDirect: EXACT too.
- **Q's reference return leaves an address pseudo per row local.** `Vu0::Q(x) = ...` inlines a
  function returning `u128&`; its result is a pseudo set to `(plus fp n)`, dead after cse but
  still in gcse's table, and GCSE then replaces a later `&v` of a block-scope local reusing the
  same frame offset by a copy of it: `sp + 224` (or 208, 240) in a saved register across the
  pivot's calls. Writing each row with `Vu0::Set` (which returns nothing) leaves no pseudo.
- **Two speeds whose addresses are passed are two scalars, not an array.** Retail's speeds
  are at 0x130 and 0x134, above the product's inline frame (0xD0 to 0x130), and the Scalar
  slots and the pivot's locals reuse 0xD0 after it. An `f32 speeds[2]` is an assign_temp local
  at its declaration (below the product, or reusing its freed BLKmode slot when declared after
  it); two `f32` locals whose addresses are taken go through ADDRESSOF and get their slots from
  purge_addressof, after every local: retail's offsets.
- **The clamp's result in its own register.** Retail clamps into $f2 and copies to $f11 after
  the join (`mov.s $f11, $f2`), for both clamps. A clamp whose returns set the result (or whose
  argument variable is reassigned) is expanded straight into the target variable. ValueRange's
  `Limit` (a local result `r` set in each arm, then `return r`) gives the copy when the target
  is a variable that lives past the block: the blend weight reused for the speed scale (`t =
  g_unitRange.Limit(g_steeringScaleByStickCurve.Eval(k))`), which makes cse keep t as the class's head.
  The last five instructions then fell to `ToFpuFloat` for the ground speed (the other
  conversion first, as the brief's sched2 lever says).

### A named frame address is an expression; an argument register's is not (func_0016BEA0)

Read from gcse.c (hash_scan_set) and global.c with `-dG -dl -dg` dumps (2026-11-10,
DrawMovieSelector):

- **Retail's sign.** `addiu a1,sp,48` before `addiu a0,sp,16` for SetTextLayoutColor, and in
  the loop and the tail `addiu a1,sp,48` / `addiu t2,sp,48` (rematerialized) while `&out`'s
  loop copy has s8. Ours set a0 first, and PRE's reaching register for `sp+48` (inserted at the
  end of the block before the loop) took the last saved register from `&out`'s copy.
- **Why.** gcse records only sets of pseudos. Through the inline methods (`out.Color(&slot.v)`)
  the frame address is substituted as a constant and set straight into `$a1`: no expression.
  PRE then inserts its own computation late (lazy code motion), so the reaching register lives
  from there to the tail: 5 refs over 72 insns beat `&out`'s copy (4 over 236) in
  global-alloc. Named
  (`s32* color = &slot.v; out.Color(color);`) the address is a pseudo set in the first block,
  the loop's and the tail's `sp+48` are redundant with it, the reaching register lives over the
  whole function and is spilled (its REG_EQUIV address is rematerialized at each use), and the
  set's extra dependent (PRE's copy) ranks it, and so `$a1`, before `$a0` in sched1.
- **Spot it.** An argument's frame address set before an earlier argument's, and the same
  offset rematerialized later in the function: the original named that address.

### MoveMemory's frame arguments: an inline's parameters set the argument registers directly (func_001B55C0)

Read from gcse.c (hash_scan_set, compute_transp, pre_insert), lcm.c (pre_lcm), calls.c
(precompute_register_parameters) and integrate.c, with the `-dF -dG -dL` dumps of the triangle
animator's strip walk (2026-11-10). Retail shifts two three-entry windows on the stack each time
round the strip loop, `MoveMemory(sp+32, sp+48, 32)` and `MoveMemory(sp+80, sp+88, 16)`, and an
inner loop reads `uv[next[j]].x` and `.y` (bases sp+80 and sp+84, which loop.c moves into the
inner loop's preheader). Written as plain calls, ours was 8 bytes short and its saved registers
rotated:

- **Calls never kill a frame address.** compute_hash_table records the call-clobbered registers
  as set by a call but leaves out FRAME_POINTER_REGNUM (MIPS's `$1` before elimination), so
  `(plus fp 80)` is transparent everywhere. A plain call's argument goes through a pseudo
  (calls.c copies any argument whose rtx_cost exceeds 2 to a register, and expand_expr's
  ADDR_EXPR has already forced the address into one), so the shift's `&uv[0]` is an
  anticipatable occurrence of the same expression the inner loop computes.
- **PRE then takes the inner loop's copy.** With `(plus fp 80)` ANTLOC in the shift's block,
  that block is LATEIN, the inner loop's occurrence is redundant, and pre_insert puts a fresh
  computation at the end of the shift's block (before the flags test's branch, whose delay slot
  it then fills): one word more than retail, and retail's `bnezl` with the latch's load is
  lost. The 8 bytes are that word and the inner loop label's alignment nop. The same goes for
  `&uv[1]` and `&tri[1]`: their PRE pseudos live across the whole loop and compete for the
  saved registers, so `&uv[1]` took retail's `&tri[2]` register.
- **Retail's arguments were not in the table.** hash_scan_set records only sets of pseudos; a
  set of `$a0` itself is never an expression. integrate.c gives a pointer parameter whose
  argument is a frame address a constant equivalent and substitutes it into every copied insn,
  so an inline function that passes its parameters on to the call (`template <class T> void
  DropFirst(T* w) { MoveMemory(w, w + 1, 2 * sizeof(T)); }`) leaves `(set (reg a0) (plus fp
  80))` and `(set (reg a1) (plus fp 88))`: no PRE, the inner loop's address moved by loop.c,
  retail's size and its saved registers (199 differing lines to 22).
- **Spotting it.** A call's frame-address arguments formed afresh at the call every time round a
  loop (`addiu a0,sp,K` in the loop, nothing kept in a saved register) while the same addresses
  passed to another function in the same loop are kept in saved registers: the first call went
  through an inline. An extra address computation before a branch, where retail forms it in a
  later loop's preheader, is PRE's insertion after a computation that should not have been in
  the table.

### A frame address PRE copies, StoreX's reload and one counter for two loops (func_00191290)

Three independent causes, each fixed at its own pass; the function matched once all three were.

- **PRE's copy of a frame address.** Retail keeps `&node1` in s0 for the first loop and passes
  `t3`, a copy made right after the block that set s0, to the search call after both loops. That
  is gcse.c's PRE: `&node1` computed again at the call (`SearchPointGraph(graph, &node1, ...)`)
  is redundant with the earlier `n1 = &node1`, so PRE gives the expression a reaching register
  and copies into it after the first computation. Passing `n1` itself has no copy (one insn
  short, and the loop labels' alignment nops move with it).
- **The minimum by an inline.** `n = maxOut < count ? maxOut : count` written in place, or as
  an if, gives `movn` into count's register or a `slt` that reads n's register: CSE makes the
  longer-lived n the copy's canonical register. Retail's `move s0,s7; slt v0,s7,v1; movz
  s0,v1,v0` is `static inline s32 MinInt(s32 a, s32 b) { return a < b ? a : b; }` called
  as `MinInt(maxOut, count)` (the helper player.cpp and guard_squad.cpp already have).
- **StoreX instead of ToBits for a float member.** With `*(u32*)&l->length =
  Vu0::ToBits(...)` the qmfc2's GPR is a local-alloc quantity that dies at the store, right
  before the reload of `node1.links` from its frame slot. local-alloc first tries each quantity
  over its life widened by one insn at each end (`fake_birth`/`fake_death`, INSN_SCHEDULING),
  so the load that follows cannot take the qmfc2's v0 and takes v1, which pushes the index and
  the exit test one register up and the loop's pointer from a1 to a3. `Vu0::StoreX(l->length,
  ...)` makes the qmfc2 a reload (no quantity): the load takes v0 and every register falls into
  retail's place. Spot it: a value born just after a ToBits store in a register one above the
  one retail gives it.
- **One counter for both walks of a triangle's corners.** The links to the goal's corners and the
  loop that lowers their counts again both run `k` from 0 to 3; loop.c reverses each into a down
  counter in the biv's own pseudo. Declared once (`s32 k;` before the first of the two), the one
  pseudo conflicts with both loops' values and global-alloc gives it t0 in each, retail's
  registers; a counter per loop ranks below the corner pointer (42 insns of life against
  its 23) and takes t1 and a1. Sharing the first loop's or the copy loop's counter as
  well is worse: retail's registers show which loops share a variable.
- Taking the records by index (`GraphLink* l = &links1[i]; GraphPoint* c = tri0[i];`, loop.c
  reducing both) instead of walking pointers kept the order and the size; the near miss's
  pointer walks reused one `l` and one `tp` for both loops, which ties their registers.

### A `%hi` copied into a second register: the store's block began with a label when cse ran (func_00140968, matched 2026-11-12)

RefreshDiscType (`if (g_discType != status) g_discType = status; return g_discType ==
0x14;`), read from cse.c (cse_end_of_basic_block, cse_main), gcse.c (pre_insert,
pre_insert_copy_insn, pre_delete) and lcm.c with `-ds -dG -dt -dl -dg` dumps (2026-11-10):

- **Retail's sign.** `lui v1` before `move a0,v0`, `beq v0,a0` with `move a1,v1` in its delay
  slot, the store through a1 and the return's load through v1; the equal path skips the reload
  (reorg finds the target's `lw v0` redundant with the compare's and retargets past it). Ours
  has one address register: `bnel` with the store in the likely slot, 4 bytes short.
- **Why ours has one.** cse's blocks end only at a CODE_LABEL (cse_end_of_basic_block), so the
  then-arm of a plain `if` is in the compare's block and its `%hi` becomes the compare's
  pseudo before gcse runs: the expression has one occurrence, and PRE does nothing.
- **What gives retail's code.** When the arm begins with a label at cse time, its `%hi` stays a
  pseudo of its own. lcm.c then finds the `%hi` anticipated at the end of the compare's block
  and, lazy, inserts a new computation there (insert_insn_end_bb) rather than reuse the
  compare's; the arm's and the join's become copies of it, cse2 turns the insertion into a copy
  of the compare's pseudo, which lives on to the join, so the copy keeps a register of its own
  (a1) and sched1 raises the `lui` (it now has a dependent) above `move a0,v0`. Diagnostics
  that show it: `if (g_discType != status || status == 0x7fffffff)` (a real second test) gives
  retail's first seven instructions; `while (g_discType != status) g_discType = status;`
  (cse folds the loop's second test, after its top label made the store a block of its own)
  gives the whole shape, with status and the address in v1/a0 swapped and an extra `nop`.
- **Ruled out** (all the same 60 bytes): the comparison's operands swapped, an empty then-arm
  with an `else`, a pointer local, a reference- or pointer-returning inline accessor, an inline
  setter (`SetIfChanged(&g_discType, s)`), inline predicates (`bool`, `if/return`), a flag
  (`s32 changed`, `bool changed`), a named old value, an unused named label, a returned copy
  in each arm, and an early return: jump.c's first pass removes every jump into the arm that
  plain forms make before cse sees it.
- **Also ruled out (2026-11-10, wave 16)**, all 60 bytes with the same `bnel` unless noted:
  `if (status != g_discType)` (any operand order) written as `g_discType - status`,
  `g_discType ^ status`, `status - g_discType != 0`, `(g_discType == status) == 0`, a
  `?: 1 : 0` condition; `goto done` over the store; a `switch` on the comparison or on the
  difference (empty `case 0`, store under `default`); a conditional-expression statement
  (`c ? (void)(g = s) : (void)0`), `c && (g = s)` and `!c || (g = s)`; the store in
  `do { } while (0)`; `g = c ? s : g`; the assignment inside the test (`(status = Get()) != g`);
  the return as `if (g == 0x14) return 1; return 0;`, its inverse, a `ready` flag and `?: 1 : 0`;
  and a duplicate second test (`|| status != g`, `&& status != g`: fold removes it before RTL).
  `status < g || status > g` is 84 bytes. A back edge by `goto` (`again: if (c) { g = s; goto
  again; }`) is not folded by cse and stays a loop (60 bytes, other code). Every loop form
  (`while`, `for (; c; g = s);`, `for (;;) { if (!c) break; g = s; }`, `if (c) do g = s; while
  (c);`) gives retail's copy but 68 bytes: the extra `nop` is the aligned loop label, which
  retail does not have, so retail's function was not a loop at final.
- **Which block each `%hi` belongs to, from the dumps (w37-f2, 2026-11-12).** Retail reads the
  compare and the return through the first `%hi` (v1) and stores through the copy (a1). Three
  `-da` dumps show what that needs. The plain `if`: one pseudo everywhere, PRE has nothing to
  do. A run-once loop before the store (a probe): cse1 stops at its NOTE_INSN_LOOP_END, the
  store's `%hi` is a pseudo of its own (121) while the join's is the compare's (118, reached
  around the arm by `-fcse-skip-blocks`); PRE inserts 128 at the end of the compare's block
  and makes 121 a copy of it; but cse2 runs after loop.c, where the forward scan no longer
  stops at a loop end, so it sees `128 = 118` and the store in one block and rewrites the store
  to 118: one register again, and the loop note aligns the join (a `nop`). The two-test form
  (`|| status == 0x7fffffff`): cse1 merges the store's `%hi` with the compare's (around the
  second test) and leaves the join's its own (125); PRE's 129 then becomes the canonical
  register in cse2 (inferred: make_regs_eqv prefers a register that lives past the block), so
  the store and the join both go
  through the copy, where retail's join uses v1. So retail needs the join merged by cse1 (the
  plain skip around the arm) and the store's block cut off from the compare's in cse1 and in
  cse2: a used label at the head of the fall-through arm that is still there after loop.c and
  gone, without code or an aligned label, by the end. No loop note gives the second half.
- **The width (w37-f2).** Retail has no extension: `status` narrowed to s8 or s16 adds `sll; sra`
  (64 bytes by coincidence: the shifts stand where retail has the copy), u8 or u16 an `andi`, a
  64-bit `long` a `dsll32; dsra32` before the store (72 bytes). The value is 32 bits wide from
  the call to the store. Also ruled out: the equal case returning first with a run-once loop
  after its return, and the same inside a `do { } while (0)` left by `break` (other code).
- **Spotting it.** `move aN,vM` of a `%hi` register in a branch's delay slot, the store through
  the copy and later loads through the original: the store's block was entered by a jump that
  cse folded away (a loop's back edge or a redundant second test), not by the `if` alone.

- **Not a volatile word (2026-11-12, w40-fb).** The signature of a volatile read
  (alias-classes.md, func_001FA6B0: the word loaded again at each use, an empty branch slot)
  is absent: retail's equal path jumps past the second `lw` and compares the value the test
  loaded, which no volatile read allows, and the one reload is PRE's on the store's path.
  Compiled as a check: `volatile s32 g_discType` gives this near miss's code unchanged
  (bnel, one address register, the reload at the join), not retail's.

- **Solved: the loop's shape without its notes (w44-fc, 2026-11-12).** The `while` form was
  retail's code but for two things, and both are a loop note's. The aligned label: final
  aligns the first label after a NOTE_INSN_LOOP_BEG, here reorg's label past the reload (the
  `nop`). The registers: flow counts a reference inside the notes at the loop's depth, so
  `status` (set, compared, stored) is "used 4 times across 6 insns" where the `%hi` is used 4
  times across 12, ranks first in global-alloc and takes v1; without the notes it is used 3
  times, the `%hi` goes first and takes v1, status a0, as retail (`-dl`: `Register 116 used 3
  times across 6 insns`, `Register 118 used 4 times across 12 insns`). A back edge written
  with `goto` has no notes: `if (g != status) { again: g = status; if (g != status) goto
  again; }` is EXACT on US and PAL. cse1 sees the label `again` used by the back edge, so the
  store's block starts there; it folds the second test (the word was just stored), the jump
  pass after it drops the label, and PRE and cse2 go on as described above. The same store
  with the label before the first test, or with `if (g == status) goto done;` before it, is
  EXACT too. A back edge whose test is the top one (`again: if (c) { g = s; goto again; }`)
  is not: nothing folds its jump.
- **The tell, corrected.** `move aN,vM` of a `%hi` in a branch's delay slot with the store
  through the copy says the store's block was entered by a back edge that cse folded. Whether
  it was a `while` or a hand-made edge shows in the label after it: 8-aligned (or a `nop`
  before it) with the loop's value in the first register for a `while`, neither for a `goto`.
- **The label from plain code (2026-12-22).** The label at the head of the store needs no back
  edge. A setter that returns the value it leaves, on both paths, has it: `if (g == type) { return
  g; } g = type; return g;`, inline, its result unused by RefreshDiscType. The equal path's read of
  the word survives the first jump pass, so the branch to the store is still a jump over it when
  cse1 runs, and flow deletes the read after. EXACT on US and PAL, and the form in src/ now. A
  setter that returns nothing, or that returns the value once at its end, is the plain `if` again
  (60 bytes).

### Eight spilled frame addresses: the table size from their slot order (func_001CC490)

SolveHookSwingImpulse matched from a size difference (932 against 904 bytes) with `-dF -dG -dL
-dl -dg` dumps (2026-11-10). What each difference came from:

- **The size.** Each weight of the two sums read with `LoadScalar` (its "rV" memory operand) was
  its own qmtc2; with `LoadScalar` the second use of each weight is CSE's copy, one qmtc2 and
  two slot stores, as retail. And retail's row address (`li s0,96; mtlo; madd`) is loop.c's giv
  left alone: in the second loop pass the constant 96 moves (80 x 1 x 1 >= the loop's insns)
  when the inner loop has 80 insns or fewer, and the multiply is then reduced. Naming the mass
  weight (`Vu0::Vec mass = ...LoadScalar(...)`) and the arm's operands keeps it at 81 or more.

- **The table size, solved from the slots.** PRE's reaching registers for the addresses of eight
  locals (cross, scaled, rows, vel, m, factor, rhs, sol) are all spilled; reload gives them stack
  slots in pseudo order, which is PRE's bucket order. With `(plus (reg 1) N)` hashing to
  13258 + 1 + N, the only odd T from 31 to 400 that orders the offsets as retail's slots do
  (cross, m, scaled, rows, factor, `j << 5`, vel, rhs, sol) is 153: 304 to 307 insns at gcse.
  Ours had 271 (T = 135). Each named `Vu0::Vec` operand is about two insns there (its movti
  copies), so retail's operands were named: weight then vector for each term of the two
  MulXSum3 sums (which also gives retail's chain of slot stores and row loads, the lever of
  func_001DDE90), the two velocities, the dot product's two rows and the arm's two points.
- **Order of the PRE insertions.** The entry block's address insns follow each address's first
  use as a value, and reload's round robin (v0, v1, a2, t3) follows that order: retail's
  `&scaled, &rows[i][j].a, &cross` (the calls' arguments) means the stores into cross and scaled
  were `Vu0::Set`, addressed from the frame; `Vu0::Q(cross) =` forms `&cross` as a value
  first.
- **The row's base.** `m[j][k]` folds the array's offset into the memory reference, so loop.c
  forms `sp+384` afresh in the preheader; `f32* row = m[j]; row[k]` keeps the address an
  expression PRE replaces with its reaching register (retail's `lw t4,544(sp)`). The element is
  stored with `Vu0::StoreX` (its qmfc2 is a reload, t3, after the loop's registers).
- **The constant 1 of `i == 1`** in retail is a reload (`li a2,1` between the rotation's v1 and
  t3), so it was a function-wide pseudo with no register, not a block-local one (local-alloc's
  v0): a named local set once, `s32 flipped = 1;`. loop.c cannot move the literal: its life and
  savings are 1 and the loop has 99 insns (the `li s0,96` beside it stays for the same reason).
- **`addu v0,v1,a2` (base first) for `target[j]`.** g++ turns a subscript of a pointer, or of
  `*p`, into pointer arithmetic, whose address inside a memory reference has the index first; an
  array member (`target->v[j]`) stays an ARRAY_REF, base first, as a local array's.

### A splat split between a GPR and a VU0 copy: what gcse's copy propagation does (func_00155868, matched 2026-11-12)

Read from cse.c (make_regs_eqv, the copy swap at the end of cse_insn, cse_end_of_basic_block),
gcse.c (hash_scan_set, cprop_insn), reload.c (find_equiv_reg) and reload1.c (reload_cse_regs_1)
of GCC 2.95.3 and the -ds/-dG/-dl dumps (2026-11-10). func_00155868 splats the margin
(`Q(size) = Splat(m)`) and then, by arm, either `lo = t - size, hi = t + size` or `hi = size,
lo = size * -1`. Retail keeps the splat in a GPR (`pextlw v0,v1,v1`: an output register apart
from the input, so a real GPR pseudo), copies it to vf2 for the size store and the then-arm's
vsub/vadd, stores `hi` from the GPR in the else arm (`sq v0,32(sp)`) and copies it again to vf3
for the MulX (`qmtc2 v0,vf3`, which reorg takes from the else arm into the `beqz` slot). Ours
has one VU0 pseudo (`VU_REGS or none`): the asm's output is reloaded through v0 into vf2 and
everything reads vf2. One instruction short.

- **cse1 makes the split; gcse's cprop undoes it.** With the splat named (`u128 s = Splat(m)`)
  the inline's return copy `s = r` survives cse1 in two orientations by path: on the jump path
  (head and else, whose cuid range covers the whole if/else) the copy's destination does not
  live outside the range, so the asm's register stays canonical and the else arm's uses become
  it; on the fall-through path (head and then) the destination lives past the range, becomes
  canonical, and cse_insn's swap moves the asm's output into it (the copy follows the asm
  directly). After cse1: `asm -> s; r = s; size = s; then: s; else: r`. gcse's copy
  propagation then finds `r = s` available at the else arm's entry and rewrites both uses
  ("COPY-PROP: Replacing reg 121 in insn 191/232 with reg 119"): one pseudo. With a statement
  between the asm and the copy (a diagnostic, not a form) there is no swap and cse1 leaves the
  other orientation, `asm -> s; h = s; then: h; else: s`, which is retail's; cprop then rewrites
  the then arm's uses instead. cprop replaces a copy's destination wherever the copy is
  available at a block's entry and its source is not set earlier in that block, in any insn whose
  pattern is a SET (asm operands included); only PRE's copies, made after cprop in the single
  pass, escape it, and cse2's paths then canonicalize them back the same way.
- **The class of the GPR value.** A test unit shows regclass's balance for a Splat result:
  `=r` output, one store and one `j` use give VU0 (`qmtc2` after the asm, `sqc2`); two stores
  and one `j` use give a GPR (`pextlw v0,v1,v1; sq v0; qmtc2 v0,vf3` before the MulX: retail's
  else arm). So retail's GPR pseudo had at most one VU0 use against two stores at regclass
  time, and the then arm's two uses were on another (VU0) pseudo.
- **Reload would supply the rest.** find_equiv_reg stops only at a CODE_LABEL, so a reload in
  the fall-through arm finds a register copied in the head (`vf2`); reload_cse_regs forgets at
  labels, not jumps; reload_cse_simplify_set turns a load of a slot a register was just stored
  to into a register move. A form whose then arm reads `size` from memory up to reload, with
  the copy to vf2 in the head, would give retail's head; no plain form tried keeps the loads
  past cse2.
- **Ruled out** (all one VU0 pseudo, 572 bytes): the splat as a named `u128` read by either
  or both arms, as a `Vu0::Vec` with Vec helpers in the arms, `Vec::Of(size)` reads, `hi = size`
  after the MulX, `Q(hi) = Q(size)` and MulX of `Q(hi)`, a second Splat in the else arm (cse1's
  jump path merges the identical asm), `s` reassigned in the else arm or after the join.
- **Without cprop the split survives, but on the wrong side (2026-11-10, second look).** As a
  diagnostic (never a form: one flag set per file), the named form (`u128 half = Splat(m);
  Q(size) = half;`, the else arm `Q(hi) = half; MulX(half, ..)`) built with `-fno-gcse` keeps
  cse1's two pseudos: vf2 for the head's store and the then arm, vf3 for the else arm
  (`vmove vf3,vf2` in the `beqz` slot, `sqc2 vf3,32(sp)`, `vmulx vf2,vf3`). So cprop is the
  only pass that merges them. Even so the else pseudo is `VU_REGS or none` (.lreg): with one
  store (hi), one `j` use (the MulX) and the copy from a VU0 pseudo, regclass prefers VU0.
  For retail's GPR (`sq v0,32(sp)`, `qmtc2 v0,vf3`) the else pseudo must be the asm's own
  output and also carry the size store (two stores and one `j` use, as the class test above
  found): RTL `asm -> S; H = S; size = S; then: H, H; else: S, S`. reload_cse then has
  `vf2 = v0` from the copy and can store `size` from either; retail's `sqc2 vf2,0(sp)` after
  `qmtc2 v0,vf2` fits.
- **Why no plain form gets there.** cprop_insn propagates a copy into any insn whose pattern
  is a SET (asm operands, stores) when the copy is available at the block's entry, unless the
  copy's source is set earlier in that block; find_avail_set takes any copy in the head that
  neither side overwrites later in the head. A then arm that reads `H` therefore always gets
  `S`, whichever orientation cse1 leaves. The ways out in gcse.c are a use inside a PARALLEL
  (an asm with two outputs or a clobber: the then arm's vsub and vadd are single-output
  helpers, and retail reloads `target` between them, so they were two statements), a then arm
  that sets `S` before reading `H` (it would also have to compute through `S`, which retail's
  vf1 results rule out), a copy with a second predecessor into the then arm, or a copy PRE
  makes after cprop (PRE has nothing redundant to eliminate here: the arms have no splat of
  their own). Also ruled out tonight: the margin named as a float before the test (`f32 m =
  self->margin;`), and the splat kept in one `u128` variable reused for the doubled splat after
  the join (the user variable's two lives make one pseudo, and both splats go to VU0, 8
  instructions worse).
- **The loop is retail's.** `Vec4* pts = r->points[r->bank];` before the loop and `Vec4* p =
  &pts[i];` in its body: loop.c reduces the address to a pointer giv initialized in the
  preheader after the entry test (`addu v1,a0,s1` in the `blez` slot, `move s0,v1`), where a
  pointer stepped by the `for` (`p++`) is the variable itself. With it the loop and the tail
  equal retail's instruction for instruction; only the head's missing instruction is left (it
  also moves the loop label's alignment `nop`).

- **Solved (w44-fa, 2026-11-12): cse2 remakes the split, and its choice is a register's last
  use.** The notes above stop at cprop; the pass that decides is cse2, by cse.c's
  make_regs_eqv. On a path, a copy `V = S` makes V the class's canonical register only when V
  lives past the path's last insn (or was born before its first) *and* V's last use
  (REGNO_LAST_UID, from the reg_scan before the pass) is later than S's. cse walks the head
  twice: first with the jump taken (head and else arm, whose range runs to the join), then with
  it not taken (head and then arm). Retail's code (`qmtc2 v0,vf2; sqc2 vf2,0(sp)`, the then arm
  on vf2, the else arm on v0) is `S = asm; V = S; size = V; then: V, V; else: S, S`, so V must
  be canonical on the then path and not on the else path: its last use lies *inside the else
  arm, after S's last use*. cprop has by then rewritten every use of V it can reach to S (and
  cse1's else path every mention in the else arm), so the only reference that survives to
  cse2's reg_scan is one cprop skips: a use after V is *set again* in that arm
  (oprs_not_set_p). That is one variable reused: `corner = MulX(corner, Scalar(-1.0f)); Q(lo) =
  corner;`. The product is then V too (retail's `vmulx vf2,vf3,vf1x`: vf2 is V's register in
  both arms, and the input's reload cannot take the output's register, hence vf3). On the then
  path cse2 canonicalizes the head's store and the arm's two uses back to V; on the else path
  S stays. regclass then sees S with the asm's `=r`, the hi store and one `j` use: a GPR.
- **The copy must not follow the asm directly.** cse_insn's swap (`(set REG0 REG1)` after the
  insn that set REG1, REG0 canonical) turns `S = asm; V = S` into `V = asm; S = V`, which
  gives the asm's output to the VU0 pseudo (`pextlw v0,v0,v0`, `vmove vf3,vf2` in the slot:
  the 563-byte forms). Dead copies between them do not help: delete_trivially_dead_insns
  removes them before cse2, which then swaps. A live insn must sit there. In the matched form
  it is the load of the record (`u128 margin = Splat(self->margin); SpawnSettings* rec = self->rec;
  u128 corner = margin; Q(size) = corner;`): retail's head has that load between the pextlw and
  the qmtc2. With the store first (`Q(size) = Splat(..); u128 corner = Q(size);`) the store is
  that insn but is then made from S (`sq v0,0(sp)`, 527 of 580). Compiled: without
  the load between, 563 bytes through a second named copy and 572 with the copy straight
  after the asm (cse1 already swaps).
- **The plain form (2026-12-25): the splat as a `Vu0::Vec`.** `Vu0::V(extent) = Vu0::Vec::Splat(m);`,
  both arms read `extent`, and `extent` is set again to the doubled splat after the join. No copy, no
  `corner` and no store that is written again: the function is EXACT in US and PAL. The type is what
  counts. With `Vu0::Q(extent) = Vu0::Splat(m);` in the same text it is 19 instructions off. The forms with
  Vec ruled out above kept the splat in a local for the arms; these read the variable it was stored in.
- **Spot it:** a value kept in two registers by arm, where the arm that keeps the copy is the
  fall-through one and the other arm's last statement computes into the copy's register. Try the value as a
  `Vu0::Vec` stored in the vector the code reads, before any copy.

### A vector and its copy, one for each arm (func_001CB3D0, not settled)

Tried 2026-12-24 with about 2,400 forms. IsPlayerHiddenFromAgent takes the player's offset once, copies it (`vmove
vf3,vf2`), stores the copy in a slot nothing reads, and uses the copy in the first sneaking case and the offset itself in the
second. The source has `Vu0::Copy` and the store for it.

- **The copy needs no asm.** `u128 d = Sub(..); u128 q = d; Q(stored) = q;` with one of the two in each
  case gives the compiler's own `vmove.xyzw`, but the store is made from d and the copy sinks into the branch's delay slot
  (1 instruction, 4 words off).
- **With d a Vu0::Vec** (`Vu0::Vec d = Sub(Vec::Of(..), Vec::Of(..)); u128 q = d.q;`), d in the first case and q
  in the second, the code is retail's but for vf2 and vf3 changed over (0 instructions, 5 words): the store
  takes the copy, and the copy serves the *second* case. With the cases the other way round it is the form above again.
- **Why.** The rule of the section before: the copy is canonical at the store only when its last use comes after the
  original's. Retail's copy is used in the first case and the original in the second, so the copy must be
  named once more behind the second case's use; nothing in the code shows where. The offset taken again in
  a case, one variable for both, and a reused variable for the dot product are all further off.

### Two passes of copy propagation, one step each: a copy that outlives gcse (func_00191AC8)

Read from the `-da` dumps of FitStepToPointGraph (point_graph.cpp, 2026-11-13, w46-d; the near
miss is 96 of 107 instructions with it):

- **purge_addressof runs after cse1.** The `.cse` dump still has `(mem (addressof (reg k)))`
  for every read of a struct local (`Vu0::Vec k`); the `.addressof` dump after it has a fresh
  copy `tmp = k` at each read. cse1 never sees those copies, gcse's copy propagation leaves a
  copy whose destination is set in the same block, and cse2 canonicalizes them.
- **cprop moves a use one copy per pass, and there are two passes** (before PRE and the final
  one): "COPY-PROP: Replacing reg 193 in insn 476 with reg 194", then "Replacing reg 194 in
  insn 476 with reg 191". A use two copies from its source ends on the source (`kz = k` for a
  Vec is `tmp = k; kz = tmp`); a use three or more away ends on a pseudo in between, whose
  set stays where the copy was written (`ka = k; kz = ka;`, or `kz = Vu0::Vec::Of(k);`, whose
  own temporaries make the chain: the exit reads the second pseudo).
- **Where sched1 puts such a copy.** A pseudo that crosses no call in the source's order is
  tied to the last call before it (haifa's REG_N_CALLS_CROSSED test), so a copy written after
  the block's last call is the block's last insn, and reorg takes it into the delay slot of
  the branch that ends the block (retail's `beqz v0; lqc2 vf4,304(sp)`). Written before a
  call, the copy has nothing to wait for and issues at the block's top; its pseudo then
  crosses the calls and is the one spilled.
- **Which pseudo the body reads (cse2, make_regs_eqv).** The loop's `k.q = (u128)kg` is a
  no-conflict block into a temporary and a copy to k. With every mention of k inside the loop
  block the temporary stays canonical and each body use becomes the temporary (24 refs, a VU0
  register with a caller save). With k mentioned before the block (a set before the loop, dead
  and deleted by flow) k is canonical: 12 refs over 3 calls, no register, loads from its slot.
- **The frame.** A local of the loop body (expand_decl uses assign_temp for a memory variable)
  frees its slot at the body's end, and a cast copy made after the loop takes the first one
  that fits (rot's, 192): 16 bytes of frame less than with the locals at function scope.
- **What the copy was (2026-11-13, w50-g; the function is matched).** Not a copy in the
  source: the scale's conversion is written again after the loop, an asm that gcse takes as an
  expression, and PRE inserts it at the end of the loop's first block, where cse2 makes it a
  copy of the loop's own conversion (matching/docs/toolchain/loops.md, "An asm kept in its loop"). The
  facts above about cprop, sched1 and the frame hold; the copy chain is not what retail had.
- **Not solved in this form.** The conversion's temporary gets v0 from global-alloc and reload gives its
  `(set (subreg:DI T 0) kg)` a reload register of its own (v1), copied back (`por v0,zero,v1`);
  retail has `move v0,s6; sq v0,304(sp)`, the reload register v0 inherited by the store.

### The same lever for a parameter block's two quadwords (func_001EC190)

- The scale of a static parameter block's two quadwords (`StoreFloatAsQuadword(&t, k);
  CopyQuadword(&u, &params.rows[1].shape); StoreQuadword(&params.rows[1].shape, ScaleQuadword(t, u));`, twice)
  kept `&params.rows[1].shape` and `&params.rows[2].shape` in two saved registers (a 0x160 frame for retail's
  0x140). Through the file's inline `StoreScaledQuadword(dst, k, p)` (the one vehicle.cpp
  and agent.cpp use), called with the member's address for both `dst` and `p`, integrate.c
  substitutes each address at its use and retail's frame and saved registers follow; the
  remaining difference was the block's constructor stores, matched 2026-11-12 as a brace
  initializer ("A brace initializer's union member is a CLOBBER", large-functions.md).

### PRE hoists an exit block's expressions above a loop; a variable whose address is taken keeps them (func_0015F320)

- **What PRE does after a loop.** In this release's lcm.c, `latein` is `delayin` for every
  block but the last, and `delayin` stops at a loop's header (its back edge starts as not
  delayed and stays so). An expression the block after a loop computes from a register set
  before the loop (`frame & 0x1FF`, `frame >> 24`) is anticipatable through the loop and
  delayed only up to the block before it, so that block is "latest": PRE computes the
  expression there (`PRE/HOIST: end of bb 6`), deletes the computation after the loop, and the
  value lives in a saved register across the loop. A computation earlier in the function does
  not help: this LCM never uses availability, only anticipation from the last kill. Constants
  are not expressions, so `frame & 0xF000000` (its `lui` set in the same block) stays.
- **Retail's sign.** After the loop retail recomputes a FRAME word from the register the value
  was loaded into (`andi v0,s3,0x1ff; lui a2,0xf00; and a2,s3,a2; or`) and no masked value
  crosses the loop. Ours kept `frame & 0x1FF` and `frame >> 24` in s3 and s4 (one more saved
  register, a different frame and loop registers), or `fbp | psm` in s3 when they were locals.
- **What keeps them after the loop.** A variable whose address is taken is an ADDRESSOF
  until purge_addressof, which runs after cse1 and turns each read into a fresh copy
  `(set (reg 174) (reg/v 172))` in the reading block. cse never sees those copies and gcse's
  cprop only propagates copies set in other blocks, so the expression's operand is set in its
  own block: not anticipatable at the block's start, never hoisted. combine then folds the copy
  away and the `andi` reads the variable's register. func_0015F320 passes its FRAME word by
  `const u64&` to a small inline that keeps the base and format bits; `*(u64*)&frame` at one
  read does the same.
- **fold merges two masks of one operand.** `(f & 0x1FF) | (f & 0xF000000)` is
  `f & 0xF0001FF` from the front end on (distribute_bit_expr), `lui; ori; and` in the output.
  Retail's two `and`s and `or` come from `(f & 0x1FF) | (((f >> 24) & 0xF) << 24)`, which
  combine turns into the second `and` after fold has run.
- **Spotting it.** The gcse dump's `PRE/HOIST: end of bb N` for an expression whose only
  occurrence is after a loop, and retail computing the same thing after the loop from a
  saved register.

### A clear and a send of one event record: `ev.Clear()` keeps PRE off `&ev` (func_0017E710)

Read from gcse.c (compute_hash_table, pre_insert) and lcm.c (pre_lcm) of GCC 2.95.3, with an
emulation of pre_lcm over the `-dG` dump (matching/build/swarm/w15-17E088/lcm.py, 2026-11-10):

- **What differed.** Each of the player's two event loops clears an ObjectEvent on the stack
  (`FillMemory(&ev, 0, 0x40)`), fills it, normalizes a direction (two arms) and calls
  DeliverObjectEvent(&ev, 0, 0). Ours kept `sp+32` in s0 from before the arms to the call (8
  bytes more over both loops); retail forms `addiu a0,sp,32` at each call.
- **Why.** A frame address is never killed: on a call gcse marks every call-used hard register
  set except the frame pointer (`regno != FRAME_POINTER_REGNUM`), so `(plus fp 32)` is
  transparent through FillMemory's call and the event's `&ev` is fully anticipated and redundant
  with the clear's. lcm.c's compute_latein sets LATEIN to DELAYIN in every block but the last
  (its successor test is skipped), so the "optimal" point is the entry of the clear's block and
  pre_insert puts the copy at that block's end, before the arms' test. Both loops share the
  expression and so one reaching register; loop 2's copy crosses RandomIntInRange's call in one
  arm, and the pseudo takes a saved register.
- **The form.** The clear as an inline method of the record, `void Clear() { FillMemory(this,
  0, sizeof(*this)); }` (ObjectEvent::Clear, object_event.h): `this` is substituted as a
  constant and set straight into `$a0`, which gcse never records, so the event's `&ev` is the
  only occurrence. A free inline function does the same only if its pointer parameter is
  `const` (`ObjectEvent* const ev`, security_device.cpp's InitTouchEvent); a plain parameter is
  copied into a pseudo.

### A weight's slot store before a load keeps PRE off that load (func_00187260)

CollectSphereMeshHits loads `rel` (a Vec4 on the frame) for the squared distance and again, after a
search loop, for the normal `MulX(Vec::Of(rel), Vec::Scalar(1.0f / len))`. PRE deleted the
second load (`PRE: redundant insn 1977 (expression 122) ... reaching reg is 802`) and kept the
value in a VU0 register across the loop (a `vmove` in a delay slot); retail loads it again
(`lqc2 $vf2,4112(sp)`). An occurrence is deleted only when it comes before any kill in its
block (ANTLOC), and in this release any store kills every memory expression. Vec::Scalar stores
its weight to a frame slot; as MulX's second argument, after `Vec::Of(rel)`, the store comes
after the load. Naming the weight first (`Vu0::Vec s = Vu0::Vec::Scalar(1.0f / len);` and then
`MulX(Vec::Of(rel), s)`) puts the slot store ahead of the load in the block, and the load
stays.

### An asm's bucket comes from its header line: a value spilled among frame addresses (func_001D7778)

StepVehicle's eight PRE registers that reload spills are the addresses of seven locals
(`(plus (reg 1) N)`, raw hash 13259 + N) and the `ScalarInGpr(dt)` value shared by two
statements after the first loop. Retail's slots put the dt value last; ours put it between
0xC0's and 0xD0's, which added 16 bytes of frame and moved every later slot. The asm's raw hash
is gcse.c's sum over ASM_OPERANDS ("ssiEEsi"): its code and mode (38 + 0), the template, the
output constraint and the file name as character sums, the output index, the input's `REG << 7`
+ regno (dt is pseudo 117), the input constraint's `ASM_INPUT:SF` (37 + 14 + 'f'), and the
**source line of the asm in include/vu0.h** (361): 9614. With T = 349 (697 insns at gcse) it
falls in bucket 191, before 0xD0's 205. The odd T from 301 to 403 that order all eight as
retail's slots do are 301, 323, 333, 357, 359, 387, 389, 391, 401, 403. Writing the two
statements that take `ScalarInGpr(dt)` over Vu0::Vec values (`Vu0::MulAddX(Vu0::Vec::Of(..),
Vu0::Vec::Of(..), Vu0::Vec::ScalarInGpr(dt)).q`, the same for the delta's DivX) adds their movti
copies: 718 insns, T = 359, and the slots are retail's. The line number makes such a bucket an
accident of our header's layout: solve the table size for the order retail shows, as above,
rather than moving the helper.

### A stack array read through `(rows + r)->`: the frame constant stays out of PRE's reach (func_001D5678, near miss)

DrawRingAroundAnchors copies three rows of its parameter block into a stack array, scales them, and
reads them again in the draw loop. Retail forms `sp + 14512` once at the entry (spilled, read by the
copy loop) and again in the draw's i-loop preheader (spilled to a slot of its own); ours had one
pseudo for both (2026-11-10, w15):

- **The expression.** `rows[r].x`, `&rows[r]` and `Vec4* row = rows + r;` all expand the address
  of the element first, `(plus (plus fp 14512) (ashift r 4))` forced into a register, which
  computes `fp + 14512` as an insn of its own: expression `(plus fp 14512)`, which PRE then finds
  redundant with the copy loop's and replaces by its entry pseudo.
- **Pointer arithmetic inside the memory reference.** `(rows + r)->x` is a PLUS_EXPR expanded with
  EXPAND_SUM as the address of a MEM: expand_expr puts the sum's constant outside
  (`((ashift r 4) + fp) + 14512`), and memory_address leaves 14512 as the offset, so GCSE has no
  `fp + 14512` there. loop.c's giv for the rows then has the add value `fp + 14512`, which it
  forms in the row loop's preheader and moves out of the i loop in its next pass: retail's
  `addiu v0,sp,14512; sw v0,14644(sp)` and two more instructions than ours had.
- **Bucket order.** The four addresses PRE hoists to the entry (sp+32, sp+8288, params+112,
  sp+14512) spill in pseudo order, which is the table's bucket order, (13258 + regno + offset) mod
  T. For retail's order T = 323 (or 339) with params as pseudo 121; `*(Vu0::Vec*)&x = F(...)`
  stores (two more insns each than `Vu0::Q(x) = F(...).q`), Vec locals for the weighted sums'
  operands and a named row weight bring the table from 305 to 323 with the final code unchanged.

### cprop's two passes and an inline's argument copy across a branch (func_0019ED58)

expand_inline_function copies each argument into its parameter's pseudo as the argument is
evaluated, so in `MulAddX(nv, NormalizeOr(t, x), mu)` the copy `P = nv` sits in the block before
NormalizeOr's branch and the asm that reads P in the block after it. cse1 cannot fold P there;
gcse's cprop (cprop_insn, which only rewrites a SET and only from a copy available at the start
of the block) replaces P by nv in pass 1 and nv by the inline result it was copied from in pass
2, one step of the chain per pass. The use is left one copy behind every other use of the
normal: a separate pseudo, set at the top of the function and crossing every call, which
global-alloc spills (HandleEffectContact's 80(sp), stored at entry). A user variable copy made
after a join (`Vu0::Vec d1 = nv;` after an if/else) does the same for the uses through it in later
blocks. Retail's 80(sp) copy is read only by the final impulse sum (`MulXSum(d1, s, dir, s2)`):
naming the first impulse's direction `d1` puts it there; the size became retail's. Count the
copies between the variable and a use, and the block boundaries between them, to predict which
uses end on which pseudo (`-dG`: "COPY-PROP: Replacing reg N in insn M with reg K", pass by pass).
Unsolved there: retail's second direction keeps its parameter copy as a register copy of the
normal (vmove vf6,vf8 before the branch), which neither form above gives.

### Copy chains one hop too long: a Vec temporary's copy, and a variable that starts as the normal (func_0019ED58, wave 17)

The same function, the next two hops. Each pass of cprop moves every use one copy up its chain
(the pass's table holds each copy as it was when the pass began, and the copies themselves are
rewritten in the same pass), so after two passes a use reaches the pseudo two or three copies up,
and any copy still read stays as a register copy that global-alloc must place.

- `Vu0::Vec mu = Vu0::Vec::Scalar(-f);` is three copies from the qmtc2 (Scalar's u128, Vec's
  member through its return, the variable): the MulAddX that reads mu after NormalizeOr's join
  ends on the middle copy, which lives across the branch beside the qmtc2's register (whose slot
  store sched2 sinks), and comes out as `vmove vf6,vf5`. `Vu0::Vec mu; mu.q = Vu0::Scalar(-f);`
  is one copy shorter: the use reaches the qmtc2's pseudo and the vmove is gone, as in retail
  (`vmaddx vf5,vf1,vf5x`).
- `Vu0::Vec dir = nv; dir = Vu0::MulAddX(dir, Vu0::NormalizeOr(t, x), mu);` (the direction set
  twice, as `d1 = nv` names the first impulse's) leaves the argument copy of the normal as
  retail's `vmove vf6,vf8` before the branch, where `MulAddX(nv, ...)` read the spilled copy at
  80(sp) and `Vu0::Vec n = nv;` gives the same as `dir = nv`. With that copy in place sched2's
  order after the next call (Cross(spin, p) before Cross(c1, p), the loads in retail's
  registers) became retail's too: the earlier difference there was this copy's register, not
  the schedule's priorities.
- In `-dG`, follow each use's "COPY-PROP: Replacing reg N in insn M" line through both passes; a
  use that ends one copy short of where retail's register shows it wants one copy less in the
  source (a member set instead of a Vec helper's return), and one that retail keeps as a copy
  wants one more (a variable assigned before the call that reads it).
- The last missing instruction there is a local-alloc tie, not a copy: c2 (3 refs, one call)
  dies at the second MulXSum, combine_regs ties the sum's result into c2's quantity and adds its
  refs, so CALLER_SAVE_PROFITABLE (4 * calls < refs) passes and c2 is caller-saved in vf6.
  Retail ties that result to the weight s and reloads c2 from its slot, so its c2 was a global
  pseudo. In the .lreg dump, a call-crossing local that gets a register with too few refs is
  usually the target of such a tie: look for an asm whose REG_DEAD input has the output's
  register.

### PRE's pseudo numbers break global-alloc's ties: the table size from a pointer's bucket (func_001B55C0)

global-alloc's priority is an int, `floor_log2(refs) * refs / life * 10000`, truncated, and equal
priorities fall to the allocno number, which is the pseudo number. In func_001B55C0 the cursor
(`&self->cursor`, 2 refs) and the PRE pseudo of `&tri[2]` (3 refs over 177 insns, doubled to 354
by its REG_EQUIV) tie at 84 once the cursor lives 238 insns or fewer; as a user variable set at
the top (pseudo 123) it lived 240 (83) and took s8 after `&tri[2]` had s7. Written at the call,
`SetCursorCoords(&self->cursor, ...)`, self+16 is fully redundant with the entry test's
`self->cursor.record` address, so PRE copies it into a reaching register at the end of the entry
block: life 238, priority 84, but numbered after `&tri[2]`'s. PRE numbers its reaching registers
in hash-bucket order (the `PRE: redundant insn` lines of the -dG dump), bucket = (13258 + regno +
offset) mod T: at+64 is 13323 and self+16 is 13390, so self+16 comes first only when a multiple
of T falls in (13323, 13390]: T = 183, 191 or 199. The table had 185 buckets; the edges written
as u128 differences (`Vu0::Q(edge[j]) = Vu0::Sub(Vu0::Q(..), Vu0::Q(..))`, no Vec copies) bring
max_cuid down to 183 buckets, the cursor's pseudo is numbered first, wins the tie and takes s7
as retail. matching/tools/globalalloc.py's `--set 123:length=238` (or `646:refs=2`) showed the tie first.

### One reaching register for every occurrence: a count written again gives the first its register (func_001D5678)

DrawRingAroundAnchors was two words from retail (w37, 2026-11-12): `n - 1`, the first sort's count,
hoisted by PRE to the end of the swap's block, sat in s2 where retail has s3, with both free over
its life. Read from the `-dG`, `-dl` and `-dg` dumps and matching/tools/globalalloc.py:

- **PRE has one reaching register per expression, not per occurrence.** `(plus n -1)` is one
  entry of the expression table however often n changes between its uses. Every occurrence PRE
  deletes is replaced by a copy from the entry's reaching register, every insertion sets it, and
  an occurrence that is available on the way to a deleted one gets a copy into it after itself
  (pre_insert_copy_insn). So two unrelated uses of the same text share one pseudo, with one life
  each.
- **Retail's shape said so.** Before the angles-about-the-center loop retail has `addiu s0,s5,-1`
  ... `move s3,s0`, and in the second sort's delay slot `move s0,s3`: i's own `n - 1`, a copy
  into s3, and i set again from s3. The near miss had that from a variable (`s32 last = n - 1;
  for (i = last; ..)`, then `for (i = last; ..)` for the gap loop), which is a pseudo of its own
  and leaves the first sort's count alone in the expression's reaching register: 2 refs over 28
  insns, no conflict with anything in s2, so global-alloc's first free register used so far, s2.
- **Written at each use**, `for (i = n - 1; i >= 0; i--)` and, after the sort,
  `for (i = n - 1; i >= 0;)`, the second is fully redundant with the first (n does not change
  between them), PRE deletes it (`PRE: redundant insn 1571 (expression 44) in bb 21, reaching reg
  is 936`, beside `redundant insn 533 (expression 44) in bb 8`, the first sort's argument) and
  copies i into the reaching register after the first. The register now has 4 refs over 52
  insns in two lives, the second across the angles loop and the sort where `n << 5` (PRE's too)
  holds s2: `;; 936 conflicts: ... 938 ...`, and it takes s3. The copies are retail's two moves.
- **The table size moved with it.** Without `last` the function has one insn less before GCSE
  (642), the expression table 321 buckets instead of 323, and the four hoisted addresses
  (sp+32, sp+8288, params+112, sp+14512; bucket = (13258 + regno + offset) mod T) come out in
  the order C B A D: two spill slots swap. The table has ((n + 1) / 2) | 1 buckets for n insns
  in the `.cse` dump here, so 643 to 646 insns give 323. A Vec local declared apart from its
  value costs two insns (`Vu0::Vec base; .. base = Vu0::Vec::Of(..);`): any one of the anchor
  loop's five or of the crossings' four gives 644 and retail's bytes (matching/tools/tsearch.py found all
  nine); two give 646 and still 323 (the pair tried, p0 and p1, moved a slot store in sched1),
  four 650 and 325 buckets. `half` named or written twice makes no difference to the count.
- **The tell.** A PRE'd value in the "wrong" free register, where retail later computes the same
  expression into another register and copies it (`addiu X; move Y,X`, then `move X,Y`): look
  for a local the near miss invented to carry the value, and write the expression again.
- **Audit, 2026-11-12 (w38-f6).** The 24 near misses nobody held were checked for the tell:
  a `move Y,X` in retail answered later by `move X,Y`. Every such pair, in retail and in ours
  alike, is an argument saved to a saved register and passed on again (`move s5,a1` ...
  `move a1,s5`); none is a PRE copy. func_0017ECE8, the only one matching/tools/regdiff.py classes
  `registers`, has no pair at all. func_00131F60 had no copy either: its invented locals
  were of another kind (loops.md, "Named constants that lose their registers").

### A test written in each arm: PRE shares nothing behind a call, and cross-jumping hides the copies (func_00187F40, near miss)

CollideColliderParts (src/game/collider_contact.cpp) reloads `p->colliderFlags` and
`other->colliderFlags` at every read after the top of its loop body, where our form kept them in
registers through PRE, and ranks its bit-53 constant above three argument copies. Both follow
from one source fact (w40-fc, 2026-11-12, `-dG -dl -dg` dumps and jump.c):

- **Retail's `b join; nop` after the first of two calls is cross-jumping's mark.** The swept
  test is written in each arm, `if (g & SPHERE) { if (AddSweptPartSphereContact(..) != 0) {
  p->colliderFlags |= HIT; continue; } } else { if (AddSweptPartMeshContact(..) != 0) { p->colliderFlags
  |= HIT; continue; } }`, not once on a shared `hit`. jump2 runs after sched2 and merges the
  two identical tails (test, load, or, store, jump), so the final code has one tail and an
  unconditional branch to it from the first arm, exactly what a shared variable would give.
- **Until then each tail is a block that starts behind a call.** gcse.c marks every block
  holding a call or a store (mem_set_in_block), which makes no MEM expression anticipatable or
  transparent there. With the calls in four blocks of their own and each followed by its own
  reload, PRE finds no load of colliderFlags to delete after the top of the body: the 12 bytes our
  form was short.
- **The references flow counts are the unmerged ones.** The bit-53 constant has four uses
  (two per sweep) instead of two, so loop.c's hoisted pseudo ranks above a3, a4 and self in
  global-alloc: retail's s4 for it, s5 to s7 for the others.
- 152 differing lines to 3. What is left is the sweep flag's spill slot (4(sp) for our 0(sp)):
  a 4-byte, non-BLKmode frame object allocated before reload that the code never touches
  (matching/docs/toolchain/stack-slots.md, "A 4-byte slot nothing touches").
- **Spot it:** two calls in the arms of an if, a `b` with an empty delay slot after the first,
  and loads that PRE should have shared; or a hoisted constant that outranks values with more
  visible uses. Write the statements after the calls in each arm.

### A frame address computed after a block move (PAL func_001366A0, matched 2026-11-13)

PAL's DrawBinocucomScreen copies the panel's line record (0x110 bytes, at 0x408) into a local and cuts
the copy at the line being typed, walking `&p->lines[1].start` with p the copy's address.
Retail's p is `move s5,a2` in the delay slot of the block move's alignment test, a2 being the
move's destination (`addiu a2,sp,0x520`); written `TextLines* p = &lines; *p = self->lines;` the
move's destination is a copy of p (`addiu s0,sp,0x520 ... move a2,s0`), p has one reference more
and takes s0 in global-alloc, and shown, typed, text and total each sit one register off
(pal13-b, 2026-11-13, `-da` dumps):

- **Retail's copy is PRE's.** With the record copied first (`TextLines lines = self->lines;`)
  and `p = &lines` after, the expression `(plus fp 1312)` is computed twice: by the block move's
  copy_addr_to_reg and by p's set. The second is fully redundant; PRE deletes it and copies the
  first into the reaching register right after it (`PRE: redundant insn 784 (expression 72) in
  bb 50, reaching reg is 467`, `PRE/HOIST: end of bb 43, insn 1452, copying expression 72 to reg
  467`): `addiu a2,sp,0x520`, `move s5,a2`, retail's code and p's three references.
- **Only if the first CSE cannot fold p.** cse's paths end only at a CODE_LABEL or a
  NOTE_INSN_LOOP_END, and jump.c's first pass has already made the clamp before p
  (`if (!(shown < total)) shown = total;`) a conditional move, so p's set and the walk share a
  path: CSE folds the walk's base into the frame (`addiu a0,sp,0x538`, `lw v0,0x538(sp)`), p's
  set dies, and PRE has nothing to copy (299 lines differ). Written before the copy, p is behind
  the move's loop labels and stays a register, but it is then the move's source.
- **The path end.** A compiled-out assertion (`ASSERT`, include/debug_assert.h) after the
  reader calls and before the walk ends the first CSE's path with its loop notes and is EXACT;
  the same notes right after the copy or after the scroll's zero move the clamp's `movz` past
  the copy's tail (a scheduling barrier: 29 to 34 lines), after the text copy or after the
  walk's `i = 1` 2 lines. Retail's code holds no label there, so its source ended the path
  without code; no plain form tried does: the clamp as `>=`, `?:` or `<?` (jump.c converts the
  first two before CSE; `<?` is other code), p declared at three places after the copy, and the
  walk indexed through p (loop.c then ignores the loop, cse.md, "A break with a body").
- **Spot it:** a pointer set in a delay slot from a block move's destination register, before
  the move's loop: the pointer was taken after the move, and something ended CSE's path between
  it and its uses.
