# SPDX-License-Identifier: CC0-1.0
"""Class loaders, group C: object groups, transforms and points, camera zones, level exits, path
curves, spawn record members, visibility trees, point graphs, aim blend grids, colored triangles.

Each loader mirrors one retail function read for read; what they do besides reading (resolving
links, attaching to parents, allocating) takes no stream and is not modeled.
"""

from . import common, props, world
from .model import Obj
from .registry import loader

# Property index of EffectSpawnerRecord::kind (the GetOwnedSpawnRecord field descriptor at
# src/game/object_host_functions.cpp:3274, the 422nd RegisterObjectProperties fills).
PROP_SPAWN_RECORD_KIND = 421
SPAWN_SHAPE_MESH = 4
AIM_BLEND_SLOT_COUNT = 24      # include/aim_blend_grid.h


def _pos(v):
    return tuple(v)


def read_transform(s, obj):
    """ReadBufferedRotation3 then ReadBufferedVector3 into rot and pos."""
    obj.fields["rot"] = s.rotation3()
    obj.fields["pos"] = _pos(s.vec3())


def read_path_curve(s, kind):
    """CreatePathCurve (src/game/path_curve.cpp) and its read method: ReadPathCurve for kind 0,
    ReadSplinePathCurve for kind 1. Any other kind gives retail a null curve it then calls through,
    so it cannot occur in a level that loads. Returns the point count."""
    if kind not in (0, 1):
        raise NotImplementedError("CreatePathCurve: kind %d" % kind)
    s.u8()                      # wrap
    count = s.u8()
    for _ in range(count):
        s.f32()                 # time
        s.vec3()                # point
        if kind == 1:
            s.vec3()            # in tangent
            s.vec3()            # out tangent
    return count


def _create(s, parent, ctx):
    """CreateTypedRecord(class, id, script entry) followed by desc->load: world.create_inline."""
    return world.create_inline(s, parent, ctx)


def _clone(o, parent):
    """CreateObjectCopy: a copy of an object and the objects under it. Retail creates the copy
    with no script entry and then copies the source's scope (CopyObjectData), so the copy runs the
    same handlers in a scope of its own; the reader keeps the source's entry."""
    c = Obj(o.cls, o.id, o.script_entry, parent, o.start)
    c.end = o.end
    c.fields = dict(o.fields)
    c.fields["clone_of"] = o.start
    c.props = list(o.props)
    c.children = [_clone(k, c) for k in o.children]
    return c


def _clone_batches(ctx):
    """World::cloneBatches: one [copies] list per PushCloneBatch, in order, for the whole level."""
    b = getattr(ctx, "clone_batches", None)
    if b is None:
        b = []
        ctx.clone_batches = b
    return b


def _find_descendant(root, obj_id):
    """FindFirstObjectById over the objects under root."""
    for o in root.walk():
        if o is not root and o.id == obj_id:
            return o
    return None


@loader("LoadObjectGroup")
def load_object_group(s, obj, ctx):
    """LoadObjectGroup (src/game/swamp_skiff.cpp)."""
    read_transform(s, obj)
    member_count = s.u8()
    members = []
    batches = _clone_batches(ctx)
    for _ in range(member_count):
        cls_id = s.s16()
        if cls_id == -1:
            # PopSpawnedClone: the last copy left in the batch
            batch = batches[s.s16()]
            member = batch.pop()
            member.parent = obj
            obj.children.append(member)
        else:
            # CreateTypedRecord(class, world, NULL, id, script entry), load, PushCloneBatch
            obj_id = s.s16()
            script_entry = s.s16()
            member = Obj(cls_id, obj_id, script_entry, obj, s.pos - 6)
            obj.children.append(member)
            world_load(s, member, ctx)
            total = s.s16()
            batches.append([_clone(member, None) for _ in range(total - 1)])
        members.append(member)
    obj.fields["members"] = [m.id for m in members]
    override_count = s.u8()
    for _ in range(override_count):
        obj_id = s.s16()
        target = None
        for m in members:
            target = m if m.id == obj_id else _find_descendant(m, obj_id)
            if target is not None:
                break
        if target is None:
            raise NotImplementedError("LoadObjectGroup: override of id %d names no member" % obj_id)
        scope = s.s16()
        if scope != -1:
            target.fields["scriptScope"] = scope
        target.fields["visibilityMask"] = s.u32()
        fade_mode = s.s8()
        if fade_mode == 2:
            target.fields["fadeCullMode"] = 2
            far = s.f32()
            target.fields["fadeDistanceFar"] = 1.0e10 if far == 3.4028234663852886e38 else far
        props.read_property_records(s, target, ctx)
    if member_count == 1:
        before = len(obj.children)
        world.read_object_list(s, obj, ctx)
        # The children read here are reparented to the one member.
        moved = obj.children[before:]
        del obj.children[before:]
        for c in moved:
            c.parent = members[0]
            members[0].children.append(c)


def world_load(s, obj, ctx):
    """desc->load(obj, stream) on an object created here."""
    from .registry import load_object
    load_object(s, obj, ctx)
    obj.end = s.pos


@loader("LoadPickup")
def load_pickup(s, obj, ctx):
    """LoadPickup (src/game/pickup.cpp); SetAimSpotEnabled and ResolveObjectLinks read nothing."""
    common.load_placed_object(s, obj, ctx)


@loader("LoadPadlock")
def load_padlock(s, obj, ctx):
    """LoadPadlock (src/game/collectible.cpp)."""
    common.load_placed_object(s, obj, ctx)


@loader("LoadKeyLock")
def load_key_lock(s, obj, ctx):
    """LoadKeyLock (src/game/collectible.cpp)."""
    common.load_placed_object(s, obj, ctx)


@loader("LoadFlashlightBeam")
def load_flashlight_beam(s, obj, ctx):
    """LoadFlashlightBeam (src/game/effect_spawner.cpp)."""
    common.load_placed_object(s, obj, ctx)
    common.read_mesh_tables(s)


@loader("LoadCameraZone")
def load_camera_zone(s, obj, ctx):
    """LoadCameraZone (src/game/camera_zone.cpp)."""
    read_transform(s, obj)
    common.read_mesh_tables(s)
    curve = s.s8()
    if curve != -1:
        obj.fields["curveKind"] = curve
        obj.fields["curvePoints"] = read_path_curve(s, curve)
    else:
        obj.fields["fixedFrame"] = s.rotation3()
        obj.fields["frameOrigin"] = _pos(s.vec3())
    props.read_property_records(s, obj, ctx)


@loader("LoadEntryTable")
def load_entry_table(s, obj, ctx):
    """LoadEntryTable (src/game/carmelita.cpp); GatherObjectsOfClass reads nothing."""
    common.load_placed_object(s, obj, ctx)


@loader("LoadPathCurveObject")
def load_path_curve_object(s, obj, ctx):
    """LoadPathCurveObject (src/game/range_record.cpp)."""
    kind = s.u8()
    obj.fields["curveKind"] = kind
    obj.fields["curvePoints"] = read_path_curve(s, kind)
    props.read_property_records(s, obj, ctx)


@loader("ReadTransformObject")
def read_transform_object(s, obj, ctx):
    """ReadTransformObject (src/game/oscillator.cpp)."""
    read_transform(s, obj)
    props.read_property_records(s, obj, ctx)


@loader("LoadArrivalPoint")
def load_arrival_point(s, obj, ctx):
    """LoadArrivalPoint (src/game/oscillator.cpp)."""
    read_transform(s, obj)
    props.read_property_records(s, obj, ctx)
    count = s.s16()
    for _ in range(count):
        _create(s, obj, ctx)
    s.skip_block()
    obj.fields["ids"] = [s.s16() for _ in range(s.s16())]


@loader("LoadHookSpot")
def load_hook_spot(s, obj, ctx):
    """LoadHookSpot (src/game/two_bone_chain.cpp)."""
    read_transform_object(s, obj, ctx)


@loader("LoadGroupMembers")
def load_group_members(s, obj, ctx):
    """LoadGroupMembers (src/game/effect_spawner.cpp); which members join the group reads nothing."""
    read_transform_object(s, obj, ctx)
    total = s.s16()
    for _ in range(total):
        _create(s, obj, ctx)


@loader("LoadRecordMember")
def load_record_member(s, obj, ctx):
    """LoadRecordMember (src/game/effect_spawner.cpp). InitSpawnRecord zeroes the fresh record, so
    its shape kind is 0 unless a property record of ReadTransformObject sets it."""
    read_transform_object(s, obj, ctx)
    curve = s.s8()
    if curve != -1:
        obj.fields["curveKind"] = curve
        obj.fields["curvePoints"] = read_path_curve(s, curve)
    kind = props.prop_value(obj, PROP_SPAWN_RECORD_KIND, 0)
    obj.fields["kind"] = kind
    if kind == SPAWN_SHAPE_MESH:
        read_spawn_mesh(s)
    count = s.u16()
    if count != 0:
        read_spawn_record_colors(s, count)


def read_spawn_mesh(s):
    """ReadSpawnMesh (src/game/effect_spawner.cpp)."""
    for _ in range(s.u16()):
        s.vec3()
    for _ in range(s.u16()):
        s.u16()
        s.u16()
        s.u16()
        s.f32()
    s.vec3()


def read_spawn_record_colors(s, count):
    """ReadSpawnRecordColors (src/game/effect_spawner.cpp)."""
    s.u8()
    for _ in range(count):
        s.u32()


@loader("ReadObjectTransformAndTables")
def read_object_transform_and_tables(s, obj, ctx):
    """ReadObjectTransformAndTables (src/game/signal_repeater.cpp)."""
    read_transform(s, obj)
    common.read_mesh_tables(s)
    props.read_property_records(s, obj, ctx)


@loader("LoadLevelExit")
def load_level_exit(s, obj, ctx):
    """LoadLevelExit (src/game/oscillator.cpp)."""
    obj.fields["levelEntry"] = s.key_record()
    obj.fields["flaggedFadeText"] = s.key_record()
    read_transform(s, obj)
    common.read_mesh_tables(s)
    props.read_property_records(s, obj, ctx)
    count = s.s16()
    for _ in range(count):
        _create(s, obj, ctx)


@loader("LoadPointObject")
def load_point_object(s, obj, ctx):
    """LoadPointObject (src/game/climbable.cpp)."""
    obj.fields["pos"] = _pos(s.vec3())
    props.read_property_records(s, obj, ctx)


@loader("LoadBinocucomLabel")
def load_binocucom_label(s, obj, ctx):
    """LoadBinocucomLabel (climbable.cpp): ReadBufferedString; PAL ReadBufferedWideString."""
    load_point_object(s, obj, ctx)
    obj.fields["text"] = s.wide_string() if ctx.version == "eu" else s.string().decode("latin-1")


@loader("LoadVisibilityAreaTree")
def load_visibility_area_tree(s, obj, ctx):
    """LoadVisibilityAreaTree (src/game/visibility_area_tree.cpp)."""
    common.read_plane_tree(s)
    n = s.u16()
    for _ in range(n):
        s.u32()
    obj.fields["valueCount"] = n
    props.read_property_records(s, obj, ctx)


@loader("LoadPointGraph")
def load_point_graph(s, obj, ctx):
    """LoadPointGraph (src/game/point_graph.cpp)."""
    common.load_object_properties(s, obj, ctx)
    point_count = s.u16()
    outer = s.u16()
    link_count = s.u16() + outer
    tri_count = s.u16()
    for _ in range(point_count):
        s.vec3()
        for _ in range(s.u8()):
            s.u16()
    for _ in range(link_count * 2):
        s.u16()
    for _ in range(tri_count * 3):
        s.u16()
    face_count = s.u16()
    for _ in range(face_count):
        s.vec3()
        s.f32()
        s.s16()
        s.s16()
    obj.fields.update(pointCount=point_count, linkCount=link_count, triCount=tri_count,
                      faceCount=face_count)


@loader("LoadAimBlendGrid")
def load_aim_blend_grid(s, obj, ctx):
    """LoadAimBlendGrid (src/game/aim_blend_grid.cpp); AIM_BLEND_SLOT_COUNT slot ids first."""
    obj.fields["slots"] = [s.s16() for _ in range(AIM_BLEND_SLOT_COUNT)]
    obj.fields["resolution"] = s.s16()
    mesh = common.read_mesh(s)
    for _ in range(mesh["vertCount"]):
        s.s8()
    for _ in range(s.s16() * 4):
        s.s16()
    for _ in range(s.s16() * 3):
        s.s16()
    s.f32()
    props.read_property_records(s, obj, ctx)


@loader("LoadColoredTriangles")
def load_colored_triangles(s, obj, ctx):
    """LoadColoredTriangles (src/game/colored_triangle_set.cpp)."""
    props.read_property_records(s, obj, ctx)
    n = s.u16()
    for _ in range(n):
        s.f32()
        s.f32()
    for _ in range(4):
        s.f32()
    for _ in range(5):
        for _ in range(s.u16() * 3):
            s.u16()
    obj.fields["pointCount"] = n
