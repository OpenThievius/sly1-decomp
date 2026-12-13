# The file edges retail does not prove

Every byte of retail's code is in one of the source files of `matching/layout/us/files.tsv`, each
proved by building it whole (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file").
Retail proves an edge in a few ways: a file's static initializer (its `_GLOBAL_$I$`, named in
retail's constructor list) ends it; the linker's padding before a new file's `.rodata` or `.data`
(zeros that put the next section on 16 where one file would have run on); a file's vtables,
which follow all of its own literals and jump tables. Where none of these shows, the edge is a
choice, made where the code's role changes, inside the range the data allows: a cut cannot split
a section's data from the functions that read it.

This page records, for each file with such an edge, what retail allows and where the cut is.
Addresses are US's. A range "from A to B" is the function starts the cut could take.

## The range 0x1E88D0 to 0x1F2758

The range has one static initializer, warp_menu.cpp's at its end (its `_GLOBAL_$I$`,
ConstructWarpTextStyleGlobalsAtStartup, proves that end; portrait_arc.cpp's ends the file before
the range). Retail shows no padding or other file edge inside it, so it could have been one file.
It is cut by role, and every cut inside it is a choice:

| Cut | Between | Could lie | Evidence |
|---|---|---|---|
| 0x1E9088 | raleigh_boss.cpp, element_stack.cpp | 0x1E8DB0 to 0x1E9088 | the boss's last data (ChooseRaleighBossState's FLT_MAX at 0x24E66C, g_raleighBossLinks) is read before 0x1E8DB0, g_elementStack from 0x1E9088 |
| element stack's end | element_stack.cpp, world_update.cpp | 0x1E98E8 to 0x1E9B30 | SetElementStackState, the last reader of the stack's .rodata, ends at 0x1E98E8; the next file's first datum (StepMemoryChecksum's g_memoryChecksumFailed) is read from 0x1E9B30 |
| math helpers' start | world_update.cpp, math_helpers.cpp | 0x1EA118 to 0x1EB460 | StepWorldValueTowardTarget, the last reader of the world value's ramps, ends at 0x1EA118; Mz. Ruby's first datum is read from 0x1EB460; the helpers' data (g_unitRange) between is read only by InitMzRubyDodgeCollider (from 0x1EB460) and other files |
| math helpers' end | math_helpers.cpp, mz_ruby_boss.cpp | 0x1EA118 to 0x1EB460 | as above; the data between the two neighbors' goes with the helpers |
| Mz. Ruby's end | mz_ruby_boss.cpp, vector_math.cpp | 0x1ED558 to 0x1EE560 | AppendMzRubyTimelineEntry, the last reader of her data, ends at 0x1ED558; the VIF writer's g_unpackBytesPerElement is read from 0x1EE560 |
| vector helpers' end | vector_math.cpp, vif_writer.cpp | 0x1ED558 to 0x1EE560 | the vector helpers (0x1ED650 to 0x1EE318) have no data |
| VIF writer's end | vif_writer.cpp, liquid_volume.cpp | 0x1EE5C8 to 0x1EF868 | WriteVifUnpackHeader, the last reader of its data, ends at 0x1EE5C8; the patrol stops' g_patrolStopLinks is read from 0x1EF868, with no data between |
| liquid volume's and value list object's edges | vif_writer.cpp to patrol_stop.cpp | 0x1EE5C8 to 0x1EF868 | neither file has data |
| patrol stops' end | patrol_stop.cpp, screen_fade.cpp | 0x1EF8C0 to 0x1EFEE0 | StartPatrolStop, the only reader of their data, ends at 0x1EF8C0; g_screenFade is read from 0x1EFEE0 |
| 0x1F0468 | screen_fade.cpp, warp_menu.cpp | 0x1F0468 or 0x1F0490 | StartLevelFade, the last reader of the fade's data, ends at 0x1F0468; IsWarpEntryAvailable at 0x1F0490 is the first reader of warp_menu.cpp's; GetCurrentWarpEntry lies between and goes with the warp entries |

## The other files

- **src/game/active_set_solver.cpp.** Its .rodata provably starts a file: g_packetWriterVtable,
  the vtable of packet_writer.cpp's PacketWriter, lies just before PivotActiveSet's jump table at
  0x24A100, and a file's vtables follow all of its literals and jump tables. Its .data provably
  starts a file too: g_unitSquareToClipMatrix is 16-aligned (read with lqc2), and
  packet_writer.cpp's .data starts at 0x261F14, 4 mod 16, so the matrix cannot lie inside it; the
  8 zero bytes before it are the linker's padding. Its start in the code could be any function
  start from 0x152E20 to 0x1533A8 (the functions between read neither file's data); the cut is
  at DrawPlacedObjectParts (0x1533A8), the matrix's one reader, the latest start the data allows.
- **src/game/agent.cpp, src/game/guard_squad.cpp.** No file edge shows between the guards and
  their squad: their .rodata and .data run on with no padding and neither has a static
  initializer. The agent's last data (PickAgentSecondaryTarget's FLT_MAX at 0x24DA90,
  DeliverAgentAttackHits' g_agentHitMaxSpeed) is read before 0x1CB328, the squad's first
  (g_guardSearchTimeRange) from 0x1CBEE8: the cut could lie from 0x1CB328 to 0x1CBEE8. It is at
  0x1CB5B8, CreateGuardSquad, where class 0x08's methods end and class 0x89's begin.
- **src/game/agent_registration.cpp, src/game/item_column.cpp, src/game/symmetric_solve.cpp**
  (with camera_controller.cpp and chicken_hunt.cpp). chicken_hunt.cpp's .rodata provably starts
  a file: UpdateChickenFleeGoal's FLT_MAX lies on 16 at 0x249EF0, after 12 zero bytes that follow
  UpdateTargetCameraController's last jump table (camera_controller.cpp's .rodata, 0x249EA0 to
  0x249EE4). In the code, any function start from 0x14A7B8 to 0x14B6A8 links to the same bytes:
  the functions between read no .rodata or .data of either file, and the one .bss they use,
  g_chickenCounter, can be a file's whole .bss. Built whole, the cuts at 0x14A7B8, 0x14A888,
  0x14ABD0, 0x14B608 and 0x14B6A8 all printed `MATCH`. The functions between are three files cut
  by role: camera_controller.cpp ends at 0x14ABD0, where the item column begins (its start could
  lie from 0x14A7B8 to 0x14ABD0); the item column's end and the symmetric solve's start could lie
  from 0x14AF38 to 0x14B0C0; the symmetric solve's end, at 0x14B550, could lie up to 0x14B6A8.
  agent_registration.cpp (0x14B550 to 0x14B6A8) could as well open chicken_hunt.cpp.
- **src/game/aim_blend_grid.cpp, src/game/rat.cpp, src/game/rail.cpp, src/game/vault.cpp,
  src/game/object_set.cpp.** Both ends of each of the rail, the rat and the vault are by role
  (2026-12-13). object_set.cpp starts at swamp_skiff.cpp's end (its .data at 0x26A908); its .data
  starts on 16, 8 bytes after swamp_skiff.cpp's, which a unit of the object sets' floats alone
  (aligned to 4) would not do, so the object sets, the state walker objects and groups and the
  clue bottles (UpdateObjectSet, 0x198BD8, to CollectClueBottle, 0x1999D0) are one file. The cut
  to the vault could lie from 0x199AF0 to 0x19A1E0 (StartVault, the first reader of its .data);
  it is at 0x19A148, where the vault's methods begin. The vault's end could lie from 0x19AB78
  (after ControlVaultDials, the last reader of its .rodata) to 0x19AF00 (InitRail, the reader of
  the FLT_MAX after its jump tables, which can start rail.cpp's .rodata on 4 or end the vault's);
  it is at 0x19AF00. The rail's end could lie from 0x19AF38 (after InitRail) to 0x19B0A0
  (LoadRat, the first reader of the rat's .data); the 8 zero bytes before the rat's first jump
  table are there either way. The rat's end could lie from 0x19C3D0 (after SetRatState, the last
  reader of its .rodata) to 0x19C728 (StartAimBlendGrid, the first reader of the grid's .data);
  the cut is where the grid's methods begin. The grid ends where group_marker.cpp starts
  (0x19D410, its .data at 0x26ABF0).
- **src/game/aim_reticle.cpp, src/game/turret_van.cpp, src/game/perch_curve.cpp,
  src/game/fire_slug.cpp.** perch_curve.cpp's start is proved: colored_triangle_set.cpp ends
  with its `_GLOBAL_$I$` at 0x180E90. Its end is by role: none of its functions, nor InitTurretVan
  after them, reads .rodata or .data, and StartTurretVan is the first reader of turret_van.cpp's,
  so the cut could lie at 0x180EE8, 0x180F20, 0x180F68 or 0x180F98; it is at 0x180F68. The
  turret van's last read of .data is ThrowPlayerFromTurretVan's and of .rodata SetTurretVanMode's
  (the FLT_MAX at 0x24B168); the reticle's first of both is SteerTurretVanReticle's; so the cut
  between them could lie at 0x181BC8, 0x181D28, 0x181D88, 0x181DA8 or 0x181ED0 (it is at
  0x181ED0). The reticle and the fire slug read neither side's .data and have no .rodata there:
  that cut could lie from 0x1821B0 to 0x182470 (it is at 0x182470). The fire slug ends at
  base_object.cpp's proved start (0x182C18).
- **src/game/binocucom.cpp.** Its static initializer's `_GLOBAL_$I$`
  (ConstructBinocucomStaticsAtStartup) ends it, and its .rodata starts a file on 16 at 0x249CA0
  (the compass's first string, aligned to 8, would follow curve_segment.cpp's FLT_MAX at
  0x249C98 in one file). Its start in the code could be any function start from 0x130F48 (after
  FindEarliestTimeWithinCurveLimits, the FLT_MAX's reader) to 0x131198 (SetupBinocucomScreen, the
  first reader of its .data); it is at InitNotchedEdge, whose notched edges only the Binocucom
  draws. No signal shows a cut inside it.
- **src/game/buffered_stream.cpp, src/game/world_contacts.cpp, src/game/blend_animation.cpp,
  src/game/particle_system.cpp.** buffered_stream.cpp starts at binocucom.cpp's proved end. The
  cut to the world's contact pairs could lie from 0x138550 to 0x1385A0 (neither side reads data
  of its own). The contact pairs (0x1385A0 to 0x138FF0) and the blend animations (0x138FF0 to
  0x139B70) have no data of their own: their edges follow the change of role. No function before
  0x139C38 reads .rodata or .data, so the cut to the particle systems could lie from 0x139B38 to
  0x139C38. particle_system.cpp ends at explosive.cpp's proved start.
- **src/game/camera_zone.cpp, src/game/text_format.cpp.** text_format.cpp starts at
  commentary_best_time.cpp's end and could itself be several files. camera_zone.cpp's .data
  provably starts at 0x275970: g_movieDecodeThread ends at 0x275968, where
  g_followCameraMoveCooldown (aligned to 4) would follow in one file; retail has 8 bytes of zeros
  and puts it on 16. text_format.cpp's .rodata ends with FormatConversionArg's jump table
  (0x24E4A0), and no function from 0x1E1DB8 to 0x1E2420 reads the next file's data, so the cut
  could be any function start in that range; it is at 0x1E2420, after CreateRenderThread (the
  last reader of g_mainAndRenderThreads), where the camera zones begin. camera_zone.cpp's
  static initializer ends it; turret.cpp starts there.
- **src/game/chest_hunt.cpp, src/game/effect.cpp.** effect.cpp starts at group_marker.cpp's end;
  chest_hunt.cpp ends at object_pool.cpp's start. The cut between them at 0x1A3AE0 follows the
  change of role only, from the effects to the submarine (class 0x15) and the unrelated families
  of chest_hunt.cpp. The effects' last .rodata (FLT_MAX at 0x24C9BC) and .data
  (g_facingEffectFadeRange) are read before 0x1A3598, the next file's first (0x24C9C0,
  g_submarineLoadLinks) from 0x1A3B20 on, with no padding at either: the cut could lie from
  0x1A3598 to 0x1A3B20, or the two could be one file. chest_hunt.cpp's families could themselves
  be several files.
- **src/game/climbable.cpp, src/game/switched_collider.cpp, src/game/point_graph.cpp,
  src/game/seeking_agent.cpp, src/game/model_part_collider.cpp.** model_part_collider.cpp starts
  at movie_player.cpp's `_GLOBAL_$I$`. From there to the switched collider the .rodata and .data
  run on with no padding and no static initializer, so the cuts are by role:
  - model part collider to seeking agent: g_pointFadeRamp (the jump table at 0x24B5F0) is read
    by QueueModelPartDraws, which ends at 0x18FEF8, g_seekingAgentStartLinks by
    StartSeekingAgent at 0x18FF28: at 0x18FEF8 or 0x18FF28; it is at 0x18FEF8, InitSeekingAgent,
    where class 0x0E's methods begin.
  - seeking agent to point graph: the seeking agent's last data is read by 0x1903F0 (its jump
    table at 0x24B610 by UpdateSeekingAgentState), the point graph's first from 0x191570 (its
    literal at 0x24B64C by SnapPointToPointGraph; g_turnAngleSearchOrder by FitStepToPointGraph
    at 0x191AC8): from 0x1903F0 to 0x191570; it is at 0x1907E0, GetNeighborFace, where class
    0x0E's methods end.
  - point graph to climbables: cut by role, it can lie only at 0x191EC0 with each unit's data its
    own: SetClimbableListLinkOffset there is the first reader of g_climbables (0x269BA8, a record
    on 8), and g_screenOwner (0x269BA4) before it cannot start a unit that holds the record.
  - climbables to switched collider: switched_collider.cpp's .data provably starts at 0x269BC0
    (g_climbables, 0xC bytes, ends at 0x269BB4, where g_followZRamp, aligned to 8, would lie at
    0x269BB8 in one file; retail puts it on 16). g_climbables is read last by UnregisterClimbable
    at 0x191FA0, so any function start from 0x191FD8 to 0x192380 (CaptureSwitchedColliderPose,
    the first reader of 0x269BC0) can begin the next file; it is at 0x1921A8.
- **src/game/collider.cpp, src/game/sound_system.cpp, src/game/object_properties.cpp.**
  collider.cpp starts at flashlight_guard.cpp's end; object_properties.cpp ends at an exact edge.
  The cut from the collider to the sound system at 0x1BE1E8 follows the change of role: the
  collider's last .rodata (0x24D2A0) is read by 0x1BB290 and its last .data (g_anchorPresets) by
  0x1BB028, the next file's first (0x24D2A8, 0x274720) from 0x1BE1E8 on, with no padding at
  either: it could lie from 0x1BB378 to 0x1BE1E8 (0x1BE068 would give the sort to the next file),
  or the two could be one file. sound_system.cpp's .rodata starts at 0x24D2A8, off 16, so it holds
  no jump table and the jump tables from 0x24D3C0 begin another file: the cut after it lies from
  InitSpirePoint (0x1C10A8, whose FLT_MAX at 0x24D3B4 ends this .rodata) to 0x1C15D8 (the first
  jump table's function); it is at 0x1C1190, where the script entries begin. A cut at 0x1C0F30
  would begin the next .rodata with that FLT_MAX, off 16, so classes 0x66 and 0x81 stay with the
  sound system. object_properties.cpp's two families could be two files.
- **src/game/cone_guard.cpp, src/game/display.cpp, src/game/texture_upload.cpp,
  src/game/target_lists.cpp.** cone_guard.cpp starts at placed_object_model.cpp's proved end (its
  static initializer); its four methods read no .rodata or .data, so the cut to the display could
  lie from 0x167F10 to 0x168130. The display's .data and .bss are read by its functions only, in
  their order; the cut to the texture upload could lie from 0x168B68 to 0x168D00, the one to the
  target lists from 0x169B18 to 0x169C58 (none of the three reads another's data).
  target_lists.cpp ends at selection_menus.cpp's start.
- **src/game/curve_segment.cpp, src/game/placed_object.cpp.** placed_object.cpp's start is an
  edge retail proves. No boundary signal shows its end; the cut was decided on 2026-11-12 by
  loop.c's threshold: curve_segment.cpp builds at -mvu0-use-vf0-vf30 with a threshold of 94,
  placed_object.cpp at the default (79). FindEarliestTimeWithinCurveLimits comes within 6 lines
  of retail only at N = 29 to 31 (179 lines at the default), while SampleAnimationFrameChain
  matches only up to N = 25 and AccumulateFrameChain up to 21
  (matching/docs/toolchain/loops.md, "The threshold by function"). By the data the cut could lie
  from 0x12E5D0 to 0x130C58 (.rodata from FindEarliestTimeWithinCurveLimits's FLT_MAX at
  0x249C90, on 16 after RunSeekAnimationEvents's jump table; no .data or .bss), and N allows any
  start after SampleAnimationFrameChain; it is at 0x130168, where the curves begin.
  placed_object.cpp could still be several files.
- **src/game/effect_spawner.cpp, src/game/object_cycler.cpp, src/game/font.cpp,
  src/game/render_frame.cpp, src/game/game_progress.cpp.** effect_spawner.cpp's start is exact;
  its end, at the object cycler, is by role, and its smaller groups after the spawner could be
  files of their own. The font's .rodata is the two vtables of its classes (g_fontMethods), which
  end the range's .rodata at 0x24A2D0, consistent with the file but not proving its start. The
  cut from the object cycler could lie from 0x15C0A0 to 0x15C178, the one to the render frames
  from 0x15E5F0 to 0x15E6A8 (the font's .data ends before g_gsPacketWriter). The render frames'
  end is certain (the constructor list names ResetPacketWriters). game_progress.cpp's .rodata
  ends with a vtable at 0x24A710, so the FLT_MAX after it starts placed_object_model.cpp's; the
  file could be several between its two edges.
- **src/game/element_stack.cpp.** See the range 0x1E88D0 to 0x1F2758.
- **src/game/explosive_hat.cpp, src/game/output_buffer.cpp, src/game/path_follower.cpp,
  src/game/player_contact.cpp, src/game/path_follower_helpers.cpp, src/game/world.cpp.** No file
  edge shows from player_contact.cpp's start (0x1D62E0) to path_follower_helpers.cpp (0x1D8E40):
  the .rodata and .data run on with no padding and no static initializer. The player's last data
  (g_swimSurfaceRamp) is read by ApplyPlayerLiquidContact, which ends at 0x1D6CB0, the hat's
  first (g_explosiveHatSpinRate) by StepExplosiveHat at 0x1D6DD8: the cut could lie at 0x1D6CB0,
  0x1D6DA0 or 0x1D6DD8; it is at 0x1D6CB0, DropPlayerExplosiveHat. The hat's last data is read by
  StepExplosiveHat, which ends at 0x1D7018, the path follower's first by InitPathFollower at
  0x1D73A8; the buffer's one datum, the "%s" at 0x24DC90, comes before the path follower's
  .rodata (0x24DC94), so the output buffer could belong to either neighbor; it is cut by role
  (0x1D7100 to 0x1D73A8), after the linker remnant func_001D70E8. The cut before
  path_follower_helpers.cpp follows that file's own flags (loop.c's threshold), which no boundary
  signal shows; the cut after it is a choice too, and world.cpp's end is proved.
- **src/game/flashlight_guard.cpp, src/game/state_walker.cpp.** No file edge shows between them:
  their .data runs on with no padding, neither has a static initializer, and the guard has no
  .rodata. The state walker's last data (g_sjisCharRanges) is read by MapCharToCode, which ends
  at 0x1B5C40, the guard's first (g_flashlightSightPointsAlerted) by CanFlashlightGuardSeeTarget
  at 0x1B7280: the cut could lie from 0x1B5C40 to 0x1B7280. It is at 0x1B6EC8,
  InitFlashlightGuard, where class 0x09's methods begin. The guard's end is collider.cpp's start.
- **src/game/oscillator.cpp, src/sdk/library_state.c.** oscillator.cpp's .rodata range runs to
  0x24E980, where library_state.c's begins; after its jump tables it holds the character class
  table (0x24E878 to 0x24E979), which could be this file's, library_state.c's or a library
  file's of its own. library_state.c's string at 0x24E980 lies after oscillator.cpp's .rodata,
  so the record is in a later file, of the libraries. Where it starts in .data is a choice: the
  strings from 0x276658 to 0x27667C, which nothing reads, could end warp_menu.cpp or start this
  file (they stay in warp_menu.cpp). Its place in the code is a choice too: any point from
  0x1F59C4 to 0x1F6900 links the same; it is at 0x1F6900.
- **src/game/pooled_object.cpp, src/game/step_sequence.cpp, src/game/assist_controller.cpp,
  src/game/object_list.cpp, src/game/packet_writer.cpp, src/game/texture_render_object.cpp.**
  From pooled_object.cpp's start to 0x1533A8 was one file until 2026-12-10; it is six, cut by
  role. No signal shows a boundary inside: no static initializer, and no gap in .rodata or .data
  that one file would not leave too. Each part's .rodata and .data are read only by its own
  functions, so each cut lies where the data separates:
  - pooled objects to step sequence: from 0x150338 (after SelectEarliestPooledObject, its
    FLT_MAX's reader) to 0x150570 (ReadSequenceSteps); at 0x1504E0.
  - step sequence to assist controller: from 0x1517C0 (after SkipRemainingSteps) to 0x151A58
    (GetAssistController); at 0x151A58.
  - assist controller to object list, and both ends of the object list (which has no data): from
    0x151D28 (after ResetAssistForLevel) to 0x152810 (InitDmaChannels, the first reader of
    packet_writer.cpp's .data); packet_writer.cpp starts at InitDmaChannels.
  - packet writer to texture render object: g_packetWriterVtable, the compiler's vtable of
    PacketWriter, goes in the file of its one method, so packet_writer.cpp reaches
    SkipDisplayListWriterSlot's end at 0x152E20; it ends at 0x152E20 or 0x152E28, as the linker
    leftover at 0x152E20 is its own or the next file's; the cut is at 0x152E28.
- **src/game/object_pool.cpp, src/game/panda_king_boss.cpp, src/game/screen_element_set.cpp,
  src/game/screen_element.cpp.** From object_pool.cpp's start (after chest_hunt.cpp) to 0x1AA268
  was one file until 2026-12-10; it is three, cut by role. Its end is proved: screen_element.cpp's
  .rodata starts a file on 16 at 0x24CBD0 (its first string, aligned to 8, would follow the
  FLT_MAX at 0x24CBC8 in one file). No signal shows a boundary inside: the object pool's end and
  both ends of the Panda King could be any function start from 0x1A80E0 (after InitObjectPool)
  to 0x1A9C68 (InstallScreenElements); the cuts are at 0x1A98F8 and 0x1A9C68. The screen objects
  have no initializer and so end screen_element_set.cpp's .data, before screen_element.cpp's at
  0x2743A0. In the code that cut lies at 0x1AA268 or 0x1AA298: InitScreenElement reads
  g_elementPlaces, UpdateScreenElementSlide screen_element.cpp's first global, and
  SetupScreenElementText between them neither. Before StepTimer no signal shows a cut in
  screen_element.cpp.
- **src/game/player_blend.cpp, src/game/player_hurt.cpp.** player_blend.cpp starts at the edge
  after power_up.cpp; player_hurt.cpp ends at the edge before player_contact.cpp. The cut between
  them is by role (2026-12-13). Each side's data is read only by its own functions: the last of
  the blends' readers is CreateEightEntryBlend (0x1D4148, jtbl_0024DBD0), the first of the hurt
  file's ResolvePlayerRingAnchors (0x1D4848, g_playerRingAnchors at 0x274FC0) or, without it,
  StepPlayerHurt (0x1D48E8). The next .rodata is on 16 at 0x24DBF0 and both possible .data
  starts are on 16, so the cut could lie from 0x1D4348 to 0x1D48E8; built whole, the cuts at
  0x1D4348, 0x1D4848 and 0x1D48E8 all printed `MATCH`. It is at 0x1D4848. The rings cannot be a
  file of their own from 0x1D5650: such a unit's .data is on 8 and would start at 0x275070,
  leaving g_hullAngleStep in the file before, and that build differed.
- **src/game/raleigh_boss.cpp.** Its start is portrait_arc.cpp's `_GLOBAL_$I$`; its end, see the
  range 0x1E88D0 to 0x1F2758.
- **src/game/script_builtins.cpp, src/game/script_machine.cpp.** script_machine.cpp's .rodata
  provably starts a file: EvalScriptAssert's "Splice assert: " lies on 16 at 0x249200 after 12
  zero bytes following GetScriptVectorElement's jump table (ending at 0x2491F4), where a literal
  of the same file would lie at 0x2491F8. Its end is its `_GLOBAL_$I$` (0x11AE38). In the code,
  the data allows any start after GetScriptVectorElement (0x1159B8) up to EvalScriptAssert
  (0x118F48); the cut is at EvalScriptVariable (0x118D48), after SampleScriptAnimation, the last
  built-in, and the quadword helpers. The .data cut is a choice too: g_markStacks (0x259F38),
  which script_machine.cpp's static initializer constructs, is that file's;
  g_scriptMathFunctions and g_scriptBuiltins stay with the built-ins.
- **src/game/target_arc.cpp.** Its .rodata provably starts a file: ChooseTargetArcTime's FLT_MAX
  lies on 16 at 0x24AFA0, 12 zero bytes after GetPlayerInteractFlags's jump table (0x24AF50 to
  0x24AF94). In the code its start could lie from after GetPlayerInteractFlags (0x177EE0) to
  ChooseTargetArcTime (0x178678): the functions between read neither file's .rodata, and the .data
  allows every start in that range. It is at ComputeTargetArc (0x1782C0), after the linker
  remnant func_001782A8 that ends player.cpp: the functions before it are class 0x07's methods
  and the player's activation queue, those from it on all compute, time, score or choose a leap.
- **src/game/turret.cpp, src/game/portrait_arc.cpp.** turret.cpp starts where camera_zone.cpp's
  static initializer ends it; portrait_arc.cpp's `_GLOBAL_$I$` ends it. The cut between them is
  by role (2026-12-10): it could lie from 0x1E55D0 (after StartTurret) to 0x1E6188
  (CreateArcLight); it is at 0x1E5E70.
- **src/sdk/iop_reset.cpp** (0x1F9AD8 to 0x1F9EE8), **src/sdk/mpeg_decoder.cpp**,
  **src/sdk/mpeg_ipu_decode.cpp.** Each lies between two exact edges with no evidence of a
  boundary inside it, and could be several objects.
- **src/sdk/mpeg_bit_reader.cpp** (0x2115C0 to 0x2117D0). Both edges are chosen: the MPEG
  library's DMA code before it never calls it and the IPU library's transfers start at 0x2117D0,
  but no data or padding decides either edge.
