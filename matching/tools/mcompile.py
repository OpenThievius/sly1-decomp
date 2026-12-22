# SPDX-License-Identifier: CC0-1.0
"""tools/compile.py's compile, as the matching build compiles: byte for byte what built retail.

The game's compile (tools/compile.py) runs the toolchain's own steps. The matching build adds,
before the assembler:

- the readable names turned back into address names (matching/include/names.h, included first),
  so that the objects name every symbol by its retail address, as the disassembly does;
- the names retail has for what the compiler makes (a file's static initializer, a class's
  constructor: matching/layout/us/generated.tsv) and for function-local statics (statics.tsv);
- the linker remnants a file writes after its static initializer, moved before its _GLOBAL_$I$;
- -fdata-sections for a file that is not yet a whole file (each global found and placed at its
  address), and each included assembly function in a section of its own;
- Sony's libraries other than the graphics library assembled by the June-2000 ee-as that built
  them (matching/tools/volatile_slots.py; where it is missing, volatile_slots.fill makes its
  moves), which filled a call's delay slot with the volatile store before it; and
  matching/tools/short_loops.py for every file, where the assembler pads a short loop that needs
  no padding, as the assemblers that built retail never did.

Every name of tools/compile.py is available here too, so `import mcompile as cc` stands in for it.
"""

import difflib
import os
import re
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
from compile import *  # noqa: E402,F401,F403
from compile import ROOT, CompileError, compile_file as _compile_file  # noqa: E402
import compile as _driver  # noqa: E402
import versions  # noqa: E402
import volatile_slots  # noqa: E402
import short_loops  # noqa: E402

LAYOUT_FLAGS = ["-fdata-sections"]
NAMES = ROOT / "matching" / "include" / "names.h"
ASM_FUNC_H = ROOT / "matching" / "include" / "asm_func.h"
objcopy, tools = _driver.objcopy, _driver.tools
run_step, toolchain = _driver.run_step, _driver.toolchain


def generated_names(source):
    """{compiler's symbol: function name} of what the compiler makes for `source`
    (matching/layout/us/generated.tsv: file, symbol, function)."""
    path = versions.LAYOUT / "generated.tsv"
    if not path.exists():
        return {}
    rel = os.path.relpath(source, ROOT)
    rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l]
    return {sym: func for f, sym, func in rows if f == rel}


# A function only one version has (matching/tools/version_units.py): the compiler makes it only in that
# version's unit, from the version's own definition.
VERSION_ONLY = re.compile(r"^func_[a-z]+_[0-9A-F]{8}$")


def rename_generated(asm, names, strict=True):
    """The assembly with each compiler-made symbol under its function name. A name ending in `*`
    stands for any rest: `_GLOBAL_$I$*` is the file's constructor, which GCC names after the
    file's first public definition. Not strict, a symbol the compiler did not make is skipped:
    a near miss holds one function of its file, not the file's static initializer. A function
    only one version has (a PAL constructor) is skipped too where the compiler did not make it:
    only that version's unit defines it."""
    for sym, func in names.items():
        rest = r"[\w$.]*" if sym.endswith("*") else ""
        # Every mention takes the name: its label, calls, a section named after it.
        pattern = re.compile(r"(?<![\w$])%s%s(?![\w$.])" % (re.escape(sym.rstrip("*")), rest))
        if not pattern.search(asm):
            if not strict or VERSION_ONLY.match(func):
                continue
            raise CompileError("matching/layout/us/generated.tsv names %s, which the compiler did not make" % sym)
        asm = pattern.sub(func, asm)
    return asm


COMMONS = ROOT / "matching" / "config" / "commons.txt"


def common_names():
    """The address names of the globals retail leaves to the linker as common symbols (outside
    every file's data) that src/ defines in the file that uses them (matching/config/commons.txt)."""
    import symbols
    if not COMMONS.exists():
        return []
    return [symbols.canonical(l.strip()) for l in COMMONS.read_text().splitlines()
            if l.strip() and not l.startswith("#")]


def drop_commons(asm, names):
    """The assembly without the definitions of `names`: each stays a reference, which the link
    resolves to retail's common symbol."""
    for n in names:
        if n not in asm:
            continue
        e = re.escape(n)
        asm = re.sub(r"\t\.globl\t%s\n" % e, "", asm)
        asm = re.sub(r"(\t\.align\t\d+\n)?\t\.type\t %s,@object\n\t\.size\t %s,\d+\n%s:\n\t\.space\t\d+\n"
                     % (e, e, e), "", asm)
        asm = re.sub(r"\t\.comm\t%s,[^\n]*\n" % e, "", asm)
    return asm


def static_names(source):
    """[(function, variable, object label, guard label or None)] of the function-local statics
    matching/layout/us/statics.tsv gives `source` (file, function, variable, object, guard)."""
    path = versions.LAYOUT / "statics.tsv"
    if not path.exists():
        return []
    rel = os.path.relpath(source, ROOT)
    rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l and not l.startswith("#")]
    return [(func, var, obj, None if guard == "-" else guard) for f, func, var, obj, guard in rows if f == rel]


STATIC_GUARD = re.compile(r"^(_\$tmp_\d+)\.(\d+):", re.M)


def rename_statics(asm, rows, strict=True):
    """The assembly with each function-local static under its retail label. GCC 2.95 gives a
    function's `static` variable a local symbol of its name and a label number (`cfg.6`, in .bss
    or .data), and the guard of one with a constructor (tested, and set once it is built) a
    temporary (`_$tmp_0.7`, in .data, its own section .data._$tmp_0 with -fdata-sections). Both
    are written out ahead of the function's code, the guard after its variable: a row names the
    function, the variable and the labels retail has for them (matching/layout/us/statics.tsv), and both
    are looked for between the previous function's end and this one's start. Not strict, a
    function the file does not define in C (still INCLUDE_ASM, or a near miss's other functions)
    is skipped; one defined without the static is an error, except outside src/ (a near miss
    may try another form)."""
    for func, var, obj, guard in rows:
        ent = re.search(r"^\s*\.ent\s+%s(?:__\w*)?\s*$" % re.escape(func), asm, re.M)
        if ent is None:
            continue  # not matched yet: its assembly holds retail's labels already
        ends = [m.end() for m in re.finditer(r"^\s*\.end\s+\S+\s*$", asm[:ent.start()], re.M)]
        chunk = asm[ends[-1] if ends else 0:ent.start()]
        label = re.search(r"^(%s\.\d+):" % re.escape(var), chunk, re.M)
        if label is None:
            if not strict:
                continue  # a near miss may write it another way
            raise CompileError("matching/layout/us/statics.tsv names %s's static %s, which the compiler did not make"
                               % (func, var))
        names = [(label.group(1), obj)]
        if guard:
            tmp = STATIC_GUARD.search(chunk, label.end())
            if tmp is None:
                raise CompileError("matching/layout/us/statics.tsv gives %s's static %s a guard, which the compiler "
                                   "did not make (no constructor?)" % (func, var))
            # Its section (.data._$tmp_N, -fdata-sections) takes the label too.
            names += [(tmp.group(0)[:-1], guard), (".data." + tmp.group(1), ".data." + guard)]
        for old, new in names:
            asm = re.sub(r"(?<![\w$.])%s(?![\w$.])" % re.escape(old), new, asm)
    return asm


REMNANT_BLOCK = re.compile(r" #APP\n\s*# linker remnant\n.*?\n #NO_APP\n", re.S)
# The same block when GCC wrote it in one #APP run with the file-scope asm before it (an ASM_FUNC
# just before the remnant): only its own lines move.
REMNANT_LINES = re.compile(r"^\t# linker remnant\n.*?^\t\.set at\n", re.S | re.M)
STATIC_INIT = re.compile(r"^\t\.ent\t__static_initialization_and_destruction_0$", re.M)
CONSTRUCTOR = re.compile(r"^\t\.align\t\d+\n\t\.globl\t_GLOBAL_\$I\$", re.M)


def place_remnants(asm):
    """Move the LINKER_REMNANT_AFTER_INIT blocks a file writes after its last function to just
    before its _GLOBAL_$I$, where retail has them (matching/include/asm_func.h). GCC emits a file-scope asm
    where it reads it, and the static initializer and _GLOBAL_$I$ only at the end of the unit."""
    init, ctor = STATIC_INIT.search(asm), CONSTRUCTOR.search(asm)
    if not init or not ctor or ctor.start() < init.start():
        return asm
    last_end = asm.rfind("\t.end\t", 0, init.start())
    blocks = [m for m in REMNANT_BLOCK.finditer(asm) if last_end < m.start() < init.start()]
    if blocks:
        moved = "".join(m.group(0) for m in blocks)
    else:
        blocks = [m for m in REMNANT_LINES.finditer(asm) if last_end < m.start() < init.start()]
        if not blocks:
            return asm
        moved = "".join(" #APP\n" + m.group(0) + " #NO_APP\n" for m in blocks)
    for m in reversed(blocks):
        asm = asm[:m.start()] + asm[m.end():]
    at = CONSTRUCTOR.search(asm).start()
    return asm[:at] + moved + asm[at:]


# An included assembly function, and an included .data label, as matching/include/asm_func.h writes them.
INCLUDED_TEXT = re.compile(r'\.section \.text(\n\t\.set noat\n\t\.set noreorder\n\t\.include "[\w/]+/asm_func/(func_[0-9A-F]{8})\.s")')
INCLUDED_FUNC = re.compile(r'\.include "[\w/]+/asm_func/func_[0-9A-F]{8}\.s"')
INCLUDED_DATA = re.compile(r'\.section \.data(\n\t\.include "[\w/]+/asm_func/(D_[0-9A-F]{8})\.s")')
INCLUDED_LABEL = re.compile(r'\.include "[\w/]+/asm_func/D_[0-9A-F]{8}\.s"')
INCLUDED_RODATA = re.compile(r'\.section \.rodata\n\t\.include "[\w/]+/asm_func/D_[0-9A-F]{8}\.s"')


def included_sections(asm):
    """`asm` with each included assembly function and each included .data label in a section of its
    own, as -fdata-sections gives each C global: packed in the one .text or .data, a reference past
    one's end (func_X + 8) would resolve to the next one (the matching build's check.py). A branch from one
    included function to a label of another would then cross sections; none does. After the
    function, .text is current again, as the macro leaves it: the compiler goes on writing the
    file's functions there."""
    asm, n = INCLUDED_TEXT.subn(r'.section .text.\2,"ax",@progbits\1\n\t.section .text', asm)
    if n != len(INCLUDED_FUNC.findall(asm)):
        raise CompileError("INCLUDE_ASM is written in a form INCLUDED_TEXT does not match: "
                           "keep matching/tools/mcompile.py in step with matching/include/asm_func.h")
    asm, d = INCLUDED_DATA.subn(r'.section .data.\2,"aw",@progbits\1', asm)
    if d != len(INCLUDED_LABEL.findall(asm)) - len(INCLUDED_RODATA.findall(asm)):
        raise CompileError("INCLUDE_DATA or INCLUDE_RODATA is written in a form matching/tools/mcompile.py does "
                           "not match: keep it in step with matching/include/asm_func.h")
    return asm


FUNC_START = re.compile(r"^\t\.ent\t(\S+)$")


def only_functions(asm, keep):
    """`asm` without the code of every function whose name `keep` refuses: from the `.align` and
    `.globl` before its `.ent` to its `.end` (its jump tables and literals are in between)."""
    lines, out, i = asm.split("\n"), [], 0
    while i < len(lines):
        m = FUNC_START.match(lines[i])
        if not m or keep(m.group(1)):
            out.append(lines[i])
            i += 1
            continue
        while out and (out[-1] == "\t.globl\t" + m.group(1) or re.match(r"^\t\.align\t\d+$", out[-1])):
            out.pop()
        end = "\t.end\t" + m.group(1)
        while lines[i] != end:
            i += 1
        i += 1
    return "\n".join(out)


INSN_MARK = re.compile(r"[ \t]+#[ \t]+\d+[ \t]+\S+[ \t]+\[length = \d+\]$", re.M)


def restore_marks(asm, marked):
    """The -dp marks of `marked` put back on the lines of `asm` (the same text, the marks taken off
    and then moved or rewritten by the steps of compile_file) that are unchanged: a line those
    steps moved goes without its mark."""
    old = marked.split("\n")
    plain = [INSN_MARK.sub("", line) for line in old]
    new = asm.split("\n")
    out = list(new)
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, plain, new, autojunk=False).get_opcodes():
        if tag == "equal":
            for k in range(i2 - i1):
                out[j1 + k] = old[i1 + k]
    return "\n".join(out)

# The compiler and flags of the matching build's own units (matching/src/), which
# config/cflags.tsv does not name.
OWN_CFLAGS = ROOT / "matching" / "config" / "cflags.tsv"


def own_row(path):
    """(flags, compiler) matching/config/cflags.tsv gives a source, or None."""
    rel = Path(path).resolve().relative_to(ROOT).as_posix() if Path(path).resolve().is_relative_to(ROOT) else None
    for line in OWN_CFLAGS.read_text().splitlines() if OWN_CFLAGS.exists() else []:
        if line and not line.startswith("#"):
            name, flags, compiler = (line.split("\t") + [""])[:3]
            if name == rel:
                return flags.split(), compiler.strip() or _driver.compiler_release()
    return None


def flags_for(path):
    """The flags a source is built with: matching/config/cflags.tsv's, else config/cflags.tsv's."""
    row = own_row(path)
    return row[0] if row else _driver.flags_for(path)


def compiler_for(path):
    """The compiler release that builds a source; SLY1_COMPILER overrides it."""
    row = own_row(path)
    return os.environ.get("SLY1_COMPILER") or (row[1] if row else _driver.compiler_for(path))


def compile_file(src, out, flags=None, keep_asm=None, source=None, whole=False, keep_dumps=None, keep=None,
                 defines=(), strict=None):
    """Compile `src` to the object `out` as the matching build does. Returns the assembly text.

    source: the file whose config/cflags.tsv row applies (a version's unit takes its shared file's).
    whole: compile it as the original was, without -fdata-sections (a whole file of
    matching/layout/us/files.tsv, linked as one object).
    keep: a test of a function's name; the other functions' code is left out of the object (for
    a tool that scores one function by the object's whole .text).
    keep_dumps: a folder to copy the compiler's RTL dumps into (unit.ii.lreg and the others the
    flags ask for with -d, regalloc.py), with the final assembly as unit.s.
    defines: preprocessor options added to the file's (SLY1_MATCHING).
    strict: whether every compiler-made symbol and static the tables name must be made (by
    default, for a file of src/).
    """
    src = Path(src).resolve()
    source = Path(source).resolve() if source else src
    if strict is None:
        strict = (ROOT / "src") in src.parents
    flags = flags if flags is not None else flags_for(source)
    if not whole:
        flags = flags + LAYOUT_FLAGS
    defines = ["-include", os.path.relpath(NAMES, ROOT), "-include", os.path.relpath(ASM_FUNC_H, ROOT)] + list(defines)

    release = compiler_for(source)
    own = volatile_slots.assembler(source, release)

    def rewrite(asm, unit):
        # -dp (regalloc.py) marks each instruction with its insn; the steps below read
        # instruction lines without comments, so the marks come off first and go back after them.
        marked, asm = asm, INSN_MARK.sub("", asm)
        asm = place_remnants(asm)
        if not whole:   # a whole file's object keeps its one .text, as retail's
            asm = included_sections(asm)
        names = generated_names(source)
        if names:
            asm = rename_generated(asm, names, strict=strict)
        statics = static_names(source)
        if statics:
            asm = rename_statics(asm, statics, strict=strict)
        asm = drop_commons(asm, common_names())
        if keep:
            asm = only_functions(asm, keep)
        if volatile_slots.rewrites(source, unit.release, own):
            asm = volatile_slots.fill(asm)
        if short_loops.miscounts(unit):
            loops = short_loops.oracle(asm)
            asm = short_loops.rewrite(asm, short_loops.padding(unit.assemble(loops)) if loops else {})
        if marked != asm and INSN_MARK.search(marked):
            asm = restore_marks(asm, marked)
        return asm

    return _compile_file(versions.source_file(src), out, flags, source=source, defines=defines, rewrite=rewrite,
                         keep_asm=keep_asm, keep_dumps=keep_dumps, release=release, assembler=own)
