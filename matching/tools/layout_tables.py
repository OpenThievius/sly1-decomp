# SPDX-License-Identifier: CC0-1.0
"""Retail's link layout, as the tables of layout/<version>/ give it (docs/BUILDING.md).

The build places each part of the game where retail has it, by order and alignment alone; these
tables are what it knows of retail to do so, and never retail's bytes:

- functions.tsv: every function, with its address, size and kind;
- files.tsv: the real source files and where each one's sections start;
- layout.tsv: the regions of the executable (game code, libraries, data sections);
- libcalls.tsv: what the compiler names by a fixed name (runtime routines, vtables);
- generated.tsv, statics.tsv: retail's names for what the compiler makes (static initializers,
  function-local statics);
- original_asm.tsv: the functions that are original assembly or the linker's leftovers;
- script.ld, symbols.tsv, labels.tsv: the linker script's skeleton, the names given to
  addresses outside every label, and the data labels with their alignment and zero sizes;
- checksums.tsv, program.tsv: the game's checks of its own code, and where the program entry
  clears and puts the main thread's stack.

A version other than the primary has two more (matching/layout/eu/): map.tsv, which pairs each of its
functions with the primary's, and names.tsv, the version's address of every name the shared C uses
that has one there (the build renames its objects with it).

The tables read are the primary version's until select() names another: a build builds one
version. The parsers take a path, so that the matching build reads any version's tables the same
way.
"""

import re

import versions

KEY = versions.primary()
LAYOUT = versions.LAYOUT
SCRIPT = LAYOUT / "script.ld"


def layout_dir(key):
    """A version's tables: layout/<key>/."""
    return versions.MATCHING / "layout" / key


def select(key):
    """Read `key`'s tables from now on."""
    global KEY, LAYOUT, SCRIPT, _GENERATED
    KEY = key
    LAYOUT = layout_dir(key)
    SCRIPT = LAYOUT / "script.ld"
    _GENERATED = None
ADDR_NAME = re.compile(r"^(?:func|D|jtbl|L)_([0-9A-Fa-f]{6,8})(?:__|$)")


def read_functions(path):
    """{name: (address, size, kind)} of a functions.tsv."""
    rows = {}
    for line in path.read_text().splitlines()[1:]:
        name, addr, size, kind, _ = line.split("\t")
        rows[name] = (int(addr, 16), int(size), kind)
    return rows


def functions():
    return read_functions(LAYOUT / "functions.tsv")


def read_libcalls(path, functions):
    """{name: address}: what the compiler refers to by a fixed name (a libcalls.tsv): the runtime
    routines it calls, and the vtables a class with `#pragma interface` uses. The second column is
    a function of the table, or a data address (D_XXXXXXXX)."""
    if not path.exists():
        return {}
    out = {}
    for name, target, *_ in rows(path):
        out[name] = functions[target][0] if target in functions else int(target[2:], 16)
    return out


def libcalls():
    return read_libcalls(LAYOUT / "libcalls.tsv", functions())


def read_regions(path):
    """A layout.tsv: [(kind, name, start, end, category, source folder)]."""
    rows = []
    for line in path.read_text().splitlines():
        if not line or line.startswith(("#", "kind\t")):
            continue
        kind, name, start, end, category, source = line.split("\t")
        rows.append((kind, name, int(start, 16), int(end, 16), category, source))
    return rows


def regions():
    return read_regions(LAYOUT / "layout.tsv")


def region(name):
    """(start, end) of the region of layout.tsv with this name (vutext, gcc_except_table)."""
    row = next(r for r in regions() if r[1] == name)
    return row[2], row[3]


def read_whole_files(path):
    """{source path: {"text", "end", "rodata", "data", "bss", "except": address or None}} of a
    files.tsv: real source files, compiled and linked whole as the original's were
    (matching/tools/c_layout.py). "except" is where the file's .gcc_except_table goes (a C++ file with a
    handler or an exception specification)."""
    if not path.exists():
        return {}
    out = {}
    for line in path.read_text().splitlines()[1:]:
        if not line.strip():
            continue
        f, *cols = line.split("\t")
        cols += [""] * (6 - len(cols))
        out[f] = dict(zip(("text", "end", "rodata", "data", "bss", "except"),
                          (None if c in ("-", "") else int(c, 16) for c in cols)))
    return out


def whole_files():
    return read_whole_files(LAYOUT / "files.tsv")


def read_generated(path):
    """[(file, compiler's symbol, function)] of a generated.tsv."""
    if not path.exists():
        return []
    return [tuple(r) for r in rows(path)]


def generated_rows():
    return read_generated(LAYOUT / "generated.tsv")


_GENERATED = None


def generated_functions():
    """{compiler's symbol: function} of generated.tsv, without the wildcard rows."""
    global _GENERATED
    if _GENERATED is None:
        _GENERATED = {sym: func for _, sym, func in generated_rows() if not sym.endswith("*")}
    return _GENERATED


def read_original_asm(path):
    """{name: kind} of an original_asm.tsv (handwritten, inline or remnant)."""
    if not path.exists():
        return {}
    rows = {}
    for line in path.read_text().splitlines()[1:]:
        name, _addr, _size, kind, _why = line.split("\t")
        rows[name] = kind
    return rows


def original_asm():
    return read_original_asm(LAYOUT / "original_asm.tsv")


def read_map(path):
    """[(name, address, size, primary's name or None, primary's address or None, how)] of a
    version's map.tsv: each of its functions with its counterpart in the primary version, None for
    one only the version has."""
    rows = []
    for line in path.read_text().splitlines()[1:]:
        if line:
            name, addr, size, us_name, us_addr, how = line.split("\t")
            rows.append((name, int(addr, 16), int(size), None if us_name == "-" else us_name,
                         None if us_addr == "-" else int(us_addr, 16), how))
    return rows


def base_name(sym):
    """func_0011A338__FP5Stacki -> func_0011A338; Push__5Stacki -> Push (a free function's base)."""
    return sym.split("__", 1)[0] if "__" in sym[1:] else sym


class Addresses:
    """Retail's address of a symbol of the C: a runtime routine or vtable (libcalls.tsv), a
    function by its name or its base name (functions.tsv), a function the compiler makes under
    another name (generated.tsv), or the address an address name spells."""

    def __init__(self, key=None):
        self.functions = functions()
        self.libcalls = read_libcalls(LAYOUT / "libcalls.tsv", self.functions)
        # A readable name's US address name, at the version's address (names.tsv).
        self.translate = names() if (key or KEY) != versions.primary() else None

    def of(self, sym):
        for name in (sym, base_name(sym)):
            if name in self.libcalls:
                return self.libcalls[name]
            if name in self.functions:
                return self.functions[name][0]
        g = generated_functions().get(sym)
        if g and g in self.functions:
            return self.functions[g][0]
        m = ADDR_NAME.match(sym)
        if m:
            return int(m.group(1), 16)
        import symbols
        address_name = symbols.canonical(base_name(sym))
        if address_name == base_name(sym):
            return None
        own = re.match(r"^(?:func|D)_[a-z]+_([0-9A-F]{8})$", address_name)
        if own:
            return int(own.group(1), 16)    # a name only the version has, by its own address
        if self.translate is not None:
            return self.translate.get(address_name)
        m = ADDR_NAME.match(address_name)
        return int(m.group(1), 16) if m else None


def symbols_text(kind):
    """The names of symbols.tsv of `kind` ("data" or "func") in splat's own form, `NAME = 0xVALUE;`."""
    out = []
    for line in (LAYOUT / "symbols.tsv").read_text().splitlines()[1:]:
        name, value, k = line.split("\t")
        if k == kind:
            out.append("%s = 0x%X;" % (name, int(value, 16)))
    return "\n".join(out) + ("\n" if out else "")


def labels(kind):
    """[(name, address, align, size or None)] of one data section's labels (labels.tsv)."""
    out = []
    for line in (LAYOUT / "labels.tsv").read_text().splitlines()[1:]:
        k, name, addr, align, size = line.split("\t")
        if k == kind:
            out.append((name, int(addr, 16), int(align), None if size == "-" else int(size, 16)))
    return out


def rows(path):
    """The rows of a table with a header line, its comments left out."""
    lines = [l for l in path.read_text().splitlines() if l and not l.startswith("#")]
    return [l.split("\t") for l in lines[1:]]


def checksums(key=None):
    """[(first address, the name whose address is the range's length, the address of the word that
    brings the range's CRC to zero)] of checksums.tsv, the selected version's or `key`'s."""
    path = (layout_dir(key) if key else LAYOUT) / "checksums.tsv"
    return [(int(start, 16), length, int(word, 16)) for start, length, word in rows(path)]


def program():
    """{name: value} of program.tsv: bss_start, stack, stack_size."""
    return {name: int(value, 16) for name, value in rows(LAYOUT / "program.tsv")}


def names():
    """{US address name: the version's address} of a version's names.tsv (the primary has none)."""
    path = LAYOUT / "names.tsv"
    return {name: int(addr, 16) for name, addr in rows(path)} if path.exists() else {}
