# SPDX-License-Identifier: CC0-1.0
"""Compile C++ and compare one function with retail, byte for byte.

    python3 matching/tools/check.py FILE.cpp FUNC [FUNC ...] [--version us|eu] [--diff]

FUNC is the function's name in matching/layout/<version>/functions.tsv or
matching/config/us/symbol_addrs.txt (func_0011A338, or the name we gave it), or its readable name from
matching/config/names/ (the definition may be written either way: matching/tools/symbols.py). The file
is compiled with its flags (config/cflags.tsv), the function is found in the
object (its C++ mangled name starts with FUNC), and every relocation in it is
resolved to the address it has in the version: calls and data by name, a
literal in the object's .rodata by checking that retail's own constant at the
address retail uses holds the same bytes. Then the words are compared with
retail's, and the bytes after the function up to the next one must be
padding.

Prints EXACT, or DIFFER with both disassemblies side by side (--diff shows
them for EXACT too). With --version eu the function is checked at its PAL
counterpart (matching/layout/eu/map.tsv), with every address translated to PAL's: a
file of src/ is built as PAL's unit for it (matching/tools/version_units.py: VERSION_EU
defined, which selects what the file writes for PAL), and so is any other file
(a worker's copy, a near miss) as a candidate of the file that holds the
function. A whole file only PAL links (src/eu/only/) is checked in PAL too,
built as its own unit.

A function that uses a .rodata literal of its own (a float or a string written in C) is EXACT here
and marked `rodata`: the literal, for as many bytes as the instruction reaches (a string, up to its
NUL), is compared with retail's; the build links it in its file's .rodata, where retail's is
(matching/tools/c_layout.py). A constant can also be read through an extern (extern f32 D_00219718[]): the
object then has no .rodata, and the relocation reaches retail's address by name.
"""

import argparse
import bisect
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import asm_func  # noqa: E402
import build  # noqa: E402
import mcompile as cc  # noqa: E402
import elf  # noqa: E402
import layout_tables  # noqa: E402
import symbols  # noqa: E402
import version_src  # noqa: E402
import version_units  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
VERSION_NAME = re.compile(r"^(?:func|D|jtbl)_([a-z]+)_([0-9A-Fa-f]{8})(?:__|$)")  # func_eu_00138718
ADDR_NAME = re.compile(r"^(?:func|D|jtbl|L)_([0-9A-Fa-f]{6,8})(?:__|$)")
LOAD_ADDRESS = 0x100000  # where the executable starts, in every version
SYMBOL_LINE = re.compile(r"^\s*([^\s=]+)\s*=\s*(0x[0-9A-Fa-f]+)\s*;")

# A constant a file defines under its address name has a section of its own (-fdata-sections):
# it is placed at that address, unlike a literal pool.
RODATA_GLOBAL = re.compile(r"^\.rodata\.D_[0-9A-F]{8}$")


def load_functions(key):
    return layout_tables.read_functions(paths.table(key, "functions.tsv"))


def load_libcalls(key):
    """{name: address}: what the compiler refers to by a fixed name (the version's libcalls.tsv,
    matching/layout/us/ for US): the runtime routines it calls, and the vtables a class with
    `#pragma interface` uses."""
    return layout_tables.read_libcalls(paths.table(key, "libcalls.tsv"), load_functions(key))


def load_symbols(key):
    out = load_libcalls(key)
    path = paths.table(key, "symbol_addrs.txt")
    if path.exists():
        for line in path.read_text().splitlines():
            m = SYMBOL_LINE.match(line)
            if m:
                out[m.group(1)] = int(m.group(2), 16)
    return out


class Resolver:
    """Names and addresses of the US build, translated to another version's when asked."""

    hand = {}   # the data paired by hand (matching/config/<key>/data_map.tsv): each pair holds for its own address

    def __init__(self, key):
        self.key = key
        self.functions = load_functions("us")
        self.symbols = load_symbols("us")
        self.translation = translation(key) if key != "us" else None
        self.hand = data_pairs(key) if key != "us" else {}
        self.paired = None
        self.placed = {}
        self.extent = {}

    def us_address(self, sym):
        if sym in self.symbols:
            return self.symbols[sym]
        if sym in self.functions:
            return self.functions[sym][0]
        b = layout_tables.base_name(sym)
        if b in self.symbols:
            return self.symbols[b]
        if b in self.functions:
            return self.functions[b][0]
        g = layout_tables.generated_functions().get(sym)
        if g and g in self.functions:
            return self.functions[g][0]  # a class's method another file writes out (matching/layout/us/generated.tsv)
        m = ADDR_NAME.match(sym)
        if m:
            return int(m.group(1), 16)
        return None

    def address(self, sym):
        # A compiler's symbol matching/layout/us/generated.tsv gives a function only one version has (a
        # PAL constructor another file calls) is that function.
        m = VERSION_NAME.match(layout_tables.generated_functions().get(sym, sym))
        if m:
            # Code or data only one version has (matching/tools/version_units.py): its own address, there alone.
            return int(m.group(2), 16) if m.group(1) == self.key else None
        return self.translate(self.us_address(sym))

    def translate(self, a):
        """The version's address of a US address (None if it has none). A hand pair gives its own
        address alone: it never places the bytes around it, which the code's pairs place."""
        if a is None or self.translation is None:
            return a
        if a in self.translation:
            return self.translation[a]
        if a in self.hand:
            return self.hand[a]
        if a < LOAD_ADDRESS:
            return a    # an absolute address below the executable (D_00000FA0) is the same in every version
        return self.inside(a)

    def place(self, a, size):
        """The version's address of the start of the datum at US address `a`, `size` bytes long.

        The translation of `a`, unless the datum holds at least two paired addresses of its own
        (a code operand names them) and every one of them implies the same start: the datum's own
        addresses outrank the nearest one below it, because what lies between that one and the
        datum may have changed size in the version (a string, a table). A datum whose addresses
        disagree among themselves keep the translation's start (what changed size is not known).
        Remembered in `placed`, for the pointers other data holds into it."""
        guess = self.translate(a)
        if self.translation is not None and a >= LOAD_ADDRESS:
            if self.paired is None:
                self.paired = sorted(self.translation)
            lo, hi = bisect.bisect_left(self.paired, a), bisect.bisect_left(self.paired, a + size)
            implied = {self.translation[p] - (p - a) for p in self.paired[lo:hi]}
            if len(implied) == 1 and hi - lo >= 2 and a not in self.translation and a not in self.hand:
                guess = implied.pop()
        if guess is not None:
            self.placed[a] = guess
            self.extent[a] = size
        return guess

    def inside(self, a):
        """The address of a byte inside a paired datum: the datum's own, plus the same offset.

        Only when the offset stays short of the next paired address in both versions. A wrong
        guess cannot pass: a function is EXACT only when the version's own code holds the address.
        """
        if self.paired is None:
            self.paired = sorted(self.translation)
        i = bisect.bisect_right(self.paired, a) - 1
        if i < 0 or i + 1 >= len(self.paired):
            return None
        lo, hi = self.paired[i], self.paired[i + 1]
        if self.translation[lo] + (a - lo) < self.translation[hi]:
            return self.translation[lo] + (a - lo)
        return None


def data_pairs(key, path=None):
    """{US address: the version's} of the data matching/config/<key>/data_map.tsv pairs by hand: a global
    both versions have that no paired code names in both (the code that reads it differs, or the
    datum moved against its neighbors), each row with the evidence that the two are one datum.
    A pair holds for that address alone (Resolver.translate)."""
    path = paths.table(key, "data_map.tsv") if path is None else Path(path)
    if not path.exists():
        return {}
    out = {}
    for line in path.read_text().splitlines()[1:]:
        if line.strip():
            us, other = line.split("\t")[:2]
            out[int(ADDR_NAME.match(us).group(1), 16)] = int(other, 16)
    return out


def translation(key):
    """US address -> the version's, for every function and every datum paired code refers to."""
    cache = paths.BUILD / key / "translation-2.json"
    sources = [paths.table(key, "map.tsv"), paths.ASM / "us" / "text.s", paths.ASM / key / "text.s",
               paths.boot_path("us"), paths.boot_path(key)]
    if cache.exists() and all(cache.stat().st_mtime >= s.stat().st_mtime for s in sources if s.exists()):
        return {int(k): v for k, v in json.loads(cache.read_text()).items()}
    pairs = {}
    rows = [l.split("\t") for l in (paths.table(key, "map.tsv")).read_text().splitlines()[1:]]
    bodies_us, bodies_v = operand_symbols("us"), operand_symbols(key)
    for eu_name, eu_addr, size, us_name, us_addr, how in rows:
        if us_name == "-":
            continue
        pairs[int(us_addr, 16)] = int(eu_addr, 16)
        if how == "fingerprint":
            for a, b in zip(bodies_us.get(us_name, []), bodies_v.get(eu_name, [])):
                if a is not None and b is not None:
                    pairs.setdefault(a, b)
    # Functions paired by their order give their data too, when every instruction lines up: the same
    # count, and an address in the same places. The fingerprint pairs above come first.
    for eu_name, eu_addr, size, us_name, us_addr, how in rows:
        if us_name == "-" or how == "fingerprint":
            continue
        a_ops, b_ops = bodies_us.get(us_name, []), bodies_v.get(eu_name, [])
        if len(a_ops) == len(b_ops) and [a is None for a in a_ops] == [b is None for b in b_ops]:
            for a, b in zip(a_ops, b_ops):
                if a is not None:
                    pairs.setdefault(a, b)
    # Each section both executables have starts where its counterpart does: their section headers.
    for a, b in section_starts(retail_image("us"), retail_image(key)).items():
        pairs.setdefault(a, b)
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_text(json.dumps(pairs))
    return pairs


# The loaded sections of the executable that hold the game's own data (not the overlays' VU
# microcode, whose names repeat).
ANCHOR_SECTIONS = (".vutext", ".rodata", ".data", ".gcc_except_table", ".sbss", ".bss")


def section_starts(us, other):
    """{US address: the other version's} of the start of each section both executables have, from
    their section headers (versions.py: same names, same order). A datum at a section's start is
    exactly where the section starts, whatever the sections before it grew by."""
    out = {}
    for name in ANCHOR_SECTIONS:
        a, b = us.section(name), other.section(name)
        if a and b and a["addr"] and b["addr"]:
            out[a["addr"]] = b["addr"]
    return out


def operand_symbols(key):
    """{function: [address named in each instruction's operands, or None]} from matching/asm/<key>/text.s."""
    out, current = {}, None
    sym = re.compile(r"\b(?:func|D|jtbl)_([0-9A-F]{6,8})\b")
    for line in (paths.ASM / key / "text.s").read_text().splitlines():
        if line.startswith("nonmatching "):
            current = line.split()[1].rstrip(",")
            out[current] = []
        elif current and line.lstrip().startswith("/*"):
            m = sym.search(line.split("*/", 1)[1])
            out[current].append(int(m.group(1), 16) if m else None)
    return out


def source_for(path, name):
    """The file whose config/cflags.tsv row builds `path`: itself inside src/, or else (a worker's
    copy, a near miss) the src/ file that holds the function, so that Sony's library code is built
    with Sony's compiler wherever its C is kept, and a class's method is named as its file names it
    (matching/layout/us/generated.tsv). A function only one version has is held by the file that writes it
    for that version (version_units.own_inline, a method or constructor too), or a whole file only
    that version links, or, not written yet, by the file PAL has it among (version_src.own_files)."""
    path = Path(path).resolve()
    if (ROOT / "src") in path.parents:
        return path
    name = symbols.canonical(name)
    m = re.match(r"^func_([a-z]+)_[0-9A-F]{8}$", name)
    if m and m.group(1) != versions.primary():
        held = version_units.own_definitions(m.group(1)).get(name) \
            or version_src.only_definitions(m.group(1)).get(name)
        if held is None:
            files = version_src.own_files(m.group(1)).get(name, ())
            held = next(iter(files)) if len(files) == 1 else None
        return Path(held) if held is not None else path
    try:
        addr = target_of("us", name)[0]
    except KeyError:
        return path
    import todo
    try:
        return ROOT / todo.source_of(addr)
    except KeyError:
        return path


def retail_image(key):
    return elf.Elf(paths.boot_path(key).read_bytes())


def target_of(key, name):
    """(address, size) of FUNC in the version."""
    name = symbols.canonical(name)
    m = VERSION_NAME.match(name)
    if m:
        # A function only that version has (matching/tools/version_units.py): its address is in its name.
        if m.group(1) != key:
            raise KeyError("%s is only in the %s version" % (name, m.group(1)))
        addr = int(m.group(2), 16)
        size = next((s for a, s, _ in load_functions(key).values() if a == addr), None)
        if size is None:
            raise KeyError("matching/layout/%s/functions.tsv has no function at 0x%X" % (key, addr))
        return addr, size
    us = load_functions("us")
    syms = load_symbols("us")
    if name in us:
        addr, size, _ = us[name]
    elif name in syms:
        addr = syms[name]
        size = next((s for a, s, _ in us.values() if a == addr), None)
    else:
        raise KeyError("%s is not in matching/layout/us/functions.tsv or matching/config/us/symbol_addrs.txt" % name)
    if key == "us":
        return addr, size
    for line in (paths.table(key, "map.tsv")).read_text().splitlines()[1:]:
        eu_name, eu_addr, eu_size, us_name, us_addr, how = line.split("\t")
        if us_addr != "-" and int(us_addr, 16) == addr:
            return int(eu_addr, 16), int(eu_size)
    raise KeyError("%s has no counterpart in matching/layout/%s/map.tsv" % (name, key))


LOAD_WIDTH = {0x20: 1, 0x24: 1, 0x21: 2, 0x25: 2, 0x23: 4, 0x27: 4, 0x31: 4, 0x35: 8, 0x37: 8, 0x1E: 16}


def literal_width(insn, section, start):
    """How many bytes of a .rodata literal the instruction at its %lo reaches.

    A load or store says: 1, 2, 4, 8 or 16. An address (addiu) is a string, which is read up to
    and including its terminating NUL, or an array with no NUL in it (a static table of floats in
    a section of its own), which is read to the section's end.
    """
    op = insn >> 26
    if op == 0x09:
        end = section.find(b"\0", start)
        return (end + 1 - start) if end >= 0 else len(section) - start
    return LOAD_WIDTH.get(op, 4)


def function_at(obj, index, offset):
    """The function symbol whose code in section `index` holds `offset`, or None."""
    for s in obj.symbols:
        if s["shndx"] == index and s["type"] == elf.STT_FUNC and s["value"] <= offset < s["value"] + s["size"]:
            return s
    return None


def text_address(obj, index, offset, resolver):
    """The address `offset` in the code section `index` reaches: that of the function holding it
    (an included assembly function's own section, matching/tools/mcompile.py included_sections, is its
    function's), plus the distance into it; None where the resolver does not know the function."""
    name = obj.sections[index]["name"]
    if name.startswith(".text."):
        base = resolver.address(name[len(".text."):])
        return None if base is None else base + offset
    func = function_at(obj, index, offset)
    base = resolver.address(func["name"]) if func else None
    return None if base is None else base + offset - func["value"]


def jump_table(obj, index, start, resolver):
    """A jump table in .rodata at `start`, as retail would hold it: the address of each case label.

    The words are R_MIPS_32 relocations against the code section (content = offset). Returns the
    run of consecutive words from `start` that point into one function, or None if there is no relocation at `start`.
    """
    words = {}
    for off, rtype, rsym in obj.relocations(obj.sections[index]["name"]):
        if rtype == elf.R_MIPS_32 and rsym["type"] == elf.STT_SECTION:
            words[off] = rsym
    if start not in words:
        return None
    section, out, at = obj.contents(obj.sections[index]), b"", start
    word = lambda a: int.from_bytes(section[a:a + 4], "little")
    first = words[start]["shndx"]
    owner = function_at(obj, first, word(start))
    # A table belongs to one function.
    while at in words and words[at]["shndx"] == first and function_at(obj, first, word(at)) is owner:
        addr = text_address(obj, first, word(at), resolver)
        if addr is None:
            return None
        out += addr.to_bytes(4, "little")
        at += 4
    return out


def s16(x):
    return x - 0x10000 if x & 0x8000 else x


def check_function(obj, name, key, resolver, image):
    """A result dict: status EXACT / DIFFER / ERROR, the words, notes."""
    name = symbols.canonical(name)      # the readable name of a function works as its address name
    code_sections = {sec["index"] for sec in obj.sections if sec["name"].startswith(".text")}
    funcs = [s for s in obj.symbols if s["type"] == elf.STT_FUNC and s["shndx"] in code_sections]
    found = [s for s in funcs if s["name"] == name or layout_tables.base_name(s["name"]) == name]
    if not found:
        return {"status": "ERROR", "note": "no function named %s in the object (it has: %s)"
                % (name, ", ".join(s["name"] for s in funcs) or "none")}
    sym = found[0]
    text = obj.sections[sym["shndx"]]
    addr, size = target_of(key, name)
    base = sym["value"]
    section_code = obj.contents(text)
    code = bytearray(section_code[base:base + sym["size"]])
    n = len(code)
    retail = image.read_vaddr(addr, max(size or 0, n))
    words = lambda b, i: int.from_bytes(b[i:i + 4], "little")
    inside = lambda o: base <= o < base + n
    word_at = lambda o: words(code, o - base) if inside(o) else words(section_code, o)
    notes, uses_rodata = [], False
    # The whole table of the function's section: the file's functions share one .text, and the
    # assembler may pair a %hi of this function with a %lo of another, of the same address.
    relocs = obj.relocations(text["name"])

    def target(rsym, addend_bits):
        """The address a relocated field reaches, or None: by name, or for a section symbol by the
        function holding the offset, or the global whose section it is (-fdata-sections,
        matching/tools/mcompile.py included_sections)."""
        if rsym["type"] == elf.STT_SECTION and rsym["shndx"] < len(obj.sections):
            secname = obj.sections[rsym["shndx"]]["name"]
            if secname.startswith(".text"):
                return text_address(obj, rsym["shndx"], addend_bits, resolver)
            if secname.startswith((".data.", ".rodata.")):
                base = resolver.address(secname.split(".", 2)[2])
                return None if base is None else base + addend_bits
            if secname == ".bss":
                # A file's static variables, each named D_XXXXXXXX at its offset (matching/tools/c_layout.py).
                named = [s for s in obj.symbols if s["shndx"] == rsym["shndx"] and s["name"]]
                base = resolver.address(named[0]["name"]) if named else None
                return None if base is None else base - named[0]["value"] + addend_bits
            return None
        t = resolver.address(rsym["name"])
        return None if t is None else t + addend_bits

    def next_hi(n_reloc, key_sym):
        """(offset, addend bits) of the function's next HI16 of a symbol in the table, or (None, 0)."""
        for o, t, s in relocs[n_reloc + 1:]:
            if t == elf.R_MIPS_HI16 and (s["name"], s["shndx"]) == key_sym and inside(o):
                return o, (word_at(o) & 0xFFFF) << 16
        return None, 0

    # Every relocation is resolved first, so that a difference shows real addresses. In the table's
    # order, as the GNU linker reads it (the assembler puts each %hi just before its %lo, so not the
    # offsets'), a HI16 waits for the next LO16 of its symbol, and every HI16 pending takes that
    # LO16's address.
    pending, last_hi, failure = {}, {}, None
    for n_reloc, (offset, rtype, rsym) in enumerate(relocs):
        i = offset - base
        insn = word_at(offset)
        key_sym = (rsym["name"], rsym["shndx"])
        if rtype == elf.R_MIPS_HI16:
            pending.setdefault(key_sym, []).append(offset)
            continue
        if rtype != elf.R_MIPS_LO16 and not inside(offset):
            continue
        in_rodata = rsym["shndx"] not in (elf.SHN_UNDEF,) and rsym["shndx"] < len(obj.sections) \
            and obj.sections[rsym["shndx"]]["name"].startswith(".rodata") \
            and not RODATA_GLOBAL.match(obj.sections[rsym["shndx"]]["name"])
        if rtype == elf.R_MIPS_26:
            t = target(rsym, (insn & 0x3FFFFFF) << 2)
            if t is None:
                failure = failure or "a call to %s, which has no address in this version" % rsym["name"]
                continue
            code[i:i + 4] = ((insn & 0xFC000000) | ((t >> 2) & 0x3FFFFFF)).to_bytes(4, "little")
        elif rtype == elf.R_MIPS_LO16:
            his = [h for h in pending.pop(key_sym, []) if inside(h)]
            if not inside(offset):
                if not his:
                    continue
                # This function's %hi, paired with another's %lo of the same address. A literal's
                # is checked at this function's own %lo, which takes this pairing's high half.
                last_hi[key_sym] = (his[0], (word_at(his[0]) & 0xFFFF) << 16)
                for h in his:
                    hi_insn = word_at(h)
                    if in_rodata:
                        high = words(retail, h - base) & 0xFFFF
                    else:
                        full = target(rsym, ((hi_insn & 0xFFFF) << 16) + s16(insn & 0xFFFF))
                        if full is None:
                            failure = failure or "a reference to %s, which has no address in this version" % rsym["name"]
                            break
                        high = ((full + 0x8000) >> 16) & 0xFFFF
                    code[h - base:h - base + 4] = ((hi_insn & 0xFFFF0000) | high).to_bytes(4, "little")
                continue
            if his:
                last_hi[key_sym] = (his[0], (word_at(his[0]) & 0xFFFF) << 16)
            # A LO16 with no HI16 pending adds the last pairing's high half, or before any the next
            # HI16's: usw's two stores reach offset and offset + 3, and the assembler moves the %hi
            # just before the one at its own offset.
            hi_at, hi_addend = last_hi.get(key_sym) or next_hi(n_reloc, key_sym)
            addend = hi_addend + s16(insn & 0xFFFF)
            if in_rodata:
                # Retail's own constant: read the address retail's hi/lo pair forms and compare the bytes.
                r_hi = (words(retail, hi_at - base) & 0xFFFF) << 16 if hi_at is not None else 0
                full = r_hi + s16(words(retail, i) & 0xFFFF)
                section = obj.contents(obj.sections[rsym["shndx"]])
                start = addend + rsym["value"]
                width = literal_width(insn, section, start)
                lit = section[start:start + width]
                table = jump_table(obj, rsym["shndx"], start, resolver)
                if table is not None:
                    lit, width = table, len(table)
                try:
                    theirs = image.read_vaddr(full, len(lit))
                except ValueError:
                    theirs = None
                if theirs != lit or len(lit) != width:
                    failure = failure or "the .rodata literal at +0x%X is not retail's constant at 0x%X" % (addend, full)
                uses_rodata = True
            else:
                full = target(rsym, addend)
                if full is None:
                    failure = failure or "a reference to %s, which has no address in this version" % rsym["name"]
                    continue
            for h in his:
                hi_insn = word_at(h)
                code[h - base:h - base + 4] = ((hi_insn & 0xFFFF0000) | (((full + 0x8000) >> 16) & 0xFFFF)).to_bytes(4, "little")
            code[i:i + 4] = ((insn & 0xFFFF0000) | (full & 0xFFFF)).to_bytes(4, "little")
        elif rtype == elf.R_MIPS_32:
            failure = failure or "a 32-bit relocation in code (a jump table?): not supported yet"
        else:
            failure = failure or "relocation type %d is not supported yet" % rtype
    # A HI16 of this function with no LO16 after it in the table has no address to take.
    pending = {k: v for k, v in pending.items() if any(inside(h) for h in v)}
    if pending:
        failure = failure or "a %%hi without its %%lo (%s)" % ", ".join(k[0] for k in pending)
    shown = {"ours": bytes(code), "retail": retail, "address": addr}
    if failure and failure.startswith(("a call", "a reference", "a 32-bit", "relocation", "a %hi")):
        return dict(shown, status="ERROR", note=failure)
    if failure:
        return dict(shown, status="DIFFER", note=failure)
    if size is not None and n > size:
        return dict(shown, status="DIFFER", note="the C is %d bytes, retail's function %d" % (n, size))
    retail = retail[:size] if size else retail[:n]
    if uses_rodata:
        notes.append("rodata")
    status = "EXACT" if bytes(code) == retail[:n] and not any(retail[n:]) else "DIFFER"
    if status == "DIFFER" and bytes(code) == retail[:n]:
        notes.append("retail has %d more bytes of code after it" % (len(retail) - n))
    return {"status": status, "note": ", ".join(notes), "ours": bytes(code), "retail": retail, "address": addr}


def disassemble(data, addr):
    with tempfile.NamedTemporaryFile(suffix=".bin") as f:
        f.write(data)
        f.flush()
        out = subprocess.run([build.tool("objdump"), "-D", "-z", "-b", "binary", "-m", "mips:5900", "-EL",
                              "--adjust-vma=0x%X" % addr, f.name], capture_output=True, text=True).stdout
    lines = []
    for line in out.splitlines():
        m = re.match(r"^\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+(.*)$", line)
        if m:
            lines.append((m.group(2), m.group(3).replace("\t", " ")))
    return lines


def show(result):
    ours, retail = disassemble(result["ours"], result["address"]), disassemble(result["retail"], result["address"])
    width = 44
    print("    %-*s   %s" % (width, "ours", "retail"))
    for i in range(max(len(ours), len(retail))):
        a = ours[i] if i < len(ours) else ("", "")
        b = retail[i] if i < len(retail) else ("", "")
        mark = " " if a[0] == b[0] else "*"
        print("  %s %-*s   %s" % (mark, width, (a[0] + " " + a[1]).strip()[:width], (b[0] + " " + b[1]).strip()))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("src")
    parser.add_argument("funcs", nargs="+")
    parser.add_argument("--version", default="us", choices=["us", "eu"])
    parser.add_argument("--flags", help="override the file's flags (to explore only: matches count with its own)")
    parser.add_argument("--diff", action="store_true", help="show the disassembly for EXACT too")
    args = parser.parse_args(argv)
    args.funcs = [symbols.canonical(f) for f in args.funcs]     # either name (matching/tools/symbols.py)

    # A file that still includes the function's assembly holds retail's bytes under its name:
    # the C would be scored against itself and read EXACT whatever it is.
    text = Path(args.src).read_text(errors="replace")
    for name in args.funcs:
        if re.search(r"^\s*INCLUDE_ASM\(\s*%s\s*\)" % re.escape(name), text, re.M):
            print("ERROR: %s still includes %s's assembly (INCLUDE_ASM): replace that line with the C "
                  "before checking it" % (Path(args.src).name, name))
            return 2
    shared = Path(args.src).resolve() in {p.resolve() for p in versions.sources()}
    only = version_units.only_of(args.src)
    if only and args.version == "us":
        args.version = only         # a whole file only one version links is checked in that version
    with tempfile.TemporaryDirectory(prefix="sly1-check-") as tmp:
        out = Path(tmp) / "unit.o"
        try:
            if shared and args.version != versions.primary():
                # A shared file, in the version's unit.
                path, _ = version_src.unit(args.src, args.version)
                asm_func.compile_file(path, out, args.flags.split() if args.flags else None,
                                      source=Path(args.src).resolve())
            elif only:
                # Built as its own unit, with its own flags.
                asm_func.compile_file(version_src.only_unit(args.src, only), out,
                                args.flags.split() if args.flags else None, source=Path(args.src).resolve())
            else:
                # A worker's copy or a near miss; in another version, built as that version's unit
                # of the file that holds the function (VERSION_EU defined), as the build builds it.
                source = source_for(args.src, args.funcs[0])
                path = args.src
                if args.version != versions.primary():
                    path = Path(tmp) / ("candidate" + Path(args.src).suffix)
                    path.write_text(version_units.candidate_text(text, source, args.version))
                asm_func.compile_file(path, out, args.flags.split() if args.flags else None, source=source)
        except cc.CompileError as e:
            print("ERROR: does not compile:\n%s" % e)
            return 2
        obj = elf.Elf(out.read_bytes())
    image = retail_image(args.version)
    resolver = Resolver(args.version)
    worst = 0
    for name in args.funcs:
        try:
            r = check_function(obj, name, args.version, resolver, image)
        except KeyError as e:
            r = {"status": "ERROR", "note": str(e).strip("'\"")}
        print("%s: %s %s%s" % (r["status"], name, args.version, (" (%s)" % r["note"]) if r.get("note") else ""))
        if "ours" in r and (r["status"] != "EXACT" or args.diff):
            show(r)
        worst = max(worst, {"EXACT": 0, "DIFFER": 1, "ERROR": 2}[r["status"]])
    return worst


if __name__ == "__main__":
    sys.exit(main())
