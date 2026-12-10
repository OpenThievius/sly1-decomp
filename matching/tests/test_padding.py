# SPDX-License-Identifier: CC0-1.0
"""Unit tests for matching/tools/padding.py's rule. They need no disc and no compiler."""

import sys
import unittest
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "tools"), str(Path(__file__).resolve().parents[2] / "tools")]
import padding  # noqa: E402
import progress  # noqa: E402


def image(nonzero=()):
    """read(address, size) of an image that is zero apart from the addresses given."""
    return lambda a, s: bytes(1 if a + i in nonzero else 0 for i in range(s))


class PaddingRuleTest(unittest.TestCase):
    SECTION = [(0x1000, 0x1100)]

    def test_zeros_up_to_the_next_sections_alignment_are_padding(self):
        objects = [(0x1000, 0x1014, 16, "a.cpp .data"), (0x1020, 0x1030, 16, "b.cpp .data")]
        self.assertEqual(padding.find(objects, self.SECTION, image()), [(0x1014, 12, 16, "b.cpp .data")])

    def test_a_gap_as_long_as_the_alignment_is_not(self):
        # 0x1018 is 8-aligned already: the linker would have put b there.
        objects = [(0x1000, 0x1018, 16, "a"), (0x1020, 0x1030, 8, "b")]
        self.assertEqual(padding.find(objects, self.SECTION, image()), [])

    def test_a_nonzero_byte_is_never_padding(self):
        objects = [(0x1000, 0x1014, 16, "a"), (0x1020, 0x1030, 16, "b")]
        self.assertEqual(padding.find(objects, self.SECTION, image({0x101F})), [])

    def test_nothing_before_an_object_whose_alignment_is_not_known(self):
        # The next object is not C (original data, or the rest of a section after an included
        # label): its alignment does not explain the gap.
        objects = [(0x1000, 0x1014, 16, "a"), (0x1020, 0x1030, None, "original data")]
        self.assertEqual(padding.find(objects, self.SECTION, image()), [])

    def test_nothing_across_sections(self):
        objects = [(0x1000, 0x10F4, 4, "a"), (0x1100, 0x1110, 16, "b")]
        self.assertEqual(padding.find(objects, self.SECTION + [(0x1100, 0x1200)], image()), [])

    def test_a_matching_section_of_a_file_only_pal_links_is_credited_with_its_alignment(self):
        import tempfile
        from unittest import mock
        import elf
        import version_src
        rows = [("D_eu_00251270", 0x251270, ".rodata", "x.c"), ("D_eu_00284638", 0x284638, ".data", "x.c")]
        status = {"D_eu_00251270": ("00251270", 76, "match", ""), "D_eu_00284638": ("00284638", 40, "differs", "")}

        class Obj:
            def __init__(self, data):
                pass

            def section(self, name):
                return {"align": 8}
        with tempfile.NamedTemporaryFile() as obj, \
                mock.patch.object(version_src, "only_rows", lambda key: rows), \
                mock.patch.object(version_src, "only_object", lambda path, key: Path(obj.name)), \
                mock.patch.object(elf, "Elf", Obj):
            credited = padding.only_credited("eu", status)
        self.assertEqual(credited, [(0x251270, 0x2512BC, 8, "x.c .rodata")])
        # the zeros after it up to the next file's 8-aligned section are padding
        objects = credited + [(0x2512C0, 0x2512D8, 8, "next")]
        self.assertEqual(padding.find(objects, [(0x251000, 0x252000)], image()), [(0x2512BC, 4, 8, "next")])

    def test_the_table_lies_between_credited_data(self):
        # Every committed run is zeros the rule allows, outside every C global and original data.
        rows = padding.read_table()
        self.assertTrue(rows)
        credited = progress.c_data("us") + progress.original_data("us")
        for addr, size in rows:
            self.assertFalse([a for a, s in credited if a < addr + size and addr < a + s and s])
        for line in padding.TABLE.read_text().splitlines()[1:]:
            addr, size, align, _before = line.split("\t")
            self.assertLess(int(size), int(align))
            self.assertEqual((int(addr, 16) + int(size)) % int(align), 0)

    def test_pal_table_lies_between_the_data_pal_credits(self):
        # PAL's runs are zeros the same rule allows, outside every global that matches PAL's
        # bytes and every original data row, each ending on its section's alignment.
        path = padding.table_path("eu")
        rows = padding.read_table(path)
        self.assertTrue(rows)
        credited = progress.c_data("eu") + progress.original_data("eu")
        for addr, size in rows:
            self.assertFalse([a for a, s in credited if a < addr + size and addr < a + s and s])
        for line in path.read_text().splitlines()[1:]:
            addr, size, align, _before = line.split("\t")
            self.assertLess(int(size), int(align))
            self.assertEqual((int(addr, 16) + int(size)) % int(align), 0)


if __name__ == "__main__":
    unittest.main()
