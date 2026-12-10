# SPDX-License-Identifier: CC0-1.0
"""Rebuild a version's retail executable from the disassembly of your disc and the C.

    python3 matching/tools/rebuild.py [--version us] [-j N]
    python3 matching/tools/rebuild.py --game --retail-asm src/sdk/pad.c [--retail-asm ...]

Assembles every .s splat wrote under matching/asm/<version>/, turns splat's
binary units into objects, compiles the files of src/ that changed (for PAL,
its unit of each, tools/version_units.py), with SLY1_MATCHING=<version>
(include/asm_func.h: the original assembly at its place in each whole file,
from the version's disassembly), and links them in retail's order with what is
left of the disassembly (tools/c_layout.py). Edited source builds too, as the
build of the game does. It ends with `built: matching/build/us/SCUS_971.98`. Whether that is retail's
executable is matching/tools/verify.py's question; it runs this first. Needs
matching/tools/setup_asm.py run first, and GNU binutils for mips
(MIPS_PREFIX, default mips-linux-gnu-).

--game builds the game (tools/build.py) with the original assembly of the
shared files given with --retail-asm taken from the disassembly, in place of
their files of src/asm/, into matching/build/game/SCUS_971.98: to find which
hand-written replacement a difference in behavior comes from
(docs/BUILDING.md).
"""

import argparse
import os
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import asm_func  # noqa: E402
import build  # noqa: E402
import c_layout  # noqa: E402
import elf as elf_file  # noqa: E402
import layout_tables  # noqa: E402
import versions  # noqa: E402

ROOT = paths.ROOT
LABEL = re.compile(r"\.word\s+(\.L([0-9A-Fa-f]{8}))\b")
SPACE = re.compile(r"^\s*(?:/\*.*?\*/\s*)?\.space\s+(0x[0-9A-Fa-f]+|\d+)\s*$")


def split_text(key):
    """The header lines of matching/asm/<key>/text.s and {function: its lines}, in address order."""
    lines = (paths.ASM / key / "text.s").read_text().splitlines()
    starts = [i for i, l in enumerate(lines) if l.startswith("nonmatching ")]
    if not starts:
        raise c_layout.LayoutError("matching/asm/%s/text.s has no functions" % key)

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
    """The header lines of matching/asm/<key>/data/<kind>.<kind>.s and [(label, address, its lines)]
    in order."""
    lines = (paths.ASM / key / "data" / ("%s.%s.s" % (kind, kind))).read_text().splitlines()
    starts = [i for i, l in enumerate(lines) if l.startswith("nonmatching ")]
    if not starts:
        raise c_layout.LayoutError("matching/asm/%s/data/%s.%s.s has no labels" % (key, kind, kind))
    header = lines[:starts[0]]
    chunks = []
    for n, i in enumerate(starts):
        name = lines[i].split()[1].rstrip(",")  # D_XXXXXXXX, or a jump table's jtbl_XXXXXXXX
        chunks.append([name, int(name.rsplit("_", 1)[1], 16), lines[i:starts[n + 1] if n + 1 < len(starts) else len(lines)]])
    # An .align between two labels aligns the next one: it goes with it.
    for prev, nxt in zip(chunks, chunks[1:]):
        body = prev[2]
        while body and (not body[-1].strip() or c_layout.ALIGN.match(body[-1])):
            line = body.pop()
            if line.strip():
                nxt[2].insert(0, line)
    return header, [tuple(c) for c in chunks]


def case_labels(placed, data_dir=None):
    """{.LXXXXXXXX: address} of the jump-table targets that fall inside a C function.

    The disassembly's tables name the labels of its own text; with that text replaced by C, the link
    gets them as absolute symbols at the same addresses.
    """
    spans = [(a, a + size) for a, size, *_ in placed]
    out = {}
    for path in (data_dir or paths.ASM / "us" / "data").glob("*.s"):
        for m in LABEL.finditer(path.read_text()):
            addr = int(m.group(2), 16)
            if any(lo <= addr < hi for lo, hi in spans):
                out[m.group(1)] = addr
    return out


class FromDisc:
    """What the matching build's flows take from the disassembly of the version's disc (self.key):
    the original assembly, the code and data between the C, splat's names and binaries."""

    from_disc = True

    def hand_written(self):
        return []  # the original assembly comes from the disassembly

    def own_original_asm(self, src):
        return True

    def missing_compiler(self, release, srcs):
        # A file whose compiler is a Linux build the toolchain lacks (the math library's) stays
        # assembly: the Windows build of that release cannot give its functions, and the image
        # still matches with them taken from the disassembly.
        print("note: no Linux %s (docs/TOOLCHAIN.md): %s stay assembly"
              % (release, ", ".join(str(s.relative_to(ROOT)) for s in srcs)))

    def text(self):
        return split_text(self.key)

    def data(self, kind):
        return split_data(self.key, kind)

    def splat_names(self, ld_script, kind):
        """splat's own lists beside its script: undefined_syms_auto.txt ("data") or
        undefined_funcs_auto.txt ("func")."""
        path = ld_script.with_name("undefined_syms_auto.txt" if kind == "data" else "undefined_funcs_auto.txt")
        return path.read_text() if path.exists() else ""

    def image_end(self):
        _, chunks = split_data(self.key, "bss")
        _, addr, lines = chunks[-1]
        sizes = [int(m.group(1), 0) for m in map(SPACE.match, lines) if m]
        if not sizes:
            raise c_layout.LayoutError("the last label of .bss (0x%X) has no size" % addr)
        return addr + sum(sizes)

    def case_labels(self, placed):
        return case_labels(placed, paths.ASM / self.key / "data")

    def except_size(self, start, end):
        return (paths.ASSETS / self.key / "gcc_except_table.bin").stat().st_size

    def except_run(self, lo, hi, start):
        """splat's binary of the section, whose other bytes stay."""
        asset = paths.ASSETS / self.key / "gcc_except_table.bin"
        return '.incbin "%s", 0x%X, 0x%X\n' % (asset, lo - start, hi - lo)

    def link_aligns(self):
        """The sections retail starts further on than their object asks, with the alignment they
        had (matching/config/<version>/link_align.tsv, with the evidence for each)."""
        out = []
        for line in (paths.CONFIG / self.key / "link_align.tsv").read_text().splitlines()[1:]:
            src, section, align = line.split("\t")[:3]
            out.append((src, section, int(align)))
        return out


class Disassembly(FromDisc, c_layout.Flow):
    """The matching build's rebuild of the US executable: the C, compiled with SLY1_MATCHING, and
    what is left of the disassembly between it, in splat's linker script. Its paths are relative
    to matching/, as splat's are; it builds into matching/build/us/."""

    key = "us"

    def __init__(self):
        c_layout.Flow.__init__(self, paths.MATCHING, paths.BUILD / "us")

    def compile(self, src, obj, **kw):
        asm_func.compile_file(src, obj, **kw)


class VersionDisassembly(FromDisc, c_layout.VersionFlow):
    """The matching build's rebuild of another version's executable (PAL): the version's unit of
    each shared file and its own whole files, as the build of the game composes them
    (tools/c_layout.py VersionFlow), compiled with SLY1_MATCHING=<version> so that each assembly
    marker includes the version's own function from its disassembly; the linker's leftovers only
    the version has (matching/config/<version>/original_asm.tsv) get a marker where the version's
    own functions go (tools/version_units.py). The objects are renamed to the version's addresses,
    and linked with what is left of its disassembly in splat's script, into
    matching/build/<version>/."""

    def __init__(self, key):
        c_layout.VersionFlow.__init__(self, key)
        self.base, self.out = paths.MATCHING, paths.BUILD / key
        self._us_names = None
        table = paths.table(key, "original_asm.tsv")
        rows = [l.split("\t") for l in table.read_text().splitlines()[1:]] if table.exists() else []
        # {func_eu_XXXXXXXX: kind} of the original assembly only the version has
        self.only_asm = {"func_%s_%s" % (key, r[0][len("func_"):]): r[3] for r in rows}

    def deps(self, src):
        return super().deps(src) + [paths.ASM / self.key / "text.s", paths.table(self.key, "original_asm.tsv")]

    def us_names(self):
        """{(kind, the version's address): a US name the source gives it}, the inverse of
        names.tsv: what the version's listings name is written so (asm_func.write_version)."""
        if self._us_names is None:
            out = {}
            for name, addr in sorted(self.names().items(), reverse=True):
                m = c_layout.SOURCE_NAME.match(name)
                if m and not m.group(4):
                    out[(m.group(1), addr)] = name
            self._us_names = out
        return self._us_names

    def name_of(self, kind, addr):
        return self.us_names().get((kind, addr)) or "%s_%s_%08X" % (kind, self.key, addr)

    def compile(self, src, obj, **kw):
        import compile as cc
        import version_units
        if version_units.only_of(src):
            text = version_units.only_text(src, self.key, markers=True)
        else:
            remnants = [n for n, (_a, shared) in self.own_remnants().items() if shared == src]
            text = version_units.unit_text(src, self.own.get(src, {}), self.key, markers=True, remnants=remnants)
        included = {}
        address, _before = version_units.version_layout(self.key)

        def mark(m):
            name = m.group(2)
            if name not in address:
                return ""   # a function the version does not have (no row of its map.tsv)
            own = "func_%08X" % address[name]
            if m.group(1).startswith("INCLUDE_") and m.group(1) != "INCLUDE_ASM":
                raise c_layout.LayoutError("%s: %s(%s): the matching build of %s includes no data"
                                           % (src.relative_to(ROOT), m.group(1), name, self.key))
            included[name] = own
            return m.group(0)
        text = MARKER.sub(mark, text)
        asm_func.write_version(self.key, included, self.name_of)
        unit = self.out / "units" / src.relative_to(ROOT / "src")
        c_layout.write_if_changed(unit, text)
        cc.compile_file(unit, obj, source=src, defines=[asm_func.MATCHING % self.key], **kw)

    def own_remnants(self):
        """{func_eu_XXXXXXXX: (address, the shared file whose unit holds it)} of the linker's
        leftovers only the version has inside a shared whole file: in the unit of the file that
        holds the function the version puts before it (tools/version_units.py version_layout)."""
        import version_units
        address, before = version_units.version_layout(self.key)
        us = layout_tables.read_functions(layout_tables.layout_dir(versions.primary()) / "functions.tsv")
        files = layout_tables.read_whole_files(layout_tables.layout_dir(versions.primary()) / "files.tsv")
        out = {}
        for name, kind in self.only_asm.items():
            prev = before.get(name)
            if kind != "remnant" or prev not in us:
                continue
            at = us[prev][0]
            for path, w in files.items():
                if w["text"] <= at < w["end"]:
                    out[name] = (address[name], ROOT / path)
        return out

    def original_asm(self):
        """The primary's original assembly the version has (its map.tsv pairs it) and the
        version's own, under the version's names."""
        import version_units
        address, _before = version_units.version_layout(self.key)
        table = layout_tables.read_original_asm(layout_tables.layout_dir(versions.primary()) / "original_asm.tsv")
        out = {"func_%08X" % address[n]: kind for n, kind in table.items() if n in address}
        out.update({self.version_name(n): kind for n, kind in self.only_asm.items()})
        return out


MARKER = re.compile(r"^(INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT_AFTER_INIT|LINKER_REMNANT|INCLUDE_RODATA|INCLUDE_DATA)"
                    r"\(\s*(\w+)\s*\);", re.M)


class RetailAsm(c_layout.Flow):
    """The build of the game with the original assembly of some shared files taken from the
    disassembly (their matching object), in place of their files of src/asm/. It builds into
    matching/build/game/."""

    def __init__(self, files):
        super().__init__(ROOT, paths.BUILD / "game")
        self.files = {(ROOT / f).resolve() for f in files}

    def object_of(self, src):
        if src.resolve() in self.files:
            return Disassembly().object_of(src)
        return super().object_of(src)

    def compile(self, src, obj, **kw):
        if src.resolve() in self.files:
            asm_func.compile_file(src, obj, **kw)
        else:
            super().compile(src, obj, **kw)

    def hand_written(self):
        return [r for r in super().hand_written() if r[1].resolve() not in self.files]

    def own_original_asm(self, src):
        return src.resolve() in self.files


def objects_of(ld_script):
    """The object paths splat's linker script names, relative to matching/."""
    return sorted(set(re.findall(r"^\s*(build/\S+?\.o)\(", ld_script.read_text(), re.M)))


def source_of(obj, key):
    """build/<v>/asm/...s.o -> matching/asm/...s; build/<v>/assets/x.bin.o -> matching/assets/x.bin."""
    rel = Path(obj).relative_to(Path("build") / key)
    return paths.MATCHING / str(rel)[:-2]


def build_object(obj, key):
    src = source_of(obj, key)
    out = paths.MATCHING / obj
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.exists() and out.stat().st_mtime >= src.stat().st_mtime:
        return
    if src.suffix != ".s":
        # A binary unit: wrap it in .incbin, so its object has the same ABI flags as the rest.
        wrapper = out.with_suffix(".s")
        wrapper.write_text('.section .data, "wa"\n.incbin "%s"\n' % src)
        src = wrapper
    build.run([build.tool("as")] + build.AS_FLAGS + [str(src), "-o", str(out)])


def flow_of(key):
    """The matching build's flow for a version."""
    return Disassembly() if key == versions.primary() else VersionDisassembly(key)


def rebuild(key, jobs):
    """Rebuilds the version's executable. Returns (its path, the C functions placed, the C globals
    placed: tools/c_layout.py's lists)."""
    name = versions.get(key)["boot"]["name"]
    out_dir = paths.BUILD / key
    ld_script = out_dir / ("%s.splat.ld" % name)
    if not ld_script.exists():
        raise build.BuildError("%s is missing; run python3 matching/tools/setup_asm.py --version %s"
                               % (ld_script.relative_to(ROOT), key))
    layout_tables.select(key)
    flow = flow_of(key)
    try:
        objects = c_layout.compile_sources(jobs, flow)
        ld_script, runs, placed, data_placed = c_layout.layout(ld_script, objects, flow)
        own = tuple("build/%s/%s/" % (key, d) for d in ("src",) + c_layout.RUN_KINDS)
        objs = [o for o in objects_of(ld_script) if not o.startswith(own)]
        with ThreadPoolExecutor(jobs) as pool:
            list(pool.map(lambda o: build_object(o, key), objs))
            list(pool.map(build.build_run, runs))
        # The script defines splat's names itself, relative to the image.
        elf, flat = build.link(flow, ld_script, name)
        flat.write_bytes(build.finish(flat.read_bytes(), elf_file.Elf(elf.read_bytes())))
    except Exception as e:  # LayoutError, RuntimeError, ValueError
        raise build.BuildError(str(e))
    return flat, placed, data_placed


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--version", default=versions.primary(), choices=sorted(versions.versions()))
    parser.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    parser.add_argument("--game", action="store_true",
                        help="build the game with the original assembly of the --retail-asm files from the disassembly")
    parser.add_argument("--retail-asm", action="append", default=[], metavar="FILE",
                        help="with --game: take FILE's original assembly from the disassembly")
    parser.add_argument("--vu-source", metavar="FILE", help="with --game: the VU microprograms' section source")
    args = parser.parse_args(argv)
    try:
        if args.game:
            flat, _, _ = build.build(args.jobs, args.vu_source, RetailAsm(args.retail_asm))
        else:
            flat, _, _ = rebuild(args.version, args.jobs)
    except build.BuildError as e:
        print("error: %s" % e)
        return 1
    print("built: %s" % flat.relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
