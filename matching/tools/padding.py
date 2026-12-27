# SPDX-License-Identifier: CC0-1.0
"""The alignment padding between the data C defines: matching/config/<version>/padding.tsv.

    python3 matching/tools/padding.py           # writes matching/config/us/padding.tsv
    python3 matching/tools/padding.py --check   # fails when the table is out of date

The linker places each file's section at the next multiple of the section's alignment, and
GCC pads inside a section up to an object's alignment; the zeros it leaves are made by the
assembler and the linker, not by any object of the source, so no C global defines them (a
padding array is not allowed: AGENTS.md). matching/tools/progress.py counts them as matched data from
this table, by one rule. A run of bytes is padding when

- no global C defines covers it and no row of matching/config/us/original_data.tsv either;
- it lies between the end of one credited object (a C section or global of
  matching/config/us/c_data.tsv, or a row of original_data.tsv) and the start of the next one in the
  same section, with nothing in between;
- the next one is a C section or global, or an original_data.tsv row with an alignment, and
  rounding the gap's start up to that alignment (a section's is its sh_addralign in the object
  the last build linked) gives exactly its start: the gap is shorter than the alignment and is
  what the linker or GCC inserts;
- every byte of it is zero in retail.

A whole file's section that includes labels from the disassembly (INCLUDE_RODATA,
INCLUDE_DATA) is covered by C apart from those labels, which sit at their addresses; a gap next
to one is not padding until the label is C. The table is written by matching/tools/verify.py with
matching/config/us/c_data.tsv after each build that prints MATCH, and needs the disc, matching/asm/us/ and that
build's objects to be written or checked; matching/tools/progress.py and CI read only the table.

PAL's table is written the same way, from matching/config/eu/c_data.tsv and the objects of PAL's
last build (matching/tools/verify.py --version eu).
"""

import argparse
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
TABLE = paths.table("us", "padding.tsv")


def table_path(key="us"):
    return paths.table(key, "padding.tsv")
HEADER = "address\tsize\talign\tbefore"


def aligned_up(addr, align):
    return (addr + align - 1) // align * align if align > 1 else addr


def find(objects, sections, read):
    """[(address, size, align, before)] of the padding runs.

    objects: [(start, end, align or None, name)] of the credited objects; align None for one
    whose alignment does not decide a gap (an original data row). sections: [(start, end)] of
    the data sections. read(address, size) gives retail's bytes."""
    out = []
    for lo, hi in sections:
        mine = sorted(o for o in objects if lo <= o[0] < hi)
        for prev, nxt in zip(mine, mine[1:]):
            start, end = prev[1], nxt[0]
            if end <= start or not nxt[2]:
                continue
            if aligned_up(start, nxt[2]) != end or any(read(start, end - start)):
                continue
            out.append((start, end - start, nxt[2], nxt[3]))
    return out


def section_alignment(source, section, name, key="us"):
    """The alignment of a C file's section (a global's own section: .data.D_XXXXXXXX), from the
    object of the version's last build."""
    import elf
    obj = paths.BUILD / key / Path(source).with_suffix(".o")
    if not obj.exists():
        raise SystemExit("error: %s is missing; run python3 matching/tools/verify.py --version %s"
                         % (obj.relative_to(ROOT), key))
    o = elf.Elf(obj.read_bytes())
    sec = o.section(section) if section.count(".") > 1 else (o.section("%s.%s" % (section, name)) or o.section(section))
    if sec is None:
        raise SystemExit("error: %s has no section %s" % (obj.relative_to(ROOT), section))
    return sec["align"]


def pieces_of(row, listings, key="us"):
    """[(start, end, align or None, label)] of one global of matching/config/<key>/c_data.tsv. A
    whole file's section that includes labels from the disassembly is split around them
    (c_data.tsv gives its size without them)."""
    import asm_func
    name, addr, size, section, source = row
    addr, size = int(addr, 16), int(size)
    align = section_alignment(source, section, name, key)
    label = "%s %s" % (source, section)
    if section not in (".rodata", ".data"):
        return [(addr, addr + size, align, label)]
    text = versions.source_text(ROOT / source)
    included = asm_func.included_rodata(text) if section == ".rodata" else asm_func.included_data(text)
    if not included:
        return [(addr, addr + size, align, label)]
    listing = "%s.%s.s" % (section[1:], section[1:])
    if listing not in listings:
        listings[listing] = (paths.ASM / key / "data" / listing).read_text()
    pieces = sorted((int(l[-8:], 16), asm_func.label_size(listings[listing], l)) for l in included)
    end = addr + size + sum(s for _a, s in pieces)
    out = []
    at = addr
    for a, s in pieces:
        if a > at:
            out.append((at, a, align if at == addr else None, label))
        at = a + s
    if end > at:
        out.append((at, end, None, label))
    return out


def credited(key="us"):
    """[(start, end, align, name)] of the objects the version credits: the globals of
    matching/config/<key>/c_data.tsv (written by the version's last build that printed MATCH) and
    original_data.tsv."""
    listings = {}
    out = []
    path = paths.table(key, "c_data.tsv")
    for line in path.read_text().splitlines()[1:] if path.exists() else []:
        if line:
            out += pieces_of(line.split("\t"), listings, key)
    for line in paths.table(key, "original_data.tsv").read_text().splitlines()[1:]:
        name, addr, size, _kind, _why, align = line.split("\t")
        out.append((int(addr, 16), int(addr, 16) + int(size), None if align == "-" else int(align), "%s, original data" % name))
    return sorted(out)


def compute(key="us"):
    import check
    import todo
    image = check.retail_image(key)
    sections = [(s, e) for kind, _n, s, e, _c, _f in todo.layout(key) if kind == "data"]
    return find(credited(key), sections, image.read_vaddr)


def render(rows):
    return HEADER + "\n" + "".join("%08X\t%d\t%d\t%s\n" % r for r in rows)


def read_table(path=TABLE):
    """[(address, size)] of a padding table (matching/config/us/padding.tsv by default)."""
    if not path.exists():
        return []
    rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l]
    return [(int(r[0], 16), int(r[1])) for r in rows]


def write(key="us"):
    text = render(compute(key))
    path = table_path(key)
    if not path.exists() or path.read_text() != text:
        path.write_text(text)
    return text


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true", help="fail when a padding table is out of date")
    parser.add_argument("--version", choices=("us", "eu"), help="one version (default: both)")
    args = parser.parse_args(argv)
    status = 0
    for key in ([args.version] if args.version else ["us", "eu"]):
        path = table_path(key)
        text = render(compute(key))
        rows = text.count("\n") - 1
        size = sum(int(l.split("\t")[1]) for l in text.splitlines()[1:])
        if args.check:
            if not path.exists() or path.read_text() != text:
                print("stale: %s (run python3 matching/tools/padding.py)" % path.relative_to(ROOT))
                status = 1
                continue
            print("ok: %s, %d runs of padding, %d bytes" % (path.relative_to(ROOT), rows, size))
            continue
        if not path.exists() or path.read_text() != text:
            path.write_text(text)
        print("wrote %s: %d runs of padding, %d bytes" % (path.relative_to(ROOT), rows, size))
    return status


if __name__ == "__main__":
    sys.exit(main())
