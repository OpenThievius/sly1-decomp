# SPDX-License-Identifier: CC0-1.0
"""Lay out the US build: the C of src/ and what is left of the disassembly, in retail's order.

tools/build.py calls this for the primary version. Every src/**/*.cpp is
compiled with its flags (tools/compile.py) into build/us/src/. Each file's
sections, and the runs of disassembly between them, go into splat's linker
script in retail's order, and the linker places them as the original link did:
each section where the one before it ends, rounded up to its own alignment.
No address is written into the script. The output sections follow one another
the same way, the data ones on 128 bytes as retail's section headers show; a
section that retail started further on than its object asks is listed with
its alignment in config/us/link_align.tsv. A name the script must define (a
label inside a function or a global, a runtime routine, a common symbol, an
address past the image such as the stack) is set relative to what holds it.
tools/verify.py's MATCH is what shows the result is retail.

Source that no longer has retail's shape links the same way: a whole file's
sections still go where its retail ones went in the order, whatever their
size, so what follows moves along; a file of our own, or a section a file did
not have, goes after the last of its kind. NOTES says where this happened.
"""

import bisect
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check  # noqa: E402
import compile as cc  # noqa: E402
import elf  # noqa: E402
import todo  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
WHOLE = todo.whole_files()
DATA_SECTIONS = (".data", ".rodata", ".bss", ".sdata", ".sbss", ".lit4", ".lit8")
DATA_NAME = re.compile(r"^\.(?:data|rodata)\.(D_[0-9A-F]{8})$")
ADDR_LABEL = re.compile(r"^D_[0-9A-F]{8}$")
ALIGN = re.compile(r"^\s*\.align\s+\d+\s*$")


class LayoutError(Exception):
    pass


def sources():
    return versions.sources()


CLEAN_DEFINES = ["-DSLY1_CLEAN"]


def compile_sources(jobs, clean=False, retail_asm=()):
    """{source: object path} for every src/ file, compiled where it changed. A file with code is
    compiled whole (as the original was); one with data only (config/us/files.tsv gives it no
    row) with -fdata-sections, so that each global is placed at its own label.

    clean: the clean build (docs/CLEAN_BUILD.md): the files compiled with SLY1_CLEAN, which leaves
    out the original assembly they include, into build/us/clean/, and src/clean/'s files, which
    define it, with them. retail_asm: shared files whose original assembly the clean build takes
    from the disassembly after all, in place of their src/clean/ file (to find which replacement
    a difference in behavior comes from)."""
    out = {}
    retail_asm = {(ROOT / f).resolve() for f in retail_asm}
    base = ROOT / "build" / "us" / ("clean" if clean else "")
    defines = CLEAN_DEFINES if clean else []
    headers = sorted((ROOT / "include").rglob("*.h"))

    def stale(obj, deps):
        return not obj.exists() or obj.stat().st_mtime < max(d.stat().st_mtime for d in deps if d.exists())

    def one(src):
        # A file whose original assembly the clean build takes after all: the matching build's object.
        mine, flags = (ROOT / "build" / "us", []) if src.resolve() in retail_asm else (base, defines)
        obj = mine / "src" / src.relative_to(ROOT / "src").with_suffix(".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        deps = [src, ROOT / "config" / "cflags.tsv"] + headers
        whole = str(src.relative_to(ROOT)) in WHOLE
        deps.append(ROOT / "config" / "us" / "files.tsv")
        if stale(obj, deps):
            try:
                cc.compile_file(src, obj, whole=whole, defines=flags)
                if not whole and any(s["name"] == ".text" and s["size"] for s in elf.Elf(obj.read_bytes()).sections):
                    # A file of our own (code, and no row): built as a whole file is, its globals
                    # under their own names and its constants its own.
                    cc.compile_file(src, obj, whole=True, defines=flags)
                elif not whole:
                    drop_frame_tables(obj)
            except cc.CompileError as e:
                raise LayoutError("%s does not compile:\n%s" % (src.relative_to(ROOT), e))
        return src, obj

    def one_clean(src):
        obj = base / "clean" / src.relative_to(ROOT / "src" / "clean").with_suffix(src.suffix + ".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        shared = versions.clean_shared(src)
        if stale(obj, [src, ROOT / "config" / "cflags.tsv"] + headers):
            try:
                if src.suffix == ".s":
                    import build
                    build.run([build.tool("as")] + build.AS_FLAGS + [str(src), "-o", str(obj)])
                else:
                    cc.compile_file(src, obj, source=shared, whole=True, defines=defines)
            except (cc.CompileError, RuntimeError) as e:
                raise LayoutError("%s does not build:\n%s" % (src.relative_to(ROOT), e))
        return src, obj

    # A file whose compiler is a Linux build the toolchain lacks (the math library's) stays
    # assembly: the Windows build of that release cannot give its functions, and the image
    # still matches with them taken from the disassembly.
    missing = {}
    for src in sources():
        release = cc.compiler_for(src)
        if release in cc.LINUX_COMPANION and cc.linux_cc1plus(release) is None:
            missing.setdefault(release, []).append(src)
    for release, srcs in missing.items():
        if clean:
            raise LayoutError("no Linux %s (docs/TOOLCHAIN.md): the clean build takes no code from the "
                              "disassembly, and %s need it" % (release, ", ".join(str(s.relative_to(ROOT)) for s in srcs)))
        print("note: no Linux %s (docs/TOOLCHAIN.md): %s stay assembly"
              % (release, ", ".join(str(s.relative_to(ROOT)) for s in srcs)))
    skipped = {s for srcs in missing.values() for s in srcs}

    with ThreadPoolExecutor(jobs) as pool:
        for src, obj in pool.map(one, [s for s in sources() if s not in skipped]):
            out[src] = obj
        if clean:
            for src, obj in pool.map(one_clean, [s for s in versions.clean_sources()
                                                 if versions.clean_shared(s).resolve() not in retail_asm]):
                out[src] = obj
    return out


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
# own), for tools/verify.py to print; the link goes ahead.
NOTES = []


def note(text):
    NOTES.append(text)


def placements(objects):
    """[(address, size, object, section, symbol)] of every C function that has a retail address,
    the aliases the link needs, the same list of every global a C file defines
    (.data.D_XXXXXXXX, -fdata-sections), each whole file's .text [(retail start, retail end,
    object)], and the sections that have no retail place [(object, section)]."""
    resolver = check.Resolver("us")
    functions = check.load_functions("us")
    starts = {a: n for n, (a, s, k) in functions.items()}
    placed, aliases, defined, data, texts, extras = [], {}, set(), [], [], []
    libcalls = check.load_libcalls("us")  # named by address in the script: no alias for them
    # The functions config/us/generated.tsv renames in the file that writes them out (a class's
    # methods under #pragma implementation): other files call them by the compiler's name.
    gen_path = ROOT / "config" / "us" / "generated.tsv"
    generated = {}
    if gen_path.exists():
        for line in gen_path.read_text().splitlines()[1:]:
            parts = line.split("\t")
            if len(parts) == 3 and not parts[1].endswith("*"):
                generated[parts[1]] = parts[2]
    for src, path in objects.items():
        obj = elf.Elf(path.read_bytes())
        rel = path.relative_to(ROOT)
        w = WHOLE.get(str(src.relative_to(ROOT)))
        code = [s for s in obj.sections if s["name"].startswith(".text") and s["size"]]
        if w is None and code:
            # A file of our own, not one of retail's: it goes after everything of each kind.
            note("%s is no file of config/us/files.tsv: its sections go after the last of their kind"
                 % src.relative_to(ROOT))
            extras += [(str(rel), s["name"]) for s in obj.sections
                       if s["name"] in (".text", ".rodata", ".data", ".bss") and s["size"]]
            w = {}
        elif w is not None:
            p, d, e = whole_placements(obj, w, rel, src, resolver, starts)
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
                base = check.base_name(sym["name"])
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


def whole_placements(obj, w, rel, src, resolver, starts):
    """The functions, data and extra sections of a whole file (config/us/files.tsv). Its .text goes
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
        addr = resolver.us_address(fname)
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


LABEL = re.compile(r"\.word\s+(\.L([0-9A-Fa-f]{8}))\b")


def case_labels(placed):
    """{.LXXXXXXXX: address} of the jump-table targets that fall inside a C function.

    The disassembly's tables name the labels of its own text; with that text replaced by C, the link
    gets them as absolute symbols at the same addresses.
    """
    spans = [(a, a + size) for a, size, *_ in placed]
    out = {}
    for path in (ROOT / "asm" / "us" / "data").glob("*.s"):
        for m in LABEL.finditer(path.read_text()):
            addr = int(m.group(2), 16)
            if any(lo <= addr < hi for lo, hi in spans):
                out[m.group(1)] = addr
    return out


def split_text(key):
    """The header lines of asm/<key>/text.s and {function: its lines}, in address order."""
    lines = (ROOT / "asm" / key / "text.s").read_text().splitlines()
    starts = [i for i, l in enumerate(lines) if l.startswith("nonmatching ")]
    if not starts:
        raise LayoutError("asm/%s/text.s has no functions" % key)

    def back(i):
        # A function's own preamble: the alignment and the comment just above it.
        while i > 0 and (lines[i - 1].startswith((".align", "/* Handwritten")) or not lines[i - 1].strip()):
            i -= 1
        return i

    cuts = [back(i) for i in starts]
    header = lines[:cuts[0]]
    chunks = {}
    for n, cut in enumerate(cuts):
        name = lines[starts[n]].split()[1].rstrip(",")
        chunks[name] = lines[cut:cuts[n + 1] if n + 1 < len(cuts) else len(lines)]
    return header, chunks


def split_data(key, kind="data"):
    """The header lines of asm/<key>/data/<kind>.<kind>.s and [(label, address, its lines)] in order."""
    lines = (ROOT / "asm" / key / "data" / ("%s.%s.s" % (kind, kind))).read_text().splitlines()
    starts = [i for i, l in enumerate(lines) if l.startswith("nonmatching ")]
    if not starts:
        raise LayoutError("asm/%s/data/%s.%s.s has no labels" % (key, kind, kind))
    header = lines[:starts[0]]
    chunks = []
    for n, i in enumerate(starts):
        name = lines[i].split()[1].rstrip(",")  # D_XXXXXXXX, or a jump table's jtbl_XXXXXXXX
        chunks.append([name, int(name.rsplit("_", 1)[1], 16), lines[i:starts[n + 1] if n + 1 < len(starts) else len(lines)]])
    # An .align between two labels aligns the next one: it goes with it.
    for prev, nxt in zip(chunks, chunks[1:]):
        body = prev[2]
        while body and (not body[-1].strip() or ALIGN.match(body[-1])):
            line = body.pop()
            if line.strip():
                nxt[2].insert(0, line)
    return header, [tuple(c) for c in chunks]


def aligned(lines):
    """True if a chunk starts with an .align: its run starts with it, placed at its address."""
    return bool(lines) and bool(ALIGN.match(lines[0]))


# The alignment of each C global's section, by address (filled by placements()).
ALIGNS = {}


def data_plan(chunks, data_placed, section_end=None):
    """The order of .data: [("run", [(label, address, lines)]) or ("c", placement)], and the labels
    a C global covers. A global starts at a label and ends where a later one starts, or where the
    section ends (section_end: the last label runs on through the zeros before the next section)."""
    at = {d[0]: d for d in data_placed}
    missing = sorted(set(at) - {a for _, a, _ in chunks})
    if missing:
        raise LayoutError("no label of .data starts at 0x%X, where a C global is defined" % missing[0])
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
        elif plan and plan[-1][0] == "run" and not aligned(lines):
            plan[-1][1].append((name, addr, lines))
        else:
            plan.append(("run", [(name, addr, lines)]))
    return plan, covered


def data_entries(data_placed, script, kind="data", clean=False):
    """The linker-script lines for .rodata, .data or .bss with the C globals placed, the run
    sources, and the labels a C global covers ({name: retail address}). The kind's first entry
    starts on SECTION_ALIGN, where retail's output section of that kind starts. clean: the labels
    come from config/us/clean/labels.tsv, and a run may hold only zeros (clean_data)."""
    header, chunks = clean_data(kind) if clean else split_data("us", kind)
    ends = [r[3] for r in todo.layout("us") if r[0] == "data" and r[1] == kind]
    plan, covered = data_plan(chunks, data_placed, ends[0] if ends else None)
    data_dir = ROOT / "build" / "us" / ("clean/" + kind if clean else kind)
    entries, runs = ["        . = ALIGN(., %d);" % SECTION_ALIGN], []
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
            raise LayoutError("the clean build would take %s from the disassembly: it holds retail's data "
                              "(config/us/clean/labels.tsv), which a C global must define" % held[0])
        write_if_changed(path, "\n".join(header + body) + "\n")
        runs.append(path)
        entries += script.place(start, path.relative_to(ROOT).with_suffix(".s.o"), "." + kind)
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
LINK_ALIGN = ROOT / "config" / "us" / "link_align.tsv"
RUN_DIRS = tuple("build/us/%s%s/" % (c, d) for c in ("", "clean/") for d in ("text", "data", "rodata", "bss"))


def run_align(start, section):
    """The alignment a run of the disassembly is given (tools/build.py assembles it after the
    script is written): 8 or 4 for code, as much of 8 as its start has for data."""
    if section == ".text":
        return 8 if start % 8 == 0 else 4
    return next(a for a in (8, 4, 2, 1) if start % a == 0)


def link_aligns():
    """{(object, section): alignment} from config/us/link_align.tsv."""
    out = {}
    for line in LINK_ALIGN.read_text().splitlines()[1:]:
        src, section, align = line.split("\t")[:3]
        out[("build/us/" + str(Path(src).with_suffix(".o")), section)] = int(align)
    return out


class Script:
    """The input sections of the script in order, each preceded by its alignment and an anchor
    symbol, __layout_XXXXXXXX, that names where retail has it (for relative names)."""

    def __init__(self):
        self.anchors = []
        self.aligns = link_aligns()
        self.objects = {}

    def align_of(self, path, section, start):
        if path.startswith(RUN_DIRS):
            return run_align(start, section)
        if path not in self.objects:
            self.objects[path] = elf.Elf((ROOT / path).read_bytes())
        sec = self.objects[path].section(section)
        own = max(1, sec["align"]) if sec else 1
        return max(own, self.aligns.get((path, section), 1))

    def place(self, start, path, section):
        path = str(path)
        name = "__layout_%08X" % start
        self.anchors.append((start, name))
        return ["        . = ALIGN(., %d);" % self.align_of(path, section, start),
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
        functions = {a: s for a, s, _ in check.load_functions("us").values()}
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
        self.anchors = sorted(anchors)
        self.image_end = image_end
        self.past = (image_end + SECTION_ALIGN - 1) & -SECTION_ALIGN

    def expression(self, addr):
        if addr < 0x100000 or addr >= self.image_end + PAST_IMAGE:
            return "0x%X" % addr  # a hardware register, the scratchpad, a constant
        if addr >= self.image_end:
            return "ALIGN(__layout_image_end, %d) + 0x%X" % (SECTION_ALIGN, addr - self.past)
        inside = [s for s in self.spans if s[0] <= addr < s[1]]
        if inside:
            start, _, name = max(inside)
        else:
            before = [a for a in self.anchors if a[0] <= addr]
            if not before:
                raise LayoutError("no anchor before 0x%08X" % addr)
            start, name = before[-1]
        return name if addr == start else "%s + 0x%X" % (name, addr - start)


ASSIGNMENT = re.compile(r"^(\S+)\s*=\s*0x([0-9A-Fa-f]+);$")


SPACE = re.compile(r"^\s*(?:/\*.*?\*/\s*)?\.space\s+(0x[0-9A-Fa-f]+|\d+)\s*$")


def image_end(clean=False):
    """Where the disassembly's image ends: the end of the last label of .bss, which the image ends
    with (the names past it, the stack and the heap, are placed from there)."""
    if clean:
        import clean_layout
        name, addr, _, size = clean_layout.labels("bss")[-1]
        return addr + size
    _, chunks = split_data("us", "bss")
    _, addr, lines = chunks[-1]
    sizes = [int(m.group(1), 0) for m in map(SPACE.match, lines) if m]
    if not sizes:
        raise LayoutError("the last label of .bss (0x%X) has no size" % addr)
    return addr + sum(sizes)


# The first line of a label clean_data cannot write: retail's data that is not zeros.
RETAIL_DATA = "# retail's data "
SECTION_FLAGS = {"rodata": "a", "data": "wa", "bss": "wa"}


def clean_data(kind):
    """split_data for the clean build, from config/us/clean/labels.tsv: each label as zeros of its
    size (.space), after the .align the disassembly gives it; a label that holds anything else
    gets a line saying so in place of its data, which data_entries refuses to write."""
    import clean_layout
    header = ['.include "macro.inc"', '.section .%s, "%s"' % (kind, SECTION_FLAGS[kind])]
    chunks = []
    for name, addr, align, size in clean_layout.labels(kind):
        lines = [".align %d" % (align.bit_length() - 1)] if align > 1 else []
        lines += ["dlabel %s" % name, "    .space 0x%X" % size] if size is not None else [RETAIL_DATA + name]
        chunks.append((name, addr, lines))
    return header, chunks


def splat_names(ld_script, kind, clean=False):
    """The names splat gives addresses outside its labels, in its own form (`NAME = 0xVALUE;`):
    kind "data" (undefined_syms_auto.txt) or "func" (undefined_funcs_auto.txt), from beside the
    script, or for the clean build from config/us/clean/symbols.tsv."""
    if clean:
        import clean_layout
        return clean_layout.symbols_text(kind)
    path = ld_script.with_name("undefined_syms_auto.txt" if kind == "data" else "undefined_funcs_auto.txt")
    return path.read_text() if path.exists() else ""


ABSOLUTE = re.compile(r"^(D_[0-9A-Fa-f]+)\s*=\s*0x([0-9A-Fa-f]+);", re.M)


def absolute_aliases(syms_text):
    """{8-digit name: splat's name} for the data symbols splat pins to an address outside the executable.

    The disassembly knows D_FA0; C, like tools/check.py, spells it D_00000FA0.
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


# The game's checks of its own code, CRC-32 each (the render thread at start, the movie player, a
# placed object and a per-frame pass): (first address, the name whose address is the range's
# length, the retail address of the word that ends the range and brings its CRC to zero). The
# words sit together at the end of g_colliderBoundsStartMax. tools/build.py computes them again
# after the link, so a changed build still passes the checks; for retail's source they are
# retail's words.
CHECKSUMS = [
    (0x100000, "D_00148D74", 0x248D70),
    (0x100010, "D_00148D68", 0x248D74),
    (0x100018, "D_00148D64", 0x248D78),
    (0x100004, "D_00148D7C", 0x248D7C),
]


def checksum_word(word):
    """The script's name for where a checksum word lands."""
    return "__layout_checksum_%08X" % word


def layout(ld_script, objects, out_dir=None, clean=False, vutext=None):
    """Write the runs of disassembly and the linker script with the C placed. Returns (script,
    run sources, functions placed, globals placed). out_dir: where the script goes (the splat
    script's folder by default). clean: the clean build, which may take no code from the
    disassembly, and whose objects define what splat's lists name by address; it reads retail's
    layout from config/us/clean/ (tools/clean_layout.py), ld_script being its script.ld, and
    needs nothing of splat's output. vutext: the clean build's own .vutext (tools/build.py
    clean_vutext): (its object, {address name it defines: kind}), placed where splat's binary of
    the section was."""
    placed, aliases, data_placed, texts, extras = placements(objects)
    aliases.update(absolute_aliases(splat_names(ld_script, "data", clean)))
    functions = check.load_functions("us")
    order = sorted(functions.items(), key=lambda kv: kv[1][0])
    text_starts = [t[0] for t in texts]
    header, chunks = ([], {}) if clean else split_text("us")
    text_dir = ROOT / "build" / "us" / "text"
    # Every entry follows the one before it, on its own alignment; the linker fills the gap with
    # zeros, which is retail's padding (nop).
    script = Script()
    entries, runs, run = [], [], []

    def emit(names):
        start = functions[names[0]][0]
        if clean:
            raise LayoutError("the clean build would take code from the disassembly (from 0x%X): "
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
        entries.extend(script.place(start, path.relative_to(ROOT).with_suffix(".s.o"), ".text"))

    def flush():
        if not run:
            return
        emit(list(run))
        run.clear()

    # A whole file's .text goes in one piece where its range starts; its functions, edited or
    # not, are the file's own. Retail functions outside every file are runs of disassembly.
    done = set()
    for name, (addr, size, kind) in order:
        i = bisect.bisect_right(text_starts, addr) - 1
        if i >= 0 and addr < texts[i][1]:
            flush()
            if i not in done:
                done.add(i)
                entries.extend(script.place(texts[i][0], texts[i][2], ".text"))
            continue
        run.append(name)
    flush()
    for stale in [] if clean else text_dir.glob("run_*.s"):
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
    marker = re.compile(r"^\s*build/us/asm/us/text\.s\.o\((\.[a-z]+)\);$", re.M)
    if not marker.search(text):
        raise LayoutError("%s has no text.s object to replace" % ld_script.relative_to(ROOT))
    text = marker.sub(lambda m: "\n".join(entries) if m.group(1) == ".text" else "", text)
    vu_names = {}
    if vutext:
        vu_obj, vu_names = vutext
        if VUTEXT_ASSET not in text:
            raise LayoutError("%s has no %s to replace" % (ld_script.relative_to(ROOT), VUTEXT_ASSET))
        text = text.replace(VUTEXT_ASSET, "%s(.vutext);" % vu_obj, 1)
        missing = sorted(n for n in address_names(objects) if vu_names.get(n) is None and vutext_address(n))
        if missing:
            raise LayoutError("the C refers to %s, which the VU section source does not export" % ", ".join(missing))
    # The names the script sets: (name, retail address or expression, PROVIDE or outright).
    assigns = []
    for kind in ("rodata", "data", "bss"):
        mine = [d for d in data_placed if d[3].split(".")[1] == kind]
        if not mine:
            continue
        data_lines, data_runs, covered = data_entries(mine, script, kind, clean)
        dmarker = re.compile(r"^\s*build/us/asm/us/data/%s\.%s\.s\.o\(\.%s\);$" % (kind, kind, kind), re.M)
        if not dmarker.search(text):
            raise LayoutError("%s has no %s.%s.s object to replace" % (ld_script.relative_to(ROOT), kind, kind))
        text = dmarker.sub(lambda m: "\n".join(data_lines), text)
        runs += data_runs
        assigns += [(n, a, True) for n, a in sorted(covered.items())]
    tables = sorted(d for d in data_placed if d[3] == ".gcc_except_table")
    if tables:
        text, table_runs = except_entries(text, tables, script, clean)
        runs += table_runs
    # Sections retail has no place for (a file of our own, a kind of section a file did not have,
    # a common symbol of our own) go after the last of their kind.
    commons = common_symbols(objects)
    libcalls = check.load_libcalls("us")
    for path in objects.values():
        own = common_symbols({None: path}) - set(libcalls)
        if own:
            if own != common_symbols({None: path}):
                raise LayoutError("%s has common symbols both with and without a retail address (%s): give "
                                  "the new one an initializer" % (path.relative_to(ROOT), ", ".join(sorted(own))))
            note("%s has common symbols of its own (%s): they go after the last .bss"
                 % (path.relative_to(ROOT), ", ".join(sorted(own))))
            extras.append((str(path.relative_to(ROOT)), "COMMON"))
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
    if not clean:  # the jump tables of the disassembly's data, which the clean build has none of
        assigns += [(n, a, True) for n, a in sorted(case_labels(placed).items())]
    missing = sorted(commons - set(libcalls) - {n for p in objects.values()
                                                 for n in common_symbols({None: p})
                                                 if (str(p.relative_to(ROOT)), "COMMON") in extras})
    if missing:
        raise LayoutError("%s is a common symbol, which config/us/libcalls.tsv gives no address" % missing[0])
    lengths = {length for _, length, _ in CHECKSUMS}
    assigns += [(n, a, n not in commons) for n, a in sorted(libcalls.items())]
    # A global C names by its address that the disassembly has no label for (an address inside
    # another label): defined there, unless something else defines it.
    assigns += [(n, a, True) for n, a in sorted(address_names(objects).items())]
    # splat's names for what the disassembly reaches by address outside its labels (the stack,
    # constants), which the script defines too.
    for kind in ("data", "func"):
        for line in splat_names(ld_script, kind, clean).splitlines():
            m = ASSIGNMENT.match(line.strip())
            if m:
                assigns.append((m.group(1), int(m.group(2), 16), False))
    defined = defined_symbols(objects.values())
    relocator = Relocator(defined, script.anchors, image_end(clean))
    lines = []
    vu_range = vutext_range() if vutext else None
    for name, addr, provide in assigns:
        if provide and name in defined and defined[name][0] != "common":
            continue  # defined by its object: the PROVIDE would do nothing
        if clean and name in defined and defined[name][0] != "common":
            continue  # the clean build's own definition (src/clean/), not retail's address
        if name in vu_names or (aliases.get("D_%08X" % addr) == name and "D_%08X" % addr in vu_names):
            continue  # the clean build's .vutext defines it (splat's short name of one too)
        if name in lengths:
            continue  # set below, from where its checksum word lands
        if vu_range and vu_range[0] <= addr < vu_range[1]:
            raise LayoutError("%s is at 0x%X in retail's .vutext, which the clean build replaces" % (name, addr))
        value = relocator.expression(addr)
        lines.append(("PROVIDE(%s = %s);" if provide else "%s = %s;") % (name, value))
    for start, length, word in CHECKSUMS:
        lines.append("%s = %s;" % (checksum_word(word), relocator.expression(word)))
        lines.append("%s = %s + 4 - 0x%X;" % (length, checksum_word(word), start))
    lines += ["PROVIDE(%s = %s);" % (a, b) for a, b in sorted(aliases.items()) if a not in vu_names]
    if clean:
        # What the clean build's program entry (src/clean/main/entry.cpp) clears and where it puts
        # the main thread's stack: from .sbss's start (retail 0x27B300) to the stack's end, the
        # stack (0x20000 bytes, retail's size) starting on 128 bytes after the image.
        lines += ["_bss_start = %s;" % relocator.expression(CLEAN_BSS_START),
                  "_stack = %s;" % relocator.expression(CLEAN_STACK),
                  "_stack_size = 0x%X;" % CLEAN_STACK_SIZE,
                  "_end = _stack + _stack_size;"]
    text += "\n" + "\n".join(lines) + "\n"
    out = (out_dir or ld_script.parent) / ("%s.ld" % versions.get("us")["boot"]["name"])
    write_if_changed(out, text)
    return out, runs, placed, data_placed


# Retail's program entry clears from .sbss's start through the main thread's stack, which follows
# the image on 128 bytes (.stack in retail's section headers).
CLEAN_BSS_START, CLEAN_STACK, CLEAN_STACK_SIZE = 0x27B300, 0x62C700, 0x20000


VUTEXT_ASSET = "build/us/assets/us/vutext.bin.o(.data);"


def vutext_range():
    """Retail's .vutext (config/us/layout.tsv): (start, end)."""
    row = next(r for r in todo.layout("us") if r[1] == "vutext")
    return row[2], row[3]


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
                                             if image in ("vu1_group", "vu1_alternate") for a in entries}


EXCEPT_ASSET = "build/us/assets/us/gcc_except_table.bin.o(.data);"


def except_entries(text, tables, script, clean=False):
    """The linker script with the whole files' .gcc_except_table sections in place of splat's
    binary of that section (config/us/layout.tsv), whose other bytes stay, cut into runs between
    them, the first on SECTION_ALIGN as retail's output section. Returns (script, run sources).
    clean: the clean build, which takes nothing from the binary: its runs are zeros (retail's are
    the padding after the tables) and it ends with the section (the zeros after it align .sbss,
    which aligns itself)."""
    if EXCEPT_ASSET not in text:
        raise LayoutError("the linker script has no %s to place .gcc_except_table in" % EXCEPT_ASSET)
    row = next(r for r in todo.layout("us") if r[1] == "gcc_except_table")
    start = row[2]
    asset = ROOT / "assets" / "us" / "gcc_except_table.bin"
    size = row[3] - start if clean else asset.stat().st_size
    entries, runs, at = [". = ALIGN(., %d);" % SECTION_ALIGN], [], start
    out_dir = ROOT / "build" / "us" / ("clean/data" if clean else "data")

    def run_of(lo, hi):
        path = out_dir / ("except_%08X.s" % lo)
        out_dir.mkdir(parents=True, exist_ok=True)
        body = (".space 0x%X\n" % (hi - lo)) if clean else ('.incbin "%s", 0x%X, 0x%X\n' % (asset, lo - start, hi - lo))
        write_if_changed(path, '.section .data, "wa"\n' + body)
        runs.append(path)
        entries.extend(script.place(lo, path.relative_to(ROOT).with_suffix(".s.o"), ".data"))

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
    return text.replace(EXCEPT_ASSET, "\n".join(e.strip() for e in entries), 1), runs


SHN_COMMON = 0xFFF2


def common_symbols(objects):
    """The common symbols the C objects define (a C++ class's type information, which GCC 2.95
    leaves to the linker as a common symbol). The linker script discards COMMON, so each is set to
    its retail address from config/us/libcalls.tsv, outright, as PROVIDE would not override it."""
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
