# SPDX-License-Identifier: CC0-1.0
"""Tests of tools/vu.py: the encodings against GNU as, the assembler and the packet writer. The
simulator and retail's microcode are the matching build's (matching/tests/test_vu_retail.py)."""

import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import vu  # noqa: E402

GAS = shutil.which("mips-linux-gnu-as")
OBJDUMP = shutil.which("mips-linux-gnu-objdump")

# Operands for each operand kind: ours, and GNU as's for the VU0 macro form.
OPERANDS = {
    "fd": ("vf1", "$vf1"), "fs": ("vf2", "$vf2"), "ft": ("vf3", "$vf3"),
    "id": ("vi1", "$vi1"), "is": ("vi2", "$vi2"), "it": ("vi3", "$vi3"),
    "fs.f": ("vf2.w", "$vf2w"), "ft.f": ("vf3.y", "$vf3y"),
    "imm5": ("-7", "-7"), "(is++)": ("(vi2++)", "($vi2++)"), "(it++)": ("(vi3++)", "($vi3++)"),
    "(--is)": ("(--vi2)", "(--$vi2)"), "(--it)": ("(--vi3)", "(--$vi3)"), "(is)": ("(vi2)", "($vi2)"),
    "acc": ("acc", "$ACC"), "q": ("q", "$Q"), "i": ("i", "$I"), "r": ("r", "$R"),
    "off(is)": ("-3(vi2)", None), "off(it)": ("5(vi3)", None), "imm15": ("0x7123", None),
    "imm12": ("0xabc", None), "imm24": ("0xfedcba", None), "tgt": ("16", None), "vi1": ("vi1", None),
    "p": ("p", None),
}
# The lower instructions the VU shares with the EE's COP2 macro instructions.
SHARED_LOWER = {n for n, _ in vu.LOWER_ALU.values()} | {
    n for idx, (n, _) in vu.LOWER_SPECIAL.items() if idx <= 0x43}


def sample(name, ops, unit):
    dest = ""
    if name in (vu.UPPER_DEST if unit == "upper" else vu.LOWER_DEST):
        dest = ".x" if name in ("ilwr", "iswr", "ilw", "isw") else (".xyz" if name in ("clipw", "opmula", "opmsub") else ".xyzw")
    ours = name + dest + (" " + ", ".join(OPERANDS[k][0] for k in ops) if ops else "")
    gnu = "v" + name + dest + (" " + ",".join(OPERANDS[k][1] or "" for k in ops) if ops else "")
    return ours, gnu


class EncodingsAgainstGnuAs(unittest.TestCase):
    """Every upper instruction and every shared lower one encodes as GNU as encodes the VU0
    macro instruction (bits 0-24; the micro form puts its own bits above them)."""

    @unittest.skipUnless(GAS and OBJDUMP, "needs mips-linux-gnu-as and objdump")
    def test_shared_encodings(self):
        cases = []
        for table in (vu.UPPER, vu.UPPER_SPECIAL):
            for name, ops in table.values():
                cases.append(("upper",) + sample(name, ops, "upper"))
        for table in (vu.LOWER_ALU, vu.LOWER_SPECIAL):
            for name, ops in table.values():
                if name in SHARED_LOWER:
                    cases.append(("lower",) + sample(name, ops, "lower"))
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "t.s"
            src.write_text(".set noreorder\n" + "\n".join(g for _, _, g in cases) + "\n")
            obj = Path(tmp) / "t.o"
            subprocess.run([GAS, "-march=r5900", "-o", str(obj), str(src)], check=True)
            text = subprocess.run([OBJDUMP, "-d", str(obj)], check=True, capture_output=True,
                                  text=True).stdout
        words = [int(l.split("\t")[1].strip(), 16) for l in text.splitlines()
                 if l.startswith(" ") and ":\t" in l]
        self.assertEqual(len(words), len(cases))
        for (unit, ours, gnu), macro in zip(cases, words):
            word, _ = vu.parse_insn(ours, unit, {}, 0)
            if unit == "lower":
                self.assertEqual(word & 0xFE000000, 0x80000000, ours)
            swapped = (macro & ~0x1FF800) | ((macro >> 5) & 0xF800) | ((macro << 5) & 0x1F0000)
            if ours.startswith(("adda.", "msuba.")) and word & 0x01FFFFFF == swapped & 0x01FFFFFF:
                # GNU as puts vadda's and vmsuba's two sources in each other's field; their
                # sum and product do not depend on the order.
                continue
            self.assertEqual(word & 0x01FFFFFF, macro & 0x01FFFFFF, "%s / %s" % (ours, gnu))


class Assembler(unittest.TestCase):
    def test_every_instruction_round_trips(self):
        for unit, tables in (("upper", (vu.UPPER, vu.UPPER_SPECIAL)),
                             ("lower", (vu.LOWER, vu.LOWER_ALU, vu.LOWER_SPECIAL))):
            for table in tables:
                for name, ops in table.values():
                    text, _ = sample(name, ops, unit)
                    word, _ = vu.parse_insn(text, unit, {}, 8)
                    dec = vu.decode_upper(word) if unit == "upper" else vu.decode_lower(word)
                    self.assertIsNotNone(dec, text)
                    again, _ = vu.parse_insn(vu.format_insn(dec, None, 8), unit, {}, 8)
                    self.assertEqual(again, word, text)

    def test_labels_flags_loi_and_mpg_packets(self):
        src = "\n".join([
            ".vu1", ".micro p, 0x100",
            "start:  addx.xyzw vf1, vf2, vf3 | iaddiu vi1, vi0, count",
            "loop:   nop                    | ibne vi1, vi0, loop",
            "        nop[e]                 | loi 1.5",
            "        | iaddi vi1, vi1, -1",
            ".align 0x40",
            ".endmicro", "count = 3", ".global chain, start",
            "chain:", ".dma cnt", ".mpg p", ".vif mscal start", ".align 16", ".dma end", ".align 16",
            ".enddma"])
        a = vu.assemble(src)
        img = a.images["p"].data
        self.assertEqual(len(img), 0x40)
        lo, up = struct.unpack_from("<II", img, 8)
        self.assertEqual(vu.decode_lower(lo).args[2], -1)  # a branch to itself
        lo, up = struct.unpack_from("<II", img, 16)
        self.assertEqual(up, vu.NOP_UPPER | 1 << 30 | 1 << 31)
        self.assertEqual(lo, vu.f32_bits(1.5))
        sec = bytes(a.section)
        self.assertEqual(struct.unpack_from("<II", sec, 0), (0x10000000 | 5, 0))  # 64+16 bytes
        self.assertEqual(struct.unpack_from("<II", sec, 8), (0, 0x4A080020))  # nop; MPG 8 @0x100
        self.assertEqual(struct.unpack_from("<I", sec, 16 + 64)[0], 0x14000020)  # MSCAL 0x100
        self.assertIn("\t.set start, 0x100", a.gas())

    def test_long_images_split_into_256_pair_chunks(self):
        image = bytes(8 * 300)
        out = vu.mpg_packets(image, 0, 8)
        self.assertEqual(struct.unpack_from("<II", out, 0), (0, 0x4A000000))  # 256 pairs
        self.assertEqual(struct.unpack_from("<II", out, 8 + 2048), (0, 0x4A2C0100))  # 44 at 0x800
        self.assertEqual(len(out), 16 + 300 * 8)

    def test_errors(self):
        for bad in ("add vf1, vf2, vf3", "addx.xyzw vf1, vf2", "lq.xyzw vf1, vi2", "nop | add.x vf1, vf1, vf1",
                    "nop[x]"):
            with self.assertRaises(vu.AsmError, msg=bad):
                vu.assemble(".micro p\n%s\n.endmicro" % bad)

    def _micro(self, body, unit=".vu1"):
        return vu.assemble("%s\n.micro p\n%s\n.endmicro\n" % (unit, body))

    def test_or_in_expressions_and_pairs(self):
        asm = vu.assemble("A = 1 | 2\n.micro p\nnop | iaddiu vi1, vi0, (A|4)\n"
                          "iaddiu vi2, vi0, (1|2)\n.endmicro\n")
        self.assertEqual(asm.symbols["A"], 3)
        same = vu.assemble(".micro p\nnop | iaddiu vi1, vi0, 7\nnop | iaddiu vi2, vi0, 3\n.endmicro\n")
        self.assertEqual(asm.images["p"].data, same.images["p"].data)

    def test_double_slash_is_neither_a_comment_nor_an_operator(self):
        for line in ("nop | iaddiu vi1, vi0, 7//2", "nop | iaddiu vi1, vi0, 7 // 2", "// note"):
            with self.assertRaises(vu.AsmError, msg=line):
                self._micro(line)
        self._micro("nop | iaddiu vi1, vi0, 7 ; a comment")

    def test_align_in_an_image(self):
        for bad in ("0", "12", "-8"):
            with self.assertRaises(vu.AsmError, msg=bad):
                self._micro("nop | nop\n.align %s" % bad)
        with self.assertRaises(vu.AsmError):
            vu.assemble(".align 0\n")
        self.assertEqual(self._micro("nop | nop\n.align 32\nx: nop | nop").symbols["x"], 32)

    def test_org_and_align_past_micro_memory(self):
        for body in (".org 0x1008", ".org 0xff8\n.align 0x2000"):
            with self.assertRaises(vu.AsmError, msg=body):
                self._micro(body, ".vu0")
        self._micro(".org 0x1000", ".vu0")

    def test_vif_fields_are_range_checked(self):
        for bad in ("base 0x12345", "base 0, 0x100", "itop -1", "mscal 0x80000"):
            with self.assertRaises(vu.AsmError, msg=bad):
                vu.assemble(".vif %s\n" % bad)
        self.assertEqual(vu.vif_code("base", 0xFFFF, 0xFF), 0x03FFFFFF)
        # DIRECT's 65536 quadwords and MPG's 256 pairs are both written as 0.
        self.assertEqual(vu.vif_code("direct", 0x10000), 0x50000000)
        self.assertEqual(vu.vif_code("mpg", 0, 256), 0x4A000000)

    def test_included_fragment_takes_the_versions_constant(self):
        # The section source picks a float per version; a fragment it includes loads it with loi.
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, "part.vsm").write_text("entry: nop | loi GUARD\nnop[e] | nop\nnop | nop\n")
            src = Path(tmp, "section.vsm")
            src.write_text(".if VERSION_EU\nGUARD = 15.8\n.else\nGUARD = 18.1\n.endif\n"
                           ".micro p\n.include \"part.vsm\"\n.endmicro\n.global entry\n")
            for key, value in (("us", 18.1), ("eu", 15.8)):
                a = vu.assemble(src.read_text(), str(src), vu.version_defines(key))
                lower, upper = struct.unpack_from("<II", a.images["p"].data, 0)
                self.assertEqual((lower, upper >> 31), (vu.f32_bits(value), 1))
                self.assertIn("\t.set D_00000000, 0x0", a.gas(names={"entry": "D_00000000"}))

    def test_unbalanced_conditionals_and_float_offsets_fail(self):
        for bad in (".if 1\n.micro p\nnop\n.endmicro", ".else", ".micro p\nX = 1.5\nlq.x vf1, X(vi1)\n.endmicro"):
            with self.assertRaises(vu.AsmError, msg=bad):
                vu.assemble(bad)


if __name__ == "__main__":
    unittest.main()
