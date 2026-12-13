# SPDX-License-Identifier: CC0-1.0
"""The assembly markers of the whole files, which the matching build puts back into src/.

    python3 matching/tools/markers.py check    # every marker still finds its place in src/

A whole file of retail (matching/layout/us/files.tsv) holds, between its C functions, functions
that are not C: hand-written assembly (`ASM_FUNC(func_X);`) and the bytes the linker left of a
stripped function (`LINKER_REMNANT(func_X);`, or `LINKER_REMNANT_AFTER_INIT(func_X);` for one GCC
writes out after the file's static initializer). The matching build includes each from the
disassembly at its place (matching/include/asm_func.h). The game's source in src/ does not name
them: this table (matching/config/markers.tsv) says where each goes.

A row places one run of lines that src/ leaves out: `block`, the lines (markers and the blank lines
around them) that follow the code line `anchor`, the `occurrence`-th line of the file's code with
that text (comments and blank lines aside), where src/ now has `rest`. `next` is the code line
that follows, which must still follow. In both strings `\\n` is a line break.
"""

import re
import sys
from functools import lru_cache
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import versions  # noqa: E402

ROOT = paths.ROOT
TABLE = paths.CONFIG / "markers.tsv"
COLUMNS = ["file", "anchor", "occurrence", "next", "block", "rest"]
MARKER = re.compile(r"^(INCLUDE_ASM|ASM_FUNC|LINKER_REMNANT_AFTER_INIT|LINKER_REMNANT|INCLUDE_RODATA|INCLUDE_DATA)"
                    r"\(\s*(\w+)\s*\);$")


class MarkerError(Exception):
    pass


def escape(text):
    return text.replace("\\", "\\\\").replace("\n", "\\n").replace("\t", "\\t")


def unescape(text):
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), text)


def code_lines(text):
    """[(line index, the line's code with comments taken out and spaces trimmed)] of the lines
    that hold any code."""
    out, in_block = [], False
    for i, line in enumerate(text.split("\n")):
        code, j = [], 0
        while j < len(line):
            if in_block:
                end = line.find("*/", j)
                if end < 0:
                    j = len(line)
                    continue
                in_block, j = False, end + 2
            elif line.startswith("/*", j):
                in_block, j = True, j + 2
            elif line.startswith("//", j):
                break
            elif line[j] in "\"'":
                q, k = line[j], j + 1
                while k < len(line) and line[k] != q:
                    k += 2 if line[k] == "\\" else 1
                code.append(line[j:k + 1])
                j = k + 1
            else:
                code.append(line[j])
                j += 1
        stripped = "".join(code).strip()
        if stripped:
            out.append((i, stripped))
    return out


@lru_cache(maxsize=None)
def rows():
    """{file: [row dict]} of the table."""
    out = {}
    if not TABLE.exists():
        return out
    lines = TABLE.read_text().splitlines()
    header = next(n for n, line in enumerate(lines) if not line.startswith("#"))
    for n, line in enumerate(lines[header + 1:], header + 2):
        if not line or line.startswith("#"):
            continue
        r = dict(zip(COLUMNS, line.split("\t")))
        r.update(occurrence=int(r["occurrence"]), block=unescape(r["block"]), rest=unescape(r["rest"]),
                 anchor=unescape(r["anchor"]), next=unescape(r["next"]), line=n)
        out.setdefault(r["file"], []).append(r)
    return out


def rel_of(path):
    """A source's path as the table names it (src/...), or None for a file outside src/."""
    path = Path(path).resolve()
    try:
        return path.relative_to(ROOT).as_posix()
    except ValueError:
        return None


def restore(rel, text, strict=True):
    """`text` (the file `rel` of src/, or a candidate for it) with its markers back in place. Not
    strict, a marker whose anchor the text no longer has is left out (a near miss holds a few of
    the file's functions)."""
    placed = []
    lines = text.split("\n")
    code = code_lines(text)
    following = {i: (code[k + 1][1] if k + 1 < len(code) else None) for k, (i, _c) in enumerate(code)}
    for r in rows().get(rel, []):
        hits = [i for i, c in code if c == r["anchor"]]
        # The one anchor line its next code line names (none: the file's last), wherever the
        # edits around it moved it; else the anchor's occurrence.
        named = [i for i in hits if following[i] == (r["next"] or None)]
        if len(named) == 1:
            placed.append((named[0], r))
            continue
        if len(hits) < r["occurrence"]:
            if strict:
                raise MarkerError("%s: no %s line %r for %s (%s:%d)"
                                  % (rel, _ordinal(r["occurrence"]), r["anchor"], r["block"].strip(), TABLE, r["line"]))
            continue
        placed.append((hits[r["occurrence"] - 1], r))
    # Last first, so that earlier line numbers stay put.
    for at, r in sorted(placed, key=lambda p: p[0], reverse=True):
        after = "\n".join(lines[at + 1:])
        nxt = next((c for i, c in code_lines(after)), None)
        if not after.startswith(r["rest"]) or (r["next"] and nxt != r["next"]):
            if strict:
                raise MarkerError("%s: the lines after %r are not what %s:%d expects (%r, then %r)"
                                  % (rel, r["anchor"], TABLE.name, r["line"], r["rest"], r["next"]))
            continue
        lines = lines[:at + 1] + (r["block"] + after[len(r["rest"]):]).split("\n")
    return "\n".join(lines)


def _ordinal(n):
    return "%d%s" % (n, "th" if 10 <= n % 100 < 20 else {1: "st", 2: "nd", 3: "rd"}.get(n % 10, "th"))


def text(path):
    """A file's text as the matching build compiles it: with its markers."""
    path = Path(path)
    rel = rel_of(path)
    raw = versions.source_file(path).read_text(errors="replace")
    return restore(rel, raw) if rel in rows() else raw


def markers(text_):
    """[(marker, name)] of a unit's markers, in order."""
    return [m.groups() for m in map(MARKER.match, text_.split("\n")) if m]


def problems():
    out = []
    for rel in sorted(rows()):
        path = ROOT / rel
        if not path.exists():
            out.append("%s: no such file" % rel)
            continue
        try:
            restore(rel, path.read_text())
        except MarkerError as e:
            out.append(str(e))
    return out


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv != ["check"]:
        print(__doc__.split("\n\n")[1])
        return 2
    errs = problems()
    for e in errs:
        print(e)
    print("%d problem(s)" % len(errs))
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
