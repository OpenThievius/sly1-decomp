# SPDX-License-Identifier: CC0-1.0
"""The loaders most classes share, and the readers other loaders reuse (docs/DISC.md, "Objects",
"Geometry", "Collision"):

    LoadObjectProperties  src/game/base_object.cpp         load_object_properties
    LoadPlacedObject      src/game/placed_object.cpp       load_placed_object
    LoadFollowRecord      src/game/placed_object.cpp       read_follow_record
    ReadPlacedObjectModel src/game/placed_object_model.cpp read_placed_object_model
    ReadAnimator          src/game/anim_record.cpp         read_animator
    LoadCollider          src/game/collider.cpp            load_collider
    ReadCollisionMesh    src/game/buffered_stream.cpp     read_mesh
    ReadFaceTree          src/game/buffered_stream.cpp     read_face_tree
    ReadPlaneTree         src/game/buffered_stream.cpp     read_plane_tree
    ReadVolumeTree        src/game/camera_zone.cpp         read_mesh_tables

None of these reads depends on state set before the loader runs (the init methods,
InitPlacedObject and InitCollider, set nothing a read tests). The one dependency inside them:
the value sets LoadPlacedObject reads after the model hold PlacedObject::valueCount floats each,
and valueCount (0x26C) is PlacedObject::model.valueCount (PlacedObjectModel at 0x22C, + 0x40), which
ReadPlacedObjectModel has just read.

Big arrays (vertices, faces, strips) are read and dropped; their counts are kept. Index checks
that retail does not make (a face's corners and the face across an edge, a tree's faces and
children) raise ValueError: retail would follow a wild pointer, so a failed check means the
reader has lost its place.
"""

import struct

from . import props, world
from .registry import loader

F32_MAX = struct.unpack("<f", struct.pack("<I", 0x7F7FFFFF))[0]  # FADE_DISTANCE_UNSET, F32_MAX

# LoadPlacedObject's defaults (DEFAULT_FADE_DISTANCE_FAR and _NEAR, placed_object.cpp), which
# ReadPlacedObjectModel's part defaults repeat (MODEL_PART_DEFAULT_OUTER_FADE and _INNER_FADE).
DEFAULT_FADE_FAR = struct.unpack("<f", struct.pack("<f", 1.0e10))[0]
DEFAULT_FADE_NEAR = 2000.0

# LinkRecord flags (include/attachment.h)
LINK_INNER_ROTATION = 0x1
LINK_OUTER_ROTATION = 0x2
LINK_FOLLOWS_FRAME = 0xC
LINK_CHAIN_SEGMENT = 0x10
LINK_TWO_SEGMENT_CHAIN = 0x20
LINK_EYE = 0x40
LINK_OWN_DRAW_QUADS = 0x80

# A model part's flags (include/model_part.h)
MODEL_PART_COPIES_PART = 0x001
MODEL_PART_HAS_AREA_MASK = 0x002
MODEL_PART_HAS_SORT_DIST = 0x004
MODEL_PART_HAS_FOG_STRENGTH = 0x008
MODEL_PART_HAS_OUTER_FADE = 0x010
MODEL_PART_HAS_INNER_FADE = 0x020
MODEL_PART_HAS_ANIMATOR = 0x040
MODEL_PART_HAS_ANGLE_FADE = 0x080
MODEL_PART_IS_OSCILLATED = 0x100
MODEL_PART_HAS_RADIUS_SCALE = 0x200

OSC_PART_MODE_NONE = -1          # include/oscillator.h

# ReadAnimator (include/cursor_animator.h, src/game/anim_record.cpp)
ANIMATOR_NONE = 0
ANIMATOR_LAST = 8                # ANIMATOR_EYE: GetAnimatorMethods knows types 1-8
ANIMATOR_PARAMS_STREAM_SIZE = 0x1C

FACE_TREE_NO_CHILD = 0xFFFF

_FACE_HEAD = struct.Struct("<3Hf3fB")   # three corners, radius, center, edge count
_S16_U16 = struct.Struct("<hH")
_S16_S16 = struct.Struct("<hh")
_TREE_NODE = struct.Struct("<3H")
_MESH_LINK = struct.Struct("<Hhh")


# --- LoadObjectProperties ---------------------------------------------------------------------

@loader("LoadObjectProperties")
def load_object_properties(s, obj, ctx):
    """LoadObjectProperties: the object's property records, nothing else."""
    props.read_property_records(s, obj, ctx)


# --- LoadPlacedObject -------------------------------------------------------------------------

@loader("LoadPlacedObject")
def load_placed_object(s, obj, ctx):
    """LoadPlacedObject: placement, view and fade, properties, model, follow record, value sets
    (PlacedObject::morphPresets), then the children (LoadChildObjects)."""
    f = obj.fields
    f["rot"] = s.rotation3()
    f["pos"] = s.vec3()
    f["visibilityMaskMode"] = s.u8()
    f["areaCullMode"] = s.u8()
    f["fadeCullMode"] = s.u8()
    f["visibilityMask"] = s.u32()
    far = s.f32()
    near = s.f32()
    f["extentRadius"] = s.f32()
    f["boundRadius"] = s.f32()
    if far == F32_MAX:
        far = DEFAULT_FADE_FAR
    if near == F32_MAX:
        near = min(DEFAULT_FADE_NEAR, far)
    f["fadeDistanceFar"] = far
    f["fadeDistanceNear"] = near
    props.read_property_records(s, obj, ctx)
    model = read_placed_object_model(s)
    f["model"] = model
    link = read_follow_record(s)
    if link is not None:
        f["linkRecord"] = link
    # desc->recomputeFrame reads nothing. valueCount is the model's weightCount (see the top).
    value_count = model["weightCount"]
    f["valueCount"] = value_count
    rows = []
    for _ in range(s.u8()):
        key = s.s16()
        rows.append((key, struct.unpack("<%df" % value_count, s.bytes(4 * value_count))))
    if rows:
        f["morphPresets"] = rows
    world.read_object_list(s, obj, ctx)


def read_follow_record(s):
    """LoadFollowRecord: a u32 of LINK_* flags and, when nonzero, what they select. The ids stay
    ids (ResolveFollowRecordObjects turns them into objects after the load). None for no record."""
    flags = s.u32()
    if not flags:
        return None
    rec = {"flags": flags}
    if flags & LINK_INNER_ROTATION:
        rec["m0"] = s.rotation3()
    if flags & LINK_OUTER_ROTATION:
        rec["m1"] = s.rotation3()
    if flags & LINK_FOLLOWS_FRAME:
        rec["followedFrameId"] = s.s16()   # FindFirstObjectById over the ancestors unless -1
    if flags & LINK_CHAIN_SEGMENT:
        rec["followed"] = s.s16()
    if flags & LINK_TWO_SEGMENT_CHAIN:
        rec["lowerSegment"] = s.s16()
        rec["quads"] = (s.vec3(), s.vec3())
        rec["angle"] = s.f32()             # WrapAngle'd by the loader
    if flags & LINK_EYE:
        rec["followed"] = s.s16()
        rec["second"] = s.s16()
    if flags & LINK_OWN_DRAW_QUADS:
        rec["unscaleByParent"] = s.u8()
    return rec


def read_placed_object_model(s):
    """ReadPlacedObjectModel: the model header, then each part: a copy of an earlier part with a
    new matrix, or a new part with its strips (DISC.md's meshes) and outlines (line meshes).
    Returns a summary: the header's values and counts of what the parts hold."""
    default_skinned = s.u8()
    header_byte = s.u8()
    target_ids = [s.s16() for _ in range(s.u8())]
    weight_count = s.u8()
    weights = struct.unpack("<%df" % weight_count, s.bytes(4 * weight_count))
    count = s.u16()
    copies = strips = outlines = animators = 0
    link_ids = []
    for i in range(count):
        flags = s.u16()
        if flags & MODEL_PART_COPIES_PART:
            source = s.s16()
            if not 0 <= source < i:
                raise ValueError("ReadPlacedObjectModel: part %d copies part %d (at 0x%X)" % (i, source, s.pos))
            s.skip(48)                     # ReadStreamMatrix4
            copies += 1
        if flags & MODEL_PART_HAS_AREA_MASK:
            s.skip(4)                      # pose->mask (u32)
        if flags & MODEL_PART_HAS_RADIUS_SCALE:
            s.skip(4)                      # radiusScale
        if flags & MODEL_PART_HAS_SORT_DIST:
            s.skip(4)                      # dist
        if flags & MODEL_PART_HAS_FOG_STRENGTH:
            s.skip(4)                      # fogStrength
        if flags & MODEL_PART_HAS_OUTER_FADE:
            s.skip(4)                      # outerFadeDistance
        if flags & MODEL_PART_HAS_INNER_FADE:
            s.skip(4)                      # innerFadeDistance
        if flags & MODEL_PART_HAS_ANIMATOR:
            read_animator(s)
            animators += 1
        if flags & MODEL_PART_HAS_ANGLE_FADE:
            s.skip(12 + 16)                # the fade's axis (vector3) and cubic (vector4)
        if flags & MODEL_PART_IS_OSCILLATED:
            link_ids.append(s.s16())       # OscillatedPart::id
            if s.s8() != OSC_PART_MODE_NONE:   # weightMode
                s.skip(16 + 48)            # end and start distance and weight, matrix4
            s.skip(3)                      # frameCount, secondStream, firstStream
        s.skip(12 + 4 + 2 + 3)             # center, radius, an s16 never used, cameraFacing, kind, flags
        if flags & MODEL_PART_COPIES_PART:
            continue                       # CopyModelPart reads nothing
        nstrips = s.u16()
        strips += nstrips
        for _ in range(nstrips):
            _read_strip(s, weight_count)
        noutlines = s.u16()
        outlines += noutlines
        for _ in range(noutlines):
            _read_outline(s, weight_count)
    return {
        "skinned": default_skinned,
        "headerByte": header_byte,
        "boneIds": target_ids,
        "weightCount": weight_count,
        "weights": weights,
        "count": count,
        "copies": copies,
        "strips": strips,
        "outlines": outlines,
        "animatorCount": animators,
        "linkIds": link_ids,
    }


def _read_strip(s, weight_count):
    """One strip of ReadPlacedObjectModel's strip loop."""
    s.skip(16)                             # center, radius
    nvecs = s.u8()
    nnrms = s.u8()
    ntints = s.u8()
    nuvs = s.u8()
    nrefs = s.u8()
    s.align(4)
    s.skip(nvecs * 12 + nnrms * 12 + ntints * 4 + nuvs * 8 + nrefs * 4)
    s.u16()                                # the shader (g_materials index)
    s.u8()                                 # litScale
    nbones = s.u8()
    s.skip(nbones)                         # bone indices, one u8 each
    s.skip(nbones * nvecs * 4)             # weights
    if weight_count != 0:
        s.skip(s.u16() * 12)               # morph positions
        s.skip(s.u16() * 12)               # morph normals
        s.skip(weight_count * nrefs * 4)   # per weight: nrefs u16 position, nrefs u16 normal indices


def _read_outline(s, weight_count):
    """One outline (line mesh) of ReadPlacedObjectModel's outline loop."""
    nvecs = s.u8()
    s.skip(nvecs * 12)
    s.skip(s.u8() * 4)                     # edge records
    nbones = s.u8()
    s.skip(nbones)                         # bone indices
    s.skip(nbones * nvecs * 4)             # weights
    if weight_count != 0:
        s.skip(s.u16() * 12)               # morph positions
        s.skip(weight_count * nvecs * 2)   # per weight: nvecs u16 position indices


def read_animator(s):
    """ReadAnimator: a u16 type (ANIMATOR_NONE: no animator) and, for one, 0x1C bytes of
    parameters its load method takes apart. None for none, else {type, recordKey, flag, params}."""
    kind = s.u16()
    if kind == ANIMATOR_NONE:
        return None
    if kind > ANIMATOR_LAST:
        # GetAnimatorMethods gives null and retail calls through it
        raise ValueError("ReadAnimator: unknown type %d (at 0x%X)" % (kind, s.pos - 2))
    params = s.bytes(ANIMATOR_PARAMS_STREAM_SIZE)
    key, flag = struct.unpack_from("<hH", params)
    return {"type": kind, "recordKey": key, "flag": flag, "params": params[4:]}


# --- LoadCollider -----------------------------------------------------------------------------

@loader("LoadCollider")
def load_collider(s, obj, ctx):
    """LoadCollider: the shared flag, the mesh and its face tree, mass, inertia and offset, the
    groups, node groups and face references, the second mesh and its tree, then
    LoadPlacedObject."""
    f = obj.fields
    f["meshShared"] = s.u8() & 1
    mesh = read_mesh(s)
    f["mesh"] = mesh
    f["sphereRadius"] = mesh["radius"]
    f["treeCount"] = read_face_tree(s, mesh)["count"]
    f["mass"] = s.f32()
    f["inertia"] = s.rotation3()
    f["offset"] = s.vec3()
    groups = [_S16_U16.unpack(s.bytes(4)) for _ in range(s.u16())]
    if groups:
        f["groups"] = groups
    node_groups = s.u32()
    s.skip(node_groups * 2)
    f["nodeGroupCount"] = node_groups
    ref_count = s.u32()
    f["refCount"] = ref_count
    if ref_count:
        f["refs"] = [_S16_S16.unpack(s.bytes(4)) for _ in range(ref_count)]
        s.skip((mesh["faceCount"] + 1) * 2)   # faceStarts: an s16 per face and one more
    mesh2 = read_mesh(s)
    f["mesh2"] = mesh2
    f["tree2Count"] = read_face_tree(s, mesh2)["count"]
    load_placed_object(s, obj, ctx)


def read_mesh(s):
    """ReadCollisionMesh: radius, u16 vertices (3 f32), u16 faces, u16 edges; per face three
    u16 corners, f32 radius, 3 f32 center, u8 edge count and per edge u16 two vertices and u16
    the face across. Returns {radius, vertCount, faceCount, edgeCount}."""
    radius = s.f32()
    vert_count = s.u16()
    s.skip(vert_count * 12)
    face_count = s.u16()
    edge_count = s.u16()
    data = s.data
    edges = 0
    for _ in range(face_count):
        p = s.pos
        s.skip(_FACE_HEAD.size)
        a, b, c, _r, _x, _y, _z, n = _FACE_HEAD.unpack_from(data, p)
        if a >= vert_count or b >= vert_count or c >= vert_count:
            raise ValueError("ReadCollisionMesh: a face's corner past %d vertices (at 0x%X)" % (vert_count, p))
        p = s.pos
        s.skip(n * 6)
        for i in range(n):
            if struct.unpack_from("<H", data, p + 6 * i + 4)[0] >= face_count:
                raise ValueError("ReadCollisionMesh: an edge's face past %d faces (at 0x%X)" % (face_count, p + 6 * i))
        edges += n
    if edges > edge_count:
        # the edges fill an array of edge_count records
        raise ValueError("ReadCollisionMesh: %d edges for %d (at 0x%X)" % (edges, edge_count, s.pos))
    return {"radius": radius, "vertCount": vert_count, "faceCount": face_count, "edgeCount": edge_count}


def read_face_tree(s, mesh):
    """ReadFaceTree: u16 node count, u16 cutNodeCapacity, per node u16 face, back and front child
    (FACE_TREE_NO_CHILD for none). `mesh` is read_mesh's result, for the face check."""
    count = s.u16()
    capacity = s.u16()
    data = s.data
    p = s.pos
    s.skip(count * 6)
    faces = mesh["faceCount"]
    for i in range(count):
        face, back, front = _TREE_NODE.unpack_from(data, p + 6 * i)
        if face >= faces or (back != FACE_TREE_NO_CHILD and back >= count) or (front != FACE_TREE_NO_CHILD and front >= count):
            raise ValueError("ReadFaceTree: node %d out of range (at 0x%X)" % (i, p + 6 * i))
    return {"count": count, "cutNodeCapacity": capacity}


def read_plane_tree(s):
    """ReadPlaneTree: u16 node count, per node 3 f32 normal, f32 offset, u32 below and above
    links (a leaf mask with PLANE_LINK_LEAF, else a node index). Returns the node count."""
    count = s.u16()
    s.skip(count * 24)
    return count


def read_mesh_tables(s):
    """ReadVolumeTree: u16 point count, per point f32 distance and 3 f32 normal; u16 link count,
    per link u16 point, s16 back and front link (-1 none). Returns (point count, link count)."""
    points = s.u16()
    s.skip(points * 16)
    links = s.u16()
    data = s.data
    p = s.pos
    s.skip(links * 6)
    for i in range(links):
        point, back, front = _MESH_LINK.unpack_from(data, p + 6 * i)
        if point >= points or not -1 <= back < links or not -1 <= front < links:
            raise ValueError("ReadVolumeTree: link %d out of range (at 0x%X)" % (i, p + 6 * i))
    return points, links
