# SPDX-License-Identifier: CC0-1.0
"""What the build of the game needs to know of retail's layout, so that it builds from the
repository alone: layout/us/script.ld, symbols.tsv and labels.tsv.

    python3 matching/tools/layout.py           # writes them
    python3 matching/tools/layout.py --check   # fails when they are out of date

The build (docs/BUILDING.md) takes no code or data from a disassembly, but its link still follows
retail's layout, which the matching build reads from splat's output. The facts it needs are
written here from that output, as three files (never retail's bytes):

- script.ld: splat's linker script, the skeleton tools/c_layout.py fills in: the output
  sections, their order and retail's addresses, and the objects it replaces.
- symbols.tsv: the names splat gives addresses outside its labels (hardware registers, the VU
  microprograms' entries, the stack, a function inside another), with their values.
- labels.tsv: every label of retail's .rodata, .data and .bss, in order, with its address and
  the alignment the disassembly gives it; and, where every byte of it is zero, its size. A label
  no C global covers is defined by the build from this row as zeros (all of .bss's are); one
  that holds anything else (size `-`) cannot be, and the build fails if it would need it.

Writing or checking needs the disc's disassembly (matching/tools/setup_asm.py); the build reads
only these files (tools/layout_tables.py).
"""

import argparse
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
CONFIG = versions.LAYOUT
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


def label_rows():
    """[(section, name, address, align in bytes, size or None)] of retail's data labels."""
    import c_layout
    import rebuild
    rows = []
    for kind in KINDS:
        _, chunks = rebuild.split_data("us", kind)
        for name, addr, lines in chunks:
            align = 1
            for line in lines:
                m = c_layout.ALIGN.match(line)
                if m:
                    align = max(align, 1 << int(line.split()[1]))
            rows.append((kind, name, addr, align, zero_size(name, lines)))
    return rows


def symbol_rows():
    """[(name, value, kind)] of the address-only names splat writes."""
    import c_layout
    rows = []
    for fname, kind in SYMBOL_FILES:
        path = paths.BUILD / "us" / fname
        if path.exists():
            for line in path.read_text().splitlines():
                m = c_layout.ASSIGNMENT.match(line.strip())
                if m:
                    rows.append((m.group(1), int(m.group(2), 16), kind))
    return rows


def files():
    """{path: text} of the three files, from splat's output."""
    script = paths.BUILD / "us" / ("%s.splat.ld" % versions.get("us")["boot"]["name"])
    if not script.exists():
        raise LayoutError("%s is missing; run python3 matching/tools/setup_asm.py --version us" % script.relative_to(ROOT))
    labels = ["section\tname\taddress\talign\tsize"] + [
        "%s\t%s\t%08X\t%d\t%s" % (k, n, a, al, "-" if s is None else "0x%X" % s) for k, n, a, al, s in label_rows()]
    symbols = ["name\tvalue\tkind"] + ["%s\t0x%X\t%s" % r for r in symbol_rows()]
    return {CONFIG / "script.ld": SCRIPT_HEAD + script.read_text(),
            CONFIG / "symbols.tsv": "\n".join(symbols) + "\n",
            CONFIG / "labels.tsv": "\n".join(labels) + "\n"}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true", help="fail when layout/us/ is out of date")
    args = parser.parse_args(argv)
    try:
        want = files()
    except (LayoutError, OSError) as e:
        print("error: %s" % e)
        return 1
    stale = [p for p, text in want.items() if not p.exists() or p.read_text() != text]
    if args.check:
        for p in stale:
            print("%s is out of date: run python3 matching/tools/layout.py" % p.relative_to(ROOT))
        return 1 if stale else 0
    CONFIG.mkdir(parents=True, exist_ok=True)
    for p in stale:
        p.write_text(want[p])
        print("wrote %s" % p.relative_to(ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
