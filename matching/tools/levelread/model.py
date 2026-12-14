# SPDX-License-Identifier: CC0-1.0
"""The object tree the reader builds. Each Obj is one object ReadSlotObjects (or a loader that
creates objects inline) made: its class, id and value index, where its bytes lie in the unpacked
level, and what its loaders read, under the names of the fields retail stores them in where the
source names them."""


class Obj:
    __slots__ = ("cls", "id", "value_index", "parent", "start", "end", "fields", "props", "children")

    def __init__(self, cls, obj_id, value_index, parent=None, start=None):
        self.cls = cls                  # class id (0x01-0x91)
        self.id = obj_id                # the s16 id (the object's key)
        self.value_index = value_index  # s16 index into the value table, -1 for none
        self.parent = parent
        self.start = start              # stream offset of its class word
        self.end = None                 # stream offset after its last byte
        self.fields = {}                # what its loaders read, by field name
        self.props = []                 # (property index, value) from its property records
        self.children = []              # the objects created under it, in stream order

    def walk(self):
        """This object and every object under it, depth first in stream order."""
        yield self
        for c in self.children:
            yield from c.walk()

    @property
    def position(self):
        """The placement position LoadPlacedObject read, when it has one."""
        return self.fields.get("pos")

    def __repr__(self):
        return "Obj(class 0x%02X, id %d)" % (self.cls, self.id)
