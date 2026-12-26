<!-- One of the toolchain notes; README.md is their index. -->
# Jumps: what compiles like a goto

A function that matches only with a `goto` often has a structured form with the same code, and as
often has none. Both follow from the compiler's source. Measured on small test functions and on
the 53 functions of `src/` that used `goto` (2026-12-22): 21 of them have none now. Thirteen others
keep theirs because the exact form without reads worse:

- SolveContacts: a `switch` on one bit;
- ApplyPlayerAttackHits: a `switch` of one case around the whole body;
- SetCharacterTargetShape: a helper of eight parameters. It cannot take fewer: retail reads the three
  vertex arrays before the loop, and loop.c does not move such a load out of a loop that stores through
  pointers, so a helper that is given only the two colliders reads them again for each vertex;
- ClassifySphereInFaceTree: a function that only forwards to an inline copy of itself;
- ApproachValueWithRamp: an `if` whose condition holds the statements of both arms;
- ResolveCharacterGroundContact: two vectors stored and read back through a cast;
- FindScriptVariable, RemoveQueuedCalls, BuildCombinedBlendAnimation: a "found" flag with a store
  that looks needless;
- CollectGroupContacts: such flags, 64 bits wide;
- UpdateEffectSpawner: a flag, a guard that repeats a test and IsInCameraRange taken apart;
- AdvanceObjectPoolEntry: a `do` loop with a flag, in a guard of its own that repeats its test;
- PosePlayerBody: a test written twice, once in a `default:` other cases fall into.

For the rest no form tried by hand was exact, nor any tsearch.py made of the nearest ones, for
those it was run on. An exact form is worth landing only if it reads better than the `goto`. The
rules are for SN's 2.95.3; the last section has Sony's 2.9-ee-991111.

GCC 2.95 does not reorder blocks: their order is the source's, except where the loop code rolls or
moves one (loops.md) and where cross-jumping merges two.

## Forms with the same code

- **An inline helper's `return`** is a jump to the end of its inlined body (local_return_label,
  integrate.c), the same jump as a `goto` past the block, out of any number of loops and with no
  loop end label for expand_end_loop to find. So a loop body with `goto next`, or a body with
  `goto done` ahead of a cleanup, can be a `static inline` helper that returns early
  (TakeBreakableChild, AddProjectorToStrips). A helper may give a value back from several
  places (`shortest = AllowedDurationOr(...)`).
- **One condition for tests that share an arm.** In a condition, `&&`, `||`, `!` and `?:` become
  jumps and no truth value is made (do_jump, expr.c). `if (!(a ? b || c : d)) { rest } else
  { shared }` is `goto shared` from each test. A range test must stay two comparisons if retail
  has two: `x <= HI && (x >= LO && other)`, since `x >= LO && x <= HI` is folded into one.
- **A `break` in `do { ... } while (test)`** is a plain jump. expand_end_loop (stmt.c) rolls a
  `for` or `while` whose exits come early (cse.md, "A search loop that leaves by `goto`"), but
  does not look for exits when the loop already ends in its test. `if (p) { do { ... break; ...
  p = p->next; } while (p); }` has the code of `for (; p; p = p->next)` left by a `goto`
  (UpdateGroupsNearCamera). A `break` after an inner loop is not rolled either: the scan stops at
  the inner loop's note.
- **A `break` out of a `switch`** is a plain jump, and a case may fall through into one that
  repeats its test, which jump threading removes (ActivatePauseMenuSelection). A `switch` with
  a case that falls into `default` skips a part with `break` (FeedMovieAudio). So a test after a
  `switch` that one case must skip can be its `default:` arm, which the other cases fall into or
  repeat (exact for PosePlayerBody). A condition around a body that some other test must also leave
  can be a `switch` whose one case breaks and whose `default:` is the body (exact for
  ApplyPlayerAttackHits).
- **An equal tail written twice** is merged by cross-jumping (jump.c), conditional jumps included,
  and the merged block stays where the *last* copy is (RecordPlayerSafePlace, UpdateSoundSystem,
  AddFoundObject). A label in an earlier arm has no such form.
- **`for (;;)` with a `return`** where the loop ends is a backward `goto`.
- **One `goto` after a `switch`** for one in each case. In a loop whose cases each leave it on a
  failed test, write `if (cur->fn != fn) { break; } continue;` in the cases, `default: continue;`,
  and the one `goto` after the `switch` (RemoveQueuedCalls, exact). The order counts:
  `if (cur->fn == fn) { continue; } break;` puts the test the other way round and is not exact.
- **The block a `goto` enters, as a `static inline` helper** called at the label. The jump then goes
  to one call instead of into the middle of a passage (HandRequestToLoader in SetScreenFadeMode,
  SaveToPickedSlot in ActivatePauseMenuSelection, TakeRootMotionVelocity in
  HandleAgentNotification). The `goto` itself stays: with the helper called in both places the
  merged copy is the last one, or the second copy knows what the first lines of its case stored.
- **A variable changed on a test, as a helper that is given its value and returns it,** from two `return`s:
  `next = StateAfterTime(self->alertReactTime, AGENT_STATE_NOTICE, next)` with
  `if (time < g_gameClock.time) { return later; } return now;` has the code of
  `if (self->alertReactTime < g_gameClock.time) { next = AGENT_STATE_NOTICE; }`, floating point included
  (13 places in ChooseAgentState, US and PAL). The same helper written with `?:`, or with an assignment to
  `next` and one `return`, is 106 instructions off at nine of them. A helper that returns only whether the time has
  come keeps its `li 1` and its test.
  A `switch` that picks a clip works the same way (ChooseJumpClip in SetPlayerState), but not
  where cse knows the value passed in: ControlPlayer's `toggleBinocucom` is still the 0 it was set to, and
  each `return` of it becomes a `move s5,zero`. Nor where the caller tests the result at once (the clip of
  a jump in SetPlayerState): it stays in the register of the test.
- **A search loop with a "found" flag,** when the flag is the value whose test leaves the loop; the
  next section has the rules.

## A "found" flag that costs nothing

```cpp
if (j >= 0) {
    s32 isKept;
    do {
        isKept = vertexHits[j].vertex == vertexIndex;
    } while (!isKept && --j >= 0);
    if (isKept) {
        continue;
    }
}
```

compiles like a `for` loop with a `goto` past what follows it (CollectSphereMeshHits). The jump
that leaves the loop and the test after it look at the same register, so thread_jumps sends the
jump past the test before the first cse. The label between them has no use left, the end of the
loop falls into the test, and cse folds it with what it knows of the flag there. So:

- **The flag must be the tested value,** not a constant stored on the way out. Two tests share a
  flag in two steps: `isShared = a == x; if (!isShared) { isShared = b == x; }`
  (GroupEdgeSpansByVertex). As `isShared = a == x || b == x` it becomes a truth value, and the
  test stays.
- **The loop is a `do ... while` inside its own guard, and so is the test after it.** A guard that
  jumps to the same label brings the test back, unless both ways in *store the same constant* in
  the flag: `matches = 0;` before the guard and again at the end of the body. gcse's constant
  propagation folds a jump on a register all ways set to one constant (cprop_insn). That the exit
  test has just found the flag 0 does not count, since cse forgets it at the label. So the exact
  forms of FindScriptVariable (`matches = 0;` after the `break`), RemoveQueuedCalls (`differs = 0`
  in the `for`'s increment) and BuildCombinedBlendAnimation hold a store that looks needless. It
  leaves no instruction, so retail does not show whether the original had it; the `goto` in src/
  gives the same code.
- **The flag's instructions count before GCSE,** though none is left at the end, and the size of
  gcse's table sets the order of the spill slots (gcse.md). In BuildCombinedBlendAnimation the
  flag brings 301 insns to 306 and the table from 151 buckets to 155, which swaps the slots of
  `i + 1` and `j + 1`. Two things put them right: a guard on zero (`usedTracks > 0`), one insn
  shorter than `m < usedTracks`, for 153 buckets, and more pseudos ahead of `j`, which cse
  removes again: a local in GetBlendEntry, and its call written twice in the loop that counts the
  tracks.
- **Not for a comparison with a constant** where retail has the constant in a register for the
  branch: the flag is an `xori` with it (`subState == PLAYER_SUBSTATE_ROLL` in
  ApplyPlayerAttackHits).
- **The flag must be known where the loop runs out.** If the test is the last thing before the
  loop's own, it is. If the body has other ways to its end, `isGathered = 0;` there says it, and
  no store is left of it (SendDiveLandingEvents).
- **The flag has the width of what it tests:** `u64` for a bit of a 64-bit flag word, or a
  truncation comes between.
- **It is assigned from an expression or a real call.** The result of an inlined helper is a
  register of its own, and cse makes the longer-lived flag the main one of the two, so a move stays
  (IsInCameraRange in UpdateEffectSpawner, exact with helpers for the two distances instead).
- **Not for floating point,** which thread_jumps leaves alone, nor for an integer `>=` or `<=`: the
  flag is `slt` and `xori 1`, and combine drops the `xori` only when it makes the test itself.
  Turned round, `hasRoom = count < cap` needs no `xori`, but find_comparison_args (cse.c) looks
  through the flag to the comparison, and what it learns goes when `count` changes. An `s64` flag
  hides the comparison, and CollectGroupContacts is exact with one: with an `s32` or `bool` flag it
  is not, nor with one flag for both its searches, nor if a row can end without a reset
  (`hasRoom = 1` in the `for`'s increment).
- What the exit does before leaving must go after the loop, and stays there. Retail has such a
  block elsewhere in UpdateSwitch, FindEdgePathBetweenFaces and CreateAnimationPlayer.

## Forms with other code

- **A flag set to a constant, or a helper that answers true or false.** The answer is set on two
  paths that meet at its test: thread_jumps redirects only a conditional jump, cse follows a jump
  only to a label used once, and the code that would thread a constant is not compiled in (jump.c).
  The `li 1` and the test stay (DrawModelPart). The same holds for "leave the loop, then ask
  whether it ran out". Floating-point tests are never threaded (ApproachValueWithRamp).
- **An output parameter,** pointer or reference: the variable gets a stack slot once a loop, or a
  label with two ways in, lies between the call and its use. `const` on the parameter does not
  help: process_reg_param copies the variable's address to a register and records what it holds
  only for a constant or a frame address, so past the first label nothing knows it. A helper that
  must give two results has no matching form (UpdateSwitch, ControlPlayer).
- **A helper that loses the registers of its constants and stack addresses.** Most have a way out,
  which the next section gives. These have none:
  - The object at frame offset 0, where retail writes `sp` at each use, passed as a parameter. Its
    address is the bare frame register, which process_reg_param copies to a register, since a named
    parameter (`this` too) is always marked as the user's. A helper that owns the object writes
    `sp` as retail does (`guards` in SearchTargetCandidates). `const` on the parameter does not
    help, by pointer or by reference; only the address of a later member is a sum, which is
    written out (`band` in SendDiveLandingEvents, whose loop body has no helper for this reason).
  - The `this` of a destructor call. The compiler makes the call itself, so nothing can stand
    between the address and its use (the last use of `stream` in RunPendingWorldLoad).
  - A variable the helper must read again on each pass of a loop: its address becomes a register
    set before the loop (`fd` in CopyDiscFileToMemoryCard).
- **An object whose destructor does the cleanup** (`BackMemoryScope`), with `return` for each
  `goto`. expand_goto_internal writes the destructor's call out at each `return`, and the last copy
  ends in a call and then a label, the case below (ChooseBestTargetCandidate). It fits only a scope
  with one way out, as in BuildObjectPairContacts.
- **A variable that lives on both sides of the helper.** The helper's result is a second pseudo,
  and may get another register (FindScriptVariable, CollectGroupContacts, InvertMatrix3x3).
  g++'s named return value would keep one, but it is an extension later compilers removed. An early
  `return ok;` is no better: gcse writes the constant into it, and the `ok = 0;` at the top dies
  (InvertMatrix3x3).
- **A search with three ends.** CreateAnimationPlayer's target is a binding's object (taken without a test), the
  first of three lookups that finds one, or none (`continue`). A helper for the lookups gives the target a second
  pseudo, tested once more behind the helper's end. Its early `return` also leaves a barrier, and loop.c moves the block
  that leaves the bindings' loop to the first barrier after that loop, so the block lands inside the helper's code.
- **A search written in two loops with one variable.** StartChainLink looks for the next link twice through one `next`,
  and in both loops retail tests that variable and not its copy `link`: make_regs_eqv keeps the register whose last use
  comes later, and the second loop's use of `next` is behind the first loop. In a helper each search has a variable of
  its own that dies in the copy, so the test reads `link` (`bnezl a0` for `bnez s0`). About 1,400 forms
  came no nearer than six lines.
- **`return x;` written twice,** where retail has one. The copies merge only in jump2, after sched2,
  so the `move v0,x` cannot mix with the epilogue (ClassifySphereInFaceTree, one swapped pair).
- **A search left with `break`, then a test of the loop's variable**
  (`for (hit = list; hit; hit = hit->next) { if (match) { break; } } if (hit) { continue; }`), where
  retail jumps from the match past what follows. The `break` goes to the loop's end label, so
  expand_end_loop takes the match for an exit and rolls the loop at it, and the test stays on that way
  out: the match says nothing of `hit`, and the label has a use from each `break`. A `goto` past the
  end label is no exit to expand_end_loop, and the loop is rolled at its own test
  (GroupEdgeSpansByVertex, 21 instructions off).
- **A search helper that returns the index,** tested by the caller (`FindSpan(...) >= count`). The
  result is copied to a register of its own between the comparison and its jump. thread_jumps wants the
  same instructions before the loop's exit jump and before the second one, so the test is made twice.
  The same loop in the function's body has no copy and is threaded (the search of
  CollectSphereMeshHits's face pass).

- **A value both the test and what follows it read, held in a local.** thread_jumps sends a jump
  past a second test only if both compare the same register, or if the second reads a pseudo that
  is not a user variable and has its last use there, behind the same instructions
  (rtx_equal_for_thread_p). So `if (distance[target] < 0)` after a loop left on
  `distance[target] > 0` is skipped, and `s32 steps = distance[target]; if (steps < 0)` is not:
  StartNextStateWalkerEdge without its `goto`, with `steps` tested twice, lacks just that one jump.
- **A loop counter shared by all of a function's loops, split among helpers.** Its uses in every
  loop count together in global-alloc's order. StartNextStateWalkerEdge's one `j` goes before each
  loop's reduced offset and gets $a2; with the loop that gathers the candidates in a helper, which
  has a counter of its own, the two change places.
- **`i++` as a helper's argument, where retail stores the raised value later.** The inliner evaluates the
  arguments at the helper's entry. ReadPlacedObjectModel passes `packetIndex++` to BuildOutlinePacket and
  stores the new value behind that call, so the body of the outlines' loop has no exact helper: the
  increment comes too early as an argument (43 instructions off) and too late after the helper (13).
- **A repeated tail that ends in a call and then a label.** flow.c puts `(use (const_int 0))` after
  the call in the copy that falls through, and find_cross_jump stops there. It also stops at a
  label inside the tail, at an instruction sched2 has mixed in from the block before, and where cse
  already knows a value in one of the copies (SetPlayerCaneMode, SetScreenFadeMode).

- **A repeated tail with something set or loaded just ahead of it.** The copies are one block with
  what comes before, and sched1 mixes the two; the jump keeps them apart. In SetPlayerCaneMode the
  `mode = ...` before a copied swing sinks to the swing's first call, and the load of the release
  sound gets the call's constants into its delay. Neither copy then has the case's own order, so
  only a part of each merges.
- **A repeated tail in an arm ahead of a loop.** The arm ends in a jump, so a barrier follows it,
  and find_and_verify_loops (loop.c) puts a block that leaves the loop after the last barrier before
  its target. jump2 removes the arm, but the block stays where the arm was. After a `goto` jump1
  has already removed the arm (ApplyPlayerAttackHits, with FreePooledContactChain written in the
  last `else` too).
- **A tail with stack locals as a helper called from both places.** Its frame is one block
  (stack-slots.md), where retail gives each local a slot of its own: in PosePlayerBody four of the
  six take slots the `switch` has freed, and a block of 96 bytes finds none.

Two functions show signs in retail's code that the source jumped: a value loaded again right after
the test that loaded it, because a label another path uses stands between
(HandleAgentNotification), and two arms that share two exits (CollectCharacterContacts). The first
sign alone is weak: QueuePortraitDraw has it too, and matches with a helper's `return`.

Three functions show signs in retail's code that the source jumped: a value loaded again right after
the test that loaded it, or right after it was stored, because a label another path uses stands
between (HandleAgentNotification; `pickedSlot` in ActivatePauseMenuSelection), and two arms that
share two exits (CollectCharacterContacts). The first sign alone is weak: QueuePortraitDraw has it
too, and matches with a helper's `return`.

CollectCharacterContacts shows it in one instruction. Its two arms that keep a contact share one
`link = &contact->next;`, ahead of the block that drops one. The chain without a `goto`, `if (atLowest)
{ if (ground) { drop } else { link = next; } } else if (keep) { push; link = next; } else { drop }`,
merges its two drops as retail does, but has that statement twice. gcse's PRE replaces only the second
(`push` has computed `&contact->next` for a call) and puts the computation on the edges that lead to
it; the first stays an `addiu a1` of its own, where retail has an edge's `addiu v1` and a jump to the
shared `move a1,v1`. So the arms met in the source, before GCSE. With one statement and both drops
ahead of it, the drops merge in the middle of the loop; retail has them at its end.

In two others the fault is known. ResolveCharacterGroundContact as an `if`/`else` frees the slots
of the `else` arm's locals at its end, and the code after it takes them, unless its own temporaries
have another mode (stack-slots.md, "Ramp copies live through a tail"). CopyDiscFileToMemoryCard as
`for (;;) { if (left > 0) { ... } else { status = MEMORY_CARD_OK; break; } }`, with
`left -= written;` last, differs in seven words: the loop's test stays at its top, where retail has
it before the loop and at its bottom. expand_end_loop rolls a loop up to its last early exit, and
every exit here either is one or skips the `status = OK` that has to follow the loop.

- **A helper that converts a float to `u32`.** The conversion is a library call without side effects,
  and its insn is marked so (`/u`, CONST_CALL_P). The copy the inliner makes of it is not (`/i` only,
  `-dg`), so cse forgets memory at it: what the caller's own code keeps in registers across the
  conversion is loaded again (the screen position in HandlePauseMenuInput, where retail holds
  two display registers over the second conversion).
- **A helper whose locals lay in two holes of the frame.** Its frame is one slot (stack-slots.md), and a
  free slot is never made longer. In LaunchChosenPoolObject the straight shot has `delta` in the 32
  bytes the arm before it freed and `headingRot` after them; a helper's 80 bytes fit neither place, and
  the frame grows by 32. Only a part whose locals fit one hole can be a helper there (SetRandomSpin).

## Helpers that keep a register

The inliner writes a known constant, and a stack address (the frame register plus an offset), at
each use (SET_CONST_EQUIV_DATA, subst_constants). The register that held it has no use left, the
first jump pass deletes it, and cse has nothing to share. What it knows of a register ends at the
next label (const_age), and it does not look into memory. So a register stays when:

- **A constant is bound to a `const f32&`,** a parameter or a local (`const f32& volume = 1.0f;`).
  The literal is then a temporary in memory (`(mem (addressof (reg)))`). The addressof pass makes
  it a register after the first cse, and the second cse shares it. By value, or as a `const f32`,
  it is written at each use. StartVehicleSounds names its five constants this way; the literals of
  ChooseSpawnPosition stay in place, through RandomFraction (value_range.h), an inline that binds 0 and 1 to
  two such locals; it is EXACT at every other call with 0 and 1 too. So do the -1 and 1 of
  SetRandomSpin (object_pool.cpp), a helper that calls RandomSignedFraction three times; with
  RandomFloatInRange in its place each call loads both constants again.
- **A field's offset is read at its use,** on both sides of a test and after a call, when the helper
  takes it as `const sptr& offset` (GetPropertyField, property_descriptor.h). By value it is loaded
  once, ahead of the test, and lives across the call.
- **An address is used through the result of a nested helper** that stores through a pointer and
  returns it (PartVelocityAtContact). A local for the result does not always match. Pointers named ahead of
  the statement that holds the label do the same (`across` and `direction` in BuildSegmentFrame).
- **A named local, or a pointer to the object, is used after a label.** The end of a nested helper
  that returns a value is one, and so is `if (...) return;`. One such use is enough: cse gives the
  register back to the earlier ones (`light` and `matrix` in DrawPortraitSpeaker).
- **An array is reached through an inline accessor** that returns the address of an element, both
  at the call that fills it and in the loop that reads it (EffectHits in CollideEffects).
- **The helper's stack objects are one struct at frame offset 0,** passed by pointer. The copy of
  the frame register that is a fault above serves here: the address of a member is a sum on that
  copy, which the inliner cannot write out (SpeakerPose in QueuePortraitDraw).

**An address used on both sides of a label, in a helper's parameter, takes a register.** The parameter's
pseudo is set at the helper's start, and cse writes the address into the uses only up to the next label.
UpdateFollowCameraController's test of the rail's two sides, moved whole into a void helper that takes the two
angles by pointer or reference, is five words off for that alone: `backwardAngle` is read after the first side's
label, through `s0`, where retail has `236(sp)` each time. A helper for one side has to answer true or false, and
its `li 1` and test stay. So the test is a macro.

Read the other way, this tells whose a local is. Where retail computes a local's address once, keeps
it in a saved register over calls and moves it into each argument, the local is the function's own:
of a helper's local each use is written out (`addiu a1,sp,80`). So the points on the steering guide in
ControlPlayerClimbing, the rail's direction in DrivePlayerFromCommandQueue and the goal of a jump in
StartNextPlayerCommand belong to those functions, and the code around them has no exact helper.

Exact helpers can need each other. In DrawRingAroundAnchors GetOutlinePoint and PlaceRingPoint are each
exact alone, and together they put 11 instructions out of line until a vector copy near by is a copy
construction (`Vu0::Vec from(prev);`) and no longer a declaration and an assignment. Try the product
of the choices, not each on the old text.

The other way round, a helper can be told *which member* of an object it works on and still write
`offset(object)` at each use: the member goes in as a pointer to member, a plain constant to the
inliner. `Move(self, item, &Solver::active, &Solver::atLow)` with `&(self->*from)` inside has the code
of the calls written out in PivotActiveSet; with `ObjectList* from` each address is a register
(17 instructions off). It does not reach into an anonymous union (ColliderSpan::param).

Where an element's address is worked out shows too. `Swap(m.f[k][i], m.f[k][j])` makes the address of
an element of a two-dimensional array for the reference, `base + offset`; a helper that takes the matrix
and the indices reads and writes `m->f[row][a]` and has `offset + base`, as the statements written out
do (SwapInRow in InvertMatrix3x3, four words). For `f32* m` and `m[k * n + i]` the two are the same, and
InvertSquareMatrix uses Swap.

A `const` parameter is not copied into a pseudo of its own (TREE_READONLY in
expand_inline_function), and a `const T&` bound to a memory operand is read at each use
(AddCrossingEdgeEndContact). Both are worth trying when a helper has retail's instructions in
other registers.

## Sony's 2.9-ee-991111

A function's call to itself in tail position becomes a jump to its top, as long as no `return;`
comes earlier in the function: SortElements sorts its larger part that way. The loop pass sees no
loop there. Where retail has none (ReduceLargeByHalfPi, FormatOutput), a loop statement adds the
notes the pass works from, and it moves blocks and constants.
