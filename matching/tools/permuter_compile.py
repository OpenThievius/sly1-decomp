# SPDX-License-Identifier: CC0-1.0
"""decomp-permuter's compiler: build one candidate as FUNC's own src/ file would be built.

    python3 matching/tools/permuter_compile.py FUNC IN.c -o OUT.o

Called by the compile.sh that matching/tools/permuter_setup.py writes. The candidate is copied under
matching/build/permuter/ (the Windows tools get paths relative to the repository) and compiled by
tools/compile.py with the compiler and flags of the src/ file that holds FUNC.
"""

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import layout_tables  # noqa: E402
import asm_func  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 4 or argv[2] != "-o":
        print("usage: permuter_compile.py FUNC IN.c -o OUT.o", file=sys.stderr)
        return 2
    func, src, _, out = argv
    import check
    import mcompile as cc
    work = paths.BUILD / "permuter" / "cc"
    work.mkdir(parents=True, exist_ok=True)
    copy = work / ("%s_%d.cpp" % (func, os.getpid()))
    copy.write_text(with_aliases(only_definition(Path(src).read_text(), func)))
    try:
        # A class's methods keep their bodies, and a unit's static initializer is the compiler's:
        # only FUNC's code goes into the object.
        asm_func.compile_file(copy, out, source=check.source_for(copy, func),
                        keep=lambda name: layout_tables.base_name(name) == func)
    except cc.CompileError as e:
        print(e, file=sys.stderr)
        return 1
    finally:
        copy.unlink()
    drop_other_code(out)
    plain_names(out)
    return 0


ALIAS = re.compile(r'static const char permuter_alias_\d+\[\] = "(\w+)=([^"]+)";')


TYPEDEF = re.compile(r'static const char permuter_typedef_(\w+)\[\] = "((?:[^"\\\\]|\\\\.)*)";')


STRUCT_DEF = re.compile(r'static const char permuter_struct_(\w+)\[\] = "((?:[^"\\]|\\.)*)";')


def with_aliases(text):
    """The candidate with permuter_setup.py's call aliases as #defines again (Fpu__Sqrt -> Fpu::Sqrt),
    and each attributed typedef (u128's mode(TI)) as it was written."""
    for m in list(TYPEDEF.finditer(text)):
        name, original = m.group(1), m.group(2).replace('\\"', '"')
        text = re.sub(r"\btypedef\b[^;]*\b%s\s*;" % re.escape(name), lambda _: original, text, count=1)
    text = TYPEDEF.sub("", text)
    originals = [(m.group(1), re.sub(r"\\(.)", lambda c: "\n" if c.group(1) == "n" else c.group(1), m.group(2)))
                 for m in STRUCT_DEF.finditer(text)]
    text = STRUCT_DEF.sub("", text)         # before the views: the strings hold the originals' text
    for name, original in originals:
        head = re.search(r"\bstruct\s+%s\s*\{" % re.escape(name), text)
        if head:
            depth, i = 0, head.end() - 1
            while i < len(text):
                depth += {"{": 1, "}": -1}.get(text[i], 0)
                if depth == 0:
                    break
                i += 1
            end = text.index(";", i) + 1
            text = text[:head.start()] + original + text[end:]
    if "permuter_max" in text or "permuter_min" in text:
        # permuter_setup.py's stand-ins for g++'s minimum and maximum operators.
        text = ("#define permuter_max(a, b) ((a) >? (b))\n#define permuter_min(a, b) ((a) <? (b))\n"
                + text)
    text = re.sub(r"^[A-Za-z_]\w*\s+permuter_ctor_\w+\s*\(\s*\)\s*;[ \t]*\n", "", text, flags=re.M)
    import permuter_setup
    text = permuter_setup.cpp_declarations(text)
    defines = ["#define %s %s" % m.groups() for m in ALIAS.finditer(text)]
    for alias, _real in ALIAS.findall(text):
        # The declarations permuter_setup.py gave the parser for a call's return type.
        text = re.sub(r"^[A-Za-z_][\w ]*\s+%s\s*\(\s*\)\s*;[ \t]*\n" % re.escape(alias), "", text, flags=re.M)
    for alias, real in ALIAS.findall(text):
        if "::" in real:        # a type's typedef, which only the permuter's parser needed
            text = re.sub(r"^typedef struct %s %s;\n" % (alias, alias), "", text, flags=re.M)
    return "\n".join(defines) + "\n" + ALIAS.sub("", text) if defines else text


def only_definition(text, func):
    """The candidate with every other function definition cut down to its declaration: a near miss
    holds its whole unit, and the permuter scores all the code in the object against retail's one
    function. Inline helpers, which have readable names, keep their bodies."""
    import symbols
    import version_units
    func = symbols.canonical(func)
    spans = []
    for m in version_units.definitions(text):
        name = m.group(1)
        if name == func or not name.startswith("func_") or text[:m.start(1)].endswith("::"):
            continue        # FUNC itself, or a class's method, which only its class may declare
        try:
            start, end = version_units.definition_span(text[m.start():], name)
        except version_units.VersionSourceError:
            continue
        brace = text.find("{", m.start())
        spans.append((brace, m.start() + end))
    for a, b in sorted(spans, reverse=True):
        text = text[:a] + ";" + text[b:]
    # A whole file's assembly functions (matching/include/asm_func.h) are code the object would hold too.
    return re.sub(r'^__asm__\("\.section \.text\\n.*$', "", text, flags=re.M)


def drop_other_code(obj_path):
    """Drop what the object holds besides FUNC's .text: included assembly functions (each in its own
    section, tools/compile.py included_sections) and the constructor list the compiler writes for a
    unit with a static initializer, whose code is left out with the other functions
    (tools/compile.py keep)."""
    import elf
    obj = elf.Elf(Path(obj_path).read_bytes())
    other = [s["name"] for s in obj.sections if s["name"].startswith((".text.", ".rel.text."))]
    generated = [s["name"] for s in obj.sections if s["name"] in (".ctors", ".rel.ctors")]
    objcopy = shutil.which(os.environ.get("MIPS_PREFIX", "mips-linux-gnu-") + "objcopy")
    for drop in (other + generated, generated):
        if not drop:
            continue
        r = subprocess.run([objcopy] + ["--remove-section=%s" % n for n in drop] + [str(obj_path)],
                           capture_output=True)
        if r.returncode == 0:
            return


def plain_names(obj_path):
    """Rename each C++ mangled symbol to its plain name (func_X__FPv -> func_X), as retail's target.o
    has them: otherwise the permuter counts every label and call as a difference and never reaches 0."""
    import check
    import elf
    obj = elf.Elf(Path(obj_path).read_bytes())
    uses = {}
    for sec in obj.sections:
        if sec["name"].startswith(".text") and sec["size"]:
            for _off, _type, sym in obj.relocations(sec["name"]):
                uses[sym["name"]] = uses.get(sym["name"], 0) + 1
    # A unit that declares a function twice with other arguments has two mangled names for it, and
    # objcopy renames only one symbol to each name: take the one the code refers to most.
    best = {}
    for s in obj.symbols:
        name = s["name"]
        if name and layout_tables.base_name(name) != name:
            plain = layout_tables.base_name(name)
            if plain not in best or uses.get(name, 0) > uses.get(best[plain], 0):
                best[plain] = name
    renames = sorted((old, new) for new, old in best.items())
    if not renames:
        return
    args = [a for old, new in renames for a in ("--redefine-sym", "%s=%s" % (old, new))]
    objcopy = shutil.which(os.environ.get("MIPS_PREFIX", "mips-linux-gnu-") + "objcopy")
    subprocess.run([objcopy] + args + [str(obj_path)], check=True)


if __name__ == "__main__":
    sys.exit(main())
