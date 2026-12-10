# SPDX-License-Identifier: CC0-1.0
"""The VU microcode tools: the instruction set, an assembler for our own source syntax, a VIF/DMA
packet writer for the `.vutext` section, a disassembler and a simulator of VU0 and VU1.

    python3 tools/vu.py roundtrip [--version us]  # decode and re-encode every pair of .vutext
    python3 tools/vu.py disasm [--version us]     # retail's section as source, build/us/vu/ only
    python3 tools/vu.py analyze [--version us]    # per entry: code reached, memory, GIF packets
    python3 tools/vu.py scenarios [--source SECTION.vsm] [--coverage]
                                  # the programs run on the EE's layouts; ours compared to retail's
    python3 tools/vu.py replay STATE.p2s ... [--source SECTION.vsm] [--coverage]
                                  # the frames of PCSX2 savestates, the same way
    python3 tools/vu.py asm SOURCE.vsm -o OUT.bin [--version us] [-D NAME=EXPR] [--gas OUT.s]
                                                  [--symbols OUT.sym]

Everything here is derived from public sources and from retail's own bytes (docs/VU_MICROCODE.md,
"Where the encodings come from"): the encodings the VU shares with the EE's VU0 macro
instructions are the ones GNU as (-march=r5900) emits for those (tests/test_vu.py checks every one
against it when the assembler is installed); the flag bits and the pipeline latencies are
ps2tek's; the rest of the lower instructions' encodings were read from retail's microcode, whose
every pair decodes and re-encodes to its own 64 bits. A disassembly of retail's microcode is only
ever written under build/ (gitignored), never into the repository.

## Source syntax

One instruction pair per line, the upper instruction first, `|` between them:

    loop:   mulax.xyzw acc, vf4, vf1     | lq.xyzw vf1, 1(vi2)
            maddy.xyzw vf5, vf5, vf2     | iaddiu vi2, vi2, 3
            nop[e]                       | nop
            nop                          | b loop

A line with only one side gets a `nop` on the other (a mnemonic that only one unit has says which
side it is). The upper instruction takes the flag bits as a suffix: `nop[e]` (end), `[m]`, `[d]`,
`[t]`; the I bit is written as the lower instruction `loi VALUE` (a float, 0xBITS, or an
expression: a float value is loaded as that float, an integer as those bits). Comments start
with `;` or `//`. Vector registers are vf0..vf31, integer registers vi0..vi15; a field of a
vector register is written vf3.x. Immediates are expressions over numbers and symbols (+ - * /
% << >> & | ^ ~, parentheses); a label's value is its byte address in micro memory, and a branch
or `bal` takes a label. Directives:

    .vu0 / .vu1                 which unit the next .micro block is for (micro memory size)
    .micro NAME [, ORG]         start an image of micro memory, at byte address ORG (default 0)
    .endmicro
    .org EXPR / .align EXPR     inside an image: move to a byte address / to a multiple (with
                                nop pairs)
    NAME = EXPR / .equ NAME, EXPR   a symbol (its value may be a float, for `loi NAME`)
    .global NAME                export a symbol (an image's labels export their VU byte address)
    .include "FILE"             read FILE (relative to the including file) in place
    .if EXPR / .else / .endif   assemble the lines of the first branch only when EXPR is not
                                zero; `asm --version KEY` (and the build) sets VERSION_<KEY> to
                                1 and the other versions' to 0

All labels and symbols share one namespace, across included files too.

Outside an image the source describes the bytes of the section (the EE's addresses):

    label:                      an address in the section (exported with .global)
    .dma ID [ADDR]              a DMA tag (cnt, next, ref, refs, call, ret, end, refe); its QWC
                                counts the quadwords after the tag up to the next .dma or
                                .enddma (cnt, call, ret, end), or ADDR..(the matching .enddma)
    .enddma
    .vif CODE [IMM [, NUM]]     a VIF code (nop, mscal, mscalf, mscnt, flush, flusha, flushe,
                                itop, base, offset, stcycl, ...)
    .mpg NAME [, START, END]    MPG codes and payload uploading image NAME (or its byte range),
                                in chunks of at most 256 pairs, each code placed so that its
                                payload is 8-byte aligned (a VIF nop before it when needed)
    .align EXPR                 zeros up to a multiple of EXPR
    .word EXPR, ...             32-bit words
"""

import argparse
import ast
import math
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))

# --------------------------------------------------------------------------------------------
# The instruction set
# --------------------------------------------------------------------------------------------

FLAG_BITS = {"i": 31, "e": 30, "m": 29, "d": 28, "t": 27}
DEST_LETTERS = "xyzw"  # x is dest bit 3 (word bit 24), w bit 0 (word bit 21)
NOP_UPPER = 0x000002FF
NOP_LOWER = 0x8000033C

# Bit fields: name -> (shift, width, signed)
FIELDS = {
    "dest": (21, 4, False),
    "ft": (16, 5, False),
    "fs": (11, 5, False),
    "fd": (6, 5, False),
    "bc": (0, 2, False),
    "fsf": (21, 2, False),
    "ftf": (23, 2, False),
    "it": (16, 5, False),
    "is": (11, 5, False),
    "id": (6, 5, False),
    "imm5": (6, 5, True),
    "imm11": (0, 11, True),
    "imm24": (0, 24, False),
}


def _get(word, name):
    shift, width, signed = FIELDS[name]
    v = (word >> shift) & ((1 << width) - 1)
    if signed and v >> (width - 1):
        v -= 1 << width
    return v


def _put(name, value):
    shift, width, signed = FIELDS[name]
    lo, hi = (-(1 << (width - 1)), (1 << (width - 1)) - 1) if signed else (0, (1 << width) - 1)
    if not lo <= value <= hi:
        raise ValueError("%s %d out of range %d..%d" % (name, value, lo, hi))
    return (value & ((1 << width) - 1)) << shift


def _mask(name):
    shift, width, _ = FIELDS[name]
    return ((1 << width) - 1) << shift


# Operand kinds and the fields they occupy. "imm15" (iaddiu) and "imm12" (fsand) are split.
OPERAND_FIELDS = {
    "fd": ("fd",), "fs": ("fs",), "ft": ("ft",),
    "id": ("id",), "is": ("is",), "it": ("it",),
    "fs.f": ("fs", "fsf"), "ft.f": ("ft", "ftf"),
    "imm5": ("imm5",), "imm24": ("imm24",),
    "imm15": ("imm11", "dest"), "imm12": ("imm11", "fsf"),
    "off(is)": ("imm11", "is"), "off(it)": ("imm11", "it"),
    "(is++)": ("is",), "(it++)": ("it",), "(--is)": ("is",), "(--it)": ("it",), "(is)": ("is",),
    "tgt": ("imm11",),
    "acc": (), "q": (), "i": (), "p": (), "r": (), "vi1": (),
}

# An instruction description: (mnemonic, operands, has_dest, opcode bits, opcode mask).
# Upper: bits 0-5 select the operation; 0x3C-0x3F select the second table by bits 6-10 and 0-1.
_BC = "xyzw"
UPPER = {}
for i, base in enumerate(("add", "sub", "madd", "msub", "max", "mini", "mul")):
    for b in range(4):
        UPPER[(i << 2) | b] = (base + _BC[b], ("fd", "fs", "ft"))
for op, name, ops in (
        (0x1C, "mulq", ("fd", "fs", "q")), (0x1D, "maxi", ("fd", "fs", "i")),
        (0x1E, "muli", ("fd", "fs", "i")), (0x1F, "minii", ("fd", "fs", "i")),
        (0x20, "addq", ("fd", "fs", "q")), (0x21, "maddq", ("fd", "fs", "q")),
        (0x22, "addi", ("fd", "fs", "i")), (0x23, "maddi", ("fd", "fs", "i")),
        (0x24, "subq", ("fd", "fs", "q")), (0x25, "msubq", ("fd", "fs", "q")),
        (0x26, "subi", ("fd", "fs", "i")), (0x27, "msubi", ("fd", "fs", "i")),
        (0x28, "add", ("fd", "fs", "ft")), (0x29, "madd", ("fd", "fs", "ft")),
        (0x2A, "mul", ("fd", "fs", "ft")), (0x2B, "max", ("fd", "fs", "ft")),
        (0x2C, "sub", ("fd", "fs", "ft")), (0x2D, "msub", ("fd", "fs", "ft")),
        (0x2E, "opmsub", ("fd", "fs", "ft")), (0x2F, "mini", ("fd", "fs", "ft"))):
    UPPER[op] = (name, ops)

UPPER_SPECIAL = {}
for i, base in enumerate(("adda", "suba", "madda", "msuba")):
    for b in range(4):
        UPPER_SPECIAL[(i << 2) | b] = (base + _BC[b], ("acc", "fs", "ft"))
for b in range(4):
    UPPER_SPECIAL[0x18 | b] = ("mula" + _BC[b], ("acc", "fs", "ft"))
for k, n in enumerate((0, 4, 12, 15)):
    UPPER_SPECIAL[0x10 | k] = ("itof%d" % n, ("ft", "fs"))
    UPPER_SPECIAL[0x14 | k] = ("ftoi%d" % n, ("ft", "fs"))
for idx, name, ops in (
        (0x1C, "mulaq", ("acc", "fs", "q")), (0x1D, "abs", ("ft", "fs")),
        (0x1E, "mulai", ("acc", "fs", "i")), (0x1F, "clipw", ("fs", "ft")),
        (0x20, "addaq", ("acc", "fs", "q")), (0x21, "maddaq", ("acc", "fs", "q")),
        (0x22, "addai", ("acc", "fs", "i")), (0x23, "maddai", ("acc", "fs", "i")),
        (0x24, "subaq", ("acc", "fs", "q")), (0x25, "msubaq", ("acc", "fs", "q")),
        (0x26, "subai", ("acc", "fs", "i")), (0x27, "msubai", ("acc", "fs", "i")),
        (0x28, "adda", ("acc", "fs", "ft")), (0x29, "madda", ("acc", "fs", "ft")),
        (0x2A, "mula", ("acc", "fs", "ft")), (0x2C, "suba", ("acc", "fs", "ft")),
        (0x2D, "msuba", ("acc", "fs", "ft")), (0x2E, "opmula", ("acc", "fs", "ft")),
        (0x2F, "nop", ())):
    UPPER_SPECIAL[idx] = (name, ops)

# Lower: bits 25-31 select the operation. 0x40 is the table the VU shares with the EE's COP2
# macro instructions (bits 0-5, and for 0x3C-0x3F a second table by bits 6-10 and 0-1).
LOWER = {
    0x00: ("lq", ("ft", "off(is)")), 0x01: ("sq", ("fs", "off(it)")),
    0x04: ("ilw", ("it", "off(is)")), 0x05: ("isw", ("it", "off(is)")),
    0x08: ("iaddiu", ("it", "is", "imm15")), 0x09: ("isubiu", ("it", "is", "imm15")),
    0x10: ("fceq", ("vi1", "imm24")), 0x11: ("fcset", ("imm24",)),
    0x12: ("fcand", ("vi1", "imm24")), 0x13: ("fcor", ("vi1", "imm24")),
    0x14: ("fseq", ("it", "imm12")), 0x15: ("fsset", ("imm12",)),
    0x16: ("fsand", ("it", "imm12")), 0x17: ("fsor", ("it", "imm12")),
    0x18: ("fmeq", ("it", "is")), 0x1A: ("fmand", ("it", "is")), 0x1B: ("fmor", ("it", "is")),
    0x1C: ("fcget", ("it",)),
    0x20: ("b", ("tgt",)), 0x21: ("bal", ("it", "tgt")),
    0x24: ("jr", ("is",)), 0x25: ("jalr", ("it", "is")),
    0x28: ("ibeq", ("it", "is", "tgt")), 0x29: ("ibne", ("it", "is", "tgt")),
    0x2C: ("ibltz", ("is", "tgt")), 0x2D: ("ibgtz", ("is", "tgt")),
    0x2E: ("iblez", ("is", "tgt")), 0x2F: ("ibgez", ("is", "tgt")),
}
LOWER_ALU = {
    0x30: ("iadd", ("id", "is", "it")), 0x31: ("isub", ("id", "is", "it")),
    0x32: ("iaddi", ("it", "is", "imm5")),
    0x34: ("iand", ("id", "is", "it")), 0x35: ("ior", ("id", "is", "it")),
}
LOWER_SPECIAL = {
    0x30: ("move", ("ft", "fs")), 0x31: ("mr32", ("ft", "fs")),
    0x34: ("lqi", ("ft", "(is++)")), 0x35: ("sqi", ("fs", "(it++)")),
    0x36: ("lqd", ("ft", "(--is)")), 0x37: ("sqd", ("fs", "(--it)")),
    0x38: ("div", ("q", "fs.f", "ft.f")), 0x39: ("sqrt", ("q", "ft.f")),
    0x3A: ("rsqrt", ("q", "fs.f", "ft.f")), 0x3B: ("waitq", ()),
    0x3C: ("mtir", ("it", "fs.f")), 0x3D: ("mfir", ("ft", "is")),
    0x3E: ("ilwr", ("it", "(is)")), 0x3F: ("iswr", ("it", "(is)")),
    0x40: ("rnext", ("ft", "r")), 0x41: ("rget", ("ft", "r")),
    0x42: ("rinit", ("r", "fs.f")), 0x43: ("rxor", ("r", "fs.f")),
    0x64: ("mfp", ("ft", "p")),
    0x68: ("xtop", ("it",)), 0x69: ("xitop", ("it",)), 0x6C: ("xgkick", ("is",)),
    0x70: ("esadd", ("p", "fs")), 0x71: ("ersadd", ("p", "fs")),
    0x72: ("eleng", ("p", "fs")), 0x73: ("erleng", ("p", "fs")),
    0x74: ("eatanxy", ("p", "fs")), 0x75: ("eatanxz", ("p", "fs")),
    0x76: ("esum", ("p", "fs")),
    0x78: ("esqrt", ("p", "fs.f")), 0x79: ("ersqrt", ("p", "fs.f")),
    0x7A: ("ercpr", ("p", "fs.f")), 0x7B: ("waitp", ()),
    0x7C: ("esin", ("p", "fs.f")), 0x7D: ("eatan", ("p", "fs.f")), 0x7E: ("eexp", ("p", "fs.f")),
}
# The instructions written with a .dest suffix. ESADD..ESUM carry their fixed field mask in the
# dest bits (retail's words decide which values occur; the suffix keeps them).
UPPER_DEST = {name for name, ops in list(UPPER.values()) + list(UPPER_SPECIAL.values())
              if name != "nop"}
LOWER_DEST = {"lq", "sq", "ilw", "isw", "move", "mr32", "lqi", "sqi", "lqd", "sqd", "mfir",
              "ilwr", "iswr", "rnext", "rget", "mfp", "esadd", "ersadd", "eleng", "erleng",
              "eatanxy", "eatanxz", "esum"}


class Insn:
    """One decoded instruction: mnemonic, dest mask (or None), flags (upper only) and the
    operand values in the order of its operand list."""

    __slots__ = ("unit", "name", "ops", "dest", "args", "flags")

    def __init__(self, unit, name, ops, dest, args, flags=""):
        self.unit, self.name, self.ops, self.dest, self.args, self.flags = (
            unit, name, ops, dest, args, flags)

    def __repr__(self):
        return "Insn(%r)" % format_insn(self)


def _upper_desc_for(word):
    op = word & 0x3F
    if op >= 0x3C:
        idx = (((word >> 6) & 0x1F) << 2) | (op & 3)
        d = UPPER_SPECIAL.get(idx)
        return d, (0x3F | (0x1F << 6)), op | ((idx >> 2) << 6)
    d = UPPER.get(op)
    return d, 0x3F, op


def _lower_desc_for(word):
    op7 = word >> 25
    if op7 != 0x40:
        return LOWER.get(op7), 0xFE000000, op7 << 25
    op = word & 0x3F
    if op >= 0x3C:
        idx = (((word >> 6) & 0x1F) << 2) | (op & 3)
        return LOWER_SPECIAL.get(idx), 0xFE000000 | 0x3F | (0x1F << 6), (0x40 << 25) | op | (
            (idx >> 2) << 6)
    return LOWER_ALU.get(op), 0xFE000000 | 0x3F, (0x40 << 25) | op


def _decode_fields(word, ops, has_dest, opmask, unit, name, flags=""):
    used = opmask
    args = []
    for kind in ops:
        fields = OPERAND_FIELDS[kind]
        for f in fields:
            used |= _mask(f)
        if kind == "imm15":
            args.append((_get(word, "dest") << 11) | (word & 0x7FF))
        elif kind == "imm12":
            args.append((((word >> 21) & 1) << 11) | (word & 0x7FF))
            used &= ~(_mask("fsf") & ~(1 << 21))
        elif kind in ("fs.f", "ft.f"):
            reg, sel = fields
            args.append((_get(word, reg), _get(word, sel)))
        elif kind == "off(is)" or kind == "off(it)":
            args.append((_get(word, "imm11"), _get(word, fields[1])))
        elif fields:
            args.append(_get(word, fields[0]))
        else:
            args.append(None)
    dest = None
    if has_dest:
        used |= _mask("dest")
        dest = _get(word, "dest")
    if unit == "upper":
        used |= 0xF8000000
    return Insn(unit, name, ops, dest, args, flags), used


def decode_upper(word):
    """Decodes an upper word; None when it is not a valid instruction under these tables."""
    d, _, _ = _upper_desc_for(word)
    if d is None or word & 0x06000000:
        return None
    name, ops = d
    op = word & 0x3F
    opmask = 0x3F | ((0x1F << 6) if op >= 0x3C else 0)
    flags = "".join(c for c in "emdt" if word >> FLAG_BITS[c] & 1)
    insn, used = _decode_fields(word, ops, name in UPPER_DEST, opmask, "upper", name, flags)
    if word & ~used & 0xFFFFFFFF:
        return None
    if encode_upper(insn) != word & ~(1 << 31):
        return None
    return insn


def decode_lower(word):
    d, opmask, _ = _lower_desc_for(word)
    if d is None:
        return None
    name, ops = d
    insn, used = _decode_fields(word, ops, name in LOWER_DEST, opmask, "lower", name)
    if name == "sqrt":
        used |= _mask("fsf")
    if word & ~used & 0xFFFFFFFF:
        return None
    if encode_lower(insn) != word:
        return None
    return insn


_BY_NAME = {}
for _t, _u, _k in ((UPPER, "upper", "n"), (UPPER_SPECIAL, "upper", "s"), (LOWER, "lower", "7"),
                   (LOWER_ALU, "lower", "a"), (LOWER_SPECIAL, "lower", "s")):
    for _c, (_n, _o) in _t.items():
        _BY_NAME.setdefault(_u, {})[_n] = (_k, _c, _o)


def _encode_ops(insn):
    w = 0
    for kind, v in zip(insn.ops, insn.args):
        fields = OPERAND_FIELDS[kind]
        if kind == "imm15":
            if not 0 <= v < 1 << 15:
                raise ValueError("imm15 %d out of range" % v)
            w |= ((v >> 11) << 21) | (v & 0x7FF)
        elif kind == "imm12":
            if not 0 <= v < 1 << 12:
                raise ValueError("imm12 %d out of range" % v)
            w |= ((v >> 11) << 21) | (v & 0x7FF)
        elif kind in ("fs.f", "ft.f"):
            w |= _put(fields[0], v[0]) | _put(fields[1], v[1])
        elif kind in ("off(is)", "off(it)"):
            w |= _put("imm11", v[0]) | _put(fields[1], v[1])
        elif fields:
            w |= _put(fields[0], v)
    if insn.dest is not None:
        w |= _put("dest", insn.dest)
    return w


def _opcode(unit, kind, code):
    if unit == "upper":
        return code if kind == "n" else (0x3C | (code & 3)) | ((code >> 2) << 6)
    if kind == "7":
        return code << 25
    if kind == "a":
        return (0x40 << 25) | code
    return (0x40 << 25) | (0x3C | (code & 3)) | ((code >> 2) << 6)


def encode_upper(insn):
    kind, code, _ = _BY_NAME["upper"][insn.name]
    w = _opcode("upper", kind, code) | _encode_ops(insn)
    for c in insn.flags:
        w |= 1 << FLAG_BITS[c]
    return w


def encode_lower(insn):
    kind, code, _ = _BY_NAME["lower"][insn.name]
    w = _opcode("lower", kind, code) | _encode_ops(insn)
    if insn.name == "sqrt":
        w |= ((w >> 23) & 3) << 21  # GNU as repeats the field in the unused fsf bits
    return w


# --------------------------------------------------------------------------------------------
# Text form
# --------------------------------------------------------------------------------------------

def dest_text(d):
    return "".join(DEST_LETTERS[i] for i in range(4) if d >> (3 - i) & 1) or "none"


def parse_dest(s):
    if s == "none":
        return 0
    d = 0
    last = -1
    for ch in s:
        i = DEST_LETTERS.find(ch)
        if i <= last:
            raise ValueError("bad dest .%s" % s)
        last = i
        d |= 8 >> i
    return d


def f32_bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


def bits_f32(b):
    return struct.unpack("<f", struct.pack("<I", b))[0]


def loi_text(bits):
    e = (bits >> 23) & 0xFF
    if e == 0xFF or (e == 0 and bits & 0x7FFFFF):
        return "0x%08x" % bits
    v = bits_f32(bits)
    t = repr(v)
    if f32_bits(float(t)) != bits:
        return "0x%08x" % bits
    return t


def format_insn(insn, labeler=None, pc=None):
    name = insn.name
    if insn.dest is not None:
        name += "." + dest_text(insn.dest)
    if insn.unit == "upper" and insn.flags:
        name += "[" + insn.flags + "]"
    out = []
    for kind, v in zip(insn.ops, insn.args):
        if kind in ("fd", "fs", "ft"):
            out.append("vf%d" % v)
        elif kind in ("id", "is", "it"):
            out.append("vi%d" % v)
        elif kind in ("fs.f", "ft.f"):
            out.append("vf%d.%s" % (v[0], DEST_LETTERS[v[1]]))
        elif kind in ("off(is)", "off(it)"):
            out.append("%d(vi%d)" % v)
        elif kind == "(is++)" or kind == "(it++)":
            out.append("(vi%d++)" % v)
        elif kind == "(--is)" or kind == "(--it)":
            out.append("(--vi%d)" % v)
        elif kind == "(is)":
            out.append("(vi%d)" % v)
        elif kind == "tgt":
            if pc is None:
                out.append(".%+d" % ((v + 1) * 8))
            else:
                t = pc + 8 + v * 8
                out.append(labeler(t) if labeler else "0x%x" % t)
        elif kind in ("imm24", "imm12"):
            out.append("0x%x" % v)
        elif kind in ("imm5", "imm15"):
            out.append(str(v))
        else:
            out.append(kind)
    return name + (" " + ", ".join(out) if out else "")


def decode_pair(lower, upper):
    """(upper Insn or None, lower Insn, I immediate or None); upper None means undecodable."""
    u = decode_upper(upper)
    if upper >> 31:
        return u, None, lower
    return u, decode_lower(lower), None


def format_pair(lower, upper, pc=None, labeler=None):
    u, l, imm = decode_pair(lower, upper)
    ut = format_insn(u, labeler, pc) if u else ".upper 0x%08x" % upper
    if imm is not None:
        lt = "loi " + loi_text(imm)
    elif l is None:
        lt = ".lower 0x%08x" % lower
    else:
        lt = format_insn(l, labeler, pc)
        if lower == NOP_LOWER:
            lt = "nop"
    return ut, lt


# --------------------------------------------------------------------------------------------
# Expressions
# --------------------------------------------------------------------------------------------

class AsmError(Exception):
    pass


class _LocatedError(AsmError):
    pass


_BINOPS = {
    ast.Add: lambda a, b: a + b, ast.Sub: lambda a, b: a - b, ast.Mult: lambda a, b: a * b,
    ast.FloorDiv: lambda a, b: a // b,
    ast.Div: lambda a, b: a / b if isinstance(a, float) or isinstance(b, float) else a // b,
    ast.Mod: lambda a, b: a % b,
    ast.LShift: lambda a, b: a << b, ast.RShift: lambda a, b: a >> b,
    ast.BitAnd: lambda a, b: a & b, ast.BitOr: lambda a, b: a | b, ast.BitXor: lambda a, b: a ^ b,
}


def evaluate(text, symbols, allow_float=False):
    """An integer expression over numbers and symbols; raises AsmError on an unknown name.
    allow_float: the value may be a float (a float literal, or a symbol holding one), as in
    `NAME = EXPR` and `loi`."""
    try:
        tree = ast.parse(text.strip(), mode="eval")
    except SyntaxError:
        raise AsmError("bad expression %r" % text)

    def ev(n):
        if isinstance(n, ast.Expression):
            return ev(n.body)
        if isinstance(n, ast.Constant) and type(n.value) in (int, float):
            return n.value
        if isinstance(n, ast.Name):
            if n.id not in symbols:
                raise AsmError("undefined symbol %r" % n.id)
            return symbols[n.id]
        if isinstance(n, ast.BinOp) and type(n.op) in _BINOPS:
            try:
                return _BINOPS[type(n.op)](ev(n.left), ev(n.right))
            except (TypeError, ZeroDivisionError):
                raise AsmError("bad expression %r" % text)
        if isinstance(n, ast.UnaryOp) and isinstance(n.op, (ast.USub, ast.UAdd, ast.Invert)):
            v = ev(n.operand)
            if isinstance(n.op, ast.Invert) and isinstance(v, float):
                raise AsmError("bad expression %r" % text)
            return -v if isinstance(n.op, ast.USub) else (~v if isinstance(n.op, ast.Invert) else v)
        raise AsmError("bad expression %r" % text)

    value = ev(tree)
    if isinstance(value, float) and not allow_float:
        raise AsmError("%r is not an integer" % text)
    return value


# --------------------------------------------------------------------------------------------
# Parsing instructions
# --------------------------------------------------------------------------------------------

def _strip_comment(line):
    for mark in (";", "//"):
        i = line.find(mark)
        if i >= 0:
            line = line[:i]
    return line.strip()


def _split_operands(text):
    return [t.strip() for t in text.split(",")] if text.strip() else []


def _reg(tok, prefix, hi=31):
    t = tok.strip().lower()
    if t.startswith("$"):
        t = t[1:]
    if not t.startswith(prefix) or not t[len(prefix):].isdigit():
        raise AsmError("expected a %s register, got %r" % (prefix, tok))
    n = int(t[len(prefix):])
    if n > hi:
        raise AsmError("no register %r" % tok)
    return n


def _field_reg(tok):
    t = tok.strip().lower()
    if "." not in t:
        raise AsmError("expected vfN.f, got %r" % tok)
    r, f = t.rsplit(".", 1)
    if f not in ("x", "y", "z", "w"):
        raise AsmError("bad field in %r" % tok)
    return (_reg(r, "vf"), "xyzw".index(f))


def _split_mnemonic(tok):
    flags = ""
    if tok.endswith("]") and "[" in tok:
        tok, flags = tok[:-1].split("[", 1)
        flags = flags.lower()
        if any(c not in "emdt" for c in flags):
            raise AsmError("bad flags [%s]" % flags)
    dest = None
    if "." in tok:
        tok, d = tok.split(".", 1)
        dest = parse_dest(d.lower())
    return tok.lower(), dest, flags


def unit_of(mnemonic):
    name = _split_mnemonic(mnemonic.split()[0])[0] if mnemonic.split() else ""
    if name == "nop":
        return "both"
    if name == "loi" or name in _BY_NAME["lower"]:
        return "lower"
    if name in _BY_NAME["upper"]:
        return "upper"
    raise AsmError("unknown instruction %r" % mnemonic)


def parse_insn(text, unit, symbols, pc):
    """Parses one instruction of `unit` ("upper"/"lower") into a 32-bit word. A lower `loi`
    returns (bits, True)."""
    text = text.strip()
    parts = text.split(None, 1)
    mnem = parts[0]
    rest = parts[1] if len(parts) > 1 else ""
    name, dest, flags = _split_mnemonic(mnem)
    if unit == "lower":
        if flags:
            raise AsmError("flags belong to the upper instruction: %r" % text)
        if name == "nop" and dest is None and not rest:
            return NOP_LOWER, False
        if name == "loi":
            v = rest.strip()
            if v.lower().startswith("0x") and "." not in v:
                return int(v, 16) & 0xFFFFFFFF, True
            try:
                return f32_bits(float(v)), True
            except (ValueError, OverflowError):
                x = evaluate(v, symbols, allow_float=True)
                return (f32_bits(x) if isinstance(x, float) else x & 0xFFFFFFFF), True
    table = _BY_NAME[unit]
    if name not in table:
        raise AsmError("no %s instruction %r" % (unit, name))
    _, _, ops = table[name]
    wants_dest = name in (UPPER_DEST if unit == "upper" else LOWER_DEST)
    if wants_dest and dest is None:
        raise AsmError("%r needs a .dest suffix" % text)
    if not wants_dest and dest is not None:
        raise AsmError("%r takes no .dest suffix" % text)
    toks = _split_operands(rest)
    if len(toks) != len(ops):
        raise AsmError("%r: %d operands expected" % (text, len(ops)))
    args = []
    for kind, tok in zip(ops, toks):
        low = tok.lower().replace(" ", "")
        if kind in ("fd", "fs", "ft"):
            args.append(_reg(tok, "vf"))
        elif kind in ("id", "is", "it"):
            args.append(_reg(tok, "vi"))
        elif kind in ("fs.f", "ft.f"):
            args.append(_field_reg(tok))
        elif kind in ("off(is)", "off(it)"):
            if not low.endswith(")") or "(" not in low:
                raise AsmError("expected OFFSET(viN), got %r" % tok)
            i = tok.rindex("(")
            off = tok[:i].strip()
            args.append((evaluate(off, symbols) if off else 0, _reg(tok[i + 1:-1], "vi")))
        elif kind in ("(is++)", "(it++)"):
            if not (low.startswith("(") and low.endswith("++)")):
                raise AsmError("expected (viN++), got %r" % tok)
            args.append(_reg(low[1:-3], "vi"))
        elif kind in ("(--is)", "(--it)"):
            if not (low.startswith("(--") and low.endswith(")")):
                raise AsmError("expected (--viN), got %r" % tok)
            args.append(_reg(low[3:-1], "vi"))
        elif kind == "(is)":
            if not (low.startswith("(") and low.endswith(")")):
                raise AsmError("expected (viN), got %r" % tok)
            args.append(_reg(low[1:-1], "vi"))
        elif kind == "tgt":
            if low.startswith(".") and low[1:2] in "+-":
                delta = int(low[1:], 0)
            else:
                delta = evaluate(tok, symbols) - pc
            if delta % 8:
                raise AsmError("branch target not on a pair: %r" % tok)
            args.append(delta // 8 - 1)
        elif kind in ("imm5", "imm12", "imm15", "imm24"):
            args.append(evaluate(tok, symbols))
        else:
            if low != kind and not (kind == "vi1" and low in ("vi1", "vi01")):
                raise AsmError("expected %s, got %r" % (kind, tok))
            args.append(None)
    insn = Insn(unit, name, ops, dest if wants_dest else None, args, flags if unit == "upper" else "")
    try:
        word = encode_upper(insn) if unit == "upper" else encode_lower(insn)
    except ValueError as e:
        raise AsmError("%s: %s" % (text, e))
    return word, False


def assemble_pair(text, symbols, pc):
    """One source pair (`upper | lower`, or one side) into (lower word, upper word)."""
    if "|" in text:
        ut, lt = (t.strip() for t in text.split("|", 1))
        ut = ut or "nop"
        lt = lt or "nop"
    else:
        side = unit_of(text)
        ut, lt = (text, "nop") if side in ("upper", "both") else ("nop", text)
    upper, _ = parse_insn(ut, "upper", symbols, pc)
    lower, is_imm = parse_insn(lt, "lower", symbols, pc)
    if is_imm:
        upper |= 1 << 31
    return lower, upper


# --------------------------------------------------------------------------------------------
# VIF codes and DMA tags
# --------------------------------------------------------------------------------------------

VIF_CODES = {
    "nop": 0x00, "stcycl": 0x01, "offset": 0x02, "base": 0x03, "itop": 0x04, "stmod": 0x05,
    "mskpath3": 0x06, "mark": 0x07, "flushe": 0x10, "flush": 0x11, "flusha": 0x13,
    "mscal": 0x14, "mscalf": 0x15, "mscnt": 0x17, "stmask": 0x20, "strow": 0x30, "stcol": 0x31,
    "mpg": 0x4A, "direct": 0x50, "directhl": 0x51,
}
VIF_NAMES = {v: k for k, v in VIF_CODES.items()}
DMA_IDS = {"refe": 0, "cnt": 1, "next": 2, "ref": 3, "refs": 4, "call": 5, "ret": 6, "end": 7}
DMA_NAMES = {v: k for k, v in DMA_IDS.items()}


def vif_code(cmd, imm=0, num=0, irq=False):
    return (VIF_CODES[cmd] << 24) | ((num & 0xFF) << 16) | (imm & 0xFFFF) | (irq << 31)


def dma_tag(ident, qwc, addr=0):
    return struct.pack("<II", (DMA_IDS[ident] << 28) | qwc, addr)


def mpg_packets(image, vu_addr, offset):
    """VIF MPG codes and payload uploading `image` (bytes, a multiple of 8) to micro memory at
    byte `vu_addr`, written at section offset `offset`: chunks of at most 256 pairs, each code
    placed at 4 mod 8 (VIF nops before it) so that its payload is 8-byte aligned."""
    out = bytearray()
    pos = 0
    while pos < len(image):
        n = min(256, (len(image) - pos) // 8)
        while (offset + len(out)) % 8 != 4:
            out += struct.pack("<I", vif_code("nop"))
        out += struct.pack("<I", vif_code("mpg", (vu_addr + pos) // 8, n))
        out += image[pos:pos + n * 8]
        pos += n * 8
    return bytes(out)


# --------------------------------------------------------------------------------------------
# The assembler
# --------------------------------------------------------------------------------------------

MICRO_SIZE = {"vu0": 0x1000, "vu1": 0x4000}


class Image:
    def __init__(self, name, unit, org):
        self.name, self.unit, self.org = name, unit, org
        self.lines = []  # (lineno, pc, text)
        self.data = bytearray()
        self.end = org

    def __repr__(self):
        return "Image(%s, %s, 0x%x..0x%x)" % (self.name, self.unit, self.org, self.end)


class Assembly:
    """The result: the section's bytes, the images, symbols (name -> value) and which of them
    are section offsets (EE side) and which are exported."""

    def __init__(self):
        self.section = bytearray()
        self.images = {}
        self.symbols = {}
        self.section_labels = set()
        self.exports = []

    def gas(self, section=".vutext", names=None):
        """A GNU as source defining the section's bytes, its exported labels, and each exported
        image symbol as an absolute value (the VU byte address the EE passes to MSCAL). names:
        {exported name: the name to give it instead} (the EE's address names)."""
        names = names or {}
        out = ["# Generated by tools/vu.py from the VU microprogram sources.",
               "\t.section %s, \"ax\"" % section, "\t.balign 16"]
        labels = {}
        for name in self.exports:
            if name in self.section_labels:
                labels.setdefault(self.symbols[name], []).append(names.get(name, name))
        for off in range(0, len(self.section), 4):
            for name in labels.get(off, ()):
                out += ["\t.globl %s" % name, "%s:" % name]
            out.append("\t.word 0x%08x" % struct.unpack_from("<I", self.section, off)[0])
        for name in labels.get(len(self.section), ()):
            out += ["\t.globl %s" % name, "%s:" % name]
        for name in self.exports:
            if name not in self.section_labels:
                out += ["\t.globl %s" % names.get(name, name),
                        "\t.set %s, 0x%x" % (names.get(name, name), self.symbols[name])]
        return "\n".join(out) + "\n"


def _directive(text):
    parts = text.split(None, 1)
    return parts[0].lower(), (parts[1] if len(parts) > 1 else "")


def _label_split(text):
    """('label', rest) when the line starts with `name:`."""
    i = text.find(":")
    if i > 0:
        head = text[:i].strip()
        if head.replace("_", "a").replace(".", "a").isalnum() and not head[0].isdigit() and " " not in head:
            return head, text[i + 1:].strip()
    return None, text


def _source_lines(text, filename):
    for n, line in enumerate(text.splitlines(), 1):
        yield (filename, n), _strip_comment(line)


def assemble(source, filename="<source>", defines=None):
    """Assembles a whole source (see the module's docstring) into an Assembly. defines: symbols
    set before the first line (the build's VERSION_<KEY>)."""
    asm = Assembly()
    asm.symbols.update(defines or {})

    def fail(loc, msg):
        if msg.startswith("%s:%d:" % loc):
            raise _LocatedError(msg)
        raise _LocatedError("%s:%d: %s" % (loc[0], loc[1], msg))

    # Pass 1: the images (their labels and sizes), the constants, the section's items. Included
    # files are read in place; lines in a false .if branch are skipped.
    unit = "vu1"
    image = None
    section_items = []  # (location, kind, text)
    readers = [_source_lines(source, filename)]
    conds = []  # [enclosing branch taken, this branch's value, .else seen, location]
    n = (filename, 0)
    while readers:
        try:
            n, text = next(readers[-1])
        except StopIteration:
            readers.pop()
            continue
        if not text:
            continue
        d, arg = _directive(text) if text.startswith(".") else ("", "")
        live = not conds or (conds[-1][0] and conds[-1][1])
        try:
            if d == ".if":
                conds.append([live, bool(evaluate(arg, asm.symbols, allow_float=True)) if live else False,
                              False, n])
                continue
            if d == ".else":
                if not conds or conds[-1][2]:
                    fail(n, ".else without .if")
                conds[-1][1:3] = [not conds[-1][1], True]
                continue
            if d == ".endif":
                if not conds:
                    fail(n, ".endif without .if")
                conds.pop()
                continue
        except AsmError as e:
            fail(n, str(e))
        if not live:
            continue
        if d == ".include":
            name = arg.strip().strip('"')
            path = Path(n[0]).parent / name if not Path(name).is_absolute() else Path(name)
            if len(readers) > 16:
                fail(n, "includes nested too deeply")
            try:
                readers.append(_source_lines(path.read_text(encoding="utf-8"), str(path)))
            except OSError as e:
                fail(n, "cannot include %s: %s" % (path, e.strerror))
            continue
        label, text = _label_split(text)
        if label:
            if label in asm.symbols:
                fail(n, "symbol %r defined twice" % label)
            if image is not None:
                asm.symbols[label] = image.end
            else:
                section_items.append((n, "label", label))
        if not text:
            continue
        if "=" in text and not text.startswith(".") and "|" not in text:
            name, expr = (t.strip() for t in text.split("=", 1))
            try:
                asm.symbols[name] = evaluate(expr, asm.symbols, allow_float=True)
            except AsmError as e:
                fail(n, str(e))
            continue
        if text.startswith("."):
            d, arg = _directive(text)
            try:
                if d in (".vu0", ".vu1"):
                    unit = d[1:]
                elif d == ".equ":
                    name, expr = (t.strip() for t in arg.split(",", 1))
                    asm.symbols[name] = evaluate(expr, asm.symbols, allow_float=True)
                elif d == ".global":
                    asm.exports += [t.strip() for t in arg.split(",")]
                elif d == ".micro":
                    if image is not None:
                        fail(n, ".micro inside .micro")
                    args = _split_operands(arg)
                    org = evaluate(args[1], asm.symbols) if len(args) > 1 else 0
                    image = Image(args[0], unit, org)
                    if image.name in asm.images:
                        fail(n, "image %r defined twice" % image.name)
                    asm.images[image.name] = image
                elif d == ".endmicro":
                    if image is None:
                        fail(n, ".endmicro without .micro")
                    image = None
                elif image is not None and d == ".org":
                    to = evaluate(arg, asm.symbols)
                    if to < image.end or to % 8:
                        fail(n, ".org 0x%x goes back or is not on a pair" % to)
                    image.lines.append((n, image.end, ".fill %d" % ((to - image.end) // 8)))
                    image.end = to
                elif image is not None and d == ".align":
                    a = evaluate(arg, asm.symbols)
                    to = -(-image.end // a) * a
                    image.lines.append((n, image.end, ".fill %d" % ((to - image.end) // 8)))
                    image.end = to
                elif image is not None:
                    fail(n, "directive %s not allowed in a .micro block" % d)
                else:
                    section_items.append((n, d, arg))
            except AsmError as e:
                fail(n, str(e))
            continue
        if image is None:
            fail(n, "instruction outside a .micro block")
        image.lines.append((n, image.end, text))
        image.end += 8
        if image.end > MICRO_SIZE[image.unit]:
            fail(n, "image %s overflows %s micro memory" % (image.name, image.unit))
    if conds:
        fail(conds[-1][3], ".if without .endif")
    if image is not None:
        fail(n, "missing .endmicro")

    # Pass 1 of the section: offsets of labels (needs only the images' sizes).
    def mpg_range(n, arg):
        args = _split_operands(arg)
        if args[0] not in asm.images:
            fail(n, "no image %r" % args[0])
        img = asm.images[args[0]]
        if len(args) == 3:
            start, end = evaluate(args[1], asm.symbols), evaluate(args[2], asm.symbols)
        else:
            start, end = img.org, img.end
        if start % 8 or end % 8 or not img.org <= start <= end <= img.end:
            fail(n, "bad range of image %s" % img.name)
        return img, start, end

    offset = 0
    for n, kind, arg in section_items:
        if kind == "label":
            asm.symbols[arg] = offset
            asm.section_labels.add(arg)
        elif kind == ".dma":
            offset += 8
        elif kind == ".enddma":
            pass
        elif kind == ".vif":
            offset += 4
        elif kind == ".word":
            offset += 4 * len(_split_operands(arg))
        elif kind == ".align":
            a = evaluate(arg, asm.symbols)
            offset = -(-offset // a) * a
        elif kind == ".mpg":
            img, start, end = mpg_range(n, arg)
            offset += len(mpg_packets(bytes(end - start), start, offset))
        else:
            fail(n, "unknown directive %s" % kind)

    # Pass 2: the images' words.
    for img in asm.images.values():
        for n, pc, text in img.lines:
            if text.startswith(".fill"):
                img.data += struct.pack("<II", NOP_LOWER, NOP_UPPER) * int(text.split()[1])
                continue
            try:
                lower, upper = assemble_pair(text, asm.symbols, pc)
            except (AsmError, ValueError) as e:
                fail(n, str(e))
            img.data += struct.pack("<II", lower, upper)

    # Pass 2 of the section.
    out = asm.section
    open_tag = None  # (offset of the tag, lineno, ident, addr)

    def close(n):
        nonlocal open_tag
        if open_tag is None:
            return
        at, tn, ident, addr = open_tag
        size = len(out) - (at + 16)
        if size < 0 or size % 16:
            fail(tn, "the data of this DMA tag is not a whole number of quadwords")
        out[at:at + 8] = dma_tag(ident, size // 16, addr)
        open_tag = None

    for n, kind, arg in section_items:
        try:
            if kind == "label":
                continue
            if kind == ".dma":
                close(n)
                head = arg.split(None, 1)
                args = [head[0]] + (_split_operands(head[1]) if len(head) > 1 else [])
                ident = args[0].lower()
                if ident not in DMA_IDS:
                    fail(n, "unknown DMA tag id %r" % ident)
                addr = evaluate(args[1], asm.symbols) if len(args) > 1 else 0
                if len(out) % 16:
                    fail(n, "a DMA tag must be on a quadword")
                open_tag = (len(out), n, ident, addr)
                out += bytes(8)
            elif kind == ".enddma":
                close(n)
            elif kind == ".vif":
                head = arg.split(None, 1)
                args = [head[0]] + (_split_operands(head[1]) if len(head) > 1 else [])
                cmd = args[0].lower()
                if cmd not in VIF_CODES:
                    fail(n, "unknown VIF code %r" % cmd)
                imm = evaluate(args[1], asm.symbols) if len(args) > 1 else 0
                num = evaluate(args[2], asm.symbols) if len(args) > 2 else 0
                if cmd in ("mscal", "mscalf", "mscnt") and len(args) > 1:
                    if imm % 8:
                        fail(n, "a microprogram address is a multiple of 8")
                    imm //= 8
                out += struct.pack("<I", vif_code(cmd, imm, num))
            elif kind == ".word":
                for t in _split_operands(arg):
                    out += struct.pack("<I", evaluate(t, asm.symbols) & 0xFFFFFFFF)
            elif kind == ".align":
                a = evaluate(arg, asm.symbols)
                out += bytes(-len(out) % a)
            elif kind == ".mpg":
                img, start, end = mpg_range(n, arg)
                out += mpg_packets(bytes(img.data[start - img.org:end - img.org]), start, len(out))
        except AsmError as e:
            fail(n, str(e))
    close(0)
    for name in asm.exports:
        if name not in asm.symbols:
            raise AsmError("%s: exported symbol %r is not defined" % (filename, name))
    return asm


# --------------------------------------------------------------------------------------------
# Retail's section and the disassembler (its output goes under build/ only)
# --------------------------------------------------------------------------------------------

# How the EE reads the section (docs/VU_MICROCODE.md): two DMA chains it sends at startup, and
# two blocks of VIF codes it sends with a DMA ref tag. Offsets from the section's start; the
# same in both versions.
SECTION_REGIONS = (
    (0x0000, "chain", "g_vu0ProgramChain", None, "vu0"),
    (0x0300, "chain", "g_vu1ProgramChain", None, "vu1"),
    (0x0350, "vif", "g_groupMicroprogram", 0x3E40, "vu1"),
    (0x3E50, "vif", "g_alternateMicroprogram", 0x5538, "vu1"),
)
IMAGE_NAMES = {"g_vu0ProgramChain": "vu0_main", "g_vu1ProgramChain": "vu1_init",
               "g_groupMicroprogram": "vu1_group", "g_alternateMicroprogram": "vu1_alternate"}


def read_section(version="us"):
    import versions
    from elf import Elf
    v = versions.get(version)
    elf = Elf((versions.BASEROM / version / v["boot"]["name"]).read_bytes())
    s = elf.section(".vutext")
    return s["addr"], elf.contents(s)


def parse_vif(data, pos, end, stop_at_mscal=False):
    """Walks VIF codes from pos to end: [(offset, code word, payload bytes)]."""
    out = []
    while pos < end:
        code, = struct.unpack_from("<I", data, pos)
        cmd = (code >> 24) & 0x7F
        size = 4
        if cmd == 0x4A:
            n = ((code >> 16) & 0xFF) or 256
            size += n * 8
        elif cmd in (0x20,):
            size += 4
        elif cmd in (0x30, 0x31):
            size += 16
        elif cmd in (0x50, 0x51):
            size += ((code & 0xFFFF) or 0x10000) * 16
        elif cmd >= 0x60:
            raise ValueError("UNPACK at 0x%x: not expected in .vutext" % pos)
        elif cmd not in VIF_NAMES:
            raise ValueError("unknown VIF code 0x%08x at 0x%x" % (code, pos))
        out.append((pos, code, data[pos + 4:pos + size]))
        pos += size
    return out


def split_section(data):
    """The section as items: ('dma', off, id, qwc, addr) / ('vif', off, code, payload) /
    ('zero', off, size) / ('label', off, name), and the micro images found in it:
    {image name: (unit, org, bytearray)}."""
    items = []
    images = {}

    def add_vif(region, start, end):
        name = IMAGE_NAMES[region[2]]
        for off, code, payload in parse_vif(data, start, end):
            items.append(("vif", off, code, payload))
            if (code >> 24) & 0x7F == 0x4A:
                addr = (code & 0xFFFF) * 8
                unit, org, img = images.setdefault(name, (region[4], addr, bytearray()))
                if org + len(img) != addr:
                    raise ValueError("MPG chunks of %s are not consecutive" % name)
                img += payload

    for k, region in enumerate(SECTION_REGIONS):
        start, kind, label, end = region[:4]
        nxt = SECTION_REGIONS[k + 1][0] if k + 1 < len(SECTION_REGIONS) else len(data)
        items.append(("label", start, label))
        pos = start
        if kind == "chain":
            while True:
                lo, addr = struct.unpack_from("<II", data, pos)
                ident, qwc = (lo >> 28) & 7, lo & 0xFFFF
                items.append(("dma", pos, ident, qwc, addr))
                add_vif(region, pos + 8, pos + 16 + qwc * 16)
                pos += 16 + qwc * 16
                if ident == 7:
                    break
        else:
            add_vif(region, start, end)
            items.append(("label", end, label + "End"))
            pos = end
        if any(data[pos:nxt]):
            raise ValueError("unexpected bytes at 0x%x..0x%x" % (pos, nxt))
        if nxt > pos:
            items.append(("zero", pos, nxt - pos))
    return items, images


def branch_targets(image_bytes, org):
    targets = set()
    for o in range(0, len(image_bytes), 8):
        lo, up = struct.unpack_from("<II", image_bytes, o)
        if up >> 31:
            continue
        l = decode_lower(lo)
        if l and "tgt" in l.ops:
            targets.add(org + o + 8 + l.args[l.ops.index("tgt")] * 8)
    return targets


def disassemble_section(data, entries=()):
    """A source that assembles back to `data` (retail's section): for build/ only. `entries`
    are VU byte addresses to label besides the branch targets."""
    items, images = split_section(data)
    entries = set(entries)
    out = ["; Disassembly of retail's .vutext, written by tools/vu.py disasm.",
           "; Retail's microcode: build/ only, never commit it.", ""]
    for name, (unit, org, img) in images.items():
        targets = branch_targets(img, org) | {a for a in entries if org <= a < org + len(img)}

        def labeler(a, name=name):
            return "%s_%04x" % (name, a)

        out += [".%s" % unit, ".micro %s, 0x%x" % (name, org)]
        for o in range(0, len(img), 8):
            pc = org + o
            lo, up = struct.unpack_from("<II", img, o)
            ut, lt = format_pair(lo, up, pc, labeler)
            lab = labeler(pc) + ":" if pc in targets else ""
            out.append("%-20s %-34s | %s" % (lab, ut, lt))
        out += [".endmicro", ""]
    image = None
    in_mpg = False
    for k, item in enumerate(items):
        kind = item[0]
        if kind != "vif":
            in_mpg = False
        if kind == "label":
            for r in SECTION_REGIONS:
                if r[2] == item[2]:
                    image = IMAGE_NAMES[r[2]]
            out += [".global %s" % item[2], "%s:" % item[2]]
        elif kind == "dma":
            _, off, ident, qwc, addr = item
            out.append(".dma %s%s" % (DMA_NAMES[ident], " 0x%x" % addr if addr else ""))
        elif kind == "vif":
            _, off, code, payload = item
            cmd = (code >> 24) & 0x7F
            nxt = items[k + 1] if k + 1 < len(items) else None
            if cmd == 0x4A:
                if not in_mpg:
                    out.append(".mpg %s" % image)
                in_mpg = True
                continue
            if (code == 0 and off % 8 == 0 and nxt and nxt[0] == "vif"
                    and (nxt[2] >> 24) & 0x7F == 0x4A):
                continue  # the nop the writer puts before an MPG code
            in_mpg = False
            if code >> 31 or (cmd == 0 and code & 0xFFFFFF):
                out.append(".word 0x%08x" % code)
            elif cmd in (0x14, 0x15, 0x17):
                out.append(".vif %s 0x%x" % (VIF_NAMES[cmd], (code & 0xFFFF) * 8))
            elif cmd == 0:
                out.append(".vif nop")
            else:
                out.append(".vif %s 0x%x, 0x%x" % (VIF_NAMES[cmd], code & 0xFFFF, (code >> 16) & 0xFF))
            if nxt is None or nxt[0] != "vif":
                prev_tag = [i for i in items[:k] if i[0] == "dma"]
                if prev_tag and prev_tag[-1][2] == 7 and nxt is not None and nxt[0] != "dma":
                    out.append(".enddma")
        elif kind == "zero":
            _, off, size = item
            if (off + size) % 16 == 0 and size < 16:
                out.append(".align 16")
            else:
                out.append(".word " + ", ".join(["0"] * (size // 4)))
    return "\n".join(out) + "\n"


# --------------------------------------------------------------------------------------------
# The VU's floats
# --------------------------------------------------------------------------------------------
# Assumptions (docs/VU_MICROCODE.md, "The simulator"): the VU has no infinities or NaNs; an
# exponent of 255 is an ordinary exponent (so 0x7F800000 is 2^128), a result too large for it
# becomes the largest value of its sign (0x7FFFFFFF / 0xFFFFFFFF, MAC overflow), a denormal
# operand reads as a zero of its sign and a result below the smallest normal becomes a zero of
# its sign (MAC underflow). Results are rounded to nearest (ROUNDING; "zero" truncates instead);
# the hardware's rounding is not established from the allowed sources, so retail and a rewrite
# are compared under the same model, and `scenarios --variants` compares them again under each
# of MODEL_VARIANTS.

VU_MAX = 0x7FFFFFFF
ROUNDING = "nearest"


def vu_float(bits):
    e = (bits >> 23) & 0xFF
    if e == 0:
        return -0.0 if bits >> 31 else 0.0
    v = math.ldexp(1.0 + (bits & 0x7FFFFF) / 8388608.0, e - 127)
    return -v if bits >> 31 else v


def vu_bits(x, flags=None):
    """The VU float nearest x, clamped and flushed; `flags` (a list) gets 'o' or 'u'."""
    sign = 0x80000000 if (x < 0 or (x == 0 and math.copysign(1.0, x) < 0)) else 0
    a = abs(x)
    if a == 0:
        return sign
    if a != a:
        raise ValueError("NaN in the VU model")
    m, e = math.frexp(a)  # a = m * 2^e, 0.5 <= m < 1
    # 24 significant bits: round half even, or toward zero
    mant = round(m * (1 << 24)) if ROUNDING == "nearest" else math.floor(m * (1 << 24))
    if mant == 1 << 24:
        mant >>= 1
        e += 1
    be = e - 1 + 127
    if be > 255:
        if flags is not None:
            flags.append("o")
        return sign | VU_MAX
    if be < 1:
        if flags is not None:
            flags.append("u")
        return sign
    return sign | (be << 23) | (mant & 0x7FFFFF)


def _s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def _s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


# Latencies (ps2tek, "VU Pipelining"): FMAC and the FMAC-pipeline lower instructions 4 cycles
# (a reader stalls until then), DIV and SQRT 7, RSQRT 13, the EFU instructions their table.
FMAC_LATENCY = 4
FLAG_LATENCY = 4
Q_LATENCY = {"div": 7, "sqrt": 7, "rsqrt": 13}
P_LATENCY = {"eatan": 54, "eatanxy": 54, "eatanxz": 54, "eexp": 44, "eleng": 18, "ercpr": 12,
             "erleng": 24, "ersadd": 18, "ersqrt": 18, "esadd": 11, "esin": 29, "esqrt": 12,
             "esum": 12}

# The parts of the model the allowed sources do not establish, each as another value it might
# have: a rewrite that equals retail under the model but not under one of these depends on a
# detail of the hardware that retail's programs do not (docs/VU_MICROCODE.md, "The simulator").
MODEL_VARIANTS = {
    "flags visible after 3 cycles": {"FLAG_LATENCY": 3},
    "flags visible after 5 cycles": {"FLAG_LATENCY": 5},
    "Q one cycle earlier": {"Q_LATENCY": {k: v - 1 for k, v in Q_LATENCY.items()}},
    "Q one cycle later": {"Q_LATENCY": {k: v + 1 for k, v in Q_LATENCY.items()}},
    "P one cycle earlier": {"P_LATENCY": {k: v - 1 for k, v in P_LATENCY.items()}},
    "P one cycle later": {"P_LATENCY": {k: v + 1 for k, v in P_LATENCY.items()}},
    "results truncated toward zero": {"ROUNDING": "zero"},
}


class model_variant:
    """`with model_variant(name):` runs the simulator under one of MODEL_VARIANTS."""

    def __init__(self, name):
        self.values = MODEL_VARIANTS[name]

    def __enter__(self):
        module = sys.modules[__name__]
        self.saved = {k: getattr(module, k) for k in self.values}
        for k, v in self.values.items():
            setattr(module, k, v)

    def __exit__(self, *exc):
        module = sys.modules[__name__]
        for k, v in self.saved.items():
            setattr(module, k, v)


class VuError(Exception):
    pass


HAZARDS_PER_RUN = 10000


class GifPacket:
    """A packet sent with XGKICK: its address, the bytes the GIF reads and the tags."""

    def __init__(self, cycle, address, data, tags):
        self.cycle, self.address, self.data, self.tags = cycle, address, data, tags

    def __repr__(self):
        return "GifPacket(qw 0x%x, %d bytes, %d tags)" % (self.address, len(self.data), len(self.tags))


def gif_tag_fields(lo, hi):
    return {"nloop": lo & 0x7FFF, "eop": (lo >> 15) & 1, "pre": (lo >> 46) & 1,
            "prim": (lo >> 47) & 0x7FF, "flg": (lo >> 58) & 3, "nreg": ((lo >> 60) & 0xF) or 16,
            "regs": hi}


class VU:
    """One vector unit: VU0 (unit 0, 4 KiB of micro and data memory) or VU1 (16 KiB each)."""

    BRANCH_OLD_VI = ("conditional branch on a VI register the previous pair's lower instruction "
                     "wrote (the old value is used; the hardware's behavior is inferred)")
    # Kinds found by trying rewrites on the hardware (an emulator's VU), each never done by retail.
    SAME_REGISTER = "the upper and lower instructions of one pair write the same register (one write is lost)"
    WORK_IN_E = "the E-bit pair does work (retail's is always empty)"
    WORK_AFTER_E = "the pair after the E bit does work (retail's is always empty)"
    KICK_SOON = "XGKICK less than 4 cycles after a store into the packet (retail waits at least 4)"
    POISON_CONTROL = ("branches, jumps or addresses memory by a VI register computed from a register "
                      "field nothing set since power-on")
    POISON_KICK = "kicks a packet holding a value computed from a register field nothing set since power-on"
    KICK_STORE_GAP = 4

    def __init__(self, unit=1):
        self.unit = unit
        size = 0x4000 if unit == 1 else 0x1000
        self.micro = bytearray(size)
        self.mem = bytearray(size)
        self.vf = [[0, 0, 0, 0] for _ in range(32)]
        self.vf[0] = [0, 0, 0, 0x3F800000]
        self.vi = [0] * 16
        self.acc = [0, 0, 0, 0]
        self.i = 0
        self.q = 0
        self.p = 0
        self.r = 0x3F800000
        self.mac = 0
        self.status = 0
        self.clip = 0
        self.top = 0
        self.itop = 0
        self.tpc = 0
        self.cycle = 0
        self.kicks = []
        # What the hardware does at the same time as a program, which the simulator orders one
        # after the other (see hazard()): the packet the GIF may still be reading ({quadword:
        # its index in the packet} and the kick), who is writing data memory, the pair running.
        self.hazards = []  # dicts, of the current run (run_tracked gives each run its own list)
        self.inflight = None
        self.inflight_kick = None
        self.writer = "program"
        self.pc_now = None
        self.entry_now = None
        self.run_serial = 0
        self.prev_lower_vi = {}  # {VI register: its value before} written by the last pair's lower
        self.branch_old = {}
        self.concurrent = None  # what the program the VIF may run beside reads and writes
        self.mem_loads = None  # every quadword the run loads or kicks, when set (see track())
        self.trace = None  # a list to append (pc, upper text, lower text) to, when set
        self.covered = None  # a set to add the address of each pair executed to, when set
        self.mem_reads = None  # sets of quadword addresses, when set (see track())
        self.mem_writes = None
        self.regs_in = None  # registers read before this run wrote them, when set (see track())
        self.regs_written = None
        # Register fields some program, the startup chain or the EE has set since power-on (the
        # keys of track()); reading any other is reading the power-on value, which is unknown.
        self.defined = {(0, f) for f in range(4)} | {("vi", 0)}
        self.write_ready = {}  # register key -> the cycle its last write can be read
        self.store_cycle = {}  # quadword -> (cycle, pc) of the run's last store into it
        self.poison = set()  # register keys holding a value computed from a power-on value
        self.mem_poison = set()  # (quadword, field) of data memory likewise
        self.image = None  # the micro-memory image running (Programs.vu, replay_frame)
        self._reset_pipeline()

    def _reset_pipeline(self):
        self.ready = {}  # (vf, field) -> cycle the value can be read; ("vi", n) likewise
        self.q_pending = None  # (ready cycle, value, status bits)
        self.p_pending = None
        self.flag_pending = []  # (ready cycle, kind, value, the setter's pc)
        self.flag_last = {}  # kind -> (ready cycle, the flags before, the setter's pc) of the last arrival
        self.fdiv_busy = 0
        self.efu_busy = 0

    # ---- set-up ----------------------------------------------------------------------------
    def load_micro(self, data, org=0):
        self.micro[org:org + len(data)] = data

    def write_mem(self, qw, data):
        o = (qw * 16) % len(self.mem)
        self.mem[o:o + len(data)] = data
        for k in range(0, len(data), 4):
            self.mem_poison.discard((((o + k) // 16) % (len(self.mem) // 16), (o + k) // 4 % 4))

    def read_mem(self, qw, size=16):
        o = (qw * 16) % len(self.mem)
        return bytes(self.mem[o:o + size])

    def set_vf(self, n, values):
        """Sets $vfN from four floats (as the EE does with QMTC2)."""
        self.set_vf_bits(n, [vu_bits(float(v)) for v in values])

    def set_vf_bits(self, n, words):
        self.vf[n] = [w & 0xFFFFFFFF for w in words]
        for f in range(4):
            self.defined.add((n, f))
            self._set_poison((n, f), False)

    def set_vi(self, n, value):
        """Sets $viN (as the EE does with CTC2)."""
        self.vi[n] = value & 0xFFFF
        self.defined.add(("vi", n))
        self._set_poison(("vi", n), False)

    def get_vf(self, n):
        return [vu_float(b) for b in self.vf[n]]

    def track(self):
        """Record what the next runs read before writing it (the inputs: data-memory quadwords
        in mem_reads, registers in regs_in as (vf, field), ("vi", n), ("acc", field), ("q",),
        ("i",), ("p",)) and what they write (mem_writes, regs_written)."""
        self.mem_reads, self.mem_writes = set(), set()
        self.regs_in, self.regs_written = set(), set()
        self.mem_loads = set()

    def hazard(self, kind, addr, **info):
        """Records a hazard of the current run: `kind`, the quadword, the pair and TOP (at most
        HAZARDS_PER_RUN a run: a run gone wrong would repeat them)."""
        if len(self.hazards) >= HAZARDS_PER_RUN:
            return
        self.hazards.append(dict(kind=kind, addr=addr, pc=self.pc_now if self.writer == "program" else None,
                                 entry=self.entry_now, top=self.top, image=self.image, **info))

    def _check_address(self, qw):
        raw = qw & 0xFFFF
        if raw >= len(self.mem) // 16:
            self.hazard("address outside data memory (wraps)", self._qaddr(qw), raw=raw)

    def _note_reads(self, keys):
        if self.regs_in is not None:
            for k in keys:
                if k not in self.regs_written:
                    self.regs_in.add(k)

    # ---- memory ----------------------------------------------------------------------------
    def _qaddr(self, qw):
        return (qw & 0xFFFF) % (len(self.mem) // 16)

    def _load(self, qw):
        a = self._qaddr(qw)
        if self.mem_reads is not None:
            if a not in self.mem_writes:
                self.mem_reads.add(a)
            self.mem_loads.add(a)
        self._check_address(qw)
        return list(struct.unpack_from("<4I", self.mem, a * 16))

    def _store(self, qw, dest, values):
        a = self._qaddr(qw)
        if self.mem_writes is not None:
            self.mem_writes.add(a)
        if self.writer == "program":
            self._check_address(qw)
            self.store_cycle[a] = (self.cycle, self.pc_now)
        else:
            self.mem_poison.difference_update((a, f) for f in range(4) if dest >> (3 - f) & 1)
            if self.concurrent and a in self.concurrent:
                self.hazard("VIF write, while the program may still run, to a quadword it reads or writes", a)
        if self.inflight and a in self.inflight:
            kick = self.inflight_kick
            self.hazard("write to a kicked packet the GIF may still read" if self.writer == "program"
                        else "VIF write to a kicked packet the GIF may still read", a,
                        kick_entry=kick["entry"], kick_pc=kick["pc"], index=self.inflight[a],
                        cycles=self.cycle - kick["cycle"] if kick["serial"] == self.run_serial else None)
        for f in range(4):
            if dest >> (3 - f) & 1:
                struct.pack_into("<I", self.mem, a * 16 + f * 4, values[f] & 0xFFFFFFFF)

    # ---- pipeline --------------------------------------------------------------------------
    def _settle(self, t):
        """Applies the results that are visible at cycle t."""
        if self.q_pending and self.q_pending[0] <= t:
            _, self.q, st = self.q_pending
            self.status = (self.status & ~0x30) | st | (st << 6)
            self.q_pending = None
            self.defined.add(("q",))
        if self.p_pending and self.p_pending[0] <= t:
            self.p = self.p_pending[1]
            self.p_pending = None
            self.defined.add(("p",))
        keep = []
        for item in self.flag_pending:
            if item[0] <= t:
                if item[1] == "mac":
                    self.flag_last["mac"] = (item[0], (self.mac, self.status), item[3])
                    self.mac, self.status = self._mac_state(item[2], self.status)
                elif item[1] == "clip":
                    self.flag_last["clip"] = (item[0], self.clip, item[3])
                    self.clip = ((self.clip << 6) | item[2]) & 0xFFFFFF
            else:
                keep.append(item)
        self.flag_pending = keep

    @staticmethod
    def _mac_state(mac, status):
        """The MAC flags and the status flags after an FMAC result's MAC flags arrive."""
        st = 0
        if mac & 0x000F:
            st |= 1
        if mac & 0x00F0:
            st |= 2
        if mac & 0x0F00:
            st |= 4
        if mac & 0xF000:
            st |= 8
        return mac, (status & ~0xF) | st | (st << 6)

    def _flag_edge(self, t, kind, test):
        """A flag test (`test`: the result from the MAC and status flags, or the clip flags)
        whose result would change if the flags became visible one cycle earlier or later than
        FLAG_LATENCY: a hazard, as that latency is not established (ps2tek gives the FMAC's)."""
        now = (self.mac, self.status) if kind == "mac" else self.clip
        last = self.flag_last.get(kind)
        alternatives = []
        if last and last[0] == t:
            alternatives.append((last[1], last[2], "one cycle later"))
        for item in self.flag_pending:
            if item[1] == kind and item[0] == t + 1:
                later = (self._mac_state(item[2], self.status) if kind == "mac"
                         else ((self.clip << 6) | item[2]) & 0xFFFFFF)
                alternatives.append((later, item[3], "one cycle earlier"))
                break
        for state, setter, when in alternatives:
            if test(state) != test(now):
                self.hazard("flag test whose result changes if the flags arrive %s" % when, None,
                            note="flags set at 0x%04x" % setter if setter is not None else None)

    def _stall_for(self, t, reads):
        for key in reads:
            r = self.ready.get(key)
            if r is not None and r > t:
                t = r
        return t

    # ---- execution -------------------------------------------------------------------------
    def run(self, pc, max_pairs=2000000):
        """Runs from byte address pc until the pair after the one with the E bit. Returns the
        number of pairs executed."""
        self.kicks_this_run = []
        self.entry_now = pc & (len(self.micro) - 1)
        self.run_serial += 1
        self.prev_lower_vi = {}
        self.store_cycle = {}
        self.writer = "program"
        pc &= len(self.micro) - 1
        branch_to = None
        end_after = False
        n = 0
        while True:
            if n >= max_pairs:
                raise VuError("no E bit after %d pairs (entry 0x%x, pc 0x%x; hazards: %s)" % (
                    n, self.entry_now, pc, "; ".join(sorted({"%s at 0x%04x" % (h["kind"], h["pc"] or 0)
                                                             for h in self.hazards})[:4]) or "none"))
            lo, up = struct.unpack_from("<II", self.micro, pc)
            u = decode_upper(up)
            if u is None:
                raise VuError("undecodable upper 0x%08x at 0x%x" % (up, pc))
            l = None
            if not up >> 31:
                l = decode_lower(lo)
                if l is None:
                    raise VuError("undecodable lower 0x%08x at 0x%x" % (lo, pc))
            self.pc_now = pc
            if self.covered is not None:
                self.covered.add(pc)
            if self.trace is not None:
                ut, lt = format_pair(lo, up, pc)
                self.trace.append((pc, self.cycle, ut, lt))
            if end_after and not self._empty_pair(lo, up):
                self.hazard(self.WORK_AFTER_E, None)
            if "e" in u.flags and not self._empty_pair(lo, up):
                self.hazard(self.WORK_IN_E, None)
            new_branch = self._step(pc, u, l, lo if up >> 31 else None)
            if "t" in u.flags or "d" in u.flags:
                raise VuError("debug break/halt bit at 0x%x" % pc)
            n += 1
            nxt = (pc + 8) & (len(self.micro) - 1)
            if branch_to is not None:
                nxt = branch_to
                branch_to = None
            if end_after:
                self.tpc = nxt
                self._drain()
                return n
            if new_branch is not None:
                if branch_to is not None:
                    raise VuError("branch in a delay slot at 0x%x" % pc)
                branch_to = new_branch & (len(self.micro) - 1)
            if "e" in u.flags:
                end_after = True
            pc = nxt

    def _drain(self):
        t = max([self.cycle] + [r for r in self.ready.values()] +
                [p[0] for p in self.flag_pending] +
                [self.q_pending[0] if self.q_pending else 0, self.p_pending[0] if self.p_pending else 0])
        self._settle(t)
        self.cycle = t
        self.ready = {}

    def _step(self, pc, u, l, imm):
        t = self.cycle + 1
        ur, uw = self._upper_regs(u)
        lr, lw = self._lower_regs(l) if l is not None else ([], [])
        t = self._stall_for(t, ur + lr)
        if l is not None:
            if l.name == "waitq" or (l.name in Q_LATENCY and self.q_pending):
                t = max(t, self.q_pending[0] if self.q_pending else t)
            if l.name == "waitp" or (l.name in P_LATENCY and self.p_pending):
                t = max(t, self.p_pending[0] if self.p_pending else t)
        self._settle(t)
        self.cycle = t
        extra = []
        if u.name.startswith(("madd", "msub", "opmsub")):
            extra += [("acc", f) for f in (self._fields(u.dest) if u.dest else range(4))]
        if "q" in u.ops:
            extra.append(("q",))
        if "i" in u.ops:
            extra.append(("i",))
        if l is not None and l.name == "mfp":
            extra.append(("p",))
        # Values derived from register fields never set since power-on: which writes of this pair
        # carry one (from the registers and memory as they are before it).
        upper_poison = self._upper_poison(u)
        lower_poison, mem_poison, lower_default, control = self._lower_poison(l)
        if control:
            self.hazard(self.POISON_CONTROL, None)
        if self.regs_in is not None:
            self._note_reads(ur + lr + extra)
        # Both halves read the registers as they were before the pair.
        upper_result = self._exec_upper(u, t)
        branch = None
        lower_result = None
        # A conditional branch sees the old value of a VI register the previous pair's lower
        # instruction wrote (retail's own code: docs/VU_MICROCODE.md, "The simulator").
        self.branch_old = self.prev_lower_vi
        if imm is not None:
            pass
        elif l is not None:
            lower_result, branch = self._exec_lower(l, pc, t)
        self.prev_lower_vi = {}
        # Commit: the lower's writes first, the upper's after (the upper wins a conflict).
        if lower_result:
            for kind, n, dest, vals, lat in lower_result:
                if kind == "vi" and n and n not in self.prev_lower_vi:
                    self.prev_lower_vi[n] = self.vi[n]
                self._write(kind, n, dest, vals, t + lat)
                for key in ([(n, f) for f in self._fields(dest)] if kind == "vf" else [("vi", n)]):
                    self._set_poison(key, lower_poison.get(key, lower_default))
        for key in (("q",), ("p",)):
            if key in lower_poison:
                self._set_poison(key, lower_poison[key])
        for a, p in mem_poison.items():
            if p:
                self.mem_poison.add(a)
            else:
                self.mem_poison.discard(a)
        if upper_result:
            if lower_result:
                both = ({n for kind, n, *_ in upper_result if kind == "vf" and n}
                        & {n for kind, n, *_ in lower_result if kind == "vf" and n})
                if both:
                    self.hazard(self.SAME_REGISTER, None, note=" ".join("vf%d" % n for n in sorted(both)))
            for kind, n, dest, vals, lat in upper_result:
                self._write(kind, n, dest, vals, t + lat)
        for key, p in upper_poison.items():
            self._set_poison(key, p)
        if imm is not None:
            self.i = imm
            self.defined.add(("i",))
            self._set_poison(("i",), False)
            if self.regs_written is not None:
                self.regs_written.add(("i",))
        return branch

    # ---- values from power-on state ----------------------------------------------------------
    # A register field nothing has set since power-on holds an unknown value; so does every value
    # computed from one. They are followed field by field through registers and data memory;
    # one reaching a kicked packet, a branch, an address or an output the EE reads is a hazard.

    def poisoned(self, key):
        return key not in self.defined or key in self.poison

    def _set_poison(self, key, p):
        if key[0] == 0 or key == ("vi", 0):
            return
        if p:
            self.poison.add(key)
        else:
            self.poison.discard(key)

    def _upper_poison(self, u):
        """{register key: whether its new value is poisoned} for an upper instruction."""
        if u.name == "nop" or u.name.startswith("clip"):
            return {}
        ops = dict(zip(u.ops, u.args))
        fields = self._fields(u.dest) if u.dest is not None else []
        p = self.poisoned
        if u.ops[0] == "ft":  # ITOF, FTOI, ABS
            return {(ops["ft"], f): p((ops["fs"], f)) for f in fields}
        bc = _bc_of(u.name)
        out = {}
        for f in fields:
            if u.name.startswith("opm"):
                src = [(ops["fs"], g) for g in range(3)] + [(ops["ft"], g) for g in range(3)]
            else:
                src = ([(ops["fs"], f)] if "fs" in ops else []) + (
                    [(ops["ft"], bc if bc is not None else f)] if "ft" in ops else [])
            if "i" in ops:
                src.append(("i",))
            if "q" in ops:
                src.append(("q",))
            if u.name.startswith(("madd", "msub", "opmsub")):
                src.append(("acc", f))
            out[("acc", f) if u.ops[0] == "acc" else (ops["fd"], f)] = any(p(k) for k in src)
        return out

    def _lower_poison(self, l):
        """For a lower instruction: ({register key: poisoned}, {(quadword, field): poisoned} of
        its stores, whether any other register it writes is poisoned, and whether an address
        or a branch it takes depends on a poisoned VI register)."""
        if l is None:
            return {}, {}, False, False
        name = l.name
        ops = dict(zip(l.ops, l.args))
        p = self.poisoned
        fields = self._fields(l.dest) if l.dest is not None else []
        reads = self._lower_regs(l)[0]
        regs, mem = {}, {}
        if name in ("lq", "lqi", "lqd", "sq", "sqi", "sqd", "ilw", "ilwr", "isw", "iswr"):
            key = next(k for k in ("off(is)", "off(it)", "(is++)", "(it++)", "(--is)", "(--it)", "(is)") if k in ops)
            off, base = ops[key] if isinstance(ops[key], tuple) else (-1 if "--" in key else 0, ops[key])
            a = self._qaddr(self.vi[base] + off)
            control = p(("vi", base))
            if "++" in key or "--" in key:
                regs[("vi", base)] = control
            if name.startswith("lq"):
                regs.update({(ops["ft"], f): control or (a, f) in self.mem_poison for f in fields})
            elif name.startswith("sq"):
                mem.update({(a, f): control or p((ops["fs"], f)) for f in fields})
            elif name.startswith("ilw"):
                regs[("vi", ops["it"])] = control or any((a, f) in self.mem_poison for f in fields)
            else:
                mem.update({(a, f): control or p(("vi", ops["it"])) for f in fields})
            return regs, mem, False, control
        if name == "move":
            return {(ops["ft"], f): p((ops["fs"], f)) for f in fields}, {}, False, False
        if name == "mr32":
            return {(ops["ft"], f): p((ops["fs"], (f + 1) % 4)) for f in fields}, {}, False, False
        if name == "mfp":
            return {}, {}, p(("p",)), False
        if name in ("eleng", "erleng", "esadd", "ersadd"):  # their x, y and z only
            reads = [k for k in reads if k != (ops["fs"], 3)]
        default = any(p(k) for k in reads)
        if name in Q_LATENCY:
            regs[("q",)] = default
        elif name in P_LATENCY:
            regs[("p",)] = default
        control = default and name in ("ibeq", "ibne", "ibltz", "ibgtz", "iblez", "ibgez", "jr", "jalr", "xgkick")
        return regs, mem, default, control

    @staticmethod
    def _empty_pair(lo, up):
        """Whether a pair does nothing: the upper NOP (any flags) and the lower NOP, no I load."""
        return up & 0x7FFFFFF == NOP_UPPER and not up >> 31 and lo == NOP_LOWER

    def _write(self, kind, n, dest, vals, ready):
        w = self.regs_written
        if kind == "vf":
            if n == 0:
                return
            for f in range(4):
                if dest >> (3 - f) & 1:
                    self.vf[n][f] = vals[f] & 0xFFFFFFFF
                    self.ready[(n, f)] = ready
                    self.write_ready[(n, f)] = ready
                    self.defined.add((n, f))
                    if w is not None:
                        w.add((n, f))
        elif kind == "acc":
            for f in range(4):
                if dest >> (3 - f) & 1:
                    self.acc[f] = vals[f] & 0xFFFFFFFF
                    self.defined.add(("acc", f))
                    if w is not None:
                        w.add(("acc", f))
        elif kind == "vi":
            if n != 0:
                self.vi[n] = vals & 0xFFFF
                self.ready[("vi", n)] = ready
                self.write_ready[("vi", n)] = ready
                self.defined.add(("vi", n))
                if w is not None:
                    w.add(("vi", n))

    # Register use, for the stalls.
    @staticmethod
    def _fields(dest):
        return [f for f in range(4) if dest >> (3 - f) & 1]

    def _upper_regs(self, u):
        if u.name == "nop":
            return [], []
        ops = dict(zip(u.ops, u.args))
        fields = self._fields(u.dest)
        reads = []
        if "fs" in ops:
            if u.name.startswith("opm"):
                reads += [(ops["fs"], f) for f in range(3)]
            else:
                reads += [(ops["fs"], f) for f in fields]
        if "ft" in ops and u.ops[0] != "ft":
            if u.name[-1] in "xyzw" and u.name not in ("max", "mini") and _bc_of(u.name) is not None:
                reads.append((ops["ft"], _bc_of(u.name)))
            elif u.name == "clipw":
                reads.append((ops["ft"], 3))
            elif u.name.startswith("opm"):
                reads += [(ops["ft"], f) for f in range(3)]
            else:
                reads += [(ops["ft"], f) for f in fields]
        writes = []
        for k in ("fd",):
            if k in ops:
                writes += [(ops[k], f) for f in fields]
        if u.ops and u.ops[0] == "ft":
            writes += [(ops["ft"], f) for f in fields]
        return [r for r in reads if r[0] != 0], writes

    def _lower_regs(self, l):
        ops = dict(zip(l.ops, l.args))
        reads = []
        name = l.name
        fields = self._fields(l.dest) if l.dest is not None else []
        if name in ("sq", "sqi", "sqd", "move", "mr32"):
            src = ops["fs"]
            fl = fields if name != "mr32" else [(f + 1) % 4 for f in fields]
            reads += [(src, f) for f in fl]
        for k in ("fs.f", "ft.f"):
            if k in ops:
                reads.append(ops[k])
        if name in ("esadd", "ersadd", "eleng", "erleng", "esum", "eatanxy", "eatanxz"):
            reads += [(ops["fs"], f) for f in range(4)]
        for k in ("is", "it", "off(is)", "off(it)", "(is++)", "(it++)", "(--is)", "(--it)", "(is)"):
            if k in ops:
                v = ops[k]
                n = v[1] if isinstance(v, tuple) else v
                if k == "it" and name in ("ilw", "ilwr", "iaddiu", "isubiu", "iaddi", "bal", "jalr",
                                          "fmand", "fmeq", "fmor", "fsand", "fseq", "fsor",
                                          "fcget", "mtir", "xtop", "xitop"):
                    continue
                reads.append(("vi", n))
        return [r for r in reads if r[0] != 0 and r != ("vi", 0)], []

    # Upper instructions.
    def _exec_upper(self, u, t):
        name = u.name
        if name == "nop":
            return None
        ops = dict(zip(u.ops, u.args))
        dest = u.dest
        fs = self.vf[ops["fs"]] if "fs" in ops else None
        ftreg = self.vf[ops["ft"]] if "ft" in ops else None
        fields = self._fields(dest)
        if name.startswith("itof") or name.startswith("ftoi") or name == "abs":
            out = [0, 0, 0, 0]
            for f in fields:
                b = fs[f]
                if name == "abs":
                    out[f] = b & 0x7FFFFFFF
                elif name.startswith("itof"):
                    sh = int(name[4:])
                    out[f] = vu_bits(_s32(b) / float(1 << sh))
                else:
                    sh = int(name[4:])
                    v = vu_float(b) * (1 << sh)
                    iv = int(v)  # toward zero
                    iv = max(-0x80000000, min(0x7FFFFFFF, iv))
                    out[f] = iv & 0xFFFFFFFF
            return [("vf", ops["ft"], dest, out, FMAC_LATENCY)]
        if name == "clipw":
            w = abs(vu_float(ftreg[3]))
            bits = 0
            for k in range(3):
                v = vu_float(fs[k])
                if v > w:
                    bits |= 1 << (2 * k)
                if v < -w:
                    bits |= 2 << (2 * k)
            self.flag_pending.append((t + FLAG_LATENCY, "clip", bits, self.pc_now))
            return None
        # Arithmetic: operands.
        bc = _bc_of(name)
        base = name
        if name in ("opmula", "opmsub"):
            a = [vu_float(x) for x in fs]
            b = [vu_float(x) for x in ftreg]
            prod = [a[1] * b[2], a[2] * b[0], a[0] * b[1], 0.0]
            if name == "opmula":
                res = prod
                return self._fmac_result("acc", 0, dest, [vu_bits(p) for p in res], t, raw=res)
            acc = [vu_float(x) for x in self.acc]
            pr = [vu_float(vu_bits(p)) for p in prod]
            res = [acc[k] - pr[k] for k in range(4)]
            return self._fmac_result("vf", ops["fd"], dest, None, t, raw=res)
        if bc is not None:
            base = name[:-1]
            second = [vu_float(ftreg[bc])] * 4
        elif "q" in u.ops:
            base = name[:-1]
            second = [vu_float(self.q)] * 4
        elif "i" in u.ops:
            base = name[:-1]
            second = [vu_float(self.i)] * 4
        else:
            second = [vu_float(x) for x in ftreg]
        first = [vu_float(x) for x in fs]
        to_acc = u.ops[0] == "acc"
        if to_acc and base.endswith("a"):
            base = base[:-1]
        res = [0.0] * 4
        for f in fields:
            x, y = first[f], second[f]
            if base == "add":
                res[f] = x + y
            elif base == "sub":
                res[f] = x - y
            elif base == "mul":
                res[f] = x * y
            elif base in ("madd", "msub"):
                p = vu_float(vu_bits(x * y))
                a = vu_float(self.acc[f])
                res[f] = a + p if base == "madd" else a - p
            elif base == "max":
                res[f] = x if x >= y else y
            elif base == "mini":
                res[f] = x if x <= y else y
            else:
                raise VuError("no semantics for %s" % name)
        if base in ("max", "mini"):
            # MAX and MINI do not touch the flags (assumption); they write the chosen value.
            out = [0, 0, 0, 0]
            for f in fields:
                out[f] = vu_bits(res[f])
            return [("vf", ops["fd"], dest, out, FMAC_LATENCY)]
        return self._fmac_result("acc" if to_acc else "vf", ops.get("fd", 0), dest, None, t, raw=res)

    def _fmac_result(self, kind, n, dest, bits, t, raw):
        out = [0, 0, 0, 0]
        mac = 0
        for f in range(4):
            if not dest >> (3 - f) & 1:
                continue
            fl = []
            b = vu_bits(raw[f], fl)
            out[f] = b
            bit = 3 - f  # x is bit 3 of each nibble
            if b & 0x7FFFFFFF == 0:
                mac |= 1 << bit
            if b >> 31:
                mac |= 1 << (4 + bit)
            if "u" in fl and b & 0x7FFFFFFF:
                mac |= 1 << (8 + bit)
            if "o" in fl:
                mac |= 1 << (12 + bit)
        self.flag_pending.append((t + FLAG_LATENCY, "mac", mac, self.pc_now))
        return [(kind, n, dest, out, FMAC_LATENCY)]

    # Lower instructions.
    def _exec_lower(self, l, pc, t):
        name = l.name
        ops = dict(zip(l.ops, l.args))
        vi = self.vi
        dest = l.dest
        w = []
        branch = None
        if name == "nop" or (name == "move" and dest == 0):
            return w, None
        if name in ("move", "mr32"):
            src = self.vf[ops["fs"]]
            vals = src[:] if name == "move" else [src[1], src[2], src[3], src[0]]
            w.append(("vf", ops["ft"], dest, vals, FMAC_LATENCY))
        elif name in ("lq", "lqi", "lqd"):
            if name == "lq":
                off, base = ops["off(is)"]
                addr = vi[base] + off
            elif name == "lqi":
                addr = vi[ops["(is++)"]]
                w.append(("vi", ops["(is++)"], None, vi[ops["(is++)"]] + 1, 1))
            else:
                addr = vi[ops["(--is)"]] - 1
                w.append(("vi", ops["(--is)"], None, addr, 1))
            w.append(("vf", ops["ft"], dest, self._load(addr), FMAC_LATENCY))
        elif name in ("sq", "sqi", "sqd"):
            src = self.vf[ops["fs"]]
            if name == "sq":
                off, base = ops["off(it)"]
                addr = vi[base] + off
            elif name == "sqi":
                addr = vi[ops["(it++)"]]
                w.append(("vi", ops["(it++)"], None, addr + 1, 1))
            else:
                addr = vi[ops["(--it)"]] - 1
                w.append(("vi", ops["(--it)"], None, addr, 1))
            self._store(addr, dest, src)
        elif name in ("ilw", "ilwr"):
            if name == "ilw":
                off, base = ops["off(is)"]
                addr = vi[base] + off
            else:
                addr = vi[ops["(is)"]]
            q = self._load(addr)
            f = self._fields(dest)
            if len(f) != 1:
                raise VuError("%s with dest .%s at 0x%x" % (name, dest_text(dest), pc))
            w.append(("vi", ops["it"], None, q[f[0]] & 0xFFFF, FMAC_LATENCY))
        elif name in ("isw", "iswr"):
            if name == "isw":
                off, base = ops["off(is)"]
                addr = vi[base] + off
            else:
                addr = vi[ops["(is)"]]
            v = vi[ops["it"]] & 0xFFFF
            self._store(addr, dest, [v] * 4)
        elif name in ("iadd", "isub", "iand", "ior"):
            a, b = vi[ops["is"]], vi[ops["it"]]
            r = {"iadd": a + b, "isub": a - b, "iand": a & b, "ior": a | b}[name]
            w.append(("vi", ops["id"], None, r, 1))
        elif name == "iaddi":
            w.append(("vi", ops["it"], None, vi[ops["is"]] + ops["imm5"], 1))
        elif name in ("iaddiu", "isubiu"):
            v = vi[ops["is"]] + (ops["imm15"] if name == "iaddiu" else -ops["imm15"])
            w.append(("vi", ops["it"], None, v, 1))
        elif name == "mfir":
            v = _s16(vi[ops["is"]]) & 0xFFFFFFFF
            w.append(("vf", ops["ft"], dest, [v] * 4, FMAC_LATENCY))
        elif name == "mtir":
            reg, f = ops["fs.f"]
            w.append(("vi", ops["it"], None, self.vf[reg][f] & 0xFFFF, FMAC_LATENCY))
        elif name in ("div", "sqrt", "rsqrt"):
            ft = vu_float(self.vf[ops["ft.f"][0]][ops["ft.f"][1]])
            fsv = vu_float(self.vf[ops["fs.f"][0]][ops["fs.f"][1]]) if "fs.f" in ops else 0.0
            st = 0
            if name == "sqrt":
                if ft < 0:
                    st |= 0x10
                val = vu_bits(math.sqrt(abs(ft)))
            else:
                den = ft if name == "div" else math.sqrt(abs(ft))
                if name == "rsqrt" and ft < 0:
                    st |= 0x10
                if den == 0:
                    if fsv == 0:
                        st |= 0x10
                    else:
                        st |= 0x20
                    neg = (math.copysign(1, fsv) < 0) != (math.copysign(1, ft) < 0)
                    val = (0x80000000 if neg else 0) | VU_MAX
                else:
                    val = vu_bits(fsv / den)
            self.q_pending = (t + Q_LATENCY[name], val, st)
            if self.regs_written is not None:
                self.regs_written.add(("q",))
        elif name == "waitq" or name == "waitp":
            pass
        elif name in P_LATENCY:
            val = self._efu(name, l, ops)
            self.p_pending = (t + P_LATENCY[name], vu_bits(val), 0)
            if self.regs_written is not None:
                self.regs_written.add(("p",))
        elif name == "mfp":
            w.append(("vf", ops["ft"], dest, [self.p] * 4, FMAC_LATENCY))
        elif name == "rinit" or name == "rxor":
            reg, f = ops["fs.f"]
            v = self.vf[reg][f] & 0x7FFFFF
            self.r = 0x3F800000 | (v if name == "rinit" else ((self.r ^ v) & 0x7FFFFF))
        elif name == "rget":
            w.append(("vf", ops["ft"], dest, [self.r] * 4, FMAC_LATENCY))
        elif name == "rnext":
            raise VuError("RNEXT's generator is not established from the allowed sources")
        elif name in ("fmand", "fmeq", "fmor"):
            s = vi[ops["is"]] & 0xFFFF

            def test(state, s=s):
                m = state[0] & 0xFFFF
                return {"fmand": m & s, "fmeq": int(m == s), "fmor": m | s}[name]
            self._flag_edge(t, "mac", test)
            w.append(("vi", ops["it"], None, test((self.mac, self.status)), 1))
        elif name in ("fsand", "fseq", "fsor", "fsset"):
            imm = ops["imm12"]
            if name == "fsset":
                self.status = (self.status & 0x3F) | (imm & 0xFC0)
            else:
                def test(state, imm=imm):
                    s = state[1] & 0xFFF
                    return {"fsand": s & imm, "fseq": int(s == imm), "fsor": s | imm}[name]
                self._flag_edge(t, "mac", test)
                w.append(("vi", ops["it"], None, test((self.mac, self.status)), 1))
        elif name in ("fcand", "fceq", "fcor", "fcset", "fcget"):
            if name == "fcset":
                self.clip = ops["imm24"]
                self.flag_pending = [p for p in self.flag_pending if p[1] != "clip"]
            elif name == "fcget":
                self._flag_edge(t, "clip", lambda c: c & 0xFFF)
                w.append(("vi", ops["it"], None, self.clip & 0xFFF, 1))
            else:
                imm = ops["imm24"]

                def test(c, imm=imm):
                    c &= 0xFFFFFF
                    return {"fcand": int(c & imm != 0), "fceq": int(c == imm),
                            "fcor": int((c | imm) & 0xFFFFFF == 0xFFFFFF)}[name]
                self._flag_edge(t, "clip", test)
                w.append(("vi", 1, None, test(self.clip), 1))
        elif name in ("b", "bal"):
            branch = pc + 8 + ops["tgt"] * 8
            if name == "bal":
                w.append(("vi", ops["it"], None, (pc + 16) // 8, 1))
        elif name in ("jr", "jalr"):
            branch = (vi[ops["is"]] * 8)
            if name == "jalr":
                w.append(("vi", ops["it"], None, (pc + 16) // 8, 1))
        elif name in ("ibeq", "ibne", "ibltz", "ibgtz", "iblez", "ibgez"):
            def src(r):
                if r in self.branch_old:
                    self.hazard(self.BRANCH_OLD_VI, None, note="vi%d" % r)
                    return self.branch_old[r]
                return vi[r]
            a = src(ops["is"])
            s = _s16(a)
            if name in ("ibeq", "ibne"):
                c = (src(ops["it"]) & 0xFFFF) == (a & 0xFFFF)
                take = c if name == "ibeq" else not c
            else:
                take = {"ibltz": s < 0, "ibgtz": s > 0, "iblez": s <= 0, "ibgez": s >= 0}[name]
            if take:
                branch = pc + 8 + ops["tgt"] * 8
        elif name == "xtop":
            w.append(("vi", ops["it"], None, self.top & 0x3FF, 1))
        elif name == "xitop":
            w.append(("vi", ops["it"], None, self.itop & 0x3FF, 1))
        elif name == "xgkick":
            if self.unit != 1:
                raise VuError("XGKICK on VU0")
            self._kick(vi[ops["is"]], t)
        else:
            raise VuError("no semantics for %s" % name)
        return w, branch

    def _efu(self, name, l, ops):
        if "fs.f" in ops:
            reg, f = ops["fs.f"]
            x = vu_float(self.vf[reg][f])
            if name == "esqrt":
                return math.sqrt(abs(x))
            if name == "ersqrt":
                return 1.0 / math.sqrt(abs(x)) if x else vu_float(VU_MAX)
            if name == "ercpr":
                return 1.0 / x if x else vu_float(VU_MAX)
            if name == "esin":
                return math.sin(x)
            if name == "eatan":
                return math.atan(x)
            if name == "eexp":
                return math.exp(-x)
        v = [vu_float(b) for b in self.vf[ops["fs"]]]
        sq = v[0] * v[0] + v[1] * v[1] + v[2] * v[2]
        if name == "esadd":
            return sq
        if name == "ersadd":
            return 1.0 / sq if sq else vu_float(VU_MAX)
        if name == "eleng":
            return math.sqrt(sq)
        if name == "erleng":
            return 1.0 / math.sqrt(sq) if sq else vu_float(VU_MAX)
        if name == "esum":
            return v[0] + v[1] + v[2] + v[3]
        if name == "eatanxy":
            return math.atan2(v[1], v[0])
        if name == "eatanxz":
            return math.atan2(v[2], v[0])
        raise VuError("no semantics for %s" % name)

    def _kick(self, qw, t):
        """XGKICK: the GIF packet at qw, as the GIF reads it. On the hardware the transfer goes on
        while the program runs; a later XGKICK waits for it, so from here until the next one
        (or a VIF code that waits for PATH1: MSCALF, FLUSH, FLUSHA) its quadwords are in flight."""
        start = self._qaddr(qw)
        a = start
        data = bytearray()
        tags = []
        addrs = []
        limit = len(self.mem) // 16
        for _ in range(limit * 4):
            lo, hi = struct.unpack_from("<QQ", self.mem, a * 16)
            addrs.append(a)
            tag = gif_tag_fields(lo, hi)
            tags.append(tag)
            data += self.mem[a * 16:a * 16 + 16]
            a = (a + 1) % limit
            if tag["flg"] == 0:
                n = tag["nloop"] * tag["nreg"]
            elif tag["flg"] == 1:
                n = (tag["nloop"] * tag["nreg"] + 1) // 2
            else:
                n = tag["nloop"]
            for _ in range(n):
                addrs.append(a)
                data += self.mem[a * 16:a * 16 + 16]
                a = (a + 1) % limit
            if tag["eop"]:
                break
        else:
            raise VuError("GIF packet at 0x%x has no end" % start)
        if self.mem_reads is not None:
            self.mem_reads.update(x for x in addrs if x not in self.mem_writes)
            self.mem_loads.update(addrs)
        if (qw & 0xFFFF) + len(addrs) > limit:
            self.hazard("kicked packet runs past the end of data memory (wraps)", start, size=len(addrs))
        self.inflight = {x: k for k, x in enumerate(addrs)}
        bad = [x for x in addrs if any((x, f) in self.mem_poison for f in range(4))]
        if bad:
            self.hazard(self.POISON_KICK, bad[0], note="%d of its %d quadwords" % (len(bad), len(addrs)))
        soon = [(t - self.store_cycle[x][0], self.store_cycle[x][1]) for x in addrs if x in self.store_cycle]
        if soon and min(soon)[0] < self.KICK_STORE_GAP:
            gap, store_pc = min(soon)
            self.hazard(self.KICK_SOON, start, note="%d cycles after the store at 0x%04x" % (gap, store_pc or 0))
        self.inflight_kick = {"entry": self.entry_now, "pc": self.pc_now, "cycle": self.cycle,
                              "serial": self.run_serial}
        pkt = GifPacket(t, start, bytes(data), tags)
        self.kicks.append(pkt)
        self.kicks_this_run.append(pkt)


def _bc_of(name):
    for base in ("add", "sub", "madd", "msub", "max", "mini", "mul", "adda", "suba", "madda",
                 "msuba", "mula"):
        if name[:-1] == base and name[-1] in "xyzw":
            return "xyzw".index(name[-1])
    return None


def _fcmp(a, b):
    """Compares two VU floats by value (an exponent of 255 is a number)."""
    x, y = vu_float(a), vu_float(b)
    return (x > y) - (x < y)


# --------------------------------------------------------------------------------------------
# VIF: what the EE sends (MPG, UNPACK, MSCAL and the rest) into a simulated VU
# --------------------------------------------------------------------------------------------

UNPACK_FORMATS = {  # CMD & 0xF -> (components, bits)
    0x0: (1, 32), 0x1: (1, 16), 0x2: (1, 8), 0x4: (2, 32), 0x5: (2, 16), 0x6: (2, 8),
    0x8: (3, 32), 0x9: (3, 16), 0xA: (3, 8), 0xC: (4, 32), 0xD: (4, 16), 0xE: (4, 8), 0xF: (4, 5),
}


def vu_state(vu):
    """A copy of the registers: {"vf": 32 x 4 words, "vi", "acc", "i", "q", "p"}."""
    return {"vf": [list(r) for r in vu.vf], "vi": list(vu.vi), "acc": list(vu.acc),
            "i": vu.i, "q": vu.q, "p": vu.p}


def state_value(state, key):
    """A register's value in a vu_state, by the keys of VU.track(): (vf, field), ("vi", n),
    ("acc", field), ("i",), ("q",), ("p",)."""
    if key[0] in ("vi", "acc"):
        return state[key[0]][key[1]]
    if key[0] in ("i", "q", "p"):
        return state[key[0]]
    return state["vf"][key[0]][key[1]]


class Run:
    """One run of a microprogram started from a VIF stream: entry, pairs executed, TOP, the GIF
    packets it kicked, and (when tracked) what it read before writing and what it wrote, the
    registers and data memory before it, the registers after it and its cycles."""

    def __init__(self, entry, pairs, vu, before=None, mem_before=None, cycles=None):
        self.entry, self.pairs, self.top = entry, pairs, vu.top
        self.kicks = list(vu.kicks_this_run)
        self.mem_reads = set(vu.mem_reads) if vu.mem_reads is not None else None
        self.mem_writes = set(vu.mem_writes) if vu.mem_writes is not None else None
        self.regs_in = set(vu.regs_in) if vu.regs_in is not None else None
        self.regs_written = set(vu.regs_written) if vu.regs_written is not None else None
        self.before, self.mem_before, self.cycles = before, mem_before, cycles
        self.after = vu_state(vu) if before is not None else None
        self.poisoned_after = {k for k in VU0_OUTPUTS.get(entry, ()) if vu.poisoned(k)} if vu.unit == 0 else set()
        self.image = vu.image
        # The hazards of the run (VU.hazard): the list stays the VU's until the next run starts,
        # so the VIF codes that follow while the program may still run add theirs to it.
        self.hazards = vu.hazards

    def __repr__(self):
        return "Run(0x%x, %d pairs, %d kicks)" % (self.entry, self.pairs, len(self.kicks))


def run_tracked(vu, entry):
    """Runs the program at `entry` with what it reads and writes recorded: a Run."""
    before, mem, cycle = vu_state(vu), bytes(vu.mem), vu.cycle
    vu.track()
    vu.hazards = []
    pairs = vu.run(entry)
    run = Run(entry, pairs, vu, before, mem, vu.cycle - cycle)
    # When each register the run wrote can be read, from the run's start (the EE reads some of
    # VU0's without waiting for the program to end).
    run.ready_at = {k: v - cycle for k, v in vu.write_ready.items() if v > cycle}
    return run


class Vif:
    """Feeds a VIF code stream to a VU. Double buffering (VIF1): BASE and OFFSET set the two
    buffers; each MSCAL/MSCALF/MSCNT gives the VU the current TOPS as TOP and switches TOPS to
    the other buffer (assumption: ps2tek names DBF, TOPS = BASE or BASE + OFST, without the
    moment of the switch). UNPACK's write masking (ps2tek names the MASK matrix, ROW and COL
    without their layout): two bits per field, x lowest, eight per write cycle (the fourth and
    later cycles using the fourth), 0 the data, 1 the ROW register, 2 COL, 3 no write. The game
    uses only 0x40404040 for V3 and 0x50505050 for V2 elements with ROW zero: the fields the data
    lacks filled from ROW, which fits this layout; the rest of it, and the addition modes (STMOD
    1 and 2: ROW added to the data as 32-bit integers, difference keeping the sum in ROW), are
    assumptions the game does not exercise. Not modeled: filling writes (WL > CL). An unmasked
    V2 or V3 element leaves the fields it has no data for (ps2tek: indeterminate)."""

    def __init__(self, vu):
        self.vu = vu
        self.cl, self.wl = 1, 1
        self.base = self.ofst = self.tops = 0
        self.dbf = 0
        self.itops = 0
        self.mode = 0
        self.mask = 0
        self.row = [0] * 4
        self.col = [0] * 4
        self.direct = []  # PATH2 data
        self.runs = []  # Run per microprogram started
        self.track_runs = False
        self.entry = None  # turns an MSCAL address of the stream into the programs' (Programs.entry)
        self.concurrent_kicks = 0  # the kicks of the program the VIF may be running beside

    def _start(self, entry, wait_gif=False):
        """MSCAL (MSCALF with wait_gif: after the GIF has taken the last kicked packet)."""
        vu = self.vu
        self._sync(wait_gif)
        vu.top = self.tops
        vu.itop = self.itops
        if vu.unit == 1:
            self.dbf ^= 1
            self.tops = (self.base + (self.ofst if self.dbf else 0)) & 0x3FF
        self.runs.append(run_tracked(vu, entry) if self.track_runs else Run(entry, vu.run(entry), vu))
        # Until a VIF code waits for the program's end, the VIF goes on beside it.
        run = self.runs[-1]
        vu.concurrent = (run.mem_writes | vu.mem_loads) if self.track_runs else None
        self.concurrent_kicks = len(run.kicks)

    def _sync(self, wait_gif=False):
        """A VIF code that waits for the program to end (MSCAL, MSCNT, MPG, FLUSHE) or also for
        PATH1 and PATH2 (MSCALF, FLUSH, FLUSHA)."""
        self.vu.concurrent = None
        self.concurrent_kicks = 0
        if wait_gif:
            self.vu.inflight = None

    def feed(self, data):
        pos = 0
        while pos < len(data):
            code, = struct.unpack_from("<I", data, pos)
            pos += 4
            cmd = (code >> 24) & 0x7F
            imm = code & 0xFFFF
            num = (code >> 16) & 0xFF
            if cmd == 0x00 or cmd in (0x06, 0x07):
                pass
            elif cmd in (0x10, 0x11, 0x13):
                self._sync(cmd != 0x10)
            elif cmd == 0x01:
                self.cl, self.wl = imm & 0xFF, imm >> 8
            elif cmd == 0x02:
                self.ofst = imm & 0x3FF
                self.dbf = 0
                self.tops = self.base
            elif cmd == 0x03:
                self.base = imm & 0x3FF
            elif cmd == 0x04:
                self.itops = imm & 0x3FF
            elif cmd == 0x05:
                self.mode = imm & 3
            elif cmd == 0x14 or cmd == 0x15:
                self._start(self.entry(imm * 8) if self.entry else imm * 8, cmd == 0x15)
            elif cmd == 0x17:
                self._start(self.vu.tpc)
            elif cmd == 0x20:
                self.mask, = struct.unpack_from("<I", data, pos)
                pos += 4
            elif cmd in (0x30, 0x31):
                vals = list(struct.unpack_from("<4I", data, pos))
                pos += 16
                if cmd == 0x30:
                    self.row = vals
                else:
                    self.col = vals
            elif cmd == 0x4A:
                self._sync()
                n = (num or 256) * 8
                self.vu.load_micro(data[pos:pos + n], imm * 8)
                pos += n
            elif cmd in (0x50, 0x51):
                if self.concurrent_kicks:
                    self.vu.writer = "vif"
                    self.vu.hazard("DIRECT (PATH2) while the program may still kick (PATH1): the GS may "
                                   "get them in either order", None)
                n = (imm or 0x10000) * 16
                self.direct.append(bytes(data[pos:pos + n]))
                pos += n
            elif cmd >= 0x60:
                self.vu.writer = "vif"
                pos = self._unpack(code, data, pos)
            else:
                raise VuError("VIF code 0x%08x not modeled" % code)
        return self

    def _unpack(self, code, data, pos):
        cmd = (code >> 24) & 0x7F
        num = ((code >> 16) & 0xFF) or 256
        imm = code & 0xFFFF
        masked = cmd & 0x10
        if self.mode == 3:
            raise VuError("STMOD mode 3 is undefined")
        if self.wl > self.cl:
            raise VuError("UNPACK filling writes (WL > CL) are not modeled")
        comps, bits = UNPACK_FORMATS[cmd & 0xF]
        unsigned = imm >> 14 & 1
        addr = imm & 0x3FF
        if imm >> 15 & 1 and self.vu.unit == 1:
            addr += self.tops
        size = (comps * bits * num + 31) // 32 * 4 if bits != 5 else ((num * 2 + 3) // 4) * 4
        raw = data[pos:pos + size]
        pos += size
        for k in range(num):
            if bits == 5:
                v, = struct.unpack_from("<H", raw, k * 2)
                vals = [(v & 0x1F) << 3, ((v >> 5) & 0x1F) << 3, ((v >> 10) & 0x1F) << 3, (v >> 15) << 7]
            else:
                vals = []
                for c in range(comps):
                    o = (k * comps + c) * bits // 8
                    if bits == 32:
                        x, = struct.unpack_from("<I", raw, o)
                    elif bits == 16:
                        x, = struct.unpack_from("<H", raw, o)
                        if not unsigned and x & 0x8000:
                            x |= 0xFFFF0000
                    else:
                        x = raw[o]
                        if not unsigned and x & 0x80:
                            x |= 0xFFFFFF00
                    vals.append(x)
            if comps == 1:
                vals = vals * 4
            cycle = k % self.wl if self.wl else k
            row = k // self.wl * self.cl + cycle if self.wl else k
            full, dest = [0] * 4, 0
            for f in range(4):
                m = (self.mask >> (min(cycle, 3) * 8 + f * 2)) & 3 if masked else 0
                if m == 0:
                    if f >= len(vals):
                        continue  # a V2 or V3 element leaves the other fields (assumption)
                    v = vals[f]
                    if self.mode:  # offset (1) or difference (2): the ROW register added
                        v = (v + self.row[f]) & 0xFFFFFFFF
                        if self.mode == 2:
                            self.row[f] = v
                elif m == 1:
                    v = self.row[f]
                elif m == 2:
                    v = self.col[min(cycle, 3)]
                else:
                    continue  # write-protected
                full[f] = v
                dest |= 8 >> f
            self.vu._store(addr + row, dest, full)
        return pos


# --------------------------------------------------------------------------------------------
# Static analysis of a microprogram from one entry (for the map; docs/VU_MICROCODE.md)
# --------------------------------------------------------------------------------------------
# The integer registers are followed as abstract values: a constant ("c", n), an offset from
# TOP ("top", n) or ITOP ("itop", n), a return address ("r", n), or None (unknown). A state at a
# pair is kept apart from others with different return addresses, so that a routine called from
# several places returns to each; states that differ otherwise are joined.

def _aval_add(a, k):
    if a is None:
        return None
    if a[0] in ("c", "top", "itop"):
        return (a[0], (a[1] + k) & 0xFFFF if a[0] == "c" else a[1] + k)
    return None


def _join(a, b):
    return tuple(x if x == y else None for x, y in zip(a, b))


class EntryReport:
    def __init__(self, entry):
        self.entry = entry
        self.pairs = set()
        self.calls = set()
        self.ends = set()
        self.kicks = 0
        self.fixed_reads, self.fixed_writes = {}, {}
        self.top_reads, self.top_writes = {}, {}
        self.itop_reads, self.itop_writes = {}, {}
        self.dynamic_reads = self.dynamic_writes = 0
        self.unresolved = set()
        self.uses = set()

    def add_access(self, base, off, dest, write):
        if base is None or base[0] == "r":
            if write:
                self.dynamic_writes += 1
            else:
                self.dynamic_reads += 1
            return
        table = {("c", False): self.fixed_reads, ("c", True): self.fixed_writes,
                 ("top", False): self.top_reads, ("top", True): self.top_writes,
                 ("itop", False): self.itop_reads, ("itop", True): self.itop_writes}[(base[0], write)]
        a = (base[1] + off) & 0xFFFF if base[0] == "c" else base[1] + off
        table[a] = table.get(a, 0) | dest


def analyze_entry(image, org, entry, max_states=6):
    """What the code reached from `entry` does with memory and the GIF (EntryReport)."""
    rep = EntryReport(entry)
    size = org + len(image)
    start = tuple([("c", 0)] + [None] * 15)
    states = {}  # pc -> {return-address key: state}
    work = []

    def key_of(st):
        return tuple((i, v) for i, v in enumerate(st) if v is not None and v[0] == "r")

    def push(pc, st):
        if not org <= pc < size:
            rep.unresolved.add(pc)
            return
        bucket = states.setdefault(pc, {})
        k = key_of(st)
        old = bucket.get(k)
        if old is not None:
            new = _join(old, st)
            if new == old:
                return
            st = new
        elif len(bucket) >= max_states:
            k = next(iter(bucket))
            st = _join(bucket[k], st)
            if st == bucket[k]:
                return
        bucket[k] = st
        work.append((pc, st))

    push(entry, start)
    while work:
        pc, st = work.pop()
        lo, up = struct.unpack_from("<II", image, pc - org)
        u, l, imm = decode_pair(lo, up)
        rep.pairs.add(pc)
        vi = list(st)
        target = None
        cont = True
        if l is not None:
            ops = dict(zip(l.ops, l.args))
            name = l.name
            rep.uses.add(name)
            if name in ("lq", "sq", "ilw", "isw"):
                off, b = ops.get("off(is)") or ops.get("off(it)")
                rep.add_access(vi[b], off, l.dest, name in ("sq", "isw"))
            elif name in ("lqi", "sqi", "lqd", "sqd", "ilwr", "iswr"):
                k = [x for x in ("(is++)", "(it++)", "(--is)", "(--it)", "(is)") if x in ops][0]
                b = ops[k]
                off = -1 if k.startswith("(--") else 0
                rep.add_access(vi[b], off, l.dest, name in ("sqi", "sqd", "iswr"))
                if "++" in k:
                    vi[b] = _aval_add(vi[b], 1)
                elif "--" in k:
                    vi[b] = _aval_add(vi[b], -1)
            elif name == "xgkick":
                rep.kicks += 1
            if name in ("iaddiu", "isubiu", "iaddi"):
                k = ops.get("imm15", ops.get("imm5"))
                vi[ops["it"]] = _aval_add(vi[ops["is"]], -k if name == "isubiu" else k)
            elif name in ("iadd", "isub", "iand", "ior"):
                a, b = vi[ops["is"]], vi[ops["it"]]
                r = None
                if a and b and a[0] == "c" and b[0] == "c":
                    r = ("c", {"iadd": a[1] + b[1], "isub": a[1] - b[1], "iand": a[1] & b[1],
                               "ior": a[1] | b[1]}[name] & 0xFFFF)
                elif name == "iadd" and a and b and {a[0], b[0]} <= {"c", "top"} and "c" in (a[0], b[0]):
                    r = ("top", a[1] + b[1])
                elif name == "isub" and a and b and a[0] == "top" and b[0] == "c":
                    r = ("top", a[1] - b[1])
                vi[ops["id"]] = r
            elif name == "xtop":
                vi[ops["it"]] = ("top", 0)
            elif name == "xitop":
                vi[ops["it"]] = ("itop", 0)
            elif name in ("ilw", "ilwr", "mtir", "fmand", "fmeq", "fmor", "fsand", "fseq", "fsor",
                          "fcget"):
                vi[ops["it"]] = None
            elif name in ("fcand", "fceq", "fcor"):
                vi[1] = None
            elif name in ("b", "bal", "ibeq", "ibne", "ibltz", "ibgtz", "iblez", "ibgez"):
                target = pc + 8 + ops["tgt"] * 8
                if name == "bal":
                    vi[ops["it"]] = ("r", (pc + 16) // 8)
                    rep.calls.add(target)
            elif name in ("jr", "jalr"):
                a = vi[ops["is"]]
                if a is not None and a[0] in ("c", "r"):
                    target = a[1] * 8
                    if name == "jalr":
                        rep.calls.add(target)
                else:
                    rep.unresolved.add(pc)
                    cont = False
                if name == "jalr":
                    vi[ops["it"]] = ("r", (pc + 16) // 8)
        vi[0] = ("c", 0)
        st2 = tuple(vi)
        nxt = pc + 8
        if "e" in u.flags:
            rep.pairs.add(nxt)
            rep.ends.add(nxt)
            continue
        if target is not None or (l is not None and l.name in ("jr", "jalr")):
            # The delay slot runs first, with the state after the branch.
            if nxt - org < len(image):
                lo2, up2 = struct.unpack_from("<II", image, nxt - org)
                rep.pairs.add(nxt)
                st3 = _apply_simple(st2, decode_pair(lo2, up2), rep, nxt)
            else:
                st3 = st2
            if target is not None:
                push(target, st3)
            if l.name in ("bal", "jalr") or l.name.startswith("ib"):
                if l.name.startswith("ib"):
                    push(nxt + 8, st3)
            continue
        if cont:
            push(nxt, st2)
    return rep


def _apply_simple(st, dec, rep, pc):
    """A delay slot's effect on the integer registers (and its accesses), for analyze_entry."""
    u, l, imm = dec
    vi = list(st)
    if l is None:
        return st
    ops = dict(zip(l.ops, l.args))
    name = l.name
    rep.uses.add(name)
    if name in ("lq", "sq", "ilw", "isw"):
        off, b = ops.get("off(is)") or ops.get("off(it)")
        rep.add_access(vi[b], off, l.dest, name in ("sq", "isw"))
    elif name in ("lqi", "sqi", "lqd", "sqd"):
        k = [x for x in ("(is++)", "(it++)", "(--is)", "(--it)") if x in ops][0]
        b = ops[k]
        rep.add_access(vi[b], -1 if "--" in k else 0, l.dest, name.startswith("s"))
        vi[b] = _aval_add(vi[b], 1 if "++" in k else -1)
    elif name == "xgkick":
        rep.kicks += 1
    if name in ("iaddiu", "isubiu", "iaddi"):
        k = ops.get("imm15", ops.get("imm5"))
        vi[ops["it"]] = _aval_add(vi[ops["is"]], -k if name == "isubiu" else k)
    elif name in ("iadd", "isub", "iand", "ior"):
        a, b = vi[ops["is"]], vi[ops["it"]]
        r = None
        if a and b and a[0] == "c" and b[0] == "c":
            r = ("c", {"iadd": a[1] + b[1], "isub": a[1] - b[1], "iand": a[1] & b[1],
                       "ior": a[1] | b[1]}[name] & 0xFFFF)
        vi[ops["id"]] = r
    elif "it" in ops and name not in ("isw", "iswr", "ibeq", "ibne"):
        vi[ops["it"]] = None
    vi[0] = ("c", 0)
    return tuple(vi)


class VifPacket:
    """Writes a VIF code stream, as the EE's packet writers do (for scenarios and tests)."""

    def __init__(self, entry=None):
        """entry: turns retail's address of a VU1 entry into the programs' (Programs.entry)."""
        self.data = bytearray()
        self.entry = entry or (lambda addr: addr)

    def code(self, cmd, imm=0, num=0):
        self.data += struct.pack("<I", vif_code(cmd, imm, num))
        return self

    def base_offset(self, base, offset=0):
        return self.code("base", base).code("offset", offset)

    def stcycl(self, cl, wl):
        return self.code("stcycl", cl | (wl << 8))

    def mscal(self, addr):
        return self.code("mscal", self.entry(addr) // 8)

    def mscalf(self, addr):
        return self.code("mscalf", self.entry(addr) // 8)

    def unpack(self, fmt, addr, raw, count, to_buffer=True, unsigned=True):
        """An UNPACK of `count` elements of format `fmt` (CMD & 0xF) at quadword `addr` (TOPS
        relative when to_buffer), `raw` its data (padded to a word)."""
        imm = addr | (0x8000 if to_buffer else 0) | (0x4000 if unsigned else 0)
        self.data += struct.pack("<I", ((0x60 | fmt) << 24) | ((count & 0xFF) << 16) | imm)
        raw = bytes(raw)
        self.data += raw + bytes(-len(raw) % 4)
        return self

    def v4f(self, addr, rows, to_buffer=True):
        raw = b"".join(struct.pack("<4f", *r) if all(isinstance(x, float) for x in r)
                       else struct.pack("<4I", *[f32_bits(x) if isinstance(x, float) else x & 0xFFFFFFFF
                                                 for x in r]) for r in rows)
        return self.unpack(0xC, addr, raw, len(rows), to_buffer)

    def v3f(self, addr, rows, to_buffer=True):
        return self.unpack(0x8, addr, b"".join(struct.pack("<3f", *r) for r in rows), len(rows), to_buffer)

    def v2f(self, addr, rows, to_buffer=True):
        return self.unpack(0x4, addr, b"".join(struct.pack("<2f", *r) for r in rows), len(rows), to_buffer)

    def v4h(self, addr, rows, to_buffer=True):
        return self.unpack(0xD, addr, b"".join(struct.pack("<4H", *r) for r in rows), len(rows), to_buffer)

    def v4b(self, addr, rows, to_buffer=True):
        return self.unpack(0xE, addr, b"".join(struct.pack("<4B", *r) for r in rows), len(rows), to_buffer)

    def bytes(self):
        return bytes(self.data)


# --------------------------------------------------------------------------------------------
# Scenarios: retail's programs run on inputs laid out as the EE's packet builders lay them out
# --------------------------------------------------------------------------------------------
# Each scenario writes the VIF stream the named EE function would (docs/VU_MICROCODE.md gives the
# layouts), with small plausible values: a few vertices in front of a simple perspective camera,
# the game's own projection constants, one GIF state packet. They exist to run every entry to
# its end and to give a rewrite the same inputs to be compared on.

ENTRIES_VU0 = {0x00: "startup", 0x10: "ParticleFilter (FilterParticleVerticesVu0)",
               0x60: "point-light test (CollectLightsForSphere)",
               0x168: "volume-light test (CollectLightsForSphere)"}

# The entries of each image (docs/VU_MICROCODE.md): the EE's MSCAL and vcallms addresses.
ENTRY_IMAGES = {
    "vu0_main": [0x0, 0x10, 0x60, 0x168],
    "vu1_init": [0x0],
    "vu1_group": [0x10, 0xF0, 0x288, 0x2F8, 0x3B0, 0xBF0, 0xD30, 0xEF0, 0x1210, 0x18C0, 0x18F8,
                  0x1A50, 0x1A80, 0x1AB0, 0x2008, 0x2088, 0x23B8, 0x23D8, 0x23F0, 0x27C0, 0x36D0,
                  0x3A80, 0x3A90, 0x3AA0],
    "vu1_alternate": [0x0, 0x398, 0x880, 0xED8, 0xFA0, 0xFD8, 0x1298, 0x1368],
}

PROJECTION_SCALE = (33218888.0, 33218888.0, 4.2520177e+09)   # g_projectionScale
PROJECTION_OFFSET = (8.623489e+09, 8.623489e+09, 1.2884902e+10)  # g_projectionOffset
IDENTITY = [(1.0, 0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (0.0, 0.0, 0.0, 1.0)]
# Rows r0..r3 with clip = r0*x + r1*y + r2*z + r3*w: w = z, so points at z > 0 are in front.
CAMERA = [(1.0, 0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0), (0.0, 0.0, 1.0, 1.0), (0.0, 0.0, -0.1, 0.0)]
FLOAT_INT_BASE = 12582912.0  # 1.5 * 2^23: the float whose low mantissa bits carry an integer


def retail_images(version="us"):
    _, data = read_section(version)
    return data, split_section(data)[1]


def dma_chain_vif(data, offset):
    """The VIF codes a DMA chain at `offset` of the section sends with TTE set: each tag's upper
    half, then its data, up to the end tag (the chains use cnt and end tags only)."""
    out = bytearray()
    while True:
        lo, = struct.unpack_from("<I", data, offset)
        ident, qwc = (lo >> 28) & 7, lo & 0xFFFF
        if ident not in (DMA_IDS["cnt"], DMA_IDS["end"]):
            raise VuError("DMA tag %s at 0x%x in a startup chain" % (DMA_NAMES[ident], offset))
        out += data[offset + 8:offset + 16 + qwc * 16]
        offset += 16 + qwc * 16
        if ident == DMA_IDS["end"]:
            return bytes(out)


# The EE's names for the section's parts (docs/VU_MICROCODE.md), and the block of each VU1 image.
SECTION_NAMES = ("g_vu0ProgramChain", "g_vu1ProgramChain", "g_groupMicroprogram",
                 "g_groupMicroprogramEnd", "g_alternateMicroprogram", "g_alternateMicroprogramEnd")
BLOCKS = {"vu1_group": "g_groupMicroprogram", "vu1_alternate": "g_alternateMicroprogram"}


class Programs:
    """A .vutext section as the EE uses it, for the scenarios: retail's (from the disc) or one
    assembled from our source. The scenarios name each VU1 entry by retail's address; `entry`
    gives this section's address of the same entry (by its name in config/names/data.tsv). VU0's
    entries are fixed (0x10, 0x60, 0x168). `covered` collects, per image, the byte addresses of
    the pairs executed."""

    def __init__(self, title, data, labels, images, entries=None):
        self.title, self.data, self.labels, self.images, self.entries = title, data, labels, images, entries
        self.covered = {name: set() for name in images}
        self._names = None  # name_of's {image: {address: entry name}}
        self.startup_runs = {}  # image -> the runs of the startup chain's program

    @classmethod
    def retail(cls, version="us"):
        _, data = read_section(version)
        labels = {}
        for start, _, label, end, _ in SECTION_REGIONS:
            labels[label] = start
            if end is not None:
                labels[label + "End"] = end
        images = {n: (org, bytes(img)) for n, (_, org, img) in split_section(data)[1].items()}
        return cls("retail (%s)" % version, data, labels, images)

    @classmethod
    def source(cls, path, version="us", defines=None):
        """Assembles a section source (src/clean/vu/section.vsm or a stand-in of the same shape)."""
        path = Path(path)
        syms = version_defines(version)
        syms.update(defines or {})
        a = assemble(path.read_text(encoding="utf-8"), str(path), syms)
        missing = [n for n in SECTION_NAMES if n not in a.section_labels]
        if missing:
            raise AsmError("%s has no section label %s" % (path, ", ".join(missing)))
        entries = {}
        for addr, name in entry_symbols().items():
            if name not in a.symbols:
                raise AsmError("%s defines no entry %s (retail 0x%x)" % (path, name, addr))
            entries[addr] = a.symbols[name]
        images = {n: (img.org, bytes(img.data)) for n, img in a.images.items()}
        return cls(str(path), bytes(a.section), {n: a.symbols[n] for n in SECTION_NAMES}, images, entries)

    def entry(self, addr):
        """This section's address of the VU1 entry retail has at `addr`."""
        return addr if self.entries is None else self.entries[addr]

    def name_of(self, addr, vu0=False, image=None):
        """The name of this section's entry at `addr` of `image` (any VU1 image when not given:
        ambiguous for ours, whose images all start at 0); otherwise the address in hex."""
        if vu0 or image == "vu0_main":
            return ENTRIES_VU0.get(addr, "VU0 0x%x" % addr)
        if image == "vu1_init":
            return "VU1 startup" if addr == 0 else "VU1 startup 0x%x" % addr
        if self._names is None:
            names = entry_symbols()
            self._names = {}
            for img, entries in ENTRY_IMAGES.items():
                self._names[img] = {self.entry(a) if img in BLOCKS else a: names.get(a, "0x%04x" % a)
                                    for a in entries}
            self._names[None] = {k: v for img in BLOCKS for k, v in self._names[img].items()}
        return self._names.get(image, self._names[None]).get(addr, "%s 0x%04x" % (image or "VU1", addr))

    def vu(self, unit, image=None):
        """A VU with the startup chain run and (VU1) `image`'s block (the group program by
        default) sent, as the EE does; the Vif records a Run per program started from then on.
        The startup program's runs are kept in startup_runs (the first time for each unit)."""
        vu = VU(unit)
        vif = Vif(vu)
        vu.image = "vu0_main" if unit == 0 else "vu1_init"
        vu.covered = self.covered[vu.image]
        vif.feed(dma_chain_vif(self.data, self.labels["g_vu0ProgramChain" if unit == 0 else "g_vu1ProgramChain"]))
        if vu.image not in self.startup_runs:
            self.startup_runs[vu.image] = vif.runs
        if unit == 1:
            image = image or "vu1_group"
            start, end = self.labels[BLOCKS[image]], self.labels[BLOCKS[image] + "End"]
            vif.feed(self.data[start:start + ((end - start + 15) & ~15)])
            vu.image = image
            vu.covered = self.covered[image]
        vif.runs = []
        vif.track_runs = True
        return vu, vif

    def image_entries(self, image):
        """This section's entry addresses of an image."""
        if image in ("vu0_main", "vu1_init"):
            return ENTRY_IMAGES[image]
        return [self.entry(a) for a in ENTRY_IMAGES[image]]


def retail_vu(unit, version="us", image=None):
    """A VU with retail's startup chain run and (VU1) `image` uploaded, as the EE does."""
    return Programs.retail(version).vu(unit, image)


def gif_tag(nloop, regs, nreg, eop=1, prim=None, flg=0):
    lo = nloop | (eop << 15) | (flg << 58) | ((nreg & 0xF) << 60)
    if prim is not None:
        lo |= (1 << 46) | (prim << 47)
    return struct.pack("<QQ", lo, regs)


def frame_tags(nverts):
    """A mesh frame's GIF data as the batch builders close it: the vertices' tag (ST, RGBAQ,
    XYZ2 of a triangle strip, NLOOP the vertex count) and a state packet (one A+D write)."""
    return (gif_tag(nverts, 0x512, 3, prim=0x4 | 0x8 | 0x10) + gif_tag(1, 0xE, 1)
            + struct.pack("<QQ", 0, 0x06))


def constants_packet(P, base=0x28):
    """UploadProjectionConstants and WriteCameraMatricesPacket, then the batch buffer's BASE."""
    P.base_offset(0, 0)
    P.v3f(0, [PROJECTION_SCALE])
    P.v3f(1, [PROJECTION_OFFSET])
    P.unpack(0xC, 0xC, gif_tag(0, 0x512, 3, eop=0, prim=0x5 | 0x8 | 0x10 | 0x20 | 0x40), 1)
    P.v2f(3, [(0.5, 0.25)])
    P.v4f(4, CAMERA)
    P.v4f(8, IDENTITY)
    P.base_offset(base, 0)


QUAD = [(-1.0, -1.0, 5.0), (1.0, -1.0, 5.0), (-1.0, 1.0, 6.0), (1.0, 1.0, 6.0)]
# A strip that crosses the side of the view and passes behind the camera: the clipping paths.
CROSSING = [(-1.0, -1.0, 5.0), (40.0, -1.0, 5.0), (-1.0, 1.0, -3.0), (1.0, 1.0, 6.0)]
# Longer strips whose triangles cross the planes and pass behind the camera in many ways (found
# by a search for inputs that run more of the tails' and finishing programs' clipping code).
CROSSING_WIDE = [(-0.6, 1.9, 9.7), (98.0, -17.6, 15.2), (-1.0, 42.5, -4.9), (-0.6, 1.5, 9.1), (6.8, 42.0, -2.6),
                 (-27.8, -17.5, -2.9), (-126.6, 224.7, 18.2), (118.6, 2.4, 19.2), (15.1, 8.8, -6.8)]
CROSSING_BEHIND = [(-38.4, -33.3, -7.5), (-1.6, 1.6, 4.4), (1.6, -0.8, 3.3), (-40.0, 15.2, -9.6),
                   (-1447.0, 683.5, 19.7), (-18.7, -43.7, -0.7), (1.9, -1.6, 2.9), (1.9, 0.2, 7.2), (-1.0, 0.2, 3.8)]


def strip_positions(verts, restart=2):
    """Vertex positions as the builders write them: w is the integer base plus 32768 where a
    strip restarts (the first `restart` vertices, or a vertex given as (x, y, z, True)), else
    plus 28672."""
    return [(v[0], v[1], v[2], FLOAT_INT_BASE + (32768.0 if (v[3] if len(v) > 3 else k < restart) else 28672.0))
            for k, v in enumerate(verts)]


def strip_uvs(n):
    return [(float(k & 1), float((k >> 1) & 1), 1.0) for k in range(n)]


# The lit scenarios' normals, by vertex (the normals' slot also carries UVs in some layouts).
LIT_NORMALS = [(0.0, 0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 0.0), (-1.0, -1.0, -1.0, -1.0), (0.0, 0.0, 0.0, 0.0)]


def batch_header(P, lighting_mode=-1, lights=0, ribbon=0):
    """FlushVertexBatch's 11 quadwords: transform, rigid inverse, fog terms, scale, lighting
    mode, the word DrawTrailRibbon sets (`ribbon`), strongest light, and the world value."""
    rows = IDENTITY + IDENTITY + [(FLOAT_INT_BASE, 0.0, 0.0, 0.0),
                                  (1.0, lighting_mode & 0xFFFFFFFF, ribbon, lights),
                                  (0.0, 0.0, 0.0, 1.0)]
    P.v4f(0, rows)


def scenario_unlit(prog, kind4=False, extras=False, mode1=False, bones=0, deltas=False, quad=None, ribbon=0):
    """FlushVertexBatch and BuildUnlitVertexPacket (or BuildStripMeshPacket's unlit strips):
    header, UVs and positions, the prologue, the optional streams, the tail, colors, tags, head."""
    vu, vif = prog.vu(1)
    P = VifPacket(prog.entry)
    constants_packet(P)
    quad = quad or QUAD
    n = len(quad)
    strips = 3 if kind4 else 1
    batch_header(P, ribbon=ribbon)
    off = n * 3 + 0x24
    P.v4h(0xB, [(0x24, off, 0, 0), (0, 0, 0, 0), (3, 0, 0, 0)])
    P.stcycl(3, 1)
    P.v3f(0x24, strip_uvs(n))
    P.v4f(0x26, strip_positions(quad))
    P.stcycl(1, 1)
    P.mscal(0x18F8 if mode1 else 0x18C0)
    hdr = [0x24, off, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0]
    if extras:
        P.v2f(0x16, [(1.0, 0.0)])
        P.mscal(0x27C0)
    if bones:
        hdr[2] = off
        P.v4f(off, IDENTITY * bones)
        off += 4 * bones
        hdr[3] = off
        P.v4f(off, [(1.0, 0.0, 0.0, 0.0)] * n)
        off += n
        P.v4h(0xB, [hdr[0:4], hdr[4:8], hdr[8:12]])
        P.mscal(0x2008)
    if deltas:
        hdr[3] = off
        off += 1
        hdr[7] = off
        P.v4h(0xB, [hdr[0:4], hdr[4:8], hdr[8:12]])
        P.unpack(0x0, 0x16, struct.pack("<I", 0), 1)
        P.v3f(hdr[7], [(0.1, 0.0, 0.0)] * n)
        P.mscal(0x23B8)
    if extras:
        P.v4f(off, [(0.0, 0.0, 0.0, 0.0)] * n)
        P.v4f(0x16, IDENTITY)
        P.mscal(0x3A80)
        P.code("flushe")
        P.v4f(0x16, IDENTITY)
        P.mscal(0x3A90)
        P.code("flushe")
        hdr[3] = off
        off += n
    P.mscal(0x1A80 if kind4 else 0x1A50)
    P.stcycl(3, 1)
    P.v4b(0x25, [(128, 96, 64, 128)] * n)
    P.stcycl(1, 1)
    for k in range(strips):
        hdr[4 + k] = off
        P.unpack(0xC, off, frame_tags(n), 3)
        off += 3
    hdr[1] = hdr[4]
    # The frames' addresses (0xD keeps the flags the tail left: the builders fill the header
    # before the packet is sent).
    P.v4h(0xB, [hdr[0:4], hdr[4:8]])
    P.mscalf(0x36D0 if kind4 else 0x2F8)
    vif.feed(P.bytes())
    return vu, vif


def light_packet(P, mode, view=None):
    """RefreshConeVolumeShape's packet for a light of `mode`: color, falloff lines, the mode's
    data (a spot light's `view`: CAMERA by default), MSCAL of the mode's program, FLUSHE."""
    P.v4f(0x16, [(200.0, 180.0, 160.0, 1.0)])
    P.v4f(0x17, [(0.5, 0.5, 0.5, 0.0), (0.2, 0.2, 0.2, 0.0)])
    if mode == 0:
        P.v3f(0x19, [(0.0, 0.0, -1.0)])
        P.mscal(0xBF0)
    elif mode == 1:
        P.v2f(0x19, [(1.2, -0.05)])
        P.v3f(0x1A, [(0.0, 0.0, 2.0)])
        P.mscal(0xD30)
    else:
        P.v4f(0x19, [(1.0, 1.0, 1.0, 1.0), (0.0, 0.0, 0.0, -0.05)])
        P.v3f(0x1B, [(0.0, 0.0, 1.0)])
        P.v4f(0x1C, view or CAMERA)
        P.mscal(0xEF0)
    P.code("flushe")


def scenario_lit(prog, lights=(0, 1, 2), strip=False, lighting_mode=4, quad=None, normals=None, ribbon=0,
                 light_view=None):
    """FlushVertexBatch and BuildLitVertexPacket (strip: BuildLitStripMeshPacket's packets and
    BuildPartVifPackets' finish): positions, normals, colors, the first program, one light
    packet per light, the second and third programs, UVs, tags and the finish. quad: the
    vertices (no strip restarts unless a vertex says so), normals: one per vertex."""
    vu, vif = prog.vu(1)
    P = VifPacket(prog.entry)
    constants_packet(P)
    quad = quad or QUAD
    n = len(quad)
    normals = normals or [LIT_NORMALS[k % 4] for k in range(n)]
    batch_header(P, lighting_mode=lighting_mode, lights=len(lights), ribbon=ribbon)
    off1 = 0x24 + 4 * n
    fe = off1 + ((n + 3) & ~3) * 4 - n * 4
    tags = fe + n + 1
    hdr = [0x24, off1, 0, 0, tags, 0, 0, fe, 4, 0, 0, 0]
    P.v4h(0xB, [hdr[0:4], hdr[4:8], hdr[8:12]])
    P.stcycl(4, 1)
    P.v4f(0x24 + 3, strip_positions(quad, restart=0))
    P.stcycl(1, 1)
    P.mscal(0x18C0)
    P.stcycl(4, 1)
    P.v4f(0x24, normals)
    P.v4b(0x25, [(128, 128, 128, 128)] * n)
    P.stcycl(1, 1)
    if strip:
        # One bone: its matrix and each vertex's weight, then the normals' skinning; one morph
        # weight's normal deltas, then their finish.
        bones = tags + 9
        hdr[2], hdr[3] = bones, bones + 4
        P.v4h(0xB, [hdr[0:4], hdr[4:8], hdr[8:12]])
        P.v4f(bones, IDENTITY)
        P.v4f(bones + 4, [(1.0, 0.0, 0.0, 0.0)] * n)
        P.mscal(0x2088)
        P.unpack(0x0, 0x16, struct.pack("<I", 0), 1)
        P.v3f(fe, [(0.0, 0.1, 0.0)] * n)
        P.mscal(0x23D8)
        P.mscal(0x23F0)
    P.mscal(0x288)
    for mode in lights:
        light_packet(P, mode, light_view)
    P.mscal(0x1210)
    P.code("flushe")
    P.stcycl(4, 1)
    P.v3f(0x24, strip_uvs(n))
    P.stcycl(1, 1)
    if strip:
        P.v4f(fe, [(0.0, 0.0, 0.0, 0.0)] * n)
        P.v4f(0x16, IDENTITY)
        P.mscal(0x3A80)
        P.code("flushe")
        P.v4f(0x16, IDENTITY)
        P.mscal(0x3AA0)
        P.code("flushe")
    P.mscal(0x1AB0)
    for k in range(3):
        hdr[4 + k] = tags + 3 * k
        P.unpack(0xC, tags + 3 * k, frame_tags(n), 3)
    P.v4h(0xB, [hdr[0:4], hdr[4:8]])
    if strip:
        P.stcycl(4, 1)
        P.v4b(0x25, [(64, 64, 64, 128)] * n)
        P.stcycl(1, 1)
        P.mscal(0x10)
        P.stcycl(4, 1)
        P.v4b(0x26, [(64, 64, 64, 128)] * n)
        P.stcycl(1, 1)
        P.v4b(off1, [(0, 0, 0, 0)] * n)
        P.mscal(0xF0)
    else:
        P.mscalf(0x10)
    vif.feed(P.bytes())
    return vu, vif


# Particle points (slot quadwords 2 and 3) of other kinds: one out of view, one behind the camera,
# others moving every way; and points whose spin runs both ways (found by a search for inputs
# that run more of the particle programs).
PARTICLES_VARIED = [((0.5, 0.1, 0.0, 0.0), (0.0, 0.0, 5.0, 9.0)), ((-0.5, -0.3, 0.0, 0.0), (100.0, 0.0, 5.0, 9.0)),
                    ((-2.0, -0.1, 0.0, 0.0), (1.0, -1.0, -5.0, 9.0)), ((0.2, -3.0, 0.0, 0.0), (0.5, 0.5, 4.0, 1.0))]
PARTICLES_SPINNING = [((-2.1, 0.4, -1.0, 0.8), (0.8, -2.6, 1.1, 8.4)), ((-1.9, -2.1, 4.0, -0.2), (2.0, -0.1, 5.5, 1.5)),
                      ((1.1, 2.9, 0.2, 1.9), (1.0, -2.6, 6.3, 5.9)), ((-1.6, -3.8, 2.9, -0.2), (1.3, 2.3, 6.0, 9.2)),
                      ((-0.8, 2.4, -0.4, 3.5), (2.3, -2.4, 2.0, 2.2)), ((3.7, -0.5, 1.0, -1.6), (0.0, -0.7, 3.5, 5.9))]


def scenario_particles(prog, mode, flags=0, points=None):
    """WriteListedObjectParticlePacket for one record of points (three by default) in particle
    mode `mode`; `flags`: the draw parameters' first word (bit 0: the colors blended along the
    curve); `points`: per point its slot's quadwords 2 and 3 (from 0x36, 0x37)."""
    vu, vif = prog.vu(1, "vu1_alternate")
    P = VifPacket(prog.entry)
    constants_packet(P)
    points = points or [((0.5, 0.1, 0.0, 0.0), (float(k), 0.0, 5.0, 9.0)) for k in range(3)]
    count = len(points)
    P.v4f(5, [(1.5, 1.5, 0.0, 10.0)])
    P.v4f(6, [(flags, 2, 1, 1.0 / 60)])
    P.v4b(0x30 - 2, [(255, 255, 255, 128), (255, 128, 0, 0)])
    P.v3f(1, [(1.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0)])
    P.unpack(0xC, 0x30, gif_tag(1, 0xE, 1) + struct.pack("<QQ", 0x44, 0x42) * 3, 4)
    P.unpack(0xC, 0xF, struct.pack("<QQ", 0, 0x06), 1)
    P.unpack(0x9, 0, struct.pack("<3H", 0x34, count * 10 + 0x34, count), 1)
    P.v4f(7, IDENTITY)
    P.v4f(0xB, [(1.0, 0.0, 0.0, 0.0)])
    P.stcycl(10, 1)
    if mode == 1:
        P.v4f(0x35, [(0.0, 1.0, 0.0, 0.0)] * count)
    P.v4f(0x36, [a for a, _ in points])
    P.v4f(0x37, [b for _, b in points])
    P.stcycl(1, 1)
    P.mscal({0: 0x0, 1: 0x398, 2: 0x880}[mode])
    P.code("flush")
    vif.feed(P.bytes())
    return vu, vif


def scenario_morph(prog, mode=0, weights=1):
    """A model part's header, then BuildMorphTargetPacket with `weights` morph weights."""
    vu, vif = prog.vu(1, "vu1_alternate")
    P = VifPacket(prog.entry)
    constants_packet(P)
    n = len(QUAD)
    batch_header(P)
    hdr = [0x2B, 0x2B + n, 0, 0, 0, 0, 0, 0]
    P.unpack(0xC, 0x18, gif_tag(1, 0xE, 1) + struct.pack("<QQ", 0x44, 0x42), 2)
    for a in (0x1B, 0x23):
        P.unpack(0xC, a, gif_tag(3, 0x44E, 3, eop=0, prim=1), 2)
    for a in (0x1F, 0x27):
        P.unpack(0xC, a, gif_tag(1, 0x44E, 3, prim=1), 2)
    P.v3f(0x2B, QUAD)
    off = 0x2B + n
    if weights:
        hdr[5] = off
        hdr[6] = off + weights
        P.v4h(0x16, [hdr[0:4], hdr[4:8]])
        for k in range(weights):
            P.unpack(0x0, 0x1D, struct.pack("<I", k), 1)
            P.v3f(hdr[6], [(0.0, 0.2, 0.0)] * n)
            P.mscal(0x1298)
            P.code("flushe")
    hdr[2] = off
    hdr[3] = off + 2
    P.v4h(0x16, [hdr[0:4], hdr[4:8]])
    P.v4b(off, [(0, 1, 1, 2), (2, 3, 3, 0)])
    P.mscal(0xFA0 if mode == 0 else 0xFD8)
    P.mscal(0x1368)
    P.mscal(0xED8)
    vif.feed(P.bytes())
    return vu, vif


def scenario_range_record(prog, quad=None):
    """BuildRangeRecordPacket: the uniforms, the linked mesh's unlit strip data, MSCAL."""
    vu, vif = prog.vu(1)
    P = VifPacket(prog.entry)
    constants_packet(P)
    quad = quad or QUAD
    n = len(quad)
    batch_header(P)
    # The uniforms (RangeUniforms): the view-projection, the color, near, far and clip depths;
    # then the linked mesh's data from TOP+0x1C, which starts with a GIF packet the program kicks.
    P.v4f(0x16, CAMERA + [(64, 64, 64, 128), (1.0, 100.0, 0.0, 0.5)])
    P.unpack(0xC, 0x1C, gif_tag(1, 0xE, 1) + struct.pack("<QQ", 0, 0x06), 2)
    off = 0x24 + 3 * n
    P.v4h(0xB, [(0x24, off, 0, 0), (off, 0, 0, 0), (3, 0, 0, 0)])
    P.stcycl(3, 1)
    P.v4f(0x26, strip_positions(quad, restart=0))
    P.stcycl(1, 1)
    P.unpack(0xC, off, frame_tags(n), 3)
    P.mscal(0x3B0)
    P.code("flushe")
    vif.feed(P.bytes())
    return vu, vif


def scenario_vu0(prog):
    """The VU0 entries as FilterParticleVerticesVu0 and CollectLightsForSphere start them."""
    vu, vif = prog.vu(0)
    runs = []
    vu.set_vf(31, (1.0, 0.0, 0.0, 0.0))
    vu.set_vf(30, (0.0, 1.0, 0.0, 0.0))
    vu.set_vf(29, (0.0, 0.0, 1.0, 0.0))
    vu.set_vf(28, (0.0, 0.0, -9.8, 0.0))
    vu.set_vf(27, (1.0 / 60, 0.0, 0.0, 0.0))
    vu.set_vf(26, (3.4e38,) * 4)
    vu.set_vf(25, (-3.4e38,) * 4)
    vu.set_vf(24, (1.0, 2.0, 3.0, 99.0))
    vu.set_vf(23, (10.0, 20.0, 30.0, 1.0))
    runs.append(run_tracked(vu, 0x10))
    # Point lights: one quadword each (the light's position negated, its range).
    for k, l in enumerate([(0.0, 0.0, 0.0, 5.0), (-100.0, 0.0, 0.0, 5.0), (-12.0, 0.0, 0.0, 5.0)]):
        vu.write_mem(k, struct.pack("<4f", *l))
    vu.set_vf(31, (10.0, 0.0, 0.0, 3.0))
    vu.set_vi(3, 0)
    vu.set_vi(4, 3)
    runs.append(run_tracked(vu, 0x60))
    # Volume lights: six quadwords each (LightVolume).
    for k in range(2):
        vu.write_mem(3 + 6 * k, struct.pack("<24f", *([1.0, 0.0, 0.0, -20.0, -1.0, 0.0, 0.0, 0.0,
                                                         0.0, 1.0, 0.0, -20.0, 0.0, -1.0, 0.0, -20.0,
                                                         0.0, 0.0, 1.0, -20.0, 0.0, 0.0, -1.0, -20.0])))
    vu.set_vi(3, 3)
    vu.set_vi(4, 2)
    runs.append(run_tracked(vu, 0x168))
    return vu, runs


SCENARIOS = (
    ("VU0 entries", lambda p: scenario_vu0(p)[1]),
    ("unlit batch", lambda p: scenario_unlit(p)[1].runs),
    ("unlit batch crossing the view's edges", lambda p: scenario_unlit(p, quad=CROSSING)[1].runs),
    ("unlit strip, kind 4, mode 1", lambda p: scenario_unlit(p, kind4=True, mode1=True)[1].runs),
    ("unlit strip, kind 4, crossing", lambda p: scenario_unlit(p, kind4=True, quad=CROSSING)[1].runs),
    ("unlit strip with node link, deltas and extra streams",
     lambda p: scenario_unlit(p, extras=True, deltas=True)[1].runs),
    ("unlit strip, one bone", lambda p: scenario_unlit(p, bones=1)[1].runs),
    ("lit batch, three lights", lambda p: scenario_lit(p)[1].runs),
    ("lit strip", lambda p: scenario_lit(p, lights=(1,), strip=True)[1].runs),
    ("lit batch, lighting mode 1", lambda p: scenario_lit(p, lights=(), lighting_mode=1)[1].runs),
    ("lit batch, lighting mode 2", lambda p: scenario_lit(p, lights=(), lighting_mode=2)[1].runs),
    ("lit batch, lighting mode 3", lambda p: scenario_lit(p, lights=(), lighting_mode=3)[1].runs),
    ("lit batch, a spot light's view holding the vertices", lambda p: scenario_lit(p, lights=(2,), light_view=IDENTITY)[1].runs),
    ("lit batch, lighting mode 1, three lights", lambda p: scenario_lit(p, lighting_mode=1)[1].runs),
    ("lit batch, lighting mode 2, three lights", lambda p: scenario_lit(p, lighting_mode=2)[1].runs),
    ("lit batch, lighting mode 3, three lights", lambda p: scenario_lit(p, lighting_mode=3)[1].runs),
    ("particles, plain", lambda p: scenario_particles(p, 0)[1].runs),
    ("particles, stretched", lambda p: scenario_particles(p, 1)[1].runs),
    ("particles, spinning", lambda p: scenario_particles(p, 2)[1].runs),
    ("particles, plain, blended colors, varied points", lambda p: scenario_particles(p, 0, 1, PARTICLES_VARIED)[1].runs),
    ("particles, stretched, blended colors, varied points", lambda p: scenario_particles(p, 1, 1, PARTICLES_VARIED)[1].runs),
    ("particles, spinning, blended colors, varied points", lambda p: scenario_particles(p, 2, 1, PARTICLES_VARIED)[1].runs),
    ("particles, spinning both ways", lambda p: scenario_particles(p, 2, 0, PARTICLES_SPINNING)[1].runs),
    ("morph target, mode 0", lambda p: scenario_morph(p, 0)[1].runs),
    ("morph target, mode 1", lambda p: scenario_morph(p, 1, weights=0)[1].runs),
    ("range record", lambda p: scenario_range_record(p)[1].runs),
    ("lit strip crossing the view's edges", lambda p: scenario_lit(p, lights=(1,), strip=True, quad=CROSSING_WIDE)[1].runs),
    ("lit batch crossing, trail ribbon", lambda p: scenario_lit(p, quad=CROSSING_WIDE, ribbon=1)[1].runs),
    ("unlit strip, kind 4, crossing behind the camera", lambda p: scenario_unlit(p, kind4=True, quad=CROSSING_BEHIND)[1].runs),
    ("unlit batch crossing behind the camera", lambda p: scenario_unlit(p, quad=CROSSING_BEHIND)[1].runs),
    ("range record crossing", lambda p: scenario_range_record(p, quad=CROSSING_WIDE)[1].runs),
)


def run_scenarios(prog=None, names=None):
    """[(scenario name, runs or the error)] of every scenario run on `prog` (retail's programs
    by default). A scenario whose name has "VU0" runs VU0's programs."""
    prog = prog or Programs.retail()
    out = []
    for name, fn in SCENARIOS:
        if names and name not in names:
            continue
        try:
            out.append((name, fn(prog)))
        except (VuError, ValueError, struct.error, KeyError) as e:
            out.append((name, e))
    return out


# What the EE reads back from VU0's programs (docs/VU_MICROCODE.md, "VU0"): the particle filter's
# vf22, vf21 and the widened minimum and maximum; the light tests' mask, of which the EE reads
# the low `count` (vi4) bits.
VU0_OUTPUTS = {
    0x10: [(21, f) for f in range(4)] + [(22, f) for f in range(4)] + [(25, f) for f in range(3)]
    + [(26, f) for f in range(3)],
    0x60: [("vi", 2)],
    0x168: [("vi", 2)],
}
# The entries whose outputs the EE reads without waiting for the program to end: the particle
# filter's, with SQC2 and QMFC2 after its vcallms (include/vu0.h, Vu0::ParticleFilter). The light
# tests' mask is read after a CTC2.I, which waits (Vu0::NextLightGroup).
VU0_UNSYNCED = {0x10}


def _quad_ranges(addrs):
    out, run = [], None
    for a in sorted(addrs):
        if run and a == run[1] + 1:
            run[1] = a
        else:
            run = [a, a]
            out.append(run)
    return " ".join("0x%x" % a if a == b else "0x%x-0x%x" % (a, b) for a, b in out)


def compare_runs(ref, ours, vu0=False):
    """What differs between our runs of one scenario and retail's (`ref`): [(run index, kind,
    text)]. Kind "output": the GIF packets kicked, VU0's outputs (VU0_OUTPUTS), or a VU0
    register ours changes that retail leaves alone (the EE's code around `vcallms` may keep a
    value there); these must be equal. Kind "input": a register or data-memory quadword that
    retail's program reads before writing it and that held another value when ours started (a
    value an earlier program left: the programs' interface to each other)."""
    out = []
    if len(ref) != len(ours):
        return [(0, "output", "%d runs, retail %d" % (len(ours), len(ref)))]
    for k, (r, o) in enumerate(zip(ref, ours)):
        if len(r.kicks) != len(o.kicks):
            out.append((k, "output", "%d GIF packets, retail %d" % (len(o.kicks), len(r.kicks))))
        for n, (a, b) in enumerate(zip(r.kicks, o.kicks)):
            if a.data != b.data:
                qw = [i // 16 for i in range(0, max(len(a.data), len(b.data)), 16)
                      if a.data[i:i + 16] != b.data[i:i + 16]]
                out.append((k, "output", "GIF packet %d (%d quadwords, retail %d) differs at quadwords %s"
                            % (n, len(b.data) // 16, len(a.data) // 16, _quad_ranges(qw))))
        regs = sorted((key for key in r.regs_in if state_value(r.before, key) != state_value(o.before, key)),
                      key=str)
        mem = [a for a in r.mem_reads if r.mem_before[a * 16:a * 16 + 16] != o.mem_before[a * 16:a * 16 + 16]]
        if regs:
            out.append((k, "input", "registers %s" % " ".join(_key_text(x) for x in regs)))
        if mem:
            out.append((k, "input", "data memory %s" % _quad_ranges(mem)))
        if vu0:
            for key in VU0_OUTPUTS.get(r.entry, []):
                mask = (1 << r.before["vi"][4]) - 1 if key == ("vi", 2) else 0xFFFFFFFF
                if state_value(r.after, key) & mask != state_value(o.after, key) & mask:
                    out.append((k, "output", "%s = 0x%x, retail 0x%x" % (
                        _key_text(key), state_value(o.after, key) & mask, state_value(r.after, key) & mask)))
                # The EE may read it without waiting for the program to end (FilterParticleVerticesVu0
                # stores vf25 and vf26 with SQC2 after its last vcallms): ours must have it as soon.
                theirs, mine = r.ready_at.get(key), o.ready_at.get(key)
                if r.entry in VU0_UNSYNCED and mine is not None and theirs is not None and mine > theirs:
                    out.append((k, "output", "%s ready %d cycles after the start, retail %d (the EE may "
                                "read it without waiting)" % (_key_text(key), mine, theirs)))
                if key in o.poisoned_after and key not in r.poisoned_after:
                    out.append((k, "output", "%s is computed from a register field nothing set since "
                                "power-on" % _key_text(key)))
            clobbered = sorted((key for key in o.regs_written - r.regs_written
                                if state_value(o.after, key) != state_value(o.before, key)), key=str)
            if clobbered:
                out.append((k, "output", "changes %s, which retail keeps" % " ".join(_key_text(x) for x in clobbered)))
    return out


def _key_text(key):
    if key[0] in ("vi",):
        return "vi%d" % key[1]
    if key[0] == "acc":
        return "acc.%s" % "xyzw"[key[1]]
    if key[0] in ("i", "q", "p"):
        return key[0]
    return "vf%d.%s" % (key[0], "xyzw"[key[1]])


def coverage(prog):
    """Per image of `prog`: (pairs executed, pairs reachable from its entries, the reachable
    pairs not executed as text ranges), after scenarios have run on it."""
    out = {}
    for image, (org, data) in prog.images.items():
        reach = set()
        for e in prog.image_entries(image):
            reach |= analyze_entry(data, org, e).pairs
        missed = sorted(reach - prog.covered[image])
        ranges, run = [], None
        for pc in missed:
            if run and pc == run[1] + 8:
                run[1] = pc
            else:
                run = [pc, pc]
                ranges.append(run)
        out[image] = (len(reach & prog.covered[image]), len(reach),
                      ["0x%04x" % a if a == b else "0x%04x-0x%04x" % (a, b) for a, b in ranges])
    return out


# --------------------------------------------------------------------------------------------
# Real inputs: the frames a PCSX2 savestate holds
# --------------------------------------------------------------------------------------------
# A PCSX2 savestate (.p2s) is a zip archive; its member eeMemory.bin is the EE's 32 MiB of main
# memory. The game builds each frame's VIF1 stream in a DMA chain whose first tag is the frame's
# bufB (RenderFrame, include/render_frame.h; g_renderFrames, two frames), and RunRenderThread
# sends it without TTE: the VIF gets each tag's data only. The chain refers to the microprogram
# blocks in the executable's .vutext, which a replay on our programs replaces by ours.

RENDER_FRAMES = {"us": 0x262320}  # g_renderFrames (D_00262320)
RENDER_FRAME_SIZE, RENDER_FRAME_BUFB = 0x48, 0x0C


def savestate_memory(path):
    """The EE's main memory in a PCSX2 savestate."""
    import zipfile
    with zipfile.ZipFile(path) as z:
        return z.read("eeMemory.bin")


def dma_chain(mem, start, limit=1000000):
    """The pieces a source chain sends from `start` in main memory `mem` (without TTE): [(EE
    address of the data, bytes)]."""
    pieces, stack, a = [], [], start
    for _ in range(limit):
        lo, addr = struct.unpack_from("<II", mem, a)
        ident, qwc, addr = (lo >> 28) & 7, lo & 0xFFFF, addr & 0x1FFFFFF
        after = a + 16 + qwc * 16
        if ident in (DMA_IDS["ref"], DMA_IDS["refs"], DMA_IDS["refe"]):
            pieces.append((addr, mem[addr:addr + qwc * 16]))
            if ident == DMA_IDS["refe"]:
                return pieces
            a += 16
            continue
        pieces.append((a + 16, mem[a + 16:after]))
        if ident == DMA_IDS["cnt"]:
            a = after
        elif ident == DMA_IDS["next"]:
            a = addr
        elif ident == DMA_IDS["call"]:
            stack.append(after)
            a = addr
        elif ident == DMA_IDS["ret"] and stack:
            a = stack.pop()
        else:  # end, or ret with nothing to return to
            return pieces
    raise VuError("the DMA chain from 0x%x does not end" % start)


def savestate_frames(path, version="us"):
    """[(frame index, the frame's VIF1 chain pieces)] of the frames in a savestate."""
    if version not in RENDER_FRAMES:
        raise VuError("no address of g_renderFrames for version %s" % version)
    mem = savestate_memory(path)
    out = []
    for k in range(2):
        buf, = struct.unpack_from("<I", mem, RENDER_FRAMES[version] + k * RENDER_FRAME_SIZE + RENDER_FRAME_BUFB)
        out.append((k, dma_chain(mem, buf & 0x1FFFFFF)))
    return out


def vif_code_size(data, pos):
    """The bytes of the VIF code at `pos` and its data."""
    code, = struct.unpack_from("<I", data, pos)
    cmd = (code >> 24) & 0x7F
    num, imm = (code >> 16) & 0xFF, code & 0xFFFF
    if cmd == 0x20:
        return 8
    if cmd in (0x30, 0x31):
        return 20
    if cmd == 0x4A:
        return 4 + (num or 256) * 8
    if cmd in (0x50, 0x51):
        return 4 + (imm or 0x10000) * 16
    if cmd >= 0x60:
        comps, bits = UNPACK_FORMATS[cmd & 0xF]
        n = num or 256
        return 4 + ((comps * bits * n + 31) // 32 * 4 if bits != 5 else ((n * 2 + 3) // 4) * 4)
    return 4


def frame_stream(prog, pieces, version="us"):
    """A frame's VIF1 stream for `prog`: the chain's data, its references to retail's
    microprogram blocks replaced by `prog`'s blocks; and [(offset, image)] where each block
    starts in it."""
    addr, _ = read_section(version)
    retail = Programs.retail(version)
    blocks = {addr + retail.labels[label]: label for label in BLOCKS.values()}
    images = {label: image for image, label in BLOCKS.items()}
    out, marks = bytearray(), []
    for at, data in pieces:
        label = blocks.get(at)
        if label is not None:
            start, end = prog.labels[label], prog.labels[label + "End"]
            data = prog.data[start:start + ((end - start + 15) & ~15)]
            marks.append((len(out), images[label]))
        out += data
    return bytes(out), marks


def replay_frame(pieces, ref, ours=None, version="us", findings=None):
    """Runs a frame's VIF1 stream on `ref` (and `ours`, in step, comparing each run with
    compare_runs, and adding their footprints and hazards to `findings`). Returns (runs,
    [(run index, entry, kind, text)] differences)."""
    progs = [p for p in (ref, ours) if p]
    streams, marks = zip(*[frame_stream(p, pieces, version) for p in progs])
    vus = [p.vu(1) for p in progs]
    for p, (vu, vif) in zip(progs, vus):
        vif.entry = p.entry if p.entries is not None else None
    cuts = []
    for data in streams:
        pos, mine = 0, []
        while pos < len(data):
            code, = struct.unpack_from("<I", data, pos)
            pos += vif_code_size(data, pos)
            if (code >> 24) & 0x7F in (0x14, 0x15, 0x17):
                mine.append(pos)
        cuts.append(mine + [len(data)])
    if len(streams) > 1 and len(cuts[0]) != len(cuts[1]):
        raise VuError("the streams start %d and %d programs" % (len(cuts[0]) - 1, len(cuts[1]) - 1))
    runs, diffs = 0, []
    names = entry_symbols()
    starts = [0] * len(streams)
    pending = None  # the last step's runs: the VIF codes after them may still add hazards
    for step in range(len(cuts[0])):
        for k, ((vu, vif), stream) in enumerate(zip(vus, streams)):
            # Each block sent switches the image whose pairs the run covers.
            for at, image in marks[k]:
                if starts[k] <= at < cuts[k][step]:
                    vif.feed(stream[starts[k]:at])
                    starts[k] = at
                    vu.covered = progs[k].covered[image]
                    vu.image = image
            vif.feed(stream[starts[k]:cuts[k][step]])
            starts[k] = cuts[k][step]
        if findings is not None and pending:
            findings.add_runs(ref, pending[0], ours, pending[1])
        step_runs = [vif.runs for _, vif in vus]
        if len(vus) > 1:
            r = step_runs[0][0] if step_runs[0] else None
            for _, kind, text in compare_runs(step_runs[0], step_runs[1]):
                diffs.append((runs, names.get(r.entry, "0x%x" % r.entry) if r else "", kind, text))
        pending = (step_runs[0], step_runs[1] if len(vus) > 1 else None)
        runs += len(step_runs[0])
        for _, vif in vus:
            vif.runs = []
    if findings is not None and pending:
        findings.add_runs(ref, pending[0], ours, pending[1])
    return runs, diffs


def _offset_ranges(values, limit=12):
    """Sorted integers as ranges of hex ("0x24-0x2f"), signed."""
    out, run = [], None
    for v in sorted(values):
        if run and v == run[1] + 1:
            run[1] = v
        else:
            run = [v, v]
            out.append(run)
    text = ["%s%#x" % ("-" if a < 0 else "", abs(a)) + ("" if a == b else "..%s%#x" % ("-" if b < 0 else "", abs(b)))
            for a, b in out[:limit]]
    return " ".join(text) + (" (and %d more)" % (len(out) - limit) if len(out) > limit else "")


class Findings:
    """What the programs do that the simulator's order hides (docs/VU_MICROCODE.md, "Checking a
    rewrite"): per entry, the data memory ours writes, or reads before writing, that retail's
    run of the same program on the same input does not (on the hardware the VIF fills the other
    buffer while a program runs), and the hazards each side's runs record (VU.hazard)."""

    FOOTPRINT_WRITE = "writes a quadword retail's run does not write"
    FOOTPRINT_READ = "reads (before writing) a quadword retail's run does not read"

    @staticmethod
    def is_warning(kind):
        """Kinds that are listed but are not failures: a flag test on the edge of the flag
        latency (retail's own programs test flags exactly 4 cycles after the FMAC that sets them,
        both ways, so the model's latency is the hardware's) and a branch on a VI written by the
        pair before (the hardware's behavior there is inferred)."""
        return kind.startswith("flag test") or kind == VU.BRANCH_OLD_VI

    def __init__(self):
        self.items = {}  # (side, image, name, kind) -> details
        self.serial = 0

    def _add(self, side, image, name, kind, addr, top, pc=None, note=None):
        vu0 = image == "vu0_main"
        item = self.items.setdefault((side, image or "", name, kind), {
            "count": 0, "runs": set(), "rel": set(), "abs": set(), "pcs": set(), "notes": set()})
        item["count"] += 1
        item["runs"].add(self.serial)
        if addr is not None:
            item["abs"].add(addr)
            if not vu0 and top is not None:
                rel = (addr - top) % 1024
                item["rel"].add(rel - 1024 if rel >= 512 else rel)
        if pc is not None:
            item["pcs"].add(pc)
        if note:
            item["notes"].add(note)

    def add_runs(self, ref_prog, ref, our_prog=None, ours=None, vu0=False):
        """One program's runs (retail's, and ours on the same input when given). Ours are named
        by retail's run of the same program."""
        for k, r in enumerate(ref):
            self.serial += 1
            name = ref_prog.name_of(r.entry, vu0, r.image)
            self._hazards("retail", ref_prog, r)
            if ours is None or k >= len(ours):
                continue
            o = ours[k]
            self._hazards("ours", our_prog, o, name)
            if o.mem_writes is None or r.mem_writes is None:
                continue
            for a in o.mem_writes - r.mem_writes:
                self._add("ours", r.image, name, self.FOOTPRINT_WRITE, a, r.top)
            for a in o.mem_reads - r.mem_reads:
                self._add("ours", r.image, name, self.FOOTPRINT_READ, a, r.top)

    def add_startup(self, ref_prog, our_prog=None):
        """The startup chains' programs (run once per VU, before any scenario or frame)."""
        for image in sorted(ref_prog.startup_runs):
            mine = our_prog.startup_runs.get(image) if our_prog else None
            self.add_runs(ref_prog, ref_prog.startup_runs[image], our_prog, mine, image == "vu0_main")

    def _hazards(self, side, prog, run, name=None):
        for h in run.hazards:
            image = h.get("image") or run.image
            note = h.get("note")
            if "kick_entry" in h:
                note = "packet kicked by %s at 0x%04x%s" % (
                    prog.name_of(h["kick_entry"], image=image), h["kick_pc"] or 0,
                    ", %d cycles before" % h["cycles"] if h["cycles"] is not None else ", by an earlier program")
            elif "raw" in h:
                note = "address 0x%x" % h["raw"]
            own = h["entry"] == run.entry and image == run.image
            label = name if (name and own) else prog.name_of(h["entry"], image=image)
            self._add(side, image, label, h["kind"], h["addr"], h["top"], h["pc"], note)

    def add_static(self, side, prog):
        """What every pair of each image does that retail's never do, run or not: the upper and
        lower instructions writing the same register, work in an E-bit pair or the pair after."""
        for image, (org, data) in sorted(prog.images.items()):
            self.serial += 1
            for o in range(0, len(data), 8):
                pc = org + o
                lo, up = struct.unpack_from("<II", data, o)
                u, l, _ = decode_pair(lo, up)
                if u is None:
                    continue
                both = _upper_dest_vf(u) & _lower_dest_vf(l)
                if both:
                    self._add(side, image, "(any pair)", VU.SAME_REGISTER, None, None, pc,
                              " ".join("vf%d" % n for n in sorted(both)))
                if "e" in u.flags:
                    if not VU._empty_pair(lo, up):
                        self._add(side, image, "(any pair)", VU.WORK_IN_E, None, None, pc)
                    if o + 8 < len(data):
                        lo2, up2 = struct.unpack_from("<II", data, o + 8)
                        u2, l2, _ = decode_pair(lo2, up2)
                        if not VU._empty_pair(lo2, up2):
                            self._add(side, image, "(any pair)", VU.WORK_AFTER_E, None, None, pc + 8)

    def report(self):
        """(lines, failures), per image: ours' footprint, and each hazard of ours that retail
        does not also show for the same entry, are failures; retail's are listed apart."""
        lines, failures = [], 0
        retail_kinds = {(image, name, kind) for side, image, name, kind in self.items if side == "retail"}
        for side in ("ours", "retail"):
            mine = sorted((k, v) for k, v in self.items.items() if k[0] == side)
            lines.append("%s: %s" % ("our programs" if side == "ours" else "retail's programs",
                                     "%d findings" % len(mine) if mine else "nothing found"))
            image_now = None
            for (_, image, name, kind), item in mine:
                if image != image_now:
                    lines.append(" %s:" % (image or "(no image)"))
                    image_now = image
                also = side == "ours" and (image, name, kind) in retail_kinds
                warning = self.is_warning(kind)
                if side == "ours" and not also and not warning:
                    failures += 1
                text = "  %s: %s: %d times in %d runs" % (name, kind, item["count"], len(item["runs"]))
                if warning:
                    text += " (warning)"
                if also:
                    text += " (retail too)"
                if item["rel"]:
                    text += "; TOP+ %s" % _offset_ranges(item["rel"])
                if item["abs"]:
                    text += "; absolute %s" % _offset_ranges(item["abs"])
                if item["pcs"]:
                    text += "; at %s" % " ".join("0x%04x" % p for p in sorted(item["pcs"])[:12])
                for note in sorted(item["notes"])[:4]:
                    text += "; %s" % note
                lines.append(text)
        return lines, failures


_LOWER_VF_DEST = ("move", "mr32", "mfp", "lq", "lqi", "lqd", "mfir", "rget", "rnext")


def _upper_dest_vf(u):
    """The VF registers (not vf0) an upper instruction writes."""
    ops = dict(zip(u.ops, u.args))
    if u.name == "nop" or not u.ops:
        return set()
    if "fd" in ops:
        n = ops["fd"]
    elif u.ops[0] == "ft":
        n = ops["ft"]
    else:
        return set()
    return {n} if n else set()


def _lower_dest_vf(l):
    """The VF registers (not vf0) a lower instruction writes."""
    if l is None or l.name not in _LOWER_VF_DEST:
        return set()
    n = dict(zip(l.ops, l.args)).get("ft")
    return {n} if n else set()


# --------------------------------------------------------------------------------------------
# Command line
# --------------------------------------------------------------------------------------------

def roundtrip(version="us"):
    """Decodes every pair of the section's images, writes it as text, assembles the text and
    compares; then disassembles the whole section and assembles it back. Returns (pairs, list
    of failures)."""
    _, data = read_section(version)
    items, images = split_section(data)
    failures = []
    pairs = 0
    for name, (unit, org, img) in images.items():
        for o in range(0, len(img), 8):
            pc = org + o
            lo, up = struct.unpack_from("<II", img, o)
            pairs += 1
            u, l, imm = decode_pair(lo, up)
            if u is None or (l is None and imm is None):
                failures.append("%s 0x%04x: cannot decode %08x %08x" % (name, pc, lo, up))
                continue
            ut, lt = format_pair(lo, up, pc)
            try:
                got = assemble_pair(ut + " | " + lt, {}, pc)
            except AsmError as e:
                failures.append("%s 0x%04x: %s" % (name, pc, e))
                continue
            if got != (lo, up):
                failures.append("%s 0x%04x: %08x %08x -> %r -> %08x %08x" % (
                    name, pc, lo, up, ut + " | " + lt, got[0], got[1]))
    rebuilt = assemble(disassemble_section(data), "<disassembly>").section
    if bytes(rebuilt) != data:
        failures.append("the section disassembled and assembled again differs from retail's")
    return pairs, failures


def entry_symbols():
    """VU byte address -> readable name, from config/names/data.tsv (the D_0000XXXX rows)."""
    out = {}
    path = ROOT / "config" / "names" / "data.tsv"
    if path.exists():
        for line in path.read_text(encoding="utf-8").splitlines():
            parts = line.split("\t")
            if len(parts) >= 2 and parts[0].startswith("D_0000") and len(parts[0]) == 10:
                out[int(parts[0][2:], 16)] = parts[1]
    return out


def version_defines(key):
    """The symbols that tell a source which version it is built for: VERSION_<KEY> is 1 for
    `key` and 0 for every other version (config/versions.json)."""
    import versions
    if key not in versions.versions():
        raise AsmError("no version %r" % key)
    return {"VERSION_%s" % k.upper(): int(k == key) for k in versions.versions()}


def _defines(args):
    """The symbols set before a source's first line: VERSION_<KEY> and the -D options."""
    defines = version_defines(args.version)
    for d in args.defines:
        name, _, expr = d.partition("=")
        defines[name.strip()] = evaluate(expr or "1", defines, allow_float=True)
    return defines


def scenarios_command(args):
    names = entry_symbols()
    retail = Programs.retail(args.version)
    try:
        ours = Programs.source(args.source, args.version, _defines(args)) if args.source else None
    except (AsmError, OSError) as e:
        print(e, file=sys.stderr)
        return 1
    bad = 0
    totals = {"runs": 0, "output": 0, "input": 0}
    findings = Findings()
    for (name, ref), (_, mine) in zip(run_scenarios(retail, args.only),
                                      run_scenarios(ours, args.only) if ours else ((None, None),) * 999):
        if isinstance(ref, Exception) or isinstance(mine, Exception):
            print("%-55s FAILED: %s" % (name, ref if isinstance(ref, Exception) else "ours: %s" % mine))
            bad += 1
            continue
        diffs = compare_runs(ref, mine, "VU0" in name) if ours else []
        findings.add_runs(retail, ref, ours, mine if ours else None, "VU0" in name)
        for k, r in enumerate(ref):
            label = ENTRIES_VU0.get(r.entry, "") if "VU0" in name else names.get(r.entry, "")
            line = "%-55s 0x%04x %-32s %5d pairs %5d cycles %2d GIF packets" % (
                name, r.entry, label, r.pairs, r.cycles, len(r.kicks))
            if ours and k < len(mine):
                o = mine[k]
                mine_diffs = [d for d in diffs if d[0] == k]
                line += " | ours 0x%04x %5d pairs %5d cycles: %s" % (
                    o.entry, o.pairs, o.cycles, "differs" if any(d[1] == "output" for d in mine_diffs)
                    else "inputs differ" if mine_diffs else "equal")
                totals["runs"] += 1
                totals["output"] += any(d[1] == "output" for d in mine_diffs)
                totals["input"] += any(d[1] == "input" for d in mine_diffs) and not any(
                    d[1] == "output" for d in mine_diffs)
            print(line)
            for d in diffs:
                if d[0] == k:
                    print("    %s: %s" % d[1:])
        if ours and len(ref) != len(mine):
            for d in diffs:
                print("    %s: %s" % d[1:])
            totals["output"] += 1
    if ours:
        print("%d runs: %d with different output, %d with only different inputs"
              % (totals["runs"], totals["output"], totals["input"]))
    findings.add_startup(retail, ours)
    findings.add_static("retail", retail)
    if ours:
        findings.add_static("ours", ours)
    lines, failures = findings.report()
    print("\n".join(lines))
    variant_failures = 0
    if ours and args.variants:
        for variant in MODEL_VARIANTS:
            with model_variant(variant):
                differ = {}
                for (name, ref), (_, mine) in zip(run_scenarios(retail, args.only), run_scenarios(ours, args.only)):
                    if isinstance(ref, Exception) or isinstance(mine, Exception):
                        differ.setdefault("%s: %s" % (name, ref if isinstance(ref, Exception) else mine), 0)
                        continue
                    for k, kind, text in compare_runs(ref, mine, "VU0" in name):
                        if kind == "output":
                            label = retail.name_of(ref[min(k, len(ref) - 1)].entry, "VU0" in name)
                            differ[label] = differ.get(label, 0) + 1
            print("variant %s: %s" % (variant, "; ".join("%s %d" % kv for kv in sorted(differ.items()))
                                      if differ else "outputs equal"))
            variant_failures += bool(differ)
    if args.coverage:
        for prog in (retail, ours) if ours else (retail,):
            for image, (done, reach, missed) in coverage(prog).items():
                print("coverage %s %s: %d of %d reachable pairs executed%s" % (
                    prog.title, image, done, reach, "; not: " + " ".join(missed) if missed else ""))
    return 1 if bad or (ours and (totals["output"] or failures or variant_failures)) else 0


def replay_command(args):
    retail = Programs.retail(args.version)
    try:
        ours = Programs.source(args.source, args.version, _defines(args)) if args.source else None
    except (AsmError, OSError) as e:
        print(e, file=sys.stderr)
        return 1
    bad = 0
    findings = Findings()
    for path in args.states:
        try:
            frames = savestate_frames(path, args.version)
        except (OSError, KeyError, VuError, struct.error) as e:
            print("%s: %s" % (path, e))
            bad += 1
            continue
        for k, pieces in frames:
            if args.frame is not None and k != args.frame:
                continue
            try:
                runs, diffs = replay_frame(pieces, retail, ours, args.version, findings)
            except (VuError, ValueError, struct.error, KeyError) as e:
                print("%s frame %d: FAILED: %s" % (path, k, e))
                bad += 1
                continue
            outputs = len({d[0] for d in diffs if d[2] == "output"})
            print("%s frame %d: %d runs%s" % (path, k, runs, ": %d with different output, %d with different inputs"
                                              % (outputs, len({d[0] for d in diffs if d[2] == "input"}))
                                              if ours else ""))
            per_entry = {}
            for d in diffs:
                per_entry.setdefault((d[2], d[1]), set()).add(d[0])
            for (kind, entry), ks in sorted(per_entry.items()):
                print("    %s differs in %d runs of %s" % (kind, len(ks), entry))
            for d in sorted(diffs, key=lambda d: d[2] != "output")[:40]:
                print("    run %d %s %s: %s" % d)
            bad += bool(outputs)
    findings.add_startup(retail, ours)
    findings.add_static("retail", retail)
    if ours:
        findings.add_static("ours", ours)
    lines, failures = findings.report()
    print("\n".join(lines))
    if args.coverage:
        for prog in (retail, ours) if ours else (retail,):
            for image, (done, reach, missed) in coverage(prog).items():
                print("coverage %s %s: %d of %d reachable pairs executed%s" % (
                    prog.title, image, done, reach, "; not: " + " ".join(missed) if missed else ""))
    return 1 if bad or (ours and failures) else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("roundtrip", help="decode and re-encode every pair of retail's .vutext")
    p.add_argument("--version", default="us")
    p = sub.add_parser("disasm", help="retail's .vutext as source (build/ only)")
    p.add_argument("--version", default="us")
    p.add_argument("-o", "--output", default=None)
    p = sub.add_parser("asm", help="assemble a source")
    p.add_argument("source")
    p.add_argument("-o", "--output", required=True)
    p.add_argument("--version", default="us", help="the version built for (sets VERSION_<KEY>)")
    p.add_argument("-D", dest="defines", action="append", default=[], metavar="NAME=EXPR",
                   help="set a symbol before the first line")
    p.add_argument("--gas", help="also write a GNU as source of the section and its symbols")
    p.add_argument("--symbols", help="also write the symbols (name, value, kind)")
    p = sub.add_parser("scenarios", help="run retail's programs on the scenarios' inputs (and ours, compared)")
    p.add_argument("--source", help="also run the section source's programs (src/clean/vu/section.vsm) and "
                   "compare each run with retail's")
    p.add_argument("--version", default="us")
    p.add_argument("-D", dest="defines", action="append", default=[], metavar="NAME=EXPR",
                   help="with --source: set a symbol before the first line")
    p.add_argument("--only", action="append", metavar="NAME", help="run only this scenario")
    p.add_argument("--variants", action="store_true",
                   help="with --source: compare again under each variant of the model's unestablished details")
    p.add_argument("--coverage", action="store_true",
                   help="list the pairs reachable from the entries that no scenario executed")
    p = sub.add_parser("replay", help="run the frames of PCSX2 savestates on retail's programs (and ours, compared)")
    p.add_argument("states", nargs="+", metavar="STATE.p2s")
    p.add_argument("--source", help="also run the section source's programs and compare each run with retail's")
    p.add_argument("--version", default="us")
    p.add_argument("-D", dest="defines", action="append", default=[], metavar="NAME=EXPR",
                   help="with --source: set a symbol before the first line")
    p.add_argument("--frame", type=int, choices=(0, 1), help="only this frame of each state")
    p.add_argument("--coverage", action="store_true",
                   help="list the pairs reachable from the entries that no frame executed")
    p = sub.add_parser("analyze", help="what the code reached from each entry reads, writes and kicks")
    p.add_argument("--version", default="us")
    args = ap.parse_args(argv)

    if args.cmd == "roundtrip":
        pairs, failures = roundtrip(args.version)
        for f in failures:
            print(f)
        print("%d pairs, %d failures" % (pairs, len(failures)))
        return 1 if failures else 0
    if args.cmd == "disasm":
        _, data = read_section(args.version)
        out = Path(args.output or ROOT / "build" / args.version / "vu" / "vutext.vsm")
        if ROOT / "build" not in out.resolve().parents:
            print("the disassembly of retail's microcode goes under build/ only", file=sys.stderr)
            return 1
        out.parent.mkdir(parents=True, exist_ok=True)
        entries = list(entry_symbols()) + list(ENTRIES_VU0)
        out.write_text(disassemble_section(data, entries), encoding="utf-8")
        print(out)
        return 0
    if args.cmd == "asm":
        src = Path(args.source)
        try:
            a = assemble(src.read_text(encoding="utf-8"), str(src), _defines(args))
        except AsmError as e:
            print(e, file=sys.stderr)
            return 1
        Path(args.output).write_bytes(bytes(a.section))
        if args.gas:
            Path(args.gas).write_text(a.gas(), encoding="utf-8")
        if args.symbols:
            rows = ["%s\t%s\t%s" % (n, repr(v) if isinstance(v, float) else "0x%x" % v,
                                    "section" if n in a.section_labels else "absolute")
                    for n, v in sorted(a.symbols.items())]
            Path(args.symbols).write_text("\n".join(rows) + "\n", encoding="utf-8")
        return 0
    if args.cmd == "analyze":
        _, data = read_section(args.version)
        images = split_section(data)[1]
        names = entry_symbols()

        def fmt(table):
            return " ".join("%x.%s" % (a, dest_text(d)) for a, d in sorted(table.items())) or "-"

        for image, entries in ENTRY_IMAGES.items():
            unit, org, img = images[image]
            for e in entries:
                r = analyze_entry(img, org, e)
                print("%s 0x%04x %s: %d pairs, calls %s, %d XGKICKs" % (
                    image, e, ENTRIES_VU0.get(e, "") if unit == "vu0" else (
                        "startup" if image == "vu1_init" else names.get(e, "")),
                    len(r.pairs), " ".join("0x%x" % c for c in sorted(r.calls)) or "-", r.kicks))
                print("    fixed reads %s; writes %s" % (fmt(r.fixed_reads), fmt(r.fixed_writes)))
                print("    TOP+ reads %s; writes %s" % (fmt(r.top_reads), fmt(r.top_writes)))
        return 0
    if args.cmd == "scenarios":
        return scenarios_command(args)
    if args.cmd == "replay":
        return replay_command(args)
    return 0


if __name__ == "__main__":
    sys.exit(main())
