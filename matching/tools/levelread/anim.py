# SPDX-License-Identifier: CC0-1.0
"""Animations (class 0x83, LoadAnimation), blend animations (0x84, SkipBlendAnimationLoad), state
graphs (0x88, LoadStateGraph) and step sequences (0x65, LoadStepSequence), with the readers they
share: the animation curves (src/game/pose_source.cpp), ReadAnimationEvents
(src/game/placed_object.cpp) and ReadSequenceSteps (src/game/step_sequence.cpp).

Curves are read and dropped; what tools want (ids, lengths, disc records, captions) goes into
obj.fields.
"""

from . import common, props, world
from .registry import loader

TICKS_PER_SECOND = 60    # ANIMATION_SECONDS_PER_TICK = 1/60

# AnimationTrackStreamFlag
TRACK_STREAM_POSITION = 0x01
TRACK_STREAM_ROTATION = 0x02
TRACK_STREAM_SCALE = 0x04
TRACK_STREAM_CHAIN_TWIST = 0x08
TRACK_STREAM_MORPHS = 0x10
TRACK_STREAM_ROOT_MOTION = 0x20


# --- Curves (pose_source.cpp) ---------------------------------------------------------------

def read_hermite_scalar_curve(s):
    """ReadHermiteScalarCurve (scalar kind 0)."""
    for _ in range(s.u16()):
        s.s16()      # time
        s.f32()      # value
        s.s8()       # inTangentType
        s.s8()       # outTangentType
        s.f32()      # inSlope
        s.f32()      # outSlope


def read_bezier_scalar_curve(s):
    """ReadBezierScalarCurve (scalar kind 1)."""
    for _ in range(s.u16()):
        s.s16()      # time
        s.f32()      # value
        s.s8()       # inTangentType
        s.s8()       # outTangentType
        s.f32()      # inHandleTime
        s.f32()      # in offset
        s.f32()      # outHandleTime
        s.f32()      # out offset


def read_linear_scalar_curve(s):
    """ReadLinearScalarCurve (scalar kind 2)."""
    for _ in range(s.u16()):
        s.s16()      # time
        s.f32()      # value


def read_vector_keys(s):
    """ReadVectorKeys: a u16 count, then per key an s16 time and three vectors. Gives the count."""
    count = s.u16()
    for _ in range(count):
        s.s16()
        s.vec3()     # value
        s.vec3()     # inTangent
        s.vec3()     # outTangent
    return count


# CreateScalarCurve's kinds and their read slots (g_scalarCurveKind0..4Methods); kinds 3 and 4 (the
# blends) have no read method.
_SCALAR_READ = {0: read_hermite_scalar_curve, 1: read_bezier_scalar_curve,
                2: read_linear_scalar_curve, 3: None, 4: None}


def read_scalar_curve(s, kind):
    """CreateScalarCurve(kind) followed by the curve's read slot, as its callers do (`kind` is
    taken as CreateScalarCurve's u32). Another kind gives retail a null curve, which its callers then
    dereference."""
    kind &= 0xFFFFFFFF
    if kind not in _SCALAR_READ:
        raise NotImplementedError("CreateScalarCurve: kind %d gives a null curve (at 0x%X)" % (kind, s.pos))
    read = _SCALAR_READ[kind]
    if read is not None:
        read(s)


def read_axis_curves(s):
    """ReadAxisCurves: an axis mask byte, the base vector, then a scalar curve (u8 kind and its
    read) for each axis in the mask."""
    mask = s.u8()
    s.vec3()         # base
    for _ in range(3):
        present = mask & 1
        mask >>= 1
        if present:
            read_scalar_curve(s, s.u8())


# The read slots of the position, rotation and scale curves by kind (CreatePositionCurve,
# CreateRotationCurve, CreateScaleCurve and their method tables). ReadAxisPositionCurve and
# ReadAxisRotationCurve, ReadKeyedPositionCurve and ReadKeyedRotationCurve compute `closed` from
# what was read; they read nothing more. Kind 2 (a blend) has no read method.
_POSITION_READ = {0: read_axis_curves, 1: read_vector_keys, 2: None}
_ROTATION_READ = {0: read_axis_curves, 1: read_vector_keys, 2: None}
_SCALE_READ = {0: read_axis_curves, 1: read_vector_keys}


def _read_curve(s, table, kind, creator):
    if kind not in table:
        raise NotImplementedError("%s: kind %d gives a null curve (at 0x%X)" % (creator, kind, s.pos))
    read = table[kind]
    if read is not None:
        read(s)


def read_position_curve(s, kind):
    """CreatePositionCurve(kind) and its read slot."""
    _read_curve(s, _POSITION_READ, kind, "CreatePositionCurve")


def read_rotation_curve(s, kind):
    """CreateRotationCurve(kind) and its read slot."""
    _read_curve(s, _ROTATION_READ, kind, "CreateRotationCurve")


def read_scale_curve(s, kind):
    """CreateScaleCurve(kind) and its read slot."""
    _read_curve(s, _SCALE_READ, kind, "CreateScaleCurve")


# --- Events (ReadAnimationEvents) --------------------------------------------------------------

# AnimEventKind values whose payloads the switch reads.
_EV_PLAY_SOUND = 0
_EV_KEY_RECORD = (44, 51)                     # START_VOICE, QUEUE_MOVIE
_EV_TIME_AND_SPEED = (4, 7)
_EV_SCRIPTED = (19, 20)
_EV_COLLIDER_ANCHORS = 16
_EV_DRIVE = (21, 23)
_EV_FADE = (25, 26)
_EV_LEVEL_EXIT = 27
_EV_START_ANIMATION = 28
_EV_PAD_RECORD_PATTERN = 37
_EV_ONE_S16 = (6, 12, 13, 17, 18, 22, 24, 29, 30, 31, 32, 35, 36, 39, 41, 59)
_EV_SCRIPT_EVENT = 40
_EV_TWO_S16 = (38, 45, 47)                    # NOTIFY_OBJECT, SELECT_VALUE_ENTRY, DESTROY_STATE_WALKER
_EV_SEND_REQUEST = 48
_EV_SHOW_HIDE = (9, 10)
_EV_THREE_S16 = (46, 52)                      # CREATE_STATE_WALKER, RESIZE_CAPTIONS
_EV_POST_CAPTION = 54
_EV_FLOAT = (5, 33, 57, 58)
MAX_SOUND_CHOICES = 6


def read_animation_events(s, obj, ctx, timed=False):
    """ReadAnimationEvents: an s8 count, then per event an s8 kind, an s16 time in ticks when the
    list is timed, and the kind's payload. Gives the events kept, as dicts ({"kind", "time" (ticks,
    timed lists only), ...}); a sound event joined into an earlier one at the same time (up to six
    ids) is not kept, as retail drops it. Every event's payload is read whatever the merging.
    `obj` and `ctx` are unused, as the C's first argument is."""
    count = s.s8()
    events = []
    for _ in range(count):
        ev = {"kind": s.s8()}
        kind = ev["kind"]
        if timed:
            ev["time"] = s.s16()
        if kind in _EV_KEY_RECORD:
            ev["record"] = s.key_record()
        elif kind == _EV_PLAY_SOUND:
            sound_id = s.s16()
            ev["sounds"] = [sound_id]
            ev["target"] = s.s16()
            ev["nearRange"] = s.s32()
            ev["farRange"] = s.s32()
            ev["baseVolume"] = s.f32()
            ev["pitch"] = s.f32()
            ev["dopplerScale"] = s.f32()
            # The search back for an earlier sound at the same time: past other kinds at that time,
            # stopping at the first event of another time or at the list's start. An untimed list's
            # times are all 0 (zeroed memory), so every earlier sound qualifies there.
            this_time = ev.get("time", 0)
            joined = None
            for earlier in reversed(events):
                if earlier.get("time", 0) != this_time:
                    break
                if earlier["kind"] == _EV_PLAY_SOUND:
                    joined = earlier
                    break
            if joined is not None:
                if len(joined["sounds"]) < MAX_SOUND_CHOICES:
                    joined["sounds"].append(sound_id)
                continue
        elif kind in _EV_TIME_AND_SPEED:
            ev["time_arg"] = s.s16()
            ev["speed"] = s.f32()
        elif kind in _EV_SCRIPTED:
            ev["id"] = s.s16()
            ev["arg"] = s.u8()
        elif kind == _EV_COLLIDER_ANCHORS:
            ev["id"] = s.s16()
            ev["args"] = (s.s8(), s.s8())
        elif kind in _EV_DRIVE:
            ev["owner"] = s.s16()
            ev["range"] = (s.f32(), s.f32())
        elif kind in _EV_FADE:
            ev["id"] = s.s16()
            ev["arrivalPointId"] = s.s16()
            ev["text"] = s.bytes(0x20)
        elif kind == _EV_LEVEL_EXIT:
            ev["arg"] = s.u8()
            ev["id"] = s.s16()
        elif kind == _EV_START_ANIMATION:
            ev["animationId"] = s.s16()
            ev["targetId"] = s.s16()
            ev["startTime"] = s.f32()
            ev["speed"] = s.f32()
        elif kind == _EV_PAD_RECORD_PATTERN:
            ev["ids"] = (s.s16(), s.s16())
        elif kind in _EV_ONE_S16:
            ev["id"] = s.s16()
        elif kind == _EV_SCRIPT_EVENT:
            ev["id"] = s.u16()
        elif kind in _EV_TWO_S16:
            ev["ids"] = (s.s16(), s.s16())
        elif kind == _EV_SEND_REQUEST:
            ev["animationId"] = s.s16()
            ev["targetId"] = s.s16()
            ev["linkedId"] = s.s16()
            ev["speed"] = s.f32()
        elif kind in _EV_SHOW_HIDE:
            ev["id"] = s.s16()
            ev["fade"] = s.f32()
        elif kind in _EV_THREE_S16:
            ev["ids"] = (s.s16(), s.s16(), s.s16())
        elif kind == _EV_POST_CAPTION:
            ev["ids"] = (s.s16(), s.s16())
            if ctx.version == "eu":
                ev["captionTextId"] = s.s16()   # PAL: a text id where US reads a string
            else:
                ev["caption"] = s.string()
        elif kind in _EV_FLOAT:
            ev["value"] = s.f32()
        events.append(ev)
    return events


# --- Loaders ----------------------------------------------------------------------------------

@loader("LoadAnimation")
def load_animation(s, obj, ctx):
    """LoadAnimation (class 0x83)."""
    f = obj.fields
    f["subjectId"] = s.s16()
    f["length"] = s.s16()                   # ticks (length = ticks / 60 s)
    f["targets"] = [s.s16() for _ in range(s.u16())]
    track_count = s.s8()
    track_targets = []
    moved = None
    for _ in range(track_count):
        target = s.s16()
        track_targets.append(target)
        flags = s.s8()
        if flags & TRACK_STREAM_POSITION:
            read_position_curve(s, s.s8())
        if flags & TRACK_STREAM_ROTATION:
            read_rotation_curve(s, s.s8())
        if flags & TRACK_STREAM_SCALE:
            read_scale_curve(s, s.s8())
        if flags & TRACK_STREAM_CHAIN_TWIST:
            read_scalar_curve(s, s.s8())
        if flags & TRACK_STREAM_MORPHS:
            for _ in range(s.u8()):
                kind = s.s8()
                if kind != -1:
                    read_scalar_curve(s, kind)
        if flags & TRACK_STREAM_ROOT_MOTION:
            moved = target
    f["trackTargets"] = track_targets
    f["rootMotionTrack"] = moved
    f["startEvents"] = read_animation_events(s, obj, ctx, False)
    f["timedEvents"] = read_animation_events(s, obj, ctx, True)
    f["endEvents"] = read_animation_events(s, obj, ctx, False)
    props.read_property_records(s, obj, ctx)


@loader("SkipBlendAnimationLoad")
def skip_blend_animation_load(s, obj, ctx):
    """SkipBlendAnimationLoad (class 0x84): reads nothing."""


@loader("LoadStateGraph")
def load_state_graph(s, obj, ctx):
    """LoadStateGraph (class 0x88): the states, the edges, the property records, an s16 retail
    discards, then for each edge flagged as having one an animation created inline
    (CreateObject: s16 class, s16 id, s16 script entry) and loaded."""
    f = obj.fields
    f["states"] = [(s.s16(), s.s16()) for _ in range(s.u8())]   # (key, next target key)
    edges = []
    for _ in range(s.u8()):
        edges.append({"anim": s.s8(), "from": s.s16(), "to": s.s16(),
                      "flags": s.s32(), "weight": s.f32()})
    f["edges"] = edges
    props.read_property_records(s, obj, ctx)
    s.s16()
    for edge in edges:
        if edge["anim"] != 0:
            # Retail creates it under the graph's parent (self->parent); the tree keeps it under
            # the graph that reads it.
            edge["anim"] = world.create_inline(s, obj, ctx).id


# StepType values ReadSequenceSteps reads payloads for.
STEP_START_VOICE = 0
STEP_LEFT_SPEAKER = 1
STEP_RIGHT_SPEAKER = 2
STEP_LINE = 3
STEP_SCRIPT_EVENT = 4
STEP_MOVIE = 7


def read_sequence_steps(s, obj=None, ctx=None):
    """ReadSequenceSteps: an s8 count, then per step an s8 type and its fields. Gives the steps as
    dicts."""
    steps = []
    for _ in range(s.s8()):
        step = {"type": s.s8()}
        t = step["type"]
        if t in (STEP_START_VOICE, STEP_MOVIE):
            step["record"] = s.key_record()
        elif t in (STEP_LEFT_SPEAKER, STEP_RIGHT_SPEAKER):
            step["speaker"] = s.s16()
            step["partner"] = s.s16()
        elif t == STEP_LINE:
            step["args"] = (s.f32(), s.f32())
            step["waitsForKey"] = s.u8()
            step["waitKey"] = s.u8()
            step["speakerId"] = s.s16()
            step["animationId"] = s.s16()
            step["subjectId"] = s.s16()
            step["anchorId"] = s.s16()
            step["text"] = s.wide_string() if ctx.version == "eu" else s.string()
        elif t == STEP_SCRIPT_EVENT:
            step["arg"] = s.s16()
        steps.append(step)
    return steps


@loader("LoadStepSequence")
def load_step_sequence(s, obj, ctx):
    """LoadStepSequence (class 0x65): LoadPlacedObject, then ReadSequenceSteps."""
    common.load_placed_object(s, obj, ctx)
    obj.fields["steps"] = read_sequence_steps(s, obj, ctx)
