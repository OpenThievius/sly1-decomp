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
ConstructWarpMenuStaticsAtStartup, proves that end; portrait_window.cpp's ends the file before
the range). Retail shows no padding or other file edge inside it, so it could have been one file.
It is cut by role, and every cut inside it is a choice:

| Cut | Between | Could lie | Evidence |
|---|---|---|---|
| 0x1E9088 | raleigh_boss.cpp, element_stack.cpp | 0x1E8DB0 to 0x1E9088 | the boss's last data (ChooseRaleighBossState's FLT_MAX at 0x24E66C, g_raleighBossLinks) is read before 0x1E8DB0, g_elementStack from 0x1E9088 |
| element stack's end | element_stack.cpp, world_update.cpp | 0x1E98E8 to 0x1E9B30 | SetElementStackState, the last reader of the stack's .rodata, ends at 0x1E98E8; the next file's first datum (StepMemoryChecksum's g_memoryChecksumFailed) is read from 0x1E9B30 |
| math helpers' start | world_update.cpp, math_helpers.cpp | 0x1EA118 to 0x1EB460 | UpdateWorldBrightness, the last reader of the world value's ramps, ends at 0x1EA118; Mz. Ruby's first datum is read from 0x1EB460; the helpers' data (g_unitRange) between is read only by InitMzRubyDodgeCollider (from 0x1EB460) and other files |
| math helpers' end | math_helpers.cpp, mz_ruby_boss.cpp | 0x1EA118 to 0x1EB460 | as above; the data between the two neighbors' goes with the helpers |
| Mz. Ruby's end | mz_ruby_boss.cpp, vector_math.cpp | 0x1ED558 to 0x1EE560 | AppendMzRubyTimelineEntry, the last reader of her data, ends at 0x1ED558; the VIF writer's g_unpackBytesPerElement is read from 0x1EE560 |
| vector helpers' end | vector_math.cpp, vif_writer.cpp | 0x1ED558 to 0x1EE560 | the vector helpers (0x1ED650 to 0x1EE318) have no data |
| VIF writer's end | vif_writer.cpp, liquid_volume.cpp | 0x1EE5C8 to 0x1EF868 | WriteVifUnpackHeader, the last reader of its data, ends at 0x1EE5C8; the patrol stops' g_patrolStopLinks is read from 0x1EF868, with no data between |
| liquid volume's and visibility area tree's edges | vif_writer.cpp to patrol_stop.cpp | 0x1EE5C8 to 0x1EF868 | neither file has data |
| patrol stops' end | patrol_stop.cpp, screen_fade.cpp | 0x1EF8C0 to 0x1EFEE0 | StartPatrolStop, the only reader of their data, ends at 0x1EF8C0; g_screenFade is read from 0x1EFEE0 |
| 0x1F0468 | screen_fade.cpp, warp_menu.cpp | 0x1F0468 or 0x1F0490 | StartLevelFade, the last reader of the fade's data, ends at 0x1F0468; IsWarpEntryAvailable at 0x1F0490 is the first reader of warp_menu.cpp's; GetCurrentWarpEntry lies between and goes with the warp entries |

## The other files

- **src/game/shadow_caster.cpp, src/game/active_set_solver.cpp.** active_set_solver.cpp's .rodata
  provably starts a file: g_packetWriterVtable, the vtable of packet_writer.cpp's PacketWriter,
  lies just before PivotActiveSet's jump table at 0x24A100, and a file's vtables follow all of its
  literals and jump tables. shadow_caster.cpp's .data provably starts a file:
  g_unitSquareToClipMatrix is 16-aligned (read with lqc2), and packet_writer.cpp's .data starts at
  0x261F14, 4 mod 16, so the matrix cannot lie inside it; the 8 zero bytes before it are the
  linker's padding. Its one reader is DrawShadowCasterParts (0x1533A8), the draw callback that
  QueueShadowCasterDraw, just before it, queues; so the two are one file and the cut comes after
  them (by role). It could lie from 0x153528 to 0x153A50 (PivotActiveSet, the jump table's
  reader); it is at 0x153528, InitActiveSetSolver.
- **src/game/agent.cpp, src/game/guard_squad.cpp.** No file edge shows between the guards and
  their squad: their .rodata and .data run on with no padding and neither has a static
  initializer. The agent's last data (PickAgentAssignedTarget's FLT_MAX at 0x24DA90,
  DeliverAgentAttackHits' g_agentHitMaxSpeed) is read before 0x1CB328, the squad's first
  (g_guardSearchTimeRange) from 0x1CBEE8: the cut could lie from 0x1CB328 to 0x1CBEE8. It is at
  0x1CB5B8, CreateGuardSquad, where class 0x08's methods end and class 0x89's begin.
- **src/game/chicken_hunt_agent.cpp, src/game/opening_credits.cpp, src/game/lu_solve.cpp**
  (with camera_controller.cpp and chicken_hunt.cpp). chicken_hunt.cpp's .rodata provably starts
  a file: UpdateChickenFleeGoal's FLT_MAX lies on 16 at 0x249EF0, after 12 zero bytes that follow
  UpdateTargetCameraController's last jump table (camera_controller.cpp's .rodata, 0x249EA0 to
  0x249EE4). In the code, any function start from 0x14A7B8 to 0x14B6A8 links to the same bytes:
  the functions between read no .rodata or .data of either file, and the one .bss they use,
  g_chickenCounter, can be a file's whole .bss. Built whole, the cuts at 0x14A7B8, 0x14A888,
  0x14ABD0, 0x14B608 and 0x14B6A8 all printed `MATCH`. The functions between are three files cut
  by role: camera_controller.cpp ends at 0x14ABD0, where the opening credits begin (its start could
  lie from 0x14A7B8 to 0x14ABD0); the opening credits' end and the symmetric solve's start could lie
  from 0x14AF38 to 0x14B0C0; the symmetric solve's end, at 0x14B550, could lie up to 0x14B6A8.
  chicken_hunt_agent.cpp (0x14B550 to 0x14B6A8) could as well open chicken_hunt.cpp.
- **src/game/aim_blend_grid.cpp, src/game/rat.cpp, src/game/rail.cpp, src/game/vault.cpp,
  src/game/collectible.cpp.** Both ends of each of the rail, the rat and the vault are by role
  (2026-12-13). collectible.cpp starts at swamp_skiff.cpp's end (its .data at 0x26A908); its .data
  starts on 16, 8 bytes after swamp_skiff.cpp's, which a unit of the collectibles' floats alone
  (aligned to 4) would not do, so the collectibles, the padlocks and key locks and the
  clue bottles (UpdateCollectible, 0x198BD8, to CollectClueBottle, 0x1999D0) are one file. The cut
  to the vault could lie from 0x199AF0 to 0x19A1E0 (StartVault, the first reader of its .data);
  it is at 0x19A148, where the vault's methods begin. The vault's end could lie from 0x19AB78
  (after ControlVaultDials, the last reader of its .rodata) to 0x19AF00 (InitRail, the reader of
  the FLT_MAX after its jump tables, which can start rail.cpp's .rodata on 4 or end the vault's);
  it is at 0x19AF00. The rail's end could lie from 0x19AF38 (after InitRail) to 0x19B0A0
  (LoadRat, the first reader of the rat's .data); the 8 zero bytes before the rat's first jump
  table are there either way. The rat's end could lie from 0x19C3D0 (after SetRatState, the last
  reader of its .rodata) to 0x19C728 (StartAimBlendGrid, the first reader of the grid's .data);
  the cut is where the grid's methods begin. The grid ends where draw_requests.cpp starts
  (0x19D410, its .data at 0x26ABF0).
- **src/game/aim_reticle.cpp, src/game/turret_van.cpp, src/game/perch_curve.cpp,
  src/game/robo_falcon.cpp.** perch_curve.cpp's start is proved: raccoon_logo.cpp ends
  with its `_GLOBAL_$I$` at 0x180E90. Its end is by role: none of its functions, nor InitTurretVan
  after them, reads .rodata or .data, and StartTurretVan is the first reader of turret_van.cpp's,
  so the cut could lie at 0x180EE8, 0x180F20, 0x180F68 or 0x180F98; it is at 0x180F68. The
  turret van's last read of .data is ThrowPlayerFromTurretVan's and of .rodata SetTurretVanMode's
  (the FLT_MAX at 0x24B168); the reticle's first of both is SteerTurretVanReticle's; so the cut
  between them could lie at 0x181BC8, 0x181D28, 0x181D88, 0x181DA8 or 0x181ED0 (it is at
  0x181ED0). The reticle and the robo-falcon read neither side's .data and have no .rodata there:
  that cut could lie from 0x1821B0 to 0x182470 (it is at 0x182470). The robo-falcon ends at
  base_object.cpp's proved start (0x182C18).
- **src/game/base_object.cpp, src/game/light.cpp.** base_object.cpp's start is proved (0x182C18).
  The cut to the lights is by role: SuppressScriptEvent reads the pair's only .rodata, a jump
  table, and neither has .data, so it could lie from 0x1837E0 to light.cpp's end; it is at
  0x183CC8, InitLight, where the light's methods begin.
- **src/game/binocucom.cpp.** Its static initializer's `_GLOBAL_$I$`
  (ConstructBinocucomStaticsAtStartup) ends it, and its .rodata starts a file on 16 at 0x249CA0
  (the compass's first string, aligned to 8, would follow curve_segment.cpp's FLT_MAX at
  0x249C98 in one file). Its start in the code could be any function start from 0x130F48 (after
  FindShortestHermiteDuration, the FLT_MAX's reader) to 0x131198 (SetupBinocucomScreen, the
  first reader of its .data); it is at InitNotchedEdge, whose notched edges only the Binocucom
  draws. No signal shows a cut inside it.
- **src/game/breakable.cpp, src/game/face_tree.cpp, src/game/switch.cpp.** Both cuts are by role.
  The breakables' only datum is TakeBreakableContents's jump table and the face tree's are the
  stand-in nodes ClassifySphereInFaceTree reads: the first cut could lie from 0x13D068 to
  0x13E430; it is at CollectFaceTreeSpans (0x13DFD8). The second could lie from the linker remnant
  func_0013E650 to FindNearestSwitchSlidePoint (0x13F8A0), the first reader of the switch's
  .rodata; it is at FindTriggerClips (0x13E7C0). g_discSectorCheckState (0x2613EC) is the disc
  check's, but disc_access.cpp's .data is on 8 at 0x2613F0, so the word before it is in another
  file: it is switch.cpp's .data, and could as well end face_tree.cpp's.
- **src/game/buffered_stream.cpp, src/game/world_contacts.cpp, src/game/blend_animation.cpp,
  src/game/particle_system.cpp.** buffered_stream.cpp starts at binocucom.cpp's proved end. The
  cut to the world's contact pairs could lie from 0x138550 to 0x1385A0 (neither side reads data
  of its own). The contact pairs (0x1385A0 to 0x138FF0) and the blend animations (0x138FF0 to
  0x139B70) have no data of their own: their edges follow the change of role. The contact pairs
  build at -mvu0-use-vf0-vf30, which nothing in the two files beside them contradicts
  (matching/docs/toolchain/README.md, "Flags and options"). No function before
  0x139C38 reads .rodata or .data, so the cut to the particle systems could lie from 0x139B38 to
  0x139C38. particle_system.cpp ends at explosive.cpp's proved start.
- **src/game/camera_zone.cpp, src/game/volume_tree.cpp, src/game/world_load.cpp,
  src/game/text_format.cpp, src/game/string_helpers.cpp, src/game/threads.cpp.** text_format.cpp
  starts at sprint_commentary.cpp's end. camera_zone.cpp's .data provably starts at 0x275970:
  g_threadIds ends at 0x275968, where g_followCameraSightCheckDelay (aligned to 4) would follow in
  one file; retail has 8 bytes of zeros and puts it on 16. CreateRenderThread, the last reader of
  g_threadIds, ends at 0x1E2420, where the camera zones begin. The other cuts are by role:
  - The string helpers and the threads: text_format.cpp's last data (FormatConversionArg's jump
    table at 0x24E4A0, g_hexDigits) is read before 0x1E1DB8, the strings have none and the threads'
    (g_threadIds, 0x275958) is read by CreateRenderThread, so either cut could lie from
    FormatToOutputBuffer (0x1E1DB8) to CreateRenderThread (0x1E2398). They are at 0x1E2100,
    GetStringLength, and 0x1E2268, CreateLockSemaphore.
  - The volume tree and the world load: the camera's data is read before 0x1E4C48,
    g_worldLoadRequest from ReloadLevel (0x1E5278), so each could lie from 0x1E4C48 to 0x1E5278:
    volume_tree.cpp, which has no data, is ReadVolumeTree to IsPointInsideFaceTree (0x1E4C48 to
    0x1E4E38), and world_load.cpp starts at the request's constructor. Its static initializer ends
    it; turret.cpp starts there.
- **src/game/chain_link.cpp, src/game/hover_blaster.cpp.** Cut by role. The chain's one datum
  (g_chainLinkDefaultTipOffset, 0x275730) is read by InitChainLink, the blaster's first (0x275740)
  by InitHoverBlaster: the cut could lie from 0x1DDD18 to 0x1DE798; it is at 0x1DE798.
- **src/game/submarine.cpp, src/game/chest_hunt.cpp, src/game/pad_pattern.cpp,
  src/game/effect.cpp.** effect.cpp starts at draw_requests.cpp's end; pad_pattern.cpp ends at
  object_pool.cpp's start. The cut at 0x1A3AE0 follows the change of role only, from the effects to
  the submarine (class 0x15). The effects' last .rodata (FLT_MAX at 0x24C9BC) and .data
  (g_glintDistanceAlphaRange) are read before 0x1A3598, the next file's first (0x24C9C0,
  g_submarineLoadLinks) from 0x1A3B20 on, with no padding at either: the cut could lie from
  0x1A3598 to 0x1A3B20, or the two could be one file. The two cuts after it are by role as well,
  with no padding that one file would not leave too. The submarine's last data
  (g_submarineTurnRamp) is read before ResolveSubmarineContact (0x1A4538), the chest hunt's first
  (g_defaultChestHuntTuning) by InitChestHuntManager: the cut could lie from 0x1A4538 to 0x1A4718;
  it is at 0x1A4718, InitChestHuntManager. The chest hunt's last data (g_chestHuntKeyHolderLinks)
  is read by LoadChestHuntKeyHolder, which ends at 0x1A7798, the pad patterns' first
  (g_padPatterns) by StartPadPatternFromTable at 0x1A7CE8: the cut could lie from 0x1A7798 to
  0x1A7CE8; it is at 0x1A7B20, ClaimPadPatternPlayer.
- **src/game/climbable.cpp, src/game/controllable.cpp, src/game/point_graph.cpp,
  src/game/screen_owner.cpp, src/game/point_object.cpp, src/game/murray.cpp,
  src/game/model_part_collider.cpp.** model_part_collider.cpp starts
  at movie_player.cpp's `_GLOBAL_$I$`. From there to the controllable the .rodata and .data
  run on with no padding and no static initializer, so the cuts are by role:
  - model part collider to murray.cpp: g_partFadeRamp (the jump table at 0x24B5F0) is read
    by QueueModelPartDraws, which ends at 0x18FEF8, g_murrayStartLinks by
    StartMurray at 0x18FF28: at 0x18FEF8 or 0x18FF28; it is at 0x18FEF8, InitMurray,
    where class 0x0E's methods begin.
  - murray.cpp to point graph: Murray's last data is read by 0x1903F0 (its jump
    table at 0x24B610 by UpdateMurrayState), the point graph's first from 0x191570 (its
    literal at 0x24B64C by SnapPointToPointGraph; g_turnAngleSearchOrder by FitStepToPointGraph
    at 0x191AC8): from 0x1903F0 to 0x191570; it is at 0x1907E0, GetChildNode, where class
    0x0E's methods end.
  - point graph to screen owner: from 0x191C78 (after FitStepToPointGraph, the last reader of
    g_turnAngleSearchOrder) to 0x191E70 (SetScreenOwner, the first reader of g_screenOwner); it is
    at 0x191E70.
  - screen owner to climbables: only at 0x191EC0. InitClimbableList there is the first reader of
    g_climbableList (0x269BA8, a record on 8), and g_screenOwner (0x269BA4), a word before it,
    cannot start a unit that holds the record.
  - climbables to point objects: from 0x191FD8 (after UnregisterClimbable, the last reader of
    g_climbableList) to the point objects' end; it is at 0x192068, LoadPointObject. The point
    objects have no data.
  - point objects to controllable: controllable.cpp's .data provably starts at 0x269BC0
    (g_climbableList, 0xC bytes, ends at 0x269BB4, where g_cameraFocusHeightRamp, aligned to 8, would lie at
    0x269BB8 in one file; retail puts it on 16). g_climbableList is read last by UnregisterClimbable
    at 0x191FA0, so any function start from 0x191FD8 to 0x192380 (CaptureControllablePose,
    the first reader of 0x269BC0) can begin the next file; it is at 0x1921A8.
- **src/game/collider.cpp, src/game/heap_sort.cpp, src/game/sound_system.cpp,
  src/game/caption_speaker.cpp, src/game/spire_point.cpp, src/game/script_entries.cpp,
  src/game/object_properties.cpp, src/game/spr_transfer.cpp.** collider.cpp starts at
  flashlight_guard.cpp's end; spr_transfer.cpp's static initializer ends it.
  The cuts from the collider to the heap sort at 0x1BE068 and from there to the sound system at
  0x1BE1E8 follow the change of role; the heap sort has no data. The collider's last .rodata
  (0x24D2A0) is read by 0x1BB290 and its last .data (g_anchorPresets) by 0x1BB028, the next file's
  first (0x24D2A8, 0x274720) from 0x1BE1E8 on, with no padding at either: both could lie from
  0x1BB378 to 0x1BE1E8, or the three could be one file. sound_system.cpp's .rodata starts at
  0x24D2A8, off 16, so it holds no jump table and the jump tables from 0x24D3C0 begin another file,
  object_properties.cpp's or one before it with no .rodata. The files between are cut by role:
  - sound system to caption speakers, and those to spire points: from 0x1C0F30 to InitSpirePoint
    (0x1C10A8), as the caption speakers have no data and InitSpirePoint's FLT_MAX (0x24D3B4, on 4)
    is the spire points' only literal; at 0x1C0F30, InitCaptionSpeaker (class 0x66), and
    0x1C10A8 (class 0x81).
  - spire points to script entries, and those to object properties: from 0x1C10D8 (after
    InitSpirePoint) to ReadPropertyValue (0x1C15D8, the first jump table's reader), as the script
    entries have no data; at 0x1C1190, and at 0x1C14C0,
    FindPropertyDescriptor.
  - object properties to scratchpad transfers: from GetObjectProperty (0x1C21A0) to 0x1C2430,
    StartToSprChain, the first reader of the .data (g_sprTransfers at 0x2748F0), which the static
    initializer at the end builds; at 0x1C2430.
- **src/game/cone_guard.cpp, src/game/display.cpp, src/game/texture_upload.cpp,
  src/game/sneak_targets.cpp.** cone_guard.cpp starts at placed_object_model.cpp's proved end (its
  static initializer); its four methods read no .rodata or .data, so the cut to the display could
  lie from 0x167F10 to 0x168130. The display's .data and .bss are read by its functions only, in
  their order; the cut to the texture upload could lie from 0x168B68 to 0x168D00, the one to the
  target lists from 0x169B18 to 0x169C58 (none of the three reads another's data).
  sneak_targets.cpp ends at selection_menus.cpp's start.
- **src/game/conveyor_belt.cpp, src/game/pickup.cpp.** Cut by role. The belt has no data, and
  LoadPickup is the first reader of the pickups': the cut could lie from 0x146100 to 0x1463C0; it
  is at 0x146340, InitPickup.
- **src/game/alarm.cpp, src/game/placed_object.cpp, src/game/code_checksum.cpp,
  src/game/animation.cpp, src/game/teleport_volume.cpp, src/game/stream_reader.cpp,
  src/game/object_class.cpp, src/game/curve_segment.cpp.** alarm.cpp's start is an
  edge retail proves. No boundary signal shows its end; the cut was decided on 2026-11-12 by
  loop.c's threshold: curve_segment.cpp builds at -mvu0-use-vf0-vf30 with a threshold of 94,
  placed_object.cpp at the default (79). FindShortestHermiteDuration comes within 6 lines
  of retail only at N = 29 to 31 (179 lines at the default), while SampleAnimationFrameChain
  (animation.cpp) matches only up to N = 25 and AccumulateFrameChain up to 21
  (matching/docs/toolchain/loops.md, "The threshold by function"). By the data the cut could lie
  from 0x12E5D0 to 0x130C58 (.rodata from FindShortestHermiteDuration's FLT_MAX at
  0x249C90, on 16 after RunSeekAnimationEvents's jump table; no .data or .bss), and N allows any
  start after SampleAnimationFrameChain; it is at 0x130168, where the curves begin.
  The six cuts before it are by role, each where its data separates:
  - alarms to placed object: from alarm.cpp's start to InitPlacedObject (0x123ED0), the first
    reader of the default springs; at 0x123DC0, after the alarm's methods.
  - placed object to code checksum: from GetOutlinePulsePreset (0x12B128), after the outline
    pulses' last reader, to UpdateCodeChecksum (0x12B760), the only reader of g_checksumMismatch;
    at InitCodeChecksum (0x12B6B8), after the linker remnant func_0012B6A0.
  - code checksum to animations: from 0x12B868 (InitAnimationModule, an empty function that could
    end the checksum's file) to ReadAnimationEvents (0x12BC38), the first jump table's; at 0x12B868.
  - animations to teleport volume to stream reader to object class: none of the last three has
    data, so each cut could lie from 0x12E5D0, after RunSeekAnimationEvents's jump table, on; they
    are at 0x12F840, 0x12FCF0 and 0x1300E8, where each role begins.
- **src/game/flashlight_beam.cpp, src/game/bee.cpp, src/game/font.cpp,
  src/game/render_frame.cpp, src/game/activation_group.cpp, src/game/game_progress.cpp,
  src/game/collision_mesh.cpp, src/game/gif_writer.cpp, src/game/vertex_batch.cpp.**
  The beam's end, at the bee, is by role. The font's .rodata is the two vtables of its classes (g_fontMethods), which
  end the range's .rodata at 0x24A2D0, consistent with the file but not proving its start. The
  cut from the bee could lie from 0x15C0A0 to 0x15C178, the one to the render frames
  from 0x15E5F0 to 0x15E6A8 (the font's .data ends before g_gsPacketWriter). The render frames'
  end is certain (the constructor list names ResetPacketWriters). gif_writer.cpp's .rodata
  is GifWriter's vtable, which ends at 0x24A710, so the FLT_MAX after it starts
  placed_object_model.cpp's. The cuts between the render frames and the models are by role:
  - activation groups (no data) to game progress: up to GetLevelName (0x160148), the first reader
    of the progress's data; at InitGameSession (0x160070).
  - game progress to collision meshes to GIF writer: from 0x160E80, after LoseLife, to the GIF
    writer's constructor (0x1611B8), which reads the vtable; at those two ends, as the collision
    meshes have no data.
  - GIF writer to vertex batch to models: from 0x1612E8, after GifWriter::Close, the method the
    vtable follows, to 0x162890, ReadPlacedObjectModel; the vertex batch starts at its constructor
    (0x1619C0) and the models at CollectModelAnimators (0x162810), which only they call.
- **src/game/effect_spawner.cpp, src/game/triggered_effect.cpp, src/game/crossfade_animator.cpp,
  src/game/object_fade.cpp, src/game/screen_flash.cpp, src/game/object_finder.cpp,
  src/game/flashlight_beam.cpp.** effect_spawner.cpp's start is exact. From there to the bee was one
  file until 2026-12-23; it is seven, cut by role, as no signal shows a boundary inside. Only the
  spawner, the triggered effects and the finder have data, which each of them alone reads:
  - spawner to triggered effects: from 0x157E00 (SpawnFromSettings) to 0x1590A0 (SpawnEffectBurst,
    the reader of the jump table at 0x24A150 and of g_burstSpeedScaleRange); at 0x1585F8,
    StartTriggeredEffect.
  - triggered effects to the finder, with the crossfade animator, the object fades and the screen
    flash between them, which have no data: from 0x159478 (FindOrGroupTriggeredEffects) to 0x159F48
    (CollectObjectInSearchScope, the reader of the jump table at 0x24A170). The cuts are at
    0x159680, 0x159AD0, 0x159CA0 and 0x159F20, where each one's functions begin.
  - finder to flashlight beam, which has no data: from 0x15A198 (GatherObjectsWithId) on; at
    0x15A8B8, InitFlashlightBeam.
- **src/game/element_stack.cpp.** See the range 0x1E88D0 to 0x1F2758.
- **src/game/explosive_shot.cpp, src/game/movie_player.cpp.** Cut by role. The shots' data
  (g_explosiveShotLinks, g_homingShotLookahead) is read by their own functions and g_movieTitles
  (0x2699C0) first by GetMovieTitle: the cut could lie at 0x18E410 or 0x18E480; it is at 0x18E410,
  FindMovieIndex. movie_player.cpp's static initializer proves its end.
- **src/game/explosive_hat.cpp, src/game/output_buffer.cpp, src/game/vehicle.cpp,
  src/game/player_contact.cpp, src/game/vehicle_effects.cpp, src/game/vehicle_update.cpp.** No file
  edge shows from player_contact.cpp's start (0x1D62E0) to vehicle_effects.cpp (0x1D8E40):
  the .rodata and .data run on with no padding and no static initializer. The player's last data
  (g_swimSurfaceRamp) is read by ApplyPlayerLiquidContact, which ends at 0x1D6CB0, the hat's
  first (g_explosiveHatSpinRate) by StepExplosiveHat at 0x1D6DD8: the cut could lie at 0x1D6CB0,
  0x1D6DA0 or 0x1D6DD8; it is at 0x1D6CB0, DropPlayerExplosiveHat. The hat's last data is read by
  StepExplosiveHat, which ends at 0x1D7018, the vehicle's first by InitVehicle at
  0x1D73A8; the buffer's one datum, the "%s" at 0x24DC90, comes before the vehicle's
  .rodata (0x24DC94), so the output buffer could belong to either neighbor; it is cut by role
  (0x1D7100 to 0x1D73A8), after the linker remnant func_001D70E8. The cut before
  vehicle_effects.cpp follows that file's own flags (loop.c's threshold), which no boundary
  signal shows; the cut after it is a choice too, and world.cpp's end is proved.
- **src/game/material.cpp, src/game/material_animator.cpp, src/game/shift_jis.cpp,
  src/game/sky_dome.cpp, src/game/slot_pool.cpp, src/game/state_walker.cpp,
  src/game/flashlight_guard.cpp.** No file edge shows between them: no static initializer, and no
  padding that one file would not leave too. All the cuts are by role:
  - materials to material animators: from ConvertHsv255ToRgb255 (0x1B4580) to GetAnimatorSize
    (0x1B4920, the reader of the first jump table after the materials' .rodata); at 0x1B4878,
    StepAnimators.
  - material animators to Shift-JIS: AimEyeAnimator is the last reader of the animators' data (its
    ramp at 0x24D268, the strip tables at 0x274548), MapAsciiToShiftJis of the first after it
    (0x274588): at the linker remnant func_001B5B48 or at 0x1B5B58; at 0x1B5B58.
  - The sky dome, the slot pools and the state walkers have no data. The last of the Shift-JIS data
    is read by MapAsciiToShiftJis, which ends at 0x1B5C40, the guard's first
    (g_flashlightSightPointsAlerted) by CanFlashlightGuardSeeTarget at 0x1B7280: each of the four
    cuts could lie from 0x1B5C40 to 0x1B7280. They are at 0x1B5CD8, StartSkyDome, 0x1B5D80,
    BuildFreeList, 0x1B5F50, LoadStateGraph, and 0x1B6EC8, InitFlashlightGuard, where class 0x09's
    methods begin. The guard's end is collider.cpp's start.
- **src/game/light_groups.cpp, src/game/target_aim_pose_source.cpp, src/game/main_loop.cpp.** No
  signal shows a boundary between them; they are cut by role. The light groups' last data
  (g_lightGroups) is read by CollectLightsForSphere, the pose source's (g_defaultAimYawCurve on) by
  InitTargetAimPoseSource right after it, so that cut can lie only at 0x185358. No function after
  it reads data before RunMainLoop: the main loop could start from AssignAimTarget (0x1853F0) to
  RunMainLoop (0x185758), where it does.
- **src/game/oscillator.cpp, src/game/transform_object.cpp, src/game/arrival_point.cpp,
  src/game/level_exit.cpp, src/game/camera_shot.cpp, src/game/contact_hazard.cpp.** One file until
  2026-12-23; it is six, one for each object class or pair of them, cut by role. No signal shows a
  boundary inside, and the only data are two jump tables, ComputeOscillatorDisplacement's (0x24E840)
  and UpdateLevelExit's (0x24E860). The cuts at 0x1F39F8, 0x1F3C38 and 0x1F4378 could lie from
  0x1F2EF0 to 0x1F4AE0, those at 0x1F4E18 and 0x1F4F70 anywhere from 0x1F4E18 on.
- **src/game/level_exit.cpp, src/sdk/library_state.c.** level_exit.cpp's .rodata range runs to
  0x24E980, where library_state.c's begins; after its jump table it holds the character class
  table (0x24E878 to 0x24E979), which could be this file's, library_state.c's or a library
  file's of its own. library_state.c's string at 0x24E980 lies after level_exit.cpp's .rodata,
  so the record is in a later file, of the libraries. Where it starts in .data is a choice: the
  strings from 0x276658 to 0x27667C, which nothing reads, could end warp_menu.cpp or start this
  file (they stay in warp_menu.cpp). Its place in the code is a choice too: any point from
  0x1F59C4 to 0x1F6900 links the same; it is at 0x1F6900.
- **src/game/dart.cpp, src/game/step_sequence.cpp, src/game/assist_controller.cpp,
  src/game/object_list.cpp, src/game/packet_writer.cpp, src/game/shadow_caster.cpp.** From
  dart.cpp's start to 0x1533A8 (now inside shadow_caster.cpp) was one file until 2026-12-10; it is
  six, cut by role. No signal shows a boundary inside: no static initializer, and no gap in
  .rodata or .data that one file would not leave too. Each part's .rodata and .data are read only
  by its own functions, so each cut lies where the data separates:
  - darts to step sequence: from 0x150338 (after FreeEarliestStuckDart, its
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
- **src/game/hook_spot.cpp, src/game/two_bone_chain.cpp.** Cut by role. LoadHookSpot (0x16C4B8)
  and the two draw methods after it read no data, nor does the solver: the cut could lie from
  0x16C4B8 to two_bone_chain.cpp's end; it is at 0x16C528, SolveTwoBoneChain. The hook's FLT_MAX
  (0x24A7DC, InitHookSpot's) is hook_spot.cpp's .rodata; the two limits after it, which nothing
  reads, could end that file's or be two_bone_chain.cpp's, where they are.
- **src/game/load_progress.cpp, src/game/pause_menu.cpp, src/game/object_group.cpp,
  src/game/swamp_skiff.cpp.** pause_menu.cpp's static initializer proves its end (0x1963D8). Its
  start is by role: the loading bar has no data, and GetMenuChoiceLabel (0x193598) is the first
  reader of the menu's, so the cut could lie from 0x193210 to 0x193598; it is at 0x193598. So is
  the cut from the object groups to the skiff: LoadObjectGroup reads the FLT_MAX at 0x24C860,
  InitSwampSkiff the skiff's first data, so it could lie from 0x196810 to 0x196938; it is at
  0x196938.
- **src/game/object_pool.cpp, src/game/panda_king_boss.cpp, src/game/screen_element_set.cpp,
  src/game/screen_element.cpp.** From object_pool.cpp's start (after pad_pattern.cpp) to 0x1AA268
  was one file until 2026-12-10; it is three, cut by role. Its end is proved: screen_element.cpp's
  .rodata starts a file on 16 at 0x24CBD0 (its first string, aligned to 8, would follow the
  FLT_MAX at 0x24CBC8 in one file). No signal shows a boundary inside: the object pool's end and
  both ends of the Panda King could be any function start from 0x1A80E0 (after InitObjectPool)
  to 0x1A9C68 (InstallScreenElements); the cuts are at 0x1A98F8 and 0x1A9C68. The screen objects
  and g_elementPlaces before them (0x26C3E0) are screen_element.cpp's: its static initializer
  (0x1AEA70) constructs g_leftPortrait, g_rightPortrait and g_openingCredits, whose arrays of
  objects with colors give its three loops without a body, before its five frame styles. So
  screen_element_set.cpp has no .data. In the code that cut lies at 0x1AA268 or 0x1AA298, by role. Before StepTimer no signal shows a cut in
  screen_element.cpp.
- **src/game/player_air.cpp, src/game/leap_target_point.cpp, src/game/raccoon_logo.cpp.** Cut by
  role. g_leapTargetPointList (0x264088) lies between the player's data and the logo's, and
  ControlPlayerInAir reads it too. With the list its own, leap_target_point.cpp can start only at
  0x17FD48, InitLeapTargetPointList; its end could lie from 0x17FE00 to 0x17FE90; it is at
  0x17FE90, InitRaccoonLogo.
- **src/game/player_blend.cpp, src/game/player_hurt.cpp.** player_blend.cpp starts at the edge
  after power_up.cpp; player_hurt.cpp ends at the edge before player_contact.cpp. The cut between
  them is by role (2026-12-13). Each side's data is read only by its own functions: the last of
  the blends' readers is CreateStrafeBlend (0x1D4148, jtbl_0024DBD0), the first of the hurt
  file's ResolvePlayerRingAnchors (0x1D4848, g_playerRingAnchors at 0x274FC0) or, without it,
  StepPlayerHurt (0x1D48E8). The next .rodata is on 16 at 0x24DBF0 and both possible .data
  starts are on 16, so the cut could lie from 0x1D4348 to 0x1D48E8; built whole, the cuts at
  0x1D4348, 0x1D4848 and 0x1D48E8 all printed `MATCH`. It is at 0x1D4848. The rings cannot be a
  file of their own from 0x1D5650: such a unit's .data is on 8 and would start at 0x275070,
  leaving g_ringFillAngleStep in the file before, and that build differed.
- **src/game/layer_sum_pose_source.cpp, src/game/player_aim.cpp.** One file until 2026-12-23, cut by
  role: the pose source's two methods have no data, and SetPlayerCaneMode after them (0x1C61E0) is the
  first reader of player_aim.cpp's, so the cut could lie from 0x1C5F18 to there; it is at 0x1C61E0.
- **src/game/object_loading.cpp, src/game/anim_curve.cpp, src/game/pose_source.cpp.** One file until
  2026-12-23; it is three, cut by role. No signal shows a boundary inside, and each part alone reads its
  jump tables, and the pose sources g_morphRampProfile. The curves' start could lie from 0x11EC40
  (ReadPropertyRecords) to 0x121160 (CreateScalarCurve, the reader of the jump table at 0x249970); it is
  at 0x11EE70, FindCurveSegment. The pose sources' could lie from 0x121228 to 0x1218C0
  (ApplyPoseSourcePosition, the first reader of their .rodata); it is at 0x121228, CreatePoseSource.
- **src/game/raleigh_boss.cpp.** Its start is portrait_window.cpp's `_GLOBAL_$I$`; its end, see the
  range 0x1E88D0 to 0x1F2758.
- **src/game/script_builtins.cpp, src/game/script_machine.cpp.** script_machine.cpp's .rodata
  provably starts a file: EvalScriptAssert's "Splice assert: " lies on 16 at 0x249200 after 12
  zero bytes following GetScriptElement's jump table (ending at 0x2491F4), where a literal
  of the same file would lie at 0x2491F8. Its end is its `_GLOBAL_$I$` (0x11AE38). In the code,
  the data allows any start after GetScriptElement (0x1159B8) up to EvalScriptAssert
  (0x118F48); the cut is at EvalScriptVariable (0x118D48), after SampleScriptAnimation, the last
  built-in, and the quadword helpers. The .data cut is a choice too: g_scriptCollector (0x259F38),
  which script_machine.cpp's static initializer constructs, is that file's;
  g_scriptMathFunctions and g_scriptBuiltins stay with the built-ins.
- **src/game/player_leap.cpp.** Its .rodata provably starts a file: ChooseTargetArcTime's FLT_MAX
  lies on 16 at 0x24AFA0, 12 zero bytes after GetPlayerSequencePermissions's jump table (0x24AF50 to
  0x24AF94). In the code its start could lie from after GetPlayerSequencePermissions (0x177EE0) to
  ChooseTargetArcTime (0x178678): the functions between read neither file's .rodata, and the .data
  allows every start in that range. It is at ComputeTargetArc (0x1782C0), after the linker
  remnant func_001782A8 that ends player.cpp: the functions before it are class 0x07's methods
  and the player's activation queue, those from it on all compute, time, score or choose a leap.
- **src/game/texture_projector.cpp, src/game/path_curve_object.cpp.** Cut by role. The path-curve
  object has no data: the cut could lie from 0x1B2640 to its end; it is at 0x1B2840,
  LoadPathCurveObject.
- **src/game/turret.cpp, src/game/portrait_window.cpp.** turret.cpp starts where world_load.cpp's
  static initializer ends it; portrait_window.cpp's `_GLOBAL_$I$` ends it. The cut between them is
  by role (2026-12-10): it could lie from 0x1E55D0 (after StartTurret) to 0x1E6188
  (CreatePortraitLight); it is at 0x1E5E70.
- **src/game/vehicle_update.cpp, src/game/world.cpp, src/game/world_builtins.cpp.** One file until
  2026-12-23; it is three, cut by role. No signal shows a boundary inside; world_builtins.cpp's end is
  proved. The vehicle's last data (g_wheelReturnRamp) is read before 0x1DAA18 (DrawVehicle), the world's
  first by ReadLevelFileHeader at 0x1DB928: the cut could lie from the one to the other; it is at 0x1DB480,
  InitWorldHashLists. The cut to the script functions could lie from 0x1DCEA0 (LoadWorld) on, as they
  read only g_currentWorld of the world's data; it is at 0x1DD5F8, SetWorldAmbientMidLevel. The world
  itself cannot be cut: the level header's globals follow the default lights' and the clip planes' in
  .data, while its functions come first in the code.
- **src/sdk/iop_reset.cpp** (0x1F9AD8 to 0x1F9EE8), **src/sdk/mpeg_decoder.cpp**,
  **src/sdk/mpeg_ipu_decode.cpp.** Each lies between two exact edges with no evidence of a
  boundary inside it, and could be several objects.
- **src/sdk/mpeg_bit_reader.cpp** (0x2115C0 to 0x2117D0). Both edges are chosen: the MPEG
  library's DMA code before it never calls it and the IPU library's transfers start at 0x2117D0,
  but no data or padding decides either edge.
