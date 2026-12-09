# SPDX-License-Identifier: CC0-1.0
"""Compile one C++ file (or C file) to an object the way the game was built.

    python3 tools/compile.py FILE.cpp OUT.o [--flags "-O2 ..."]

The pipeline is the compiler driver's, run step by step: the toolchain's
cpp.exe with the driver's predefined macros, the release's cc1plus.exe
(docs/TOOLCHAIN.md), then ee/bin/as.exe (GNU as 2.9-ee-991111b) with the
options the driver gives it (-G and -O from the file's flags). Retail's
assembler matters: it expands `move` to `daddu`, where a modern GNU as writes
`or`. A file's flags and compiler come from config/cflags.tsv: its own row
(`file<TAB>flags<TAB>compiler`, the compiler optional), or the `default` row
and the `compiler` row. The game is SN GCC 2.95.3; Sony's libraries are Sony's
own 2.9-ee-991111. A file that is not yet a whole file of config/us/files.tsv
also gets -fdata-sections, so that each global it defines can be found and
placed at its address (tools/c_layout.py, tools/check.py); its functions share
one .text, as in the original, and the tools find each by its symbol. The
functions the compiler makes for a file (a static initializer, the constructor
that calls it) take retail's names from config/us/generated.tsv, and a
function's local static variables (and the guard of one with a constructor)
take retail's labels from config/us/statics.tsv.

A `.c` file is C, built by the release's cc1 (cc1.exe, or a Linux build's cc1) with the
driver's C predefines: the toolchain's own runtime (libgcc, compiled from C) has C that only
the C front end gives, such as __builtin_eh_return, which cc1plus lacks.

A compiler that only exists as Sony's Linux build (2.9-ee-991111-01, the math
library's) runs as its own 32-bit Linux
cc1plus with its own loader, from a folder of the toolchain directory, inside an
i386 Linux container where the machine is not x86 Linux. Its preprocessor and
assembler are the Windows ones of the same release.
"""

import argparse
import difflib
import os
import platform
import re
import shutil
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import asm_func  # noqa: E402
import toolchain  # noqa: E402
import versions  # noqa: E402
import volatile_slots  # noqa: E402
import short_loops  # noqa: E402

ROOT = versions.ROOT
CFLAGS = ROOT / "config" / "cflags.tsv"
# What ee-gcc passes cpp for a C++ unit: the specs' predefines and cpp specs, and GCC's own.
CPP_DEFINES = ["-lang-c++", "-undef", "-D__GNUC__=2", "-D__GNUC_MINOR__=9", "-D__GNUG__=2", "-D__cplusplus",
               "-Dmips", "-DMIPSEL", "-DR5900", "-D_mips", "-D_MIPSEL", "-D_R5900",
               "-D__mips__", "-D__MIPSEL__", "-D__R5900__", "-D__mips=3", "-D__mips64", "-D__mips_eabi",
               "-D__mips_single_float", "-D__SIZE_TYPE__=unsigned", "-D__PTRDIFF_TYPE__=int",
               "-D__LANGUAGE_C", "-D_LANGUAGE_C", "-DLANGUAGE_C",
               "-I", "include", "-I", "src"]
# What it passes for a C unit: the same, without the C++ ones.
C_DEFINES = [d for d in CPP_DEFINES if d not in ("-lang-c++", "-D__GNUG__=2", "-D__cplusplus")]
LAYOUT_FLAGS = ["-fdata-sections"]
# A compile takes a second or two; a run under the Windows runner can hang for good (seen with
# wibo), so every step gives up after this many seconds and the file counts as not compiling.
TIMEOUT = int(os.environ.get("SLY1_COMPILE_TIMEOUT", "120"))
# Sony's Linux compiler builds: the folder of the toolchain directory each may be unpacked to,
# and the Windows release whose preprocessor and assembler go with it.
LINUX_TREES = ("ee-gcc-2.9-991111-01", "ee-gcc-2.9-dtls13010")
LINUX_COMPANION = {"2.9-ee-991111-01": "2.9-ee-991111"}
LINUX_IMAGE = "i386/busybox:1.36"


def generated_names(source):
    """{compiler's symbol: function name} of what the compiler makes for `source`
    (config/us/generated.tsv: file, symbol, function)."""
    path = ROOT / "config" / "us" / "generated.tsv"
    if not path.exists():
        return {}
    rel = os.path.relpath(source, ROOT)
    rows = [l.split("\t") for l in path.read_text().splitlines()[1:] if l]
    return {sym: func for f, sym, func in rows if f == rel}


# A function only one version has (tools/version_src.py): the compiler makes it only in that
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
            raise CompileError("config/us/generated.tsv names %s, which the compiler did not make" % sym)
        asm = pattern.sub(func, asm)
    return asm


def static_names(source):
    """[(function, variable, object label, guard label or None)] of the function-local statics
    config/us/statics.tsv gives `source` (file, function, variable, object, guard)."""
    path = ROOT / "config" / "us" / "statics.tsv"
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
    function, the variable and the labels retail has for them (config/us/statics.tsv), and both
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
            raise CompileError("config/us/statics.tsv names %s's static %s, which the compiler did not make"
                               % (func, var))
        names = [(label.group(1), obj)]
        if guard:
            tmp = STATIC_GUARD.search(chunk, label.end())
            if tmp is None:
                raise CompileError("config/us/statics.tsv gives %s's static %s a guard, which the compiler "
                                   "did not make (no constructor?)" % (func, var))
            # Its section (.data._$tmp_N, -fdata-sections) takes the label too.
            names += [(tmp.group(0)[:-1], guard), (".data." + tmp.group(1), ".data." + guard)]
        for old, new in names:
            asm = re.sub(r"(?<![\w$.])%s(?![\w$.])" % re.escape(old), new, asm)
    return asm


class CompileError(Exception):
    pass


def objcopy():
    """GNU objcopy for mips (MIPS_PREFIX, default mips-linux-gnu-)."""
    path = shutil.which(os.environ.get("MIPS_PREFIX", "mips-linux-gnu-") + "objcopy")
    if path is None:
        raise CompileError("GNU objcopy for mips not found (MIPS_PREFIX, default mips-linux-gnu-)")
    return path


def compiler_release():
    """The compiler release config/cflags.tsv names (its `compiler` row): a gcc-lib/ee/ folder."""
    for line in CFLAGS.read_text().splitlines():
        if line.startswith("compiler\t"):
            return line.split("\t", 1)[1].strip()
    raise CompileError("config/cflags.tsv has no compiler row")


def row_for(path):
    """(flags, compiler) config/cflags.tsv gives a source file: its own row, or the defaults."""
    rel = str(Path(path).resolve().relative_to(ROOT)) if Path(path).resolve().is_relative_to(ROOT) else None
    default = None
    for line in CFLAGS.read_text().splitlines():
        if not line.strip() or line.startswith(("#", "compiler\t")):
            continue
        name, rest = line.split("\t", 1)
        flags, _, compiler = rest.partition("\t")
        if name == "default":
            default = flags.split()
        elif rel and name == rel:
            return flags.split(), compiler.strip() or compiler_release()
    if default is None:
        raise CompileError("config/cflags.tsv has no default row")
    return default, compiler_release()


def flags_for(path):
    """The flags config/cflags.tsv gives a source file."""
    return row_for(path)[0]


def compiler_for(path):
    """The compiler release (a gcc-lib/ee/ folder) that builds a source file; SLY1_COMPILER overrides it."""
    return os.environ.get("SLY1_COMPILER") or row_for(path)[1]


def tools(release=None):
    root = toolchain.toolchain_dir()
    if root is None:
        raise CompileError("no toolchain: set SLY1_TOOLCHAIN or link ./toolchain (docs/TOOLCHAIN.md)")
    release = release or os.environ.get("SLY1_COMPILER") or compiler_release()
    cc1plus = root / "lib" / "gcc-lib" / "ee" / release / "cc1plus.exe"
    if not cc1plus.exists():
        raise CompileError("no lib/gcc-lib/ee/%s/cc1plus.exe in %s" % (release, root))
    run = toolchain.runner(cc1plus)
    if run is None:
        raise CompileError("no runner for the Windows tools: install wibo or wine, or set SLY1_RUNNER")
    # ee/bin/as.exe, the assembler the compiler driver runs: GNU as 2.9-ee-991111b as SN ships it.
    # Unlike bin/ee-as.exe of the same release, it puts no nop between mtc1 and the instruction
    # that uses the register, as retail has none (the R5900 interlocks there).
    ee_as = root / "ee" / "bin" / "as.exe"
    if not ee_as.exists():
        raise CompileError("no ee/bin/as.exe in %s" % root)
    return run, cc1plus.parent / "cpp.exe", cc1plus, ee_as


def linux_cc1plus(release, front="cc1plus"):
    """(command, tree) running a Linux release's cc1plus (or `front`, cc1 for C) through its own
    loader, or None.

    SLY1_LINUX_TOOLCHAIN names the folder; else the toolchain directory's LINUX_TREES."""
    env = os.environ.get("SLY1_LINUX_TOOLCHAIN")
    root = toolchain.toolchain_dir()
    trees = [Path(env).expanduser()] if env else [root / t for t in LINUX_TREES] if root else []
    for tree in trees:
        cc1plus = tree / "lib" / "gcc-lib" / "ee" / release / (front + ".bin")
        if cc1plus.exists():
            tree = tree.resolve()
            lib = tree / "lib"
            return [str(lib / "ld-2.3.6.so"), "--library-path", str(lib), str(cc1plus.resolve())], tree
    return None


def linux_runner(mounts):
    """What runs a 32-bit Linux program here: nothing on x86 Linux, else a container that sees
    each of `mounts` at its own path. SLY1_LINUX_RUNNER overrides it."""
    env = os.environ.get("SLY1_LINUX_RUNNER")
    if env is not None:
        return env.split()
    if sys.platform.startswith("linux") and platform.machine() in ("x86_64", "i386", "i686"):
        return []
    cmd = ["docker", "run", "--rm", "--platform", "linux/386"]
    for path in mounts:
        cmd += ["-v", "%s:%s" % (path, path)]
    return cmd + ["-w", str(ROOT.resolve()), LINUX_IMAGE]


def exit_note(code):
    """What a step's exit code says, for its error. cc1plus.exe reserves a 1 MiB stack (its PE
    header): a very large function can overflow it, which wibo reports as SIGSEGV and Windows as
    STATUS_STACK_OVERFLOW (0xC00000FD)."""
    if not code:
        return ""
    if code in (-signal.SIGSEGV, 0xC00000FD, 0xC00000FD - (1 << 32)):
        return " (exit %d: crashed, likely cc1plus.exe's 1 MiB stack overflowing)" % code
    return " (exit %d)" % code


def run_step(cmd, **kw):
    """Run one step with the time limit; a hung step is killed and raises CompileError.

    The step writes to files, not pipes, and runs in its own process group: a Windows tool that
    hangs under its runner can leave a child stuck in the kernel, which no signal removes and
    which would hold a pipe open for good. On timeout the group is killed and nothing waits on it.
    """
    with tempfile.TemporaryFile("w+") as out, tempfile.TemporaryFile("w+") as err:
        proc = subprocess.Popen(cmd, stdout=out, stderr=err, text=True, start_new_session=True, **kw)
        try:
            proc.wait(timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except OSError:
                pass
            raise CompileError("%s did not finish in %d seconds" % (Path(cmd[0]).name, TIMEOUT))
        out.seek(0)
        err.seek(0)
        return subprocess.CompletedProcess(cmd, proc.returncode, out.read(), err.read())


REMNANT_BLOCK = re.compile(r" #APP\n\s*# linker remnant\n.*?\n #NO_APP\n", re.S)
# The same block when GCC wrote it in one #APP run with the file-scope asm before it (an ASM_FUNC
# just before the remnant): only its own lines move.
REMNANT_LINES = re.compile(r"^\t# linker remnant\n.*?^\t\.set at\n", re.S | re.M)
STATIC_INIT = re.compile(r"^\t\.ent\t__static_initialization_and_destruction_0$", re.M)
CONSTRUCTOR = re.compile(r"^\t\.align\t\d+\n\t\.globl\t_GLOBAL_\$I\$", re.M)


def place_remnants(asm):
    """Move the LINKER_REMNANT_AFTER_INIT blocks a file writes after its last function to just
    before its _GLOBAL_$I$, where retail has them (include/asm_func.h). GCC emits a file-scope asm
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


# An included assembly function, and an included .data label, as include/asm_func.h writes them.
INCLUDED_TEXT = re.compile(r'\.section \.text(\n\t\.set noat\n\t\.set noreorder\n\t\.include "build/\w+/asm_func/(func_[0-9A-F]{8})\.s")')
INCLUDED_FUNC = re.compile(r'\.include "build/\w+/asm_func/func_[0-9A-F]{8}\.s"')
INCLUDED_DATA = re.compile(r'\.section \.data(\n\t\.include "build/\w+/asm_func/(D_[0-9A-F]{8})\.s")')
INCLUDED_LABEL = re.compile(r'\.include "build/\w+/asm_func/D_[0-9A-F]{8}\.s"')
INCLUDED_RODATA = re.compile(r'\.section \.rodata\n\t\.include "build/\w+/asm_func/D_[0-9A-F]{8}\.s"')


def included_sections(asm):
    """`asm` with each included assembly function and each included .data label in a section of its
    own, as -fdata-sections gives each C global: packed in the one .text or .data, a reference past
    one's end (func_X + 8) would resolve to the next one (tools/check.py). A branch from one
    included function to a label of another would then cross sections; none does. After the
    function, .text is current again, as the macro leaves it: the compiler goes on writing the
    file's functions there."""
    asm, n = INCLUDED_TEXT.subn(r'.section .text.\2,"ax",@progbits\1\n\t.section .text', asm)
    if n != len(INCLUDED_FUNC.findall(asm)):
        raise CompileError("INCLUDE_ASM is written in a form INCLUDED_TEXT does not match: "
                           "keep tools/compile.py in step with include/asm_func.h")
    asm, d = INCLUDED_DATA.subn(r'.section .data.\2,"aw",@progbits\1', asm)
    if d != len(INCLUDED_LABEL.findall(asm)) - len(INCLUDED_RODATA.findall(asm)):
        raise CompileError("INCLUDE_DATA or INCLUDE_RODATA is written in a form tools/compile.py does "
                           "not match: keep it in step with include/asm_func.h")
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


def implementation_marker(ii):
    """Name the preprocessed unit's main file as the compiler is given it. cc1plus of 2.9-ee-991111
    takes a line marker that names the source for an included file, and then refuses
    `#pragma implementation` as not at top level (2.95.3 does not); markers naming the unit itself
    keep the pragma at top level. The name only reaches the debugging sections."""
    text = ii.read_text()
    first = text.split("\n", 1)[0]
    if first.startswith("# 1 \""):
        main = first[4:]
        text = re.sub(r'^(# \d+ )%s' % re.escape(main), lambda m: m.group(1) + '"%s"' % ii, text, flags=re.M)
        ii.write_text(text)


def compile_file(src, out, flags=None, keep_asm=None, source=None, whole=False, keep_dumps=None, keep=None,
                 defines=()):
    """Compile `src` to the object `out`. Returns the cc1plus assembly text.

    source: the file whose config/cflags.tsv row applies (a version's unit takes its shared file's).
    whole: compile it as the original was, without -fdata-sections (a whole file of
    config/us/files.tsv, linked as one object).
    keep: a test of a function's name; the other functions' code is left out of the object (for
    a tool that scores one function by the object's whole .text).
    keep_dumps: a folder to copy the compiler's RTL dumps into (unit.ii.lreg and the others the
    flags ask for with -d, tools/regalloc.py), with the final assembly as unit.s.
    defines: preprocessor options added to the file's (-DSLY1_CLEAN for the clean build).
    """
    src = Path(src).resolve()
    source = Path(source).resolve() if source else src
    release = compiler_for(source)
    # Without the Linux build, its Windows companion builds the file: the
    # build still works, but what only the Linux build gives cannot match.
    is_c = src.suffix == ".c"
    linux = linux_cc1plus(release, "cc1" if is_c else "cc1plus") if release in LINUX_COMPANION else None
    run, cpp, cc1plus, ee_as = tools(LINUX_COMPANION.get(release, release))
    if is_c:
        cc1plus = cc1plus.parent / "cc1.exe"
        if not cc1plus.exists():
            raise CompileError("no %s" % cc1plus)
    flags = flags if flags is not None else flags_for(source)
    # The original assembly functions the file includes (include/asm_func.h), written from the
    # disassembly before the assembler reads them; the clean build (SLY1_CLEAN) includes none.
    text = src.read_text()
    defines = list(defines)
    if "-DSLY1_CLEAN" not in defines:
        asm_func.write(asm_func.included(text))
        asm_func.write_rodata(asm_func.included_rodata(text))
        asm_func.write_data(asm_func.included_data(text))
    with tempfile.TemporaryDirectory(prefix="sly1-cc-") as tmp:
        ii, s = Path(tmp).resolve() / "unit.ii", Path(tmp).resolve() / "unit.s"
        if linux:
            command, tree = linux
            compiler = linux_runner([ROOT.resolve(), tree, ii.parent]) + command
        else:
            compiler = run + [str(cc1plus)]
        # The Windows tools get paths relative to the repository root, where they run.
        for cmd, name in ((run + [str(cpp)] + (C_DEFINES if is_c else CPP_DEFINES) + defines + [os.path.relpath(src, ROOT), str(ii)], "cpp"),
                          (compiler + ["-quiet"] + flags + ([] if whole else LAYOUT_FLAGS) + [str(ii), "-o", str(s)], "cc1plus")):
            proc = run_step(cmd, cwd=ROOT)
            if proc.returncode or (proc.stderr.strip() and not s.exists() and cmd[-1] == str(s)):
                raise CompileError(((proc.stderr or proc.stdout).strip() or "%s failed" % name)
                                   + exit_note(proc.returncode))
            if name == "cpp" and "#pragma implementation" in text:
                implementation_marker(ii)
        asm = s.read_text()
        # -dp (tools/regalloc.py) marks each instruction with its insn; the steps below read
        # instruction lines without comments, so the marks come off first and go back after them.
        marked, asm = asm, INSN_MARK.sub("", asm)
        placed = place_remnants(asm)
        if placed != asm:
            asm = placed
            s.write_text(asm)
        if not whole:   # a whole file's object keeps its one .text, as retail's
            asm = included_sections(asm)
        names = generated_names(source)
        if names:
            asm = rename_generated(asm, names, strict=(ROOT / "src") in Path(src).resolve().parents)
        statics = static_names(source)
        if statics:
            asm = rename_statics(asm, statics, strict=(ROOT / "src") in Path(src).resolve().parents)
        if keep:
            asm = only_functions(asm, keep)
        if release == "2.9-ee-991111":
            # The assembler that built Sony's libraries put a volatile store into the slot of
            # the call after it; ours leaves the slot empty (tools/volatile_slots.py).
            asm = volatile_slots.fill(asm)
        as_flags = [f for f in flags if f.startswith(("-G", "-O"))] + os.environ.get("SLY1_ASFLAGS", "").split()
        # Ours pads a short loop wrongly where its fragment list breaks near the loop's label, the
        # original never did (tools/short_loops.py). Each loop is assembled
        # on its own first, and the text then carries the padding it got there.
        loops = short_loops.oracle(asm)
        pads = {}
        if loops:
            probe = Path(tmp) / "loops.s"
            probe.write_text(loops)
            proc = run_step(run + [str(ee_as)] + as_flags + [str(probe), "-o", str(probe.with_suffix(".o"))], cwd=ROOT)
            if proc.returncode:
                raise CompileError("short loops: " + proc.stderr.strip())
            pads = short_loops.padding(probe.with_suffix(".o").read_bytes())
        asm = short_loops.rewrite(asm, pads)
        if marked != asm and INSN_MARK.search(marked):
            asm = restore_marks(asm, marked)
        s.write_text(asm)
        if keep_asm:
            Path(keep_asm).write_text(asm)
        if keep_dumps:
            Path(keep_dumps).mkdir(parents=True, exist_ok=True)
            for dump in Path(tmp).glob("unit.ii.*"):
                shutil.copyfile(dump, Path(keep_dumps) / dump.name)
            Path(keep_dumps, "unit.s").write_text(asm)
        proc = run_step(run + [str(ee_as)] + as_flags + [str(s), "-o", str(Path(tmp) / "unit.o")], cwd=ROOT)
        if not proc.returncode:
            # ee-as (1999) leaves local symbols after the symbol table's sh_info, which modern ld
            # refuses; objcopy writes the same sections and code back with the table in order.
            proc = subprocess.run([objcopy(), str(Path(tmp) / "unit.o"), str(out)], capture_output=True, text=True)
        if proc.returncode:
            raise CompileError(proc.stderr.strip())
    return asm


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("src")
    parser.add_argument("out")
    parser.add_argument("--flags", help="override config/cflags.tsv")
    parser.add_argument("--asm", help="also write cc1plus's assembly here")
    args = parser.parse_args(argv)
    try:
        compile_file(args.src, args.out, args.flags.split() if args.flags else None, args.asm)
    except CompileError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
