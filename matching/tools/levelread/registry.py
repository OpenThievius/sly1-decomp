# SPDX-License-Identifier: CC0-1.0
"""Which loader reads each class, and the Python loaders.

A class's loader is its descriptor's slot 10 (BaseObjectDescriptor::load), as
matching/config/us/classes.tsv records it, named through matching/include/names.h. A Python loader
registers under that retail name with @loader("LoadPlacedObject") and is called as fn(s, obj, ctx):
s the Stream, obj the Obj being read, ctx the Context. A class whose loader has no Python
counterpart stops the read with MissingLoader, naming it.
"""

import re

import paths

LOAD_SLOT = 10
LOADERS = {}


class MissingLoader(Exception):
    pass


def loader(name):
    """Registers the decorated function as the Python counterpart of the retail loader `name`."""
    def register(fn):
        if name in LOADERS:
            raise ValueError("two Python loaders for %s" % name)
        LOADERS[name] = fn
        return fn
    return register


def _names():
    out = {}
    for line in (paths.MATCHING / "include" / "names.h").read_text().splitlines():
        m = re.match(r"#define (\w+)\s+(func_[0-9A-F]+)\b", line)
        if m:
            out[m.group(2)] = m.group(1)
    return out


def class_loaders():
    """{class id: (retail loader name, parent class id)} from the class map."""
    names = _names()
    out = {}
    lines = (paths.CONFIG / "us" / "classes.tsv").read_text().splitlines()
    for line in lines[1:]:
        row = line.split("\t")
        if row[2] != "class":
            continue
        methods = row[12].split()
        fn = methods[LOAD_SLOT].lstrip("+") if len(methods) > LOAD_SLOT else "0"
        parent = int(row[4], 16) if row[4].startswith("0x") else None
        out[int(row[3], 16)] = (names.get(fn, fn), parent)
    return out


_CLASS_LOADERS = None


def load_object(s, obj, ctx):
    """Calls the class's load method (obj->desc->load(obj, stream))."""
    global _CLASS_LOADERS
    if _CLASS_LOADERS is None:
        _CLASS_LOADERS = class_loaders()
    name = _CLASS_LOADERS[obj.cls][0]
    fn = LOADERS.get(name)
    if fn is None:
        raise MissingLoader("class 0x%02X: no Python loader for %s (at 0x%X)" % (obj.cls, name, s.pos))
    fn(s, obj, ctx)


def loader_of(cls):
    global _CLASS_LOADERS
    if _CLASS_LOADERS is None:
        _CLASS_LOADERS = class_loaders()
    return _CLASS_LOADERS[cls][0]
