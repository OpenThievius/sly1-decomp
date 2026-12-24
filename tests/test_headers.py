# SPDX-License-Identifier: CC0-1.0
"""Unit tests for tools/headers.py: the parser of declarations and definitions, and the
committed headers of include/functions/."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import headers  # noqa: E402

SOURCE = '''#include "common.h"
s32 Declared(Foo* a, s32 b);
extern "C" {
void InBlock(void);
}
static s32 Hidden(s32 x) { return x; }
void OneLine(s32 v, u32 w) { if (v == 0xFFFF && w); }
Bar* Defined(Foo* self,
             s32 n)
{
    return 0;
}
'''


class ItemsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.NamedTemporaryFile("w", suffix=".cpp", delete=False)
        self.tmp.write(SOURCE)
        self.tmp.close()
        self.items = {i[1]: i for i in headers.items(Path(self.tmp.name))}

    def tearDown(self):
        Path(self.tmp.name).unlink()

    def test_declarations_and_definitions(self):
        self.assertEqual(self.items["Declared"][0], "decl")
        self.assertEqual(self.items["Defined"][0], "def")
        self.assertEqual(self.items["Defined"][2], "Bar* Defined(Foo* self, s32 n)")
        self.assertNotIn("Hidden", self.items)

    def test_a_one_line_body_is_not_part_of_the_signature(self):
        self.assertEqual(self.items["OneLine"][2], "void OneLine(s32 v, u32 w)")

    def test_c_linkage_inside_a_block(self):
        self.assertTrue(self.items["InBlock"][5])
        self.assertFalse(self.items["Declared"][5])

    def test_types_and_returns(self):
        self.assertEqual(headers.type_names("Bar* Defined(Foo* self, s32 n)", "Defined"), ["Bar", "Foo"])
        self.assertEqual(headers.returns("Bar* Defined(Foo* self, s32 n)"), "Bar*")


class VersionPrototypeTest(unittest.TestCase):
    def test_what_pal_defines_differently_is_declared_under_its_macro(self):
        text = ('#include "common.h"\n'
                "s32 Echo(s32 a) { return a; }\n"
                "#ifdef VERSION_EU\n"
                "void PrintText(u8* text)\n{\n}\n"
                "#else\n"
                "void PrintText(const char* s)\n{\n}\n"
                "#endif\n"
                "#ifdef VERSION_EU\n"
                "void ReadPalChar(Reader* reader)\n{\n}\n"
                "#endif\n")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "unit.cpp"
            src.write_text(text)
            with mock.patch.object(headers, "sources", return_value=[src]):
                defs, own, where = headers.definitions()
            self.assertEqual(defs, {src: [("Echo", "s32 Echo(s32 a)", False),
                                          ("PrintText", "void PrintText(const char* s)", False)]})
            mine = [("ReadPalChar", "void ReadPalChar(Reader* reader)", False)]
            other = {"PrintText": ("PrintText", "void PrintText(u8* text)", False)}
            self.assertEqual(own, {src: {"eu": (mine, other)}})
            header = headers.header_text(headers.ROOT / "src" / "game" / "unit.cpp", defs[src], set(), set(),
                                         [("eu", mine, other, {("struct", "Reader")}, set())])
        self.assertIn("#ifdef VERSION_EU\nstruct Reader;\n#endif\n\ns32 Echo(s32 a);\n"
                      "#ifdef VERSION_EU\nvoid PrintText(u8* text);\n#else\n"
                      "void PrintText(const char* s);\n#endif\n\n"
                      "#ifdef VERSION_EU\nvoid ReadPalChar(Reader* reader);\n#endif\n", header)

    def test_a_parameter_name_alone_is_no_other_signature(self):
        self.assertEqual(headers.shape("f32 F(Font* self, const char* s = 0)"), headers.shape("f32 F(Font*, const char* text)"))
        self.assertEqual(headers.shape("s32 F(void)"), headers.shape("s32 F()"))
        self.assertNotEqual(headers.shape("f32 F(Font* self, const char* s)"), headers.shape("f32 F(Font* self, const u8* s)"))
        self.assertNotEqual(headers.shape("u32 F(const u16* s)"), headers.shape("s32 F(const u16* s)"))


class DataItemsTest(unittest.TestCase):
    def test_a_global_is_declared_by_its_type_whatever_initializes_it(self):
        text = ('#include "common.h"\n'
                "s32 g_plain = 3;\n"
                "GsColor g_built(0x2F, 0x72, 0x3E, 0x80);\n"
                "void (*g_function)(s32 a);\n"
                "u8 g_sized[sizeof(GsColor)];\n"
                "s32 g_first, g_second;\n"
                "static GsColor g_hidden(1, 2, 3, 4);\n")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "unit.cpp"
            src.write_text(text)
            headers.LEFT.clear()
            self.assertEqual(headers.data_items(src), [
                ("g_plain", "s32 g_plain"), ("g_built", "GsColor g_built"),
                ("g_function", "void (*g_function)(s32 a)"), ("g_sized", "u8 g_sized[sizeof(GsColor)]")])
            self.assertEqual(list(headers.LEFT), ["g_second"])


class CommittedHeadersTest(unittest.TestCase):
    def test_the_headers_agree_with_the_definitions(self):
        texts, exported = headers.generate()
        self.assertEqual([p.name for p in headers.stale(texts)], [], "run python3 tools/headers.py write")
        self.assertEqual(headers.redeclared(exported), [], "include the header of include/functions/ instead")

    def test_a_header_no_source_generates_is_stale(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(headers, "OUT", Path(tmp)):
            kept, left = Path(tmp) / "kept.h", Path(tmp) / "left.h"
            kept.write_text("x")
            left.write_text("y")
            self.assertEqual(headers.stale({kept: "x"}), [left])


if __name__ == "__main__":
    unittest.main()
