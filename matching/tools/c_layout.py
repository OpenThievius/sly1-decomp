# SPDX-License-Identifier: CC0-1.0
"""Lay out a build of a version's executable: the C of src/, in retail's order.

matching/tools/build.py calls this for the build of the game (Flow, or VersionFlow for a version other
than the primary). Every C and C++
file of src/game/, src/sdk/ and src/libm/ is compiled with its flags
(matching/tools/mcompile.py) into build/src/, and the hand-written files of src/asm/
(matching/config/asm_files.tsv) into build/asm/. Each file's sections go into the
linker script's skeleton (matching/layout/<version>/script.ld) in retail's order, and the
linker places them as the original link did: each section where the one
before it ends, rounded up to its own alignment. No address is written into
the script. The output sections follow one another the same way, the data
ones on 128 bytes as retail's section headers show. (The matching build also
starts the few sections that retail started further on than their object
asks where retail has them: Flow.link_aligns.) A name the script must define (a label inside a
function or a global, a runtime routine, a common symbol, an address past
the image such as the stack) is set relative to what holds it. A label of
retail's data that no C global covers is defined as zeros of its size
(matching/layout/us/labels.tsv); one that holds anything else has to be data
src/asm/ defines, which goes after the last .data, or the build fails.

Source that no longer has retail's shape links the same way: a whole file's
sections still go where its retail ones went in the order, whatever their
size, so what follows moves along; a file of our own, or a section a file did
not have, goes after the last of its kind. NOTES says where this happened.

A Flow says what a build reads and where it writes. The matching build
subclasses it to rebuild retail's executable byte for byte, with what is left
of the disassembly between the C; its MATCH is what shows that this layout is
retail's.
"""

import bisect
import contextlib
import itertools
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import mcompile as cc  # noqa: E402
import elf  # noqa: E402
import layout_tables  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
DATA_SECTIONS = (".data", ".rodata", ".bss", ".sdata", ".sbss", ".lit4", ".lit8")
DATA_NAME = re.compile(r"^\.(?:data|rodata)\.(D_[0-9A-F]{8})$")
ADDR_LABEL = re.compile(r"^D_[0-9A-F]{8}$")


class LayoutError(Exception):
    pass


class Flow:
    """What a build reads and where it writes. This class is the build of the game: retail's
    layout from matching/layout/us/, every function from src/, nothing from a disc. base is the folder the
    linker script's paths are relative to (the linker runs there); out is where the objects, the
    runs, the script and the executable go."""

    # Whether code and data may come from the disassembly of a disc (the matching build's).
    from_disc = False

    def __init__(self, base=ROOT, out=ROOT / "matching" / "build" / "layout" / "us"):
        self.base, self.out = Path(base), Path(out)

    def replaced(self):
        """The shared files a file of src/asm/ stands in for whole (versions.replaced_files): not
        compiled, and what they define has no place."""
        return versions.replaced_files()

    def sources(self):
        """The C and C++ files the flow compiles (the hand-written ones aside)."""
        replaced = self.replaced()
        return [s for s in versions.sources() if s not in replaced]

    def retail_data(self, kind, name):
        """The lines of a label of retail's data that no file defines, from a disc: none here."""
        return None

    def deps(self, src):
        """What a source's object depends on besides the file itself, the flags and the headers."""
        return []

    def finish(self, src, obj):
        """What becomes of the object of `src` once it is built: nothing here."""

    def original_asm(self):
        """{function: kind} of the original assembly (matching/layout/<version>/original_asm.tsv)."""
        return layout_tables.original_asm()

    def version_name(self, name):
        """A name of the source as the version's layout knows it: the same here."""
        return name

    def rel(self, path):
        """A path as the linker script names it."""
        return Path(path).relative_to(self.base)

    def object_of(self, src):
        return self.out / "src" / src.relative_to(ROOT / "src").with_suffix(".o")

    def compile(self, src, obj, **kw):
        """Compile a shared file. Nothing is defined for the preprocessor: ASM_FUNC and the
        linker remnants' markers are empty (matching/include/asm_func.h), src/asm/ defines the first."""
        cc.compile_file(src, obj, **kw)

    def hand_written(self):
        """[(file, shared file)] of src/asm/ to link (matching/config/asm_files.tsv)."""
        try:
            return versions.asm_files()
        except ValueError as e:
            raise LayoutError(str(e))

    def own_original_asm(self, src):
        """Whether a shared file's own object defines its original assembly functions (a matching
        compile includes them), so that no file of src/asm/ does."""
        return False

    def missing_compiler(self, release, srcs):
        """A file whose compiler is a Linux build the toolchain lacks (the math library's)."""
        raise LayoutError("no Linux %s (docs/TOOLCHAIN.md): the build takes no code from a disassembly, "
                          "and %s need it" % (release, ", ".join(str(s.relative_to(ROOT)) for s in srcs)))

    def text(self):
        """(header lines, {function: its lines}) of the disassembly's code: none here."""
        return [], {}

    def data(self, kind):
        """(header lines, [(label, address, its lines)]) of retail's .rodata, .data or .bss labels."""
        return label_data(kind)

    def splat_names(self, ld_script, kind):
        """The names given to addresses outside every label, `NAME = 0xVALUE;`: kind "data" or
        "func" (matching/layout/us/symbols.tsv)."""
        return layout_tables.symbols_text(kind)

    def image_end(self):
        """Where retail's image ends: the end of the last label of .bss, which the image ends with
        (the names past it, the stack and the heap, are placed from there)."""
        name, addr, _, size = layout_tables.labels("bss")[-1]
        return addr + size

    def case_labels(self, placed):
        """{.LXXXXXXXX: address} the script defines for jump tables into C: none here."""
        return {}

    def except_size(self, start, end):
        """The size of retail's .gcc_except_table, which starts at `start` (layout.tsv's row ends at
        `end`)."""
        return end - start

    def link_aligns(self):
        """[(source, section, alignment)] of the sections to start further on than their object
        asks: none here. The build of the game places each section at its object's own alignment;
        retail's few exceptions came from the original assembly at their start, which this build
        moves to src/asm/."""
        return []

    def except_run(self, lo, hi, start):
        """The assembly of the bytes of .gcc_except_table between the C's tables, from `lo` to `hi`:
        zeros (retail's are the padding after the tables)."""
        return ".space 0x%X\n" % (hi - lo)


# A name the source gives by an address (func_0011A338, D_00217380, a C++ symbol that starts with
# one: func_0011A338__Fi), or by a version's own address (func_eu_001387C8).
SOURCE_NAME = re.compile(r"^(func|D)_(?:([a-z]+)_)?([0-9A-F]{8})((?:__\w*)?)$")
DATA_ADDRESS = re.compile(r"^D_[0-9A-F]{8}$")
# A section -fdata-sections names for the global it holds.
GLOBAL_SECTION = re.compile(r"^(\.(?:data|rodata|bss|sdata|sbss))\.(D_[0-9A-F]{8})$")


class VersionFlow(Flow):
    """The build of the game for a version other than the primary (layout/<key>/): the shared C,
    each file in the version's unit (matching/tools/version_units.py: the file with VERSION_<KEY> defined),
    the whole files only the version links (src/<key>/only/), and the hand-written files of
    src/asm/. The source names everything by its US address; each object is renamed to the
    version's addresses as it is built (names.tsv), so that the link places it in the version's
    layout as the primary's build places its own. It builds into build/<key>/."""

    def __init__(self, key):
        super().__init__(ROOT, ROOT / "matching" / "build" / "layout" / key)
        self.key = key
        self._names = None

    def linked(self, src):
        """Whether the version links a shared file (matching/tools/version_units.py linked)."""
        import version_units
        return version_units.linked(src, self.key)

    def sources(self):
        import version_units
        replaced = self.replaced()
        return [s for s in version_units.linked_sources(self.key) if s not in replaced] + version_units.only_sources(self.key)

    def hand_written(self):
        return [row for row in super().hand_written() if self.linked(row[1])]

    def deps(self, src):
        """The table each object is renamed by (names.tsv)."""
        return [layout_tables.LAYOUT / "names.tsv"]

    def compile(self, src, obj, **kw):
        """Compile the version's unit for a file: every shared file it links is built as the version's
        unit (VERSION_<KEY> defined), whether or not its text names the version, since a type or a
        constant of a header may differ."""
        import version_units
        if version_units.only_of(src):
            text = version_units.only_text(src, self.key)
        else:
            text = version_units.unit_text(src, self.key)
        unit = self.out / "units" / src.relative_to(ROOT / "src")
        write_if_changed(unit, text)
        cc.compile_file(unit, obj, source=src, **kw)

    def names(self):
        if self._names is None:
            self._names = layout_tables.names()
        return self._names

    def version_name(self, name):
        """The version's address name of a source's name (func_0011A338 to the version's address
        name of that function, func_eu_001387C8 to func_001387C8), or None if the version has none;
        any other name stays."""
        m = SOURCE_NAME.match(name)
        if not m:
            return name
        kind, key, addr, rest = m.groups()
        if key is not None:
            return "%s_%s%s" % (kind, addr, rest) if key == self.key else None
        at = self.names().get("%s_%s" % (kind, addr))
        return None if at is None else "%s_%08X%s" % (kind, at, rest)

    def finish(self, src, obj):
        """Rename the object's names and its globals' sections to the version's addresses. A global
        a whole file defines in one of its sections that names.tsv has no address for (data the
        version reads by no code, which no pairing places) is where the file's section starts
        (matching/layout/<key>/files.tsv) plus its offset there. Any other name the version has no address
        for is an error: the source would link something the version does not have."""
        image = elf.Elf(Path(obj).read_bytes())
        w = layout_tables.whole_files().get(str(src.relative_to(ROOT)), {})
        starts = {sec["index"]: w.get(sec["name"][1:]) for sec in image.sections
                  if sec["name"] in (".rodata", ".data", ".bss")}
        renames, missing = {}, set()
        for s in image.symbols:
            name = s["name"]
            if name and name not in renames and SOURCE_NAME.match(name):
                new = self.version_name(name)
                if new is None and starts.get(s["shndx"]) is not None and DATA_ADDRESS.match(name):
                    new = "D_%08X" % (starts[s["shndx"]] + s["value"])
                if new is None:
                    missing.add(name)
                elif new != name:
                    renames[name] = new
        sections = []
        for sec in image.sections:
            m = GLOBAL_SECTION.match(sec["name"])
            if m:
                new = self.version_name(m.group(2))
                if new is None:
                    missing.add(m.group(2))
                elif new != m.group(2):
                    sections.append("--rename-section=%s=%s.%s" % (sec["name"], m.group(1), new))
        if missing:
            raise LayoutError("%s names %s, which %s does not have (matching/layout/%s/names.tsv)"
                              % (Path(obj).relative_to(ROOT), ", ".join(sorted(missing)), self.key, self.key))
        if not renames and not sections:
            return
        table = Path(str(obj) + ".names")
        table.write_text("".join("%s %s\n" % kv for kv in sorted(renames.items())))
        proc = subprocess.run([cc.objcopy(), "--redefine-syms=%s" % table] + sections + [str(obj)],
                              capture_output=True, text=True)
        table.unlink()
        if proc.returncode:
            raise LayoutError("objcopy: " + (proc.stderr or proc.stdout).strip())

    def original_asm(self):
        """The primary's original assembly, under the version's names: the version's counterparts
        are the same functions."""
        table = layout_tables.read_original_asm(layout_tables.layout_dir(versions.primary()) / "original_asm.tsv")
        return {self.version_name(n): kind for n, kind in table.items() if self.version_name(n)}


def rename_to_address_names(obj):
    """Gives the global symbols of an object of src/asm/ the address names the layout and the rest
    of the matching build use (matching/config/names/): its assembly spells readable names, which
    matching/include/names.h reaches in C but not in an assembler's source or an asm() string."""
    import build
    import symbols
    syms = [s for s in elf.Elf(obj.read_bytes()).symbols if s["name"] and s["bind"] in (1, 2)]
    pairs = sorted({(s["name"], symbols.canonical(s["name"])) for s in syms})
    pairs = [(n, a) for n, a in pairs if a and a != n]
    # Its data (g_programArguments) the layout places from the disassembly: the object's own copy
    # gives way to it.
    data = sorted({symbols.canonical(s["name"]) or s["name"] for s in syms
                   if s["type"] == 1 and s["shndx"] not in (elf.SHN_UNDEF, 0xFFF1)})
    if pairs or data:
        table = obj.with_suffix(".names")
        table.write_text("".join("%s %s\n" % p for p in pairs))
        build.run([build.tool("objcopy"), "--redefine-syms", str(table)]
                  + ["--weaken-symbol=%s" % n for n in data] + [str(obj)])


def compile_sources(jobs, flow):
    """{source: object path} for every src/ file, compiled where it changed. A file with code is
    compiled whole (as the original was); one with data only (matching/layout/us/files.tsv gives it no
    row) with -fdata-sections, so that each global is placed at its own label. The hand-written
    files of src/asm/ the flow links (Flow.hand_written) are built with them: a C or C++ file with
    its shared file's compiler and flags, a .s file by GNU as."""
    out = {}
    headers = sorted((ROOT / "include").rglob("*.h")) + sorted((ROOT / "matching" / "include").glob("*.h"))
    wholes = layout_tables.whole_files()
    # What shapes every object besides its source and the headers: the toolchain (a file that is
    # newer only once its programs change), the compile's scripts and the tables they read.
    toolchain = flow.out / "toolchain.txt"
    cc.toolchain.stamp(toolchain)
    common = headers + [toolchain, ROOT / "config" / "cflags.tsv", cc.OWN_CFLAGS, cc.COMMONS]
    common += [versions.LAYOUT / name for name in ("generated.tsv", "statics.tsv")]
    common += [ROOT / "tools" / name for name in ("compile.py", "toolchain.py")]
    common += [Path(__file__).resolve().parent / name for name in (
        "mcompile.py", "exact_compile.py", "short_loops.py", "volatile_slots.py", "asm_func.py",
        "markers.py", "version_units.py")]

    def stale(obj, deps):
        return not obj.exists() or obj.stat().st_mtime < max(d.stat().st_mtime for d in deps if d.exists())

    def one(src):
        obj = flow.object_of(src)
        obj.parent.mkdir(parents=True, exist_ok=True)
        deps = [versions.source_file(src)] + common + flow.deps(src)
        whole = str(src.relative_to(ROOT)) in wholes
        deps.append(layout_tables.LAYOUT / "files.tsv")
        if stale(obj, deps):
            try:
                build_object(flow, src, obj, whole)
            except cc.CompileError as e:
                raise LayoutError("%s does not compile:\n%s" % (src.relative_to(ROOT), e))
        return src, obj

    def one_hand_written(row):
        src, shared = row
        obj = flow.out / "asm" / (src.name + ".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        if stale(obj, [src] + common + flow.deps(src)):
            try:
                with unfinished(obj):
                    if src.suffix == ".s":
                        import build
                        build.run([build.tool("as")] + build.AS_FLAGS + [str(src), "-o", str(obj)])
                    else:
                        cc.compile_file(src, obj, source=shared, whole=True)
                    rename_to_address_names(obj)
                    flow.finish(src, obj)
            except (cc.CompileError, RuntimeError) as e:
                raise LayoutError("%s does not build:\n%s" % (src.relative_to(ROOT), e))
        return src, obj

    missing = {}
    for src in flow.sources():
        release = cc.compiler_for(src)
        if release in cc.toolchain.COMPANION and not cc.toolchain.has_compiler(release):
            missing.setdefault(release, []).append(src)
    for release, srcs in missing.items():
        flow.missing_compiler(release, srcs)
    skipped = {s for srcs in missing.values() for s in srcs}

    with ThreadPoolExecutor(jobs) as pool:
        for src, obj in pool.map(one, [s for s in flow.sources() if s not in skipped]):
            out[src] = obj
        for src, obj in pool.map(one_hand_written, flow.hand_written()):
            out[src] = obj
    return out


@contextlib.contextmanager
def unfinished(obj):
    """Remove the object if the block building it fails: one left behind would be newer than its
    sources, and the next build would link it as it is, never finished (Flow.finish)."""
    try:
        yield
    except BaseException:
        Path(obj).unlink(missing_ok=True)
        raise


def build_object(flow, src, obj, whole):
    """Compile a source of src/ to its object with the flow and finish it, leaving no object if
    either fails (unfinished). A file of our own (code, and no row in files.tsv) is built as a whole
    file is; any other file with no row has its frame tables dropped (drop_frame_tables)."""
    with unfinished(obj):
        flow.compile(src, obj, whole=whole)
        if not whole and any(s["name"] == ".text" and s["size"] for s in elf.Elf(Path(obj).read_bytes()).sections):
            # A file of our own (code, and no row): built as a whole file is, its globals
            # under their own names and its constants its own.
            flow.compile(src, obj, whole=True)
        elif not whole:
            drop_frame_tables(obj)
        flow.finish(src, obj)


FRAME_SYMBOLS = ("__FRAME_BEGIN__", "_GLOBAL_$F$")


def drop_frame_tables(path):
    """Remove an object's .data when it holds only the compiler's frame (unwind) tables, which a
    file built with exceptions on carries and no code refers to: retail's own tables are in the
    .data that comes from the disassembly. Returns True if it removed them."""
    obj = elf.Elf(Path(path).read_bytes())
    data = obj.section(".data")
    if data is None or not data["size"]:
        return False
    inside = [s for s in obj.symbols if s["shndx"] == data["index"]]
    names = [s["name"] for s in inside if s["name"]]
    if not names or not all(n.startswith(FRAME_SYMBOLS) for n in names):
        return False
    for sec in obj.sections:
        if sec["name"].startswith(".text") and sec["size"]:
            if any(sym["shndx"] == data["index"] for _, _, sym in obj.relocations(sec["name"])):
                return False
    tmp = Path(str(path) + ".frames")
    tmp.write_bytes(obj.data)
    cmd = [cc.objcopy(), "--remove-section=.data", "--remove-section=.rel.data", str(tmp), str(path)]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    tmp.unlink()
    if proc.returncode:
        raise LayoutError("objcopy: " + (proc.stderr or proc.stdout).strip())
    return True


# What the layout noticed that keeps the build from being retail's (an edited file, a file of our
# own), for the matching build's verify.py to print; the link goes ahead.
NOTES = []


def note(text):
    NOTES.append(text)


def placements(objects, flow):
    """[(address, size, object, section, symbol)] of every C function that has a retail address,
    the aliases the link needs, the same list of every global a C file defines
    (.data.D_XXXXXXXX, -fdata-sections), each whole file's .text [(retail start, retail end,
    object)], and the sections that have no retail place [(object, section)]."""
    addresses = layout_tables.Addresses()
    functions = addresses.functions
    starts = {a: n for n, (a, s, k) in functions.items()}
    placed, aliases, defined, data, texts, extras = [], {}, set(), [], [], []
    wholes = layout_tables.whole_files()
    libcalls = addresses.libcalls  # named by address in the script: no alias for them
    # The functions matching/layout/us/generated.tsv renames in the file that writes them out (a class's
    # methods under #pragma implementation): other files call them by the compiler's name.
    generated = layout_tables.generated_functions()
    for src, path in objects.items():
        obj = elf.Elf(path.read_bytes())
        rel = flow.rel(path)
        w = wholes.get(str(src.relative_to(ROOT)))
        code = [s for s in obj.sections if s["name"].startswith(".text") and s["size"]]
        if w is None and code:
            # A file of our own, not one of retail's: it goes after everything of each kind.
            note("%s is no file of matching/layout/us/files.tsv: its sections go after the last of their kind"
                 % src.relative_to(ROOT))
            extras += [(str(rel), s["name"]) for s in obj.sections
                       if s["name"] in (".text", ".rodata", ".data", ".bss") and s["size"]]
            w = {}
        elif w is not None:
            p, d, e = whole_placements(obj, w, rel, src, addresses, starts)
            for f in p:
                if f[0] in {q[0] for q in placed}:
                    raise LayoutError("two definitions of the function at 0x%X (%s)" % (f[0], f[4]))
                if starts[f[0]] != f[4]:
                    aliases[starts[f[0]]] = f[4]
                defined.add(f[4])
            placed += p
            data += d
            extras += e
            texts.append((w["text"], w["end"], str(rel)))
        for sec in obj.sections if w is None else []:
            if sec["name"].startswith(DATA_SECTIONS) and sec["size"]:
                if sec["name"] == ".bss":
                    data.append(bss_placement(obj, sec, rel, src))
                    continue
                m = DATA_NAME.match(sec["name"])
                if m:
                    addr = int(m.group(1)[2:], 16)
                    if sec["align"] > 1 and addr % sec["align"]:
                        raise LayoutError("%s: %s is aligned to %d, which its address is not: retail's "
                                          "global is not that type" % (src.relative_to(ROOT), m.group(1), sec["align"]))
                    if addr in {d[0] for d in data}:
                        raise LayoutError("two definitions of the global %s" % m.group(1))
                    data.append((addr, sec["size"], rel, sec["name"], m.group(1)))
                    ALIGNS[addr] = sec["align"]
                    continue
                raise LayoutError("%s has %s data (%d bytes): a global defined in C is named "
                                  "D_XXXXXXXX, at its retail address, and lives in .data (AGENTS.md). "
                                  "A constant retail loads from .rodata is read through an extern "
                                  "(extern f32 D_00219718[];), not written as a literal"
                                  % (src.relative_to(ROOT), sec["name"], sec["size"]))
        for sym in obj.symbols:
            if sym["shndx"] == elf.SHN_UNDEF and sym["name"] in generated:
                aliases.setdefault(sym["name"], generated[sym["name"]])  # a class's method another file writes out
                continue
            if sym["shndx"] == elf.SHN_UNDEF and sym["name"] and sym["name"] not in libcalls:
                base = layout_tables.base_name(sym["name"])
                if base != sym["name"]:
                    aliases.setdefault(sym["name"], base)  # C calls func_X__Fi; the disassembly defines func_X
    # A name both defined in C and aliased to its base would loop: keep the C definition.
    for name in defined:
        if aliases.get(name) and aliases[name] not in defined:
            aliases.pop(name)
    placed.sort()
    data.sort()
    for a, b in zip(data, data[1:]):
        if a[0] == b[0]:
            raise LayoutError("two definitions of the global at 0x%X (%s, %s)" % (a[0], a[4], b[4]))
    return placed, aliases, data, sorted(texts), extras


def whole_placements(obj, w, rel, src, addresses, starts):
    """The functions, data and extra sections of a whole file (matching/layout/us/files.tsv). Its .text goes
    in one piece where retail's range starts; each function counts under its retail address, by
    its name (one with no address name, or none in the file's range, counts for none). Its .rodata,
    .data and .bss go in one piece each where retail's start; a section retail's file did not have
    goes after the last of its kind. Where the file no longer has retail's shape, a note says so."""
    name = src.relative_to(ROOT)
    placed, data, extras = [], [], []
    for sec in obj.sections:
        kind = sec["name"][1:]
        if sec["name"] == ".gcc_except_table":
            kind = "except"
        if sec["name"] in (".text", ".rodata", ".data", ".bss", ".gcc_except_table") and sec["size"] and w.get(kind) is None:
            note("%s has %s (%d bytes), which retail's file has not: it goes after the last of its kind"
                 % (name, sec["name"], sec["size"]))
            extras.append((str(rel), sec["name"]))
    text = obj.section(".text")
    funcs = sorted((s["value"], s["name"], s["size"]) for s in obj.symbols
                   if s["type"] == elf.STT_FUNC and text is not None and s["shndx"] == text["index"])
    moved = None
    for off, fname, size in funcs:
        addr = addresses.of(fname)
        if addr is None or addr not in starts or not w["text"] <= addr < w["end"]:
            note("%s: %s is no function of retail's file; it counts for none" % (name, fname))
            continue
        if addr != w["text"] + off and moved is None:
            moved = "%s: %s is at +0x%X, where retail has it at +0x%X" % (name, fname, off, addr - w["text"])
        placed.append((addr, size, rel, "", fname))
    if moved:
        note(moved)
    for kind in ("rodata", "data", "bss"):
        sec = obj.section("." + kind)
        if sec is not None and sec["size"] and w.get(kind) is not None:
            data.append((w[kind], sec["size"], rel, "." + kind, "D_%08X" % w[kind]))
            ALIGNS[w[kind]] = sec["align"]  # the padding before it, up to its alignment
    sec = obj.section(".gcc_except_table")
    if sec is not None and sec["size"] and w.get("except") is not None:
        data.append((w["except"], sec["size"], rel, ".gcc_except_table", "D_%08X" % w["except"]))
    return placed, data, extras


def bss_placement(obj, sec, rel, src):
    """A C file's .bss (its static variables, which -fdata-sections leaves in one section) as one
    placement: each variable is named D_XXXXXXXX and sits at its address's offset from the first."""
    inside = sorted((s["value"], s["name"]) for s in obj.symbols if s["shndx"] == sec["index"] and s["name"])
    if not inside or any(not ADDR_LABEL.match(n) for _, n in inside):
        raise LayoutError("%s has .bss variables not named D_XXXXXXXX (%s)"
                          % (src.relative_to(ROOT), ", ".join(n for _, n in inside) or "unnamed"))
    base = int(inside[0][1][2:], 16) - inside[0][0]
    for off, n in inside:
        if int(n[2:], 16) != base + off:
            raise LayoutError("%s: %s is at .bss+0x%X, not at its address's place from %s"
                              % (src.relative_to(ROOT), n, off, inside[0][1]))
    return (base, sec["size"], rel, ".bss", inside[0][1])


def aligned(lines):
    """True if a chunk starts with an .align: its run starts with it, placed at its address."""
    return bool(lines) and bool(ALIGN.match(lines[0]))


# The alignment of each C global's section, by address (filled by placements()).
ALIGNS = {}


def data_plan(chunks, data_placed, section_end=None):
    """The order of .data: [("run", [(label, address, lines)]) or ("c", placement)], and the labels
    a C global covers. A global starts at a label and ends where a later one starts, or where the
    section ends (section_end: the last label runs on through the zeros before the next section).
    A run is cut at a label aligned further than its start (run_align), so that each of its labels
    keeps retail's alignment of its address however the build moves the run."""
    at = {d[0]: d for d in data_placed}
    chunks = split_labels(chunks, data_placed)
    plan, covered, end = [], {}, 0
    for i, (name, addr, lines) in enumerate(chunks):
        if addr < end:
            covered[name] = addr  # inside a C global: its label stays defined at its address
            continue
        d = at.get(addr)
        if d:
            covered[name] = addr  # defined by C unless the C variable is a static
            end = addr + d[1]
            later = [a for _, a, _ in chunks[i + 1:] if a >= end]
            # A section can end in the padding before the next object's (zeros): a whole file's,
            # up to the next label's alignment (at most 16, the linker aligning the next file's
            # section), or a global's ending on a word when the next label is 8-aligned, as GCC
            # aligns an aggregate of 8 bytes or more, or ending in the padding before a C global
            # whose type is aligned further (a 16-byte vector).
            gap = later[0] - end if later else 0 if end == section_end else 16
            whole = d[3].count(".") <= 1
            padded = later and later[0] in at and not end % 4 and gap < ALIGNS.get(later[0], 1)
            if not padded and (gap >= (min(16, later[0] & -later[0]) if whole and later else 8) or
                               (gap and not whole and (end % 4 or later[0] % 8))):
                note("%s (%d bytes) no longer ends where a label of retail's %s starts"
                     % (d[4], d[1], d[3].split(".")[1]))
            end = later[0] if later else end
            plan.append(("c", d))
        elif plan and plan[-1][0] == "run" and not aligned(lines) and \
                run_align(addr, ".data") <= run_align(plan[-1][1][0][1], ".data"):
            plan[-1][1].append((name, addr, lines))
        else:
            plan.append(("run", [(name, addr, lines)]))
    return plan, covered


def split_labels(chunks, data_placed):
    """The labels, cut where a C global starts or ends inside one (a version's disassembly cut
    none there where no code names the address): a global that starts inside a label another
    global covers gets a label of its own, and the zeros of a label that runs on past the end of
    the global it starts in get one at that end (what runs on of a label of retail's data is the
    padding before the next label). Raises LayoutError for a C global that starts anywhere else
    but at a label."""
    out = list(chunks)
    spans = sorted((d[0], d[0] + d[1]) for d in data_placed)

    def holder(addr):
        """The label that holds addr, and whether a C global that starts before addr covers it."""
        starts = [c[1] for c in out]
        i = bisect.bisect_right(starts, addr) - 1
        if i < 0:
            return None, False
        return out[i], any(lo <= out[i][1] < hi and lo < addr for lo, hi in spans)

    for addr in sorted({lo for lo, _ in spans} - {c[1] for c in out}):
        label, covered = holder(addr)
        if not covered:
            raise LayoutError("no label starts at 0x%X, where a C global is defined" % addr)
        out.append(("D_%08X" % addr, addr, []))
        out.sort(key=lambda c: c[1])
    for lo, hi in spans:
        if hi in {c[1] for c in out}:
            continue
        label, covered = holder(hi)
        if label is None or not lo <= label[1] < hi:
            continue
        size = label_size(label[2])
        if size is not None and label[1] + size > hi:
            out.append(("D_%08X" % hi, hi, ["dlabel D_%08X" % hi, "    .space 0x%X" % (label[1] + size - hi)]))
        out.sort(key=lambda c: c[1])
    return out


SPACE_LINE = re.compile(r"^\s*(?:/\*.*?\*/\s*)?\.space\s+(0x[0-9A-Fa-f]+|\d+)\s*$")


def label_size(lines):
    """The size of a label of zeros (one .space, as label_data or splat writes it), or None (retail's
    data)."""
    sizes = [int(m.group(1), 0) for m in map(SPACE_LINE.match, lines) if m]
    return sizes[0] if len(sizes) == 1 and not any(l.startswith(RETAIL_DATA) for l in lines) else None


def replaced_functions(flow):
    """The retail functions of the files the flow leaves out (Flow.replaced)."""
    wholes = layout_tables.whole_files()
    spans = [(w["text"], w["end"]) for w in (wholes[str(src.relative_to(ROOT))] for src in flow.replaced())]
    return {n for n, (addr, _, _) in layout_tables.functions().items() if any(lo <= addr < hi for lo, hi in spans)}


def held_data(chunks, kind, flow, own, named):
    """The labels of retail's data with each that holds more than zeros settled: left out where a
    file of src/asm/ defines it (own), or where nothing the build links names an address in it
    (named: the data of a file the build leaves out); else as the flow has it from a disc
    (Flow.retail_data), or as it is, which data_entries refuses."""
    ends = [c[1] for c in chunks[1:]] + [None]
    out = []
    for chunk, end in zip(chunks, ends):
        name, addr, lines = chunk
        if RETAIL_DATA + name in lines:
            if name in own or not any(addr <= a and (end is None or a < end) for a in named):
                continue
            chunk = (name, addr, flow.retail_data(kind, name) or lines)
        out.append(chunk)
    return out


def data_entries(data_placed, script, kind, flow, own=(), named=()):
    """The linker-script lines for .rodata, .data or .bss with the C globals placed, the run
    sources, and the labels a C global covers ({name: retail address}). The kind's first entry
    starts on SECTION_ALIGN, where retail's output section of that kind starts. The labels and
    the runs between the C's globals come from the flow (Flow.data). own: the names src/asm/
    defines; named: the addresses the objects name (held_data)."""
    header, chunks = flow.data(kind)
    placed = {d[0] for d in data_placed}
    chunks = held_data(chunks, kind, flow, own, placed | set(named))
    ends = [r[3] for r in layout_tables.regions() if r[0] == "data" and r[1] == kind]
    plan, covered = data_plan(chunks, data_placed, ends[0] if ends else None)
    data_dir = flow.out / kind
    entries, runs = ["        . = ALIGN(%d);" % SECTION_ALIGN], []
    for what, item in plan:
        if what == "c":
            entries += script.place(item[0], item[2], item[3])
            continue
        start = item[0][1]
        path = data_dir / ("run_%08X.s" % start)
        first = list(item[0][2])
        while first and ALIGN.match(first[0]):
            first.pop(0)  # its own alignment: the run's section is given it (run_align)
        body = first + [l for _, _, ls in item[1:] for l in ls]
        held = [l.split(None, 1)[1] for l in body if l.startswith(RETAIL_DATA)]
        if held:
            raise LayoutError("the build would take %s from the disassembly: it holds retail's data "
                              "(matching/layout/us/labels.tsv), which a C global must define" % held[0])
        write_if_changed(path, "\n".join(header + body) + "\n")
        runs.append(path)
        entries += script.place(start, flow.rel(path).with_suffix(".s.o"), "." + kind)
    for stale in data_dir.glob("run_*.s"):
        if stale not in runs:
            stale.unlink()
    return entries, runs, covered


def write_if_changed(path, text):
    if not path.exists() or path.read_text() != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)


# Retail's data output sections (.rodata, .data, .gcc_except_table, .sbss, .bss and .stack) all
# start on 128 bytes, as the original linker script aligned them (retail's section headers).
SECTION_ALIGN = 128
RUN_KINDS = ("text", "data", "rodata", "bss")


def run_align(start, section):
    """The alignment a run of the disassembly is given (matching/tools/build.py assembles it after the
    script is written): 8 or 4 for code; for data, the largest power of two its start has, up to
    SECTION_ALIGN. data_plan starts a new run at every label whose address is aligned further, so
    that a buffer anywhere in a run keeps the alignment retail gave it however the build moved
    what is before it."""
    if section == ".text":
        return 8 if start % 8 == 0 else 4
    return min(start & -start, SECTION_ALIGN) if start else SECTION_ALIGN


def link_aligns(flow):
    """{(object as the script names it, section): alignment} of the flow's sections that start
    further on than their object asks (Flow.link_aligns)."""
    return {(str(flow.rel(flow.object_of(ROOT / src))), section): align
            for src, section, align in flow.link_aligns()}


class Script:
    """The input sections of the script in order, each preceded by its alignment and an anchor
    symbol, __layout_XXXXXXXX, that names where retail has it (for relative names)."""

    def __init__(self, flow):
        self.flow = flow
        self.anchors = []
        self.aligns = link_aligns(flow)
        self.objects = {}
        self.run_dirs = tuple("%s/" % flow.rel(flow.out / kind) for kind in RUN_KINDS)

    def align_of(self, path, section, start):
        if path.startswith(self.run_dirs):
            return run_align(start, section)
        if path not in self.objects:
            self.objects[path] = elf.Elf((self.flow.base / path).read_bytes())
        sec = self.objects[path].section(section)
        own = max(1, sec["align"]) if sec else 1
        return max(own, self.aligns.get((path, section), 1))

    def place(self, start, path, section):
        """The lines that place an input section: aligned on its address (ALIGN(n) is the absolute
        address's; ALIGN(., n) would align the offset in its output section), the anchor, the section."""
        path = str(path)
        name = "__layout_%08X" % start
        self.anchors.append((start, name))
        return ["        . = ALIGN(%d);" % self.align_of(path, section, start),
                "        %s = .;" % name,
                "        %s(%s);" % (path, section)]


# How far past the image an address may lie and still belong to it (the stack above it), and the
# alignment the original script gave it there.
PAST_IMAGE = 0x100000
ADDRESS_NAME = re.compile(r"^(?:func|D|jtbl)_([0-9A-F]{8})(?:__|$)")


def defined_symbols(paths):
    """{name: (section, size)} of the objects' global definitions; common symbols as "common"."""
    out = {}
    for path in paths:
        obj = elf.Elf(Path(path).read_bytes())
        for s in obj.symbols:
            if s["name"] and s["bind"] in (1, 2) and s["shndx"] != elf.SHN_UNDEF and s["shndx"] != 0xFFF1:
                out[s["name"]] = ("common", 0) if s["shndx"] == SHN_COMMON else \
                    (obj.sections[s["shndx"]]["name"], s["size"])
    return out


class Relocator:
    """Turns a retail address into an expression the link evaluates: the function or global whose
    retail range holds it, else the nearest anchor before it; an address just past the image
    follows the image's end, on the 128 bytes the stack starts on."""

    def __init__(self, defined, anchors, image_end):
        functions = {a: s for a, s, _ in layout_tables.functions().values()}
        spans = []
        for name, (section, size) in defined.items():
            m = ADDRESS_NAME.match(name)
            if not m or section == "common":
                continue
            addr = int(m.group(1), 16)
            size = functions.get(addr, size) if name.startswith("func_") else size
            if size:
                spans.append((addr, addr + size, name))
        self.spans = sorted(spans)
        self.span_starts = [s[0] for s in self.spans]
        # reach[i]: the furthest end of spans[:i + 1], below which no span up to i holds an address
        self.reach = list(itertools.accumulate((s[1] for s in self.spans), max))
        self.anchors = sorted(anchors)
        self.anchor_starts = [a[0] for a in self.anchors]
        self.image_end = image_end
        self.past = (image_end + SECTION_ALIGN - 1) & -SECTION_ALIGN

    def holder(self, addr):
        """The span that holds addr, the last in order of those that do (they may nest), or None."""
        i = bisect.bisect_right(self.span_starts, addr) - 1
        while i >= 0 and self.reach[i] > addr:
            if self.spans[i][1] > addr:
                return self.spans[i]
            i -= 1
        return None

    def expression(self, addr):
        if addr < 0x100000 or addr >= self.image_end + PAST_IMAGE:
            return "0x%X" % addr  # a hardware register, the scratchpad, a constant
        if addr >= self.image_end:
            return "ALIGN(__layout_image_end, %d) + 0x%X" % (SECTION_ALIGN, addr - self.past)
        span = self.holder(addr)
        if span:
            start, _, name = span
        else:
            i = bisect.bisect_right(self.anchor_starts, addr) - 1
            if i < 0:
                raise LayoutError("no anchor before 0x%08X" % addr)
            start, name = self.anchors[i]
        return name if addr == start else "%s + 0x%X" % (name, addr - start)


ASSIGNMENT = re.compile(r"^(\S+)\s*=\s*0x([0-9A-Fa-f]+);$")


# The first line of a label label_data cannot write: retail's data that is not zeros.
RETAIL_DATA = "# retail's data "
SECTION_FLAGS = {"rodata": "a", "data": "wa", "bss": "wa"}


def label_data(kind):
    """The labels of retail's .rodata, .data or .bss from matching/layout/us/labels.tsv, as splat's listing
    would give them: the header lines and [(label, address, its lines)], each label as zeros of
    its size (.space) after the .align the disassembly gives it; a label that holds anything else
    gets a line saying so in place of its data, which data_entries refuses to write."""
    header = ['.include "macro.inc"', '.section .%s, "%s"' % (kind, SECTION_FLAGS[kind])]
    chunks = []
    for name, addr, align, size in layout_tables.labels(kind):
        lines = [".align %d" % (align.bit_length() - 1)] if align > 1 else []
        lines += ["dlabel %s" % name, "    .space 0x%X" % size] if size is not None else [RETAIL_DATA + name]
        chunks.append((name, addr, lines))
    return header, chunks


ABSOLUTE = re.compile(r"^(D_[0-9A-Fa-f]+)\s*=\s*0x([0-9A-Fa-f]+);", re.M)


def absolute_aliases(syms_text):
    """{8-digit name: splat's name} for the data symbols splat pins to an address outside the executable.

    The disassembly knows D_FA0; C spells it D_00000FA0.
    """
    out = {}
    for m in ABSOLUTE.finditer(syms_text):
        long = "D_%08X" % int(m.group(2), 16)
        if long != m.group(1):
            out[long] = m.group(1)
    return out


ALIGN = re.compile(r"^\s*\.align\s+(\d+)", re.M)


def run_alignment(lines):
    """The alignment, in bytes, that a run's section is given by its .align directives (4 for none)."""
    bits = [int(m.group(1)) for m in ALIGN.finditer("\n".join(lines))]
    return max([4] + [1 << b for b in bits])


def checksum_word(word):
    """The script's name for where a checksum word lands."""
    return "__layout_checksum_%08X" % word


def layout(ld_script, objects, flow, vutext=None):
    """Write the runs and the linker script with the C placed. Returns (script, run sources,
    functions placed, globals placed). ld_script: the skeleton (the build's matching/layout/us/script.ld,
    or splat's script for the matching build); the script goes to the flow's output folder. Code
    only comes from the disassembly where the flow takes it (Flow.from_disc). vutext: the build's
    own .vutext (matching/tools/build.py assemble_vutext): (its object, {address name it defines: kind}),
    placed where splat's binary of the section was."""
    placed, aliases, data_placed, texts, extras = placements(objects, flow)
    aliases.update(absolute_aliases(flow.splat_names(ld_script, "data")))
    functions = layout_tables.functions()
    order = sorted(functions.items(), key=lambda kv: kv[1][0])
    text_starts = [t[0] for t in texts]
    header, chunks = flow.text()
    text_dir = flow.out / "text"
    # Every entry follows the one before it, on its own alignment; the linker fills the gap with
    # zeros, which is retail's padding (nop).
    script = Script(flow)
    entries, runs, run = [], [], []

    def emit(names):
        start = functions[names[0]][0]
        if not flow.from_disc:
            raise LayoutError("the build would take code from the disassembly (from 0x%X): "
                              "every function must come from a file of src/" % start)
        body = header + [l for name in names for l in chunks[name]]
        need = run_alignment(body)
        if start % need:
            if len(names) > 1:
                # A later .align directive would round the whole section up: give the first
                # function a section of its own, which asks for no more than its address has.
                emit(names[:1])
                emit(names[1:])
                return
            raise LayoutError("a run of disassembly would start at 0x%X, which is not %d-byte aligned, "
                              "as its .align directives need" % (start, need))
        path = text_dir / ("run_%08X.s" % start)
        write_if_changed(path, "\n".join(body) + "\n")
        runs.append(path)
        entries.extend(script.place(start, flow.rel(path).with_suffix(".s.o"), ".text"))

    def flush():
        if not run:
            return
        emit(list(run))
        run.clear()

    # A whole file's .text goes in one piece where its range starts; its functions, edited or
    # not, are the file's own. Retail functions outside every file are runs of disassembly.
    done = set()
    replaced = replaced_functions(flow)
    for name, (addr, size, kind) in order:
        if name in replaced:
            continue
        i = bisect.bisect_right(text_starts, addr) - 1
        if i >= 0 and addr < texts[i][1]:
            flush()
            if i not in done:
                done.add(i)
                entries.extend(script.place(texts[i][0], texts[i][2], ".text"))
            continue
        run.append(name)
    flush()
    for stale in text_dir.glob("run_*.s"):
        if stale not in runs:
            stale.unlink()

    text = ld_script.read_text()
    # Only .text keeps an address, the program's base; the others follow it (splat gives each
    # output section its retail address). Each starts with an anchor at that address, for the
    # names inside it (the VU microprograms of .vutext follow .text wherever it ends).
    def unpin(m):
        addr = int(m.group(2), 16)
        script.anchors.append((addr, "__layout_section_%08X" % addr))
        return ("%s :%s\n    {\n        FILL(0x00000000);\n        __layout_section_%08X = .;"
                % (m.group(1), m.group(3), addr))
    section = re.compile(r"^(    \.(?!text\b)\w+) 0x([0-9A-Fa-f]+) :(.*)\n    \{\n        FILL\(0x00000000\);$", re.M)
    text = section.sub(unpin, text)
    # The program header loads one segment: each loaded section's place in the file follows its
    # address (splat adds up sizes, which leaves out the gap an output section's own alignment
    # makes), and the section headers retail has at the end go after the last.
    text = re.sub(r"AT\((vutext|main)_ROM_START\)", r"AT(ADDR(.\1) - ADDR(.text) + text_ROM_START)", text)
    text = text.replace("AT(elf_tail_ROM_START)", "AT(MAX(elf_tail_ROM_START, LOADADDR(.main) + SIZEOF(.main)))")
    marker = re.compile(r"^\s*%s\((\.[a-z]+)\);$" % re.escape(skeleton_object("asm/%(key)s/text.s.o")), re.M)
    if not marker.search(text):
        raise LayoutError("%s has no text.s object to replace" % ld_script.relative_to(ROOT))
    text = marker.sub(lambda m: "\n".join(entries) if m.group(1) == ".text" else "", text)
    vu_names = {}
    if vutext:
        vu_obj, vu_names = vutext
        asset = skeleton_object(VUTEXT_ASSET)
        if asset not in text:
            raise LayoutError("%s has no %s to replace" % (ld_script.relative_to(ROOT), asset))
        text = text.replace(asset, "%s(.vutext);" % vu_obj, 1)
        missing = sorted(n for n in address_names(objects) if vu_names.get(n) is None and vutext_address(n))
        if missing:
            raise LayoutError("the C refers to %s, which the VU section source does not export" % ", ".join(missing))
    # The names the script sets: (name, retail address or expression, PROVIDE or outright).
    assigns = []
    own = defined_symbols(objects[src] for src, _ in flow.hand_written())
    named = set(address_names(objects).values())
    for kind in ("rodata", "data", "bss"):
        mine = [d for d in data_placed if d[3].split(".")[1] == kind]
        if not mine:
            continue
        data_lines, data_runs, covered = data_entries(mine, script, kind, flow, own, named)
        dmarker = re.compile(r"^\s*%s\(\.%s\);$" % (re.escape(skeleton_object("asm/%%(key)s/data/%s.%s.s.o" % (kind, kind))), kind), re.M)
        if not dmarker.search(text):
            raise LayoutError("%s has no %s.%s.s object to replace" % (ld_script.relative_to(ROOT), kind, kind))
        text = dmarker.sub(lambda m: "\n".join(data_lines), text)
        runs += data_runs
        assigns += [(n, a, True) for n, a in sorted(covered.items())]
    tables = sorted(d for d in data_placed if d[3] == ".gcc_except_table")
    if tables:
        text, table_runs = except_entries(text, tables, script, flow)
        runs += table_runs
    # Sections retail has no place for (a file of our own, a kind of section a file did not have,
    # a common symbol of our own) go after the last of their kind.
    commons = common_symbols(objects)
    libcalls = layout_tables.libcalls()
    for path in objects.values():
        own = common_symbols({None: path}) - set(libcalls)
        if own:
            if own != common_symbols({None: path}):
                raise LayoutError("%s has common symbols both with and without a retail address (%s): give "
                                  "the new one an initializer" % (path.relative_to(ROOT), ", ".join(sorted(own))))
            note("%s has common symbols of its own (%s): they go after the last .bss"
                 % (path.relative_to(ROOT), ", ".join(sorted(own))))
            extras.append((str(flow.rel(path)), "COMMON"))
    kinds = {".text": "        . = ALIGN(., 16);\n        text_TEXT_END = .;",
             ".rodata": "        . = ALIGN(., 16);\n        main_RODATA_END = .;",
             ".data": "        . = ALIGN(., 16);\n        main_DATA_END = .;",
             ".bss": "        . = ALIGN(., 16);\n        main_BSS_END = .;",
             "COMMON": "        . = ALIGN(., 16);\n        main_BSS_END = .;"}
    for section, marker in kinds.items():
        if marker not in text:
            raise LayoutError("%s has no end of %s to mark" % (ld_script.relative_to(ROOT), section))
        lines = ["        %s(%s);" % (p, s) for p, s in extras if s == section]
        if section == ".data":
            lines.append("        __layout_load_end = .;")  # the end of what the program header loads
        if section == "COMMON":
            lines.append("        __layout_image_end = .;")
        if lines:
            text = text.replace(marker, "\n".join(lines) + "\n" + marker, 1)
    # The jump tables of the disassembly's data (the build's own data has none).
    assigns += [(n, a, True) for n, a in sorted(flow.case_labels(placed).items())]
    missing = sorted(commons - set(libcalls) - {n for p in objects.values()
                                                 for n in common_symbols({None: p})
                                                 if (str(flow.rel(p)), "COMMON") in extras})
    if missing:
        raise LayoutError("%s is a common symbol, which matching/layout/us/libcalls.tsv gives no address" % missing[0])
    # The game's checks of its own code (matching/layout/<version>/checksums.tsv): matching/tools/build.py computes
    # the words again after the link, so a changed build still passes them; for retail's source
    # they are retail's words.
    checksums = layout_tables.checksums()
    lengths = {length for _, length, _ in checksums}
    assigns += [(n, a, n not in commons) for n, a in sorted(libcalls.items())]
    # A global C names by its address that the disassembly has no label for (an address inside
    # another label): defined there, unless something else defines it.
    assigns += [(n, a, True) for n, a in sorted(address_names(objects).items())]
    # splat's names for what the disassembly reaches by address outside its labels (the stack,
    # constants), which the script defines too.
    for kind in ("data", "func"):
        for line in flow.splat_names(ld_script, kind).splitlines():
            m = ASSIGNMENT.match(line.strip())
            if m:
                assigns.append((m.group(1), int(m.group(2), 16), False))
    defined = defined_symbols(objects.values())
    relocator = Relocator(defined, script.anchors, flow.image_end())
    lines = []
    vu_range = vutext_range() if vutext else None
    for name, addr, provide in assigns:
        if provide and name in defined and defined[name][0] != "common":
            continue  # defined by its object: the PROVIDE would do nothing
        if not flow.from_disc and name in defined and defined[name][0] != "common":
            continue  # the build's own definition (src/asm/), not retail's address
        if name in vu_names or (aliases.get("D_%08X" % addr) == name and "D_%08X" % addr in vu_names):
            continue  # the build's .vutext defines it (splat's short name of one too)
        if name in lengths:
            continue  # set below, from where its checksum word lands
        if vu_range and vu_range[0] <= addr < vu_range[1]:
            raise LayoutError("%s is at 0x%X in retail's .vutext, which the build replaces" % (name, addr))
        value = relocator.expression(addr)
        lines.append(("PROVIDE(%s = %s);" if provide else "%s = %s;") % (name, value))
    for start, length, word in checksums:
        lines.append("%s = %s;" % (checksum_word(word), relocator.expression(word)))
        lines.append("%s = %s + 4 - 0x%X;" % (length, checksum_word(word), start))
    lines += ["PROVIDE(%s = %s);" % (a, b) for a, b in sorted(aliases.items()) if a not in vu_names]
    if not flow.from_disc:
        # What the build's program entry (src/asm/entry.cpp) clears and where it puts the main
        # thread's stack (matching/layout/<version>/program.tsv): from .sbss's start to the stack's end,
        # the stack (retail's size) starting on 128 bytes after the image.
        program = layout_tables.program()
        lines += ["_bss_start = %s;" % relocator.expression(program["bss_start"]),
                  "_stack = %s;" % relocator.expression(program["stack"]),
                  "_stack_size = 0x%X;" % program["stack_size"],
                  "_end = _stack + _stack_size;"]
    text += "\n" + "\n".join(lines) + "\n"
    out = flow.out / ("%s.ld" % versions.get(layout_tables.KEY)["boot"]["name"])
    write_if_changed(out, text)
    return out, runs, placed, data_placed


def skeleton_object(path):
    """How the skeleton of the version's script names one of splat's objects (build/<version>/...)."""
    return "build/%s/%s" % (layout_tables.KEY, path % {"key": layout_tables.KEY})


VUTEXT_ASSET = "assets/%(key)s/vutext.bin.o(.data);"


def vutext_range():
    """Retail's .vutext (matching/layout/us/layout.tsv): (start, end)."""
    return layout_tables.region("vutext")


def vutext_address(name):
    """Whether an address name is one of retail's .vutext: an address inside it, or a VU1
    microprogram entry the EE passes to MSCAL (tools/vu.py ENTRY_IMAGES)."""
    import vu
    m = ADDRESS_NAME.match(name)
    if not m or not name.startswith("D_"):
        return False
    addr = int(m.group(1), 16)
    start, end = vutext_range()
    return start <= addr < end or addr in {a for image, entries in vu.ENTRY_IMAGES.items()
                                             if image in ("vu1_group", "vu1_particle_outline") for a in entries}


EXCEPT_ASSET = "assets/%(key)s/gcc_except_table.bin.o(.data);"


def except_entries(text, tables, script, flow):
    """The linker script with the whole files' .gcc_except_table sections in place of splat's
    binary of that section (matching/layout/us/layout.tsv), with the flow's bytes between them in runs
    (Flow.except_run), the first on SECTION_ALIGN as retail's output section. Returns (script, run
    sources). The build's runs are zeros, and it ends with the section (the zeros after it align
    .sbss, which aligns itself)."""
    asset = skeleton_object(EXCEPT_ASSET)
    if asset not in text:
        raise LayoutError("the linker script has no %s to place .gcc_except_table in" % asset)
    start, end = layout_tables.region("gcc_except_table")
    size = flow.except_size(start, end)
    entries, runs, at = [". = ALIGN(%d);" % SECTION_ALIGN], [], start
    out_dir = flow.out / "data"

    def run_of(lo, hi):
        path = out_dir / ("except_%08X.s" % lo)
        out_dir.mkdir(parents=True, exist_ok=True)
        body = flow.except_run(lo, hi, start)
        write_if_changed(path, '.section .data, "wa"\n' + body)
        runs.append(path)
        entries.extend(script.place(lo, flow.rel(path).with_suffix(".s.o"), ".data"))

    for addr, length, obj, section, _ in tables:
        if addr < at or addr + length > start + size:
            raise LayoutError("%s's .gcc_except_table (0x%X, %d bytes) overlaps another or leaves the section"
                              % (obj, addr, length))
        if addr > at:
            run_of(at, addr)
        entries.extend(script.place(addr, obj, ".gcc_except_table"))
        at = addr + length
    if at < start + size:
        run_of(at, start + size)
    for stale in out_dir.glob("except_*.s"):
        if stale not in runs:
            stale.unlink()
    return text.replace(asset, "\n".join(e.strip() for e in entries), 1), runs


SHN_COMMON = 0xFFF2


def common_symbols(objects):
    """The common symbols the C objects define (a C++ class's type information, which GCC 2.95
    leaves to the linker as a common symbol). The linker script discards COMMON, so each is set to
    its retail address from matching/layout/us/libcalls.tsv, outright, as PROVIDE would not override it."""
    out = set()
    for path in objects.values():
        for sym in elf.Elf(path.read_bytes()).symbols:
            if sym["shndx"] == SHN_COMMON and sym["name"]:
                out.add(sym["name"])
    return out


def address_names(objects):
    """{D_XXXXXXXX: address} of every global the C objects refer to by its address name."""
    out = {}
    for path in objects.values():
        for sym in elf.Elf(path.read_bytes()).symbols:
            if sym["shndx"] == elf.SHN_UNDEF and ADDR_LABEL.match(sym["name"]):
                out[sym["name"]] = int(sym["name"][2:], 16)
    return out
