<!-- One of the toolchain notes; README.md is their index. -->
# Jumps: what compiles like a goto

A function that matches only with a `goto` often has a structured form with the same code, and as
often has none. Both follow from the compiler's source. Measured on small test functions and on
the 53 functions of `src/` that used `goto` (2026-12-22): 21 of them have none now. Twelve others
keep theirs because the exact form without reads worse:

- SolveContacts: a `switch` on one bit;
- ApplyPlayerAttackHits: a `switch` of one case around the whole body;
- SetCharacterTargetShape: a helper of eight parameters;
- ClassifySphereInFaceTree: a function that only forwards to an inline copy of itself;
- ApproachValueWithRamp: an `if` whose condition holds the statements of both arms;
- ResolveCharacterGroundContact: two vectors stored and read back through a cast;
- FindScriptVariable, RemoveQueuedCalls, BuildCombinedBlendAnimation: a "found" flag with a store
  that looks needless;
- CollectGroupContacts: such flags, 64 bits wide;
- UpdateEffectSpawner: a flag, a guard that repeats a test and IsInCameraRange taken apart;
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
    `sp` as retail does (`guards` in SearchTargetCandidates).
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
- **`return x;` written twice,** where retail has one. The copies merge only in jump2, after sched2,
  so the `move v0,x` cannot mix with the epilogue (ClassifySphereInFaceTree, one swapped pair).
- **A repeated tail that ends in a call and then a label.** flow.c puts `(use (const_int 0))` after
  the call in the copy that falls through, and find_cross_jump stops there. It also stops at a
  label inside the tail, at an instruction sched2 has mixed in from the block before, and where cse
  already knows a value in one of the copies (SetPlayerCaneMode, SetScreenFadeMode).

Two functions show signs in retail's code that the source jumped: a value loaded again right after
the test that loaded it, because a label another path uses stands between
(HandleAgentNotification), and two arms that share two exits (CollectCharacterContacts). The first
sign alone is weak: QueuePortraitDraw has it too, and matches with a helper's `return`.

In two others the fault is known. ResolveCharacterGroundContact as an `if`/`else` frees the slots
of the `else` arm's locals at its end, and the code after it takes them, unless its own temporaries
have another mode (stack-slots.md, "Ramp copies live through a tail"). CopyDiscFileToMemoryCard as
`for (;;) { if (left > 0) { ... } else { status = MEMORY_CARD_OK; break; } }`, with
`left -= written;` last, differs in seven words: the loop's test stays at its top, where retail has
it before the loop and at its bottom. expand_end_loop rolls a loop up to its last early exit, and
every exit here either is one or skips the `status = OK` that has to follow the loop.

## Helpers that keep a register

The inliner writes a known constant, and a stack address (the frame register plus an offset), at
each use (SET_CONST_EQUIV_DATA, subst_constants). The register that held it has no use left, the
first jump pass deletes it, and cse has nothing to share. What it knows of a register ends at the
next label (const_age), and it does not look into memory. So a register stays when:

- **A constant is bound to a `const f32&`,** a parameter or a local (`const f32& volume = 1.0f;`).
  The literal is then a temporary in memory (`(mem (addressof (reg)))`). The addressof pass makes
  it a register after the first cse, and the second cse shares it. By value, or as a `const f32`,
  it is written at each use. StartVehicleSounds names its five constants this way; the literals of
  ChooseSpawnPosition stay in place, through `RandomInRange(const f32& lo, const f32& hi)`.
- **An address is used through the result of a nested helper** that stores through a pointer and
  returns it (PartVelocityAtContact, OffsetFromSegment). A local for the result does not always
  match.
- **A named local, or a pointer to the object, is used after a label.** The end of a nested helper
  that returns a value is one, and so is `if (...) return;`. One such use is enough: cse gives the
  register back to the earlier ones (`light` and `matrix` in DrawPortraitSpeaker).
- **An array is reached through an inline accessor** that returns the address of an element, both
  at the call that fills it and in the loop that reads it (EffectHits in CollideEffects).
- **The helper's stack objects are one struct at frame offset 0,** passed by pointer. The copy of
  the frame register that is a fault above serves here: the address of a member is a sum on that
  copy, which the inliner cannot write out (SpeakerPose in QueuePortraitDraw).

A `const` parameter is not copied into a pseudo of its own (TREE_READONLY in
expand_inline_function), and a `const T&` bound to a memory operand is read at each use
(AddCrossingEdgeEndContact). Both are worth trying when a helper has retail's instructions in
other registers.

## Sony's 2.9-ee-991111

A function's call to itself in tail position becomes a jump to its top, as long as no `return;`
comes earlier in the function: SortElements sorts its larger part that way. The loop pass sees no
loop there. Where retail has none (ReduceLargeByHalfPi, FormatOutput), a loop statement adds the
notes the pass works from, and it moves blocks and constants.
