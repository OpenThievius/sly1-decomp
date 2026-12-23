# SPDX-License-Identifier: CC0-1.0
"""The property descriptors and the level's property records.

RegisterObjectProperties (src/game/object_host_functions.cpp) fills the 1,179 descriptors of
g_objectPropertyDescriptors at startup; this module expands the file's own macros in that function
and parses the statements they give, resolving the enum names they use (ARG_*, PROP_*, CLASS_*, ...) from the headers that file includes and from
the file itself. A level names a descriptor by its index in the table (ReadPropertyRecords),
and ApplyPropertyRecord (src/game/object_loading.cpp) reads the value as the descriptor's flags and
type say. The class registry g_propertyRegistry (src/game/property_registry.cpp) gives each
class's descriptors, from which ApplyObjectClassDefaults applies the PROP_CLASS_DEFAULT ones.
"""

import re
import struct

import paths

from . import stream as stream_mod

DESCRIPTOR_COUNT = 1179
CLASS_LIST_COUNT = 148

_ROOT = paths.ROOT
_HOST_FUNCTIONS = _ROOT / "src" / "game" / "object_host_functions.cpp"
_REGISTRY = _ROOT / "src" / "game" / "property_registry.cpp"


class Descriptor:
    """One PropertyDescriptor as RegisterObjectProperties fills it. Function and field operands
    are kept as names: a function as its name ("SetAimRange"), a field as "Struct.field" (from
    offsetof), a number as an int. Fields the function leaves alone are None (zero in retail)."""

    __slots__ = ("index", "type", "flags", "type_text", "flags_text", "value",
                 "getter", "method", "putter", "loader", "target")

    def __init__(self, index):
        self.index = index
        self.type = 0
        self.flags = 0
        self.type_text = "0"
        self.flags_text = "0"
        self.value = b"\0\0\0\0"    # the four bytes at +8 (intValue / floatValue)
        self.getter = None          # +0x0C: also loadCall, which a PROP_LOAD_CALL entry calls
        self.method = None
        self.putter = None          # +0x14: also argCount
        self.loader = None
        self.target = None

    @property
    def arg_count(self):
        """PropertyDescriptor::argCount (the putter word), read by PROP_LOAD_CALL."""
        return self.putter if isinstance(self.putter, int) else 0

    def __repr__(self):
        return "Descriptor(%d, %s, %s)" % (self.index, self.type_text, self.flags_text)


# --- Parsing the source -------------------------------------------------------------------------

_COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
_ENUM = re.compile(r"\benum\s+\w*\s*\{(.*?)\}", re.S)
_ENUM_ITEM = re.compile(r"^\s*(\w+)\s*(?:=\s*(.+?))?\s*$", re.S)
_INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
_SAFE_EXPR = re.compile(r"^[\s0-9a-fA-FxX+\-|&()<>~*]*$")


def _c_int_expr(text, names):
    """The value of a C integer constant expression made of numbers, names in `names` and the
    operators | & + - ~ << >> * and parentheses."""
    expr = re.sub(r"\b([A-Za-z_]\w*)\b", lambda m: _resolve(m.group(1), names, text), text)
    expr = re.sub(r"\b(0[xX][0-9a-fA-F]+|\d+)[uUlL]*\b", r"\1", expr)
    if not _SAFE_EXPR.match(expr):
        raise ValueError("cannot evaluate %r" % text)
    return eval(expr, {"__builtins__": {}})


def _resolve(name, names, text):
    if re.match(r"^0[xX][0-9a-fA-F]+$", name):
        return name
    if name not in names:
        raise ValueError("unknown name %s in %r" % (name, text))
    return "(%d)" % names[name]


def _s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


_CONTINUED = re.compile(r"\\\n")
_DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)(\(([^)]*)\))?(.*)$", re.M)
_NAME = re.compile(r"[A-Za-z_]\w*")


def _macros(text):
    """{name: (parameters or None, body)} of the macros `text` defines, comments removed from it."""
    return {m.group(1): (None if m.group(2) is None else [p.strip() for p in m.group(3).split(",") if p.strip()],
                         m.group(4).strip())
            for m in _DEFINE.finditer(_CONTINUED.sub(" ", text))}


def _call_arguments(text, pos):
    """The arguments of the macro call whose "(" is at `pos`, and the position after its ")"."""
    args, depth, start = [], 0, pos + 1
    for i in range(pos, len(text)):
        c = text[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return args + [text[start:i].strip()], i + 1
        elif c == "," and depth == 1:
            args.append(text[start:i].strip())
            start = i + 1
    raise ValueError("unbalanced macro call %r" % text[pos:pos + 80])


def _expand(text, macros, active=()):
    """`text` with the macros expanded as the preprocessor does it: arguments first, the result
    scanned again, a macro not expanded inside its own expansion. No # or ## operator."""
    out, pos = [], 0
    while True:
        m = _NAME.search(text, pos)
        if not m:
            return "".join(out) + text[pos:]
        name, end = m.group(), m.end()
        out.append(text[pos:m.start()])
        pos = end
        if name not in macros or name in active:
            out.append(name)
            continue
        params, body = macros[name]
        if params is not None:
            if not text[end:].lstrip().startswith("("):
                out.append(name)
                continue
            args, pos = _call_arguments(text, text.index("(", end))
            if len(args) != len(params):
                raise ValueError("%s takes %d arguments: %r" % (name, len(params), args))
            values = dict(zip(params, [_expand(a, macros, active) for a in args]))
            body = _NAME.sub(lambda w: values.get(w.group(), w.group()), body)
        out.append(_expand(body, macros, active + (name,)))


_ENUMS = None
_INTEGER = re.compile(r"^-?(0[xX][0-9a-fA-F]+|\d+)$")


def _with_includes(path, seen):
    """The text of `path` and of every header of include/ it includes, each once, included first."""
    if path in seen or not path.exists():
        return []
    seen.add(path)
    text = path.read_text()
    out = []
    for name in _INCLUDE.findall(text):
        out += _with_includes(_ROOT / "include" / name, seen)
    return out + [_COMMENT.sub("", text)]


def enums():
    """{name: value} of every enumerator, and every macro that is an integer, the descriptors' source can
    see. An enumerator whose value takes more than those (an offsetof) is left out, with those counted from it."""
    global _ENUMS
    if _ENUMS is None:
        names = {}
        for text in _with_includes(_HOST_FUNCTIONS, set()):
            for name, (params, value) in _macros(text).items():
                if params is None and _INTEGER.match(value):
                    names[name] = int(value, 0)
            for body in _ENUM.findall(text):
                last = -1
                for item in body.split(","):
                    m = _ENUM_ITEM.match(item)
                    if not m:
                        continue
                    try:
                        last = _c_int_expr(m.group(2), names) if m.group(2) else last + 1
                    except (ValueError, SyntaxError, TypeError):
                        last = None
                        continue
                    names[m.group(1)] = last
        _ENUMS = names
    return _ENUMS


_FIELDS = ("type", "flags", "getter", "method", "putter", "loader", "target", "intValue", "floatValue")
# The other names of a union's word.
_UNION_NAMES = {"argCount": "putter"}
_ASSIGN = re.compile(r"^((?:p->\w+\s*=\s*)+)(.+)$", re.S)
_FUNC_OPERAND = re.compile(r"^\((?:sptr|PropertyTargetFn)\)\s*(\w+)$")
_OFFSETOF = re.compile(r"^offsetof\(\s*(\w+)\s*,\s*([\w.\[\]]+)\s*\)$")


def _function_body(text, signature):
    start = text.index(signature)
    open_brace = text.index("{", start)
    depth = 0
    for i in range(open_brace, len(text)):
        c = text[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return text[open_brace + 1:i]
    raise ValueError("unbalanced %s" % signature)


def _operand(field, text, names):
    if field == "floatValue":
        return struct.pack("<f", float(text.rstrip("fF")))
    if field == "intValue":
        return struct.pack("<i", _s32(_c_int_expr(text, names)))
    if field in ("type", "flags"):
        return _s32(_c_int_expr(text, names))
    m = _FUNC_OPERAND.match(text)
    if m:
        return m.group(1)
    m = _OFFSETOF.match(text)
    if m:
        return "%s.%s" % (m.group(1), m.group(2))
    return _c_int_expr(text, names)


_DESCRIPTORS = None


def descriptors():
    """The 1,179 descriptors, by index, from RegisterObjectProperties."""
    global _DESCRIPTORS
    if _DESCRIPTORS is not None:
        return _DESCRIPTORS
    names = enums()
    text = _COMMENT.sub("", _HOST_FUNCTIONS.read_text())
    body = _expand(_function_body(text, "void RegisterObjectProperties()"), _macros(text))
    out = []
    cur = None
    for stmt in body.split(";"):
        stmt = " ".join(stmt.split())
        if not stmt or stmt == "PropertyDescriptor* p = g_objectPropertyDescriptors":
            continue
        if stmt == "p++":
            if cur is None:
                raise ValueError("RegisterObjectProperties: empty entry %d" % len(out))
            out.append(cur)
            cur = None
            continue
        m = _ASSIGN.match(stmt)
        if not m:
            raise ValueError("RegisterObjectProperties: statement %r" % stmt)
        if cur is None:
            cur = Descriptor(len(out))
        rhs = m.group(2).strip()
        for name in re.findall(r"p->(\w+)", m.group(1)):
            field = _UNION_NAMES.get(name, name)
            if field not in _FIELDS:
                raise ValueError("RegisterObjectProperties: field %s in %r" % (name, stmt))
            value = _operand(field, rhs, names)
            if field in ("intValue", "floatValue"):
                cur.value = value
            else:
                setattr(cur, field, value)
                if field in ("type", "flags"):
                    setattr(cur, field + "_text", rhs)
    if cur is not None:     # the last entry has no p++ after it
        out.append(cur)
    if len(out) != DESCRIPTOR_COUNT:
        raise ValueError("RegisterObjectProperties fills %d descriptors, not %d" % (len(out), DESCRIPTOR_COUNT))
    _DESCRIPTORS = out
    return out


_CLASS_LISTS = None
_PROP_ENTRY = re.compile(r"\{\s*(\w+)\s*,\s*&g_objectPropertyDescriptors\[(\w+)\]\s*\}")


def class_lists():
    """[[(property id, descriptor index), ...] by class id]: g_propertyRegistry.lists."""
    global _CLASS_LISTS
    if _CLASS_LISTS is not None:
        return _CLASS_LISTS
    names = enums()
    text = _COMMENT.sub("", _REGISTRY.read_text())
    macros = _macros(text)
    arrays = {}
    for m in re.finditer(r"PropertyEntry\s+(\w+)\[\]\s*=\s*\{(.*?)\};", text, re.S):
        body = _expand(m.group(2), macros)
        arrays[m.group(1)] = [(int(key, 0), names[index]) for key, index in _PROP_ENTRY.findall(body)]
    table = text[text.index("PropertyRegistry "):]
    lists = [arrays[name] for name in re.findall(r"PROPERTY_LIST\((\w+)\)", table)]
    if len(lists) != CLASS_LIST_COUNT:
        raise ValueError("g_propertyRegistry holds %d lists, not %d" % (len(lists), CLASS_LIST_COUNT))
    _CLASS_LISTS = lists
    return lists


# --- Reading ------------------------------------------------------------------------------------

_E = None


def _constants():
    global _E
    if _E is None:
        e = enums()
        _E = {k: e[k] for k in e if k.startswith(("ARG_", "PROP_"))}
    return _E


def _read_call_arg(s, kind, e):
    """One argument of a PROP_LOAD_CALL record (ApplyPropertyRecord's first switch): the value
    read for its s16 type, or None when that type reads nothing."""
    if kind == e["ARG_BOOL"]:
        return s.u8()
    if kind == e["ARG_INT"]:
        return s.s32()
    if kind == e["ARG_FLOAT"]:
        return s.f32()
    if kind in (e["ARG_ID"], e["ARG_CLASS_KIND"], e["ARG_SOUND_ID"], e["ARG_LEVEL"], 16, 17,
                e["ARG_PROPERTY_ID"]):
        return s.s16()
    if kind in (e["ARG_QUADRATIC"], e["ARG_VECTOR"]):
        return (s.f32(), s.f32(), s.f32())
    if kind == e["ARG_PAIR"]:
        return (s.f32(), s.f32())
    # The type is read as an s16 and widened to a u32.
    if ((kind & 0x7FFFFFFF) >> 12) == (e["ARG_ENUM"] >> 12):
        return s.s16()
    return None


def read_value(s, desc):
    """ApplyPropertyRecord's reads for one descriptor: the value as read (a number, a tuple of
    floats, the three angles of a matrix, or for PROP_LOAD_CALL a tuple of (type, value) per
    argument, value None for a type that reads nothing)."""
    e = _constants()
    flags = desc.flags
    t = desc.type
    if flags & e["PROP_LOAD_CALL"]:
        args = []
        for _ in range(desc.arg_count):
            kind = s.s16() & 0xFFFFFFFF
            args.append((_s32(kind), _read_call_arg(s, kind, e)))
        return tuple(args)
    # The field path (PROP_LOAD_FIELD) and the setter path read alike but for their defaults,
    # which both read an s16; ARG_COLOR reads a u32 word in both.
    if t == e["ARG_BOOL"]:
        return s.u8()
    if t == e["ARG_INT"]:
        return s.s32()
    if t == e["ARG_FLOAT"]:
        return s.f32()
    if t == e["ARG_PAIR"]:
        return (s.f32(), s.f32())
    if t in (e["ARG_VECTOR"], e["ARG_QUADRATIC"], e["ARG_TRIPLE"]):
        return (s.f32(), s.f32(), s.f32())
    if t in (e["ARG_VECTOR4"], e["ARG_RAMP_PROFILE"]):
        return (s.f32(), s.f32(), s.f32(), s.f32())
    if t == e["ARG_COLOR"]:
        return s.u32()
    if t == e["ARG_MATRIX"]:
        return (s.f32(), s.f32(), s.f32())   # angles, given to BuildRotationFromVector
    return s.s16()   # ids, class kinds, sounds, levels, 16, 17, functions, words, objects


def read_property_records(s, obj, ctx=None):
    """ReadPropertyRecords: s16 descriptor indices until a negative one, each followed by its
    value (ApplyPropertyRecord); appends (index, value) to obj.props."""
    table = descriptors()
    while True:
        index = s.s16()
        if index < 0:
            return
        if index >= DESCRIPTOR_COUNT:
            raise stream_mod.StreamError("property index %d past the table at 0x%X" % (index, s.pos - 2))
        obj.props.append((index, read_value(s, table[index])))


def prop_value(obj, index, default=None):
    """The last value obj's property records gave descriptor `index`, or `default`."""
    for i, value in reversed(obj.props):
        if i == index:
            return value
    return default


_DEFAULTS = {}


def class_defaults(cls):
    """ApplyObjectClassDefaults: {descriptor index: value} of the PROP_CLASS_DEFAULT entries of
    class `cls`'s list, each read by ApplyPropertyRecord from its descriptor's four value bytes."""
    out = _DEFAULTS.get(cls)
    if out is None:
        table = descriptors()
        flag = _constants()["PROP_CLASS_DEFAULT"]
        out = {}
        for _, index in class_lists()[cls]:
            desc = table[index]
            if desc.flags & flag:
                out[index] = read_value(stream_mod.Stream(desc.value), desc)
        _DEFAULTS[cls] = out
    return out


def _flag_names(flags):
    e = _constants()
    names = [k for k in e if k.startswith("PROP_") and flags & e[k]]
    return "|".join(names) or "0"


def describe(index):
    """What descriptor `index` is: {"index", "type", "flags", "load" (how a record applies it:
    "call", "field", "function" or "method"), "writes" (the field "Struct.field", the function
    name, or the method slot's offset), "target" (the function finding the object holding the
    field, or None), "args" (PROP_LOAD_CALL's count), "default" (bytes at +8)}."""
    d = descriptors()[index]
    e = _constants()
    if d.flags & e["PROP_LOAD_CALL"]:
        load, writes = "call", d.getter
    elif d.flags & e["PROP_LOAD_FIELD"]:
        load, writes = "field", d.offset
    elif d.flags & e["PROP_LOAD_FUNCTION"]:
        load, writes = "function", d.offset
    else:
        load, writes = "method", d.offset or 0
    return {
        "index": index,
        "type": d.type_text,
        "flags": _flag_names(d.flags),
        "load": load,
        "writes": writes,
        "target": d.target if d.flags & e["PROP_IN_TARGET"] else None,
        "args": d.arg_count if load == "call" else None,
        "default": d.value,
    }
