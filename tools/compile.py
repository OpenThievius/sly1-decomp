# SPDX-License-Identifier: CC0-1.0
"""Compile one C++ or C file of the game to an object.

    python3 tools/compile.py FILE.cpp OUT.o [-D NAME[=VALUE] ...] [--flags "-O2 ..."] [--asm OUT.s]

The compiler driver's steps, run one by one: the release's preprocessor (cpp) with the driver's
predefined macros, the release's cc1plus (cc1 for a `.c` file), then the driver's assembler, the
`ee/bin/as` of 2.9-ee-991111 (GNU as 2.9-ee-991111b), with the options the driver gives it (-G and
-O from the file's flags). The assembler matters: it expands `move` to `daddu`, puts no `nop`
after `mtc1` and pads short loops for the R5900's short-loop erratum (docs/TOOLCHAIN.md). Sony's
libraries go through the assembler that built them where the toolchain has it (slots_filled).
tools/toolchain.py finds the programs, Windows or Linux ones, and what runs them. What the
compiler warns of is printed.

A file's compiler and flags come from config/cflags.tsv: its own row (`file<TAB>flags<TAB>compiler`,
the compiler optional), or the `default` row and the `compiler` row. The game is built with SN
Systems' GCC 2.95.3; Sony's libraries with Sony's 2.9-ee-991111, and the math library and the
compiler's runtime with its Linux build, 2.9-ee-991111-01, whose preprocessor is the one of
2.9-ee-991111 (toolchain.COMPANION).

Next to the object, OUT.d lists the files the unit included, for make.
"""

import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import NamedTuple, Optional

sys.path.insert(0, str(Path(__file__).resolve().parent))
import toolchain  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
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
# A compile takes a second or two; a run under the Windows runner can hang for good (seen with
# wibo), so every step gives up after this many seconds and the file counts as not compiling.
TIMEOUT = int(os.environ.get("SLY1_COMPILE_TIMEOUT", "120"))
# Sony's libraries, the files compiled with this release, were assembled by Sony's June-2000 build
# of GNU as (toolchain.slot_filling_assembler), which moves the instruction before a call or a
# return into its delay slot, all but the graphics library (docs/TOOLCHAIN.md, "The pipeline").
LIBRARY_RELEASE = "2.9-ee-991111"
SLOTS_LEFT_EMPTY = ("src/sdk/graph.c",)
# A warning that says nothing here: the compiler checks an inline helper's "i" operand in the
# helper's own body, where it is still a parameter. A call that gives it no constant is an error.
IGNORED_WARNING = "warning: asm operand 1 probably doesn't match constraints"
# What the compiler prints ahead of a warning, to say where it is.
WARNING_CONTEXT = re.compile(r"^In file included from |^ +from |: (?:In (?:function|method) |At top level)")
# A line marker of the preprocessed unit: # LINE "FILE" FLAGS.
LINE_MARKER = re.compile(r'^# \d+ "([^"]+)"', re.M)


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


class Tools(NamedTuple):
    """The commands running a release's programs: cpp, cc1 and cc1plus (None where missing) and
    the assembler."""
    cpp: list
    cc1: Optional[list]
    cc1plus: Optional[list]
    assembler: list


def slots_filled(source, release):
    """Whether retail's assembler filled the delay slots of `source` (the file whose
    config/cflags.tsv row applies), compiled by `release`."""
    path = Path(source).resolve()
    return release == LIBRARY_RELEASE and not (
        path.is_relative_to(ROOT) and path.relative_to(ROOT).as_posix() in SLOTS_LEFT_EMPTY)


def tools(release=None, source=None):
    """The programs that build a release's files, with the assembler of `source` when it is given:
    the one that built its library where that is here, else the toolchain's. A COMPANION release
    takes the other's preprocessor, and its compilers too when its own are missing."""
    if not toolchain.trees():
        raise CompileError("no toolchain: set SLY1_TOOLCHAIN or link ./toolchain (docs/TOOLCHAIN.md)")
    release = release or os.environ.get("SLY1_COMPILER") or compiler_release()
    base = toolchain.COMPANION.get(release, release)
    cpp = toolchain.program(base, "cpp")
    if cpp is None:
        raise CompileError("no cpp of %s, or nothing to run it (python3 tools/toolchain.py)" % base)
    fronts = [toolchain.program(release, f) or (toolchain.program(base, f) if base != release else None)
              for f in ("cc1", "cc1plus")]
    filled = source is not None and slots_filled(source, release)
    ee_as = (toolchain.slot_filling_assembler() if filled else None) or toolchain.assembler()
    if ee_as is None:
        raise CompileError("no ee/bin/as of %s, or nothing to run it (python3 tools/toolchain.py)"
                           % toolchain.ASSEMBLER_RELEASE)
    return Tools(cpp, fronts[0], fronts[1], ee_as)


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


def warnings_of(text):
    """What a compiler printed without its IGNORED_WARNINGs, nor the lines that only said where
    those are."""
    out, context = [], []
    for line in text.splitlines():
        if WARNING_CONTEXT.search(line):
            context.append(line)
        elif IGNORED_WARNING in line:
            context = []
        else:
            out += context + [line]
            context = []
    return "\n".join(out)


def included_files(ii_text):
    """The files a preprocessed unit read, as its line markers name them, in order."""
    seen = []
    for name in LINE_MARKER.findall(ii_text):
        if name not in seen and not name.startswith("<") and (ROOT / name).is_file():
            seen.append(name)
    return seen


def write_depfile(out, src, deps):
    """OUT.d for make: the object depends on its source and every file it included; each of those
    is also a target of its own, so that a header that is gone does not stop the build."""
    rel = [os.path.relpath(src, ROOT)] + [d for d in deps if d != os.path.relpath(src, ROOT)]
    text = "%s: %s\n" % (out, " \\\n  ".join(rel)) + "".join("%s:\n" % d for d in rel[1:])
    Path(out).with_suffix(".d").write_text(text)


class Unit:
    """What a `rewrite` step of compile_file is given: the file compiled, the file whose
    config/cflags.tsv row applies, the compiler release, the flags, the command running the
    assembler, and `assemble(text)`, which returns the object that assembler makes of a source."""

    def __init__(self, src, source, release, flags, assembler, assemble):
        self.src, self.source, self.release, self.flags = src, source, release, flags
        self.assembler, self.assemble = assembler, assemble


def compile_file(src, out, flags=None, source=None, defines=(), rewrite=None, keep_asm=None, keep_dumps=None,
                 depfile=False, release=None, warnings=None):
    """Compile `src` to the object `out`. Returns the compiler's assembly text, after `rewrite`.

    source: the file whose config/cflags.tsv row applies (by default `src`).
    defines: preprocessor options added to the driver's (-DNAME, -include FILE).
    rewrite: a function (assembly, Unit) -> assembly run before the assembler.
    keep_asm: a path to write the final assembly to.
    keep_dumps: a folder to copy the compiler's RTL dumps into (the -d flags), with the final
    assembly as unit.s.
    depfile: write OUT.d for make.
    release: the compiler release (by default config/cflags.tsv's for `source`).
    warnings: a list that takes what the compiler warned of.
    """
    src = Path(src).resolve()
    source = Path(source).resolve() if source else src
    release = release or compiler_for(source)
    is_c = src.suffix == ".c"
    progs = tools(release, source)
    front = progs.cc1 if is_c else progs.cc1plus
    if front is None:
        raise CompileError("no %s of %s, or nothing to run it (python3 tools/toolchain.py)"
                           % ("cc1" if is_c else "cc1plus", release))
    flags = flags if flags is not None else flags_for(source)
    text = src.read_text()
    as_flags = [f for f in flags if f.startswith(("-G", "-O"))] + os.environ.get("SLY1_ASFLAGS", "").split()
    with tempfile.TemporaryDirectory(prefix="sly1-cc-") as tmp:
        ii, s = Path(tmp).resolve() / "unit.ii", Path(tmp).resolve() / "unit.s"
        # The tools get paths relative to the repository root, where they run.
        for cmd, name in ((progs.cpp + (C_DEFINES if is_c else CPP_DEFINES) + list(defines)
                           + [os.path.relpath(src, ROOT), str(ii)], "cpp"),
                          (front + ["-quiet"] + flags + [str(ii), "-o", str(s)], "cc1plus")):
            proc = run_step(cmd, cwd=ROOT)
            if proc.returncode or (proc.stderr.strip() and not s.exists() and cmd[-1] == str(s)):
                raise CompileError(((proc.stderr or proc.stdout).strip() or "%s failed" % name)
                                   + exit_note(proc.returncode))
            if warnings is not None and warnings_of(proc.stderr):
                warnings.append(warnings_of(proc.stderr))
            if name == "cpp":
                deps = included_files(ii.read_text(errors="replace"))
                if "#pragma implementation" in text:
                    implementation_marker(ii)
        asm = s.read_text()

        def assemble(source_text):
            probe = Path(tmp) / "probe.s"
            probe.write_text(source_text)
            proc = run_step(progs.assembler + as_flags + [str(probe), "-o", str(probe.with_suffix(".o"))], cwd=ROOT)
            if proc.returncode:
                raise CompileError(proc.stderr.strip())
            return probe.with_suffix(".o").read_bytes()

        if rewrite:
            asm = rewrite(asm, Unit(src, source, release, flags, progs.assembler, assemble))
            s.write_text(asm)
        if keep_asm:
            Path(keep_asm).write_text(asm)
        if keep_dumps:
            Path(keep_dumps).mkdir(parents=True, exist_ok=True)
            for dump in Path(tmp).glob("unit.ii.*"):
                shutil.copyfile(dump, Path(keep_dumps) / dump.name)
            Path(keep_dumps, "unit.s").write_text(asm)
        proc = run_step(progs.assembler + as_flags + [str(s), "-o", str(Path(tmp) / "unit.o")], cwd=ROOT)
        if not proc.returncode:
            # ee-as (1999) leaves local symbols after the symbol table's sh_info, which modern ld
            # refuses; objcopy writes the same sections and code back with the table in order.
            proc = subprocess.run([objcopy(), str(Path(tmp) / "unit.o"), str(out)], capture_output=True, text=True)
        if proc.returncode:
            raise CompileError(proc.stderr.strip())
    if depfile:
        write_depfile(out, src, deps)
    return asm


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("src")
    parser.add_argument("out")
    parser.add_argument("-D", dest="defines", action="append", default=[], metavar="NAME[=VALUE]",
                        help="define a macro, as the compiler driver's -D")
    parser.add_argument("--flags", help="override config/cflags.tsv")
    parser.add_argument("--asm", help="also write the compiler's assembly here")
    args = parser.parse_args(argv)
    try:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        warnings = []
        compile_file(args.src, args.out, args.flags.split() if args.flags else None,
                     defines=["-D" + d for d in args.defines], keep_asm=args.asm, depfile=True, warnings=warnings)
        if warnings:
            print("\n".join(warnings), file=sys.stderr)
    except CompileError as e:
        print("error: %s: %s" % (args.src, e), file=sys.stderr)
        Path(args.out).unlink(missing_ok=True)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
