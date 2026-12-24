# SPDX-License-Identifier: CC0-1.0
"""Which functions of game code are original assembly, not C waiting to be matched.

    python3 matching/tools/classify_asm.py           # writes matching/layout/us/original_asm.tsv and matching/config/eu/'s
    python3 matching/tools/classify_asm.py --check   # fails when a table is out of date

Some retail code was written as assembly, and some words are what the linker left of a
function it stripped. Matching those bytes by compiling C would misrepresent where they
come from. The rules below come from the evidence in the bytes, and the table they write is
committed so that CI needs no disc.

Three kinds, over game code and Sony's libraries; a function matched in C is C and is left out.

- handwritten: the function holds an instruction the compiler cannot emit, so it was not
  made from C. A VU0 macro-mode instruction (COP2), a 128-bit multimedia instruction
  (MMI) that no function matched in C contains (COMPILER_EMITS), or the disassembler's own
  "handwritten" mark; or, in game code, a tail jump to another function, which SN GCC 2.95.3
  never writes.
- inline: C with inline assembly. The instruction that would make it hand-written sits in code
  the compiler shaped (GCC's own stack frame around it): the original developers wrote C that
  called small inline-assembly helpers, the way retail's bare sqrt.s comes from include/fpu.h's Fpu::Sqrt. It is C to
  match with shared helpers (AGENTS.md), not finished: matching/tools/progress.py does not count it.
- remnant: a run of words the linker left of a stripped function. It starts on an
  8-byte boundary, has no jump or branch in it, nothing refers to it (no instruction
  or data names it), and the code before it is finished: going back over earlier
  remnants, a `jr` and its delay slot, a tail `j`, or the start of the code. A lone epilogue
  (`jr $ra` freeing stack in its delay slot) after finished code, which nothing refers to, is one
  too, whatever its alignment: no whole function frees stack it never took. So are the nops at
  the start of the code, before the entry routine, though code takes their address.

PAL's functions that US has are classified through their US counterpart (matching/tools/progress.py).
The functions only PAL has (matching/tools/version_units.py) go through the same rules over PAL's own
code, into matching/config/eu/original_asm.tsv.

What these rules do not classify (kernel and cache instructions, max.s/min.s/sqrt.s,
fragments that contain a jump) stays unmatched and is listed by matching/tools/todo.py with its
blocker, for a person to look at.

The tables need matching/asm/us/ and matching/asm/eu/ (matching/tools/setup_asm.py) only to be written or checked.
"""

import argparse
import glob
import re
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import layout_tables  # noqa: E402
import todo  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
TABLE = paths.table("us", "original_asm.tsv")
EU_TABLE = paths.table("eu", "original_asm.tsv")  # the functions only PAL has
HEADER = "name\taddress\tsize\tkind\twhy"
CODE_START = 0x100000  # the first word of game code (matching/layout/us/layout.tsv)
BRANCH = re.compile(r"^(j|jal|jr|jalr|b|bal|beq|bne|beqz|bnez|bgez|bgtz|blez|bltz|bgezal|bltzal|beql|bnel|"
                    r"beqzl|bnezl|bgezl|bgtzl|blezl|bltzl|bc[0-3][tf]l?)$")
OWN_LINES = ("nonmatching", "glabel", "endlabel", "dlabel", "enddlabel")
# Multimedia instructions the compiler is known to emit (matching/tools/todo.py, COMPILER_EMITS).
COMPILER_EMITS = todo.COMPILER_EMITS
# Kernel, cache and system-control instructions, and the paired-pipeline ones: no function
# matched in C holds one, and neither compiler emits them from plain C (matching/docs/ASM_CLASSIFICATION.md,
# "handwritten"). sqrt.s is not here: __builtin_sqrtf gives it.
SYSTEM = {"syscall", "eret", "ei", "di", "mfc0", "mtc0", "cache", "sync", "sync.l", "sync.p", "mtsa", "mfsa",
          "multu1", "div1", "divu1", "mfhi1", "mflo1", "mthi1", "mtlo1"}
# max.s and min.s are not here: g++'s minimum and maximum operators (`a <? b`, `a >? b`) emit them
# from plain C++ under the files' own flags (func_001EAC68 is word for word one).
# The reasons handwritten() gives that inline() may find in compiled code (not the tail jump, the
# toolchain's .S members, or stores scheduled before the frame).
INLINE_REASONS = ("VU0 macro instruction", "128-bit MMI instruction", "marked handwritten by the disassembler",
                  "kernel or system instruction")
PROLOGUE_REACH = 4  # how many instructions GCC may schedule before it sets up the frame
FRAME = re.compile(r"^addiu\s+\$sp, \$sp, -0x")
STORES = {"sw", "swc1", "sd", "sq", "sh", "sb"}


def ops_of(lines):
    """The mnemonics of a listing, without its labels."""
    out = []
    for line in lines:
        if line.startswith(("jlabel", ".L")):
            continue
        parts = line.split()
        if parts:
            out.append(parts[0])
    return out


def ends_finished(ops):
    """True when a listing ends in a return or a tail jump, whose delay slot may be followed by padding."""
    for i in range(len(ops) - 1, -1, -1):
        if ops[i] in ("jr", "j"):
            return all(o == "nop" for o in ops[i + 2:])
        if ops[i] != "nop":
            # a real instruction after the last jump is not a delay slot with padding behind it
            return i >= 1 and ops[i - 1] in ("jr", "j")
    return False


def stores_before_frame(lines):
    """True when the stack frame is set up after a store and a nop: hand-scheduled, never compiled."""
    ins = [l for l in lines if l.split() and not l.startswith(("jlabel", ".L"))]
    for i, line in enumerate(ins):
        if FRAME.match(line):
            before = [x.split()[0] for x in ins[:i]]
            return "nop" in before and any(o in STORES for o in before)
    return False


def epilogue_tail(lines):
    """True when a listing is only a return that frees stack: `jr $ra` with a positive stack
    adjustment in its delay slot. No whole function frees stack it never took, so it is the end of
    a stripped one."""
    ins = []
    for line in lines:
        parts = line.split(None, 1)
        if parts and not line.startswith(("jlabel", ".L")):
            ins.append((parts[0], parts[1].replace(" ", "") if len(parts) > 1 else ""))
    while ins and ins[-1][0] == "nop":
        ins.pop()  # the padding behind the delay slot
    if len(ins) != 2 or ins[0] != ("jr", "$ra"):
        return False
    m = re.match(r"\$sp,\$sp,(0x[0-9A-Fa-f]+|\d+)$", ins[1][1])
    return ins[1][0] == "addiu" and m is not None and int(m.group(1), 0) > 0


def handwritten(ops, kind, lines=()):
    """Why a function is original assembly, or None."""
    if any(todo.VU.match(o) for o in ops):
        return "VU0 macro instruction"
    if any(todo.MMI.match(o) and o not in COMPILER_EMITS for o in ops):
        return "128-bit MMI instruction"
    if kind == "handwritten":
        return "marked handwritten by the disassembler"
    hit = sorted({o for o in ops if o in SYSTEM})
    if hit:
        return "kernel or system instruction (%s)" % ", ".join(hit)
    if stores_before_frame(lines):
        return "stores and nops before the stack frame is set up"
    return None


def compiled_frame(lines):
    """True when a listing has the compiler's own frame: `addiu $sp, $sp, -N` among its first
    instructions (GCC may schedule a load or two before it) and the same N freed later."""
    ins = [line.replace(" ", "") for line in lines if line.split() and not line.startswith(("jlabel", ".L"))]
    for line in ins[:PROLOGUE_REACH]:
        m = re.match(r"addiu\$sp,\$sp,-(0x[0-9A-Fa-f]+|\d+)$", line)
        if m:
            size = int(m.group(1), 0)
            return any(re.match(r"addiu\$sp,\$sp,(0x[0-9A-Fa-f]+|\d+)$", x) and int(x.split(",")[-1], 0) == size
                       for x in ins)
    return False


def inline(why, lines):
    """Why a function the rules above call hand-written is C with inline assembly, or None. Its
    special instruction sits in code the compiler shaped: inside GCC's own stack frame (the
    VU0, MMI and system instructions of a function that also calls, saves and schedules as
    compiled code does), the way retail's bare sqrt.s comes from include/fpu.h's Fpu::Sqrt. A
    frameless leaf stays hand-written: its shape does not tell."""
    if why.startswith(INLINE_REASONS) and compiled_frame(lines):
        return "C with inline assembly: %s in the compiler's frame" % why
    return None


def game_tail_jump(addr, lines, key="us"):
    """Why a game-code function that ends in a tail jump is original assembly, or None: SN GCC
    2.95.3, which builds the game, never turns a call into a jump (Sony's 2.9-ee, which builds
    the libraries, does)."""
    if addr >= todo.code_range_of(addr, key)[3] or todo.code_range_of(addr, key)[5] != "src/game":
        return None
    ins = [line.split() for line in lines if line.split() and not line.startswith(("jlabel", ".L"))]
    while ins and ins[-1][0] == "nop":
        ins.pop()
    last = ins[-1] if ins and ins[-1][0] == "j" else ins[-2] if len(ins) > 1 else None
    if last and last[0] == "j" and last[-1].startswith("func_"):
        return "a tail jump, which the game's compiler never writes"
    return None


def classify(funcs, bodies, references, sdk=None, key="us"):
    """[(name, addr, size, kind, why)] for the functions given.

    funcs: (name, addr, size, kind) in any order; bodies: {name: listing lines};
    references: {name: how many times the asm outside its own labels names it};
    sdk: {name: why} for functions the toolchain's own archives say were assembled (sdk_assembly()).
    """
    sdk = sdk or {}
    out = []
    ok = True  # the code before is finished: true at the start of game code
    for name, addr, size, kind in sorted(funcs, key=lambda f: f[1]):
        lines = bodies.get(name, [])
        tags = todo.tags_of(lines, kind)
        ops = ops_of(lines)
        leftover = (name not in sdk and "fragment" in tags and ok and addr % 8 == 0
                    and not any(BRANCH.match(o) for o in ops) and references.get(name, 0) == 0)
        # The leftover rules come before the VU0 rule: a run with no entry, no return and no caller is
        # what the linker left whatever its instructions are (a stripped vector function's tail).
        why = sdk.get(name) or (None if leftover else handwritten(ops, kind, lines)) or game_tail_jump(addr, lines, key)
        if why:
            shaped = None if name in sdk else inline(why, lines)
            out.append((name, addr, size, "inline", shaped) if shaped else (name, addr, size, "handwritten", why))
            ok = ends_finished(ops)
            continue
        if leftover:
            out.append((name, addr, size, "remnant", "stripped-function leftover"))
            continue  # the chain stays finished across a remnant
        if addr == CODE_START and ops and all(o == "nop" for o in ops):
            # The words before the entry routine: the startup file's own padding. Code takes their
            # address as the start of the code, which names no function.
            out.append((name, addr, size, "remnant", "padding before the entry routine"))
            continue
        if ok and references.get(name, 0) == 0 and epilogue_tail(lines):
            out.append((name, addr, size, "remnant", "stripped-function epilogue"))
            continue
        ok = ends_finished(ops)
    return out


def references_of(names, key="us"):
    """{name: occurrences in the version's asm outside its own labels}."""
    counts = {n: 0 for n in names}
    pattern = re.compile(r"\b(func_[0-9A-Fa-f]{8})\b")
    for path in glob.glob(str(paths.ASM / key / "**" / "*.s"), recursive=True):
        for line in Path(path).read_text().splitlines():
            if line.startswith(OWN_LINES):
                continue
            for m in pattern.finditer(line):
                if m.group(1) in counts:
                    counts[m.group(1)] += 1
    return counts


ARCHIVES = ("libc.a", "libm.a")  # the toolchain's ee/lib archives the game links


def sdk_assembly(funcs):
    """{name: why} for the functions whose code is a member of the toolchain's libc.a or libm.a that
    was assembled from a .S file, as that member's debug section (.mdebug) names its source.

    The member's code is compared with retail's word for word, apart from the fields its
    relocations fill in. Only the .S or .c of the source is used: no code, name or header of the
    archive is taken. Without the archives the tables would lose rows, so that is an error.
    """
    import subprocess
    import tempfile
    import build
    import check
    import elf
    import toolchain
    trees = toolchain.trees()
    image = check.retail_image("us")
    by_size = {}
    for name, addr, size, _kind in funcs:
        by_size.setdefault(size, []).append((name, addr))
    out = {}
    for archive in ARCHIVES:
        path = next((t / "ee" / "lib" / archive for t in trees if (t / "ee" / "lib" / archive).exists()), None)
        if path is None:
            raise SystemExit("error: no tree of the toolchain holds ee/lib/%s, which the tables rest on: add the "
                             "SDK's ee/gcc folder to SLY1_TOOLCHAIN, after the others (matching/README.md, \"Setup\")" % archive)
        with tempfile.TemporaryDirectory(prefix="sly1-sdk-") as tmp:
            subprocess.run([build.tool("ar"), "x", str(path)], cwd=tmp, check=True)
            for member in sorted(Path(tmp).glob("*.o")):
                obj = elf.Elf(member.read_bytes())
                debug = next((obj.contents(s) for s in obj.sections if s["name"] == ".mdebug"), b"")
                m = re.search(rb"([\w./+-]+\.([Sc]))\x00", debug)    # the member's source file
                if not m or m.group(2) != b"S":
                    continue
                for text in (s for s in obj.sections if s["name"].startswith(".text") and s["size"]):
                    code = obj.contents(text)
                    masks = {}
                    for off, rtype, _sym in obj.relocations(text["name"]):
                        masks[off] = 0x03FFFFFF if rtype == elf.R_MIPS_26 else 0xFFFF
                    for name, addr in by_size.get(len(code), []):
                        theirs = image.read_vaddr(addr, len(code))
                        same = all(((int.from_bytes(code[i:i + 4], "little") ^ int.from_bytes(theirs[i:i + 4], "little"))
                                    & ~masks.get(i, 0) & 0xFFFFFFFF) == 0 for i in range(0, len(code), 4))
                        if same:
                            out[name] = "assembled from a .S source (the toolchain's %s)" % archive
    return out


def derive():
    bodies = todo.bodies()
    done = todo.finished()
    funcs = todo.functions()
    refs = references_of([f[0] for f in funcs])
    # Every function takes part, so a remnant sees the code before it; one matched in C is C.
    return [r for r in classify(funcs, bodies, refs, sdk_assembly(funcs)) if r[0] not in done]


def derive_only_eu():
    """The rows for the functions only PAL has and src/ does not define, under PAL's names."""
    import version_check
    import version_src
    done = {"func_" + n[len("func_eu_"):] for n in version_check.only_eu()}
    only = {name for name, _a, _s, _f in version_src.only_here("eu")} - done
    funcs = todo.functions("eu")
    refs = references_of([f[0] for f in funcs], "eu")
    # Every PAL function takes part, so a remnant sees the code before it.
    ruled = classify(funcs, todo.bodies("eu"), refs, key="eu")
    rows = [r for r in ruled if r[0] in only]
    # A function only PAL has whose bytes are one of US's original-assembly functions (the same
    # libc routine linked twice) is that, whatever the archive's member names could not say.
    import check
    us_img, eu_img = check.retail_image("us"), check.retail_image("eu")
    us_rows = {}
    for line in TABLE.read_text().splitlines()[1:] if TABLE.exists() else []:
        name, addr, size, kind, _why = line.split("\t")
        if kind != "inline":
            us_rows.setdefault(int(size), []).append((name, int(addr, 16), kind))
    have = {r[0] for r in rows}
    # Every function only PAL has, the libraries' too (version_src.only_here lists game code only).
    unpaired = {l.split("\t")[0] for l in (paths.table("eu", "map.tsv")).read_text().splitlines()[1:]
                if l.split("\t")[3] == "-"} - done
    for name, addr, size in [(f[0], f[1], f[2]) for f in funcs if f[0] in unpaired and f[0] not in have]:
        body = eu_img.read_vaddr(addr, size)
        for us_name, us_addr, kind in us_rows.get(size, []):
            if us_img.read_vaddr(us_addr, size) == body:
                rows.append((name, addr, size, kind, "the bytes of US %s (%s)" % (us_name, kind)))
                break
    # The libraries' functions only PAL has that are not US's bytes go through the same rules as
    # game code's (a stripped function's leftover words after PAL's own routines, func_0020A870).
    have = {r[0] for r in rows}
    rows += [r for r in ruled if r[0] in unpaired and r[0] not in have]
    return sorted(rows, key=lambda r: r[1])


def render(rows):
    return HEADER + "\n" + "".join("%s\t%08X\t%d\t%s\t%s\n" % r for r in sorted(rows, key=lambda r: r[1]))


def read_table(path=None):
    """{name: kind} of matching/layout/us/original_asm.tsv (or another version's table), or empty when the
    table does not exist."""
    return layout_tables.read_original_asm(path or TABLE)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)
    tables = [(TABLE, render(derive())), (EU_TABLE, render(derive_only_eu()))]
    if args.check:
        stale = [t for t, text in tables if not t.exists() or t.read_text() != text]
        for t in stale:
            print("stale: %s (run python3 matching/tools/classify_asm.py)" % t.relative_to(ROOT))
        return 1 if stale else 0
    for table, text in tables:
        table.parent.mkdir(parents=True, exist_ok=True)
        table.write_text(text)
        kinds = {}
        for k in read_table(table).values():
            kinds[k] = kinds.get(k, 0) + 1
        print("wrote %s: %s" % (table.relative_to(ROOT),
                                ", ".join("%d %s" % (v, k) for k, v in sorted(kinds.items())) or "nothing"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
