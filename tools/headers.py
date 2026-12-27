# SPDX-License-Identifier: CC0-1.0
"""One header per source file, declaring the functions and globals the file defines.

    python3 tools/headers.py write     # (re)write include/functions/*.h from the definitions
    python3 tools/headers.py check     # the headers agree with the definitions (CI)
    python3 tools/headers.py left      # the definitions no header declares, each with the reason

Each file of src/game/, src/sdk/, src/libm/ and src/asm/ written in C or C++ gets
include/functions/<file>.h: the prototype of every free function it defines, as the definition
spells it, in the file's order (noreturn where the file's own prototype of it says so), then an
`extern` declaration of every global it defines (a `g_` name at file scope, not static), as the
definition spells it, but for the few VIEWED ones. The types they name are forward-declared or,
where a header of include/ defines them, that header included; a global's type that is no pointer
always is (an object declared with an incomplete type is read as unaligned), after the prototypes,
so that the type's header can include this one for an inline function. A global that a header of
include/ declares itself is left to that header, which is included in its place: the headers of the
screen elements, the element stack and the memory card declare theirs ahead of the type, as the
original did (matching/docs/toolchain/reloads-and-stores.md, "An object declared before its type is
complete"). The files of src/sdk/ and src/asm/ with one name are the halves of one module (its
compiled C, and the functions of it the original wrote in assembly) and share one header. A function
or global only PAL has, which a file defines under VERSION_EU, is declared there too, under `#ifdef
VERSION_EU`; one both have whose PAL definition takes other types has PAL's declaration under
`#ifdef VERSION_EU` and US's under `#else`. The functions with C linkage (all of a C file's) come
first, in an `extern "C"` block a C file can include (a struct parameter spelled `struct T`), and
the rest under `#ifdef __cplusplus`. A file that calls another file's functions or reads its globals
includes that file's header instead of declaring them itself, so a declaration is written once,
where it is defined (`check` finds the ones that are written again). A definition is read when its
type is not spelled with `struct`, `class`, `union` or `enum`.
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
# The C files: the libraries', the math library's and the C of src/asm/ (all C linkage).
C_SOURCES = ("src/sdk", "src/libm", "src/asm")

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
# Globals their users declare themselves, in a view the definition does not have and retail's code
# needs: sound_system.cpp reads g_soundEntries as writable (as a const table, its loads would move
# past the stores around them) and exception.cpp calls g_terminateHandler's functions as not
# returning, where throw.c does not.
VIEWED = {"g_soundEntries", "g_terminateHandler"}
# Functions a source declares itself though a header does (matching/docs/VERSIONS.md, rule 4).
OWN_DECLARATIONS = {
    ("src/game/script_builtins.cpp", "CopyBytes"),
    ("src/game/binocucom.cpp", "SetBinocucomState"),
    ("src/game/binocucom.cpp", "SetBinocucomSubject"),
    ("src/game/binocucom.cpp", "GetBinocucomReticleCenter"),
}
# A file's own prototype of a function it defines, with attributes: its noreturn, which callers
# need, the header's prototype carries too.
OWN_PROTOTYPE = re.compile(
    r"\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*((?:__attribute__\s*\(\((?:[^()]|\([^()]*\))*\)\)\s*)+);")
# {function: its attributes}, as definitions finds them.
ATTRIBUTES = {}
# {function or global: (its source, why no header declares it)}, as generate finds them.
LEFT = {}


def sources():
    out = []
    for d in SOURCES:
        out += sorted((ROOT / d).glob("*.cpp"))
    for d in C_SOURCES:
        out += sorted((ROOT / d).glob("*.c"))
    out += sorted((ROOT / "src" / "asm").glob("*.cpp"))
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
    c_file = path.suffix == ".c"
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
        elif re.fullmatch(r"return\s+[A-Za-z_]\w*", rest) and nxt.startswith("{"):
            kind = "def"    # g++'s named return value: `T F(args) return r` before the body
        else:
            i = j + 1
            continue
        head = text[:text.find("(")]
        m = re.search(r"([A-Za-z_]\w*)\s*$", head)
        if not m or "::" in head or "operator" in head or "=" in head.split("(")[0]:
            i = j + 1
            continue
        sig = text[:end + 1]
        linkage = c_file or c_block > 0 or sig.startswith('extern "C"')
        sig = re.sub(r'^extern "C"\s*', "", sig)
        sig = re.sub(r"^extern\s+", "", sig)
        out.append((kind, m.group(1), " ".join(sig.split()), i, j, linkage))
        i = j + 1
    return out


ATTRIBUTE = re.compile(r"__attribute__\s*\(\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\)\)")
NUMERIC = re.compile(r"^[\s0-9A-Fa-fxXuUlL+\-*/%()<>|&~]*$")


def code_only(text):
    """`text` with its comments, preprocessor lines and the contents of its string and character
    literals removed (a literal stays as an empty pair of quotes)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            out.append(" ")
            i = n if j < 0 else j + 2
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(c + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    lines, cont = [], False
    for line in "".join(out).split("\n"):
        directive = cont or line.lstrip().startswith("#")
        cont = directive and line.rstrip().endswith("\\")
        lines.append("" if directive else line)
    return "\n".join(lines)


def file_scope_statements(text):
    """The statements at file scope of `text` (code_only's), each joined on one line: a
    declaration or definition ending in ';', or a function's body. `extern "C" { ... }` is seen
    through."""
    out, cur, depth, opened = [], [], 0, []
    for c in text:
        if c == "{":
            head = "".join(cur).strip()
            if depth == 0 and re.fullmatch(r'extern\s*""', head):
                opened.append("transparent")
                cur = []
                continue
            depth += 1
            cur.append(c)
        elif c == "}":
            if depth == 0 and opened:
                opened.pop()
                cur = []
                continue
            depth -= 1
            cur.append(c)
            if depth == 0:
                head = "".join(cur).split("{", 1)[0]
                top_eq = "=" in head.replace("==", "")
                if "(" in head and not top_eq and not re.match(r"\s*(struct|class|union|enum|namespace)\b", head):
                    out.append(" ".join("".join(cur).split()))
                    cur = []
        elif c == ";" and depth == 0:
            out.append(" ".join("".join(cur).split()) + ";")
            cur = []
        else:
            cur.append(c)
    return out


def local_macros(text):
    """{name: value} of the object-like macros a file defines."""
    out = {}
    for m in re.finditer(r"^\s*#\s*define\s+([A-Za-z_]\w*)[ \t]+([^\n]*?)\s*(?://.*)?$", text, re.M):
        out[m.group(1)] = re.sub(r"/\*.*?\*/", "", m.group(2)).strip()
    return out


def include_macros():
    """{name: header} for the object-like macros and the enumerators the headers of include/
    define (the constants an array bound can name)."""
    out = {}
    for h in sorted((ROOT / "include").glob("*.h")):
        raw = h.read_text(errors="replace")
        for m in re.finditer(r"^\s*#\s*define\s+([A-Za-z_]\w*)[ \t]", raw, re.M):
            out.setdefault(m.group(1), h.name)
        for body in re.findall(r"\benum\b[^{;]*\{([^}]*)\}", strip_comments(raw)):
            for m in re.finditer(r"(?:^|,)\s*([A-Za-z_]\w*)", body):
                out.setdefault(m.group(1), h.name)
    return out


def resolve_size(expr, local, macros, depth=0):
    """(the array size `expr` as a header can spell it, the headers it needs), or None: the
    names of include/'s headers stay (their header included), a macro of the file itself is
    replaced by its value."""
    expr = expr.strip()
    if NUMERIC.match(expr):
        return expr, set()
    needs, parts, pos = set(), [], 0
    for m in IDENT.finditer(expr):
        name = m.group(0)
        parts.append(expr[pos:m.start()])
        pos = m.end()
        if name == "sizeof":
            parts.append(name)
        elif name in macros:
            parts.append(name)
            needs.add(macros[name])
        elif name in local and depth < 8:
            sub = resolve_size(local[name], local, macros, depth + 1)
            if sub is None:
                return None
            parts.append("(%s)" % sub[0] if not NUMERIC.match(sub[0]) or " " in sub[0].strip() else sub[0])
            needs |= sub[1]
        else:
            parts.append(name)       # a type in sizeof(T): its header is found with the types
    parts.append(expr[pos:])
    return "".join(parts), needs


def declared_in_include():
    """{global: header} of the globals the headers of include/ declare themselves."""
    out = {}
    for h in sorted((ROOT / "include").glob("*.h")):
        for m in re.finditer(r"^extern\s[^;()]*?\b(g_\w+)\s*(?:\[[^\]]*\]\s*)*;", h.read_text(errors="replace"), re.M):
            out[m.group(1)] = h.name
    return out


# A global built with constructor arguments: `GsColor g_x(0x2F, 0x72, 0x3E, 0x80)`.
CONSTRUCTED = re.compile(r"([\w:\s]+\bg_\w+)\s*\(.*\)", re.S)


def data_items(path, key=None):
    """[(name, declaration)] of the globals a file defines for the version (a `g_` name at file
    scope, not static): the definition's text up to its initializer or its constructor's arguments,
    its attributes but its alignment and `extern` left out, as an `extern` declaration."""
    out = []
    text = code_only(units.view(path.read_text(errors="replace"), key or units.PRIMARY))
    for st in file_scope_statements(text):
        if not st.endswith(";") or re.match(r"(typedef|template|using|namespace|static|enum|friend)\b", st):
            continue
        head, depth, cut = st[:-1], 0, None
        for k, ch in enumerate(head):
            if ch in "([{":
                depth += 1
            elif ch in ")]}":
                depth -= 1
            elif ch == "=" and depth == 0 and head[k + 1:k + 2] != "=":
                cut = k
                break
        has_init = cut is not None
        raw = head[:cut] if has_init else head
        # its alignment stays: a declaration after the definition without it would lower a common's
        # alignment to the type's own (GCC 2.95), and the readers learn it
        aligned = [a for a in ATTRIBUTE.findall(raw) if re.search(r"\baligned\b", a)]
        head = ATTRIBUTE.sub("", raw).strip()
        if "{" in head or re.search(r"\bstatic\b", head):
            continue
        if head.startswith("extern") and not has_init:
            continue
        head = re.sub(r'^extern\s*(""\s*)?', "", head).strip()
        constructed = CONSTRUCTED.fullmatch(head)
        if constructed:
            head = constructed.group(1)
        m = re.search(r"\(\s*\*\s*(g_\w+)\s*((?:\[[^\]]*\])*)\s*\)\s*\(", head)
        if not m:
            if "(" in re.sub(r"\[[^\]]*\]|\bsizeof\s*\([^)]*\)", "", head):
                continue
            m = re.search(r"\b(g_\w+)\s*((?:\[[^\]]*\])*)\s*$", head)
        several = "," in re.sub(r"\([^)]*\)|\[[^\]]*\]", "", head)
        if not m or several or m.group(1) in VIEWED:
            if m:
                LEFT[m.group(1)] = (path, "defined with others in one statement" if several else
                                    "its users declare it (VIEWED)")
            continue
        out.append((m.group(1), " ".join(head.split()) + "".join(" " + a for a in aligned)))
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
    can declare (a typedef, an enum, a namespace). include_types.c_typedefs: the structs a header
    defines C's way (`typedef struct T { ... } T;`)."""
    out = {}
    include_types.c_typedefs = set()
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
        for m in re.finditer(r"\btemplate\s*<[^>]*>\s*(?:struct|class|union)\s+([A-Za-z_]\w*)", text):
            out[m.group(1)] = (rel, None)    # a template is named with its arguments: its header
        include_types.c_typedefs |= set(re.findall(r"\btypedef\s+(?:struct|union)\s+([A-Za-z_]\w*)\s*\{", text))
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
    ATTRIBUTES.clear()
    for src in sources():
        rows = []
        for kind, name, sig, _, _, linkage in items(src):
            if kind != "def":
                continue
            if name in where:
                LEFT[name] = (src, "another function has the name, in %s" % where[name].name)
                continue
            rows.append((name, sig, linkage))
            where[name] = src
        defined = {r[0] for r in rows}
        for m in OWN_PROTOTYPE.finditer(code_only(src.read_text(errors="replace"))):
            if m.group(1) in defined and "noreturn" in m.group(2):
                ATTRIBUTES[m.group(1)] = "__attribute__((noreturn))"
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
        own_type = next((t for t in tys if t in local and t not in inc), None)
        if own_type:
            LEFT[name] = (src, "its type %s is the file's own" % own_type)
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


def header_text(src, rows, fwd, includes, own=(), c_part=None, late=frozenset()):
    """The header's text: the prototypes of `rows`, with, for each (key, rows only that version has,
    {symbol: the version's own row of one of `rows`}, forward declarations, includes) of `own`, the
    version's own prototype of a row under its macro, then the functions only that version has.

    c_part: (rows, fwd, includes, own) of the functions with C linkage, in the same form, for a
    file that defines any. They come first, in an `extern "C"` block a C file can include too
    (its struct parameters spelled `struct T`); the rest under `#ifdef __cplusplus`.

    late: the headers only the globals of `rows` need, included after the prototypes."""
    srcs = src if isinstance(src, list) else [src]
    rel = " and ".join(Path(s).relative_to(ROOT).as_posix() for s in srcs)
    guard = "FUNCTIONS_%s_H" % re.sub(r"\W", "_", Path(srcs[0]).stem).upper()
    lines = ["// SPDX-License-Identifier: CC0-1.0",
             "// The functions and globals %s define%s, as %s definitions spell them." % (
                 rel, "" if len(srcs) > 1 else "s", "their" if len(srcs) > 1 else "its"),
             "// Generated by tools/headers.py write; do not edit.",
             "#ifndef " + guard, "#define " + guard, "", '#include "common.h"']
    if c_part is None:
        lines += section(rows, fwd, includes, own, {"common.h", "names.h"}, set(), late=late)
        return "\n".join(lines + ["", "#endif", ""])
    c_rows, c_fwd, c_includes, c_own = c_part
    lines += section(c_rows, c_fwd, c_includes, c_own, {"common.h", "names.h"}, set(), elaborate=True)
    lines += ["#ifdef __cplusplus", "}"]
    if rows or any(mine or other for _k, mine, other, _f, _i in own):
        seen = c_includes | {h for v in c_own for h in v[4]} | {"common.h", "names.h"}
        seen_fwd = c_fwd | {kt for v in c_own for kt in v[3]}
        lines += section(rows, fwd, includes, own, seen, seen_fwd, late=late)
    lines += ["#endif", "", "#endif", ""]
    return "\n".join(lines)


def section(rows, fwd, includes, own, seen, seen_fwd, elaborate=False, late=frozenset()):
    """The lines of one part of a header (header_text): its includes and forward declarations not
    yet written (`seen`, `seen_fwd`), then its prototypes, then the `late` includes and the
    globals. `elaborate`: the C part, whose prototypes go in an `extern "C"` block, a struct named
    `struct T` (as C needs)."""
    lines = []
    for h in sorted(includes - seen - late):
        lines.append('#include <%s>' % h)
    lines.append("")
    new_fwd = sorted(fwd - seen_fwd, key=lambda kt: kt[1])
    for key, t in new_fwd:
        lines.append("%s %s;" % (key, t))
    if new_fwd:
        lines.append("")
    named = {t: key for key, t in fwd | {kt for v in own for kt in v[3]}}

    def prototype(row):
        sig = row[1]
        if row[0] in ATTRIBUTES and not sig.startswith("extern "):
            sig += " " + ATTRIBUTES[row[0]]
        if not elaborate:
            return ('extern "C" ' if row[2] else "") + sig + ";"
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
    functions = [row for row in rows if not row[1].startswith("extern ")]
    data = [row for row in rows if row[1].startswith("extern ")]
    late_new = sorted(late - seen)
    after = [""] + ['#include <%s>' % h for h in late_new] + [""] * bool(data) if late_new else []
    for row in functions + data:
        if data and row is data[0]:
            lines += after
        theirs = [(key, other[row[0]]) for key, _mine, other, _f, _i in own if row[0] in other]
        for key, other_row in theirs:
            lines += ["#ifdef VERSION_%s" % key.upper(), prototype(other_row), "#else"]
        lines.append(prototype(row))
        lines += ["#endif"] * len(theirs)
    if not data:
        lines += after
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


def data_exportable(src, rows, inc, macros):
    """The data rows (name, `extern` declaration, linkage) a header can declare, with their forward
    declarations and includes (exportable's rule for types), and the names it cannot ({name:
    reason}): a type only the file defines, an array bound it cannot spell."""
    local_types = local_typedefs(src)
    raw = Path(src).read_text(errors="replace")
    text = strip_comments(raw)
    local = local_macros(raw)
    ok, fwd, includes, skipped = [], set(), set(), {}
    c_file = Path(src).suffix == ".c"
    for name, decl in rows:
        attributes = "".join(" " + a for a in ATTRIBUTE.findall(decl))
        decl = ATTRIBUTE.sub("", decl).strip()
        dims = re.findall(r"\[([^\]]*)\]", decl)
        new_dims, need, bad = [], set(), False
        for k, d in enumerate(dims):
            if not d.strip():
                new_dims.append("")
                continue
            r = resolve_size(d, local, macros)
            if k == 0 and (r is None or any(n in local and n not in macros for n in IDENT.findall(d))):
                new_dims.append("")      # a bound the file itself defines (per version, maybe)
                continue
            if r is None:
                bad = True
                break
            new_dims.append(r[0])
            need |= r[1]
        if bad:
            skipped[name] = "an inner array bound the header cannot spell"
            continue
        it = iter(new_dims)
        decl = re.sub(r"\[[^\]]*\]", lambda _m: "[%s]" % next(it), decl)
        sized = set(re.findall(r"sizeof\s*\(\s*(\w+)\s*\)", decl))
        tys = [t for t in IDENT.findall(re.sub(r"\[[^\]]*\]", lambda mm: " %s " % " ".join(
            w for w in IDENT.findall(mm.group(0)) if w in sized), decl))
               if t not in KEYWORDS and t not in BUILTIN and t != name and t != "sizeof"
               and t not in macros and t not in local]
        local_ty = [t for t in tys if t in local_types or re.search(
            r"\b(struct|class|union)\s+%s\s*(:[^;{]*)?\{" % re.escape(t), text)]
        if local_ty:
            skipped[name] = "its type %s is the file's own" % local_ty[0]
            continue
        unknown = [t for t in tys if t not in inc]
        if unknown:
            skipped[name] = "%s is no type of include/" % unknown[0]
            continue
        pointer = "*" in decl
        for t in tys:
            header, key = inc[t]
            # an object of the type, not a pointer: its definition (declared with an incomplete
            # type, the object is read with unaligned loads)
            if t in sized or key is None or c_file or not pointer:
                includes.add(header)
            else:
                fwd.add((key, t))
        includes |= need
        ok.append((name, "extern " + decl + attributes, c_file))
    return ok, fwd, includes, skipped


def module_groups():
    """{header: [the sources it declares]}: one file, or a module's C and src/asm/ halves."""
    groups = collections.OrderedDict()
    for src in sources():
        groups.setdefault(header_of(src), []).append(src)
    return groups


def merge_parts(parts):
    """One (rows, fwd, includes, own) from several, in order (split_linkage's parts)."""
    rows, fwd, includes, own = [], set(), set(), collections.OrderedDict()
    for p in parts:
        if p is None:
            continue
        rows += p[0]
        fwd |= p[1]
        includes |= p[2]
        for key, mine, other, mfwd, minc in p[3]:
            k = own.setdefault(key, [key, [], {}, set(), set()])
            k[1] += mine
            k[2].update(other)
            k[3] |= mfwd
            k[4] |= minc
    return rows, fwd, includes, [tuple(v) for v in own.values()]


def data_parts(src, inc, macros, declared):
    """(C++ part, C part) of a file's globals, in split_linkage's form, and {name: reason} of the
    globals no header can declare. `declared`: declared_in_include's, which are left out and their
    header included."""
    rows = data_items(src)
    elsewhere = {declared[n] for n, _ in rows if n in declared}
    rows = [r for r in rows if r[0] not in declared]
    ok, fwd, includes, skipped = data_exportable(src, rows, inc, macros)
    includes |= elsewhere
    versions = []
    if "VERSION_" in Path(src).read_text(errors="replace"):
        primary = dict(rows)
        for key in units.VERSIONS:
            if key == units.PRIMARY:
                continue
            theirs = [r for r in data_items(src, key) if r[0] not in declared]
            mine = [(n, d) for n, d in theirs if n not in primary]
            other = [(n, d) for n, d in theirs if n in primary and d != primary[n]]
            m_ok, m_fwd, m_inc, m_skip = data_exportable(src, mine, inc, macros)
            o_ok, o_fwd, o_inc, o_skip = data_exportable(src, other, inc, macros)
            skipped.update(m_skip)
            skipped.update(o_skip)
            if m_ok or o_ok:
                versions.append((key, m_ok, {r[0]: r for r in o_ok}, m_fwd | o_fwd, m_inc | o_inc))
    part = (ok, fwd, includes, versions)
    if Path(src).suffix == ".c":
        return None, part, skipped
    return part, None, skipped


def generate():
    LEFT.clear()
    inc = include_types()
    macros = include_macros()
    declared = declared_in_include()
    defs, own, where = definitions()
    texts, exported = {}, {}
    generate.forward = {}
    for header, srcs in module_groups().items():
        cxx_parts, c_parts, names = [], [], []
        fn_includes, data_includes = set(), set()
        for src in srcs:
            ok, fwd, includes = exportable(src, defs.get(src, []), inc)
            fn_includes |= includes
            versions_own = []
            for key, (mine, other) in sorted(own.get(src, {}).items()):
                mine, mine_fwd, mine_includes = exportable(src, mine, inc)
                other_ok, other_fwd, other_includes = exportable(src, list(other.values()), inc)
                if mine or other_ok:
                    versions_own.append((key, mine, {r[0]: r for r in other_ok}, mine_fwd | other_fwd,
                                         mine_includes | other_includes))
                    exported.update({sym: src for sym, _, _ in mine})
            fn_includes |= {h for v in versions_own for h in v[4]}
            d_cxx, d_c, skipped = data_parts(src, inc, macros, declared)
            if d_cxx:
                data_includes |= d_cxx[2]
            LEFT.update({n: (src, why) for n, why in skipped.items()})
            if not ok and not versions_own and not (d_cxx and (d_cxx[0] or d_cxx[2] or d_cxx[3])) \
                    and not (d_c and (d_c[0] or d_c[3])):
                continue
            names.append(src)
            cxx, c_part = split_linkage(src, ok, versions_own, inc)
            cxx_parts += [cxx, d_cxx]
            c_parts += [c_part, d_c]
            for sym, _, _ in ok:
                exported[sym] = src
            for part in (d_cxx, d_c):
                if part:
                    exported.update({r[0]: src for r in part[0]})
                    for v in part[3]:
                        exported.update({r[0]: src for r in v[1]})
        if not names:
            continue
        cxx = merge_parts(cxx_parts)
        c_part = merge_parts(c_parts) if any(p is not None for p in c_parts) else None
        texts[header] = header_text(names, *cxx, c_part=c_part, late=data_includes - fn_includes)
        generate.forward[header] = {n for _, n in cxx[1]} | {n for v in cxx[3] for _, n in v[3]}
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


def stale(texts):
    """The headers that differ from the generated `texts`, and those no source generates."""
    bad = [p for p, t in texts.items() if not p.exists() or p.read_text() != t]
    return bad + [p for p in OUT.glob("*.h") if p not in texts]


OWN_EXTERN = re.compile(r"^extern\s[^;()]*?\b(g_\w+)\s*(?:\[[^\]]*\]\s*)*;", re.M)


def redeclared(exported):
    """[(source, name)] of the declarations the sources write themselves of what a generated header
    declares (`exported`: generate's)."""
    found = set()
    for src in sources():
        rel = src.relative_to(ROOT).as_posix()
        # items takes the definition of a constructed global (CONSTRUCTED) for a prototype
        names = {name for key in units.VERSIONS for kind, name, *_ in items(src, key)
                 if kind == "decl" and not name.startswith("g_")}
        names |= set(OWN_EXTERN.findall(strip_comments(src.read_text(errors="replace"))))
        found |= {(rel, name) for name in names if name in exported}
    return sorted(found - OWN_DECLARATIONS)


def cmd_check(_):
    texts, exported = generate()
    bad, again = stale(texts), redeclared(exported)
    for p in bad:
        print("stale: %s (run tools/headers.py write)" % p.relative_to(ROOT))
    for rel, name in again:
        print("declared again: %s in %s (include functions/%s.h)" % (name, rel, exported[name].stem))
    if bad or again:
        sys.exit(1)
    print("ok: %d headers; %d definitions in none (tools/headers.py left)" % (len(texts), len(LEFT)))


def cmd_left(_):
    generate()
    for name, (src, why) in sorted(LEFT.items(), key=lambda r: (r[1][0], r[0])):
        print("%s\t%s\t%s" % (src.relative_to(ROOT), name, why))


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
    sub.add_parser("left")
    args = ap.parse_args(argv)
    {"write": cmd_write, "check": cmd_check, "left": cmd_left}[args.cmd](args)


if __name__ == "__main__":
    main()
