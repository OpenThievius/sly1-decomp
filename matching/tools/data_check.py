# SPDX-License-Identifier: CC0-1.0
"""Check every global C defines at its PAL counterpart.

    python3 matching/tools/data_check.py [--check]

matching/tools/version_check.py calls this (this file also runs on its own). For each
global of matching/config/us/c_data.tsv the source file is compiled as the US build
compiles it, the global's bytes are taken from the object's section (every
relocation in it resolved to the PAL address of its target, as matching/tools/check.py
resolves code relocations), and they are compared with PAL's retail bytes at
the global's PAL address. The address is the translation of the US one
(matching/tools/check.py: Resolver.translate): paired directly, or the nearest paired
address below it plus the same offset when that stays short of the next one.
Nothing is masked and nothing is guessed: a global counts only when every byte
equals PAL's.

The results go to matching/config/eu/c_data_status.tsv, one row per US global:
`match`, `differs` (PAL's bytes are not what this C builds) or `absent` (the
global has no place or no bytes in PAL: its address does not translate, or it
is .bss, which no file holds). matching/tools/progress.py counts PAL's data from the
`match` rows. The table holds addresses, sizes and statuses only. A row's size
is the size of what PAL's C builds: US's, unless the file defines globals of
its own for PAL (src/eu/) that make its section a different size, as
PAL's larger screen elements make object_pool.cpp's .data.

A whole file only PAL links (src/eu/only/, matching/config/eu/files_only.tsv:
tools/version_units.py) has a row for each of its sections, named by its PAL
start (D_eu_XXXXXXXX): the section its object builds, compared with PAL's bytes
there. Its object is kept (version_src.only_object) for matching/tools/padding.py.

--check needs no toolchain: it fails when a global of matching/config/us/c_data.tsv has
no row, a row names one it no longer lists (or no section of a file only PAL
links), or a row's size differs from US's in a file PAL defines nothing of its
own in.
"""

import argparse
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import layout_tables  # noqa: E402
import asm_func  # noqa: E402
import version_src  # noqa: E402
import version_units  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
STATUS = paths.table("eu", "c_data_status.tsv")
HEADER = "us_name\teu_address\tsize\tstatus\tnote"
WHOLE_KINDS = {".rodata": "rodata", ".data": "data", ".bss": "bss", ".gcc_except_table": "except"}


def us_globals():
    """[(name, us address, size, section, source)] of matching/config/us/c_data.tsv."""
    path = paths.table("us", "c_data.tsv")
    out = []
    for line in path.read_text().splitlines()[1:]:
        if line:
            name, addr, size, section, source = line.split("\t")
            out.append((name, int(addr, 16), int(size), section, source))
    return out


def read_status():
    rows = {}
    if STATUS.exists():
        for line in STATUS.read_text().splitlines()[1:]:
            name, addr, size, status, note = (line.split("\t") + [""] * 5)[:5]
            rows[name] = (addr, int(size), status, note)
    return rows


def whole_address(resolver, start, offset):
    """The version's address of `offset` bytes into the whole file's section at US address `start`:
    from where the section is placed (Resolver.place) when the check has placed it, else translated.
    A section the version begins with data of its own starts that many bytes before the US global
    it is placed by (`lead`, check_global)."""
    base = getattr(resolver, "placed", {}).get(start)
    if base is not None:
        return base - getattr(resolver, "lead", {}).get(start, 0) + offset
    return resolver.translate(start + offset)


def whole_target(resolver, whole, kind, offset):
    """The version's address of `offset` bytes into a whole file's section of the kind (rodata,
    data...): a file only the version links gives its sections at the version's addresses
    (`own` in `whole`), any other at US's."""
    if whole.get("own"):
        return whole[kind] + offset
    return whole_address(resolver, whole[kind], offset)


def inside_placed(resolver, address):
    """The version's address of a US address inside a datum the check has placed (Resolver.place),
    at its offset there, or None."""
    for start, size in getattr(resolver, "extent", {}).items():
        if start <= address < start + size and start in resolver.placed:
            return resolver.placed[start] + address - start
    return None


def section_target(obj, resolver, whole, rsym, addend):
    """The version's address a relocation of a data section reaches, or None.

    rsym: the relocation's symbol; addend: the word's own value. A section symbol of a whole file
    (-fno-data-sections) is the file's section at its US address (layout/us/files.tsv); one of a
    file built with -fdata-sections is the global or function that section holds.
    """
    import elf
    if rsym["type"] == elf.STT_SECTION and rsym["shndx"] < len(obj.sections):
        sec = obj.sections[rsym["shndx"]]
        secname = sec["name"]
        if secname.startswith((".text.", ".data.", ".rodata.")):
            base = resolver.address(secname.split(".", 2)[2])
            return None if base is None else base + addend
        if secname in WHOLE_KINDS and whole and whole.get(WHOLE_KINDS[secname]) is not None:
            return whole_target(resolver, whole, WHOLE_KINDS[secname], addend)
        if secname == ".text":
            named = [s for s in obj.symbols if s["shndx"] == sec["index"] and s["name"]
                     and s["value"] <= addend and resolver.address(s["name"]) is not None]
            if named:
                near = max(named, key=lambda s: s["value"])
                return resolver.address(near["name"]) + addend - near["value"]
        return None
    t = resolver.address(rsym["name"])
    if t is not None:
        return t + addend
    us = resolver.us_address(rsym["name"]) if hasattr(resolver, "us_address") else None
    if us is not None and rsym["shndx"] == elf.SHN_UNDEF:
        # A datum another file defines, which the check has placed: its own start and offset.
        t = inside_placed(resolver, us + addend)
        if t is not None:
            return t
    if rsym["shndx"] not in (elf.SHN_UNDEF,) and rsym["shndx"] < len(obj.sections):
        # A symbol the object defines in one of its whole file's data sections.
        kind = WHOLE_KINDS.get(obj.sections[rsym["shndx"]]["name"])
        if kind and whole and whole.get(kind) is not None:
            return whole_target(resolver, whole, kind, rsym["value"] + addend)
    return None


def section_bytes(obj, secname, resolver, whole):
    """(bytes, note): the section's contents with every relocated word resolved to the version's
    address, or (None, why)."""
    import elf
    sec = obj.section(secname)
    if sec is None:
        return None, "the object has no %s" % secname
    data = bytearray(obj.contents(sec))
    for offset, rtype, rsym in obj.relocations(secname):
        if rtype != elf.R_MIPS_32:
            return None, "relocation type %d in the data is not supported" % rtype
        addend = int.from_bytes(data[offset:offset + 4], "little")
        t = section_target(obj, resolver, whole, rsym, addend)
        if t is None:
            return None, "a pointer to %s, which has no address in PAL" % (rsym["name"] or obj.sections[rsym["shndx"]]["name"])
        data[offset:offset + 4] = (t & 0xFFFFFFFF).to_bytes(4, "little")
    return bytes(data), ""


def pal_size(obj, row, status):
    """The size of a row's global as PAL's C builds it: its section in `obj`, PAL's unit for a file
    PAL defines globals of its own in (a type that is larger in PAL makes the section larger);
    US's size for a global PAL has no bytes of."""
    sec = obj.section(row[3]) if status != "absent" else None
    return len(obj.contents(sec)) if sec is not None else row[2]


def section_lead(obj, section, addr, resolver):
    """How far into the version's object of a whole file's section the US global at `addr` (the
    section's US start) lies: the bytes of data only the version has before it (game_progress.cpp's
    languages in PAL), by which the section starts before that global's place."""
    sec = obj.section(section)
    if sec is None:
        return 0
    offsets = [s["value"] for s in obj.symbols if s["shndx"] == sec["index"] and s["name"]
               and resolver.us_address(s["name"]) == addr]
    return offsets[0] if offsets else 0


def check_global(obj, row, resolver, image, whole):
    """(eu address or None, status, note) of one row of c_data.tsv, `obj` being its source's object."""
    name, addr, size, section, _source = row
    if section == ".bss":
        return None, "absent", "bss: no bytes in the executable"
    eu = resolver.place(addr, size) if hasattr(resolver, "place") else resolver.translate(addr)
    if eu is None:
        return None, "absent", "no PAL address: its US address is not inside a paired datum"
    lead = section_lead(obj, section, addr, resolver) if whole and whole.get(WHOLE_KINDS.get(section)) == addr else 0
    if lead:
        resolver.lead = dict(getattr(resolver, "lead", {}))
        resolver.lead[addr] = lead
        eu -= lead
    data, note = section_bytes(obj, section, resolver, whole)
    if data is None:
        return eu, "differs", note
    try:
        theirs = image.read_vaddr(eu, len(data))
    except ValueError:
        return eu, "differs", "PAL has no bytes at 0x%08X.." % eu
    if theirs == data:
        return eu, "match", ""
    return eu, "differs", describe(data, theirs, {o for o, _t, _s in obj.relocations(section)})


def printable(word):
    """A word of text: ASCII letters and punctuation, with at most NUL padding."""
    return all(32 <= b < 127 or b == 0 for b in word) and any(b >= 32 for b in word)


def describe(ours, theirs, pointers):
    """The note of a `differs` row: where the bytes first differ, and what the words that differ
    are (text of ours, a pointer, or other data)."""
    first = next(i for i, (a, b) in enumerate(zip(ours, theirs)) if a != b)
    kinds = {"text": 0, "pointer": 0, "other": 0}
    for i in range(0, len(ours) - 3, 4):
        if ours[i:i + 4] != theirs[i:i + 4]:
            kinds["pointer" if i in pointers else "text" if printable(ours[i:i + 4]) else "other"] += 1
    note = "first difference at +0x%X; %s words differ" % (
        first, ", ".join("%d %s" % (n, k) for k, n in kinds.items() if n))
    return note


def build_object(source, obj_path, whole):
    """Build a source file's object for the check and return its path. A file in which PAL builds
    anything of its own (src/eu/: its own functions, its own globals, a declaration that
    reads VERSION_EU) is built as PAL's unit (version_src.unit, with the data the file includes
    kept), so its sections are what PAL's C makes; any other file as the US build builds it."""
    if version_units.has_own(source, "eu"):
        version_src.compile_unit(source, "eu", obj_path, keep_data=True, whole=whole)
    else:
        asm_func.compile_file(source, obj_path, whole=whole)
    return obj_path


def run():
    import check
    import elf
    import tempfile
    resolver = check.Resolver("eu")
    image = check.retail_image("eu")
    wholes = layout_tables.whole_files()
    by_source = {}
    for row in us_globals():
        resolver.place(row[1], row[2])      # every datum placed before any pointer into one is resolved
    for row in us_globals():
        by_source.setdefault(row[4], []).append(row)
    rows = {}
    for source, group in sorted(by_source.items()):
        whole = wholes.get(source)
        with tempfile.TemporaryDirectory(prefix="sly1-dc-") as tmp:
            obj_path = Path(tmp) / "unit.o"
            obj = elf.Elf(build_object(ROOT / source, obj_path, whole is not None).read_bytes())
        for row in group:
            eu, status, note = check_global(obj, row, resolver, image, whole)
            rows[row[0]] = ("-" if eu is None else "%08X" % eu, pal_size(obj, row, status), status, note)
    rows.update(check_only_files(resolver, image))
    write(rows)
    import padding
    padding.write("eu")     # the alignment padding between the data that matches (matching/config/eu/padding.tsv)
    return 0


def check_only_section(obj, section, address, resolver, image, whole):
    """(status, note, size) of one section of a whole file only PAL links, at its PAL address."""
    sec = obj.section(section)
    if sec is None:
        return "differs", "the object has no %s" % section, 0
    if section == ".bss":
        return "absent", "bss: no bytes in the executable", sec["size"]
    data, note = section_bytes(obj, section, resolver, whole)
    if data is None:
        return "differs", note, len(obj.contents(sec))
    try:
        theirs = image.read_vaddr(address, len(data))
    except ValueError:
        return "differs", "PAL has no bytes at 0x%08X.." % address, len(data)
    if theirs == data:
        return "match", "", len(data)
    return "differs", describe(data, theirs, {o for o, _t, _s in obj.relocations(section)}), len(data)


def check_only_files(resolver, image):
    """{D_eu_XXXXXXXX: (address, size, status, note)} of the sections of the whole files only PAL
    links (version_src.only_rows), each file built whole as its own unit. Its object is kept where
    matching/tools/padding.py reads its sections' alignment (version_src.only_object)."""
    import elf
    rows = {}
    files = version_src.only_files("eu")
    for source in sorted({r[3] for r in version_src.only_rows("eu")}):
        obj_path = version_src.only_object(ROOT / source, "eu")
        version_src.compile_only(ROOT / source, "eu", obj_path, whole=True)
        obj = elf.Elf(obj_path.read_bytes())
        whole = dict(files[source], own=True)
        for name, address, section, src in version_src.only_rows("eu"):
            if src == source:
                status, note, size = check_only_section(obj, section, address, resolver, image, whole)
                rows[name] = ("%08X" % address, size, status, note)
    return rows


def write(rows):
    text = HEADER + "\n" + "".join("%s\t%s\t%d\t%s\t%s\n" % (n, a, s, st, note)
                                    for n, (a, s, st, note) in sorted(rows.items()))
    STATUS.write_text(text)
    counts = {}
    for _a, _s, status, _n in rows.values():
        counts[status] = counts.get(status, 0) + 1
    print("wrote %s: %s" % (STATUS.relative_to(ROOT) if ROOT in STATUS.parents else STATUS, ", ".join("%d %s" % (v, k) for k, v in sorted(counts.items()))))


def rel(path):
    return str(path.relative_to(ROOT)) if ROOT in path.parents else str(path)


def own_problems():
    """The files of src/eu/ named for a global (D_XXXXXXXX.cpp) that do not define it, or
    whose shared file does not (they replace its definition: matching/docs/VERSIONS.md)."""
    problems = []
    for name, path in version_units.data_overrides("eu").items():
        shared = version_units.version_of(path)[1]
        if not shared.exists():
            problems.append("%s: its shared file %s does not exist" % (rel(path), rel(shared)))
            continue
        try:
            version_units.data_span(shared.read_text(), name)
        except version_units.VersionSourceError:
            problems.append("%s defines %s, which its shared file does not" % (rel(path), name))
        try:
            version_units.data_span(path.read_text(), name)
        except version_units.VersionSourceError:
            problems.append("%s does not define %s" % (rel(path), name))
    return problems


def pal_own(source):
    """Whether PAL defines anything of its own in a source file, so its sections may differ in size."""
    path = ROOT / source
    return path.exists() and version_units.has_own(path, "eu")


def overlaps(rows):
    """Problems for matching rows whose PAL bytes overlap: one row's section built larger than PAL's
    and compared into the next file's bytes, which counts those bytes twice."""
    spans = sorted((int(a, 16), int(a, 16) + size, n) for n, (a, size, status, _note) in rows.items()
                   if status == "match" and a != "-")
    return ["matching/config/eu/c_data_status.tsv: %s (0x%08X..0x%08X) runs into %s at 0x%08X" % (n, a, e, m, b)
            for (a, e, n), (b, _f, m) in zip(spans, spans[1:]) if e > b]


def check_current():
    listed = {g[0]: g for g in us_globals()}
    only = {name: address for name, address, _s, _f in version_src.only_rows("eu")}
    rows = read_status()
    problems = ["%s has no row in matching/config/eu/c_data_status.tsv (run matching/tools/version_check.py)" % n
                for n in sorted((set(listed) | set(only)) - set(rows))]
    problems += ["matching/config/eu/c_data_status.tsv has %s, which matching/config/us/c_data.tsv no longer lists "
                 "(nor matching/config/eu/files_only.tsv as a section's start)" % n
                 for n in sorted(set(rows) - set(listed) - set(only))]
    problems += ["matching/config/eu/c_data_status.tsv gives %s %d bytes, matching/config/us/c_data.tsv %d" % (n, rows[n][1], listed[n][2])
                 for n in sorted(set(rows) & set(listed))
                 if rows[n][1] != listed[n][2] and not pal_own(listed[n][4])]
    problems += ["matching/config/eu/c_data_status.tsv places %s at %s, matching/config/eu/files_only.tsv at %08X" % (n, rows[n][0], only[n])
                 for n in sorted(set(rows) & set(only)) if rows[n][0] != "%08X" % only[n]]
    problems += overlaps(rows)
    problems += own_problems()
    for p in problems:
        print("stale: " + p)
    return 1 if problems else 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)
    return check_current() if args.check else run()


if __name__ == "__main__":
    sys.exit(main())
