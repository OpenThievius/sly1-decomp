# SPDX-License-Identifier: CC0-1.0
"""Check that every address the game's build uses is the one retail uses at the same place.

    python3 matching/tools/address_check.py [--version eu] [--own] [--limit N]

The game's build (`make` or `make VERSION=eu`) links the C and src/asm/ in retail's file order,
not at retail's addresses: its code and data move. Each place of the build that holds an address
(a relocation: `jal`/`j` targets, `%hi`/`%lo` pairs, `$gp`-relative offsets, pointers in data and
jump tables) must hold, once mapped back to retail, the address retail holds at the same place.
This builds the game with matching/tools/exact_compile.py (the compile the matching build gives
each unit, so its code is retail's) into matching/build/game/<version>/, links its objects once
more with the relocations kept (relocs.elf, from link/sly1.ld), maps each address of the
build to retail's through the symbols of the objects (readable names through
matching/config/names/, PAL's through matching/layout/eu/names.tsv), each file's data sections
(files.tsv), and the program's `_stack` and `_end`, plus the offset from the nearest one, and
compares with retail's word at the mapped place. The names the scripts define otherwise
(aliases, names relative to others) place nothing: they say where retail has something, not
where the build put it. Every other word of a function or of the data is compared as it is, and
one that holds the address of one of retail's functions as a plain number, or code that builds
one without a relocation, is reported: it stays retail's address where the build moved the
function.

A function of our own (src/asm/) has no retail place to compare with: one with no retail name,
and an original-assembly one written again whose code is not retail's word for word. `--own`
lists the addresses they use. The data src/asm/ defines in place of original assembly
(original_data.tsv, the patches for the kernel) is our own too. Every other function must be
retail's code (AGENTS.md, "Rules"): one that is not, whatever its size, is a problem unless
matching/config/other_code.tsv gives the reason. The check passes when it reports nothing
(`0 problems`).

Needs the version's disc (matching/baserom/) and the compiler.
"""

import argparse
import bisect
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import build  # noqa: E402
import elf  # noqa: E402
import layout_tables  # noqa: E402
import progress  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
R_MIPS_32, R_MIPS_26, R_MIPS_HI16, R_MIPS_LO16, R_MIPS_GPREL16 = 2, 4, 5, 6, 7
RETAIL_NAME = re.compile(r"^(?:func|D|__layout)_([0-9A-F]{8})(?:__.*)?$")
# The game's image: addresses below it (the kernel, the scratchpad's mirror) or above it
# (hardware registers, the scratchpad) are the same in every build.
IMAGE = (0x100000, 0x2000000)
OPCODE_LOADSTORE = set(range(0x20, 0x40)) | {0x1A, 0x1B, 0x1E, 0x1F}
# Retail's words that hold a function's address by chance, by version and retail address.
NUMBERS = {
    "us": {
        0x261D0C: "g_stepWaitButtonMasks: the halfword masks 0x80 and 0x20",
        0x277E74: "g_tlbDefaultEntries: an EntryHi, the virtual address 0x200000",
    },
}
SCRIPT_NAME = re.compile(r"^\s*(?:PROVIDE\()?\"?([A-Za-z_][\w$.]*)\"?\s*=", re.M)
# A script's name for a compiler's symbol (`Name = "_GLOBAL_$I$x";`), and the compiler's name for
# a function of the source (`PROVIDE(memset = FillMemory);`).
ALIAS = re.compile(r'^(\w+) = "([^"]+)";', re.M)
PROVIDE_ALIAS = re.compile(r"^PROVIDE\((\S+) = (\S+)\);", re.M)
# The sections of the image: code, the VU microprograms and the data.
SECTIONS = (".text", ".vutext", ".rodata", ".data", ".gcc_except_table")


def sext16(v):
    return v - 0x10000 if v & 0x8000 else v


# The game's build with the assemblers that built retail (matching/tools/exact_compile.py).
EXACT_COMPILE = "%s matching/tools/exact_compile.py" % sys.executable
EXACT_COMPILE_DEPS = " ".join("matching/tools/%s.py" % m for m in ("exact_compile", "short_loops", "volatile_slots"))


class Build:
    """The game's build (`make`), with retail's assemblers, linked again with its relocations."""

    def __init__(self, key):
        import toolchain
        import units
        if toolchain.slot_filling_assembler() is None:
            print("note: this toolchain lacks the assembler that built Sony's libraries (docs/TOOLCHAIN.md): "
                  "the build checked here stands in for it, and what `make` builds has other delay slots in them")
        out = paths.BUILD / "game" / key
        proc = subprocess.run(["make", "-j%d" % (os.cpu_count() or 4), "VERSION=%s" % key,
                               "BUILD=%s" % out.relative_to(ROOT), "COMPILE=%s" % EXACT_COMPILE,
                               "COMPILE_DEPS=%s" % EXACT_COMPILE_DEPS],
                              cwd=ROOT, capture_output=True, text=True)
        if proc.returncode:
            raise SystemExit("error: the build failed:\n%s" % (proc.stderr or proc.stdout)[-4000:])
        objects = [str((out / ("%s.o" % p.relative_to(ROOT))).relative_to(ROOT)) for p in units.link_list(key)]
        objects.append(str((out / "constructors.o").relative_to(ROOT)))     # tools/constructors.py's lists
        self.path = out / "relocs.elf"
        self.map = out / "relocs.map"
        build.run([build.tool("ld"), "-EL", "-q", "-L", "link", "-T", "link/sly1.ld", "-Map", str(self.map),
                   "-o", str(self.path)] + objects, cwd=ROOT)
        self.out = out
        # Each object's .text, from the map: (start, end, source file).
        self.text_files = sorted((int(a, 16), int(a, 16) + int(s, 16), f.split("/%s/" % key, 1)[-1][:-2])
                                 for a, s, f in re.findall(r"^ \.text\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)$",
                                                           self.map.read_text(), re.M))
        self.elf = elf.Elf(self.path.read_bytes())
        self.loaded = [s for s in self.elf.sections if s["addr"] and s["type"] != elf.SHT_NOBITS and s["flags"] & 2]
        self.syms = {s["name"]: s for s in self.elf.symbols if s["name"]}
        # The names the scripts give (aliases, names relative to others): they say where something
        # is, they place nothing of their own; and the names they give the compiler's own symbols
        # ({compiler's symbol: the source's name}).
        self.script_names, self.aliases = set(), {}
        for script in (ROOT / "link" / name for name in ("sly1.ld", "aliases.ld")):
            text = script.read_text()
            self.script_names |= set(SCRIPT_NAME.findall(text))
            self.aliases.update({b: a for a, b in ALIAS.findall(text)})
            self.aliases.update({a: b for a, b in PROVIDE_ALIAS.findall(text)})

    def word(self, addr):
        for s in self.loaded:
            if s["addr"] <= addr < s["addr"] + s["size"]:
                return struct.unpack_from("<I", self.elf.data, s["offset"] + addr - s["addr"])[0]
        return 0


STATIC_LOCAL = re.compile(r"^(\w+)\.\d+$")
# An object's code in the link map: address, size, object.
TEXT_LINE = re.compile(r"^ \.text\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S+\.o)$", re.M)
# The object of the game's generated constructor lists, and retail's file of those lists.
CONSTRUCTOR_LISTS = {"constructors": "src/sdk/constructor_list.cpp"}
# An object's data section in the link map: section, address, size, object.
MAP_LINE = re.compile(r"^ (\.rodata|\.data|\.bss|\.gcc_except_table)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S+\.o)$", re.M)


def function_statics(key):
    """{(the source file's base name, variable): [retail address of each, in the file's order]} of
    the functions' statics retail names (statics.tsv), at the version's addresses."""
    us = layout_tables.layout_dir(versions.primary())
    rows = layout_tables.rows(us / "statics.tsv")
    translate = layout_tables.names() if key != versions.primary() else None
    out = {}
    for f, _function, variable, obj, _guard in sorted(rows, key=lambda r: r[3]):
        addr = int(obj[2:], 16) if translate is None else translate.get(obj)
        if addr is not None:
            out.setdefault((Path(f).name, variable), []).append(addr)
    return out


class Mapping:
    """The build's addresses to retail's."""

    def __init__(self, key, ours):
        layout_tables.select(key)
        addresses = layout_tables.Addresses(key)
        program = layout_tables.program()
        anchors = {}     # our address -> {retail address: size of what names it}
        self.own = []    # (start, end, name) of what our build has and retail does not name
        # Each file's data sections where the version's retail has them (files.tsv): within one,
        # the build's object is retail's (the matching build's MATCH), up to the size of retail's
        # (what the game alone defines there, a global retail leaves to the linker, comes after).
        files = layout_tables.whole_files()
        column = {".rodata": "rodata", ".data": "data", ".bss": "bss", ".gcc_except_table": "except"}
        starts = {c: sorted(r[c] for r in files.values() if r.get(c) is not None) for c in column.values()}
        self.file_ranges = []
        for sec, addr, size, obj in MAP_LINE.findall(ours.map.read_text()):
            rel = Path(obj).resolve().relative_to(ours.out.resolve()).as_posix()[:-2]
            rel = CONSTRUCTOR_LISTS.get(rel, rel)
            retail = files.get(rel, {}).get(column[sec])
            if retail is None or not int(size, 16):
                continue
            after = starts[column[sec]]
            i = bisect.bisect_right(after, retail)
            size = min(int(size, 16), after[i] - retail) if i < len(after) else int(size, 16)
            anchors.setdefault(int(addr, 16), {})[retail] = size
            self.file_ranges.append((int(addr, 16), int(addr, 16) + size))
        self.file_ranges.sort()
        self.primary = key == versions.primary()
        statics = function_statics(key)
        # What the compiler makes for each file, by retail's name of it (generated.tsv).
        generated = {(Path(f).name, sym): func for f, sym, func in layout_tables.generated_rows()}
        # The file whose code holds an address (the global symbols of a linked file follow every
        # file's locals, so no STT_FILE says whose they are).
        text = sorted((int(a, 16), int(a, 16) + int(n, 16), Path(o).name[:-2])
                      for a, n, o in TEXT_LINE.findall(ours.map.read_text()) if int(n, 16))

        def file_at(addr):
            i = bisect.bisect_right(text, (addr, 1 << 32, "")) - 1
            return text[i][2] if i >= 0 and text[i][0] <= addr < text[i][1] else None
        source, seen = None, {}
        for s in ours.elf.symbols:
            name = s["name"]
            if s["type"] == 4:  # STT_FILE: the locals after it are that object's (x.cpp.o)
                source, seen = Path(name[:-2] if name.endswith(".o") else name).name, {}
                continue
            if not name or s["type"] == elf.STT_SECTION:
                continue
            if name in ours.script_names and not name.startswith("__layout_"):
                continue
            if not self.by_name(s):
                continue    # placed by its file's section
            m = RETAIL_NAME.match(name)
            static = STATIC_LOCAL.match(name) if s["bind"] == 0 else None
            if m:
                retail = int(m.group(1), 16)
            elif static:
                # A function's static (`params.447`): the file's statics of that name, in order.
                n = seen.get(static.group(1), 0)
                seen[static.group(1)] = n + 1
                found = statics.get((source, static.group(1)), [])
                if n >= len(found):
                    continue
                retail = found[n]
            elif s["shndx"] != 0xFFF1:
                where = file_at(s["value"]) if s["bind"] == 1 and s["type"] == elf.STT_FUNC else source
                made = generated.get((where, name)) or next(
                    (f for (src, sym), f in generated.items()
                     if src == where and sym.endswith("*") and name.startswith(sym[:-1])), None)
                retail = addresses.of(made or ours.aliases.get(name, name))
                if retail is None:
                    # A function of our own; a global of no retail name lies in what the
                    # nearest name before it places.
                    if s["type"] == elf.STT_FUNC and s["size"]:
                        self.own.append((s["value"], s["value"] + s["size"], name))
                    continue
            else:
                continue
            anchors.setdefault(s["value"], {})
            anchors[s["value"]][retail] = max(anchors[s["value"]].get(retail, 0), s["size"])
        for name, retail in (("_stack", program["stack"]), ("_end", program["stack"] + program["stack_size"]),
                             ("g_globalPointer", program["bss_start"] + 0x7FF0)):
            anchors.setdefault(ours.syms[name]["value"], {})[retail] = 0
        self.end = ours.syms["_end"]["value"]
        self.retail_end = program["stack"] + program["stack_size"]
        self.points = sorted(anchors)
        self.anchors = anchors
        self.own.sort()
        self.own_starts = [o[0] for o in self.own]

    def by_name(self, sym):
        """Whether a symbol's retail address comes from its name: always for the primary; for
        another version, whose globals of a file only that file's section places (names.tsv
        estimates those no code pairs), all but the globals inside a file's data."""
        if self.primary or sym["type"] != 1:
            return True
        i = bisect.bisect_right(self.file_ranges, (sym["value"], 1 << 32)) - 1
        return not (i >= 0 and self.file_ranges[i][0] <= sym["value"] < self.file_ranges[i][1])

    def own_of(self, addr):
        i = bisect.bisect_right(self.own_starts, addr) - 1
        if i >= 0 and self.own[i][0] <= addr < self.own[i][1]:
            return self.own[i][2]
        return None

    def __call__(self, addr):
        """The retail addresses `addr` may stand for, the likeliest first: by the nearest names
        whose size covers it, then by the nearest name; None for one in our own code."""
        if not IMAGE[0] <= addr < IMAGE[1]:
            return [addr]
        if addr >= self.end:
            return [addr - self.end + self.retail_end]
        if self.own_of(addr):
            return None
        i = bisect.bisect_right(self.points, addr) - 1
        if i < 0:
            return [addr]
        covering, nearest = [], []
        for j in range(i, max(i - 64, -1), -1):
            p = self.points[j]
            for r, size in sorted(self.anchors[p].items()):
                if addr < p + size:
                    covering.append(r + addr - p)
                elif j == i:
                    nearest.append(r + addr - p)
        return covering + [r for r in nearest if r not in covering]


class Retail:
    def __init__(self, key):
        self.elf = elf.Elf(paths.boot_path(key).read_bytes())
        self.loaded = [s for s in self.elf.sections if s["addr"] and s["type"] != elf.SHT_NOBITS and s["flags"] & 2]

    def word(self, addr):
        for s in self.loaded:
            if s["addr"] <= addr < s["addr"] + s["size"]:
                return struct.unpack_from("<I", self.elf.data, s["offset"] + addr - s["addr"])[0]
        return None


class Namer:
    """Retail's name of an address: the function or data label at or below it."""

    def __init__(self, key):
        rows = [(a, n) for n, (a, _s, _k) in layout_tables.read_functions(paths.table(key, "functions.tsv")).items()]
        self.starts = {a for a, _n in rows}
        for line in paths.table(key, "labels.tsv").read_text().splitlines()[1:]:
            _k, n, a, _al, _sz = line.split("\t")
            rows.append((int(a, 16), n))
        rows.sort()
        self.addrs = [r[0] for r in rows]
        self.names = [r[1] for r in rows]

    def function(self, addr):
        """Whether a function of retail's starts at addr. (Any address inside code would also
        take in the plain numbers of the data and the code that fall there by chance.)"""
        return addr in self.starts

    def __call__(self, addr):
        if addr is None:
            return "-"
        i = bisect.bisect_right(self.addrs, addr) - 1
        if i < 0 or not IMAGE[0] <= addr < IMAGE[1]:
            return "0x%X" % addr
        off = addr - self.addrs[i]
        return "%s%s (0x%X)" % (self.names[i], "+0x%X" % off if off else "", addr)


def hand_written_addresses(key):
    """The version's addresses of the original assembly functions written by hand
    (matching/layout/us/original_asm.tsv, through the version's map.tsv for another version)."""
    table = layout_tables.read_original_asm(layout_tables.layout_dir(versions.primary()) / "original_asm.tsv")
    us = layout_tables.read_functions(paths.table(versions.primary(), "functions.tsv"))
    names = {n for n, kind in table.items() if kind == "handwritten"}
    if key == versions.primary():
        return {us[n][0] for n in names if n in us}
    return {row[1] for row in layout_tables.read_map(paths.table(key, "map.tsv")) if row[3] in names}


def check(key, limit, show_own=False):
    ours = Build(key)
    mapping = Mapping(key, ours)
    addresses = layout_tables.Addresses(key)
    retail = Retail(key)
    namer = Namer(key)
    functions = layout_tables.read_functions(paths.table(key, "functions.tsv"))
    problems = []
    stats = {"relocations": 0, "words": 0, "own": 0}
    gp_ours = ours.syms["_gp"]["value"] if "_gp" in ours.syms else None

    # The places of the build that retail has at the same offset: functions of retail's size
    # and the data. A function whose size is not retail's is our own writing (src/asm/), and so
    # is an original-assembly one written again in C or assembly whose code is not retail's word
    # for word (the relocations aside): their places are not retail's.
    sym_at = sorted((s["value"], s["value"] + s["size"], s["name"]) for s in ours.elf.symbols
                    if s["type"] == elf.STT_FUNC and s["size"] and s["shndx"] != 0xFFF1)
    starts = [s[0] for s in sym_at]
    retail_funcs = {a: size for a, size, _k in functions.values()}
    hand_written = hand_written_addresses(key)
    # The bits of a relocated word the relocation does not write: the opcode and registers.
    text_relocs = {o: {R_MIPS_26: 0xFC000000, R_MIPS_HI16: 0xFFFF0000, R_MIPS_LO16: 0xFFFF0000,
                       R_MIPS_GPREL16: 0xFFFF0000}.get(t, 0) for o, t, _s in ours.elf.relocations(".text")}
    rewritten_cache = {}
    differs = {}    # name: start, of the functions compiled to other code than retail's

    # The data the build's objects define, by its symbols: the words between them are the
    # alignment of the next, which differs where the build's addresses do.
    data_at = sorted((s["value"], s["value"] + s["size"]) for s in ours.elf.symbols
                     if s["type"] == 1 and s["size"] and s["shndx"] not in (0, 0xFFF1))
    data_starts = [d[0] for d in data_at]

    def in_data(addr):
        i = bisect.bisect_right(data_starts, addr) - 1
        return i >= 0 and data_at[i][0] <= addr < data_at[i][1]

    def rewritten(addr):
        i = bisect.bisect_right(starts, addr) - 1
        if i < 0 or not sym_at[i][0] <= addr < sym_at[i][1]:
            return None
        if i not in rewritten_cache:
            start, end, name = sym_at[i]
            m = mapping(start)
            same = [r for r in m or () if retail_funcs.get(r) == end - start]
            # Compiled to other code than retail's (src/asm/, or the compiler's own choice of
            # registers for another spelling of a name): not retail's words, the relocations aside.
            same = [r for r in same if all(
                (ours.word(p) ^ retail.word(r + p - start)) & text_relocs.get(p, 0xFFFFFFFF) == 0
                for p in range(start, end, 4))]
            # A function of retail's C (not one src/asm/ writes again), whatever its size now.
            if not same and m and not any(r in hand_written for r in m):
                differs[name] = start
            rewritten_cache[i] = None if same else name
        return rewritten_cache[i]

    def where(addr):
        i = bisect.bisect_right(starts, addr) - 1
        if i >= 0 and sym_at[i][0] <= addr < sym_at[i][1]:
            return "%s+0x%X" % (sym_at[i][2], addr - sym_at[i][0])
        return "0x%X" % addr

    def place(addr):
        m = mapping(addr)
        return None if m is None else m[0]

    def lui_of(his_by_addr, p, w):
        """The `lui` (a %hi) of the register w adds to, in p's function: the latest before p,
        else the first after it."""
        k = bisect.bisect_right(starts, p) - 1
        if k < 0 or not sym_at[k][0] <= p < sym_at[k][1]:
            return None
        start, end = sym_at[k][0], sym_at[k][1]
        rs = (w >> 21) & 31
        i = bisect.bisect_left(his_by_addr, (p, 0))
        lo = bisect.bisect_left(his_by_addr, (start, 0))
        hi = bisect.bisect_left(his_by_addr, (end, 0))
        for j in list(range(i - 1, lo - 1, -1)) + list(range(i, hi)):
            hp, hw = his_by_addr[j]
            if (hw >> 16) & 31 == rs:
                rp = place(hp)
                return (hp, hw, rp, None if rp is None else retail.word(rp))
        return None

    def function_of(addr):
        return bisect.bisect_right(starts, addr) - 1

    def sym_key(sym):
        return sym["name"], sym["shndx"], sym["value"], sym["type"]

    def report(at, what, ours_value, retail_value):
        problems.append((at, what, ours_value, retail_value))

    covered = set()
    import checksums
    lengths = set(checksums.LENGTHS)
    for secname in SECTIONS:
        if ours.elf.section(secname) is None:
            continue
        relocs = ours.elf.relocations(secname)
        # The relocations are in the objects' order: the assembler puts each %hi just before a
        # %lo of the same symbol and offset (the two halves of one address). A %lo whose %hi the
        # compiler shares with another %lo has none: it takes the %hi of a pair of the same
        # symbol and low half.
        paired_hi, twins, pending = {}, {}, []
        for offset, typ, sym in relocs:
            if typ == R_MIPS_HI16:
                pending.append((offset, sym_key(sym)))
                continue
            if typ == R_MIPS_LO16:
                hits = [h for h, k in pending if k == sym_key(sym)]
                if hits:
                    paired_hi[offset] = hits[-1]
                    # A %lo that shares this %hi has the same symbol and low half, in the same
                    # function (a section's symbol is every object's, so not across functions).
                    twins.setdefault((function_of(offset), sym_key(sym), ours.word(offset) & 0xFFFF), hits[-1])
                    twins.setdefault((None, sym_key(sym), ours.word(offset) & 0xFFFF), hits[-1])
            pending = []
        his_by_addr = sorted((o, ours.word(o)) for o, t, _s in relocs if t == R_MIPS_HI16)

        def hi_entry(hp):
            hrp = place(hp)
            return hp, ours.word(hp), hrp, None if hrp is None else retail.word(hrp)

        for offset, typ, sym in relocs:
            p = offset
            covered.add(p)
            stats["relocations"] += 1
            w = ours.word(p)
            own = rewritten(p) or (mapping(p) is None and "own")
            rp = None if own else place(p)
            rw = None if rp is None else retail.word(rp)
            low_only = False
            if typ == R_MIPS_26:
                target = ((p + 4) & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
                rtarget = None if rw is None else ((rp + 4) & 0xF0000000) | ((rw & 0x3FFFFFF) << 2)
                pairs = [(target, rtarget, rw is not None and rw >> 26 != w >> 26)]
            elif typ == R_MIPS_HI16:
                continue    # checked with its %lo
            elif typ == R_MIPS_LO16:
                hp = paired_hi.get(p) or twins.get((function_of(p), sym_key(sym), w & 0xFFFF))
                hi = None
                if hp is None and sym["type"] == elf.STT_SECTION:
                    # A section's symbol is every object's: the `lui` of the register it adds to.
                    hi = lui_of(his_by_addr, p, w)
                if hp is None and hi is None:
                    hp = twins.get((None, sym_key(sym), w & 0xFFFF))
                if hp is not None:
                    hi = hi_entry(hp)
                elif hi is not None:
                    pass
                else:
                    # No pair to go by: the `lui` of the register it adds to in its function,
                    # else (of a name) the address of its low half nearest the name. Only the
                    # low half is compared.
                    hi = lui_of(his_by_addr, p, w)
                    low_only = True
                if hi is None and sym["type"] != elf.STT_SECTION and sym["name"]:
                    target = sym["value"] + sext16((w - sym["value"]) & 0xFFFF)
                    pairs = [(target, None, rw is not None and rw >> 16 != w >> 16)]
                elif hi is None:
                    report(p, "a %lo with no %hi", w, rw)
                    continue
                else:
                    hp, hw, hrp, hrw = hi
                    target = ((hw & 0xFFFF) << 16) + sext16(w & 0xFFFF)
                    rtarget = None if rw is None or hrw is None else ((hrw & 0xFFFF) << 16) + sext16(rw & 0xFFFF)
                    # The %hi's own opcode and register are compared with its function's words
                    # (rewritten), whichever %lo the pairing gives it.
                    bad = rw is not None and (rw >> 16 != w >> 16 or hrw is None)
                    pairs = [(target & 0xFFFFFFFF, rtarget if rtarget is None else rtarget & 0xFFFFFFFF, bad)]
            elif typ == R_MIPS_32:
                pairs = [(w, rw, False)]
            elif typ == R_MIPS_GPREL16:
                if gp_ours is None:
                    report(p, "$gp-relative, and the build has no _gp", w, rw)
                    continue
                pairs = [((gp_ours + sext16(w & 0xFFFF)) & 0xFFFFFFFF, None, False)]
            else:
                report(p, "relocation type %d" % typ, w, rw)
                continue
            symbol_retail = None
            if sym["name"] and sym["shndx"] not in (0, 0xFFF1):
                symbol_retail = addresses.of(ours.aliases.get(sym["name"], sym["name"])) if mapping.by_name(sym) \
                    else (mapping(sym["value"]) or [None])[0]
            for target, rtarget, bad in pairs:
                if sym["name"] in lengths:
                    # A checksum's length, which the build computes (tools/checksums.py): no address.
                    continue
                m = mapping(target)
                if m is not None and symbol_retail is not None:
                    # By the symbol the relocation names: an address past a global's ends (an
                    # array indexed from a base before it) lies where the symbol's own does.
                    m = [symbol_retail + target - sym["value"]] + [r for r in m if r != symbol_retail + target - sym["value"]]
                if m is not None and not IMAGE[0] <= target < IMAGE[1]:
                    # An address outside the image by a retail name (the VU microprograms' own
                    # memory): the name's address plus the same offset.
                    named = layout_tables.Addresses(key).of(sym["name"]) if sym["name"] else None
                    if named is not None and sym["shndx"] != 0:
                        m = [named + target - sym["value"]]
                if own:
                    stats["own"] += 1
                    if show_own:
                        print("own %-36s %s -> %s" % (where(p), sym["name"] or "-",
                                                     "ours" if m is None else namer(m[0])))
                    continue
                if rw is None:
                    report(p, "no retail word at %s" % namer(rp), w, None)
                elif bad:
                    report(p, "instruction differs (ours %s, retail %s)" % (namer(m[0]) if m else "ours", namer(rtarget)), w, rw)
                elif m is None:
                    report(p, "uses our own %s where retail uses %s" % (mapping.own_of(target), namer(rtarget)), target, rtarget)
                elif typ == R_MIPS_LO16 and low_only:
                    if not any(r & 0xFFFF == rw & 0xFFFF for r in m):
                        report(p, "uses %s where retail's low half is 0x%04X" % (" or ".join(namer(r) for r in m), rw & 0xFFFF), target, rw & 0xFFFF)
                elif rtarget not in m:
                    report(p, "uses %s where retail uses %s" % (" or ".join(namer(r) for r in m), namer(rtarget)), target, rtarget)

    # Every other word of a function or of the data, as it is (the VU microprograms are our own).
    # A word that matches retail's but holds, as a plain number, the address of a function of
    # retail's, or code that builds one with `lui` and an `addiu`/`ori` that no
    # relocation covers, stays retail's address where the build moved what it names.
    for secname in (".text", ".rodata", ".data", ".gcc_except_table"):
        sec = ours.elf.section(secname)
        if sec is None or sec["type"] == elf.SHT_NOBITS:
            continue
        checks = {c[2] for c in layout_tables.checksums()} if secname != ".text" else set()
        if secname != ".text":
            checks |= {a for start, size in progress.original_data(key) for a in range(start, start + size, 4)}
        upper, func = {}, None
        for p in range(sec["addr"], sec["addr"] + sec["size"] - 3, 4):
            if p in covered:
                if secname == ".text" and ours.word(p) >> 26 == 0x0F:
                    upper.pop((ours.word(p) >> 16) & 31, None)
                continue
            if rewritten(p) or (secname == ".text" and where(p).startswith("0x")):
                # A function of our own, or the zeros that align the next function.
                continue
            if secname != ".text" and not in_data(p):
                continue    # the alignment before the next global
            m = mapping(p)
            if m is None:
                continue
            rp = m[0]
            if rp in checks:
                continue
            stats["words"] += 1
            w, rw = ours.word(p), retail.word(rp)
            if rw is not None and w != rw:
                report(p, "word differs (retail %s)" % namer(rp), w, rw)
                continue
            if secname != ".text":
                if namer.function(w) and w != IMAGE[0] and w not in (mapping(w) or ()) and rp not in NUMBERS.get(key, {}):
                    report(p, "holds retail's address of %s as a number" % namer(w), w, rw)
                continue
            name = where(p).split("+")[0]
            if name != func:
                upper, func = {}, name
            op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
            if op == 0x0F:
                upper[rt] = (w & 0xFFFF) << 16
            elif rs in upper and (op == 0x0D or op == 0x09 or op in OPCODE_LOADSTORE):
                value = (upper[rs] | (w & 0xFFFF)) if op == 0x0D else (upper[rs] + sext16(w & 0xFFFF)) & 0xFFFFFFFF
                if namer.function(value) and value != IMAGE[0] and value not in (mapping(value) or ()):
                    report(p, "builds retail's address of %s as a number" % namer(value), value, None)

    for k, v in stats.items():
        print("%s: %d" % (k, v))
    # src/asm/ defines some of retail's functions again, in our own code.
    differs = {n: s for n, s in differs.items()
               if not next((f for a, z, f in ours.text_files if a <= s < z), "?").startswith("src/asm/")}
    if differs:
        print("compiled to other code than retail's: %d functions (%s)" % (len(differs), ", ".join(sorted(differs))))
    # The game's build compiles to retail's code but for src/asm/, the VU section and the
    # functions matching/config/other_code.tsv gives a reason for (AGENTS.md, "Rules").
    allowed = other_code(key)
    for name, start in sorted(differs.items()):
        source = next((f for a, z, f in ours.text_files if a <= start < z), "?")
        cut = name.find("__", 1)    # the argument types, after the name (which may start with __)
        if (name[:cut] if cut > 0 else name, source) not in allowed:
            problems.append((start, "compiled to other code than retail's (%s), with no reason in "
                             "matching/config/other_code.tsv" % source, ours.word(start), None))
    print("%d problems" % len(problems))
    for n, (at, what, w, rw) in enumerate(sorted(problems)):
        if limit and n >= limit:
            print("... %d more" % (len(problems) - limit))
            break
        print("%-36s %08X %s %s" % (where(at), w, "--------" if rw is None else "%08X" % rw, what))
    return 1 if problems else 0


def other_code(key):
    """The functions matching/config/other_code.tsv lets the game's build of `key` compile to
    other code than retail's: {(readable name, source file): reason}."""
    rows = [l.split("\t") for l in (paths.CONFIG / "other_code.tsv").read_text().splitlines()
            if l and not l.startswith("#")][1:]
    return {(r[1], r[2]): r[3] for r in rows if len(r) >= 4 and r[0] == key}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--version", default=versions.primary(), choices=sorted(versions.versions()))
    parser.add_argument("--limit", type=int, default=200, help="problems to print (0: all)")
    parser.add_argument("--own", action="store_true", help="list the addresses our own code uses")
    args = parser.parse_args(argv)
    return check(args.version, args.limit, args.own)


if __name__ == "__main__":
    sys.exit(main())
