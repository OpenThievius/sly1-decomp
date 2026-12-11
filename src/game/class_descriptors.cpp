// SPDX-License-Identifier: CC0-1.0
// A file of data only, the first of .rodata (0x217380 to 0x2215A0): the class descriptors
// (include/class_descriptor.h) and the method tables of the other objects, those of animation
// curves, attachments, paths, screen elements, cursor animators and effects. Each class's group
// sits with the other classes whose methods are in the same file, but the groups are not in the
// order of those files: a file's read-only data all lands in its own .rodata, so these were
// defined in a file of their own, linked before every file with code (its empty code range in
// layout/us/files.tsv is where it sits in the link; matching/docs/AGENT_WORKFLOW.md, "Finding and proving
// a file"). Named after what it holds.
#include "common.h"
#include "class_descriptor.h"
#include "class_id.h"
#include "anim_curve.h"
#include "attachment.h"
#include "path_curve.h"
#include "screen_element.h"
#include "cursor_animator.h"
#include "functions/agent.h"
#include "functions/guard_squad.h"
#include "functions/agent_registration.h"
#include "functions/anim_record.h"
#include "functions/portrait_arc.h"
#include "functions/turret.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/camera_controller.h"
#include "functions/child_group_object.h"
#include "functions/aim_spot.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/colored_triangle_set.h"
#include "functions/commentary_best_time.h"
#include "functions/cone_guard.h"
#include "functions/effect.h"
#include "functions/effect_spawner.h"
#include "functions/entry_queue.h"
#include "functions/flagged_object.h"
#include "functions/game_progress.h"
#include "functions/swamp_skiff.h"
#include "functions/chicken_hunt.h"
#include "functions/hit_count_collider.h"
#include "functions/item_column.h"
#include "functions/link_constraint.h"
#include "functions/main_loop.h"
#include "functions/mode_walker.h"
#include "functions/movie_player.h"
#include "functions/object_cycler.h"
#include "functions/object_gatherer.h"
#include "functions/object_pool.h"
#include "functions/panda_king_boss.h"
#include "functions/screen_element_set.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/pair_controller.h"
#include "functions/path_curve.h"
#include "functions/path_follower.h"
#include "functions/player_contact.h"
#include "functions/explosive_hat.h"
#include "functions/path_speed_collider.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/player_link.h"
#include "functions/power_up.h"
#include "functions/player_request.h"
#include "functions/player_state2.h"
#include "functions/point_graph.h"
#include "functions/seeking_agent.h"
#include "functions/model_part_collider.h"
#include "functions/target_vector.h"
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
#include "functions/timed_object.h"
#include "functions/tint_blend_collider.h"
#include "functions/turning_collider.h"
#include "functions/raleigh_boss.h"
#include "functions/world_update.h"
#include "functions/mz_ruby_boss.h"
#include "functions/value_list_object.h"
#include "functions/attached_set.h"
#include "functions/patrol_stop.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/muggshot_boss.h"
#include "functions/clockwerk_boss.h"
#include "functions/world_listed_object.h"
#include "functions/zone_collider.h"

// g_aimPoseSourceBases: an attachment's table, then the base tables of the four families of animation
// curves (anim_curve.h), in the order of their factories; nothing refers to those four.
struct AttachmentAndCurveBases {
    AttachmentMethods attachment; // 0x00
    PositionCurveVt position;   // 0x28
    RotationCurveVt rotation;   // 0x38
    ScaleCurveVt scale;         // 0x48
    WeightCurveVt weight;       // 0x58
};

// The types of PathCurveVt's slots, for the spline's functions, which take a SplinePathCurve.
typedef void (*PathLoad)(PathCurve* self, BufferedStream* stream);
typedef void (*PathSample)(PathCurve* self, f32 t, Vec4* pos, Vec4* dir);
typedef void (*PathDraw)(PathCurve* self, s32 idx, Quad16* m, u8* a3, void* color, s32 a5);
typedef void (*PathTransform)(PathCurve* self, Mat4A* from, Mat4A* to);
typedef f32 (*PathArcAt)(PathCurve* self, f32 t);
typedef f32 (*PathFill)(PathCurve* self);
typedef void (*PathNearest)(PathCurve* self, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength);
typedef void (*PathNearestFrom)(PathCurve* self, f32 t, Vec4* pos, VectorConstraint* anchor, Vec4* outPos, Vec4* outDir, f32* outTime, f32* outLength);

void SetSwitchedColliderMode(SwitchedCollider* self, s32 mode);
void InitPauseMenu(PauseMenu* self);
void SetPauseMenuOpen(PauseMenu* self, s32 mode);
void UpdatePauseMenu(PauseMenu* self);
void SetPauseMenuMode(PauseMenu* self, s32 mode);
void ShowPauseMenu(PauseMenu* self);
void HidePauseMenu(PauseMenu* self);
void DrawPauseMenu(PauseMenu* self);
void ComputeObjectGathererContactValues(ObjectGatherer* self, BodyContact* contact);
void ResolveObjectGathererContact(ObjectGatherer* self, BodyContact* contact, s32 index);
void InitEffect(Effect* self, void* pos, f32 scale, Collider* target);
void UpdateColliderBounds(Collider* self);
void ComputePathFollowerContactValue(PathFollower* self, BodyContact* contact, s32 index);
void InitWarpMenu(WarpPageList* self);
void HandleWarpMenuInput(WarpPageList* self, PadRecord* pad);
void SetWarpMenuOpen(WarpPageList* self, s32 open);
void DrawWarpMenu(WarpPageList* self);

extern const ClassDescriptor<2> D_00217380 = { 0x0, 0x0, 0x0, 0x0, {
    0, 0,
} };
extern const Fn_Table g_cameraControllerMethods[6] = { 0, 0, 0, 0, (Fn_Table)UpdateIdleCameraController, 0 };
extern const Fn_Table g_targetCameraControllerMethods[6] = { (Fn_Table)ActivateTargetCameraController, (Fn_Table)DeactivateTargetCameraController, 0, 0, (Fn_Table)UpdateTargetCameraController, 0 };
extern const Fn_Table g_frameCameraControllerMethods[6] = { (Fn_Table)ActivateFrameCameraController, 0, 0, 0, (Fn_Table)UpdateFrameCameraController, 0 };
extern const Fn_Table g_valueCameraControllerMethods[6] = { (Fn_Table)ActivateValueCameraController, (Fn_Table)DeactivateValueCameraController, 0, 0, (Fn_Table)UpdateValueCameraController, 0 };
extern const Fn_Table g_onOffCameraControllerMethods[6] = { (Fn_Table)ActivateOnOffCameraController, (Fn_Table)DeactivateOnOffCameraController, (Fn_Table)NoteOnOffCameraControllerPushed, (Fn_Table)NoteOnOffCameraControllerRemoved, (Fn_Table)UpdateOnOffCameraController, 0 };
// The root every chain of parents ends at (matching/tools/classes.py's `root`).
extern const ClassHead g_classRoot = { 0, 0 };
extern const ClassDescriptor<28> g_objectClass = { &g_classRoot, CLASS_OBJECT, 0, 0x34, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<48> g_placedObjectClass = { &g_objectClass, CLASS_PLACED_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x2D0, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<86> g_colliderClass = { &g_placedObjectClass, CLASS_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x550, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    0, 0, 0, 0,
    0, (Fn_Table)GetBaseCurveLengthAtTime, (Fn_Table)GetBaseCurveTimeAtLength, (Fn_Table)GetPathCurveEndTime,
    (Fn_Table)GetPathCurveEndLength, 0, 0, 0,
    0, 0,
} };
extern const PathCurveVt g_pathCurveKind0Methods = { ReadPathCurve, SamplePathCurveAtTime, SamplePathCurveAtLength, DrawPathCurveSegment, TransformPathCurvePoints, GetPathCurveLengthAtTime, GetPathCurveTimeAtLength, GetPathCurveEndTime, GetPathCurveEndLength, FillPathCurveLengths, FindPathCurveNearestPoint, ProjectOntoPathCurveNearTime, ProjectOntoPathCurveNearLength, 0 };
extern const PathCurveVt g_pathCurveKind1Methods = { (PathLoad)ReadSplinePathCurve, (PathSample)SampleSplinePathAtTime, (PathSample)SampleSplinePathAtLength, (PathDraw)DrawSplinePathSegment, (PathTransform)TransformSplinePathPoints, (PathArcAt)GetSplineLengthAtTime, (PathArcAt)GetSplineTimeAtLength, GetPathCurveEndTime, GetPathCurveEndLength, (PathFill)FillSplinePathLengths, (PathNearest)FindSplinePathNearestPoint, (PathNearestFrom)FindSplinePathNearestTime, (PathNearestFrom)ProjectOntoSplinePathNearLength, 0 };
extern const ClassDescriptor<28> g_pathCurveObjectClass = { &g_objectClass, CLASS_PATH_CURVE_OBJECT, 0, 0x38, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadPathCurveObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentPathCurveObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_pointObjectClass = { &g_objectClass, CLASS_POINT_OBJECT, 0, 0x50, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadPointObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_textPointObjectClass = { &g_pointObjectClass, CLASS_TEXT_POINT_OBJECT, 0, 0x60, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadTextPointObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_transformObjectClass = { &g_objectClass, CLASS_TRANSFORM_OBJECT, 0, 0x80, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadTransformObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_arrivalPointClass = { &g_transformObjectClass, CLASS_ARRIVAL_POINT, 0, 0x100, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyArrivalPoint, (Fn_Table)LoadArrivalPoint, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartArrivalPoint, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<48> g_levelExitClass = { &g_placedObjectClass, CLASS_LEVEL_EXIT, CLASS_FLAG_PLACED_OBJECT, 0x330, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadLevelExit, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartLevelExit, (Fn_Table)UpdateLevelExit, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<48> g_lookupObjectClass = { &g_placedObjectClass, CLASS_LOOKUP_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x320, {
    (Fn_Table)InitLookupObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartLookupObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<48> g_coneVolumeClass = { &g_placedObjectClass, CLASS_CONE_VOLUME, CLASS_FLAG_PLACED_OBJECT, 0x620, {
    (Fn_Table)InitConeVolume, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterConeVolume, (Fn_Table)UnregisterConeVolume,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyConeVolume, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)RefreshConeVolume,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<124> g_switchedColliderClass = { &g_colliderClass, CLASS_SWITCHED_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x610, {
    (Fn_Table)InitSwitchedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateSwitchedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)InitScreenElement, (Fn_Table)SetupScreenElementText, (Fn_Table)UpdateScreenElementSlide, 0,
    0, (Fn_Table)ResetScreenElement, 0, 0,
    (Fn_Table)SetScreenElementText, (Fn_Table)DrawScreenElementText, 0, (Fn_Table)GetScreenElementSlideInTime,
    (Fn_Table)GetScreenElementHoldTime, (Fn_Table)GetScreenElementSlideOutTime, (Fn_Table)ShowScreenElement, (Fn_Table)HideScreenElement,
    (Fn_Table)SetScreenElementMode, (Fn_Table)SetScreenElementClock, (Fn_Table)AreScreenElementsTogether, 0,
    (Fn_Table)InitScreenElement, (Fn_Table)InitCounterCaption, (Fn_Table)UpdateCounterCaption, 0,
    0, (Fn_Table)ResetScreenElement, 0, 0,
    (Fn_Table)SetScreenElementText, (Fn_Table)DrawCounterCaption, 0, (Fn_Table)GetScreenElementSlideInTime,
    (Fn_Table)GetCaptionHoldTime, (Fn_Table)GetScreenElementSlideOutTime, (Fn_Table)ShowScreenElement, (Fn_Table)HideScreenElement,
    (Fn_Table)SetScreenElementMode, (Fn_Table)SetScreenElementClock, (Fn_Table)AreScreenElementsTogether, 0,
} };
extern const ScreenElementMethods g_livesCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_clueBottleCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_keyCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_coinCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_pairControllerCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetPairCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_minigameCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetMinigameCountCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_nitroCountCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_racePlaceCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_raceLapCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_hitCountCaptionAMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_hitCountCaptionBMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_swampSkiffFuelCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetSwampSkiffFuelCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_completionPercentCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_firstTallyCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_secondTallyCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCounterCaption, (ElementFn)UpdateCounterCaption, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawCounterCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetCaptionHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_gaugeBarElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitGauge, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawGauge, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
#ifdef VERSION_EU
// PAL: slot 8 holds SetScreenElementWideText, as PAL's other element tables do; US's
// SetCaptionTextAndSize is absent from PAL.
extern const ScreenElementMethods g_buttonHintElementMethods = {
    (ElementIntFn)InitScreenElement, (ElementFn)InitFramedElement, (ElementFn)UpdateScreenElementSlide, 0,
    0, (ElementFn)ResetScreenElement, 0, 0,
    (ElementTextFn)SetScreenElementWideText, (ElementFn)DrawElementWithFadedFrame, 0, (ElementTimeFn)GetScreenElementSlideInTime,
    (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement,
    (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0,
};
#else
extern const ScreenElementMethods g_buttonHintElementMethods = {
    (ElementIntFn)InitScreenElement, (ElementFn)InitFramedElement, (ElementFn)UpdateScreenElementSlide, 0,
    0, (ElementFn)ResetScreenElement, 0, 0,
    (ElementTextFn)SetCaptionTextAndSize, (ElementFn)DrawElementWithFadedFrame, 0, (ElementTimeFn)GetScreenElementSlideInTime,
    (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement,
    (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0,
};
#endif
extern const ScreenElementMethods g_pointerTextCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPointerTextCaption, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetElementTextAfterSlideOut, (ElementFn)DrawSlidingGlyphElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowElementUnlessTextPending, (ElementFn)HideElementOrDropPendingText, (ElementIntFn)SetElementModeApplyingPendingText, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreElementsTogetherOrPending, 0 };
extern const ScreenElementMethods g_copiedTextCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCopiedTextCaption, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetElementTextCopiedAfterSlideOut, (ElementFn)DrawMessageElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowElementUnlessCopiedTextPending, (ElementFn)HideElementOrDropCopiedText, (ElementIntFn)SetElementModeApplyingCopiedText, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_replayPromptElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitReplayPromptElement, (ElementFn)UpdateReplayPromptElement, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawReplayPromptElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_titleElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitTitleElement, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawTitleElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
#ifdef VERSION_EU
// PAL: slot 16 holds the generic SetScreenElementMode, where US's has SetElementModeRebuildingText
// (PAL's prompt has no pending word). Slot 8 stays SetScreenElementText, which PAL's translation
// table pairs with its SetScreenElementWideText, as in the other element tables.
extern const ScreenElementMethods g_promptElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPromptElement, (ElementFn)UpdatePromptElement, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawPromptElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
#else
extern const ScreenElementMethods g_promptElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPromptElement, (ElementFn)UpdatePromptElement, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawPromptElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetElementModeRebuildingText, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
#endif
extern const ScreenElementMethods g_timerElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitTimerElement, (ElementFn)UpdateTimerElement, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawTimerElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_letterboxElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitLetterboxElement, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawLetterboxElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetElementModeFollowingFade, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_letterGlyphElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitLetterGlyphElement, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawLetterGlyphElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_cyclingGlyphElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCyclingGlyphElement, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawScreenElementText, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetElementModeClearingFlag, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ClassDescriptor<28> g_coloredTriangleSetClass = { &g_objectClass, CLASS_COLORED_TRIANGLE_SET, 0, 0xA0, {
    (Fn_Table)InitColoredTriangles, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadColoredTriangles, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ScreenElementMethods g_pauseMenuElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitPauseMenu, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetPauseMenuOpen, (ElementPadFn)UpdatePauseMenu, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawPauseMenu, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowPauseMenu, (ElementFn)HidePauseMenu, (ElementIntFn)SetPauseMenuMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_stackedCaptionGroupMethods = { (ElementIntFn)InitItemColumn, (ElementFn)SetupItemColumn, (ElementFn)UpdateItemColumnSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawItemColumn, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)UpdateItemColumn, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ClassDescriptor<72> g_attachedSetClass = { &g_colliderClass, CLASS_ATTACHED_SET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_ATTACHED_SET, 0x6B0, {
    (Fn_Table)InitAttachedSet, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleAttachedSetNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartAttachedSet, (Fn_Table)UpdateAttachedSet, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateAttachedSetBounds, (Fn_Table)ForwardAttachedSetLinkStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAttachedSetHit,
} };
extern const ClassDescriptor<48> g_onOffObjectClass = { &g_placedObjectClass, CLASS_ON_OFF_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x470, {
    (Fn_Table)InitOnOffObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterOnOffObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadOnOffObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartOnOffObject, (Fn_Table)UpdateOnOffObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetOnOffObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawOnOffObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<74> g_maskedColliderClass = { &g_colliderClass, CLASS_MASKED_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x6C0, {
    (Fn_Table)InitMaskedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, 0,
} };
extern const ClassDescriptor<72> g_timedStateClass = { &g_colliderClass, CLASS_TIMED_STATE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleTimedStateNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateTimedState, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestTimedStateIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<74> g_playerFlaggedColliderClass = { &g_maskedColliderClass, CLASS_PLAYER_FLAGGED_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, 0x6C0, {
    (Fn_Table)InitPlayerFlaggedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, 0,
} };
extern const ClassDescriptor<74> g_massScalingColliderClass = { &g_maskedColliderClass, CLASS_MASS_SCALING_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x6D0, {
    (Fn_Table)InitMassScalingCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchContactObject, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, 0,
} };
extern const ClassDescriptor<74> g_latchedSwitchColliderClass = { &g_massScalingColliderClass, CLASS_LATCHED_SWITCH_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x6E0, {
    (Fn_Table)InitMassScalingCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateLatchedSwitchCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchAcceptedSwitchedCollider, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, 0,
} };
extern const ClassDescriptor<72> g_zoneColliderClass = { &g_colliderClass, CLASS_ZONE_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x7A0, {
    (Fn_Table)InitZoneCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyZoneCollider, (Fn_Table)LoadZoneCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartZoneCollider, (Fn_Table)UpdateZoneCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_triggerZoneClass = { &g_colliderClass, CLASS_TRIGGER_ZONE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x890, {
    (Fn_Table)InitTriggerZone, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyTriggerZone, (Fn_Table)LoadTriggerZone, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTriggerZone, (Fn_Table)UpdateTriggerZone, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTriggerZone, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleTriggerZoneEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    (Fn_Table)ReleaseTriggerZoneContacts, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_idLookupObjectClass = { &g_objectClass, CLASS_ID_LOOKUP_OBJECT, 0, 0x68, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)ResolveLookupIds, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<48> D_00219260 = { &g_placedObjectClass, CLASS_UNNAMED_4F, CLASS_FLAG_PLACED_OBJECT, 0x2D0, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<72> D_00219330 = { &g_colliderClass, CLASS_UNNAMED_2B, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x550, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_valueListObjectClass = { &g_objectClass, CLASS_VALUE_LIST_OBJECT, 0, 0x44, {
    (Fn_Table)InitValueListObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadValueList, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> D_002194E0 = { &g_objectClass, CLASS_UNNAMED_85, 0, 0x34, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const AttachmentMethods g_ownerPoseSourceMethods = {
    (AttachInit)InitPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, 0,
    (AttachGetPos)GetOwnerPosition, (AttachGetRot)GetOwnerRotation, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix,
    (AttachGetIndexed)GetOwnerIndexedValue, 0,
};
extern const AttachmentMethods g_snapshotPoseSourceMethods = {
    (AttachInit)InitSnapshotPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, 0,
    (AttachGetPos)GetSnapshotPosition, (AttachGetRot)GetSnapshotRotation, (AttachGetValue)GetSnapshotValue, (AttachGetMatrix)GetSnapshotMatrix,
    (AttachGetIndexed)GetSnapshotIndexedValue, 0,
};
extern const AttachmentMethods g_linkedPoseSourceMethods = { (AttachInit)InitLinkedPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, 0, (AttachGetPos)GetLinkedPosition, (AttachGetRot)GetLinkedRotation, (AttachGetValue)GetLinkedValue, (AttachGetMatrix)GetLinkedMatrix, (AttachGetIndexed)GetLinkedIndexedValue, 0 };
extern const AttachmentMethods g_identityPoseSourceMethods = { (AttachInit)InitIdentityPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, 0, (AttachGetPos)GetIdentityPosePosition, (AttachGetRot)GetIdentityPoseRotation, (AttachGetValue)GetNextPoseSourceValue, (AttachGetMatrix)GetIdentityPoseMatrix, (AttachGetIndexed)GetIdentityPoseIndexedValue, 0 };
extern const AttachmentAndCurveBases g_aimPoseSourceBases = {
    { (AttachInit)InitAimPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, 0, (AttachGetPos)GetOwnerPosition, (AttachGetRot)GetAimPoseRotation, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix, (AttachGetIndexed)GetOwnerIndexedValue, 0 },
    { (PositionCurveEval)EvaluateNoPositionCurve, 0, (PositionCurveTimes)GetNoPositionCurveTimes, 0 },
    { (RotationCurveEval)EvaluateNoRotationCurve, (RotationCurveGet)GetNoRotationCurve, 0, (RotationCurveTimes)GetNoRotationCurveTimes },
    { (ScaleCurveEval)EvaluateNoScaleCurve, 0, (ScaleCurveTimes)GetNoScaleCurveTimes, 0 },
    { (WeightCurveEval)EvaluateNoWeightCurve, 0, (WeightCurveTimes)GetNoWeightCurveTimes, 0 },
};
extern const WeightCurveVt g_weightCurveKind0Methods = { (WeightCurveEval)EvaluateTangentWeightCurve, (WeightCurveRead)ReadTangentWeightCurve, (WeightCurveTimes)GetTangentWeightCurveTimes, 0 };
extern const WeightCurveVt g_weightCurveKind1Methods = { (WeightCurveEval)EvaluateControlPointWeightCurve, (WeightCurveRead)ReadControlPointWeightCurve, (WeightCurveTimes)GetControlPointWeightCurveTimes, 0 };
extern const WeightCurveVt g_weightCurveKind2Methods = { (WeightCurveEval)EvaluateLinearWeightCurve, (WeightCurveRead)ReadLinearWeightCurve, (WeightCurveTimes)GetLinearWeightCurveTimes, 0 };
extern const WeightCurveVt g_weightCurveKind3Methods = { (WeightCurveEval)EvaluateAngleBlendCurve, 0, (WeightCurveTimes)GetNoWeightCurveTimes, 0 };
extern const WeightCurveVt g_weightCurveKind4Methods = { (WeightCurveEval)EvaluateValueBlendCurve, 0, (WeightCurveTimes)GetNoWeightCurveTimes, 0 };
extern const PositionCurveVt g_positionCurveKind0Methods = { (PositionCurveEval)EvaluateAxisPositionCurve, (PositionCurveRead)ReadAxisPositionCurve, (PositionCurveTimes)GetAxisPositionCurveTimes, 0 };
extern const PositionCurveVt g_positionCurveKind1Methods = { (PositionCurveEval)EvaluateVectorKeyPositionCurve, (PositionCurveRead)ReadVectorKeyPositionCurve, (PositionCurveTimes)GetVectorKeyPositionCurveTimes, 0 };
extern const PositionCurveVt g_positionCurveKind2Methods = { (PositionCurveEval)EvaluateBlendedPositionCurve, 0, (PositionCurveTimes)GetNoPositionCurveTimes, 0 };
extern const RotationCurveVt g_rotationCurveKind0Methods = { (RotationCurveEval)EvaluateAxisRotationCurve, (RotationCurveGet)GetAxisRotationCurve, (RotationCurveRead)ReadAxisRotationCurve, (RotationCurveTimes)GetAxisRotationCurveKeyTimes };
extern const RotationCurveVt g_rotationCurveKind1Methods = { (RotationCurveEval)EvaluateKeyedRotationCurve, (RotationCurveGet)GetKeyedRotationCurve, (RotationCurveRead)ReadKeyedRotationCurve, (RotationCurveTimes)GetKeyedRotationCurveKeyTimes };
extern const RotationCurveVt g_rotationCurveKind2Methods = { (RotationCurveEval)EvaluateBlendedRotationCurve, (RotationCurveGet)GetNoRotationCurve, 0, (RotationCurveTimes)GetNoRotationCurveTimes };
extern const ScaleCurveVt g_scaleCurveKind0Methods = { (ScaleCurveEval)EvaluateAxisScaleCurve, (ScaleCurveRead)ReadAxisScaleCurve, (ScaleCurveTimes)GetAxisScaleCurveKeyTimes, 0 };
extern const ScaleCurveVt g_scaleCurveKind1Methods = { (ScaleCurveEval)EvaluateKeyedScaleCurve, (ScaleCurveRead)ReadKeyedScaleCurve, (ScaleCurveTimes)GetKeyedScaleCurveKeyTimes, 0 };
extern const ClassDescriptor<28> g_animationClass = { &g_objectClass, CLASS_ANIMATION, CLASS_FLAG_ANIMATION, 0xB0, {
    (Fn_Table)InitAnimation, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyAnimation, (Fn_Table)LoadAnimation, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartClampedKinematicValue, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassHead g_animationPlayerMethods = { &g_classRoot, CLASS_ANIMATION_PLAYER_METHODS };
extern const AttachmentMethods g_trackPoseSourceMethods = { (AttachInit)InitPoseSource, (AttachCopy)CopyTrackPoseSource, (AttachRelease)ReleaseTrackPoseSource, 0, (AttachGetPos)GetTrackPosition, (AttachGetRot)GetTrackRotation, (AttachGetValue)GetTrackValue, (AttachGetMatrix)GetTrackScaleMatrix, (AttachGetIndexed)GetTrackIndexedValue, 0 };
extern const ClassDescriptor<28> g_skipAnimationPlayerClass = { &g_animationClass, CLASS_SKIP_ANIMATION_PLAYER, CLASS_FLAG_ANIMATION, 0xD0, {
    (Fn_Table)InitAnimation, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)SkipAnimationPlayerCopy, (Fn_Table)SkipAnimationPlayerLoad, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)SkipAnimationPlayerStart, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_stateGraphClass = { &g_objectClass, CLASS_STATE_GRAPH, 0, 0x54, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadStateGraph, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartStateGraph, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassHead g_stateWalkerMethods = { &g_classRoot, CLASS_STATE_WALKER_METHODS };
extern const ClassDescriptor<72> g_drawForwardingColliderClass = { &g_colliderClass, CLASS_DRAW_FORWARDING_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x550, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)ForwardColliderDraw, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_drawForwardingObjectClass = { &g_placedObjectClass, CLASS_DRAW_FORWARDING_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x2D0, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)ForwardPlacedObjectDraw, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<72> g_effectOwnerClass = { &g_colliderClass, CLASS_EFFECT_OWNER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitEffectOwner, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)ReleaseEffectOwner,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateEffectOwner, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveEffectsAndBounds,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawEffects, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)KeepEffectOwnerBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
// The effect kinds' tables of functions (GetEffectKindTable returns one per kind); their functions
// are in src/game/effect.cpp.
extern const Fn_Table g_basicEffectMethods[8] = { (Fn_Table)InitEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_fallingEffectMethods[8] = { (Fn_Table)InitFallingEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffectWithImpact, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_risingEffectMethods[8] = { (Fn_Table)InitRisingEffect, 0, 0, (Fn_Table)MoveDriftingEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffectWithImpactOnExit, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_impactEffectMethods[8] = { (Fn_Table)InitImpactEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_growingEffectMethods[8] = { (Fn_Table)InitGrowingEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_shrinkingFallEffectMethods[8] = { (Fn_Table)InitShrinkingFallEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_droppingEffectMethods[8] = { (Fn_Table)InitDroppingEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateDroppingEffect, (Fn_Table)DrawDroppingEffect, (Fn_Table)EndDroppingEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_streakEffectMethods[8] = { (Fn_Table)InitStreakEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawStreakEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_scaledEffectMethods[8] = { (Fn_Table)InitScaledEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_trailSegmentEffectMethods[8] = { (Fn_Table)InitTrailSegment, 0, (Fn_Table)DetachTrailSegment, (Fn_Table)MoveTrailSegment, (Fn_Table)UpdateEffect, (Fn_Table)DrawTrailSegment, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_spawningEffectMethods[8] = { (Fn_Table)InitSpawningEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)SpawnFollowUpEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_followUpEffectMethods[8] = { (Fn_Table)InitFollowUpEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_wideTrailSegmentEffectMethods[8] = { (Fn_Table)InitWideTrailSegment, 0, (Fn_Table)DetachTrailSegment, (Fn_Table)MoveTrailSegment, (Fn_Table)UpdateEffect, (Fn_Table)DrawTrailSegment, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_shortFallingEffectMethods[8] = { (Fn_Table)InitShortFallingEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_emitterEffectMethods[8] = {
    (Fn_Table)InitEmitterEffect, 0, 0, (Fn_Table)MoveEmitterEffect,
    (Fn_Table)UpdateEmitterEffect, (Fn_Table)DrawEmitterEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact,
};
extern const Fn_Table g_cameraSpaceEffectMethods[8] = { (Fn_Table)InitCameraSpaceEffect, 0, 0, (Fn_Table)MoveCameraSpaceEffect, (Fn_Table)RunEffectEndCallback, (Fn_Table)DrawCameraSpaceEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_longStreakEffectMethods[8] = { (Fn_Table)InitLongStreakEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawStreakEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_phasedEffectMethods[8] = { (Fn_Table)InitPhasedEffect, 0, 0, (Fn_Table)KeepPhasedEffectStill, (Fn_Table)AdvanceEffectPhases, (Fn_Table)DrawPhasedEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_projectileEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)CopyEffectSourceIds, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawProjectileEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectImpact };
extern const Fn_Table g_hitMarkEffectMethods[8] = { (Fn_Table)InitEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffectUntilDetached, (Fn_Table)DrawHitMarkEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_tumblingEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)SetRandomEffectSpin, 0, (Fn_Table)MoveTumblingEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleTumblingEffectImpact };
extern const Fn_Table g_aimedEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)AimEffectAtNearestObject, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_streakedEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)PlaceEffectAtSource, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawStreakedEffect, (Fn_Table)EndEffect, (Fn_Table)HandleStreakedEffectImpact };
extern const Fn_Table g_spinningEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)RandomizeEffectSpin, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawSpinningEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContactUnlessKind6 };
extern const Fn_Table g_facingEffectMethods[8] = { (Fn_Table)InitFacingEffect, 0, 0, (Fn_Table)MoveEffect, (Fn_Table)UpdateEffect, (Fn_Table)DrawFacingEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_delayedEffectMethods[8] = { (Fn_Table)InitDelayedEffect, 0, 0, (Fn_Table)MoveDelayedEffect, (Fn_Table)UpdateDelayedEffect, (Fn_Table)DrawDelayedEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const Fn_Table g_messageEffectMethods[8] = { (Fn_Table)InitEffect, (Fn_Table)ResolveEffectTarget, 0, (Fn_Table)MoveEffect, (Fn_Table)SendEffectMessagesAtRate, (Fn_Table)DrawEffect, (Fn_Table)EndEffect, (Fn_Table)HandleEffectContact };
extern const ClassDescriptor<48> g_worldListedObjectClass = { &g_placedObjectClass, CLASS_WORLD_LISTED_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x640, {
    (Fn_Table)InitWorldListedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)LeaveWorldLists, (Fn_Table)ReleaseWorldListedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateWorldListedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)CopyWorldListedObject,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveWorldListedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)SubmitWorldListedObjectBlock, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<48> g_effectSpawnerClass = { &g_placedObjectClass, CLASS_EFFECT_SPAWNER, CLASS_FLAG_PLACED_OBJECT, 0x350, {
    (Fn_Table)InitEffectSpawner, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyEffectSpawner, (Fn_Table)LoadEffectSpawner, 0,
    0, (Fn_Table)ReleaseEffectSpawnerHeld, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveEffectSpawnerLinks,
    (Fn_Table)StartEffectSpawner, (Fn_Table)UpdateEffectSpawner, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<28> g_memberObjectClass = { &g_transformObjectClass, CLASS_MEMBER_OBJECT, 0, 0x90, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadTransformObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartMemberObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SendMemberObjectMessage,
} };
extern const ClassDescriptor<28> g_groupMembersClass = { &g_memberObjectClass, CLASS_GROUP_MEMBERS, 0, 0xC0, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyGroupMembers, (Fn_Table)LoadGroupMembers, 0,
    0, 0, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveGroupMembers,
    (Fn_Table)StartMemberObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)BroadcastMessageToMembers,
} };
extern const ClassDescriptor<28> g_recordMemberClass = { &g_memberObjectClass, CLASS_RECORD_MEMBER, 0, 0xA0, {
    (Fn_Table)InitRecordMember, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyRecordMember, (Fn_Table)LoadRecordMember, 0,
    0, 0, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveRecordMemberTargets,
    (Fn_Table)StartMemberObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SendRecordMemberMessage,
} };
extern const ClassDescriptor<28> g_holdingMemberClass = { &g_recordMemberClass, CLASS_HOLDING_MEMBER, 0, 0xD0, {
    (Fn_Table)InitHoldingMember, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyRecordMember, (Fn_Table)LoadRecordMember, 0,
    0, (Fn_Table)ReleaseHeldObject, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveHoldingMemberTargets,
    (Fn_Table)StartMemberObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SendMessageAfterDelay,
} };
extern const ClassDescriptor<48> g_objectGroupClass = { &g_placedObjectClass, CLASS_OBJECT_GROUP, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_OBJECT_GROUP, 0x2F0, {
    (Fn_Table)InitObjectGroup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyObjectGroup, (Fn_Table)LoadObjectGroup, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartObjectGroup, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ScreenElementMethods g_arcElementMethods = { (ElementIntFn)InitArcPoints, (ElementFn)CreateArcLight, (ElementFn)UpdateArc, 0, 0, (ElementFn)ResetArc, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawArc, (ElementFn)QueueArcDraw, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetArcMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_binocucomScreenMethods = { (ElementIntFn)InitBinocucomScreen, (ElementFn)SetupBinocucomScreen, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetBinocucomScreenOpen, (ElementPadFn)HandleBinocucomPad, (ElementFn)ResetBinocucomScreen, (ElementFn)StartBinocucomScreen, (ElementFn)EndBinocucomScreen, (ElementTextFn)SetBinocucomText, (ElementFn)DrawBinocucomScreen, 0, (ElementTimeFn)GetBinocucomSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetBinocucomSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetBinocucomScreenMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ClassDescriptor<48> g_stepSequenceClass = { &g_placedObjectClass, CLASS_STEP_SEQUENCE, CLASS_FLAG_PLACED_OBJECT, 0x340, {
    (Fn_Table)InitStepSequence, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadStepSequence, 0,
    0, (Fn_Table)HandleStepSequenceNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartStepSequence, (Fn_Table)UpdateStepSequence, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<28> g_targetCurveClass = { &g_pathCurveObjectClass, CLASS_TARGET_CURVE, 0, 0x60, {
    (Fn_Table)InitTargetCurve, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterTargetCurve, (Fn_Table)UnregisterTargetCurve,
    (Fn_Table)CloneObject, (Fn_Table)CopyTargetCurve, (Fn_Table)LoadPathCurveObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadTargetCurve,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentPathCurveObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_targetPointClass = { &g_pointObjectClass, CLASS_TARGET_POINT, 0, 0x80, {
    (Fn_Table)InitTargetPoint, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterTargetPoint, (Fn_Table)UnregisterTargetPoint,
    (Fn_Table)CloneObject, (Fn_Table)CopyTargetPoint, (Fn_Table)LoadPointObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadTargetPoint,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<72> g_listedCollisionPartClass = { &g_colliderClass, CLASS_LISTED_COLLISION_PART, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitListedCollisionPart, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)AddToPartList, (Fn_Table)RemoveFromPartList,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyKeepingListLink, (Fn_Table)LoadListedCollisionPart, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepListedCollisionPart, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestListedCollisionPartIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const AttachmentMethods g_aimSwitchPoseSourceMethods = {
    (AttachInit)InitAim, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, (AttachUpdate)SwitchAimByTargetDistance,
    (AttachGetPos)GetOwnerPosition, (AttachGetRot)GetAimRotation, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix,
    (AttachGetIndexed)GetOwnerIndexedValue, 0,
};
extern const ClassDescriptor<28> g_aimBlendGridClass = { &g_objectClass, CLASS_AIM_BLEND_GRID, 0, 0x3F0, {
    (Fn_Table)InitAimBlendGrid, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadAimBlendGrid, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartAimBlendGrid, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<88> g_turningColliderClass = { &g_switchedColliderClass, CLASS_TURNING_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x720, {
    (Fn_Table)InitTurningCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTurningCollider, (Fn_Table)UpdateTurningCollider, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTurningCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawTurningCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideTurningColliderWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeTurningColliderContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampTurningColliderContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, 0,
} };
extern const AttachmentMethods g_childSumPoseSourceMethods = {
    (AttachInit)InitPoseSource, (AttachCopy)CopyPoseSource, (AttachRelease)ReleasePoseSource, 0,
    (AttachGetPos)SumChildPoseOffsets, (AttachGetRot)CombineChildPoseRotations, (AttachGetValue)GetOwnerValue, (AttachGetMatrix)GetIdentityMatrix,
    (AttachGetIndexed)GetOwnerIndexedValue, 0,
};
extern const ClassDescriptor<74> g_countedObjectClass = { &g_playerFlaggedColliderClass, CLASS_COUNTED_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, 0x6D0, {
    (Fn_Table)InitPlayerFlaggedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMaskedCollider, (Fn_Table)UpdateMaskedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)ReleaseCountedObject, 0,
} };
extern const ClassDescriptor<72> g_stateTriggerClass = { &g_colliderClass, CLASS_STATE_TRIGGER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x6C0, {
    (Fn_Table)InitStateTrigger, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyStateTrigger, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartStateTrigger, (Fn_Table)UpdateStateTrigger, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<78> g_timedObjectClass = { &g_colliderClass, CLASS_TIMED_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5D0, {
    (Fn_Table)InitTimedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateTimedObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    0, 0, 0, 0,
    (Fn_Table)SetTimedObjectTarget, (Fn_Table)EnterTimedObjectState,
} };
extern const ClassDescriptor<78> g_timedGroupClass = { &g_timedObjectClass, CLASS_TIMED_GROUP, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0xB10, {
    (Fn_Table)InitTimedGroup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadTimedGroup, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadTimedGroup,
    (Fn_Table)CloneTimedGroupEntries, (Fn_Table)UpdateTimedGroup, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetStaggeredColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawTimedGroup, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)ChooseTimedGroupState, (Fn_Table)SetTimedGroupMode, (Fn_Table)RequestTimedGroupEnd, (Fn_Table)FinishTimedGroup,
    (Fn_Table)SetTimedObjectTarget, (Fn_Table)EnterTimedGroupState,
} };
extern const ClassDescriptor<78> g_sequencedObjectClass = { &g_timedObjectClass, CLASS_SEQUENCED_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5F0, {
    (Fn_Table)InitSequencedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)SetupSequencedObject, (Fn_Table)UpdateSequencedObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawSequencedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestSequencedObjectIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)ChooseSequencedObjectState, (Fn_Table)SetSequencedObjectMode, (Fn_Table)RequestSequencedObjectEnd, (Fn_Table)FinishSequencedObject,
    (Fn_Table)SetTimedObjectTarget, (Fn_Table)EnterSequencedObjectState,
} };
extern const ClassDescriptor<78> g_blinkObjectClass = { &g_timedObjectClass, CLASS_BLINK_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x620, {
    (Fn_Table)InitBlinkObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)SetupBlinkObject, (Fn_Table)UpdateBlinkObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)ChooseBlinkObjectState, (Fn_Table)SetBlinkObjectMode, (Fn_Table)RequestBlinkObjectEnd, (Fn_Table)FinishBlinkObject,
    (Fn_Table)SetTimedObjectTarget, (Fn_Table)EnterBlinkObjectState,
} };
extern const ClassDescriptor<28> g_aimSpotClass = { &g_transformObjectClass, CLASS_AIM_SPOT, 0, 0xA0, {
    (Fn_Table)InitAimSpot, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterAimSpot, (Fn_Table)UnregisterAimSpot,
    (Fn_Table)CloneObject, (Fn_Table)CopyAimSpotData, (Fn_Table)ReadTransformObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_hookSpotClass = { &g_aimSpotClass, CLASS_HOOK_SPOT, 0, 0xC0, {
    (Fn_Table)InitHookSpot, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterAimSpot, (Fn_Table)UnregisterAimSpot,
    (Fn_Table)CloneObject, (Fn_Table)CopyAimSpotData, (Fn_Table)LoadHookSpot, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_targetVectorClass = { &g_pathCurveObjectClass, CLASS_TARGET_VECTOR, 0, 0x70, {
    (Fn_Table)InitTargetVector, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterTargetVector, (Fn_Table)UnregisterTargetVector,
    (Fn_Table)CloneObject, (Fn_Table)CopyTargetVector, (Fn_Table)LoadPathCurveObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartTargetVector, 0, 0, 0,
    0, (Fn_Table)ReparentPathCurveObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<72> g_idFilterObjectClass = { &g_colliderClass, CLASS_ID_FILTER_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5B0, {
    (Fn_Table)InitIdFilterObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyIdFilterObject, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartIdFilterObject, (Fn_Table)UpdateIdFilterObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestIdFilterIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, (Fn_Table)HandleIdFilterObjectContact, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_chainLinkClass = { &g_placedObjectClass, CLASS_CHAIN_LINK, CLASS_FLAG_PLACED_OBJECT, 0x340, {
    (Fn_Table)InitChainLink, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChainLink, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyChainLinkFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)SimulateChain, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<72> g_childGroupObjectClass = { &g_colliderClass, CLASS_CHILD_GROUP_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_CHILD_GROUP, 0x690, {
    (Fn_Table)InitChildGroupObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyChildGroupObject, (Fn_Table)LoadChildGroupObject, 0,
    0, (Fn_Table)HandleChildGroupNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChildGroupObject, (Fn_Table)UpdateChildGroupObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleChildGroupObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)RunKeyedChildGroupEntry, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleChildGroupObjectContact, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_entryQueueClass = { &g_objectClass, CLASS_ENTRY_QUEUE, 0, 0x6C, {
    (Fn_Table)InitEntryQueue, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<88> g_playerClass = { &g_turningColliderClass, CLASS_PLAYER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x2BF0, {
    (Fn_Table)InitPlayer, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlayer, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadPlayer, 0,
    0, (Fn_Table)HandlePlayerNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlayer, (Fn_Table)UpdatePlayer, (Fn_Table)RecomputePlayerFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)SetPlayerBoundsPoints,
    (Fn_Table)StepPlayer, (Fn_Table)SetPlayerPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlayerPose,
    (Fn_Table)BlendPlayerPose, (Fn_Table)DrawPlayer, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdatePlayerBounds, (Fn_Table)ApplySwingToHookBody,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollidePlayerWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputePlayerSlideRates, (Fn_Table)ResolvePlayerContact, (Fn_Table)ClampPlayerContactLimit, (Fn_Table)PrunePlayerContacts,
    (Fn_Table)ReleasePlayerContacts, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SavePlayerPreviousPosition, (Fn_Table)CapturePlayerPose, (Fn_Table)ApplyPlayerAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)SetPlayerTracked, (Fn_Table)ControlPlayer, (Fn_Table)IsPlayerCameraFree, (Fn_Table)IsPlayerImmuneToHit,
    (Fn_Table)ApplyHitToPlayer, (Fn_Table)GetPlayerHurtPhase, (Fn_Table)StartPlayerEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)RecoverPlayerFromHit, (Fn_Table)GetPlayerInteractFlags, (Fn_Table)ReceivePlayerNode, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetPlayerContactMode, (Fn_Table)IsPlayerGroundContact, 0,
} };
extern const ClassDescriptor<28> g_targetFindingPointClass = { &g_pointObjectClass, CLASS_TARGET_FINDING_POINT, 0, 0x70, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterPointObject, (Fn_Table)UnregisterPointObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyPointObject, (Fn_Table)LoadPointObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartPointObject, 0, 0, 0,
    0, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<72> g_explosiveHatClass = { &g_childGroupObjectClass, CLASS_EXPLOSIVE_HAT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_CHILD_GROUP, 0x6A0, {
    (Fn_Table)InitChildGroupObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyChildGroupObject, (Fn_Table)LoadChildGroupObject, 0,
    0, (Fn_Table)HandleExplosiveHatNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChildGroupObject, (Fn_Table)UpdateChildGroupObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepExplosiveHat, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleChildGroupObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestExplosiveHatIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)RunKeyedChildGroupEntry, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)StopExplosiveHat, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_decoyClass = { &g_colliderClass, CLASS_DECOY, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x560, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleDecoyNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartDecoy, (Fn_Table)UpdateDecoy, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeDecoyWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepDecoy, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleDecoyEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, (Fn_Table)CollectDecoyContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_guardSquadClass = { &g_objectClass, CLASS_GUARD_SQUAD, 0, 0x190, {
    (Fn_Table)InitGuardSquad, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, (Fn_Table)ResolveGuardSquadIds,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<100> g_agentClass = { &g_turningColliderClass, CLASS_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC10, {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanAgentSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterAgentState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<100> g_coneAgentClass = { &g_agentClass, CLASS_CONE_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC50, {
    (Fn_Table)InitConeGuard, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartConeGuard, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawConeGuard, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanConeGuardSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterAgentState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<100> g_flashlightAgentClass = { &g_agentClass, CLASS_FLASHLIGHT_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xD00, {
    (Fn_Table)InitFlashlightGuard, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleFlashlightGuardNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartFlashlightGuard, (Fn_Table)UpdateFlashlightGuard, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetFlashlightGuardFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanFlashlightGuardSeeTarget,
    (Fn_Table)AnswerFlashlightGuardSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterFlashlightGuardState, (Fn_Table)CanFlashlightGuardAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<72> g_contactTrackerClass = { &g_colliderClass, CLASS_CONTACT_TRACKER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x860, {
    (Fn_Table)InitContactTracker, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyContactTracker, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartContactTracker, (Fn_Table)CollectTouchingObjects, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactTrackerTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareContactTrackerHit,
} };
extern const ClassDescriptor<72> g_overlapTrackerClass = { &g_contactTrackerClass, CLASS_OVERLAP_TRACKER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x860, {
    (Fn_Table)InitOverlapTracker, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyContactTracker, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartContactTracker, (Fn_Table)UpdateOverlapTracker, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactTrackerTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareContactTrackerHit,
} };
extern const ClassDescriptor<28> g_flagShapeObjectClass = { &g_transformObjectClass, CLASS_FLAG_SHAPE_OBJECT, 0, 0x90, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadObjectTransformAndTables, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<72> g_flaggedObjectClass = { &g_colliderClass, CLASS_FLAGGED_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5C0, {
    (Fn_Table)InitFlaggedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyFlaggedObject, (Fn_Table)CollectChildLists, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)ResolveListIds,
    (Fn_Table)StartFlaggedObject, (Fn_Table)UpdateFlaggedObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleFlaggedObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_pointGraphObjectClass = { &g_objectClass, CLASS_POINT_GRAPH_OBJECT, 0, 0x58, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadPointGraph, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<48> g_cameraPositionedObjectClass = { &g_placedObjectClass, CLASS_CAMERA_POSITIONED_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x2E0, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartCameraPositionedObject, (Fn_Table)MoveObjectToCamera, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<72> g_objectCyclerClass = { &g_colliderClass, CLASS_OBJECT_CYCLER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x6A0, {
    (Fn_Table)InitObjectCycler, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyObjectCycler, (Fn_Table)LoadObjectCycler, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartObjectCycler, (Fn_Table)UpdateObjectCycler, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetObjectCyclerHandle, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepObjectCycler, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawObjectCycler, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectCyclerObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_pickupClass = { &g_placedObjectClass, CLASS_PICKUP, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdatePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, 0, (Fn_Table)SetPickupState,
} };
extern const ClassDescriptor<48> g_coinPickupClass = { &g_pickupClass, CLASS_COIN_PICKUP, CLASS_FLAG_PLACED_OBJECT, 0x3A0, {
    (Fn_Table)InitCoinPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, 0,
    0, (Fn_Table)HandleCoinPickupNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdateCoinPickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, 0, (Fn_Table)SetCoinPickupState,
} };
extern const ClassDescriptor<48> g_luckyCharmPickupClass = { &g_pickupClass, CLASS_LUCKY_CHARM_PICKUP, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitLuckyCharmPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdatePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, 0, (Fn_Table)SetLuckyCharmPickupState,
} };
extern const ClassDescriptor<48> g_treasureKeyClass = { &g_pickupClass, CLASS_TREASURE_KEY, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitTreasureKey, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdatePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, 0, (Fn_Table)SetTreasureKeyState,
} };
extern const ClassDescriptor<48> g_sprintHourglassClass = { &g_pickupClass, CLASS_SPRINT_HOURGLASS, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitSprintHourglass, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, 0,
    0, (Fn_Table)HandleSprintHourglassNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSprintHourglass, (Fn_Table)UpdateSprintHourglass, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, 0, (Fn_Table)SetSprintHourglassState,
} };
extern const ClassDescriptor<48> g_extraLifePickupClass = { &g_pickupClass, CLASS_EXTRA_LIFE_PICKUP, CLASS_FLAG_PLACED_OBJECT, 0x3A0, {
    (Fn_Table)InitExtraLifePickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, 0,
    0, (Fn_Table)HandleExtraLifePickupNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdateExtraLifePickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, 0, (Fn_Table)SetExtraLifePickupState,
} };
extern const ClassDescriptor<48> g_nitroPickupClass = { &g_pickupClass, CLASS_NITRO_PICKUP, CLASS_FLAG_PLACED_OBJECT, 0x390, {
    (Fn_Table)InitNitroPickup, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPickup, (Fn_Table)LoadPickup, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPickup, (Fn_Table)UpdateNitroPickup, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePickup,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPickupScale, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePickupContact, 0, (Fn_Table)SetPickupState,
} };
extern const ClassDescriptor<76> g_objectSetClass = { &g_colliderClass, CLASS_OBJECT_SET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5A0, {
    (Fn_Table)InitObjectSet, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadObjectSet, 0,
    0, (Fn_Table)HandleObjectSetNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadObjectSet,
    (Fn_Table)StartObjectSet, (Fn_Table)UpdateObjectSet, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestObjectSetIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchObjectSetContact, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)GetObjectSetActivationState, (Fn_Table)CollectObjectSet, (Fn_Table)NotifyObjectSetTarget, 0,
} };
extern const ClassDescriptor<76> g_flaggedObjectSetClass = { &g_objectSetClass, CLASS_FLAGGED_OBJECT_SET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5B0, {
    (Fn_Table)InitFlaggedObjectSet, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyFlaggedObjectSet, (Fn_Table)LoadObjectSet, 0,
    0, (Fn_Table)HandleObjectSetNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadObjectSet,
    (Fn_Table)StartObjectSet, (Fn_Table)UpdateObjectSet, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestObjectSetIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchObjectSetContact, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)GetFlaggedObjectSetActivationState, (Fn_Table)CollectFlaggedObjectSet, (Fn_Table)NotifyObjectSetTarget, 0,
} };
extern const ClassDescriptor<76> g_clueBottleClass = { &g_objectSetClass, CLASS_CLUE_BOTTLE, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5C0, {
    (Fn_Table)InitClueBottle, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyClueBottle, (Fn_Table)LoadClueBottle, 0,
    0, (Fn_Table)HandleObjectSetNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadObjectSet,
    (Fn_Table)StartClueBottle, (Fn_Table)UpdateClueBottle, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)SpinClueBottleTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleClueBottleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyClueBottlePendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestObjectSetIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)LatchObjectSetContact, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)GetObjectSetActivationState, (Fn_Table)CollectClueBottle, (Fn_Table)NotifyObjectSetTarget, 0,
} };
extern const ClassDescriptor<48> g_stateWalkerObjectClass = { &g_placedObjectClass, CLASS_STATE_WALKER_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x2E0, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadStateWalkerObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartStateWalkerObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<48> g_stateWalkerGroupClass = { &g_placedObjectClass, CLASS_STATE_WALKER_GROUP, CLASS_FLAG_PLACED_OBJECT, 0x330, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadStateWalkerGroup, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartStateWalkerGroup, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<84> g_vaultClass = { &g_switchedColliderClass, CLASS_VAULT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x800, {
    (Fn_Table)InitVault, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleVaultNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartVault, (Fn_Table)UpdateSwitchedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleVaultActivation, (Fn_Table)ControlVaultDials, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<28> g_gatherTargetClass = { &g_flagShapeObjectClass, CLASS_GATHER_TARGET, 0, 0xA0, {
    (Fn_Table)InitTransformObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterGatherTarget, (Fn_Table)UnregisterGatherTarget,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)ReadObjectTransformAndTables, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObjectKeepingTransform, (Fn_Table)TransformObjectIntoFrame, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<72> g_objectGathererClass = { &g_colliderClass, CLASS_OBJECT_GATHERER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x670, {
    (Fn_Table)InitObjectGatherer, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)AddObjectGatherer, (Fn_Table)RemoveObjectGatherer,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyObjectGatherer, (Fn_Table)LoadObjectGatherer, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartObjectGatherer, (Fn_Table)UpdateObjectGatherer, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepObjectGatherer, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyObjectGathererLodObject, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectGathererObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeObjectGathererContactValues, (Fn_Table)ResolveObjectGathererContact, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_pairControllerClass = { &g_placedObjectClass, CLASS_PAIR_CONTROLLER, CLASS_FLAG_PLACED_OBJECT, 0x660, {
    (Fn_Table)InitPairController, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)ResolvePairControllerLinks,
    (Fn_Table)BlendPairControllerPose, (Fn_Table)UpdatePairController, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, (Fn_Table)ShowPairControllerElement, 0,
} };
extern const ClassDescriptor<84> g_walkerColliderClass = { &g_switchedColliderClass, CLASS_WALKER_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x690, {
    (Fn_Table)InitWalkerCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadWalkerCollider, 0,
    0, (Fn_Table)HandleWalkerColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartWalkerCollider, (Fn_Table)UpdateWalkerCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepWalkerCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeWalkerColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeWalkerColliderContactValue, (Fn_Table)ResolveWalkerColliderContact, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, (Fn_Table)ControlWalkerCollider, (Fn_Table)IsWalkerColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<72> g_pairedObjectClass = { &g_colliderClass, CLASS_PAIRED_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5C0, {
    (Fn_Table)InitPairedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPairedObject, (Fn_Table)LoadPairedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPairedObject, (Fn_Table)UpdatePairedObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePairedHit, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_hitTargetClass = { &g_colliderClass, CLASS_HIT_TARGET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5B0, {
    (Fn_Table)InitHitTarget, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyHitTarget, (Fn_Table)LoadHitTarget, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartHitTarget, (Fn_Table)UpdateHitTarget, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepHitTarget, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)ApplyHitTargetHit, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeHitTargetContactValue, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_soundStateObjectClass = { &g_colliderClass, CLASS_SOUND_STATE_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitSoundStateObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySoundStateObject, (Fn_Table)LoadSoundStateObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSoundStateObject, (Fn_Table)UpdateSoundStateObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_objectCreatorClass = { &g_colliderClass, CLASS_OBJECT_CREATOR, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitObjectCreator, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadObjectCreator, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartObjectCreator, (Fn_Table)UpdateObjectCreator, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_pooledObjectClass = { &g_colliderClass, CLASS_POOLED_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x590, {
    (Fn_Table)InitPooledObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)AddToWorldQueue,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RemoveFromWorldQueue, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPooledObject, (Fn_Table)LoadPooledObject, 0,
    0, (Fn_Table)HandlePooledObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPooledObject, (Fn_Table)UpdatePooledObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<74> g_pooledHolderClass = { &g_playerFlaggedColliderClass, CLASS_POOLED_HOLDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, 0x7C0, {
    (Fn_Table)InitPooledHolder, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, 0,
    0, (Fn_Table)HandlePooledHolderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPooledHolder,
    (Fn_Table)StartPooledHolder, (Fn_Table)UpdatePooledHolder, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestPooledHolderIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)ReleasePooledHolder, 0,
} };
extern const ClassDescriptor<48> g_scalingVolumeClass = { &g_placedObjectClass, CLASS_SCALING_VOLUME, CLASS_FLAG_PLACED_OBJECT, 0x300, {
    (Fn_Table)InitScalingVolume, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadScalingVolume, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateScalingVolume, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawScalingVolume, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<74> g_contactListObjectClass = { &g_childGroupObjectClass, CLASS_CONTACT_LIST_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_CHILD_GROUP, 0x6F0, {
    (Fn_Table)InitContactListObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterContactListObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyChildGroupObject, (Fn_Table)LoadContactListObject, 0,
    0, (Fn_Table)HandleChildGroupNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChildGroupObject, (Fn_Table)UpdateChildGroupObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveContactListObject,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactListAttachments, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleChildGroupObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestContactListIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)RunKeyedChildGroupEntry, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleChildGroupObjectContact, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)LaunchContactListObject, 0,
} };
extern const ClassDescriptor<74> g_contactListObjectWithoutGravityClass = { &g_contactListObjectClass, CLASS_CONTACT_LIST_OBJECT_WITHOUT_GRAVITY, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_CHILD_GROUP, 0x710, {
    (Fn_Table)InitContactListObjectWithoutGravity, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterContactListObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyChildGroupObject, (Fn_Table)LoadContactListObject, 0,
    0, (Fn_Table)HandleChildGroupNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChildGroupObject, (Fn_Table)UpdateChildGroupObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveContactListObject,
    (Fn_Table)StepContactListObjectWithoutGravity, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactListAttachments, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleChildGroupObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestContactListIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)RunKeyedChildGroupEntry, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleChildGroupObjectContact, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)LaunchContactListObjectWithoutGravity, 0,
} };
extern const ClassDescriptor<74> g_timedContactListObjectClass = { &g_contactListObjectClass, CLASS_TIMED_CONTACT_LIST_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_CHILD_GROUP, 0x710, {
    (Fn_Table)InitContactListObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterContactListObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyChildGroupObject, (Fn_Table)LoadContactListObject, 0,
    0, (Fn_Table)HandleChildGroupNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChildGroupObject, (Fn_Table)UpdateChildGroupObject, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveTimedContactListObject,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyContactListAttachments, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleChildGroupObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestContactListIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)RunKeyedChildGroupEntry, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)HandleChildGroupObjectContact, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)LaunchTimedContactListObject, 0,
} };
extern const ClassDescriptor<36> g_objectPoolClass = { &g_objectClass, CLASS_OBJECT_POOL, 0, 0x170, {
    (Fn_Table)InitObjectPool, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObjectPool,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectPool, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObjectPool, 0, 0, 0,
    (Fn_Table)ClearObjectPoolChoiceIfFlag, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
    (Fn_Table)LoadAnimatorBase, (Fn_Table)BindAnimatorRecord, 0, (Fn_Table)GetAnimatorZeroProgress,
    0, (Fn_Table)FindAnimatorCursor, 0, 0,
} };
extern const CursorAnimatorMethods g_frameRunAnimatorMethods = { (AnimLoad)LoadFrameRunAnimator, (AnimBind)BindFrameRunAnimator, (AnimStep)StepFrameRunAnimator, (AnimProgress)GetFrameRunProgress, 0, (AnimFind)FindAnimatorCursor, 0, 0 };
extern const CursorAnimatorMethods g_framePingPongAnimatorMethods = { (AnimLoad)LoadFramePingPongAnimator, (AnimBind)BindFramePingPongAnimator, (AnimStep)StepFramePingPongAnimator, (AnimProgress)GetFramePingPongProgress, 0, (AnimFind)FindAnimatorCursor, 0, 0 };
extern const CursorAnimatorMethods g_randomJumpAnimatorMethods = { (AnimLoad)LoadRandomJumpAnimator, (AnimBind)BindAnimatorRecord, (AnimStep)StepRandomJumpAnimator, (AnimProgress)GetAnimatorZeroProgress, 0, (AnimFind)FindAnimatorCursor, 0, 0 };
extern const CursorAnimatorMethods g_angleFrameAnimatorMethods = { (AnimLoad)LoadAngleFrameAnimator, (AnimBind)BindAngleFrameAnimator, 0, (AnimProgress)GetAnimatorZeroProgress, (AnimFollow)FollowObjectAngle, (AnimFind)FindAnimatorCursor, 0, 0 };
extern const CursorAnimatorMethods g_scrollAnimatorMethods = { (AnimLoad)LoadScrollAnimator, (AnimBind)BindAnimatorRecord, (AnimStep)StepScrollAnimator, (AnimProgress)GetScrollProgress, 0, (AnimFind)FindAnimatorCursor, 0, 0 };
extern const CursorAnimatorMethods g_circleAnimatorMethods = { (AnimLoad)LoadCircleAnimator, (AnimBind)BindAnimatorRecord, (AnimStep)StepCircleAnimator, (AnimProgress)GetCircleProgress, 0, (AnimFind)FindAnimatorCursor, 0, 0 };
extern const CursorAnimatorMethods g_triangleAnimatorMethods = { (AnimLoad)LoadTriangleAnimator, (AnimBind)BindAnimatorRecord, 0, (AnimProgress)GetAnimatorZeroProgress, (AnimFollow)UpdateTriangleAnimatorCursor, (AnimFind)FindAnimatorCursor, (AnimOutputs)GetTriangleOutputs, 0 };
extern const CursorAnimatorMethods g_crossfadeAnimatorMethods = {
    (AnimLoad)LoadCrossfadeAnimator, (AnimBind)BindCrossfadeAnimator, (AnimStep)StepCrossfadeAnimator, (AnimProgress)GetAnimatorZeroProgress,
    0, (AnimFind)FindCrossfadeCursor, 0, 0,
};
extern const ClassDescriptor<72> g_scaledOffsetObjectClass = { &g_colliderClass, CLASS_SCALED_OFFSET_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x560, {
    (Fn_Table)InitScaledOffsetObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadScaledOffsetObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartScaledOffsetObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, (Fn_Table)ResolveScaledOffsetContact, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_textureRenderObjectClass = { &g_placedObjectClass, CLASS_TEXTURE_RENDER_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x2F0, {
    (Fn_Table)InitTextureRenderObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)QueuePlacedObjectDraw, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<48> g_patrolStopClass = { &g_placedObjectClass, CLASS_PATROL_STOP, CLASS_FLAG_PLACED_OBJECT, 0x330, {
    (Fn_Table)InitPatrolStop, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePatrolStopNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPatrolStop, (Fn_Table)UpdatePatrolStop, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<100> g_raleighBossClass = { &g_coneAgentClass, CLASS_RALEIGH_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xCA0, {
    (Fn_Table)InitRaleighBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartRaleighBoss, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawConeGuard, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, (Fn_Table)ShowRaleighBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestRaleighBossIgnoresContactExceptPlatforms, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanRaleighBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseRaleighBossState, (Fn_Table)UpdateRaleighBossState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterRaleighBossState, (Fn_Table)CanRaleighBossAttackTarget, (Fn_Table)UpdateRaleighBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandRaleighBossLeap, (Fn_Table)LeapRaleighBossToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<100> g_muggshotBossClass = { &g_agentClass, CLASS_MUGGSHOT_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xE50, {
    (Fn_Table)InitMuggshotBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadMuggshotBoss, 0,
    0, (Fn_Table)HandleMuggshotBossNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartMuggshotBoss, (Fn_Table)UpdateMuggshotBoss, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawMuggshotBoss, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, (Fn_Table)ShowMuggshotBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanMuggshotBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseMuggshotBossState, (Fn_Table)UpdateMuggshotBossState, (Fn_Table)LeaveMuggshotBossState,
    (Fn_Table)EnterMuggshotBossState, (Fn_Table)HasMuggshotBossClearLine, (Fn_Table)UpdateMuggshotBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<100> g_pandaKingBossClass = { &g_agentClass, CLASS_PANDA_KING_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC30, {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartPandaKingBoss, (Fn_Table)UpdatePandaKingBoss, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandlePandaKingBossObjectEvent, (Fn_Table)ShowPandaKingBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanPandaKingBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdatePandaKingBossState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterPandaKingBossState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdatePandaKingBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<84> g_mzRubyDodgeColliderClass = { &g_switchedColliderClass, CLASS_MZ_RUBY_DODGE_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x690, {
    (Fn_Table)InitMzRubyDodgeCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadMzRubyDodgeCollider, 0,
    0, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartMzRubyDodgeCollider, (Fn_Table)UpdateSwitchedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetMzRubyDodgeColliderPositionAt, (Fn_Table)GetMzRubyDodgeColliderRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMzRubyDodgeColliderActivation, (Fn_Table)JudgeMzRubyDodgeInput, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsMzRubyDodgeColliderImmuneToHit,
    (Fn_Table)ApplyHitToMzRubyDodgeCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<100> g_mzRubyBossClass = { &g_agentClass, CLASS_MZ_RUBY_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xCA0, {
    (Fn_Table)InitMzRubyBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterMzRubyBoss, (Fn_Table)UnregisterMzRubyBoss,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadMzRubyBoss, 0,
    0, (Fn_Table)HandleMzRubyBossNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartMzRubyBoss, (Fn_Table)UpdateMzRubyBoss, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyMzRubyBossTransform, (Fn_Table)DrawMzRubyBoss, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, (Fn_Table)ShowMzRubyBossGauge, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanMzRubyBossSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateMzRubyBossState, (Fn_Table)LeaveMzRubyBossState,
    (Fn_Table)EnterMzRubyBossState, (Fn_Table)CanMzRubyBossAttackTarget, (Fn_Table)UpdateMzRubyBossGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<28> g_mzRubyTimelineClass = { &g_objectClass, CLASS_MZ_RUBY_TIMELINE, 0, 0x48, {
    (Fn_Table)InitMzRubyTimeline, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartMzRubyTimeline, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<48> g_entryTableObjectClass = { &g_placedObjectClass, CLASS_ENTRY_TABLE_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x340, {
    (Fn_Table)InitEntryTableObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadEntryTable, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartEntryTableObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<72> g_followableObjectClass = { &g_zoneColliderClass, CLASS_FOLLOWABLE_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x7C0, {
    (Fn_Table)InitFollowableObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyZoneCollider, (Fn_Table)LoadZoneCollider, 0,
    0, (Fn_Table)HandleFollowableObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)ResolveFollowableObjectLinks,
    (Fn_Table)StartZoneCollider, (Fn_Table)UpdateZoneCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_targetFollowerClass = { &g_colliderClass, CLASS_TARGET_FOLLOWER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x5E0, {
    (Fn_Table)InitTargetFollower, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadTargetFollowerRecords, 0,
    0, (Fn_Table)HandleTargetFollowerNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)ResolveTargetFollowerLinks, (Fn_Table)UpdateTargetFollower, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTargetFollower, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<28> g_listedPointObjectClass = { &g_pointObjectClass, CLASS_LISTED_POINT_OBJECT, 0, 0x60, {
    (Fn_Table)InitListedPointObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterListedPointObject, (Fn_Table)UnregisterListedPointObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyListedPointObject, (Fn_Table)LoadPointObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentPointObject, (Fn_Table)ConvertPointObjectPosition, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_railClass = { &g_pathCurveObjectClass, CLASS_RAIL, 0, 0x5C, {
    (Fn_Table)InitRail, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterRail, (Fn_Table)UnregisterRail,
    (Fn_Table)CloneObject, (Fn_Table)CopyRail, (Fn_Table)LoadPathCurveObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartRail, 0, 0, 0,
    0, (Fn_Table)ReparentPathCurveObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_listedKeepObjectClass = { &g_pathCurveObjectClass, CLASS_LISTED_KEEP_OBJECT, 0, 0x40, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterListedKeepObject, (Fn_Table)UnregisterListedKeepObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyListedKeepObject, (Fn_Table)LoadPathCurveObject, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentPathCurveObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_oscillatorClass = { &g_objectClass, CLASS_OSCILLATOR, 0, 0x8F0, {
    (Fn_Table)InitOscillator, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<88> g_tintBlendColliderClass = { &g_turningColliderClass, CLASS_TINT_BLEND_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x760, {
    (Fn_Table)InitTintBlendCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleTintBlendColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTintBlendCollider, (Fn_Table)UpdateTintBlendCollider, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepTurningCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyTintBlendColliderTint, (Fn_Table)DrawTurningCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyTintBlendColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideTurningColliderWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeTintBlendColliderContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampTurningColliderContactLimit, (Fn_Table)CollectTintBlendColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)SetTintBlendColliderTracked, (Fn_Table)ControlTintBlendCollider, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsTintBlendColliderImmuneToHit,
    (Fn_Table)ApplyHitToTintBlendCollider, (Fn_Table)GetTintBlendColliderRequestPhase, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishTintBlendColliderRequest, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, 0,
} };
extern const ClassDescriptor<84> g_turretClass = { &g_switchedColliderClass, CLASS_TURRET, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x660, {
    (Fn_Table)InitTurret, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleTurretNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTurret, (Fn_Table)UpdateTurret, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestTurretIgnoresContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleTurretActivation, (Fn_Table)ControlTurret, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartTurretEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetTurretInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetTurretTarget,
} };
extern const ClassDescriptor<100> g_seekingAgentClass = { &g_agentClass, CLASS_SEEKING_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC50, {
    (Fn_Table)InitSeekingAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleSeekingAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartSeekingAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleSeekingAgentObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSeekingAgentImmuneToHit,
    (Fn_Table)ApplyHitToSeekingAgent, (Fn_Table)GetSeekingAgentStateKind, (Fn_Table)StartSeekingAgentEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)HasAttachedSeekingTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateSeekingAgentState, (Fn_Table)LeaveSeekingAgentState,
    (Fn_Table)EnterSeekingAgentState, (Fn_Table)CanSeekingAgentAttackTarget, (Fn_Table)UpdateSeekingAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<84> g_swampSkiffClass = { &g_switchedColliderClass, CLASS_SWAMP_SKIFF, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x6C0, {
    (Fn_Table)InitSwampSkiff, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadSwampSkiff, 0,
    0, (Fn_Table)HandleSwampSkiffNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartSwampSkiff, (Fn_Table)UpdateSwampSkiff, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepSwampSkiff, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)ShowSwampSkiffDisplays, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeSwampSkiffContactValue, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplySwampSkiffAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwampSkiffActivation, (Fn_Table)ControlSwampSkiff, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<100> g_piranhaAgentClass = { &g_agentClass, CLASS_PIRANHA_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC20, {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterAgent, (Fn_Table)UnregisterAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandlePiranhaNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartPiranha, (Fn_Table)UpdatePiranha, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepPiranha, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanPiranhaSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChoosePiranhaState, (Fn_Table)UpdatePiranhaState, (Fn_Table)LeavePiranhaState,
    (Fn_Table)EnterPiranhaState, (Fn_Table)CanPiranhaAttackTarget, (Fn_Table)UpdatePiranhaGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<72> g_tikiTorchClass = { &g_colliderClass, CLASS_TIKI_TORCH, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x560, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartTikiTorch, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_contactlessColliderClass = { &g_colliderClass, CLASS_CONTACTLESS_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitContactlessCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<100> g_worldListedAgentClass = { &g_agentClass, CLASS_WORLD_LISTED_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC20, {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterWorldListedAgent, (Fn_Table)UnregisterWorldListedAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyWorldListedAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleAgentObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanAgentSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterAgentState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<100> g_chickenAgentClass = { &g_worldListedAgentClass, CLASS_CHICKEN_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC30, {
    (Fn_Table)InitChicken, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterWorldListedAgent, (Fn_Table)UnregisterWorldListedAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyWorldListedAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartChicken, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleChickenObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanChickenSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseAgentState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterChickenState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateChickenFleeGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<100> g_bombRoosterAgentClass = { &g_worldListedAgentClass, CLASS_BOMB_ROOSTER_AGENT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC30, {
    (Fn_Table)InitAgent, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterWorldListedAgent, (Fn_Table)UnregisterWorldListedAgent,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyWorldListedAgent, (Fn_Table)LoadAgent, 0,
    0, (Fn_Table)HandleAgentNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadAgent,
    (Fn_Table)StartAgent, (Fn_Table)UpdateAgent, (Fn_Table)RecomputeTurningColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepAgent, (Fn_Table)SetColliderPosition, (Fn_Table)SetTurningColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetTurningColliderPose,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawAgent, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleBombRoosterObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyTurningColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeTurningColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestAgentIgnoresContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollideAgentWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputeAgentContactValue, (Fn_Table)ResolveTurningColliderContact, (Fn_Table)ClampAgentContactLimit, (Fn_Table)CollectTurningColliderContacts,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareAgentHit,
    (Fn_Table)HandleSwitchedColliderActivation, 0, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsAgentImmuneToHit,
    (Fn_Table)ApplyHitToAgent, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
    (Fn_Table)BuildTurningColliderHeadingMatrix, (Fn_Table)GetTurningColliderContactMode, (Fn_Table)IsTurningColliderGroundContact, (Fn_Table)CanBombRoosterSeeTarget,
    (Fn_Table)AnswerAgentSearchPoll, (Fn_Table)ChooseBombRoosterState, (Fn_Table)UpdateAgentState, (Fn_Table)LeaveAgentState,
    (Fn_Table)EnterBombRoosterState, (Fn_Table)CanAgentAttackTarget, (Fn_Table)UpdateAgentGoal, (Fn_Table)BuildAgentPath,
    (Fn_Table)LandAgentLeap, (Fn_Table)LeapAgentToPathPoint, (Fn_Table)SelectAgentTarget, 0,
} };
extern const ClassDescriptor<48> g_chickenHuntManagerClass = { &g_placedObjectClass, CLASS_CHICKEN_HUNT_MANAGER, CLASS_FLAG_PLACED_OBJECT, 0x6A0, {
    (Fn_Table)InitChickenHuntManager, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandleChickenHuntManagerNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartChickenHuntManager, (Fn_Table)UpdateChickenHuntManager, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, (Fn_Table)ShowChickenHuntDisplays, 0,
} };
extern const ClassDescriptor<84> g_pathFollowerClass = { &g_switchedColliderClass, CLASS_PATH_FOLLOWER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xBB0, {
    (Fn_Table)InitPathFollower, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePathFollowerNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPathFollower, (Fn_Table)UpdatePathFollower, (Fn_Table)RecomputePathFollowerFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepPathFollower, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPathFollower, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdatePathFollowerAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)UpdatePathFollowerScreenElements, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdatePathFollowerBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollidePathFollowerWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputePathFollowerContactValue, 0, 0, 0,
    (Fn_Table)ReleasePathFollowerContacts, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CapturePathFollowerPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandlePathFollowerActivation, (Fn_Table)ControlPathFollower, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsSwitchedColliderImmuneToHit,
    (Fn_Table)ApplyHitToSwitchedCollider, (Fn_Table)HasSwitchedColliderAcceptedRequest, (Fn_Table)StartPathFollowerEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishSwitchedCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<84> g_jetpackClass = { &g_switchedColliderClass, CLASS_JETPACK, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x710, {
    (Fn_Table)InitJetpack, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleJetpackNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartJetpack, (Fn_Table)UpdateJetpack, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveJetpack,
    (Fn_Table)StepJetpack, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyJetpackHurtTint, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleJetpackActivation, (Fn_Table)ControlJetpack, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsJetpackImmuneToHit,
    (Fn_Table)ApplyHitToJetpack, (Fn_Table)HasJetpackAcceptedHit, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishJetpackHit, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<72> g_clockwerkBossClass = { &g_colliderClass, CLASS_CLOCKWERK_BOSS, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x620, {
    (Fn_Table)InitClockwerkBoss, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartClockwerkBoss, (Fn_Table)UpdateClockwerkBoss, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleClockwerkBossObjectEvent, (Fn_Table)ShowClockwerkBossBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<72> g_clockwerkHeadClass = { &g_colliderClass, CLASS_CLOCKWERK_HEAD, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x570, {
    (Fn_Table)InitClockwerkHead, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartClockwerkHead, (Fn_Table)UpdateClockwerkHead, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleClockwerkHeadObjectEvent, (Fn_Table)ShowClockwerkHeadBar, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<74> g_pathSpeedColliderClass = { &g_playerFlaggedColliderClass, CLASS_PATH_SPEED_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_PLAYER_FLAGGED_COLLIDER, 0x6F0, {
    (Fn_Table)InitPathSpeedCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyMaskedCollider, (Fn_Table)LoadMaskedCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPathSpeedCollider, (Fn_Table)UpdatePathSpeedCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePathSpeedCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleMaskedColliderEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleMaskedColliderActivation, 0,
} };
extern const ClassDescriptor<84> g_modeWalkerObjectClass = { &g_pathFollowerClass, CLASS_MODE_WALKER_OBJECT, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0xC10, {
    (Fn_Table)InitModeWalkerObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleModeWalkerNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartModeWalkerObject, (Fn_Table)UpdateModeWalkerObject, (Fn_Table)RecomputeModeWalker, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepPathFollower, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyModeWalkerTint, (Fn_Table)DrawPathFollower, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdatePathFollowerAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)UpdatePathFollowerScreenElements, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdatePathFollowerBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, (Fn_Table)CollidePathFollowerWithObject, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)ComputePathFollowerContactValue, 0, 0, (Fn_Table)ExtractModeWalkerContacts,
    (Fn_Table)ReleasePathFollowerContacts, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureModeWalkerTarget, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleModeWalkerActivation, (Fn_Table)ControlModeWalker, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsModeWalkerImmuneToHit,
    (Fn_Table)ApplyHitToModeWalker, (Fn_Table)HasModeWalkerAcceptedRequest, (Fn_Table)StartPathFollowerEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishModeWalker, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ScreenElementMethods g_spinningSpriteElementMethods = { (ElementIntFn)InitScreenElement, (ElementFn)SetupScreenElementText, (ElementFn)UpdateScreenElementSlide, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawSpinningSpriteElement, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ClassDescriptor<28> g_colorFadeClass = { &g_objectClass, CLASS_COLOR_FADE, 0, 0x60, {
    (Fn_Table)InitObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<84> g_hitCountColliderClass = { &g_switchedColliderClass, CLASS_HIT_COUNT_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER | CLASS_FLAG_SWITCHED_COLLIDER, 0x760, {
    (Fn_Table)InitHitCountCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterSwitchedCollider, (Fn_Table)UnregisterSwitchedCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopySwitchedCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandleSwitchedColliderNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartHitCountCollider, (Fn_Table)UpdateHitCountCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepHitCountCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, (Fn_Table)ShowHitCountColliderCounters, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    (Fn_Table)NoteHitCountColliderContact, (Fn_Table)ResolveHitCountColliderContact, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureSwitchedColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
    (Fn_Table)HandleSwitchedColliderActivation, (Fn_Table)ControlHitCountCollider, (Fn_Table)IsSwitchedColliderCameraFree, (Fn_Table)IsHitCountColliderImmuneToHit,
    (Fn_Table)ApplyHitToHitCountCollider, (Fn_Table)HasHitCountColliderAcceptedRequest, (Fn_Table)StartSwitchedColliderEffect, (Fn_Table)SetSwitchedColliderMode,
    (Fn_Table)FinishHitCountCollider, (Fn_Table)GetSwitchedColliderInteractFlags, (Fn_Table)ShowSequenceOnBinocucomScreen, (Fn_Table)GetSwitchedColliderTarget,
} };
extern const ClassDescriptor<72> g_modelPartColliderClass = { &g_colliderClass, CLASS_MODEL_PART_COLLIDER, CLASS_FLAG_PLACED_OBJECT | CLASS_FLAG_COLLIDER, 0x550, {
    (Fn_Table)InitCollider, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterCollider, (Fn_Table)UnregisterCollider,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyCollider, (Fn_Table)LoadCollider, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendColliderNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCollider, (Fn_Table)RecomputeColliderFrame, (Fn_Table)ComputeColliderWorldFrame,
    (Fn_Table)SetColliderFrozen, (Fn_Table)ReparentCollider, (Fn_Table)ReframeColliderAnchors, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MoveCollider,
    (Fn_Table)StepCollider, (Fn_Table)SetColliderPosition, (Fn_Table)SetColliderRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetColliderVelocity, (Fn_Table)SetColliderSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawCollider, (Fn_Table)QueueModelPartDraws, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HandleObjectEvent, 0, (Fn_Table)ApplyColliderPendingMove,
    (Fn_Table)ApplyColliderPendingImpulse, (Fn_Table)ApplyColliderPendingImpulseHalfStep, (Fn_Table)UpdateColliderBounds, (Fn_Table)IgnoreColliderAttachmentStep,
    (Fn_Table)CopyColliderMeshesInFrame, (Fn_Table)NumberColliderParts, (Fn_Table)ComputeColliderImpulseResponse, (Fn_Table)AddParentVelocityToChildRows,
    (Fn_Table)TestCollidersIgnoreContact, (Fn_Table)CollideColliderParts, 0, (Fn_Table)AddContactVertexBlendVelocity,
    0, 0, 0, 0,
    0, 0, 0, (Fn_Table)NotifyContactHandlers,
    (Fn_Table)SaveColliderPreviousPosition, (Fn_Table)CaptureColliderPose, (Fn_Table)ApplyColliderAttachedSetContact, (Fn_Table)PrepareColliderHit,
} };
extern const ClassDescriptor<48> g_idLinkedObjectClass = { &g_placedObjectClass, CLASS_ID_LINKED_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x340, {
    (Fn_Table)InitIdLinkedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartIdLinkedObject, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<48> g_warpPageClass = { &g_placedObjectClass, CLASS_WARP_PAGE, CLASS_FLAG_PLACED_OBJECT, 0x570, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandleWarpPageNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadWarpPage,
    (Fn_Table)StartWarpPage, (Fn_Table)UpdateWarpPage, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyWarpPageTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ScreenElementMethods g_mapScreenListMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitWarpMenu, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetWarpMenuOpen, (ElementPadFn)HandleWarpMenuInput, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawWarpMenu, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ClassDescriptor<48> g_partHolderObjectClass = { &g_placedObjectClass, CLASS_PART_HOLDER_OBJECT, CLASS_FLAG_PLACED_OBJECT, 0x300, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPartHolder, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<48> g_hideoutClass = { &g_placedObjectClass, CLASS_HIDEOUT, CLASS_FLAG_PLACED_OBJECT, 0x350, {
    (Fn_Table)InitPlacedObject, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartHideout, (Fn_Table)UpdatePlacedObject, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ScreenElementMethods g_hideoutCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitHideoutCaption, (ElementFn)UpdateHideoutCaption, (ElementIntFn)SetHideoutCaptionOpen, (ElementPadFn)HandleHideoutCaptionInput, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawHideoutCaption, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_movieSelectorMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitMovieSelector, (ElementFn)UpdateScreenElementSlide, (ElementIntFn)SetMovieSelectorOpen, (ElementPadFn)HandleMovieSelectorInput, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawMovieSelector, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ScreenElementMethods g_timerCaptionMethods = { (ElementIntFn)InitScreenElement, (ElementFn)InitCommentaryPromptElement, (ElementFn)UpdateBestTimeState, 0, 0, (ElementFn)ResetScreenElement, 0, 0, (ElementTextFn)SetScreenElementText, (ElementFn)DrawFramedText, 0, (ElementTimeFn)GetScreenElementSlideInTime, (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement, (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0 };
extern const ClassDescriptor<48> g_codeChecksumClass = { &g_placedObjectClass, CLASS_CODE_CHECKSUM, CLASS_FLAG_PLACED_OBJECT, 0x6E0, {
    (Fn_Table)InitCodeChecksum, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachPlacedObject, (Fn_Table)DetachPlacedObject, (Fn_Table)RegisterPlacedObject, (Fn_Table)UnregisterPlacedObject,
    (Fn_Table)ClonePlacedObject, (Fn_Table)CopyPlacedObject, (Fn_Table)LoadPlacedObject, 0,
    0, (Fn_Table)HandlePlacedObjectNotification, (Fn_Table)SendObjectNotification, (Fn_Table)PostLoadPlacedObject,
    (Fn_Table)StartPlacedObject, (Fn_Table)UpdateCodeChecksum, (Fn_Table)RecomputePlacedObjectFrame, (Fn_Table)ComputePlacedObjectWorldFrame,
    (Fn_Table)SetPlacedObjectFrozen, (Fn_Table)ReparentPlacedObject, (Fn_Table)ReframePlacedObject, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, (Fn_Table)MovePlacedObject,
    (Fn_Table)BeginPlacedObjectMove, (Fn_Table)SetPlacedObjectPosition, (Fn_Table)SetPlacedObjectRotation, (Fn_Table)CopyPlacedObjectFrame,
    (Fn_Table)SetPlacedObjectVelocity, (Fn_Table)SetPlacedObjectSpin, (Fn_Table)GetPlacedObjectPositionAt, (Fn_Table)GetPlacedObjectRotationAt,
    (Fn_Table)ApplyPlacedObjectTransform, (Fn_Table)DrawPlacedObject, (Fn_Table)QueuePlacedObjectModelParts, (Fn_Table)UpdateAttachmentFrames,
    0, (Fn_Table)ApplyObjectFrameOffsetToPose, (Fn_Table)RemoveObjectFrameOffsetFromPose, (Fn_Table)ChooseActiveAttachments,
    (Fn_Table)UpdateLinkConstraint, (Fn_Table)HasObjectEventFlags, 0, 0,
} };
extern const ClassDescriptor<28> g_worldClass = { &g_objectClass, CLASS_WORLD, 0, 0x2360, {
    (Fn_Table)InitWorldPools, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadWorld, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, (Fn_Table)UpdateWorld, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
extern const ClassDescriptor<28> g_cameraClass = { &g_objectClass, CLASS_CAMERA, 0, 0x590, {
    (Fn_Table)InitCamera, (Fn_Table)ApplyObjectClassDefaults, (Fn_Table)AddObjectToParentList, (Fn_Table)RemoveObjectFromParentList,
    (Fn_Table)AttachObject, (Fn_Table)DetachObject, (Fn_Table)RegisterObject, (Fn_Table)UnregisterObject,
    (Fn_Table)CloneObject, (Fn_Table)CopyObjectData, (Fn_Table)LoadObjectProperties, 0,
    0, 0, (Fn_Table)SendObjectNotification, 0,
    (Fn_Table)StartObject, 0, 0, 0,
    0, (Fn_Table)ReparentObject, 0, (Fn_Table)AddObjectListener,
    (Fn_Table)RemoveObjectListener, (Fn_Table)AddObjectCallback, (Fn_Table)RemoveObjectCallback, 0,
} };
