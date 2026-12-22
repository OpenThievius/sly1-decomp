<!-- One of the toolchain notes; README.md is their index. -->
# The VU0 helpers

include/vu0.h holds the VU0 macro-mode sequences of the game's C (2026-11-07,
found on the pilot list of matching/docs/ASM_CLASSIFICATION.md's `inline` functions).
What retail shows, and what the compiler does:

- **The compiler allocates the vector registers.** Retail's $vf numbers change
  from function to function and its lqc2/sqc2 are scheduled among the other
  loads and stores: they are the compiler's, for `j` operands
  (`-mvu0-use-vf0-vf15`, above). So a helper is one `__asm__` with `j`
  operands holding only the arithmetic; the loads and stores are C.
- **Operands are 128-bit scalars.** A struct or union as a `j` input stops the
  compiler (internal errors in expr.c and function.c), and a float is not
  allowed in the class at all. The helpers take and return `u128`
  (`mode(TI)`); a vector in memory is read and written through `Vu0::Q`. A
  float goes in with qmtc2 from a GPR ("r", the compiler adds the mfc1) and
  comes out with qmfc2 to a GPR ("=r", the compiler adds the mtc1).
- **Stack stores nothing reads are vector locals.** A local of a vector type
  (Vec4, Mat3) lives on the stack, so a result assigned to it is stored
  there even when every use takes the register. Retail stores every float it
  turns into a vector that way: the C put it in a local first. A helper's
  result that is used directly is never stored.
- **Not volatile.** Retail moves loads, stores and other asm across the
  sequences; a volatile helper is a barrier and changes the order.
- **Register sharing.** A result may take an input's register ("=j", not
  "=&j"). Which input it takes follows the order of the inputs: the
  allocator ties the result to the first input that dies there. MulX lists
  the scale first (retail's result takes the scale's register when the scale
  dies there and the vector's otherwise), and Rotate's result is tied to its
  vector ("0"), which is what retail's registers show in all six matched uses.
  A register a sequence only writes (Dot's 1.0 in vaddw.x) is a second output.
- **Matrices by reference.** Rotate reads its rows where they are: retail
  forms the matrix's address once (`addiu v0, s0, 0xD0`) and loads the rows
  through it, which a helper taking three row values does not give.
- **The Q register.** Sqrt (vsqrt Q, a.x; vwaitq; vaddq.x) and DivX (vdiv
  Q, vf0w, s.x; vwaitq; vmulq.xyzw) are one asm each: nothing in retail is
  scheduled inside them. Dot and Sqrt stay two (Length calls both): retail
  puts loads between them (func_001EF768). DivX lists the scale first, as
  MulX does: the result takes the length's register when the length dies
  there (func_001C3B40, func_0018DE70 take the vector's).
- **A float from memory.** FromFloat's f32 operand is a pseudo the compiler
  loads into an FPR and moves with mfc1, even when its only use is the
  qmtc2, and so does a raw asm with the field as its operand. Retail loads
  such a float with lw (97 qmtc2 in retail take a register lw just loaded,
  against 35 lwc1 and mfc1, those with other uses of the float):
  FromFloatAt passes the float's bits, which the compiler loads with lw:
  as the qmtc2's own operand ("rV"), which reload loads into the register of
  an address that dies there, as retail does ("Reloads and stores").
- **A normalization with a fallback.** Retail's "the unit vector, or this
  one when shorter than 1e-4" loads the fallback before the test (lq, then
  qmtc2 on the fallback's path), and the result's address, when it is a
  store's, is formed before the test too: the fallback is an argument of a
  function (NormalizeOr) and the store's pointer an argument of Q, both
  copied into registers when inlined.
- **Not yet reproduced.** In func_0018DDD8, func_001C3C98 and func_001C3EB0
  retail moves a float into the VU (lw or div.s, mfc1, qmtc2, and the store
  to its local) early, before the length's square root or the loads after
  it, and keeps it in a register across a branch; here sched1 moves it after
  the VU work, which changes the allocation (matching/nonmatching/). A volatile
  FromFloat or one through a union changes matched functions. A boolean of a
  float comparison that retail sets with `li 1; bc1fl ...; move 0` is a
  variable assigned the comparison (func_001BC670, func_0013B778).

- **Weights are Scalars.** A float that scales a vector (a blend's 1 - t and t, a
  spring's k, damping and dt, Transform's w) is stored to a stack slot nothing reads,
  but not to a local of the function: two weights of one MulXSum share one slot (a
  third, of a MulAddX after it, too), the first stored first, and later locals reuse
  the slot. They are locals of calls that have ended: `Vu0::Scalar(f)` holds the
  store in a 16-byte local of its own. The same float twice is one qmtc2 and two
  stores (func_00143180). Transform takes w as a float and makes it a Scalar inside:
  retail allocates w's register after v's. FromFloat stays `"r"(f)`: reading the
  float's bits instead gives the `lw` retail has for a global but breaks
  func_001A35F0, whose weights are computed.
- **Rows as values when a product stores between rows.** MultiplyMatrices
  (func_00188668) and the three-row product store each result row between the
  sequences; rows read in place would be read again after each store, so retail's
  C had them in values first (Transform4, RotateRows, and MulTransposed loads b's
  rows, then a's, before its three sequences). Rotate and RotateTransposed read the
  matrix where it is (one address formed, rows loaded by the compiler).
- **Rotate or RotateRows.** Rotate's result is tied to the vector ("0"), as its six
  users show; RotateRows takes the rows as values and does not tie, so the result
  takes the first of r0, r1, r2, v that dies there (v's while the rows live on, row
  0's at the last row of a product: func_00116840 and the others the wave-2 workers
  found, func_001EBDD0, func_00128150, func_00128E88, func_00125138, func_001CCF98,
  func_001CDD98, func_001EA918, func_00144AA0).
- **The three-row product is three sequences.** `vmulaz/vmaddaz/vmaddz`, then x,
  then y (func_00189150, func_00128FD0) is one sequence per row of a's transpose
  times b; retail's z, x, y is the scheduler's order, and only y (the last) shares a
  register with an input, which three separate `__asm__` give and one does not.
- **The ten-instruction form is the inverse rotation.** `vmul.xyzw` of each row by
  v, `vmaxw.xyzw` of vf0 by its w (1.0 everywhere), then `vadday.x/vmaddz.x`,
  `vaddax.y/vmaddz.y`, `vaddax.z/vmaddy.z`: the dot of v with each row, that is v
  through the transpose (RotateTransposed). Its result is never tied ("=&j").
- **Return by value shows.** A function whose code returns its first argument in v0
  (`daddu v0, a0`) returns a struct by value: func_00188520
  (MultiplyByTransposedMatrix3x3) returns a 3x3 matrix, and its callers copy the
  returned temporary.

- **Two forms of the rotation.** Rotate ties its result to v; RotateXyz
  leaves it free, and the result then takes the register of the first input
  that dies, the rows before v. Retail has both: the rows of a product of two
  rotations (placed_object.cpp's MulRotation) and func_00125750's rotated
  position take a register Rotate's tie would not give, and Rotate untied
  breaks its other uses.
- **The cross product's operands.** Cross lists a before b; its result takes
  a's register when a dies there and b's when a lives on. A value loaded in
  another basic block cannot be tied (func_00157B88's spin, read before the
  branch that picks the arm, leaves the result to the arm).
- **vmove.xyzw is a copy, sometimes the C's.** A plain `u128 b = a;` survives
  only when the copy is made in one basic block and read in a later one
  (func_0014BB08's two vmoves match that way); within one block CSE folds it
  away, and retail's vmove there (func_00141D88, func_00141F48) is reproduced
  only by an asm copy helper, which is still to add (Vu0::Copy). The allocator
  also makes vmoves of its own for a value kept across a loop (func_001CAB10).
- **Address registers of Q.** Q returns a reference, so `Q(v) = x` stores
  through an address register; when the local is also passed by address
  after a call, CSE keeps that address in a callee-saved register, where
  retail forms it again for the call. Vu0::Set stores from the frame instead
  (func_001BC828).
- **Floats in memory.** Retail loads a float in memory straight into the GPR
  for qmtc2 (`lw`, func_001CAB10, func_001A31A0, func_001D9AC8), where FromFloat
  on a float gives lwc1 and mfc1. A FromFloat that passes the float's bits (a
  union) gives the lw but moves func_001BC828's computed float from v0 to v1,
  so the header keeps the float form; those three are near misses.
- **A loop's alignment reaches later functions.** func_001579B0's C first broke its file's
  build: the assembler padded func_00158F80's copy loop with three nops, 12 bytes on. It was
  the assembler's fragment breaks, which a `.p2align` anywhere before moves (the short-loop
  padding of "The assembler matters"); matching/tools/short_loops.py removes the effect.

- **The time argument.** In EABI a float argument goes in $f12 wherever it
  is in the list, but its place sets the order of evaluation: retail's mov.s
  before the pointer arguments of func_00125750's calls of the position and
  rotation methods (slots 34 and 35 of class 0x02) puts the time right after
  the object.

- **The two-term dot.** `vmul.xy` then `vaddy.x` (DotXY) is a dot of x and y; with
  a vector and itself and then Sqrt it is a length on the ground plane, retail's most
  common use (func_001A9868, the chest hunt manager's nearest-object searches, the gauge
  agent's goals).
- **A word stored from qmfc2.** Retail's `qmfc2` followed by `sw` of the word (a
  float stored as bits: func_00160EA0's plane distances, the camera's ground length)
  is ToBits, qmfc2 into a u32; ToFloat's f32 goes through mtc1 and swc1.
- **The compiler's own qmfc2.** A u128 converted to an integer in C (`(u32)v`, a
  u64, a u16) makes the compiler move the VU0 register itself with qmfc2, the same
  encoding as retail's `qmfc2.ni`, but the truncation always follows as code
  (`dsll32`/`dsra32`, or `andi`), never folded into the store; a union reads it back
  through memory (sqc2, then lw or lwc1). No plain C form gives qmfc2 then sw or mtc1.
  A u128 given to an asm as an `"r"` operand is moved the same way, with nothing
  after it: ToFloatFromGpr holds only the `mtc1`, the qmfc2 being the compiler's,
  which reorg puts in a branch's delay slot (an asm statement never goes there) and
  the compiler makes in each arm that meets at the conversion. It finished
  func_0014EB10 (the delay-slot near miss), func_0019BC40, func_0019CF68 and
  func_001D12F0, and matches func_0016D828. Every user of ToFloat but one matches
  with this form too; func_00187B60 takes other VU0 registers with it, so the two
  stay: ToFloat where retail keeps the value in its VU0 register up to the qmfc2.
- **A length's test reads it through ToFloatFromGpr.** Where retail's mtc1 follows the length's
  qmfc2 at once, or a load (a constant, a divisor, a fallback's address) comes before the qmfc2,
  the qmfc2 is the compiler's reload of an "r" operand, scheduled after the other insns of the
  block: ToFloatFromGpr, not ToFloat (2026-11-08: func_00189B18, func_00189C28 through
  NormalizeOr, func_001162D0, func_001268B8's second test, func_001A3008, func_001C9AF8). It
  changes nothing already matched: NormalizeOr reads its length so, and the full build still
  matches.
- **A callee's return type reaches the FPRs after the call.** A callee declared to return a
  float that retail ignores marks $f0 set at the call, so the first float constant after it
  takes $f1; declared void (as its other callers have it), the constant takes $f0
  (func_001D66A8, ComputeOscillatorDisplacement).
- **A u128 across a call is spilled by the compiler.** VU0 registers do not survive
  a call, so a u128 local live across one is stored with sqc2 and reloaded with
  lqc2 (func_00198570's position); a plain copy of a vector to a local instead
  compiles to lq and sq.
- **The view test.** `vmulax/vmadday/vmaddaz/vmsubax.xyzw` into ACC, four `vnop`
  and `cfc2 v0, $vi17` (PlaneSigns) are the distances of a point from the camera's
  four side planes (their normals the columns of the 3x4 matrix at Camera+0x50) less
  a radius, read as the MAC flags; `(flags ^ 0xF0) == 0` (xori, bnez: all four
  negative) is retail's test, where `== 0xF0` gives li, bne and a nop. The radius's
  `(1, 1, 1, 1)` is Ones (`vmaxw.xyzw r, vf0, vf0w`), a separate asm because retail
  schedules it apart. The test is IsSphereInCameraView (func_00146038), inlined in
  ten more functions: func_001A0758 is matched; func_00125C90, func_00126270,
  func_00134B48, func_001358D0, func_0013AD80, func_0018F9D8, func_0019F620,
  func_001A3250, func_001AFBB0 and func_001F4AE0 have it. The assembler wants
  `$vi17`, written so, not an operand.
- **Weighted sums.** MulXSum3 and MulXSum4 (`vmulax`, `vmaddax` once or twice,
  `vmaddx`) weight three or four vectors by Scalars and list the first weight first,
  as MulXSum: retail's result takes its register (func_00130540, func_001D4698).
  MulAddX2 (`vadda` with vf0, `vmaddax`, `vmaddx`) adds two weighted vectors to a,
  its inputs in their own order (a, b, s, c, t). A weight read from memory is
  ScalarAt: FromFloatAt into Scalar's slot, the lw retail has (func_00198BD8's two,
  func_001D4698's speed).
- **MulAddX2's result takes a's register.** Retail gives the sum a's register
  wherever a is loaded in the block for it (func_001BBEB8, func_0017E3C8,
  func_001C54D0, func_001CEB18) and c's in func_00198BD8, whose a and b come from
  earlier blocks: the local allocator ties the result to the first input that is
  local to the block and dies there, so one order, a first, gives both (the header
  had c first, for func_00198BD8 alone). Where a's register still differs, the
  cause was around it, not in the helper: in func_001BBEB8 the next statement's
  `vel[i]` reload, right after the store, is allocated before the sum (shorter
  life) and takes vf2; the allocator's widened lifetimes (`fake_birth`) then keep
  the sum, whose life ends just before, out of vf2, and b takes it instead. Retail's
  order there is the reload, then the weight's store, then `acc[i]`: the operands
  of `MulAddX(vel[i], acc[i], Scalar(dt))` named in that order. In func_0017E3C8
  the registers came from the second weight's load instead (ScalarAtCall, see "A
  weight's address hoisted out of the loop"), with every argument inline. A tie ("+j" or "0") on a instead raises
  a's priority (its references doubled) above b's and swaps their registers.
- **A word stored from a reload.** StoreX(dst, a) is `sw` of a vector's low word
  with the vector as an `"r"` operand: the qmfc2 to the GPR is the compiler's, a
  reload, whose GPR is chosen after every pseudo has its register. ToBits' result is
  a pseudo of its own, which the local allocator gives the first free GPR (v0) before
  the loop's pointers have theirs. Retail's func_001DAA18 (qmfc2 a1 after its loop
  pointers in v0, v1, a0), func_0013B828 and func_00137FB0 store this way; ToFloat
  there gives retail's registers through the same reload (its f32 pseudo prefers an
  FPR), but then mtc1 and swc1. ToBits stays where retail's qmfc2 takes a register
  the local allocator gives (func_00160EA0's plane distances, the camera's ground
  lengths, func_001BBEB8's face distances: five matched uses).

- **Through the GPRs, "r" operands.** Where retail handles a vector or floats in
  GPRs (qmfc2 or lq, mfc1, the MMI pextlw/pextuw/pcpyld/pcpyud/prot3w, sq or qmtc2),
  the helper holds only the MMI instructions and takes and gives "r" operands: the
  compiler makes the moves, keeps one GPR copy for several reads, stores with sq
  where the value goes straight to memory and moves it to VU0 with qmtc2 where it is
  used there (wave 4, func_00141690 and func_00174E20 against func_00144AA0).
- **A float out of a GPR is a reload.** ToFloatY (prot3w) and ToFloatZ (pextuw
  r, $zero, a) give their float as "=r", so the mtc1 to an FPR is a reload, put in a
  GPR the values live there leave free: func_001B9940's a0, where an f32 or u128
  result of the caller's (local-alloc'd before the values across the branches) takes
  v0. x is ToFloatFromGpr of the same GPR copy. The lane tests of retail's zero checks
  (SetColliderVelocity, SetColliderSpin, MoveDriftingEffect,
  ApplyColliderPendingImpulse) are a boolean set with `li 1; bc1tl`, as before.
- **Three floats are one sequence.** FromFloats is mfc1 x3 with pextlw and pcpyld in
  one asm, the floats as "f" operands: separate mfc1s are hoisted by sched1 and change
  the FPRs the floats take (func_00144AA0). Its result has a slot of its own (two
  stores in retail: the caller's local and the slot; func_00184B58, func_001C41A0).
  Its w is z's sign extension.
- **The splat turns its input in place.** All ten of retail's splats are `pextlw t,
  t, t; pextlw r, t, t` right after the compiler's mfc1 into t, r being t or another
  GPR: Splat's first pextlw writes its "r" input's register (the float's GPR copy,
  which dies there). It has no slot: retail stores it once, where the C put it.
- **The 3x3 transpose is two sequences.** func_00188B48 (near miss) does
  pextlw/pextuw of rows 0, 1 and of row 2 with $zero, then pcpyld/pcpyud/pcpyld; retail
  schedules the -1.0's lui/mtc1 between the two, and one asm per instruction is
  scheduled otherwise. Vu0::Transpose holds the two.
- **A constant moves to the second operand of min.s and max.s.** fold puts the
  constant of `c >? x` second, so retail's `max.s f1, f21, f1` (the constant first,
  the result in x's register) comes from a float variable holding it, and the value
  assigned before (`score = x - r; score = eps >? score`, func_00181ED0).
  Between two values, retail's operand order and result register come from an inline
  function: func_001A6788's `min.s f1, f0, f1` (the speed, then the maximum, into the
  maximum's register) is `MinF(speed, max)` returning `a <? b`, and func_001A48C0's pose counts
  (poseA loaded first, `max.s` with poseB first, into poseB's register) are `MaxF(a, b)`
  returning `b >? a`; neither order of a bare `<?` or `>?` gives them (night-close6, 2026-11-08).
- **A literal is the function's own.** A float a function reads from .rodata (FLT_MAX)
  is the literal its C writes, emitted after the function's earlier literals: a
  defined `extern const` there is folded into a second copy, which in a whole file
  grows its .rodata past the next file's (the link failed on func_00141690). The
  definition or INCLUDE_RODATA line goes when the function becomes C (func_00141690,
  func_0019E220, func_001C41A0, func_00181ED0).
- **Inline locals and later locals share slots.** A local declared after a block or an
  inline function call ended reuses its slot (func_0019F620's scale over the view
  test's Scalar, func_001DF700's message over its direction), where locals declared
  first come first in the frame.
- **The copy within a block.** Vu0::Copy (vmove.xyzw) gives retail's vmove in
  func_00141D88's loop (the length taken of the copy, the division of the original),
  but in func_00141D88 retail's store and length use the copy where NormalizeOr's one
  vector is used for both. func_001CB3D0 matches with it: the difference kept, its Copy
  stored and dotted in case 0, the original dotted in case 1 (retail's vmove vf3, vf2).
- **A constant hoisted out of a loop in retail's order.** loop.c moves a loop's constants in
  the order it finds them; where retail's order differs (func_001821B0: 1728.0 before 16.0),
  the one that comes first is a named local inside the loop body.

- **A length compared is ToFloatFromGpr.** Where retail's `mtc1` of a length (or a squared
  distance) comes straight after its `qmfc2`, before an unrelated store or load that ours puts
  between them, the qmfc2 is the compiler's: ToFloatFromGpr, and NormalizeOrMoved for the
  normalization with a fallback (func_001C96D8, func_00189C28, func_001ED908, func_0012FB68,
  func_001A9AE8, 2026-11-08). In func_00187A88 it gives the order but moves the VU0 registers;
  there both moves are one sequence, Vu0::ToFloatFused (qmfc2 and mtc1 through a GPR the
  compiler picks), which keeps the stack store sched2 would otherwise put between them out.
- **A float's place in a prototype.** The curves' slot 0 takes its floats before the out
  pointers (PositionCurveEvaluateFn after the mode, ScalarCurveEvaluateFn right after the owner): their
  callers set $f12 and $f13 before those argument registers (func_0011FC90, func_0011F6B0,
  func_001A95D0's time third), and every matched caller keeps its bytes.

- **Wave 6 findings (night-vumid2, 2026-11-08).** (1) A float read from a vector's lane for a
  compare and then again after the arms (func_0017D248's `b.x`) is `x = b.x` written *after* the
  arm's other statements in each arm: assigned first, the allocator gives it f1 where retail has
  f0. (2) The idiom `lq v0,0(sp); qmtc2 v0,vf3` of a vector stored by pieces and then normalized
  (func_0017D248, func_001E31F0) is the vector as a `Vu0::Vec` value (`Vec::Of(a)`, Length, DivX,
  ToFloat); a plain u128 or Q(a) read gives lqc2. The normalization's length survives the if in
  a VU0 register only with ToFloat (the compiler's own qmfc2 of ToFloatFromGpr is shared and the
  length is moved back with qmtc2). (3) A loop of `Vec` values (func_001BC978, func_001CC490) is big
  enough for loop.c to leave its row address and list index alone; the same loop of u128 values
  gets them reduced to induction variables. (4) A walk's `GliderListFrame`-style
  frame shares the slot of a vector declared in the first arm of the function (declare that
  vector inside the arm), and the outputs of a call declared after the weights' statement share
  the weights' slot. (5) A callee that takes a float and a flag is declared float first when
  retail sets $f12 before the flag. (6) The rotation curves' slot 1 is the angles of the same
  evaluation (the kind 2 blend calls it), not a second evaluation: RotationCurveGetAnglesFn.
  Still open: the `lw X,0(X)` (the weight's bits loaded into the dying pointer's register)
  before a qmtc2, which eleven unmatched functions have and no C form here gives
  (func_00120700, func_00120470, func_00122DE0 and eight more).

- **Untouched pass (night-untouched, 2026-11-08).** (1) A failure path that two tests share,
  written once with a goto, lets CSE follow the first test's skip into the code after it and keep
  an index product there; written twice (cross-jumping merges the copies after allocation), the
  index is computed afresh as retail does (func_00203FD0's slot offset). (2) One variable for a
  list node and for an attachment read elsewhere in the function gives retail's single saved
  register for both (func_0012EBD8); one record pointer shared by three loops likewise
  (func_00177990). (3) `n < sizeof(recs) / sizeof(recs[0])` is retail's sltiu bound of a signed
  count. (4) Both stores to a vector local through Vu0::Set keep its address out of loop.c's
  invariants, so a call forms it afresh (addiu) instead of taking a matrix local's hoisted copy
  at the same offset (func_0013D278). (5) A helper that reads its vector through a pointer twice
  gives retail's reload after a Scalar store for a buffer entry and its vmove copy for a stack
  local (func_00154370's AddLimited). (6) The runtime's swap macro (do-while) is what its heap
  sort's loops need; a plain block of the same statements is not (func_001FF1E0).

- **Size pass (night-size2, 2026-11-08).** (1) A product's second matrix read by index through a
  pointer to its rows (`const u128* q = (const u128*)&b; ... q[1]`) keeps that pointer a register of
  its own: retail's `lqc2 0xD0(s0); addiu v0, s0, 0xD0; lqc2 0x10(v0); lqc2 0x20(v0)`, each row
  after the stores of the row before. Through `Vu0::Q(b.r[i])` the row's address is the
  reference parameter of an inline function, a pseudo whose `(plus p 16)` CSE folds into the
  object's offset (`fold_rtx`); an address written in the load itself stays as it is
  (`find_best_addr` keeps an equal-cost address), and only the first row, `(mem p)`, takes the
  object's offset. mul_rotation.h's MulRotationRowsIndexed, MulRotationRowsXIndexed and
  MulRotationIntoRot (the result written through the object, `o->rot = r`, where a `Mat3*` to
  the matrix stores through a register of its own) matched func_001225D0, func_001EBDD0,
  func_001A11C0, func_00125440 and func_001B8148; seventeen retail functions have the pattern.
  (2) A vector added in place and then scaled (func_001B8148's spin) is read again from memory
  for the scale when the sum is a struct store (`*(Vu0::Vec*)&v = Vu0::Add(...)`); a `Q()` store
  keeps the first read. (3) A struct whose inline member clears it (`Clear()` calling FillMemory
  on `this`) gives retail's address formed again at each use, where `= {}` or a plain array keeps
  it in a saved register (func_001E2438). (4) A field read as ld then `dsll 8; dsra32; andi 3` is
  an int bit-field read into a local (placed_object.h's visibilityMaskMode, func_00125138); `== 2` on the
  field itself folds into a mask compare. (5) A float constant used across calls that retail
  holds in a saved FPR from a join block on is a local assigned in that block (func_001BC0E0);
  assigned at the top, the constant is propagated into each use. (6) With func_001BC0E0's C
  (EXACT alone), our assembler padded StartSoundEffect's copy loop with five nops in the whole
  file's build; the cause was its fragment breaks, not the code, and matching/tools/short_loops.py now
  pads short loops as the original did (see "The assembler matters"): file_1B7968.cpp (now collider.cpp
  and sound_system.cpp) places.

The sequences still without a helper: a float stored as a quadword (func_00191AC8,
func_00118CF0: mfc1 once into a saved GPR, then per use a copy (`daddu`) and sq,
read back with lqc2; an asm `sq` of an "r" float gives the sq straight from the saved
GPR, without the copy; func_00191AC8's is now `Vu0::ScalarGprMove`, a move between GPRs
of an "r" float, that function's own helper). The rest have helpers: the Q-register forms (Sqrt, DivX,
Length, NormalizeOr), the matrix forms (Transform, Transform4, RotateRows and
RotateXyz, RotateTransposed, MulTransposed, Transpose), the weighted sums (MulXSum,
MulXSum3, MulXSum4, MulAddX, MulAddX2), the dots (Dot, DotXY), the view test
(PlaneSigns, Ones), the cross product, Min and Max, the copy (Copy), and the GPR forms
(ToFloatFromGpr, ToFloatViaBits, ToFloatY, ToFloatZ, FromFloats, Splat, ToBits, StoreX). The assembler takes
`vsqrt` (the disassembler prints it as a `.word`).

### A microprogram's interface (vcallms)

func_0013A498 and func_00185150 start VU0 microprograms with `vcallms`, which reads fixed
registers ($vf21..$vf31, $vi2..$vi4) that the compiler, allocating only $vf1..$vf15, cannot
pick. include/vu0.h has one-instruction helpers on named registers, as templates on the
register number (the assembler takes `$vf%1` from an "i" operand): LoadVf<N> (lqc2),
MoveToVi<N> (ctc2.ni), ReadViWait<N> (cfc2.i; ReadViWait<0> is the game's wait) and
CallMs<addr> (vcallms). All are volatile with a "memory" clobber, so they keep their order with each
other and with the loads and stores around them. The C around them sets and reads the registers in
retail's order. A float the caller passes in a GPR with a 128-bit `por` is a u128 parameter
(ToFloatFromGpr reads it). Both functions matched on 2026-11-12, after the
maintainer allowed an interface used by one function: func_0013A498 with an interface of its
own ("func_0013A498 matched" below), func_00185150 with LoadVf, ReadViWait, MoveToVi and CallMs
and one statement for its set-up block ("func_00185150 matched" below). The helpers neither
function uses any more (StoreVf, MoveToVf, MoveToViWait, ReadVi and VuNop) were removed from
include/vu0.h on 2026-11-13, as was ScalarInGprReg, which nothing used.

### func_00185150's vi block was one non-volatile asm (2026-11-10)

Two of func_00185150's last differences come from the volatility of its four one-instruction
helpers (ctc2.i $vi3, ctc2.ni $vi4, cfc2.ni $vi2, vnop), and both point to one asm statement with
an output, which GCC does not make volatile (stmt.c makes an asm volatile only when it is declared
so or has no outputs):

- **sched1's dependents.** A volatile asm is a full barrier (haifa-sched.c, ASM_OPERANDS with
  MEM_VOLATILE_P), so the three field loads retail has before ctc2.i must be read before it. With
  separate asms the count's load has three forward dependents (its own ctc2.ni through flow's
  LOG_LINK, the ctc2.i barrier, the block's jump) against two for fE's and kind's, and
  rank_for_schedule, after equal priority and weight, prefers more dependents: count comes first
  in every source order (matching/tools/permute.py tried all six). Only an asm that consumes fE and count
  together ties them, and INSN_LUID then gives retail's fE, count, kind.
- **reorg's redundant insn.** resource_conflicts_p counts any insn with `volatil` set as a
  conflict, so redundant_insn never looks back across a volatile asm. The join's `t7 = i + 1`
  (PRE's copy at the switch's end) is then not redundant with the identical insn in the earlier
  bnez's delay slot: the default arm's `b` takes a copy, and fill_eager_delay_slots lets the case-0
  `beqz` steal it (steal_delay_list_from_fallthrough). Retail's two empty slots need no volatile
  insn between that bnez and the b.

With `__asm__("ctc2.i %1,$vi3; ctc2.ni %2,$vi4; cfc2.ni %0,$vi2; vnop" : "=r"(mask) : "r"(fE),
"r"(count))` and a plain `switch (grp->kind)` (the kind's load is then free to move up), both match
(matching/build/swarm/w11-185150/h4.cpp, scratch only). What is left is a global-alloc tie: three fewer loop
insns than the separate asms move the light table's address (3 refs over a 134-insn life, doubled by
its REG_EQUAL constant) ahead of the out-count pointer (2 refs over 90). A four-instruction asm used
by one function is not a project helper (matching/AGENTS.md), so the near miss keeps the separate helpers
until that is decided.

### func_0013A498's loads and stores were not asms (2026-11-10)

func_0013A498 shows the same thing for the loads and stores around its vcallms, more strongly:

- **The entry test.** jump.c copies the loop's `i < count` before the loop, and CSE replaces i by
  `kept`, the canonical register of the constant 0 (cse.c make_regs_eqv: the pseudo that lives
  longest beyond the block heads the class, whichever is set first). combine folds the
  `slt kept,count` with kept's `= 0` into retail's `blez count` only when no volatile insn lies
  between them (can_combine_p), so `kept = 0` written just before the loop, after the last helper,
  gives retail's size (384 bytes); written above the helpers, the slt and its beqz stay (392).
- **The barriers.** LoadVf (and MoveToVf, when it existed) has no outputs, which stmt.c always makes volatile, and a
  volatile asm is a full barrier in sched1 and sched2. Retail moves across its lqc2s and sqc2s:
  `sw t2,0(sp)` (the mode parameter's spill, emitted at its copy at the top) comes after the four
  matrix lqc2s, `move v0,a0` (the return) before the sqc2 of $vf26, and the else arm computes both
  addresses before both sqc2s. Only vcallms and the cfc2.i wait are barriers in retail.
- **Scratch evidence.** File-scope register variables for $vf21..$vf31 (`register u128 vf25
  asm("vf25");`, SN's spelling, no `$`) with plain assignments (`vf25 = *(u128*)rb;`,
  `*(u128*)ra = vf26;`) give retail's loop body exactly: j in s8, the iterators, the else arm's
  order and the branch's filled delay slot (matching/build/swarm/w13-13A498/x.cpp). Left are the
  prologue's order and kept's register: with kept's `= 0` before the vcallms the test is `slt`
  again, and after it kept's life is short enough for a saved register (retail: a0, caller-saved).
  Register variables are register pins, which matching/AGENTS.md forbids, so the near miss keeps the
  helpers until the user decides.
- **No order of the helpers reaches retail (2026-11-10, w15).** The vector registers are already
  retail's ($vf21..$vf31 are named by the helpers; the near miss's VU0 numbers all match), so the
  usual levers (Vec values against u128, local-alloc's quantity order, fresh variables) have
  nothing to act on: what differs is the GPRs and the order, both from the barriers. Two of
  retail's insns prove that no source order of volatile helpers gives it. Its `qmtc2 a1,$vf27`
  is the first insn after the frame's `addiu sp`, ahead of every register save, and its
  `sw t3,4(sp)` and `sw t2,0(sp)` (reload's spills of ra and mode, emitted at the parameter
  copies, which expand puts before the first statement) come after lqc2s. A volatile asm depends
  on every earlier insn and every later insn on it (haifa-sched.c, ASM_OPERANDS with
  MEM_VOLATILE_P: all registers' uses and sets, and flush_pending_lists), and an asm with no
  outputs is volatile whatever it is declared (stmt.c), so the parameter copies and the saves
  stay above the first helper in any source. Every fixed-register helper in include/vu0.h has
  no output or is volatile, and the "j" helpers only reach $vf1..$vf15: only a new non-volatile
  form (an asm with an output, or the compiler's own moves into a register variable) can match.
- **The register variables do not match either.** Re-scored in the w15 worktree,
  matching/build/swarm/w13-13A498/x.cpp (and x1..x5) differ in 43 lines, not EXACT: the prologue order
  (retail's qmtc2 before the saves; ours after `lui`, `swc1 $f21`), the entry test (`slt a2,t1`
  and `beqz`, kept's `= 0` before the vcallms) and kept in a2 where retail has a0. So the
  entry test is a second open point under any interface: retail sets kept (`move a0,zero`)
  before the vcallms, which is volatile in every form (no outputs), and still has the folded
  `blez`, which combine gives only with no volatile insn between kept's set and the test
  (can_combine_p). Tried with the helpers: kept's `= 0` at the top gives the slt back (392
  bytes, 96 differing lines); `if (count > 0)` around a do-while makes loop.c count up (100).

### func_0013A498 matched: local register variables named by the vcallms (2026-11-12, w40-fd)

The maintainer decided on 2026-11-12 that these two functions may have an interface used by one
function, in a form their programmer plausibly wrote. func_0013A498 is EXACT (US and PAL) with
`Vu0::ParticleFilter` (include/vu0.h), and each step to it was a prediction from the dumps:

- **A local register variable must be an operand.** `register u128 vf28 asm("vf28") = ...;`
  inside the function is a local register variable: flow deletes its set as dead unless a later
  insn uses the register. With the w13 scratch's assignments on local variables and the old
  `CallMs` (no operands) every load but vf25's and vf26's disappears. Named as `"j"` inputs of
  the vcallms asm they stay, and `"j"` accepts every one of $vf21..$vf31 as a hard register,
  $vf31 too (it is outside `-mvu0-use-vf0-vf30`'s allocatable set, which does not matter for a
  register the source names). The loads are then movti insns, free to move: 27 differing lines
  against the helpers' 73, with the folded `blez` (no volatile insn before the first vcallms).
- **All nine inputs at both calls.** Retail's first block needs sched1 to issue the four matrix
  loads before the copy of the mode parameter (reload's `sw t2,0(sp)` comes after them: a load
  and a later store never swap in sched2) and vf26's load after it. A load into a register that
  is live at the end of the block and set once in the function has its priority raised when it
  becomes ready (haifa-sched.c, adjust_priority's birthing rule; matching/tools/sched1.py replays it), so
  the rows rise above the parameter copies only if $vf28..$vf31 are live out of the block: the
  loop's vcallms must name them too. With two inputs there ($vf24, $vf23, the two it reloads)
  the rows are dead after the first call and stay behind the copies; with all nine, and the
  registers set in descending order (rows 0 to 3 into $vf31..$vf28, the scale, the two bounds,
  the particle's two vectors), the block is retail's, the order `vf28, vf31, vf30, vf29` included
  (the last row's load ends the matrix pointer's life, so its register weight puts it first).
  The dropped count then takes a0, freed by that load. An asm takes at most ten operands, so
  the two results cannot be outputs of the same vcallms.
- **Helpers with the variables inside.** A helper that takes the vectors by value and declares
  the register variables itself (`Start`, `Next`) gives the same RTL as assignments in the
  function: combine folds each argument's load into the copy to the hard register, at the
  copy's place, so the loads come out in the helper's declaration order. `Next` declares the
  seven registers it does not set, only to name them as inputs. A helper that takes them by
  value with no register variable of its own (`"j"(a)` on a parameter) is not an interface at
  all: the compiler loads the vectors into $vf1 and $vf2.
- **The wait has no output.** After the wait the else arm computes two addresses, retail's in v0
  then v1. `Vu0::ReadViWait<0>` makes its unused result a pseudo of that block, the block's
  third quantity; local-alloc sorts three quantities by hand (local-alloc.c: quantities 0, 1
  and 2 compared by number whatever was exchanged), the wait's goes first and takes v0, and the
  first address, whose life is tried one insn wider, gets v1. Retail's allocation has no such
  quantity: either the read went to a variable of the function (global-alloc then gives it v0
  after local-alloc; EXACT in scratch with the asm written in the function, c3) or the
  statement names v0 itself and declares nothing (`cfc2.i $2, $vi0`, EXACT, c4). A declared
  clobber of `$2`, or a register variable for v0, makes v0 live at the wait and gives v1 again.
  An output through a reference parameter puts the variable in memory. `ParticleFilter::Wait`
  is the second form, the only one a helper can have.

Scratch: matching/build/swarm/w40-fd/ in the g1 worktree (a2: two inputs; b2: nine inputs; c3, c4, c5: the
wait; d1: by-value helper; x1: the landed form).

### func_00185150 matched: the radius is the third parameter (2026-11-12, w40-fd)

With the set-up block as one statement (`Vu0::NextLightGroup`, the form of "func_00185150's vi
block was one non-volatile asm" above, allowed by the same decision) what was left was the
global-alloc tie between the light table's address and the out-count pointer (s5/s6). Its
numbers, from the `.lreg` dump and matching/tools/globalalloc.py:

- The table's address (set before the loop by loop.c, one use in it) has 3 references over 67
  insns, doubled to 134 by update_equiv_regs for its REG_EQUIV constant: priority 3/134.
  outCount (its parameter copy and the store after the loop) has 2 over 90: 2/90, just below.
  An insn inside the loop adds 2 to the first and 1 to the second, so the loop needs two more
  (a tie, which the lower pseudo wins) or outCount's life one insn fewer outside the table's.
- outCount's life starts at its parameter copy in the first block. sched1 issues that block's
  alu insns two a cycle in LUID order behind the float load and the 0.0 (both priority 6), and
  the parameter copies come in the order the parameters are declared. With `f32 radius`
  declared last, its copy (`$f12` to a pseudo that gets `$f12`: no code) follows outCount's.
  Declared before it, the copy takes a slot ahead of outCount's, which then also falls behind
  the float compare: its life starts two insns later.
- So the radius is not the last parameter: `(world, center, radius, skipMask, maxLights,
  flagged, outCount, out)`. A float parameter takes `$f12` wherever it is declared, so the
  callers' code is the same, and their declarations (placed_object_model.cpp, game_progress.cpp)
  already had it third, after the center it belongs with. outCount is then 2 references over
  88 insns (priority 227 against 223) and the function is EXACT, US and PAL.
- The four one-instruction helpers with the new signature still differ in the two places the
  section above explains (the count's load first, the join's addiu in the case-0 delay slot):
  the one statement is needed.

A parameter's place in the signature is invisible in the callers when it is the only float
(or the only one of its register class) and worth trying where an allocation is one insn of
life from retail's: it moves the parameter copies' LUIDs in the first block.

### New microprogram helpers fail the recurrence rule (2026-11-10, w16)

New VU0 helpers are allowed when they fit matching/AGENTS.md ("Plain C++": one instruction or one short
sequence the compiler cannot emit, recurring across retail's functions, once in include/vu0.h).
Neither near miss above can use one:

- **Only two functions in retail touch the microprogram interface.** In matching/asm/us/text.s every
  `vcallms` and every reference to $vf16..$vf31 is in func_0013A498 (18) or func_00185150 (3);
  in matching/asm/eu/text.s, in their PAL copies func_0013A798 and func_001857B0. The only writes of
  $vi3 and $vi4 anywhere are func_00185150's (0x185224, 0x185228; PAL 0x185884, 0x185888), and
  `vcallms 0x60`, `vcallms 0x168` and `vcallms 0x10` each occur in one function. The other
  control-register reads in retail are a different sequence: four `vnop` then `cfc2.ni $v0,$vi17`
  (func_00125C90, func_00126270 twice, func_00134B48, func_001358D0, func_0013AD80,
  func_00146038, func_0018F9D8, func_0019F620, func_001A0758, func_001A3250, func_001AFBB0,
  func_001F4AE0), and func_002018E8/func_00201988's $vi28/$vi29 (library). So func_00185150's
  `ctc2.i $vi3; ctc2.ni $vi4; cfc2.ni $vi2; vnop` block and func_0013A498's `lqc2 $vf24; lqc2
  $vf23; vcallms 0x10` are each one function's code: a helper for either would reproduce that
  function, which the rules forbid. func_00185150 keeps its four one-instruction helpers (and
  the one-asm form was not EXACT either: matching/build/swarm/w11-185150/h4.cpp left a global-alloc tie).
- **func_0013A498's loads cannot be non-volatile.** Retail's prologue (`qmtc2.ni a1,$vf27` ahead
  of the saves, the parameter spills after lqc2s) needs its loads into $vf23..$vf31 to be free
  moves. An asm with no outputs is always volatile (stmt.c), no output constraint reaches
  $vf16..$vf31 (they are fixed under -mvu0-use-vf0-vf15; "j" allocates $vf1..$vf15), and a GPR
  or memory output added to a load would be an output written only to steer the compiler. Only
  the stores have a natural non-volatile form, a memory output (`__asm__("sqc2 $vf%1, %0" :
  "=m"(*(u128*)p) : "i"(N))`): in scratch (matching/build/swarm/w16-185150/nvstore.cpp) it moves the else
  arm's address adds and the return's `move` as retail has them, 66 differing lines against 73,
  but the prologue and the entry test are unchanged, so it is not landed. Retail's form is the
  compiler's own moves into fixed registers, i.e. register variables, which stay a user decision.

### A GPR operand that leaves the class to the producer (2026-11-10, w20)

The wall of func_00186230 ("A compiler's qmfc2 of a VU0 product", sched1.md) was regclass's.
Read from regclass.c of GCC 2.95.3 and the `.lreg` dumps, with the movti_internal constraints
from the compiler binary's strings (`=d,j,j,d,...` / `d,j,d,j,...`: every register pair of GR
and VU, with no `?` or `*`):

- **What decides the class.** record_reg_classes gives each pseudo operand, per class, the
  cost `may_move_cost[class][operand's class]`, for outputs and inputs alike, and adds the
  costs of the insns that mention the pseudo; ties go to the union (`reg_class_subunion`). A
  dot product set by Dot's `"=j"` costs one VU-to-GR move as a GPR; read by ToFloatFromGpr's
  `"r"` it costs the same move as a VU0 register. The two tie, regclass picks TI_REGS, and the
  allocators put the product in a GPR (v0): the asm's output then goes to reload's VU0
  register, chosen after every VU0 pseudo has its own, and the qmfc2 is that output reload.
  The second pass (`alt_cost += may_move_cost[prefclass][...]`) shifts every class of a
  single-alternative insn alike, so it cannot break the tie, and a movti copy is neutral
  (all four GR/VU pairs are alternatives at no cost), as is a store (sqc2 or sq).
- **Retail's form.** In each near miss retail has the product where the local allocator puts
  a VU0 pseudo (vf1 ahead of the 1.0 and the other values in func_00186230, vf2/vf8 globally
  in func_00130748) and a qmfc2 that is reload's input reload of a `"r"` operand: unit vu0 in
  sched2 (so a ready sqc2 waits a cycle) and a GPR from reload's rotation (v0, v1, v1, v0 over
  func_00130748's four conversions). That needs the product's GR cost above its VU cost with
  nothing in the code to show for it. No hidden reference fits: the code after regclass is
  retail's but for no-op moves (neutral) and loop notes (`do { } while (0)` around the dot
  weights it by 4 but makes a sched barrier: the 0.0001 load no longer moves above the dot).
- **The operand that adds no preference.** `"*r"`: '*' makes regclass skip the next letter
  (`case '*': p++`), so the operand has no class there (`classes[i] == NO_REGS`: the
  alternative fails and the insn adds the same cost to every class), while reload still reads
  it as `"r"`. The product's one preference is then its `"=j"` set: VU_REGS, placed by the
  local allocator, and reload loads the GPR with its own qmfc2. `"r#j"` (`#`: letters for
  preferences only) does the same; the mips16 class `"e"` ({v0, v1}) gives VU_REGS too but
  makes v0 and v1 spill registers, which moves the round robin and evicts a pseudo from v0 in
  func_00130748. GCC's manual gives '*' exactly this use ("ignored when choosing register
  preferences").
- **Applied to the shared helpers.** ToFloatFromGpr's and StoreX's operand is now `"*r"`. With
  that alone the US build changed in one function, func_00187D08 (IntersectSegmentWithSphere),
  whose two ToFloatViaBits were standing in for this form: all three of its conversions as
  ToFloatFromGpr are EXACT. Every other user of the two helpers builds the same (most read a
  length that DivX also reads as `"j"`, NormalizeOr's, which was VU_REGS already). The whole
  asm's alternative fails in regclass, so the float output gets no FP preference from it
  either; its other uses decide, and none changed.
  Landed with it: func_00186230 and func_00186320 (ToFloatFromGpr for ToFloatFused),
  func_00130748 (ToFloatFromGpr at NormalizeAxis's return), func_001D4348 (ToFloatFromGpr for the
  two ToFloatViaBits), func_001CEB18 (the squared distance), func_001BC978 (roSq), and
  func_001EDA80 unchanged (StoreX's product now ranks first, vf1 with the 1.0 in vf2). Every
  conversion of func_00186230, func_00186320, func_001BC978 and func_001D4348 as ToFloatFromGpr
  is EXACT too, so the forms ToFloatFused and ToFloatViaBits stood in for were this one.
- **The quadratic heads too.** func_00141D88 and func_00141F48 ("The quadratic's head",
  sched1.md: 216 and 64 conversion mixes tried, none EXACT) are EXACT with all three of their
  head's dots as ToFloatFromGpr: each product is a VU0 pseudo, which gives retail's vf3/vf5 for the
  third dot without the priority change the earlier notes looked for. func_00142278 is closest
  with its four conversions as ToFloatFromGpr (13 lines: the side test's product and 1.0 in each
  other's VU0 register). func_00125C90's one line is a call argument read from memory, another
  matter.
- **Spotting it.** Retail's qmfc2 reads a VU0 register the local allocator would give a pseudo
  (low, ahead of the values born after it), its GPR is reload's (v0, v1 in rotation), and sched2
  holds a ready sqc2 or lqc2 for it (unit vu0): ToFloatFromGpr. A product in a reload register
  after every other VU0 value is still ToFloatFromGpr's: another `"r"` read (ToFloatY,
  ToFloatZ, a call argument) makes it TI_REGS.

### A weight kept in a saved GPR with a per-iteration copy to a spilled Vec (func_00191AC8, matched)

- Matched on 2026-11-13 (w50-g). The float is the operand of a move between GPRs
  (`Vu0::ScalarGprMove`; with the slot `Vu0::ScalarGprMoveSlot`), written where the matrix is scaled,
  after the call that builds it, and again for the division after the loop. Why that gives the
  mfc1 once and a move per iteration: matching/docs/toolchain/loops.md, "An asm kept in its loop", and
  reloads-and-stores.md, "A SUBREG of a 128-bit register". The two helpers are this function's
  alone (matching/AGENTS.md's named exception). The notes below are the earlier attempts.

- Retail holds the loop's scale as `mfc1 s6` (one saved register, frame 512) and copies it each
  iteration into the slot at 304, from which the rows' `vmulx` operands, the k2 copy and the
  vector after the loop are loaded. Forms that make the Vec itself the mfc1 output
  (`k.q = ScalarInGprReg(scale)` in the loop; the helper, `mfc1` with no slot, is since removed) lose to loop.c, which moves the invariant set and
  with it the Vec out of the loop: k is then a VU0 pseudo spilled at a different slot.
- Making the GPR value a variable of its own, `u128 kg = ScalarInGprReg(scale);` before the loop,
  and copying it per iteration, `k.q = kg;` (k declared before the loop, used after it), keeps
  kg in a saved GPR (3 refs, TI_REGS), leaves k in memory (global-alloc gives it no register: 9
  refs, 3 calls) and gives retail's frame and the loads from one slot. 86% by regdiff; the
  remaining difference is the copy retail makes through v0 (`move v0,s6`, a 64-bit move: one insn
  in the lives) which flips two priority ties in global-alloc (dir against i, both exactly
  1428: log2(refs) * refs * 10000 / life) and the saved-register order of kg against the two
  frame addresses.
- A `u64` asm output and `k.q = (u128)kg` gives the `move v0,s6` but makes k a VU0 pseudo with 23
  references (the partial sets are counted), so it is allocated.
