# SPDX-License-Identifier: CC0-1.0
"""One header per source file, declaring the functions the file defines.

    python3 tools/headers.py write     # (re)write include/functions/*.h from the definitions
    python3 tools/headers.py check     # the headers agree with the definitions (CI)

Each C++ file of src/game/ and src/sdk/ that defines functions gets include/functions/<file>.h:
the prototype of every free function it defines, as the definition spells it, in the file's
order, with the types it names forward-declared or, where a header of include/ defines them,
that header included. A function only PAL has, which a file defines under VERSION_EU, has its
prototype there too, under `#ifdef VERSION_EU`; a function both have whose PAL definition takes
other types has PAL's prototype under `#ifdef VERSION_EU` and US's under `#else`. The functions
with C linkage come first, in an `extern "C"` block a C file can include (a struct parameter
spelled `struct T`), and the rest under `#ifdef __cplusplus`. A file that calls another file's
functions includes that file's header instead of declaring them itself, so a signature is
written once, where it is defined.
"""

import argparse
import collections
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import units  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "include" / "functions"
SOURCES = ("src/game", "src/sdk")

KEYWORDS = set("""auto bool break case char class const continue default delete do double else enum
extern float for goto if inline int long new operator private protected public register return
short signed sizeof static struct switch template this typedef union unsigned virtual void volatile
while __attribute__ __inline__ __restrict __extension__ mode TI""".split())
BUILTIN = set("s8 u8 s16 u16 s32 u64 s64 u32 f32 sptr uptr".split())
SKIP_START = ("#", "//", "/*", " ", "\t", "}", "{", "static ", "typedef ", "struct ", "class ",
              "union ", "enum ", "namespace ", "template ", "return ", "inline ", "using ")
IDENT = re.compile(r"[A-Za-z_]\w*")
# The most lines a signature takes.
MAX_SIGNATURE_LINES = 12


def sources():
    out = []
    for d in SOURCES:
        out += sorted((ROOT / d).glob("*.cpp"))
    return out


def header_of(src):
    return OUT / (Path(src).stem + ".h")


def strip_comments(s):
    return re.sub(r"/\*.*?\*/", "", re.sub(r"//[^\n]*", "", s), flags=re.S)


def items(path, key=None):
    """[(kind 'def' or 'decl', name, signature text, first line, last line, linkage C)] of the
    file-scope functions declared or defined in the first column, as the version compiles the file
    (US by default: code written for another version alone, under its macro, is not read;
    tools/units.py)."""
    lines = units.view(path.read_text(errors="replace"), key or units.PRIMARY).split("\n")
    out = []
    c_block = 0
    i = 0
    while i < len(lines):
        line = lines[i]
        if re.match(r'extern "C"\s*\{', line):
            c_block += 1
            i += 1
            continue
        if c_block and line.startswith("}"):
            c_block -= 1
            i += 1
            continue
        if not line or line.startswith(SKIP_START):
            i += 1
            continue
        # A parenthesis in a trailing comment (a global's note) is not a parameter list.
        text = strip_comments(line)
        if "(" not in text:
            i += 1
            continue
        # Join lines until the parameter list's parentheses close.
        j = i
        open_at = text.find("(")
        end = close_of(text, open_at)
        while end < 0 and j + 1 < len(lines) and j - i < MAX_SIGNATURE_LINES:
            j += 1
            text += " " + strip_comments(lines[j]).strip()
            end = close_of(text, open_at)
        if end < 0:
            i += 1      # not a signature: an expression that goes on, or a parenthesis in a string
            continue
        text = text.rstrip()
        rest = text[end + 1:].strip()
        nxt = lines[j + 1].strip() if j + 1 < len(lines) else ""
        if rest.endswith(";") and rest[:-1].strip() in ("", "const"):
            kind = "decl"
        elif rest == "{" or rest.startswith("{") or (rest == "" and nxt.startswith("{")):
            kind = "def"
        else:
            i = j + 1
            continue
        head = text[:text.find("(")]
        m = re.search(r"([A-Za-z_]\w*)\s*$", head)
        if not m or "::" in head or "operator" in head or "=" in head.split("(")[0]:
            i = j + 1
            continue
        sig = text[:end + 1]
        linkage = c_block > 0 or sig.startswith('extern "C"')
        sig = re.sub(r'^extern "C"\s*', "", sig)
        sig = re.sub(r"^extern\s+", "", sig)
        out.append((kind, m.group(1), " ".join(sig.split()), i, j, linkage))
        i = j + 1
    return out


def close_of(text, at):
    """The index of the parenthesis closing the one at `at`, or -1."""
    depth = 0
    for k in range(at, len(text)):
        if text[k] == "(":
            depth += 1
        elif text[k] == ")":
            depth -= 1
            if depth == 0:
                return k
    return -1


def type_names(sig, fname):
    """The identifiers of a signature that name types (not keywords, builtins, parameter names
    or the function)."""
    inside = sig[sig.find("(") + 1:sig.rfind(")")]
    params = set()
    for p in split_params(inside):
        p = p.strip()
        if "(" in p:      # a function pointer: (*name)(...)
            m = re.search(r"\(\s*\*\s*(\w+)\s*\)", p)
            if m:
                params.add(m.group(1))
            continue
        m = re.search(r"([A-Za-z_]\w*)\s*(\[[^\]]*\])?\s*$", p)
        if m and len(IDENT.findall(p)) > 1:
            params.add(m.group(1))
    out = []
    for m in IDENT.finditer(sig):
        t = m.group(0)
        if sig[max(0, m.start() - 2):m.start()] == "::":
            continue
        if t in KEYWORDS or t in BUILTIN or t in params or t == fname or t in out:
            continue
        out.append(t)
    return out


def split_params(s):
    out, depth, cur = [], 0, ""
    for ch in s:
        if ch in "(<":
            depth += 1
        elif ch in ")>":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur)
    return out


def include_types():
    """{type name: (header, key)} for the types the headers of include/ define: key is the
    class-key a forward declaration uses (struct, union), or None for a name only its header
    can declare (a typedef, an enum, a namespace)."""
    out = {}
    for h in sorted((ROOT / "include").glob("*.h")):
        text = strip_comments(h.read_text(errors="replace"))
        rel = h.name
        for m in re.finditer(r"\b(struct|class|union|enum|namespace)\s+(?:__attribute__\s*\(\(.*?\)\)\s*)?([A-Za-z_]\w*)\s*(?::[^;{]*)?\{", text):
            key = {"struct": "struct", "class": "struct", "union": "union"}.get(m.group(1))
            out.setdefault(m.group(2), (rel, key))
        for m in re.finditer(r"\btypedef\b[^;]*?\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:__attribute__\s*\(\(.*?\)\)\s*)?;", text):
            out[m.group(1)] = (rel, None)
        for m in re.finditer(r"\btypedef\b[^;]*\(\s*\*\s*([A-Za-z_]\w*)\s*\)", text):
            out[m.group(1)] = (rel, None)
    return out


def local_typedefs(path):
    """The names a source file defines by typedef (which a forward declaration cannot name)."""
    text = strip_comments(path.read_text(errors="replace"))
    out = set(m.group(1) for m in re.finditer(r"\btypedef\b[^;]*?\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:__attribute__\s*\(\(.*?\)\)\s*)?;", text))
    out |= set(m.group(1) for m in re.finditer(r"\btypedef\b[^;]*\(\s*\*\s*([A-Za-z_]\w*)\s*\)", text))
    out |= set(m.group(1) for m in re.finditer(r"\benum\s+([A-Za-z_]\w*)", text))
    return out


def shape(sig):
    """A signature's return type and parameter types: its parameter names (type_names' rule),
    default arguments and spaces left out, so that two spellings of one function's types are equal."""
    params = []
    for p in split_params(sig[sig.find("(") + 1:sig.rfind(")")]):
        p = re.sub(r"=.*$", "", p).strip()
        m = None if "(" in p else re.search(r"([A-Za-z_]\w*)\s*(\[[^\]]*\])?\s*$", p)
        if m and len(IDENT.findall(p)) > 1:
            p = p[:m.start(1)] + (m.group(2) or "")
        params.append(re.sub(r"\s", "", p))
    return returns(sig), tuple(p for p in params if p != "void")


def definitions():
    """{source: [(name, signature, linkage)]} for the free functions each file defines for NTSC-U;
    {source: {version: ([rows], {name: row})}} for what a file defines for another version under
    its macro (VERSION_EU): the functions only that version has, and the version's definitions of
    functions both have that take other types there; and {name: source}."""
    defs, own, where = collections.OrderedDict(), {}, {}
    for src in sources():
        rows = []
        for kind, name, sig, _, _, linkage in items(src):
            if kind != "def" or name in where:
                continue
            rows.append((name, sig, linkage))
            where[name] = src
        if rows:
            defs[src] = rows
    primary = set(where)
    for src in sources():
        if "VERSION_" not in src.read_text():
            continue
        shapes = {name: shape(sig) for name, sig, _ in defs.get(src, [])}
        for key in units.VERSIONS:
            if key == units.PRIMARY:
                continue
            mine, other = [], {}
            for kind, name, sig, _, _, linkage in items(src, key):
                if kind != "def":
                    continue
                if name not in primary and name not in where:
                    mine.append((name, sig, linkage))
                    where[name] = src
                elif name in shapes and shape(sig) != shapes[name] and name not in other:
                    other[name] = (name, sig, linkage)
            if mine or other:
                own.setdefault(src, {})[key] = (mine, other)
    return defs, own, where


def exportable(src, rows, inc):
    """The rows whose types a header can name, with the forward declarations and includes they
    need. A struct or union is forward-declared, so a header pulls in no class header; a
    typedef, enum or namespace of include/ brings its header. A type the file only typedefs
    cannot be named outside it, and its functions stay out of the header."""
    local = local_typedefs(src)
    text = strip_comments(Path(src).read_text(errors="replace"))
    ok, fwd, includes = [], set(), set()
    for sym, sig, linkage in rows:
        name = sig[:sig.find("(")].split()[-1].lstrip("*&")
        tys = type_names(sig, name)
        if any(t in local and t not in inc for t in tys):
            continue
        for t in tys:
            if t in inc:
                header, key = inc[t]
            else:
                m = re.search(r"\b(struct|class|union)\s+%s\b" % re.escape(t), text)
                header, key = None, "union" if m and m.group(1) == "union" else "struct"
            if key is not None and header is not None and re.search(r"\b%s::" % re.escape(t), sig):
                key = None  # a type nested in it (Vu0::Vec) needs its whole definition
            if key is None:
                includes.add(header)
            else:
                fwd.add((key, t))
        ok.append((sym, sig, linkage))
    return ok, fwd, includes


def header_text(src, rows, fwd, includes, own=(), c_part=None):
    """The header's text: the prototypes of `rows`, with, for each (key, rows only that version has,
    {symbol: the version's own row of one of `rows`}, forward declarations, includes) of `own`, the
    version's own prototype of a row under its macro, then the functions only that version has.

    c_part: (rows, fwd, includes, own) of the functions with C linkage, in the same form, for a
    file that defines any. They come first, in an `extern "C"` block a C file can include too
    (its struct parameters spelled `struct T`); the rest is under `#ifdef __cplusplus`."""
    rel = Path(src).relative_to(ROOT).as_posix()
    guard = "FUNCTIONS_%s_H" % re.sub(r"\W", "_", Path(src).stem).upper()
    lines = ["// SPDX-License-Identifier: CC0-1.0",
             "// The functions %s defines, as its definitions spell them." % rel,
             "// Generated by tools/headers.py write; do not edit.",
             "#ifndef " + guard, "#define " + guard, "", '#include "common.h"']
    if c_part is None:
        lines += section(rows, fwd, includes, own, {"common.h", "names.h"}, set())
        return "\n".join(lines + ["", "#endif", ""])
    c_rows, c_fwd, c_includes, c_own = c_part
    lines += section(c_rows, c_fwd, c_includes, c_own, {"common.h", "names.h"}, set(), elaborate=True)
    lines += ["#ifdef __cplusplus", "}"]
    if rows or any(mine or other for _k, mine, other, _f, _i in own):
        seen = c_includes | {h for v in c_own for h in v[4]} | {"common.h", "names.h"}
        seen_fwd = c_fwd | {kt for v in c_own for kt in v[3]}
        lines += section(rows, fwd, includes, own, seen, seen_fwd)
    lines += ["#endif", "", "#endif", ""]
    return "\n".join(lines)


def section(rows, fwd, includes, own, seen, seen_fwd, elaborate=False):
    """The lines of one part of a header (header_text): its includes and forward declarations not
    yet written (`seen`, `seen_fwd`), then its prototypes. `elaborate`: the C part, whose
    prototypes go in an `extern "C"` block, a struct named `struct T` (as C needs)."""
    lines = []
    for h in sorted(includes - seen):
        lines.append('#include <%s>' % h)
    lines.append("")
    new_fwd = sorted(fwd - seen_fwd, key=lambda kt: kt[1])
    for key, t in new_fwd:
        lines.append("%s %s;" % (key, t))
    if new_fwd:
        lines.append("")
    named = {t: key for key, t in fwd | {kt for v in own for kt in v[3]}}

    def prototype(row):
        if not elaborate:
            return ('extern "C" ' if row[2] else "") + row[1] + ";"
        sig = row[1]
        for t, key in named.items():
            sig = re.sub(r"(?<!struct )(?<!union )\b%s\b(?=\s*\*)" % re.escape(t), "%s %s" % (key, t), sig)
        return sig + ";"
    for key, _mine, _other, mine_fwd, mine_includes in own:
        extra = ['#include <%s>' % h for h in sorted(mine_includes - includes - seen)]
        extra += ["%s %s;" % (k, t) for k, t in sorted(mine_fwd - fwd - seen_fwd, key=lambda kt: kt[1])]
        if extra:
            lines += ["#ifdef VERSION_%s" % key.upper()] + extra + ["#endif", ""]
    if elaborate:
        lines += ["#ifdef __cplusplus", 'extern "C" {', "#endif"]
    for row in rows:
        theirs = [(key, other[row[0]]) for key, _mine, other, _f, _i in own if row[0] in other]
        for key, other_row in theirs:
            lines += ["#ifdef VERSION_%s" % key.upper(), prototype(other_row), "#else"]
        lines.append(prototype(row))
        lines += ["#endif"] * len(theirs)
    for key, mine, _other, _f, _i in own:
        if mine:
            lines += ["", "#ifdef VERSION_%s" % key.upper()] + [prototype(row) for row in mine] + ["#endif"]
    return lines


def split_linkage(src, rows, own, inc):
    """(the C++ part, the C part) of a header: each (rows, fwd, includes, own) as exportable and
    generate make them, the C part None when the file defines no function with C linkage."""
    def part(keep):
        ok, fwd, includes = exportable(src, [r for r in rows if keep(r)], inc)
        versions = []
        for key, mine, other, _f, _i in own:
            mine = [r for r in mine if keep(r)]
            other = {s: r for s, r in other.items() if keep(r)}
            mine, mine_fwd, mine_includes = exportable(src, mine, inc)
            other_ok, other_fwd, other_includes = exportable(src, list(other.values()), inc)
            if mine or other_ok:
                versions.append((key, mine, {r[0]: r for r in other_ok}, mine_fwd | other_fwd,
                                 mine_includes | other_includes))
        return ok, fwd, includes, versions
    if not any(r[2] for r in rows) and not any(r[2] for v in own for r in list(v[1]) + list(v[2].values())):
        return part(lambda r: True), None
    return part(lambda r: not r[2]), part(lambda r: r[2])


def generate():
    inc = include_types()
    defs, own, where = definitions()
    texts, exported = {}, {}
    generate.forward = {}
    for src in list(defs) + [s for s in own if s not in defs]:
        ok, fwd, includes = exportable(src, defs.get(src, []), inc)
        versions_own = []
        for key, (mine, other) in sorted(own.get(src, {}).items()):
            mine, mine_fwd, mine_includes = exportable(src, mine, inc)
            other_ok, other_fwd, other_includes = exportable(src, list(other.values()), inc)
            if mine or other_ok:
                versions_own.append((key, mine, {r[0]: r for r in other_ok}, mine_fwd | other_fwd,
                                     mine_includes | other_includes))
                exported.update({sym: src for sym, _, _ in mine})
        if not ok and not versions_own:
            continue
        cxx, c_part = split_linkage(src, ok, versions_own, inc)
        texts[header_of(src)] = header_text(src, *cxx, c_part=c_part)
        generate.forward[header_of(src)] = {n for _, n in fwd} | {n for v in versions_own for _, n in v[3]}
        for sym, _, _ in ok:
            exported[sym] = src
    return texts, exported


def cmd_write(_):
    texts, _ = generate()
    OUT.mkdir(exist_ok=True)
    for p in OUT.glob("*.h"):
        if p not in texts:
            p.unlink()
    for p, t in texts.items():
        if not p.exists() or p.read_text() != t:
            p.write_text(t)
    print("wrote %d headers in %s" % (len(texts), OUT.relative_to(ROOT)))


def cmd_check(_):
    texts, _ = generate()
    bad = [p for p, t in texts.items() if not p.exists() or p.read_text() != t]
    bad += [p for p in OUT.glob("*.h") if p not in texts]
    for p in bad:
        print("stale: %s (run tools/headers.py write)" % p.relative_to(ROOT))
    if bad:
        sys.exit(1)
    print("ok: %d headers" % len(texts))


def returns(sig):
    """A signature's return type, spaces removed (`static`, `inline` and `extern` dropped)."""
    head = sig[:sig.find("(")]
    head = head[:len(head) - len(re.search(r"\w+\s*$", head).group(0))]
    return re.sub(r"\b(static|inline|extern)\b|\s", "", head)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("write")
    sub.add_parser("check")
    args = ap.parse_args(argv)
    {"write": cmd_write, "check": cmd_check}[args.cmd](args)


if __name__ == "__main__":
    main()
