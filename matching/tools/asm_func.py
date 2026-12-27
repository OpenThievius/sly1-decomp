#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""One original-assembly function of the disassembly, as a file a C source can include.

A whole file (matching/layout/us/files.tsv) is built as one object, as the original was, so an original
assembly function inside its range has to be in that object too. `INCLUDE_ASM(func_X);`
(matching/include/asm_func.h, with SLY1_MATCHING=us) includes matching/build/us/asm_func/func_X.s, which
compile_file() writes from matching/asm/us/text.s before compiling: the function's lines, from
its label to its size, with the listing's macros written out (the toolchain's 1999 assembler does
not read splat's) and its registers as numbers (that assembler rejects most of their names).
Nothing of the game is committed: the file is generated in matching/build/ from each
contributor's own disassembly.

    python3 matching/tools/asm_func.py func_X ...    (writes the files and prints their paths)
"""
import re
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402

ROOT = paths.ROOT
# What the matching build compiles with: the markers of matching/include/asm_func.h include the disassembly.
MATCHING = "-DSLY1_MATCHING=%s"


def unit_of(src, source=None, key="us", beside=None):
    """(the file to compile, its text): a file of src/ with its assembly markers back in place
    (matching/tools/markers.py), written to matching/build/<key>/units/; any other file as it is.
    A candidate for a file (source) takes that file's markers where it still has their anchors, and
    its unit is written to `beside`: a search compiles many candidates of a file at once.
    Another version's unit (matching/tools/version_units.py) goes without them: it is built to check
    the version's C, and its functions reach the assembly by name."""
    import markers
    import version_units
    import versions
    rel = markers.rel_of(source or src)
    text = versions.source_file(src).read_text()
    if rel not in markers.rows() or version_units.is_unit(text):
        return Path(src), text
    exact = source is None or Path(src).resolve() == Path(source).resolve()
    text = markers.restore(rel, text, strict=exact)
    if exact or beside is None:
        unit = paths.BUILD / key / "units" / Path(rel).relative_to("src")
    else:
        unit = Path(beside)
    unit.parent.mkdir(parents=True, exist_ok=True)
    if not unit.exists() or unit.read_text() != text:
        unit.write_text(text)
    return unit, text


def compile_file(src, out, *args, defines=(), source=None, **kw):
    """tools/compile.py's compile_file, for the matching build: the file with its markers back in
    place (unit_of), the original assembly they include (matching/include/asm_func.h) written from the
    disassembly first, compiled with SLY1_MATCHING, so that its markers include it."""
    import mcompile as cc
    beside = Path("%s.unit%s" % (out, Path(src).suffix))
    unit, text = unit_of(src, source, beside=beside)
    if unit != Path(src):
        kw.setdefault("strict", source is None or Path(src).resolve() == Path(source).resolve())
        source = source or src
    write(included(text))
    write_rodata(included_rodata(text))
    write_data(included_data(text))
    try:
        return cc.compile_file(unit, out, *args, source=source,
                               defines=list(defines) + [MATCHING % "us"], **kw)
    finally:
        if unit == beside:
            unit.unlink()


INCLUDE = re.compile(r"^\s*(?:INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT_AFTER_INIT|LINKER_REMNANT)\(\s*(func_[0-9A-F]{8})\s*\)", re.M)
MARKER = re.compile(r"^\s*(INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT_AFTER_INIT|LINKER_REMNANT)\(\s*(func_[0-9A-F]{8})\s*\)", re.M)
# The listing names the registers as the 64-bit ABI does: $8-$11 are $a4-$a7 and $12-$15 are
# $t0-$t3 (checked against the encodings).
REGS = {n: i for i, n in enumerate(
    "zero at v0 v1 a0 a1 a2 a3 a4 a5 a6 a7 t0 t1 t2 t3 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra".split())}
REGS["s8"] = 30


def included(text):
    """The functions a C source includes with INCLUDE_ASM, ASM_FUNC or LINKER_REMNANT, in order."""
    return INCLUDE.findall(text)


def markers(text):
    """[(marker, function)] of a C source's inclusions, in order."""
    return MARKER.findall(text)


def function_lines(listing, name):
    """The lines of `name` in a splat text listing, from its label to its declared size, and that
    size: (lines, size). The padding after its end belongs to the next function's alignment."""
    m = re.search(r"^nonmatching %s, (0x[0-9A-Fa-f]+)\n\n?glabel %s\n" % (name, name), listing, re.M)
    if m is None:
        raise KeyError("%s is not a function of the listing" % name)
    size = int(m.group(1), 16)
    out, words = [], 0
    for line in listing[m.end():].split("\n"):
        if words * 4 >= size:
            break
        if re.match(r"^\s*(endlabel|nonmatching|glabel)\b", line):
            break
        out.append(line)
        if re.match(r"^\s*/\*\s*[0-9A-F]+ [0-9A-F]{8} [0-9A-F]{8} \*/", line):
            words += 1
    if words * 4 != size:
        raise KeyError("%s: %d bytes of code found, the listing says %d" % (name, words * 4, size))
    return out, size


ENCODED = re.compile(r"^(\s*)/\*\s*[0-9A-F]+ [0-9A-F]{8} ([0-9A-F]{8}) \*/\s*(\S+)")


def numeric(line):
    """A line with the general registers as numbers. A VU0 macro instruction (a v* mnemonic) is
    written as its word from the listing: that assembler does not read their $ACC, $Q and
    broadcast operands, and they take no relocation."""
    j = re.match(r"^(\s*)jlabel\s+(\S+)\s*$", line)
    if j:  # a jump table's target: a plain label
        return "%s%s:" % j.groups()
    a = re.match(r"^(\s*)alabel\s+(\S+)\s*$", line)
    if a:  # data inside a function's code (func_0020DE88's constant): a plain label
        return "%s%s:" % a.groups()
    m = ENCODED.match(line)
    # A short backward branch (a loop of a few instructions) is written as its word too: that
    # assembler pads a short loop with nops for the R5900's short-loop erratum, which retail's
    # hand-written loops do not have (func_001D5678). Its offset is relative, so the word is exact.
    loop = re.match(r"^\s*/\*\s*[0-9A-F]+ ([0-9A-F]{8}) [0-9A-F]{8} \*/\s*b\S*\s+(?:\S+,\s*)*\.L([0-9A-F]{8})\s*$", line)
    if m and loop and 0 < int(loop.group(1), 16) - int(loop.group(2), 16) <= 0x20:
        b = m.group(2)
        return "%s.word\t0x%s%s%s%s\t# %s" % (m.group(1), b[6:8], b[4:6], b[2:4], b[0:2], line.split("*/", 1)[1].strip())
    if m and m.group(3).startswith("v"):
        b = m.group(2)
        return "%s.word\t0x%s%s%s%s\t# %s" % (m.group(1), b[6:8], b[4:6], b[2:4], b[0:2], line.split("*/", 1)[1].strip())
    return re.sub(r"\$(\w+)\b", lambda m: "$%d" % REGS[m.group(1)] if m.group(1) in REGS else m.group(0), line)


def source(listing, name):
    """The assembly file for `name`."""
    lines, size = function_lines(listing, name)
    # The alignment the original object gave the function: 8 where its address allows, as the
    # compiler aligns its own functions.
    align = 3 if int(name[5:], 16) % 8 == 0 else 2
    head = ["\t.align\t%d" % align, "\t.globl\t%s" % name, "\t.type\t%s, @function" % name, "%s:" % name]
    return "\n".join(head + [numeric(line) for line in lines] + ["\t.size\t%s, %d" % (name, size), ""])


INCLUDE_RODATA = re.compile(r"^\s*INCLUDE_RODATA\(\s*((?:D|jtbl)_[0-9A-F]{8})\s*\)", re.M)
INCLUDE_DATA = re.compile(r"^\s*INCLUDE_DATA\(\s*(D_[0-9A-F]{8})\s*\)", re.M)
DATA_WORD = re.compile(r"^\s*/\*\s*[0-9A-F]+ [0-9A-F]{8} ([0-9A-F]{8}) \*/\s*\.(\w+)\s+(.*?)\s*$")
DATA_SMALL = re.compile(r"^\s*/\*\s*[0-9A-F]+ [0-9A-F]{8} \*/\s*\.(byte|short|half)\s+(\S+)\s*$")


def included_rodata(text):
    """The read-only data labels a C source includes with INCLUDE_RODATA, in order."""
    return INCLUDE_RODATA.findall(text)


def included_data(text):
    """The .data labels a C source includes with INCLUDE_DATA, in order."""
    return INCLUDE_DATA.findall(text)


def rodata_source(listing, label):
    """The assembly file for the read-only data at `label`: the alignment before it, then its words.
    A word that names a label (a jump table's case) stays symbolic; any other is written from the
    listing's bytes, so that assembler never reads a float."""
    m = re.search(r"^(?:\.align (\d+)\n)?nonmatching %s\n\n?dlabel %s\n(.*?)^enddlabel %s$"
                  % (label, label, label), listing, re.M | re.S)
    if m is None:
        raise KeyError("%s is not a label of the read-only data listing" % label)
    # Included data sits at its retail address: aligned as that address is, up to 16. With what
    # comes before it laid out as retail's, this pads exactly where retail does (a jump table, which
    # GCC aligns to 16; an aggregate of 8 bytes or more; a vector the VU code loads whole), and
    # nowhere else; splat's own `.align` is its guess.
    address = int(label[-8:], 16)
    align = str(min(4, (address & -address).bit_length() - 1))
    out = ["\t.align\t%s" % align, "\t.globl\t%s" % label, "\t.type\t%s, @object" % label,
           "%s:" % label]
    size = 0
    for line in m.group(2).split("\n"):
        w = DATA_WORD.match(line)
        if not line.strip():
            continue
        small = DATA_SMALL.match(line) if w is None else None
        if small:
            out.append("\t.%s\t%s" % ("byte" if small.group(1) == "byte" else "half", small.group(2)))
            size += 1 if small.group(1) == "byte" else 2
            continue
        if w is None:
            raise KeyError("%s: a line this tool does not write: %s" % (label, line.strip()))
        b, kind, operand = w.groups()
        if kind == "word" and re.match(r"^[.A-Za-z_]", operand):
            out.append("\t.word\t%s" % operand)
        else:
            out.append("\t.word\t0x%s%s%s%s" % (b[6:8], b[4:6], b[2:4], b[0:2]))
        size += 4
    out.append("\t.size\t%s, %d" % (label, size))
    return "\n".join(out) + "\n"


def write(names, key="us"):
    """Write matching/build/<key>/asm_func/<name>.s for each name where it is missing or older than the
    listing; returns the paths."""
    text = paths.ASM / key / "text.s"
    out_dir = paths.BUILD / key / "asm_func"
    written, listing = [], None
    for name in names:
        path = out_dir / ("%s.s" % name)
        if not path.exists() or path.stat().st_mtime < text.stat().st_mtime:
            if listing is None:
                listing = text.read_text()
            out_dir.mkdir(parents=True, exist_ok=True)
            path.write_text(source(listing, name))
        written.append(path)
    return written


def label_size(listing, label):
    """The bytes of a data label in a splat data listing, from its label to its end."""
    return int(re.search(r"\.size\t%s, (\d+)" % label, rodata_source(listing, label)).group(1))


def write_data(labels, key="us"):
    """Write matching/build/<key>/asm_func/<label>.s for each .data label (INCLUDE_DATA), as write() does."""
    return write_rodata(labels, key, "data.data.s")


def write_rodata(labels, key="us", listing_name="rodata.rodata.s"):
    """Write matching/build/<key>/asm_func/<label>.s for each read-only data label, as write() does."""
    text = paths.ASM / key / "data" / listing_name
    out_dir = paths.BUILD / key / "asm_func"
    written, listing = [], None
    for label in labels:
        path = out_dir / ("%s.s" % label)
        if not path.exists() or path.stat().st_mtime < text.stat().st_mtime:
            if listing is None:
                listing = text.read_text()
            out_dir.mkdir(parents=True, exist_ok=True)
            path.write_text(rodata_source(listing, label))
        written.append(path)
    return written


# A name of a version's listing for an address: a function's or a global's.
ADDRESS_NAME = re.compile(r"\b(func|D)_([0-9A-F]{8})\b")
_LISTINGS = {}


def listing(path):
    """A listing's text, read once."""
    if path not in _LISTINGS:
        _LISTINGS[path] = path.read_text()
    return _LISTINGS[path]


def write_version(key, functions, name_of):
    """Write matching/build/<key>/asm_func/<name>.s for each function a version's unit includes,
    from that version's own listing: functions is {the name the unit's marker gives (a US name, or
    the version's func_eu_XXXXXXXX): the version's name of it}. The source names everything by its
    US name and the build renames each object to the version's (matching/tools/c_layout.py VersionFlow), so
    the file does too: its label is the marker's name, and each function or global of the
    version's listing it names is written as name_of(kind, address) gives it. Returns the paths."""
    text = listing(paths.ASM / key / "text.s")
    out_dir = paths.BUILD / key / "asm_func"
    out_dir.mkdir(parents=True, exist_ok=True)
    written = []
    for name, own in functions.items():
        body = ADDRESS_NAME.sub(lambda m: name if m.group(0) == own else name_of(m.group(1), int(m.group(2), 16)),
                                source(text, own))
        path = out_dir / ("%s.s" % name)
        if not path.exists() or path.read_text() != body:
            path.write_text(body)
        written.append(path)
    return written


if __name__ == "__main__":
    for p in write(sys.argv[1:]):
        print(p.relative_to(ROOT))
