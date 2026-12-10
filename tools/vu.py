# SPDX-License-Identifier: CC0-1.0
"""The VU microcode assembler: the instruction set, an assembler for our own source syntax and a
VIF/DMA packet writer for the `.vutext` section, which the build assembles from src/vu/
(docs/VU_MICROCODE.md).

    python3 tools/vu.py asm SOURCE.vsm -o OUT.bin [--version us] [-D NAME=EXPR] [--gas OUT.s]
                                                  [--symbols OUT.sym]

The matching build's vu_retail.py builds on it: a disassembler of retail's section and a
simulator of VU0 and VU1 that runs retail's microprograms and ours side by side.

Everything here is derived from public sources and from retail's own bytes (docs/VU_MICROCODE.md,
"Where the encodings come from"): the encodings the VU shares with the EE's VU0 macro
instructions are the ones GNU as (-march=r5900) emits for those (tests/test_vu.py checks every one
against it when the assembler is installed); the flag bits and the pipeline latencies are
ps2tek's; the rest of the lower instructions' encodings were read from retail's microcode, whose
every pair decodes and re-encodes to its own 64 bits.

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
with `;`; `//` is an error anywhere, neither a comment nor an operator. Vector registers are
vf0..vf31, integer registers vi0..vi15; a field of a vector register is written vf3.x.
Immediates are expressions over numbers and symbols (+ - * / % << >> & | ^ ~, parentheses; `/`
divides integers toward minus infinity). A pair is split at its first `|` outside parentheses,
so an OR in an instruction's operand goes in parentheses (`iaddiu vi1, vi0, (1|2)`);
`NAME = EXPR` needs none. A label's value is its byte address in micro memory, and a branch or
`bal` takes a label. Directives:

    .vu0 / .vu1                 which unit the next .micro block is for (micro memory size)
    .micro NAME [, ORG]         start an image of micro memory, at byte address ORG (default 0)
    .endmicro
    .org EXPR / .align EXPR     inside an image: move to a byte address / to a multiple of 8
                                bytes or more (with nop pairs)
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
    .align EXPR                 zeros up to a multiple of EXPR (a positive number)
    .word EXPR, ...             32-bit words
"""

import argparse
import ast
import struct
import sys
from pathlib import Path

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
    """The line without its comment (from `;`). `//` is refused wherever it stands: it is no
    comment here, and no operator either, so `7 // 2` can be read neither as 7 nor as 3."""
    i = line.find(";")
    if i >= 0:
        line = line[:i]
    if "//" in line:
        raise AsmError("`//` is not a comment (comments start with `;`) and not an operator")
    return line.strip()


def _split_pair(text):
    """(upper, lower) at the first `|` outside parentheses, or None when there is none."""
    depth = 0
    for i, c in enumerate(text):
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c == "|" and depth == 0:
            return text[:i].strip(), text[i + 1:].strip()
    return None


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
    pair = _split_pair(text)
    if pair is not None:
        ut, lt = pair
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
    if cmd in ("direct", "directhl") and imm == 0x10000:
        imm = 0  # DIRECT's IMMEDIATE 0 sends 65536 quadwords
    if not 0 <= imm <= 0xFFFF:
        raise AsmError("VIF %s: immediate 0x%x out of 0..0xffff" % (cmd, imm))
    if cmd == "mpg" and num == 256:
        num = 0  # MPG's NUM 0 uploads 256 pairs
    if not 0 <= num <= 0xFF:
        raise AsmError("VIF %s: NUM 0x%x out of 0..0xff" % (cmd, num))
    return (VIF_CODES[cmd] << 24) | ((num & 0xFF) << 16) | (imm & 0xFFFF) | (irq << 31)


def _align_to(value, arg, symbols, step=1):
    """`value` rounded up to a multiple of `.align arg`, which must be a positive multiple of
    `step`."""
    a = evaluate(arg, symbols)
    if a <= 0 or a % step:
        raise AsmError(".align %d: must be a positive multiple of %d" % (a, step))
    return -(-value // a) * a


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
        try:
            yield (filename, n), _strip_comment(line)
        except AsmError as e:
            raise _LocatedError("%s:%d: %s" % (filename, n, e))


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
        if "=" in text and not text.startswith("."):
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
                    to = _align_to(image.end, arg, asm.symbols, 8)
                    image.lines.append((n, image.end, ".fill %d" % ((to - image.end) // 8)))
                    image.end = to
                elif image is not None:
                    fail(n, "directive %s not allowed in a .micro block" % d)
                else:
                    section_items.append((n, d, arg))
            except AsmError as e:
                fail(n, str(e))
            if image is not None and image.end > MICRO_SIZE[image.unit]:
                fail(n, "image %s overflows %s micro memory" % (image.name, image.unit))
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
            try:
                offset = _align_to(offset, arg, asm.symbols)
            except AsmError as e:
                fail(n, str(e))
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
                out += bytes(_align_to(len(out), arg, asm.symbols) - len(out))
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
# The entries the EE starts
# --------------------------------------------------------------------------------------------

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


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("asm", help="assemble a source")
    p.add_argument("source")
    p.add_argument("-o", "--output", required=True)
    p.add_argument("--version", default="us", help="the version built for (sets VERSION_<KEY>)")
    p.add_argument("-D", dest="defines", action="append", default=[], metavar="NAME=EXPR",
                   help="set a symbol before the first line")
    p.add_argument("--gas", help="also write a GNU as source of the section and its symbols")
    p.add_argument("--symbols", help="also write the symbols (name, value, kind)")
    args = ap.parse_args(argv)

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


if __name__ == "__main__":
    sys.exit(main())
