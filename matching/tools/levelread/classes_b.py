# SPDX-License-Identifier: CC0-1.0
"""The loaders of signal repeaters, conveyor belts, barrels, explosives, bees, rats, the
chest hunt's objects, darts, Carmelita and effect spawners.

Most of these read nothing past LoadCollider: what they add (ResolveObjectLinks,
FindOrGroupTriggeredEffects, FindDescendantById) looks up objects already read. Those lookups are
mirrored over the Obj tree, only to record which objects each one finds."""

from . import common, props
from .registry import loader

# RegisterObjectProperties's indexes (src/game/object_host_functions.cpp) of the properties read here.
PROP_BEE_MODE = 948      # Bee::mode, PROP_CLASS_DEFAULT 0
PROP_BEE_SWAP_KIND = 955  # Bee::endFrameId, -1 from InitBee
PROP_SPAWN_RECORD_KIND = 366        # SpawnSettings::kind, 0 from InitSpawnSettings

BEE_MODE_BUZZ = 0
BEE_MODE_PERCH = 1
BEE_FLY_FRAME_FIRST_ID = 0x23C
BEE_FLY_FRAME_CAPACITY = 16
BEE_PERCH_FRAME_FIRST_ID = 0x24D
BEE_PERCH_FRAME_CAPACITY = 8

RAT_WANDER_FRAME_FIRST_ID = 0x269
RAT_FLEE_FRAME_FIRST_ID = 0x279
RAT_FRAME_LAST_ID = 0x287

SPAWN_SHAPE_MESH = 4
PATH_CURVE_KIND_POLYLINE = 0
PATH_CURVE_KIND_SPLINE = 1


def _find_descendant(obj, obj_id):
    """FindDescendantById / a descendant-search link: the first object under obj with the id."""
    for o in obj.walk():
        if o is not obj and o.id == obj_id:
            return o
    return None


def _links(obj, ids):
    """ResolveObjectLinks, recorded: {link id: found descendant id or None}. Links that search the
    whole world can find objects outside obj; only those under obj are recorded."""
    obj.fields["links"] = {
        "0x%X" % i: (o.id if (o := _find_descendant(obj, i)) is not None else None) for i in ids
    }


# LoadSignalRepeater (signal_repeater.cpp)
@loader("LoadSignalRepeater")
def load_signal_repeater(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadConveyorBelt (conveyor_belt.cpp)
@loader("LoadConveyorBelt")
def load_conveyor_belt(s, obj, ctx):
    common.load_collider(s, obj, ctx)
    obj.fields["scrollPerSpeedU"] = s.f32()
    obj.fields["scrollPerSpeedV"] = s.f32()


# LoadBarrel (sneak_targets.cpp)
@loader("LoadBarrel")
def load_barrel(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadExplosive (explosive.cpp)
@loader("LoadExplosive")
def load_explosive(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadExplosiveShot (explosive_shot.cpp)
@loader("LoadExplosiveShot")
def load_explosive_shot(s, obj, ctx):
    load_explosive(s, obj, ctx)


# LoadBee (bee.cpp): the mode comes from the property records LoadPlacedObject
# read (class default 0); the objects it shows are its descendants with ids 0x23C-0x24B, and in
# perch mode also 0x24D-0x254.
@loader("LoadBee")
def load_bee(s, obj, ctx):
    common.load_collider(s, obj, ctx)
    mode = props.prop_value(obj, PROP_BEE_MODE, BEE_MODE_BUZZ)
    swap_kind = props.prop_value(obj, PROP_BEE_SWAP_KIND, -1)
    obj.fields["mode"] = mode
    obj.fields["endFrameId"] = swap_kind
    _links(obj, (0x256, 0x259))
    objs = []
    swap_index = None
    for i in range(BEE_FLY_FRAME_CAPACITY):
        kind = BEE_FLY_FRAME_FIRST_ID + i
        o = _find_descendant(obj, kind)
        if o is None:
            continue
        if mode == BEE_MODE_PERCH and swap_kind == kind:
            swap_index = len(objs)
        objs.append((kind, o.cls))
    obj.fields["objs"] = objs
    obj.fields["count"] = len(objs)
    if swap_index is not None:
        obj.fields["endFrame"] = swap_index
    if mode == BEE_MODE_PERCH:
        alt = []
        for i in range(BEE_PERCH_FRAME_CAPACITY):
            o = _find_descendant(obj, BEE_PERCH_FRAME_FIRST_ID + i)
            if o is not None:
                alt.append((o.id, o.cls))
        obj.fields["perchFrames"] = alt


# LoadRat (rat.cpp): its frames are its descendants with ids 0x269-0x278 (wandering) and
# 0x279-0x287 (fleeing).
@loader("LoadRat")
def load_rat(s, obj, ctx):
    common.load_collider(s, obj, ctx)
    found = [i for i in range(RAT_WANDER_FRAME_FIRST_ID, RAT_FRAME_LAST_ID + 1) if _find_descendant(obj, i)]
    obj.fields["wanderFrameCount"] = sum(1 for i in found if i < RAT_FLEE_FRAME_FIRST_ID)
    obj.fields["fleeFrameCount"] = sum(1 for i in found if i >= RAT_FLEE_FRAME_FIRST_ID)


# LoadCrab (chest_hunt.cpp)
@loader("LoadCrab")
def load_crab(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadTreasureChest (chest_hunt.cpp)
@loader("LoadTreasureChest")
def load_treasure_chest(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadSpawnPoint (chest_hunt.cpp)
@loader("LoadSpawnPoint")
def load_spawn_point(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadChestHuntKeyHolder (chest_hunt.cpp)
@loader("LoadChestHuntKeyHolder")
def load_chest_hunt_key_holder(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadDart (dart.cpp)
@loader("LoadDart")
def load_dart(s, obj, ctx):
    common.load_collider(s, obj, ctx)


# LoadCarmelita (carmelita.cpp): reads nothing past the collider.
@loader("LoadCarmelita")
def load_carmelita_records(s, obj, ctx):
    common.load_collider(s, obj, ctx)


def read_path_curve(s, kind):
    """CreatePathCurve(kind) then its read method: ReadPolyline (kind 0) or ReadSpline
    (kind 1) (path_curve.cpp); another kind makes no curve and reads nothing. Gives the point count."""
    if kind not in (PATH_CURVE_KIND_POLYLINE, PATH_CURVE_KIND_SPLINE):
        return None
    s.u8()  # wrap
    count = s.u8()
    for _ in range(count):
        s.f32()
        s.vec3()
        if kind == PATH_CURVE_KIND_SPLINE:
            s.vec3()
            s.vec3()
    return count


def read_spawn_mesh(s):
    """ReadSpawnMesh (effect_spawner.cpp). Gives (vertex count, triangle count)."""
    vertices = s.u16()
    for _ in range(vertices):
        s.vec3()
    triangles = s.u16()
    for _ in range(triangles):
        s.u16()
        s.u16()
        s.u16()
        s.f32()
    s.vec3()  # extent
    return vertices, triangles


def read_spawn_record_colors(s, count):
    """ReadParticleColors (effect_spawner.cpp): the paired byte, then count u32 colors."""
    s.u8()
    for _ in range(count):
        s.u32()


# LoadEffectSpawner (effect_spawner.cpp): the record's kind is InitSpawnSettings's 0 unless a
# property record read by LoadPlacedObject set it.
@loader("LoadEffectSpawner")
def load_effect_spawner(s, obj, ctx):
    common.load_placed_object(s, obj, ctx)
    curve_kind = s.s8()
    if curve_kind != -1:
        obj.fields["keyCurve"] = (curve_kind, read_path_curve(s, curve_kind))
    kind = props.prop_value(obj, PROP_SPAWN_RECORD_KIND, 0)
    obj.fields["kind"] = kind
    if kind == SPAWN_SHAPE_MESH:
        obj.fields["mesh"] = read_spawn_mesh(s)
    colors = s.u16()
    obj.fields["colorCount"] = colors
    if colors != 0:
        read_spawn_record_colors(s, colors)
