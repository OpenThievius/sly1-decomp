# SPDX-License-Identifier: CC0-1.0
"""What the build of the game needs to know of a version's layout, so that it builds from the
repository alone: layout/<version>/'s tables (docs/BUILDING.md).

    python3 matching/tools/layout.py [--version us]           # writes them
    python3 matching/tools/layout.py [--version us] --check   # fails when they are out of date

The build takes no code or data from a disassembly, but its link still follows retail's layout,
which the matching build reads from splat's output. The facts it needs are written here from that
output, never retail's bytes. For every version:

- script.ld: splat's linker script, the skeleton matching/tools/c_layout.py fills in: the output
  sections, their order and retail's addresses, and the objects it replaces.
- symbols.tsv: the names splat gives addresses outside its labels (hardware registers, the VU
  microprograms' entries, the stack, a function inside another), with their values.
- labels.tsv: every label of retail's .rodata, .data and .bss, in order, with its address and
  the alignment the disassembly gives it; and, where every byte of it is zero, its size. A label
  no C global covers is defined by the build from this row as zeros (all of .bss's are); one
  that holds anything else (size `-`) cannot be, and the build fails if it would need it.
- program.tsv: where the program's entry starts clearing (.sbss), where the main thread's stack
  starts and its size (.stack), from retail's section headers.

A version other than the primary builds the shared C, which names everything by its US address,
in its own layout; for it this also writes, from the pairing of its code with US's (matching/layout/eu/
map.tsv, matching/tools/check.py's translation of addresses, the placement of each global
matching/tools/data_check.py checks):

- names.tsv: the version's address of every function and global the source names by a US address
  (the build renames its objects with it); a name the version has no address for is left out, and
  the build fails if its C uses one;
- files.tsv: each whole file's code range and sections at the version's addresses, the whole files
  only the version links (matching/config/<version>/files_only.tsv) among them;
- libcalls.tsv, generated.tsv, checksums.tsv: US's (matching/layout/us/) with every function and global at
  the version's address, under its address name there.

Writing or checking needs the disc's disassembly (matching/tools/setup_asm.py); the build reads
only these files (matching/tools/layout_tables.py).
"""

import argparse
import re
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import layout_tables  # noqa: E402
import markers  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
KINDS = ("rodata", "data", "bss")
SCRIPT_HEAD = ("/* SPDX-License-Identifier: CC0-1.0 */\n"
               "/* Written by matching/tools/layout.py from splat's linker script (docs/BUILDING.md). */\n")
SYMBOL_FILES = (("undefined_syms_auto.txt", "data"), ("undefined_funcs_auto.txt", "func"))


class LayoutError(Exception):
    pass


def _values(arg):
    return [v.strip() for v in arg.split(",") if v.strip()]


def _int_zero(v):
    try:
        return int(v, 0) == 0
    except ValueError:
        return False  # a symbol's address


def _float_zero(v):
    try:
        return not v.startswith("-") and float(v) == 0.0
    except ValueError:
        return False


SIZES = {".word": 4, ".float": 4, ".short": 2, ".half": 2, ".byte": 1, ".double": 8}
IGNORED = ("dlabel", "enddlabel", "nonmatching", ".align", ".section", ".include", "glabel", "jlabel")


def zero_size(name, lines):
    """The size of a label's data when every byte of it is zero, else None."""
    size, zero = 0, True
    for line in lines:
        text = line.split("/*")[0] + (line.split("*/", 1)[1] if "*/" in line else "")
        text = text.strip()
        if not text or text.startswith(IGNORED) or text.startswith("#"):
            continue
        op, _, arg = text.partition(" ")
        arg = arg.strip()
        if op in SIZES:
            vals = _values(arg)
            size += SIZES[op] * len(vals)
            test = _float_zero if op in (".float", ".double") else _int_zero
            zero = zero and all(test(v) for v in vals)
        elif op == ".space":
            vals = _values(arg)
            size += int(vals[0], 0)
            zero = zero and (len(vals) < 2 or _int_zero(vals[1]))
        elif op == ".asciz":
            zero = zero and arg == '""'
            size += 1
        elif op == ".incbin":
            zero = False
        else:
            raise LayoutError("%s: no rule for %r" % (name, text))
    return size if zero else None


def label_rows(key):
    """[(section, name, address, align in bytes, size or None)] of retail's data labels."""
    import c_layout
    import rebuild
    rows = []
    for kind in KINDS:
        _, chunks = rebuild.split_data(key, kind)
        for name, addr, lines in chunks:
            align = 1
            for line in lines:
                m = c_layout.ALIGN.match(line)
                if m:
                    align = max(align, 1 << int(line.split()[1]))
            rows.append((kind, name, addr, align, zero_size(name, lines)))
    return rows


def symbol_rows(key):
    """[(name, value, kind)] of the address-only names splat writes."""
    import c_layout
    rows = []
    for fname, kind in SYMBOL_FILES:
        path = paths.BUILD / key / fname
        if path.exists():
            for line in path.read_text().splitlines():
                m = c_layout.ASSIGNMENT.match(line.strip())
                if m:
                    rows.append((m.group(1), int(m.group(2), 16), kind))
    return rows


PROGRAM_HEAD = ("# The program entry's constants (src/asm/entry.cpp): from .sbss's start it clears through the\n"
                "# main thread's stack, which is .stack in retail's section headers. Written by\n"
                "# matching/tools/layout.py from them.\n")


def program_text(key):
    """program.tsv: the entry's .bss start and the stack, from retail's section headers."""
    import check
    image = check.retail_image(key)
    sbss, stack = image.section(".sbss"), image.section(".stack")
    if sbss is None or stack is None:
        raise LayoutError("%s has no .sbss or .stack section" % versions.get(key)["boot"]["name"])
    rows = [("bss_start", sbss["addr"]), ("stack", stack["addr"]), ("stack_size", stack["size"])]
    return PROGRAM_HEAD + "name\tvalue\n" + "".join("%s\t%08X\n" % r for r in rows)


# What the source names by an address: a function, a global, a label of the disassembly.
ADDRESS_NAME = re.compile(r"\b(?:func|D)_[0-9A-F]{8}\b")
SOURCE_SUFFIXES = (".c", ".cpp", ".h", ".s", ".vsm")


def source_names():
    """Every address name the source (src/, include/) and the US layout's tables name. The source
    spells most of them with readable names, which matching/include/names.h turns back into the
    address names of matching/config/names/ in every unit the matching build compiles."""
    import subprocess
    import names as name_tables
    tracked = subprocess.run(["git", "ls-files", "src", "include"], cwd=ROOT, capture_output=True,
                             text=True, check=True).stdout.split()
    names = {r["symbol"] for r in name_tables.read_tables() if ADDRESS_NAME.fullmatch(r["symbol"])}
    for f in tracked:
        if f.endswith(SOURCE_SUFFIXES) and (ROOT / f).exists():     # not one deleted since the last commit
            names |= set(ADDRESS_NAME.findall(markers.text(ROOT / f)))
    us = layout_tables.layout_dir("us")
    for name in ("generated.tsv", "statics.tsv", "libcalls.tsv", "checksums.tsv"):
        names |= set(ADDRESS_NAME.findall((us / name).read_text()))
    return names


class Translation:
    """A version's address of each US address name: a function by the map's pairing, a global where
    the data check places it (matching/tools/data_check.py), anything else as matching/tools/check.py
    translates the address."""

    def __init__(self, key):
        import check
        import data_check
        self.key = key
        self.resolver = check.Resolver(key)
        self.functions = {r[3]: r[1] for r in layout_tables.read_map(paths.table(key, "map.tsv")) if r[3]}
        self.globals = data_check.us_globals()
        for row in self.globals:
            self.resolver.place(row[1], row[2])
        self.status = data_check.read_status()

    def address(self, name):
        """The version's address of a US address name, or None."""
        if name in self.functions:
            return self.functions[name]
        us = int(name.split("_")[1], 16)
        if us in self.resolver.placed:
            return self.resolver.placed[us]
        return self.resolver.translate(us)

    def name(self, name):
        """The version's address name of a US address name, a version's own name (func_eu_X) as
        func_X; None if it has none."""
        m = re.match(r"^(func|D)_%s_([0-9A-F]{8})$" % self.key, name)
        if m:
            return "%s_%s" % m.groups()
        if not ADDRESS_NAME.fullmatch(name):
            return name
        a = self.address(name)
        return None if a is None else "%s_%08X" % (name.split("_")[0], a)

    def section(self, name):
        """The version's start of a whole file's section, by c_data.tsv's row for it: where the data
        check found it (data_check.py's status), else, for one with no bytes (.bss), translated."""
        row = self.status.get(name)
        if row and row[0] != "-":
            return int(row[0], 16)
        return self.address(name)


def names_text(t):
    rows = []
    for name in sorted(source_names() | set(t.functions)):
        a = t.address(name)
        if a is not None:
            rows.append("%s\t%08X" % (name, a))
    return ("# The version's address of each name the source gives by a US address (docs/BUILDING.md),\n"
            "# written by matching/tools/layout.py.\nname\taddress\n" + "\n".join(rows) + "\n")


def files_text(t):
    """files.tsv at the version's addresses: each whole file of US's, its code range from where its
    functions are (with the functions only the version has that its unit defines), its sections
    from where the data check places them; then the whole files only the version links."""
    import version_units
    key = t.key
    us = layout_tables.read_whole_files(layout_tables.layout_dir("us") / "files.tsv")
    us_funcs = layout_tables.read_functions(layout_tables.layout_dir("us") / "functions.tsv")
    own = {}
    for name, path in version_units.own_definitions(key).items():
        m = version_units.OWN_NAME.match(name)
        if m:
            own.setdefault(str(path.relative_to(ROOT)), []).append(int(m.group(2), 16))
    sizes = {a: s for a, s, _k in layout_tables.read_functions(paths.table(key, "functions.tsv")).values()}
    at = {a: n for n, (a, _s, _k) in us_funcs.items()}
    rows, empty = {}, set()
    for f, w in us.items():
        if w["text"] == w["end"]:
            # A file with data alone: its empty code goes where the next file's starts.
            if t.functions.get(at.get(w["text"])) is None:
                raise LayoutError("%s: no function of %s pairs with US's at 0x%X" % (f, key, w["text"]))
            inside = [t.functions[at[w["text"]]]]
            empty.add(f)
        else:
            inside = [t.functions[n] for n, (a, _s, _k) in us_funcs.items() if w["text"] <= a < w["end"] and n in t.functions]
            inside += own.get(f, [])
            if not inside:
                continue    # a file the version does not link
        cols = [min(inside), min(inside) if f in empty else max(a + sizes[a] for a in inside)]
        for kind in ("rodata", "data", "bss", "except"):
            cols.append(None if w[kind] is None else t.section("D_%08X" % w[kind]))
        rows[f] = cols
    import version_src
    for f, w in version_src.only_files(key).items():
        rows[f] = [w[k] for k in ("text", "end", "rodata", "data", "bss", "except")]
    # Each file's code runs on to the next one's: the functions between two files' (the linker's
    # remnants, the original assembly) are the first's, as in US.
    order = sorted(rows, key=lambda f: (rows[f][0], f not in empty))
    code = [f for f in order if f not in empty]
    code_end = max(r[3] for r in layout_tables.read_regions(paths.table(key, "layout.tsv")) if r[0] == "code")
    for f, nxt in zip(code, code[1:] + [None]):
        end = rows[nxt][0] if nxt else code_end
        if end < rows[f][1]:
            raise LayoutError("%s's code in %s (0x%X..0x%X) runs into %s's (0x%X)" % (f, key, rows[f][0], rows[f][1], nxt, end))
        rows[f][1] = end
    lines = ["file\ttext\tend\trodata\tdata\tbss\texcept"]
    for f in order:
        lines.append("\t".join([f] + ["-" if c is None else "%08X" % c for c in rows[f]]))
    return "\n".join(lines) + "\n"


def translated_table(t, name, names, addresses=()):
    """A table of matching/layout/us/ with the address names of the columns `names` (by index), and the
    addresses of the columns `addresses`, at the version's; a row with one the version does not
    have is left out. Its comments and header stay."""
    out, header = ["# Written by matching/tools/layout.py: matching/layout/us/%s at %s's addresses." % (name, t.key)], False
    for line in (layout_tables.layout_dir("us") / name).read_text().splitlines():
        if line.startswith("#") or not header:
            header = header or not line.startswith("#")
            out.append(line)
            continue
        cols = line.split("\t")
        new = [t.name(c) if i in names else c for i, c in enumerate(cols)]
        for i in addresses:
            a = t.address("D_" + cols[i])
            new[i] = None if a is None else "%08X" % a
        if None not in new:
            out.append("\t".join(new))
    return "\n".join(out) + "\n"


def files(key):
    """{path: text} of the version's tables, from splat's output."""
    out_dir = layout_tables.layout_dir(key)
    script = paths.BUILD / key / ("%s.splat.ld" % versions.get(key)["boot"]["name"])
    if not script.exists():
        raise LayoutError("%s is missing; run python3 matching/tools/setup_asm.py --version %s" % (script.relative_to(ROOT), key))
    labels = ["section\tname\taddress\talign\tsize"] + [
        "%s\t%s\t%08X\t%d\t%s" % (k, n, a, al, "-" if s is None else "0x%X" % s) for k, n, a, al, s in label_rows(key)]
    symbols = ["name\tvalue\tkind"] + ["%s\t0x%X\t%s" % r for r in symbol_rows(key)]
    out = {out_dir / "script.ld": SCRIPT_HEAD + script.read_text(),
           out_dir / "symbols.tsv": "\n".join(symbols) + "\n",
           out_dir / "labels.tsv": "\n".join(labels) + "\n",
           out_dir / "program.tsv": program_text(key)}
    if key != versions.primary():
        t = Translation(key)
        out[out_dir / "names.tsv"] = names_text(t)
        out[out_dir / "files.tsv"] = files_text(t)
        out[out_dir / "libcalls.tsv"] = translated_table(t, "libcalls.tsv", {1})
        out[out_dir / "generated.tsv"] = translated_table(t, "generated.tsv", {2})
        out[out_dir / "checksums.tsv"] = translated_table(t, "checksums.tsv", {1}, (0, 2))
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--version", default=versions.primary(), choices=sorted(versions.versions()))
    parser.add_argument("--check", action="store_true", help="fail when layout/<version>/ is out of date")
    args = parser.parse_args(argv)
    try:
        want = files(args.version)
    except (LayoutError, OSError) as e:
        print("error: %s" % e)
        return 1
    stale = [p for p, text in want.items() if not p.exists() or p.read_text() != text]
    if args.check:
        for p in stale:
            print("%s is out of date: run python3 matching/tools/layout.py --version %s" % (p.relative_to(ROOT), args.version))
        return 1 if stale else 0
    for p in stale:
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(want[p])
        print("wrote %s" % p.relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
