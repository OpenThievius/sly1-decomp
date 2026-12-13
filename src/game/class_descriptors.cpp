// SPDX-License-Identifier: CC0-1.0
// A file of data only: the class descriptors (include/class_descriptor.h) and the method tables
// of the other objects, those of animation curves, attachments, paths, screen elements, cursor
// animators and effects. Each class's group sits with the other classes whose methods are in the
// same file. Named after what it holds.
#include "common.h"
#include "class_descriptor.h"
#include "class_id.h"
#include "anim_curve.h"
#include "attachment.h"
#include "path_curve.h"
#include "screen_element.h"
#include "cursor_animator.h"
#include "alarm.h"
#include "base_object.h"
#include "camera.h"
#include "camera_positioned_object.h"
#include "chain_link.h"
#include "chicken_hunt.h"
#include "clockwerk_head.h"
#include "code_checksum.h"
#include "collider.h"
#include "color_fade.h"
#include "colored_triangle_set.h"
#include "cone_volume.h"
#include "contact_tracker.h"
#include "contactless_collider.h"
#include "crab.h"
#include "decoy.h"
#include "draw_forwarding_collider.h"
#include "effect_owner.h"
#include "effect_spawner.h"
#include "entry_queue.h"
#include "entry_table_object.h"
#include "guard_squad.h"
#include "hideout.h"
#include "id_filter_object.h"
#include "id_linked_object.h"
#include "id_lookup_object.h"
#include "level_exit.h"
#include "liquid_volume.h"
#include "listed_collision_part.h"
#include "lookup_object.h"
#include "masked_collider.h"
#include "mz_ruby_timeline.h"
#include "object_creator.h"
#include "object_cycler.h"
#include "object_group.h"
#include "object_pool.h"
#include "object_set.h"
#include "oscillator.h"
#include "particle_system.h"
#include "path_curve_object.h"
#include "pickup.h"
#include "placed_object.h"
#include "point_graph_object.h"
#include "point_object.h"
#include "pooled_object.h"
#include "rat.h"
#include "scaled_offset_object.h"
#include "security_device.h"
#include "signal_repeater.h"
#include "sound_state_object.h"
#include "souvenir_display.h"
#include "state_graph.h"
#include "state_walker_group.h"
#include "state_walker_object.h"
#include "switch.h"
#include "switched_collider.h"
#include "target_follower.h"
#include "tiki_torch.h"
#include "transform_object.h"
#include "treasure_chest.h"
#include "trigger_volume.h"
#include "value_list_object.h"
#include "warp_page.h"
#include "world.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "functions/agent_registration.h"
#include "functions/anim_record.h"
#include "functions/portrait_arc.h"
#include "functions/turret.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/explosive.h"
#include "functions/aim_spot.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/colored_triangle_set.h"
#include "functions/commentary_best_time.h"
#include "functions/cone_guard.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/entry_queue.h"
#include "functions/signal_repeater.h"
#include "functions/game_progress.h"
#include "functions/swamp_skiff.h"
#include "functions/chicken_hunt.h"
#include "functions/hacking_avatar.h"
#include "functions/item_column.h"
#include "functions/two_bone_chain.h"
#include "functions/main_loop.h"
#include "functions/turret_van.h"
#include "functions/perch_curve.h"
#include "functions/aim_reticle.h"
#include "functions/movie_player.h"
#include "functions/object_cycler.h"
#include "functions/object_set.h"
#include "functions/vault.h"
#include "functions/rail.h"
#include "functions/rat.h"
#include "functions/aim_blend_grid.h"
#include "functions/object_pool.h"
#include "functions/panda_king_boss.h"
#include "functions/screen_element_set.h"
#include "functions/camera_zone.h"
#include "functions/oscillator.h"
#include "functions/chest_hunt.h"
#include "functions/path_curve.h"
#include "functions/path_follower.h"
#include "functions/player_contact.h"
#include "functions/explosive_hat.h"
#include "functions/fire_slug.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/player_swing.h"
#include "functions/power_up.h"
#include "functions/player_hurt.h"
#include "functions/player_air.h"
#include "functions/point_graph.h"
#include "functions/seeking_agent.h"
#include "functions/model_part_collider.h"
#include "functions/climbable.h"
#include "functions/pooled_object.h"
#include "functions/step_sequence.h"
#include "functions/texture_render_object.h"
#include "functions/pose_source.h"
#include "functions/range_record.h"
#include "functions/screen_element.h"
#include "functions/selection_menus.h"
#include "functions/sound_system.h"
#include "functions/pickup.h"
#include "functions/state_walker.h"
#include "functions/flashlight_guard.h"
#include "functions/switched_collider.h"
#include "functions/target_follower.h"
#include "functions/target_lists.h"
#include "functions/binocucom.h"
#include "functions/security_device.h"
#include "functions/hover_blaster.h"
#include "functions/turning_collider.h"
#include "functions/raleigh_boss.h"
#include "functions/world_update.h"
#include "functions/mz_ruby_boss.h"
#include "functions/value_list_object.h"
#include "functions/liquid_volume.h"
#include "functions/patrol_stop.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/muggshot_boss.h"
#include "functions/clockwerk_boss.h"
#include "functions/particle_system.h"
#include "functions/switch.h"

// The elements' setText method: PAL's text is 16-bit.
#ifdef VERSION_EU
#define SET_SCREEN_ELEMENT_TEXT SetScreenElementWideText
#else
#define SET_SCREEN_ELEMENT_TEXT SetScreenElementText
#endif

// g_aimPoseSourceBases: an attachment's table, then the base tables of the four families of animation
// curves (anim_curve.h), in the order of their factories; nothing refers to those four.
struct AttachmentAndCurveBases {
    AttachmentMethods attachment; // 0x00
    PositionCurveVt position;   // 0x28
    RotationCurveVt rotation;   // 0x38
    ScaleCurveVt scale;         // 0x48
    ScalarCurveVt scalar;       // 0x58
};

// The types of PathCurveVt's slots, for the spline's functions, which take a SplinePathCurve.
typedef void (*PathLoad)(PathCurve* self, BufferedStream* stream);
typedef void (*PathSample)(PathCurve* self, f32 t, Vec4* pos, Vec4* dir);
typedef void (*PathDraw)(PathCurve* self, s32 idx, Quad16* matrix, u8* camera, void* color, s32 depthTest);
typedef void (*PathTransform)(PathCurve* self, Mat4A* from, Mat4A* to);
typedef f32 (*PathArcAt)(PathCurve* self, f32 t);
typedef f32 (*PathFill)(PathCurve* self);
typedef void (*PathNearest)(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength);
typedef void (*PathNearestFrom)(PathCurve* self, f32 t, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength);

#include "functions/pause_menu.h"

extern const ClassDescriptor<2> g_unusedClassDescriptor = { NULL, 0x0, 0x0, 0x0, {
    NULL, NULL,
} };
extern const Fn_Table g_cameraControllerMethods[6] = { NULL, NULL, NULL, NULL, (Fn_Table)UpdateIdleCameraController, NULL };
extern const Fn_Table g_targetCameraControllerMethods[6] = { (Fn_Table)ActivateTargetCameraController, (Fn_Table)DeactivateTargetCameraController, NULL, NULL, (Fn_Table)UpdateTargetCameraController, NULL };
extern const Fn_Table g_frameCameraControllerMethods[6] = { (Fn_Table)ActivateFrameCameraController, NULL, NULL, NULL, (Fn_Table)UpdateFrameCameraController, NULL };
extern const Fn_Table g_valueCameraControllerMethods[6] = { (Fn_Table)ActivateValueCameraController, (Fn_Table)DeactivateValueCameraController, NULL, NULL, (Fn_Table)UpdateValueCameraController, NULL };
extern const Fn_Table g_followCameraControllerMethods[6] = { (Fn_Table)ActivateFollowCameraController, (Fn_Table)DeactivateFollowCameraController, (Fn_Table)NoteFollowCameraControllerPushed, (Fn_Table)NoteFollowCameraControllerRemoved, (Fn_Table)UpdateFollowCameraController, NULL };
// The root every chain of parents ends at.
extern const ClassHead g_classRoot = { NULL, 0 };
extern const ClassDescriptor<28> g_objectClass = { &g_classRoot, CLASS_OBJECT, 0, sizeof(BaseObject), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<48> g_placedObjectClass = { &g_objectClass, CLASS_PLACED_OBJECT, CLASS_FLAG_PLACED_OBJECT, sizeof(PlacedObject), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<86> g_colliderClass = { &g_placedObjectClass, CLASS_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Collider), {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    NULL, NULL, NULL, NULL,
    NULL, (Fn_Table)GetBaseCurveLengthAtTime, (Fn_Table)GetBaseCurveTimeAtLength, (Fn_Table)GetPathCurveEndTime,
    (Fn_Table)GetPathCurveEndLength, NULL, NULL, NULL,
    NULL, NULL,
} };
extern const PathCurveVt g_pathCurveKind0Methods = { ReadPathCurve, SamplePathCurveAtTime, SamplePathCurveAtLength, DrawPathCurveSegment, TransformPathCurvePoints, GetPathCurveLengthAtTime, GetPathCurveTimeAtLength, GetPathCurveEndTime, GetPathCurveEndLength, FillPathCurveLengths, FindPathCurveNearestPoint, ProjectOntoPathCurveNearTime, ProjectOntoPathCurveNearLength, NULL };
extern const PathCurveVt g_pathCurveKind1Methods = { (PathLoad)ReadSplinePathCurve, (PathSample)SampleSplinePathAtTime, (PathSample)SampleSplinePathAtLength, (PathDraw)DrawSplinePathSegment, (PathTransform)TransformSplinePathPoints, (PathArcAt)GetSplineLengthAtTime, (PathArcAt)GetSplineTimeAtLength, GetPathCurveEndTime, GetPathCurveEndLength, (PathFill)FillSplinePathLengths, (PathNearest)FindSplinePathNearestPoint, (PathNearestFrom)FindSplinePathNearestTime, (PathNearestFrom)ProjectOntoSplinePathNearLength, NULL };
extern const ClassDescriptor<28> g_pathCurveObjectClass = { &g_objectClass, CLASS_PATH_CURVE_OBJECT, 0, sizeof(PathCurveObject), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadPathCurveObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPathCurveObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_pointObjectClass = { &g_objectClass, CLASS_POINT_OBJECT, 0, sizeof(PointObject), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadPointObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_textPointObjectClass = { &g_pointObjectClass, CLASS_TEXT_POINT_OBJECT, 0, sizeof(TextPointObject), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadTextPointObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_transformObjectClass = { &g_objectClass, CLASS_TRANSFORM_OBJECT, 0, sizeof(TransformObject), {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadTransformObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_arrivalPointClass = { &g_transformObjectClass, CLASS_ARRIVAL_POINT, 0, 0x100, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyArrivalPoint, (Fn_Table)LoadArrivalPoint, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartArrivalPoint, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<48> g_levelExitClass = { &g_placedObjectClass, CLASS_LEVEL_EXIT, CLASS_FLAG_PLACED_OBJECT, sizeof(LevelExit), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadLevelExit, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartLevelExit, (Fn_Table)UpdateLevelExit, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<48> g_lookupObjectClass = { &g_placedObjectClass, CLASS_LOOKUP_OBJECT, CLASS_FLAG_PLACED_OBJECT, sizeof(LookupObject), {
    (Fn_Table)InitLookupObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartLookupObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<48> g_coneVolumeClass = { &g_placedObjectClass, CLASS_CONE_VOLUME, CLASS_FLAG_PLACED_OBJECT, sizeof(ConeVolume), {
    (Fn_Table)InitConeVolume, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterConeVolume, (Fn_Table)UnregisterConeVolume,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyConeVolume, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)RefreshConeVolume,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<124> g_switchedColliderClass = { &g_colliderClass, CLASS_SWITCHED_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(SwitchedCollider), {
    (Fn_Table)InitSwitchedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateSwitchedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)InitScreenElement, (Fn_Table)SetupScreenElementText, (Fn_Table)UpdateScreenElementSlide, NULL,
    NULL, (Fn_Table)ResetScreenElement, NULL, NULL,
    (Fn_Table)SET_SCREEN_ELEMENT_TEXT, (Fn_Table)DrawScreenElementText, NULL, (Fn_Table)GetScreenElementSlideInTime,
    (Fn_Table)GetScreenElementHoldTime, (Fn_Table)GetScreenElementSlideOutTime, (Fn_Table)ShowScreenElement, (Fn_Table)HideScreenElement,
    (Fn_Table)SetScreenElementMode, (Fn_Table)SetScreenElementClock, (Fn_Table)AreScreenElementsTogether, NULL,
    (Fn_Table)InitScreenElement, (Fn_Table)InitCounterCaption, (Fn_Table)UpdateCounterCaption, NULL,
    NULL, (Fn_Table)ResetScreenElement, NULL, NULL,
    (Fn_Table)SET_SCREEN_ELEMENT_TEXT, (Fn_Table)DrawCounterCaption, NULL, (Fn_Table)GetScreenElementSlideInTime,
    (Fn_Table)GetCaptionHoldTime, (Fn_Table)GetScreenElementSlideOutTime, (Fn_Table)ShowScreenElement, (Fn_Table)HideScreenElement,
    (Fn_Table)SetScreenElementMode, (Fn_Table)SetScreenElementClock, (Fn_Table)AreScreenElementsTogether, NULL,
} };
extern const ScreenElementMethods g_livesCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_clueBottleCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_keyCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_coinCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_chestCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetChestCountCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_minigameCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetMinigameCountCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_nitroCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_racePlaceCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_raceLapCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_hackingCodeCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_hackingHitsCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_swampSkiffFuelCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetSwampSkiffFuelCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_completionPercentCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_firstTallyCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_secondTallyCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawCounterCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_gaugeBarElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitGauge, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawGauge, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
#ifdef VERSION_EU
// PAL: setText holds SetScreenElementWideText, as PAL's other element tables do; US's
// SetCaptionTextAndSize is absent from PAL.
extern const ScreenElementMethods g_buttonHintElementMethods = {
    (ElementIntFn)InitScreenElement, (ElementFn)InitFramedElement, (ElementFn)UpdateScreenElementSlide, NULL,
    NULL, (ElementFn)ResetScreenElement, NULL, NULL,
    (ElementTextFn)SetScreenElementWideText, (ElementFn)DrawElementWithFadedFrame, NULL, (ElementTimeFn)GetScreenElementSlideInTime,
    (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement,
    (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL,
};
#else
extern const ScreenElementMethods g_buttonHintElementMethods = {
    (ElementIntFn)InitScreenElement, (ElementFn)InitFramedElement, (ElementFn)UpdateScreenElementSlide, NULL,
    NULL, (ElementFn)ResetScreenElement, NULL, NULL,
    (ElementTextFn)SetCaptionTextAndSize, (ElementFn)DrawElementWithFadedFrame, NULL, (ElementTimeFn)GetScreenElementSlideInTime,
    (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement,
    (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL,
};
#endif
extern const ScreenElementMethods g_pointerTextCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPointerTextCaption, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SetElementTextAfterSlideOut, (ElementFn)DrawSlidingGlyphElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowElementUnlessTextPending, (ElementFn)HideElementOrDropPendingText, (ElementIntFn)SetElementModeApplyingPendingText, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreElementsTogetherOrPending, NULL };
extern const ScreenElementMethods g_copiedTextCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCopiedTextCaption, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SetElementTextCopiedAfterSlideOut, (ElementFn)DrawMessageElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowElementUnlessCopiedTextPending, (ElementFn)HideElementOrDropCopiedText, (ElementIntFn)SetElementModeApplyingCopiedText, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_replayPromptElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitReplayPromptElement, (ElementFn)UpdateReplayPromptElement, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawReplayPromptElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_titleElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitTitleElement, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawTitleElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
#ifdef VERSION_EU
// PAL: setMode holds the generic SetScreenElementMode, where US's has SetElementModeRebuildingText
// (PAL's prompt has no pending word).
extern const ScreenElementMethods g_promptElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPromptElement, (ElementFn)UpdatePromptElement, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawPromptElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
#else
extern const ScreenElementMethods g_promptElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPromptElement, (ElementFn)UpdatePromptElement, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawPromptElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetElementModeRebuildingText, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
#endif
extern const ScreenElementMethods g_timerElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitTimerElement, (ElementFn)UpdateTimerElement, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawTimerElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_letterboxElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitLetterboxElement, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawLetterboxElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetElementModeFollowingFade, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_letterGlyphElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitLetterGlyphElement, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawLetterGlyphElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_savingIconElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitSavingIconElement, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawScreenElementText, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetSavingIconElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ClassDescriptor<28> g_coloredTriangleSetClass = { &g_objectClass, CLASS_COLORED_TRIANGLE_SET, 0, sizeof(ColoredTriangleSet), {
    (Fn_Table)InitColoredTriangles, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadColoredTriangles, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ScreenElementMethods g_pauseMenuElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPauseMenu, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetPauseMenuOpen, (ElementPadFn)UpdatePauseMenu, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawPauseMenu, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowPauseMenu, (ElementFn)HidePauseMenu, (ElementIntFn)SetPauseMenuMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_itemColumnMethods = { (ElementIntFn)InitItemColumn, (ElementFn)SetupItemColumn, (ElementFn)UpdateItemColumnSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawItemColumn, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetItemColumnClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ClassDescriptor<72> g_liquidVolumeClass = { &g_colliderClass, CLASS_LIQUID_VOLUME, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_LIQUID_VOLUME, sizeof(LiquidVolume), {
    (Fn_Table)InitLiquidVolume, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleLiquidVolumeNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartLiquidVolume, (Fn_Table)UpdateLiquidVolume, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateLiquidVolumeBounds, (Fn_Table)ApplyLiquidToFloater,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareLiquidVolumeHit,
} };
extern const ClassDescriptor<48> g_cameraZoneClass = { &g_placedObjectClass, CLASS_CAMERA_ZONE, CLASS_FLAG_PLACED_OBJECT, 0x470, {
    (Fn_Table)InitCameraZone, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterCameraZone,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadCameraZone, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartCameraZone, (Fn_Table)UpdateCameraZone, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetCameraZoneFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCameraZone, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<74> g_maskedColliderClass = { &g_colliderClass, CLASS_MASKED_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(MaskedCollider), {
    (Fn_Table)InitMaskedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, NULL,
} };
extern const ClassDescriptor<72> g_timedStateClass = { &g_colliderClass, CLASS_TIMED_STATE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleTimedStateNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateTimedState, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestTimedStateIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<74> g_playerFlaggedColliderClass = { &g_maskedColliderClass, CLASS_PLAYER_FLAGGED_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, sizeof(PlayerFlaggedCollider), {
    (Fn_Table)InitPlayerFlaggedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, NULL,
} };
extern const ClassDescriptor<74> g_massScalingColliderClass = { &g_maskedColliderClass, CLASS_MASS_SCALING_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(MassScalingCollider), {
    (Fn_Table)InitMassScalingCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchContactObject, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, NULL,
} };
extern const ClassDescriptor<74> g_latchedSwitchColliderClass = { &g_massScalingColliderClass, CLASS_LATCHED_SWITCH_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(LatchedSwitchCollider), {
    (Fn_Table)InitMassScalingCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateLatchedSwitchCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchAcceptedSwitchedCollider, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, NULL,
} };
extern const ClassDescriptor<72> g_triggerVolumeClass = { &g_colliderClass, CLASS_TRIGGER_VOLUME, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(TriggerVolume), {
    (Fn_Table)InitTriggerVolume, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyTriggerVolume, (Fn_Table)LoadTriggerVolume, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTriggerVolume, (Fn_Table)UpdateTriggerVolume, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_switchClass = { &g_colliderClass, CLASS_SWITCH, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Switch), {
    (Fn_Table)InitSwitch, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitch, (Fn_Table)LoadSwitch, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSwitch, (Fn_Table)UpdateSwitch, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepSwitch, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleSwitchEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    (Fn_Table)RebuildSwitchLimitContacts, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_idLookupObjectClass = { &g_objectClass, CLASS_ID_LOOKUP_OBJECT, 0, sizeof(IdLookupObject), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)ResolveLookupIds, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<48> g_unnamedClass4F = { &g_placedObjectClass, CLASS_UNNAMED_4F, CLASS_FLAG_PLACED_OBJECT, 0x2D0, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<72> g_unnamedClass2B = { &g_colliderClass, CLASS_UNNAMED_2B, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x550, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_valueListObjectClass = { &g_objectClass, CLASS_VALUE_LIST_OBJECT, 0, sizeof(ValueListObject), {
    (Fn_Table)InitValueListObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadValueList, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_unnamedClass85 = { &g_objectClass, CLASS_UNNAMED_85, 0, 0x34, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const AttachmentMethods g_ownerPoseSourceMethods = {
    (AttachInit)InitPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, NULL,
    (AttachGetPos)GetOwnerPosition, (AttachGetRot)GetOwnerRotation, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix,
    (AttachGetIndexed)GetOwnerIndexedValue, NULL,
};
extern const AttachmentMethods g_snapshotPoseSourceMethods = {
    (AttachInit)InitSnapshotPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, NULL,
    (AttachGetPos)GetSnapshotPosition, (AttachGetRot)GetSnapshotRotation, (AttachGetValue)GetSnapshotValue, (AttachGetMatrix)GetSnapshotMatrix,
    (AttachGetIndexed)GetSnapshotIndexedValue, NULL,
};
extern const AttachmentMethods g_linkedPoseSourceMethods = { (AttachInit)InitLinkedPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, NULL, (AttachGetPos)GetLinkedPosition, (AttachGetRot)GetLinkedRotation, (AttachGetValue)GetLinkedValue, (AttachGetMatrix)GetLinkedMatrix, (AttachGetIndexed)GetLinkedIndexedValue, NULL };
extern const AttachmentMethods g_identityPoseSourceMethods = { (AttachInit)InitIdentityPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, NULL, (AttachGetPos)GetIdentityPosePosition, (AttachGetRot)GetIdentityPoseRotation, (AttachGetValue)GetNextPoseSourceValue, (AttachGetMatrix)GetIdentityPoseMatrix, (AttachGetIndexed)GetIdentityPoseIndexedValue, NULL };
extern const AttachmentAndCurveBases g_aimPoseSourceBases = {
    { (AttachInit)InitAimPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, NULL, (AttachGetPos)GetOwnerPosition, (AttachGetRot)GetAimPoseRotation, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix, (AttachGetIndexed)GetOwnerIndexedValue, NULL },
    { (PositionCurveEval)EvaluateNoPositionCurve, NULL, (PositionCurveTimes)GetNoPositionCurveTimes, NULL },
    { (RotationCurveEval)EvaluateNoRotationCurve, (RotationCurveGet)GetNoRotationCurve, NULL, (RotationCurveTimes)GetNoRotationCurveTimes },
    { (ScaleCurveEval)EvaluateNoScaleCurve, NULL, (ScaleCurveTimes)GetNoScaleCurveTimes, NULL },
    { (ScalarCurveEval)EvaluateNoScalarCurve, NULL, (ScalarCurveTimes)GetNoScalarCurveTimes, NULL },
};
extern const ScalarCurveVt g_scalarCurveKind0Methods = { (ScalarCurveEval)EvaluateHermiteScalarCurve, (ScalarCurveRead)ReadHermiteScalarCurve, (ScalarCurveTimes)GetHermiteScalarCurveTimes, NULL };
extern const ScalarCurveVt g_scalarCurveKind1Methods = { (ScalarCurveEval)EvaluateBezierScalarCurve, (ScalarCurveRead)ReadBezierScalarCurve, (ScalarCurveTimes)GetBezierScalarCurveTimes, NULL };
extern const ScalarCurveVt g_scalarCurveKind2Methods = { (ScalarCurveEval)EvaluateLinearScalarCurve, (ScalarCurveRead)ReadLinearScalarCurve, (ScalarCurveTimes)GetLinearScalarCurveTimes, NULL };
extern const ScalarCurveVt g_scalarCurveKind3Methods = { (ScalarCurveEval)EvaluateAngleBlendCurve, NULL, (ScalarCurveTimes)GetNoScalarCurveTimes, NULL };
extern const ScalarCurveVt g_scalarCurveKind4Methods = { (ScalarCurveEval)EvaluateValueBlendCurve, NULL, (ScalarCurveTimes)GetNoScalarCurveTimes, NULL };
extern const PositionCurveVt g_positionCurveKind0Methods = { (PositionCurveEval)EvaluateAxisPositionCurve, (PositionCurveRead)ReadAxisPositionCurve, (PositionCurveTimes)GetAxisPositionCurveTimes, NULL };
extern const PositionCurveVt g_positionCurveKind1Methods = { (PositionCurveEval)EvaluateVectorKeyPositionCurve, (PositionCurveRead)ReadVectorKeyPositionCurve, (PositionCurveTimes)GetVectorKeyPositionCurveTimes, NULL };
extern const PositionCurveVt g_positionCurveKind2Methods = { (PositionCurveEval)EvaluateBlendedPositionCurve, NULL, (PositionCurveTimes)GetNoPositionCurveTimes, NULL };
extern const RotationCurveVt g_rotationCurveKind0Methods = { (RotationCurveEval)EvaluateAxisRotationCurve, (RotationCurveGet)GetAxisRotationCurve, (RotationCurveRead)ReadAxisRotationCurve, (RotationCurveTimes)GetAxisRotationCurveKeyTimes };
extern const RotationCurveVt g_rotationCurveKind1Methods = { (RotationCurveEval)EvaluateKeyedRotationCurve, (RotationCurveGet)GetKeyedRotationCurve, (RotationCurveRead)ReadKeyedRotationCurve, (RotationCurveTimes)GetKeyedRotationCurveKeyTimes };
extern const RotationCurveVt g_rotationCurveKind2Methods = { (RotationCurveEval)EvaluateBlendedRotationCurve, (RotationCurveGet)GetNoRotationCurve, NULL, (RotationCurveTimes)GetNoRotationCurveTimes };
extern const ScaleCurveVt g_scaleCurveKind0Methods = { (ScaleCurveEval)EvaluateAxisScaleCurve, (ScaleCurveRead)ReadAxisScaleCurve, (ScaleCurveTimes)GetAxisScaleCurveKeyTimes, NULL };
extern const ScaleCurveVt g_scaleCurveKind1Methods = { (ScaleCurveEval)EvaluateKeyedScaleCurve, (ScaleCurveRead)ReadKeyedScaleCurve, (ScaleCurveTimes)GetKeyedScaleCurveKeyTimes, NULL };
extern const ClassDescriptor<28> g_animationClass = { &g_objectClass, CLASS_ANIMATION, CLASS_FLAG_ANIMATION, 0xB0, {
    (Fn_Table)InitAnimation, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyAnimation, (Fn_Table)LoadAnimation, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartAnimation, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassHead g_animationPlayerMethods = { &g_classRoot, CLASS_ANIMATION_PLAYER_METHODS };
extern const AttachmentMethods g_trackPoseSourceMethods = { (AttachInit)InitPoseSource, (AttachCopy)CopyTrackPoseSource, (AttachRelease)ReleaseTrackPoseSource, NULL, (AttachGetPos)GetTrackPosition, (AttachGetRot)GetTrackRotation, (AttachGetValue)GetTrackValue, (AttachGetMatrix)GetTrackScaleMatrix, (AttachGetIndexed)GetTrackIndexedValue, NULL };
extern const ClassDescriptor<28> g_blendAnimationClass = { &g_animationClass, CLASS_BLEND_ANIMATION, CLASS_FLAG_ANIMATION, 0xD0, {
    (Fn_Table)InitAnimation, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)SkipBlendAnimationCopy, (Fn_Table)SkipBlendAnimationLoad, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)SkipBlendAnimationStart, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_stateGraphClass = { &g_objectClass, CLASS_STATE_GRAPH, 0, sizeof(StateGraph), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadStateGraph, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartStateGraph, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassHead g_stateWalkerMethods = { &g_classRoot, CLASS_STATE_WALKER_METHODS };
extern const ClassDescriptor<72> g_drawForwardingColliderClass = { &g_colliderClass, CLASS_DRAW_FORWARDING_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(DrawForwardingCollider), {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)ForwardColliderDraw, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_drawForwardingObjectClass = { &g_placedObjectClass, CLASS_DRAW_FORWARDING_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x2D0, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)ForwardPlacedObjectDraw, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<72> g_effectOwnerClass = { &g_colliderClass, CLASS_EFFECT_OWNER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(EffectOwner), {
    (Fn_Table)InitEffectOwner, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)ReleaseEffectOwner,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateEffectOwner, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveEffectsAndBounds,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawEffects, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)KeepEffectOwnerBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
// The effect kinds' tables of functions (GetEffectKindTable returns one per kind); their functions
// are in src/game/effect.cpp.
extern const Fn_Table g_basicEffectMethods[8] = { (Fn_Table)InitEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_fallingEffectMethods[8] = { (Fn_Table)InitFallingEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffectWithImpact, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_risingEffectMethods[8] = { (Fn_Table)InitRisingEffect, NULL, NULL, (Fn_Table)MoveDriftingEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffectWithImpactOnExit, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_impactEffectMethods[8] = { (Fn_Table)InitImpactEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_growingEffectMethods[8] = { (Fn_Table)InitGrowingEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_shrinkingFallEffectMethods[8] = { (Fn_Table)InitShrinkingFallEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_droppingEffectMethods[8] = { (Fn_Table)InitDroppingEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateDroppingEffect, (Fn_Table)DrawDroppingEffect, (Fn_Table)EndDroppingEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_streakEffectMethods[8] = { (Fn_Table)InitStreakEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawStreakEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_scaledEffectMethods[8] = { (Fn_Table)InitScaledEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_trailSegmentEffectMethods[8] = { (Fn_Table)InitTrailSegment, NULL, (Fn_Table)DetachTrailSegment, (Fn_Table)MoveTrailSegment, (Fn_Table)UpdateEffect, (Fn_Table)DrawTrailSegment, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_spawningEffectMethods[8] = { (Fn_Table)InitSpawningEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)SpawnFollowUpEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_followUpEffectMethods[8] = { (Fn_Table)InitFollowUpEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_wideTrailSegmentEffectMethods[8] = { (Fn_Table)InitWideTrailSegment, NULL, (Fn_Table)DetachTrailSegment, (Fn_Table)MoveTrailSegment, (Fn_Table)UpdateEffect, (Fn_Table)DrawTrailSegment, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_shortFallingEffectMethods[8] = { (Fn_Table)InitShortFallingEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_emitterEffectMethods[8] = {
    (Fn_Table)InitEmitterEffect, NULL, NULL, (Fn_Table)MoveEmitterEffect,
    (Fn_Table)UpdateEmitterEffect, (Fn_Table)DrawEmitterEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact,
};
extern const Fn_Table g_cameraSpaceEffectMethods[8] = { (Fn_Table)InitCameraSpaceEffect, NULL, NULL, (Fn_Table)MoveCameraSpaceEffect, (Fn_Table)RunEffectEndCallback, (Fn_Table)DrawCameraSpaceEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_longStreakEffectMethods[8] = { (Fn_Table)InitLongStreakEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawStreakEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_phasedEffectMethods[8] = { (Fn_Table)InitPhasedEffect, NULL, NULL, (Fn_Table)KeepPhasedEffectStill, (Fn_Table)AdvanceEffectPhases, (Fn_Table)DrawPhasedEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_projectileEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)CopyEffectSourceIds, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawProjectileEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectImpact };
extern const Fn_Table g_hitMarkEffectMethods[8] = { (Fn_Table)InitEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffectUntilDetached, (Fn_Table)DrawHitMarkEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_tumblingEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)SetRandomEffectSpin, NULL, (Fn_Table)MoveTumblingEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleTumblingEffectImpact };
extern const Fn_Table g_aimedEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)AimEffectAtNearestObject, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_streakedEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)PlaceEffectAtSource, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawStreakedEffect, (Fn_Table)EndEffect, (Fn_Table)HandleStreakedEffectImpact };
extern const Fn_Table g_spinningEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)RandomizeEffectSpin, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawSpinningEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContactUnlessKind6 };
extern const Fn_Table g_facingEffectMethods[8] = { (Fn_Table)InitFacingEffect, NULL, NULL, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawFacingEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_delayedEffectMethods[8] = { (Fn_Table)InitDelayedEffect, NULL, NULL, (Fn_Table)MoveDelayedEffect, (Fn_Table)UpdateDelayedEffect, (Fn_Table)DrawDelayedEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_messageEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)ResolveEffectTarget, NULL, (Fn_Table)MoveEffect, (Fn_Table)SendEffectMessagesAtRate, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const ClassDescriptor<48> g_particleSystemClass = { &g_placedObjectClass, CLASS_PARTICLE_SYSTEM, CLASS_FLAG_PLACED_OBJECT, sizeof(ParticleSystem), {
    (Fn_Table)InitParticleSystem, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterParticleSystem, (Fn_Table)UnregisterParticleSystem,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateParticleSystem, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddParticleSystemListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveParticleSystem,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)QueueParticleSystemDraw, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<48> g_effectSpawnerClass = { &g_placedObjectClass, CLASS_EFFECT_SPAWNER, CLASS_FLAG_PLACED_OBJECT, sizeof(EffectSpawner), {
    (Fn_Table)InitEffectSpawner, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyEffectSpawner, (Fn_Table)LoadEffectSpawner, NULL,
    NULL, (Fn_Table)ReleaseEffectSpawnerHeld, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveEffectSpawnerLinks,
    (Fn_Table)StartEffectSpawner, (Fn_Table)UpdateEffectSpawner, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<28> g_memberObjectClass = { &g_transformObjectClass, CLASS_MEMBER_OBJECT, 0, sizeof(MemberObject), {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadTransformObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartMemberObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SendMemberObjectMessage,
} };
extern const ClassDescriptor<28> g_groupMembersClass = { &g_memberObjectClass, CLASS_GROUP_MEMBERS, 0, 0xC0, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyGroupMembers, (Fn_Table)LoadGroupMembers, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveGroupMembers,
    (Fn_Table)StartMemberObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)BroadcastMessageToMembers,
} };
extern const ClassDescriptor<28> g_recordMemberClass = { &g_memberObjectClass, CLASS_RECORD_MEMBER, 0, sizeof(RecordMember), {
    (Fn_Table)InitRecordMember, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyRecordMember, (Fn_Table)LoadRecordMember, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveRecordMemberTargets,
    (Fn_Table)StartMemberObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SendRecordMemberMessage,
} };
extern const ClassDescriptor<28> g_holdingMemberClass = { &g_recordMemberClass, CLASS_HOLDING_MEMBER, 0, sizeof(HoldingMember), {
    (Fn_Table)InitHoldingMember, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyRecordMember, (Fn_Table)LoadRecordMember, NULL,
    NULL, (Fn_Table)ReleaseHeldObject, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveHoldingMemberTargets,
    (Fn_Table)StartMemberObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SendMessageAfterDelay,
} };
extern const ClassDescriptor<48> g_objectGroupClass = { &g_placedObjectClass, CLASS_OBJECT_GROUP, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_OBJECT_GROUP, sizeof(ObjectGroup), {
    (Fn_Table)InitObjectGroup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyObjectGroup, (Fn_Table)LoadObjectGroup, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartObjectGroup, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ScreenElementMethods g_arcElementMethods = { (ElementIntFn)InitArcPoints, (ElementFn)CreateArcLight, (ElementFn)UpdateArc, NULL, NULL, (ElementFn)ResetArc, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawArc, (ElementFn)QueueArcDraw, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetArcMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_binocucomScreenMethods = { (ElementIntFn)InitBinocucomScreen, (ElementFn)SetupBinocucomScreen, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetBinocucomScreenOpen, (ElementPadFn)HandleBinocucomPad, (ElementFn)ResetBinocucomScreen, (ElementFn)StartBinocucomScreen, (ElementFn)EndBinocucomScreen, (ElementTextFn)SetBinocucomText, (ElementFn)DrawBinocucomScreen, NULL, (ElementTimeFn)GetBinocucomSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetBinocucomSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetBinocucomScreenMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ClassDescriptor<48> g_stepSequenceClass = { &g_placedObjectClass, CLASS_STEP_SEQUENCE, CLASS_FLAG_PLACED_OBJECT, 0x340, {
    (Fn_Table)InitStepSequence, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadStepSequence, NULL,
    NULL, (Fn_Table)HandleStepSequenceNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartStepSequence, (Fn_Table)UpdateStepSequence, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<28> g_targetCurveClass = { &g_pathCurveObjectClass, CLASS_TARGET_CURVE, 0, sizeof(TargetCurve), {
    (Fn_Table)InitTargetCurve, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterTargetCurve, (Fn_Table)UnregisterTargetCurve,
    (Fn_Table)CloneObject, (Fn_Table)CopyTargetCurve, (Fn_Table)LoadPathCurveObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadTargetCurve,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPathCurveObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_targetPointClass = { &g_pointObjectClass, CLASS_TARGET_POINT, 0, sizeof(TargetPoint), {
    (Fn_Table)InitTargetPoint, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterTargetPoint, (Fn_Table)UnregisterTargetPoint,
    (Fn_Table)CloneObject, (Fn_Table)CopyTargetPoint, (Fn_Table)LoadPointObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadTargetPoint,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<72> g_listedCollisionPartClass = { &g_colliderClass, CLASS_LISTED_COLLISION_PART, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ListedCollisionPart), {
    (Fn_Table)InitListedCollisionPart, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)AddToPartList, (Fn_Table)RemoveFromPartList,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyKeepingListLink, (Fn_Table)LoadListedCollisionPart, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepListedCollisionPart, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestListedCollisionPartIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const AttachmentMethods g_aimSwitchPoseSourceMethods = {
    (AttachInit)InitAim, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, (AttachUpdate)SwitchAimByTargetDistance,
    (AttachGetPos)GetOwnerPosition, (AttachGetRot)GetAimRotation, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix,
    (AttachGetIndexed)GetOwnerIndexedValue, NULL,
};
extern const ClassDescriptor<28> g_aimBlendGridClass = { &g_objectClass, CLASS_AIM_BLEND_GRID, 0, 0x3F0, {
    (Fn_Table)InitAimBlendGrid, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadAimBlendGrid, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartAimBlendGrid, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<88> g_turningColliderClass = { &g_switchedColliderClass, CLASS_TURNING_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(TurningCollider), {
    (Fn_Table)InitTurningCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTurningCollider, (Fn_Table)UpdateTurningCollider, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTurningCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawTurningCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideTurningColliderWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeTurningColliderContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampTurningColliderContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, NULL,
} };
extern const AttachmentMethods g_childSumPoseSourceMethods = {
    (AttachInit)InitPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, NULL,
    (AttachGetPos)SumChildPoseOffsets, (AttachGetRot)CombineChildPoseRotations, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix,
    (AttachGetIndexed)GetOwnerIndexedValue, NULL,
};
extern const ClassDescriptor<74> g_alarmBoxClass = { &g_playerFlaggedColliderClass, CLASS_ALARM_BOX, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, sizeof(AlarmBox), {
    (Fn_Table)InitPlayerFlaggedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)BreakAlarmBox, NULL,
} };
extern const ClassDescriptor<72> g_alarmClass = { &g_colliderClass, CLASS_ALARM, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Alarm), {
    (Fn_Table)InitAlarm, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAlarm, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartAlarm, (Fn_Table)UpdateAlarm, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<78> g_securityDeviceClass = { &g_colliderClass, CLASS_SECURITY_DEVICE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(SecurityDevice), {
    (Fn_Table)InitSecurityDevice, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateSecurityDevice, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    NULL, NULL, NULL, NULL,
    (Fn_Table)SetSecurityDeviceAlarm, (Fn_Table)EnterSecurityDeviceState,
} };
extern const ClassDescriptor<78> g_laserClass = { &g_securityDeviceClass, CLASS_LASER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Laser), {
    (Fn_Table)InitLaser, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadLaser, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadLaser,
    (Fn_Table)StartLaser, (Fn_Table)UpdateLaser, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetLaserFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawLaser, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)TraceLaserBeams, (Fn_Table)SetLaserAlarmMode, (Fn_Table)ShutDownLaser, (Fn_Table)SwitchLaserToAlarm,
    (Fn_Table)SetSecurityDeviceAlarm, (Fn_Table)EnterLaserState,
} };
extern const ClassDescriptor<78> g_searchlightClass = { &g_securityDeviceClass, CLASS_SEARCHLIGHT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Searchlight), {
    (Fn_Table)InitSearchlight, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSearchlight, (Fn_Table)UpdateSearchlight, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawSearchlight, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestSearchlightIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)SpotPlayerInSearchlight, (Fn_Table)SetSearchlightAlarmMode, (Fn_Table)ShutDownSearchlight, (Fn_Table)SwitchSearchlightToAlarm,
    (Fn_Table)SetSecurityDeviceAlarm, (Fn_Table)EnterSearchlightState,
} };
extern const ClassDescriptor<78> g_floorSensorClass = { &g_securityDeviceClass, CLASS_FLOOR_SENSOR, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(FloorSensor), {
    (Fn_Table)InitFloorSensor, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartFloorSensor, (Fn_Table)UpdateFloorSensor, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)DetectFloorSensorTouch, (Fn_Table)SetFloorSensorAlarmMode, (Fn_Table)ShutDownFloorSensor, (Fn_Table)SwitchFloorSensorToAlarm,
    (Fn_Table)SetSecurityDeviceAlarm, (Fn_Table)EnterFloorSensorState,
} };
extern const ClassDescriptor<28> g_aimSpotClass = { &g_transformObjectClass, CLASS_AIM_SPOT, 0, sizeof(AimSpot), {
    (Fn_Table)InitAimSpot, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterAimSpot, (Fn_Table)UnregisterAimSpot,
    (Fn_Table)CloneObject, (Fn_Table)CopyAimSpotData, (Fn_Table)ReadTransformObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_hookSpotClass = { &g_aimSpotClass, CLASS_HOOK_SPOT, 0, sizeof(HookSpot), {
    (Fn_Table)InitHookSpot, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterAimSpot, (Fn_Table)UnregisterAimSpot,
    (Fn_Table)CloneObject, (Fn_Table)CopyAimSpotData, (Fn_Table)LoadHookSpot, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_climbableClass = { &g_pathCurveObjectClass, CLASS_CLIMBABLE, 0, sizeof(Climbable), {
    (Fn_Table)InitClimbable, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterClimbable, (Fn_Table)UnregisterClimbable,
    (Fn_Table)CloneObject, (Fn_Table)CopyClimbable, (Fn_Table)LoadPathCurveObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartClimbable, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPathCurveObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<72> g_idFilterObjectClass = { &g_colliderClass, CLASS_ID_FILTER_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(IdFilterObject), {
    (Fn_Table)InitIdFilterObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyIdFilterObject, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartIdFilterObject, (Fn_Table)UpdateIdFilterObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestIdFilterIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, (Fn_Table)HandleIdFilterObjectContact, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_chainLinkClass = { &g_placedObjectClass, CLASS_CHAIN_LINK, CLASS_FLAG_PLACED_OBJECT, sizeof(ChainLink), {
    (Fn_Table)InitChainLink, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChainLink, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyChainLinkFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)SimulateChain, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<72> g_explosiveClass = { &g_colliderClass, CLASS_EXPLOSIVE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_EXPLOSIVE, 0x690, {
    (Fn_Table)InitExplosive, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyExplosive, (Fn_Table)LoadExplosive, NULL,
    NULL, (Fn_Table)HandleExplosiveNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartExplosive, (Fn_Table)UpdateExplosive, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleExplosiveEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)AddExplosiveAimSpotContact, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleExplosiveContact, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_entryQueueClass = { &g_objectClass, CLASS_ENTRY_QUEUE, 0, sizeof(EntryQueue), {
    (Fn_Table)InitEntryQueue, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<88> g_playerClass = { &g_turningColliderClass, CLASS_PLAYER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Player), {
    (Fn_Table)InitPlayer, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlayer, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadPlayer, NULL,
    NULL, (Fn_Table)HandlePlayerNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlayer, (Fn_Table)UpdatePlayer, (Fn_Table)RecomputePlayerFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SetPlayerBoundsPoints,
    (Fn_Table)StepPlayer, (Fn_Table)SetPlayerPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlayerPose,
    (Fn_Table)BlendPlayerPose, (Fn_Table)DrawPlayer, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdatePlayerBounds, (Fn_Table)ApplySwingToHookBody,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollidePlayerWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputePlayerSlideRates, (Fn_Table)ResolvePlayerContact, (Fn_Table)ClampPlayerContactLimit, (Fn_Table)PrunePlayerContacts,
    (Fn_Table)ReleasePlayerContacts, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SavePlayerPreviousPosition, (Fn_Table)CapturePlayerPose, (Fn_Table)ApplyPlayerLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)SetPlayerTracked, (Fn_Table)ControlPlayer, (Fn_Table)IsPlayerCameraFree, (Fn_Table)IsPlayerImmuneToHit,
    (Fn_Table)ApplyHitToPlayer, (Fn_Table)GetPlayerHurtPhase, (Fn_Table)StartPlayerEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)RecoverPlayerFromHit, (Fn_Table)GetPlayerInteractFlags, (Fn_Table)ReceivePlayerNode, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetPlayerContactMode, (Fn_Table)IsPlayerGroundContact, NULL,
} };
extern const ClassDescriptor<28> g_targetFindingPointClass = { &g_pointObjectClass, CLASS_TARGET_FINDING_POINT, 0, sizeof(TargetFindingPoint), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterPointObject, (Fn_Table)UnregisterPointObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyPointObject, (Fn_Table)LoadPointObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartPointObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<72> g_explosiveHatClass = { &g_explosiveClass, CLASS_EXPLOSIVE_HAT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_EXPLOSIVE, 0x6A0, {
    (Fn_Table)InitExplosive, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyExplosive, (Fn_Table)LoadExplosive, NULL,
    NULL, (Fn_Table)HandleExplosiveHatNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartExplosive, (Fn_Table)UpdateExplosive, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepExplosiveHat, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleExplosiveEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestExplosiveHatIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)AddExplosiveAimSpotContact, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)StopExplosiveHat, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_decoyClass = { &g_colliderClass, CLASS_DECOY, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Decoy), {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleDecoyNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartDecoy, (Fn_Table)UpdateDecoy, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeDecoyWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepDecoy, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleDecoyEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, (Fn_Table)CollectDecoyContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_guardSquadClass = { &g_objectClass, CLASS_GUARD_SQUAD, 0, sizeof(GuardSquad), {
    (Fn_Table)InitGuardSquad, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveGuardSquadIds,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<100> g_agentClass = { &g_turningColliderClass, CLASS_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Agent), {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanAgentSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterAgentState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<100> g_coneAgentClass = { &g_agentClass, CLASS_CONE_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(ConeGuard), {
    (Fn_Table)InitConeGuard, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartConeGuard, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawConeGuard, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanConeGuardSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterAgentState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<100> g_flashlightAgentClass = { &g_agentClass, CLASS_FLASHLIGHT_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(FlashlightGuard), {
    (Fn_Table)InitFlashlightGuard, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleFlashlightGuardNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartFlashlightGuard, (Fn_Table)UpdateFlashlightGuard, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetFlashlightGuardFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanFlashlightGuardSeeTarget,
    (Fn_Table)AnswerFlashlightGuardSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterFlashlightGuardState, (Fn_Table)CanFlashlightGuardAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<72> g_contactTrackerClass = { &g_colliderClass, CLASS_CONTACT_TRACKER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ContactTracker), {
    (Fn_Table)InitContactTracker, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyContactTracker, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartContactTracker, (Fn_Table)CollectTouchingObjects, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactTrackerTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareContactTrackerHit,
} };
extern const ClassDescriptor<72> g_overlapTrackerClass = { &g_contactTrackerClass, CLASS_OVERLAP_TRACKER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(OverlapTracker), {
    (Fn_Table)InitOverlapTracker, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyContactTracker, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartContactTracker, (Fn_Table)UpdateOverlapTracker, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactTrackerTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareContactTrackerHit,
} };
extern const ClassDescriptor<28> g_flagShapeObjectClass = { &g_transformObjectClass, CLASS_FLAG_SHAPE_OBJECT, 0, 0x90, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadObjectTransformAndTables, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<72> g_signalRepeaterClass = { &g_colliderClass, CLASS_SIGNAL_REPEATER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(SignalRepeater), {
    (Fn_Table)InitSignalRepeater, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySignalRepeater, (Fn_Table)LoadSignalRepeater, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)ResolveSignalRepeaterIds,
    (Fn_Table)StartSignalRepeater, (Fn_Table)UpdateSignalRepeater, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleSignalRepeaterEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_pointGraphObjectClass = { &g_objectClass, CLASS_POINT_GRAPH_OBJECT, 0, sizeof(PointGraphObject), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadPointGraph, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<48> g_cameraPositionedObjectClass = { &g_placedObjectClass, CLASS_CAMERA_POSITIONED_OBJECT, CLASS_FLAG_PLACED_OBJECT, sizeof(CameraPositionedObject), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartCameraPositionedObject, (Fn_Table)MoveObjectToCamera, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<72> g_objectCyclerClass = { &g_colliderClass, CLASS_OBJECT_CYCLER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ObjectCycler), {
    (Fn_Table)InitObjectCycler, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyObjectCycler, (Fn_Table)LoadObjectCycler, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartObjectCycler, (Fn_Table)UpdateObjectCycler, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetObjectCyclerHandle, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepObjectCycler, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawObjectCycler, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectCyclerObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_pickupClass = { &g_placedObjectClass, CLASS_PICKUP, CLASS_FLAG_PLACED_OBJECT, sizeof(Pickup), {
    (Fn_Table)InitPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdatePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, NULL, (Fn_Table)SetPickupState,
} };
extern const ClassDescriptor<48> g_coinPickupClass = { &g_pickupClass, CLASS_COIN_PICKUP, CLASS_FLAG_PLACED_OBJECT, sizeof(CoinPickup), {
    (Fn_Table)InitCoinPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, NULL,
    NULL, (Fn_Table)HandleCoinPickupNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdateCoinPickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, NULL, (Fn_Table)SetCoinPickupState,
} };
extern const ClassDescriptor<48> g_luckyCharmPickupClass = { &g_pickupClass, CLASS_LUCKY_CHARM_PICKUP, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitLuckyCharmPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdatePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, NULL, (Fn_Table)SetLuckyCharmPickupState,
} };
extern const ClassDescriptor<48> g_treasureKeyClass = { &g_pickupClass, CLASS_TREASURE_KEY, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitTreasureKey, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdatePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, NULL, (Fn_Table)SetTreasureKeyState,
} };
extern const ClassDescriptor<48> g_sprintHourglassClass = { &g_pickupClass, CLASS_SPRINT_HOURGLASS, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitSprintHourglass, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, NULL,
    NULL, (Fn_Table)HandleSprintHourglassNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSprintHourglass, (Fn_Table)UpdateSprintHourglass, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, NULL, (Fn_Table)SetSprintHourglassState,
} };
extern const ClassDescriptor<48> g_extraLifePickupClass = { &g_pickupClass, CLASS_EXTRA_LIFE_PICKUP, CLASS_FLAG_PLACED_OBJECT, sizeof(ExtraLifePickup), {
    (Fn_Table)InitExtraLifePickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, NULL,
    NULL, (Fn_Table)HandleExtraLifePickupNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdateExtraLifePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, NULL, (Fn_Table)SetExtraLifePickupState,
} };
extern const ClassDescriptor<48> g_nitroPickupClass = { &g_pickupClass, CLASS_NITRO_PICKUP, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitNitroPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdateNitroPickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, NULL, (Fn_Table)SetPickupState,
} };
extern const ClassDescriptor<76> g_objectSetClass = { &g_colliderClass, CLASS_OBJECT_SET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ObjectSet), {
    (Fn_Table)InitObjectSet, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadObjectSet, NULL,
    NULL, (Fn_Table)HandleObjectSetNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadObjectSet,
    (Fn_Table)StartObjectSet, (Fn_Table)UpdateObjectSet, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestObjectSetIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchObjectSetContact, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)GetObjectSetActivationState, (Fn_Table)CollectObjectSet, (Fn_Table)NotifyObjectSetTarget, NULL,
} };
extern const ClassDescriptor<76> g_flaggedObjectSetClass = { &g_objectSetClass, CLASS_FLAGGED_OBJECT_SET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(FlaggedObjectSet), {
    (Fn_Table)InitFlaggedObjectSet, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyFlaggedObjectSet, (Fn_Table)LoadObjectSet, NULL,
    NULL, (Fn_Table)HandleObjectSetNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadObjectSet,
    (Fn_Table)StartObjectSet, (Fn_Table)UpdateObjectSet, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestObjectSetIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchObjectSetContact, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)GetFlaggedObjectSetActivationState, (Fn_Table)CollectFlaggedObjectSet, (Fn_Table)NotifyObjectSetTarget, NULL,
} };
extern const ClassDescriptor<76> g_clueBottleClass = { &g_objectSetClass, CLASS_CLUE_BOTTLE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ClueBottle), {
    (Fn_Table)InitClueBottle, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyClueBottle, (Fn_Table)LoadClueBottle, NULL,
    NULL, (Fn_Table)HandleObjectSetNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadObjectSet,
    (Fn_Table)StartClueBottle, (Fn_Table)UpdateClueBottle, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)SpinClueBottleTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleClueBottleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyClueBottlePendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestObjectSetIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchObjectSetContact, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)GetObjectSetActivationState, (Fn_Table)CollectClueBottle, (Fn_Table)NotifyObjectSetTarget, NULL,
} };
extern const ClassDescriptor<48> g_stateWalkerObjectClass = { &g_placedObjectClass, CLASS_STATE_WALKER_OBJECT, CLASS_FLAG_PLACED_OBJECT, sizeof(StateWalkerObject), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadStateWalkerObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartStateWalkerObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<48> g_stateWalkerGroupClass = { &g_placedObjectClass, CLASS_STATE_WALKER_GROUP, CLASS_FLAG_PLACED_OBJECT, sizeof(StateWalkerGroup), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadStateWalkerGroup, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartStateWalkerGroup, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<84> g_vaultClass = { &g_switchedColliderClass, CLASS_VAULT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Vault), {
    (Fn_Table)InitVault, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleVaultNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartVault, (Fn_Table)UpdateSwitchedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleVaultActivation, (Fn_Table)ControlVaultDials, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<28> g_ratHoleClass = { &g_flagShapeObjectClass, CLASS_RAT_HOLE, 0, sizeof(RatHole), {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterRatHole, (Fn_Table)UnregisterRatHole,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadObjectTransformAndTables, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<72> g_ratClass = { &g_colliderClass, CLASS_RAT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Rat), {
    (Fn_Table)InitRat, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)AddRat, (Fn_Table)RemoveRat,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyRat, (Fn_Table)LoadRat, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartRat, (Fn_Table)UpdateRat, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepRat, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyRatTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleRatObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeRatContactValues, (Fn_Table)ResolveRatContact, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_chestHuntManagerClass = { &g_placedObjectClass, CLASS_CHEST_HUNT_MANAGER, CLASS_FLAG_PLACED_OBJECT, 0x660, {
    (Fn_Table)InitChestHuntManager, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveChestHuntManagerLinks,
    (Fn_Table)BlendChestHuntManagerPose, (Fn_Table)UpdateChestHuntManager, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, (Fn_Table)ShowChestHuntCount, NULL,
} };
extern const ClassDescriptor<84> g_submarineClass = { &g_switchedColliderClass, CLASS_SUBMARINE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Submarine), {
    (Fn_Table)InitSubmarine, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadSubmarine, NULL,
    NULL, (Fn_Table)HandleSubmarineNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSubmarine, (Fn_Table)UpdateSubmarine, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepSubmarine, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeSubmarineImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeSubmarineContactValue, (Fn_Table)ResolveSubmarineContact, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, (Fn_Table)ControlSubmarine, (Fn_Table)IsSubmarineCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<72> g_crabClass = { &g_colliderClass, CLASS_CRAB, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(Crab), {
    (Fn_Table)InitCrab, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCrab, (Fn_Table)LoadCrab, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartCrab, (Fn_Table)UpdateCrab, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleCrabHit, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_treasureChestClass = { &g_colliderClass, CLASS_TREASURE_CHEST, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(TreasureChest), {
    (Fn_Table)InitTreasureChest, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyTreasureChest, (Fn_Table)LoadTreasureChest, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTreasureChest, (Fn_Table)UpdateTreasureChest, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTreasureChest, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)ApplyTreasureChestHit, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeTreasureChestContactValue, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_soundStateObjectClass = { &g_colliderClass, CLASS_SOUND_STATE_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(SoundStateObject), {
    (Fn_Table)InitSoundStateObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySoundStateObject, (Fn_Table)LoadSoundStateObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSoundStateObject, (Fn_Table)UpdateSoundStateObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_objectCreatorClass = { &g_colliderClass, CLASS_OBJECT_CREATOR, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ObjectCreator), {
    (Fn_Table)InitObjectCreator, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadObjectCreator, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartObjectCreator, (Fn_Table)UpdateObjectCreator, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_pooledObjectClass = { &g_colliderClass, CLASS_POOLED_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(PooledObject), {
    (Fn_Table)InitPooledObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)AddToWorldQueue,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RemoveFromWorldQueue, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPooledObject, (Fn_Table)LoadPooledObject, NULL,
    NULL, (Fn_Table)HandlePooledObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPooledObject, (Fn_Table)UpdatePooledObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<74> g_pooledHolderClass = { &g_playerFlaggedColliderClass, CLASS_POOLED_HOLDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, sizeof(PooledHolder), {
    (Fn_Table)InitPooledHolder, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, NULL,
    NULL, (Fn_Table)HandlePooledHolderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPooledHolder,
    (Fn_Table)StartPooledHolder, (Fn_Table)UpdatePooledHolder, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestPooledHolderIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)ReleasePooledHolder, NULL,
} };
extern const ClassDescriptor<48> g_scalingVolumeClass = { &g_placedObjectClass, CLASS_SCALING_VOLUME, CLASS_FLAG_PLACED_OBJECT, 0x300, {
    (Fn_Table)InitScalingVolume, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadScalingVolume, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateScalingVolume, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawScalingVolume, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<74> g_contactListObjectClass = { &g_explosiveClass, CLASS_CONTACT_LIST_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_EXPLOSIVE, 0x6F0, {
    (Fn_Table)InitContactListObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterContactListObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyExplosive, (Fn_Table)LoadContactListObject, NULL,
    NULL, (Fn_Table)HandleExplosiveNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartExplosive, (Fn_Table)UpdateExplosive, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveContactListObject,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactListAttachments, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleExplosiveEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestContactListIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)AddExplosiveAimSpotContact, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleExplosiveContact, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)LaunchContactListObject, NULL,
} };
extern const ClassDescriptor<74> g_contactListObjectWithoutGravityClass = { &g_contactListObjectClass, CLASS_CONTACT_LIST_OBJECT_WITHOUT_GRAVITY, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_EXPLOSIVE, 0x710, {
    (Fn_Table)InitContactListObjectWithoutGravity, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterContactListObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyExplosive, (Fn_Table)LoadContactListObject, NULL,
    NULL, (Fn_Table)HandleExplosiveNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartExplosive, (Fn_Table)UpdateExplosive, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveContactListObject,
    (Fn_Table)StepContactListObjectWithoutGravity, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactListAttachments, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleExplosiveEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestContactListIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)AddExplosiveAimSpotContact, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleExplosiveContact, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)LaunchContactListObjectWithoutGravity, NULL,
} };
extern const ClassDescriptor<74> g_timedContactListObjectClass = { &g_contactListObjectClass, CLASS_TIMED_CONTACT_LIST_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_EXPLOSIVE, 0x710, {
    (Fn_Table)InitContactListObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterContactListObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyExplosive, (Fn_Table)LoadContactListObject, NULL,
    NULL, (Fn_Table)HandleExplosiveNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartExplosive, (Fn_Table)UpdateExplosive, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveTimedContactListObject,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactListAttachments, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleExplosiveEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestContactListIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)AddExplosiveAimSpotContact, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleExplosiveContact, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)LaunchTimedContactListObject, NULL,
} };
extern const ClassDescriptor<36> g_objectPoolClass = { &g_objectClass, CLASS_OBJECT_POOL, 0, sizeof(ObjectPool), {
    (Fn_Table)InitObjectPool, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObjectPool,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectPool, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObjectPool, NULL, NULL, NULL,
    (Fn_Table)ClearObjectPoolChoiceIfFlag, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
    (Fn_Table)LoadAnimatorBase, (Fn_Table)BindAnimatorRecord, NULL, (Fn_Table)GetAnimatorZeroProgress,
    NULL, (Fn_Table)FindAnimatorCursor, NULL, NULL,
} };
extern const CursorAnimatorMethods g_frameRunAnimatorMethods = { (AnimLoad)LoadFrameRunAnimator, (AnimBind)BindFrameRunAnimator, (AnimStep)StepFrameRunAnimator, (AnimProgress)GetFrameRunProgress, NULL, (AnimFind)FindAnimatorCursor, NULL, NULL };
extern const CursorAnimatorMethods g_framePingPongAnimatorMethods = { (AnimLoad)LoadFramePingPongAnimator, (AnimBind)BindFramePingPongAnimator, (AnimStep)StepFramePingPongAnimator, (AnimProgress)GetFramePingPongProgress, NULL, (AnimFind)FindAnimatorCursor, NULL, NULL };
extern const CursorAnimatorMethods g_randomJumpAnimatorMethods = { (AnimLoad)LoadRandomJumpAnimator, (AnimBind)BindAnimatorRecord, (AnimStep)StepRandomJumpAnimator, (AnimProgress)GetAnimatorZeroProgress, NULL, (AnimFind)FindAnimatorCursor, NULL, NULL };
extern const CursorAnimatorMethods g_angleFrameAnimatorMethods = { (AnimLoad)LoadAngleFrameAnimator, (AnimBind)BindAngleFrameAnimator, NULL, (AnimProgress)GetAnimatorZeroProgress, (AnimFollow)FollowObjectAngle, (AnimFind)FindAnimatorCursor, NULL, NULL };
extern const CursorAnimatorMethods g_scrollAnimatorMethods = { (AnimLoad)LoadScrollAnimator, (AnimBind)BindAnimatorRecord, (AnimStep)StepScrollAnimator, (AnimProgress)GetScrollProgress, NULL, (AnimFind)FindAnimatorCursor, NULL, NULL };
extern const CursorAnimatorMethods g_circleAnimatorMethods = { (AnimLoad)LoadCircleAnimator, (AnimBind)BindAnimatorRecord, (AnimStep)StepCircleAnimator, (AnimProgress)GetCircleProgress, NULL, (AnimFind)FindAnimatorCursor, NULL, NULL };
extern const CursorAnimatorMethods g_triangleAnimatorMethods = { (AnimLoad)LoadTriangleAnimator, (AnimBind)BindAnimatorRecord, NULL, (AnimProgress)GetAnimatorZeroProgress, (AnimFollow)UpdateTriangleAnimatorCursor, (AnimFind)FindAnimatorCursor, (AnimOutputs)GetTriangleOutputs, NULL };
extern const CursorAnimatorMethods g_crossfadeAnimatorMethods = {
    (AnimLoad)LoadCrossfadeAnimator, (AnimBind)BindCrossfadeAnimator, (AnimStep)StepCrossfadeAnimator, (AnimProgress)GetAnimatorZeroProgress,
    NULL, (AnimFind)FindCrossfadeCursor, NULL, NULL,
};
extern const ClassDescriptor<72> g_scaledOffsetObjectClass = { &g_colliderClass, CLASS_SCALED_OFFSET_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ScaledOffsetObject), {
    (Fn_Table)InitScaledOffsetObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadScaledOffsetObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartScaledOffsetObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, (Fn_Table)ResolveScaledOffsetContact, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_textureRenderObjectClass = { &g_placedObjectClass, CLASS_TEXTURE_RENDER_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x2F0, {
    (Fn_Table)InitTextureRenderObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)QueuePlacedObjectDraw, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<48> g_patrolStopClass = { &g_placedObjectClass, CLASS_PATROL_STOP, CLASS_FLAG_PLACED_OBJECT, 0x330, {
    (Fn_Table)InitPatrolStop, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePatrolStopNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPatrolStop, (Fn_Table)UpdatePatrolStop, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<100> g_raleighBossClass = { &g_coneAgentClass, CLASS_RALEIGH_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(RaleighBoss), {
    (Fn_Table)InitRaleighBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartRaleighBoss, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawConeGuard, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, (Fn_Table)ShowRaleighBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestRaleighBossIgnoresContactExceptPlatforms, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanRaleighBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseRaleighBossState, (Fn_Table)UpdateRaleighBossState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterRaleighBossState, (Fn_Table)CanRaleighBossAttackTarget, (Fn_Table)UpdateRaleighBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandRaleighBossLeap, (Fn_Table)LeapRaleighBossToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<100> g_muggshotBossClass = { &g_agentClass, CLASS_MUGGSHOT_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(MuggshotBoss), {
    (Fn_Table)InitMuggshotBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadMuggshotBoss, NULL,
    NULL, (Fn_Table)HandleMuggshotBossNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartMuggshotBoss, (Fn_Table)UpdateMuggshotBoss, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawMuggshotBoss, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, (Fn_Table)ShowMuggshotBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanMuggshotBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseMuggshotBossState, (Fn_Table)UpdateMuggshotBossState, (Fn_Table)LeaveMuggshotBossState,
    (Fn_Table)EnterMuggshotBossState, (Fn_Table)CanMuggshotBossAttackTarget, (Fn_Table)UpdateMuggshotBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<100> g_pandaKingBossClass = { &g_agentClass, CLASS_PANDA_KING_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(PandaKingBoss), {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartPandaKingBoss, (Fn_Table)UpdatePandaKingBoss, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePandaKingBossObjectEvent, (Fn_Table)ShowPandaKingBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanPandaKingBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdatePandaKingBossState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterPandaKingBossState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdatePandaKingBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<84> g_mzRubyDodgeColliderClass = { &g_switchedColliderClass, CLASS_MZ_RUBY_DODGE_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(MzRubyDodgeCollider), {
    (Fn_Table)InitMzRubyDodgeCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadMzRubyDodgeCollider, NULL,
    NULL, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMzRubyDodgeCollider, (Fn_Table)UpdateSwitchedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetMzRubyDodgeColliderPositionAt, (Fn_Table)GetMzRubyDodgeColliderRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMzRubyDodgeColliderActivation, (Fn_Table)JudgeMzRubyDodgeInput, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsMzRubyDodgeColliderImmuneToHit,
    (Fn_Table)ApplyHitToMzRubyDodgeCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<100> g_mzRubyBossClass = { &g_agentClass, CLASS_MZ_RUBY_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(MzRubyBoss), {
    (Fn_Table)InitMzRubyBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterMzRubyBoss, (Fn_Table)UnregisterMzRubyBoss,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadMzRubyBoss, NULL,
    NULL, (Fn_Table)HandleMzRubyBossNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartMzRubyBoss, (Fn_Table)UpdateMzRubyBoss, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyMzRubyBossTransform, (Fn_Table)DrawMzRubyBoss, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, (Fn_Table)ShowMzRubyBossGauge, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanMzRubyBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateMzRubyBossState, (Fn_Table)LeaveMzRubyBossState,
    (Fn_Table)EnterMzRubyBossState, (Fn_Table)CanMzRubyBossAttackTarget, (Fn_Table)UpdateMzRubyBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<28> g_mzRubyTimelineClass = { &g_objectClass, CLASS_MZ_RUBY_TIMELINE, 0, sizeof(MzRubyTimeline), {
    (Fn_Table)InitMzRubyTimeline, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartMzRubyTimeline, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<48> g_entryTableObjectClass = { &g_placedObjectClass, CLASS_ENTRY_TABLE_OBJECT, CLASS_FLAG_PLACED_OBJECT, sizeof(EntryTableObject), {
    (Fn_Table)InitEntryTableObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadEntryTable, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartEntryTableObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<72> g_followableObjectClass = { &g_triggerVolumeClass, CLASS_FOLLOWABLE_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(FollowableObject), {
    (Fn_Table)InitFollowableObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyTriggerVolume, (Fn_Table)LoadTriggerVolume, NULL,
    NULL, (Fn_Table)HandleFollowableObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)ResolveFollowableObjectLinks,
    (Fn_Table)StartTriggerVolume, (Fn_Table)UpdateTriggerVolume, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_targetFollowerClass = { &g_colliderClass, CLASS_TARGET_FOLLOWER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(TargetFollower), {
    (Fn_Table)InitTargetFollower, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadTargetFollowerRecords, NULL,
    NULL, (Fn_Table)HandleTargetFollowerNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)ResolveTargetFollowerLinks, (Fn_Table)UpdateTargetFollower, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTargetFollower, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_spirePointClass = { &g_pointObjectClass, CLASS_SPIRE_POINT, 0, sizeof(SpirePoint), {
    (Fn_Table)InitSpirePoint, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterSpirePoint, (Fn_Table)UnregisterSpirePoint,
    (Fn_Table)CloneObject, (Fn_Table)CopySpirePoint, (Fn_Table)LoadPointObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_railClass = { &g_pathCurveObjectClass, CLASS_RAIL, 0, sizeof(Rail), {
    (Fn_Table)InitRail, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterRail, (Fn_Table)UnregisterRail,
    (Fn_Table)CloneObject, (Fn_Table)CopyRail, (Fn_Table)LoadPathCurveObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartRail, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPathCurveObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_perchCurveClass = { &g_pathCurveObjectClass, CLASS_PERCH_CURVE, 0, sizeof(PerchCurve), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterPerchCurve, (Fn_Table)UnregisterPerchCurve,
    (Fn_Table)CloneObject, (Fn_Table)CopyPerchCurve, (Fn_Table)LoadPathCurveObject, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentPathCurveObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_oscillatorClass = { &g_objectClass, CLASS_OSCILLATOR, 0, sizeof(Oscillator), {
    (Fn_Table)InitOscillator, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<88> g_hoverBlasterClass = { &g_turningColliderClass, CLASS_HOVER_BLASTER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(HoverBlaster), {
    (Fn_Table)InitHoverBlaster, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleHoverBlasterNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartHoverBlaster, (Fn_Table)UpdateHoverBlaster, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTurningCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyHoverBlasterTint, (Fn_Table)DrawTurningCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyHoverBlasterPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideTurningColliderWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeHoverBlasterContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampTurningColliderContactLimit, (Fn_Table)CollectHoverBlasterContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)SetHoverBlasterTracked, (Fn_Table)ControlHoverBlaster, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsHoverBlasterImmuneToHit,
    (Fn_Table)ApplyHitToHoverBlaster, (Fn_Table)GetHoverBlasterHitPhase, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishHoverBlasterHit, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, NULL,
} };
extern const ClassDescriptor<84> g_turretClass = { &g_switchedColliderClass, CLASS_TURRET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Turret), {
    (Fn_Table)InitTurret, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleTurretNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTurret, (Fn_Table)UpdateTurret, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestTurretIgnoresContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleTurretActivation, (Fn_Table)ControlTurret, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartTurretEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetTurretInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetTurretTarget,
} };
extern const ClassDescriptor<100> g_seekingAgentClass = { &g_agentClass, CLASS_SEEKING_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(SeekingAgent), {
    (Fn_Table)InitSeekingAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleSeekingAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartSeekingAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleSeekingAgentObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSeekingAgentImmuneToHit,
    (Fn_Table)ApplyHitToSeekingAgent, (Fn_Table)GetSeekingAgentStateKind, (Fn_Table)StartSeekingAgentEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)HasAttachedSeekingTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateSeekingAgentState, (Fn_Table)LeaveSeekingAgentState,
    (Fn_Table)EnterSeekingAgentState, (Fn_Table)CanSeekingAgentAttackTarget, (Fn_Table)UpdateSeekingAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<84> g_swampSkiffClass = { &g_switchedColliderClass, CLASS_SWAMP_SKIFF, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(SwampSkiff), {
    (Fn_Table)InitSwampSkiff, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadSwampSkiff, NULL,
    NULL, (Fn_Table)HandleSwampSkiffNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSwampSkiff, (Fn_Table)UpdateSwampSkiff, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepSwampSkiff, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)ShowSwampSkiffDisplays, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeSwampSkiffContactValue, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplySwampSkiffLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwampSkiffActivation, (Fn_Table)ControlSwampSkiff, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<100> g_piranhaAgentClass = { &g_agentClass, CLASS_PIRANHA_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Piranha), {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandlePiranhaNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartPiranha, (Fn_Table)UpdatePiranha, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepPiranha, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanPiranhaSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChoosePiranhaState, (Fn_Table)UpdatePiranhaState, (Fn_Table)LeavePiranhaState,
    (Fn_Table)EnterPiranhaState, (Fn_Table)CanPiranhaAttackTarget, (Fn_Table)UpdatePiranhaGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<72> g_tikiTorchClass = { &g_colliderClass, CLASS_TIKI_TORCH, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(TikiTorch), {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTikiTorch, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_contactlessColliderClass = { &g_colliderClass, CLASS_CONTACTLESS_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ContactlessCollider), {
    (Fn_Table)InitContactlessCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<100> g_worldListedAgentClass = { &g_agentClass, CLASS_WORLD_LISTED_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(WorldListedAgent), {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterWorldListedAgent, (Fn_Table)UnregisterWorldListedAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyWorldListedAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanAgentSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterAgentState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<100> g_chickenAgentClass = { &g_worldListedAgentClass, CLASS_CHICKEN_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Chicken), {
    (Fn_Table)InitChicken, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterWorldListedAgent, (Fn_Table)UnregisterWorldListedAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyWorldListedAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartChicken, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleChickenObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanChickenSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterChickenState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateChickenFleeGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<100> g_bombRoosterAgentClass = { &g_worldListedAgentClass, CLASS_BOMB_ROOSTER_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(BombRooster), {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterWorldListedAgent, (Fn_Table)UnregisterWorldListedAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyWorldListedAgent, (Fn_Table)LoadAgent, NULL,
    NULL, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleBombRoosterObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, NULL, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanBombRoosterSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseBombRoosterState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterBombRoosterState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, NULL,
} };
extern const ClassDescriptor<48> g_chickenHuntManagerClass = { &g_placedObjectClass, CLASS_CHICKEN_HUNT_MANAGER, CLASS_FLAG_PLACED_OBJECT, sizeof(ChickenHuntManager), {
    (Fn_Table)InitChickenHuntManager, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandleChickenHuntManagerNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChickenHuntManager, (Fn_Table)UpdateChickenHuntManager, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, (Fn_Table)ShowChickenHuntDisplays, NULL,
} };
extern const ClassDescriptor<84> g_pathFollowerClass = { &g_switchedColliderClass, CLASS_PATH_FOLLOWER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(PathFollower), {
    (Fn_Table)InitPathFollower, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePathFollowerNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPathFollower, (Fn_Table)UpdatePathFollower, (Fn_Table)RecomputePathFollowerFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepPathFollower, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPathFollower, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdatePathFollowerAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)UpdatePathFollowerScreenElements, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdatePathFollowerBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollidePathFollowerWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputePathFollowerContactValue, NULL, NULL, NULL,
    (Fn_Table)ReleasePathFollowerContacts, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CapturePathFollowerPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandlePathFollowerActivation, (Fn_Table)ControlPathFollower, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartPathFollowerEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<84> g_jetpackClass = { &g_switchedColliderClass, CLASS_JETPACK, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(Jetpack), {
    (Fn_Table)InitJetpack, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleJetpackNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartJetpack, (Fn_Table)UpdateJetpack, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveJetpack,
    (Fn_Table)StepJetpack, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyJetpackHurtTint, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleJetpackActivation, (Fn_Table)ControlJetpack, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsJetpackImmuneToHit,
    (Fn_Table)ApplyHitToJetpack, (Fn_Table)HasJetpackAcceptedHit, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishJetpackHit, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<72> g_clockwerkBossClass = { &g_colliderClass, CLASS_CLOCKWERK_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x620, {
    (Fn_Table)InitClockwerkBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartClockwerkBoss, (Fn_Table)UpdateClockwerkBoss, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleClockwerkBossObjectEvent, (Fn_Table)ShowClockwerkBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_clockwerkHeadClass = { &g_colliderClass, CLASS_CLOCKWERK_HEAD, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, sizeof(ClockwerkHead), {
    (Fn_Table)InitClockwerkHead, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartClockwerkHead, (Fn_Table)UpdateClockwerkHead, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleClockwerkHeadObjectEvent, (Fn_Table)ShowClockwerkHeadBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<74> g_fireSlugClass = { &g_playerFlaggedColliderClass, CLASS_FIRE_SLUG, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, sizeof(FireSlug), {
    (Fn_Table)InitFireSlug, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartFireSlug, (Fn_Table)UpdateFireSlug, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveFireSlug,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, NULL,
} };
extern const ClassDescriptor<84> g_turretVanClass = { &g_pathFollowerClass, CLASS_TURRET_VAN, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(TurretVan), {
    (Fn_Table)InitTurretVan, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleTurretVanNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTurretVan, (Fn_Table)UpdateTurretVan, (Fn_Table)RecomputeTurretVan, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepPathFollower, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyTurretVanTint, (Fn_Table)DrawPathFollower, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdatePathFollowerAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)UpdatePathFollowerScreenElements, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdatePathFollowerBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollidePathFollowerWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputePathFollowerContactValue, NULL, NULL, (Fn_Table)ExtractTurretVanContacts,
    (Fn_Table)ReleasePathFollowerContacts, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureTurretVanTarget, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleTurretVanActivation, (Fn_Table)ControlTurretVan, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsTurretVanImmuneToHit,
    (Fn_Table)ApplyHitToTurretVan, (Fn_Table)HasTurretVanAcceptedHit, (Fn_Table)StartPathFollowerEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishTurretVanHit, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ScreenElementMethods g_spinningSpriteElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)SetupScreenElementText, (ElementFn)UpdateScreenElementSlide, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawSpinningSpriteElement, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ClassDescriptor<28> g_colorFadeClass = { &g_objectClass, CLASS_COLOR_FADE, 0, sizeof(ColorFade), {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<84> g_hackingAvatarClass = { &g_switchedColliderClass, CLASS_HACKING_AVATAR, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, sizeof(HackingAvatar), {
    (Fn_Table)InitHackingAvatar, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartHackingAvatar, (Fn_Table)UpdateHackingAvatar, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepHackingAvatar, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)ShowHackingAvatarCounters, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)NoteHackingAvatarContact, (Fn_Table)ResolveHackingAvatarContact, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, (Fn_Table)ControlHackingAvatar, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsHackingAvatarImmuneToHit,
    (Fn_Table)ApplyHitToHackingAvatar, (Fn_Table)HasHackingAvatarAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishHackingAvatar, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<72> g_modelPartColliderClass = { &g_colliderClass, CLASS_MODEL_PART_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x550, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueueModelPartDraws, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, NULL, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, NULL, (Fn_Table)AddContactVertexBlendVelocity,
    NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderLiquidContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_idLinkedObjectClass = { &g_placedObjectClass, CLASS_ID_LINKED_OBJECT, CLASS_FLAG_PLACED_OBJECT, sizeof(IdLinkedObject), {
    (Fn_Table)InitIdLinkedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartIdLinkedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<48> g_warpPageClass = { &g_placedObjectClass, CLASS_WARP_PAGE, CLASS_FLAG_PLACED_OBJECT, sizeof(WarpPage), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandleWarpPageNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadWarpPage,
    (Fn_Table)StartWarpPage, (Fn_Table)UpdateWarpPage, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyWarpPageTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ScreenElementMethods g_mapScreenListMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitWarpMenu, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetWarpMenuOpen, (ElementPadFn)HandleWarpMenuInput, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawWarpMenu, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ClassDescriptor<48> g_souvenirDisplayClass = { &g_placedObjectClass, CLASS_SOUVENIR_DISPLAY, CLASS_FLAG_PLACED_OBJECT, sizeof(SouvenirDisplay), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSouvenirDisplay, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<48> g_hideoutClass = { &g_placedObjectClass, CLASS_HIDEOUT, CLASS_FLAG_PLACED_OBJECT, sizeof(Hideout), {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartHideout, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ScreenElementMethods g_hideoutCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitHideoutCaption, (ElementFn)UpdateHideoutCaption, (ElementIntFn)SetHideoutCaptionOpen, (ElementPadFn)HandleHideoutCaptionInput, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawHideoutCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_movieSelectorMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitMovieSelector, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetMovieSelectorOpen, (ElementPadFn)HandleMovieSelectorInput, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawMovieSelector, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ScreenElementMethods g_sprintCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitSprintCaption, (ElementFn)UpdateSprintCaption, NULL, NULL, (ElementFn)ResetScreenElement, NULL, NULL, (ElementTextFn)SET_SCREEN_ELEMENT_TEXT, (ElementFn)DrawSprintCaption, NULL, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, NULL };
extern const ClassDescriptor<48> g_codeChecksumClass = { &g_placedObjectClass, CLASS_CODE_CHECKSUM, CLASS_FLAG_PLACED_OBJECT, sizeof(CodeChecksum), {
    (Fn_Table)InitCodeChecksum, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, NULL,
    NULL, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCodeChecksum, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    NULL, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, NULL, NULL,
} };
extern const ClassDescriptor<28> g_worldClass = { &g_objectClass, CLASS_WORLD, 0, sizeof(World), {
    (Fn_Table)InitWorldPools, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadWorld, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, (Fn_Table)UpdateWorld, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
extern const ClassDescriptor<28> g_cameraClass = { &g_objectClass, CLASS_CAMERA, 0, sizeof(Camera), {
    (Fn_Table)InitCamera, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, NULL,
    NULL, NULL, (Fn_Table)SendObjectNotification, NULL,
    (Fn_Table)StartObject, NULL, NULL, NULL,
    NULL, (Fn_Table)ReparentObject, NULL, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, NULL,
} };
