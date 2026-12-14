# SPDX-License-Identifier: CC0-1.0
"""Unit tests for the matching tools' search for a definition: either name finds it."""
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "tools"), str(Path(__file__).resolve().parents[2] / "tools")]
import layout_tables  # noqa: E402
import symbols  # noqa: E402
import todo  # noqa: E402
import version_units  # noqa: E402

PAIRS = [("func_0016F588", "RegisterButtonCodes"), ("func_0016F188", "AdvanceButtonCodes"),
         ("D_00262DFC", "g_buttonCodes")]


def table():
    return symbols.Symbols(PAIRS)


class DefinitionTest(unittest.TestCase):
    def test_the_tools_find_a_definition_under_either_name(self):
        text = ("void RegisterButtonCodes();\n\nvoid RegisterButtonCodes()\n{\n    AdvanceButtonCodes();\n}\n\n"
                "void func_0016F188()\n{\n}\n")
        with mock.patch.object(symbols, "load", return_value=table()):
            self.assertEqual([m.group(1) for m in version_units.definitions(text)], ["func_0016F588", "func_0016F188"])
            for name in ("RegisterButtonCodes", "func_0016F588"):
                start, end = version_units.definition_span(text, name)
                self.assertTrue(text[start:end].startswith("void RegisterButtonCodes()\n{"), name)
                self.assertTrue(text[start:end].endswith("}"))
            start, end = version_units.definition_span(text, "AdvanceButtonCodes")
            self.assertEqual(text[start:end], "void func_0016F188()\n{\n}")
            with self.assertRaises(version_units.VersionSourceError):
                version_units.definition_span(text, "func_00100000")

    def test_a_struct_line_is_a_definition_only_with_an_address_name_in_it(self):
        text = "struct Obj* RegisterButtonCodes(struct Size* n)\n{\n}\n\nstruct Obj Make(int a)\n{\n}\n"
        with mock.patch.object(symbols, "load", return_value=table()):
            self.assertEqual([m.group(1) for m in version_units.definitions(text)], ["func_0016F588"])

    def test_a_class_member_is_found_by_the_symbol_the_compiler_gives_it(self):
        text = ("class Font : public FontBase {\n    f32 Width(s32 c);\n};\n\n"
                "void FontBase::Begin(Vec4U* clip)\n{\n}\n\n"
                "f32 Font::Width(s32 c)\n{\n    return 0.0f;\n}\n\n"
                "TextReader::TextReader(char* text, Font* font) : start(text)\n{\n    Rewind(this);\n}\n")
        rows = {"Width__4Fonti": "func_0015CA60", "Begin__8FontBaseP5Vec4U": "func_0015C2E8",
                "__10TextReaderPcP4Font": "func_0015DB28"}
        with mock.patch.object(symbols, "load", return_value=table()), \
                mock.patch.object(layout_tables, "generated_functions", return_value=rows):
            span = lambda name: text[slice(*version_units.definition_span(text, name))]
            self.assertEqual(span("func_0015CA60"), "f32 Font::Width(s32 c)\n{\n    return 0.0f;\n}")
            self.assertEqual(span("func_0015C2E8"), "void FontBase::Begin(Vec4U* clip)\n{\n}")
            self.assertTrue(span("func_0015DB28").startswith("TextReader::TextReader(char* text"))
            with self.assertRaises(version_units.VersionSourceError):
                version_units.definition_span(text, "func_00100000")


if __name__ == "__main__":
    unittest.main()
