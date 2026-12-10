# SPDX-License-Identifier: CC0-1.0
"""Tests of tools/vu.py: the encodings against GNU as, the assembler, the packet writer and the
simulator's timing and float rules; with the disc's executable, retail's microcode."""

import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import vu  # noqa: E402
import versions  # noqa: E402

GAS = shutil.which("mips-linux-gnu-as")
OBJDUMP = shutil.which("mips-linux-gnu-objdump")
HAVE_US = (versions.BASEROM / "us" / versions.get("us")["boot"]["name"]).exists()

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


def run(lines, unit=1, setup=None):
    a = vu.assemble(".micro p\n" + "\n".join(lines) + "\n.endmicro")
    m = vu.VU(unit)
    m.load_micro(a.images["p"].data)
    if setup:
        setup(m)
    m.run(0)
    return m


class Simulator(unittest.TestCase):
    def test_branch_and_end_delay_slots(self):
        m = run(["| iaddiu vi1, vi0, 1",
                 "| b skip",
                 "| iaddiu vi2, vi0, 2",       # the delay slot runs
                 "| iaddiu vi3, vi0, 3",       # skipped
                 "skip: nop[e] | iaddiu vi4, vi0, 4",
                 "| iaddiu vi5, vi0, 5",       # the E bit's delay slot runs
                 "| iaddiu vi6, vi0, 6"])
        self.assertEqual(m.vi[1:7], [1, 2, 0, 4, 5, 0])

    def test_branch_right_after_a_vi_write_sees_the_old_value(self):
        # vi1 is 0 when the pair before the branch sets it: the branch is not taken; one pair
        # later it is.
        m = run(["| iaddiu vi1, vi0, 1",
                 "| ibne vi1, vi0, out",
                 "| nop",
                 "| iaddiu vi2, vi0, 2",
                 "| ibne vi1, vi0, out",
                 "| nop",
                 "| iaddiu vi3, vi0, 3",
                 "out: nop[e] | nop",
                 "| nop"])
        self.assertEqual(m.vi[2:4], [2, 0])
        self.assertEqual([h["kind"] for h in m.hazards], [vu.VU.BRANCH_OLD_VI])

    def test_write_to_a_kicked_packet_is_a_hazard(self):
        def setup(m):
            m.write_mem(0x10, vu.gif_tag(1, 0xE, 1))
        m = run(["| iaddiu vi1, vi0, 0x10",
                 "| xgkick vi1",
                 "| sq.xyzw vf0, 17(vi0)",
                 "nop[e] | nop", "| nop"], setup=setup)
        self.assertEqual([(h["kind"], h["addr"]) for h in m.hazards],
                         [("write to a kicked packet the GIF may still read", 0x11)])

    def test_rules_found_on_hardware(self):
        def kinds(lines, setup=None):
            return [h["kind"] for h in run(lines, setup=setup).hazards]
        # One pair writing vf2 from both halves; then work in the E-bit pair and the one after.
        self.assertEqual(kinds(["addw.x vf2, vf0, vf0 | move.y vf2, vf0",
                                "nop[e] | iaddiu vi1, vi0, 1", "| iaddiu vi2, vi0, 2"]),
                         [vu.VU.SAME_REGISTER, vu.VU.WORK_IN_E, vu.VU.WORK_AFTER_E])
        # A packet kicked 2 cycles after a store into it.
        def packet(m):
            m.write_mem(0x10, vu.gif_tag(1, 0xE, 1))
        self.assertEqual(kinds(["| iaddiu vi1, vi0, 0x10", "| sq.xyzw vf0, 17(vi0)", "| nop",
                                "| xgkick vi1", "nop[e] | nop", "| nop"], packet), [vu.VU.KICK_SOON])

    def test_values_from_power_on_registers_are_followed_to_a_kick(self):
        # vf5.w was never set: its product with vf0, stored and kicked, carries it; vf5.x, set,
        # stored alone, does not.
        def packet(m):
            m.write_mem(0x10, vu.gif_tag(1, 0xE, 1))

        def program(fields):
            return ["addw.x vf5, vf0, vf0 | iaddiu vi1, vi0, 0x10", "| nop", "| nop", "| nop",
                    "mul.%s vf6, vf5, vf0 | nop" % fields, "| nop", "| nop", "| nop",
                    "| sq.%s vf6, 17(vi0)" % fields, "| nop", "| nop", "| nop",
                    "| xgkick vi1", "nop[e] | nop", "| nop"]
        self.assertIn(vu.VU.POISON_KICK, [h["kind"] for h in run(program("xw"), setup=packet).hazards])
        self.assertNotIn(vu.VU.POISON_KICK, [h["kind"] for h in run(program("x"), setup=packet).hazards])

    def test_an_ee_write_clears_a_registers_power_on_value(self):
        # A program leaves vi3 computed from vi5, never set; the EE then sets vi3 (CTC2) and the
        # next program branches on it: no hazard.
        a = vu.assemble(".micro p\n| iadd vi3, vi5, vi0\nnop[e] | nop\n| nop\n"
                        "second: | nop\n| ibne vi3, vi0, second\n| nop\nnop[e] | nop\n| nop\n.endmicro")
        m = vu.VU(1)
        m.load_micro(a.images["p"].data)
        m.run(0)
        m.set_vi(3, 0)
        m.hazards = []
        m.run(a.symbols["second"])
        self.assertNotIn(vu.VU.POISON_CONTROL, [h["kind"] for h in m.hazards])

    def test_pair_reads_registers_before_either_writes(self):
        m = run(["addw.x vf1, vf0, vf0 | nop",
                 "nop | nop", "nop | nop", "nop | nop",
                 "add.x vf2, vf1, vf1 | move.x vf1, vf0",
                 "nop[e] | nop", "nop | nop"])
        self.assertEqual(m.get_vf(2)[0], 2.0)
        self.assertEqual(m.get_vf(1)[0], 0.0)

    def test_q_is_old_until_the_divide_finishes(self):
        def setup(m):
            m.set_vf(1, (6.0, 3.0, 0.0, 0.0))
            m.q = vu.f32_bits(5.0)
        m = run(["nop | div q, vf1.x, vf1.y",
                 "addq.x vf2, vf0, q | nop",      # Q still 5
                 "nop | waitq",
                 "addq.x vf3, vf0, q | nop",      # Q is 2
                 "nop[e] | nop", "nop | nop"], setup=setup)
        self.assertEqual(m.get_vf(2)[0], 5.0)
        self.assertEqual(m.get_vf(3)[0], 2.0)

    def test_mac_flags_arrive_four_cycles_later(self):
        def setup(m):
            m.set_vf(1, (-1.0, 0.0, 0.0, 0.0))
        m = run(["| iaddiu vi5, vi0, 0x80",
                 "add.x vf2, vf1, vf0 | nop",
                 "nop | fmand vi1, vi5",          # 1 cycle later: not yet
                 "nop | nop", "nop | nop",
                 "nop | fmand vi2, vi5",          # 4 cycles later: Sx
                 "nop[e] | nop", "nop | nop"], setup=setup)
        self.assertEqual((m.vi[1], m.vi[2]), (0, 0x80))

    def test_clip_flags_shift_in(self):
        def setup(m):
            m.set_vf(1, (2.0, -2.0, 0.5, 1.0))
        m = run(["clipw.xyz vf1, vf1 | nop", "clipw.xyz vf0, vf0 | nop",
                 "nop | nop", "nop | nop", "nop | nop",
                 "nop | fcget vi1", "nop[e] | nop", "nop | nop"], setup=setup)
        self.assertEqual(m.vi[1], (0b001001 << 6) & 0xFFF)

    def test_floats_clamp_and_flush(self):
        def setup(m):
            m.set_vf_bits(1, [0x7F7FFFFF, 0x00400000, 0x7F800000, 0x00800000])
        m = run(["add.xyzw vf2, vf1, vf1 | nop", "nop[e] | nop", "nop | nop"], setup=setup)
        self.assertEqual(m.vf[2], [0x7FFFFFFF, 0, 0x7FFFFFFF, 0x01000000])

    def test_registers_zero_and_one_are_fixed(self):
        m = run(["addw.xyzw vf0, vf0, vf0 | iaddiu vi0, vi0, 5", "nop[e] | nop", "nop | nop"])
        self.assertEqual(m.vf[0], [0, 0, 0, 0x3F800000])
        self.assertEqual(m.vi[0], 0)

    def test_xgkick_records_the_packet(self):
        def setup(m):
            m.write_mem(0x10, vu.gif_tag(2, 0x5, 1, eop=0) + bytes(32) + vu.gif_tag(1, 0xE, 1) + bytes(16))
        m = run(["| iaddiu vi1, vi0, 0x10", "nop[e] | xgkick vi1", "nop | nop"], setup=setup)
        self.assertEqual(len(m.kicks), 1)
        self.assertEqual(len(m.kicks[0].data), 16 * 5)
        self.assertEqual([t["nloop"] for t in m.kicks[0].tags], [2, 1])

    def test_vif_unpack_with_skipping_and_double_buffering(self):
        m = vu.VU(1)
        vif = vu.Vif(m)
        P = vu.VifPacket().base_offset(0x40, 0).stcycl(3, 1)
        P.v4f(2, [(1.0, 2.0, 3.0, 4.0), (5.0, 6.0, 7.0, 8.0)])
        vif.feed(P.bytes())
        self.assertEqual(struct.unpack_from("<4f", m.mem, 0x42 * 16), (1.0, 2.0, 3.0, 4.0))
        self.assertEqual(struct.unpack_from("<4f", m.mem, 0x45 * 16), (5.0, 6.0, 7.0, 8.0))

    def test_vif_masked_unpack_fills_missing_fields_from_row(self):
        # The game's two masks: V3 elements with w from ROW, V2 elements with z and w from ROW.
        m = vu.VU(1)
        vif = vu.Vif(m)
        data = (struct.pack("<I4I", vu.vif_code("strow"), 10, 20, 30, 40)
                + struct.pack("<II", vu.vif_code("stmask"), 0x40404040)
                + struct.pack("<I6I", ((0x60 | 0x10 | 0x8) << 24) | (2 << 16) | 0x10, 1, 2, 3, 4, 5, 6)
                + struct.pack("<II", vu.vif_code("stmask"), 0x50505050)
                + struct.pack("<I2I", ((0x60 | 0x10 | 0x4) << 24) | (1 << 16) | 0x12, 7, 8))
        vif.feed(data)
        self.assertEqual(struct.unpack_from("<12I", m.mem, 0x10 * 16), (1, 2, 3, 40, 4, 5, 6, 40, 7, 8, 30, 40))


@unittest.skipUnless(HAVE_US, "needs baserom/us")
class Retail(unittest.TestCase):
    def test_every_pair_round_trips(self):
        for version in ("us", "eu"):
            if not (versions.BASEROM / version / versions.get(version)["boot"]["name"]).exists():
                continue
            pairs, failures = vu.roundtrip(version)
            self.assertEqual(pairs, 2702)
            self.assertEqual(failures, [])

    def test_every_entry_runs_to_its_end(self):
        entries = set()
        for name, runs in vu.run_scenarios():
            self.assertNotIsInstance(runs, Exception, name)
            entries |= {("vu0" if "VU0" in name else "vu1", r.entry) for r in runs}
        vu1 = {a for a in vu.entry_symbols()}
        self.assertTrue(vu1 <= {e for u, e in entries if u == "vu1"})
        self.assertTrue({0x10, 0x60, 0x168} <= {e for u, e in entries if u == "vu0"})


if __name__ == "__main__":
    unittest.main()
