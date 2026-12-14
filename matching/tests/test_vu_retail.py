# SPDX-License-Identifier: CC0-1.0
"""Tests of matching/tools/vu_retail.py: the simulator's timing and float rules and the packet
writer; with your disc's executable, retail's microcode (every instruction pair round-trips through
the assembler, and every entry runs to its end)."""

import struct
import sys
import unittest
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "tools"), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import vu_retail as vu  # noqa: E402  (the simulator, with the assembler of tools/vu.py it builds on)

HAVE_US = paths.boot_path("us").exists()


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


@unittest.skipUnless(HAVE_US, "needs matching/baserom/us")
class Retail(unittest.TestCase):
    def test_every_pair_round_trips(self):
        for version in ("us", "eu"):
            if not paths.boot_path(version).exists():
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
