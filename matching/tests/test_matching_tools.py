# SPDX-License-Identifier: CC0-1.0
"""Unit tests for the matching build's tools (matching/tools/). They need no disc and no compiler."""

import hashlib
import os
import re
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / "tools"), str(Path(__file__).resolve().parents[2] / "tools")]
import asm_func  # noqa: E402
import check  # noqa: E402
import classify_asm  # noqa: E402
import disc  # noqa: E402
import inventory  # noqa: E402
import layout_tables  # noqa: E402
import nonmatching  # noqa: E402
import paths  # noqa: E402
import permute  # noqa: E402
import permuter_compile  # noqa: E402
import permuter_setup  # noqa: E402
import progress  # noqa: E402
import rebuild  # noqa: E402
import todo  # noqa: E402
import version_src  # noqa: E402
import version_units  # noqa: E402
import versions  # noqa: E402

BOOT = b"\x7fELF" + bytes(range(256)) * 20


def record(name, lba, size, is_dir=False):
    ident = name.encode() if is_dir else (name + ";1").encode()
    if name in ("\x00", "\x01"):
        ident = name.encode()
    length = 33 + len(ident) + (len(ident) + 1) % 2
    rec = bytearray(length)
    rec[0] = length
    struct.pack_into("<I", rec, 2, lba)
    struct.pack_into(">I", rec, 6, lba)
    struct.pack_into("<I", rec, 10, size)
    struct.pack_into(">I", rec, 14, size)
    rec[25] = 2 if is_dir else 0
    rec[32] = len(ident)
    rec[33:33 + len(ident)] = ident
    return bytes(rec)


def make_iso(files):
    """A minimal ISO 9660 image: a root directory holding `files` ({name: bytes})."""
    sectors = {}
    lba = 19
    entries = [record("\x00", 18, 2048, True), record("\x01", 18, 2048, True)]
    for name, data in files.items():
        entries.append(record(name, lba, len(data)))
        for i in range(0, max(len(data), 1), 2048):
            sectors[lba] = data[i:i + 2048].ljust(2048, b"\0")
            lba += 1
    sectors[18] = b"".join(entries).ljust(2048, b"\0")
    pvd = bytearray(2048)
    pvd[0:6] = b"\x01CD001"
    pvd[40:72] = b"TEST".ljust(32)
    pvd[156:190] = record("\x00", 18, 2048, True)
    sectors[16] = bytes(pvd)
    sectors[17] = b"\xffCD001".ljust(2048, b"\0")
    return [sectors.get(i, bytes(2048)) for i in range(lba)]


def to_raw(sectors):
    out = []
    for user in sectors:
        header = disc.SYNC + b"\0\0\0\x02" + b"\0\0\x08\0\0\0\x08\0"
        out.append(header + user + bytes(disc.RAW_SECTOR - 24 - 2048))
    return b"".join(out)


class DiscTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.files = {"SYSTEM.CNF": b"BOOT2=cdrom0:\\SLUS_000.00;1\r\nVER=1.00\r\nVMODE=NTSC\r\n",
                      "SLUS_000.00": BOOT}

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, name, data):
        path = os.path.join(self.tmp.name, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def check(self, path, raw):
        with disc.Disc(path) as d:
            self.assertEqual(d.raw, raw)
            self.assertEqual(d.volume_id, "TEST")
            self.assertEqual(d.boot_name(), "SLUS_000.00")
            self.assertEqual([e["name"] for e in d.listdir()], ["SYSTEM.CNF", "SLUS_000.00"])
            self.assertEqual(d.read_file("slus_000.00"), BOOT)
            with self.assertRaises(disc.DiscError):
                d.find("MISSING.BIN")

    def test_iso(self):
        self.check(self.write("t.iso", b"".join(make_iso(self.files))), raw=False)

    def test_raw_mode2(self):
        self.check(self.write("t.img", to_raw(make_iso(self.files))), raw=True)

    def test_not_a_disc(self):
        with self.assertRaises(disc.DiscError):
            disc.Disc(self.write("x.iso", bytes(2048 * 20)))

    def test_checksums(self):
        c = disc.checksums(b"abc")
        self.assertEqual(c["sha1"], hashlib.sha1(b"abc").hexdigest())
        self.assertEqual(c["crc32"], "352441c2")
        self.assertEqual(c["size"], 3)


class VersionsTest(unittest.TestCase):
    def test_a_boot_executable_is_known_by_its_name_and_checksum(self):
        for key, v in versions.versions().items():
            self.assertEqual(paths.identify_boot(v["boot"]["name"], v["boot"]["sha1"]), key)
        self.assertIsNone(paths.identify_boot("SCUS_971.98", "0" * 40))

    def test_splat_configs_name_their_version(self):
        for key, v in versions.versions().items():
            path = paths.splat_config(key)
            if path.exists():
                text = path.read_text()
                self.assertIn("sha1: %s" % v["boot"]["sha1"], text, path)
                self.assertIn("baserom/%s/%s" % (key, v["boot"]["name"]), text, path)

    def test_static_inline_helpers_are_not_functions(self):
        text = "static inline u64 divide(u64 n)\n{\n    return n;\n}\n\nu64 func_001FBE00(u64 n)\n{\n    return divide(n);\n}\n"
        self.assertEqual([m.group(1) for m in version_units.definitions(text)], ["func_001FBE00"])


class TranslationTest(unittest.TestCase):
    """How a US address reaches PAL's when the pairing does not name it."""

    def resolver(self, translation):
        r = check.Resolver.__new__(check.Resolver)
        r.functions, r.symbols, r.translation, r.paired = {}, {}, translation, None
        return r

    def test_an_address_below_the_executable_is_the_same(self):
        self.assertEqual(self.resolver({0x200000: 0x201000}).address("D_00000FA0"), 0xFA0)

    def test_a_byte_inside_a_paired_datum_keeps_its_offset(self):
        r = self.resolver({0x247AA8: 0x248FA8, 0x247AF0: 0x2490F0})
        self.assertEqual(r.address("D_00247AD0"), 0x248FD0)

    def test_an_offset_that_reaches_the_next_datum_is_refused(self):
        r = self.resolver({0x247AA8: 0x248FA8, 0x247AF0: 0x248FB0})
        self.assertIsNone(r.address("D_00247AD0"))


class VersionSourceTest(unittest.TestCase):
    """A version's own definition takes the shared one's place in the shared file's unit."""

    SHARED = (
        '#include "common.h"\n'
        "void func_00100010(s32* p);\n"
        "void func_00100010(s32* p)\n"
        "{\n"
        '    const char* s = "}"; /* } */\n'
        "    if (p) { *p = 1; }\n"
        "}\n"
        "s32 func_00100020(void) { return 2; }\n"
    )

    def test_the_definition_is_replaced_and_the_rest_kept(self):
        with tempfile.TemporaryDirectory() as tmp:
            shared, own = Path(tmp) / "shared.cpp", Path(tmp) / "func_00100010.cpp"
            shared.write_text(self.SHARED)
            own.write_text("void func_00100010(s32* p)\n{\n    *p = 3;\n}\n")
            text = version_units.unit_text(shared, {"func_00100010": own})
        self.assertIn("*p = 3;", text)
        self.assertNotIn("*p = 1;", text)
        self.assertIn("void func_00100010(s32* p);", text)
        self.assertIn("s32 func_00100020(void) { return 2; }", text)

    def test_a_function_only_the_version_has_is_added_at_the_end(self):
        with tempfile.TemporaryDirectory() as tmp:
            shared, own = Path(tmp) / "shared.cpp", Path(tmp) / "func_eu_00100030.cpp"
            shared.write_text(self.SHARED)
            own.write_text("void func_eu_00100030(void)\n{\n}\n")
            text = version_units.unit_text(shared, {"func_eu_00100030": own})
        self.assertTrue(text.startswith("#define VERSION_EU 1\n" + self.SHARED.rstrip("\n")))
        self.assertTrue(text.rstrip().endswith("void func_eu_00100030(void)\n{\n}"))

    def test_a_version_file_names_its_version_and_shared_file(self):
        path = version_units.VERSIONS / "eu" / "game" / "00140000" / "func_00142F10.cpp"
        self.assertEqual(version_units.version_of(path),
                         ("eu", versions.ROOT / "src" / "game" / "00140000.cpp"))
        self.assertIsNone(version_units.version_of(versions.ROOT / "src" / "game" / "00140000.cpp"))

    def test_the_shared_sources_leave_the_versions_out(self):
        own = [version_units.VERSIONS / k for k in version_units.version_keys()]
        self.assertFalse(any(d in p.parents for d in own for p in versions.sources()))

    def test_a_file_only_the_version_links_is_no_definition_of_a_shared_file(self):
        path = version_units.VERSIONS / "eu" / version_units.ONLY / "sdk" / "system_configuration.c"
        self.assertIsNone(version_units.version_of(path))
        self.assertEqual(version_units.only_of(path), "eu")
        self.assertIsNone(version_units.only_of(versions.ROOT / "src" / "sdk" / "pad.c"))
        self.assertIsNone(version_units.only_of(version_units.VERSIONS / "eu" / "sdk" / "pad" / "func_00100000.cpp"))
        only = version_units.VERSIONS / "eu" / version_units.ONLY
        self.assertFalse([p for p in version_units.overrides("eu").values() if only in p.parents])

    def test_each_section_of_a_file_only_the_version_links_is_named_by_its_start(self):
        files = {"src/eu/only/sdk/x.c": {"text": 0x20A730, "end": 0x20A8B8, "rodata": 0x251270,
                                                 "data": 0x284638, "bss": None, "except": None}}
        with mock.patch.object(version_src, "only_files", lambda key: files):
            self.assertEqual(version_src.only_rows("eu"), [
                ("D_eu_00251270", 0x251270, ".rodata", "src/eu/only/sdk/x.c"),
                ("D_eu_00284638", 0x284638, ".data", "src/eu/only/sdk/x.c")])

    def only_problems(self, text, kinds, listed=True):
        """version_src.only_problems for one file only PAL links, in a scratch tree: `text` is the
        file, its range holds func_00200000 and func_00200010, `kinds` is original_asm.tsv."""
        import classify_asm
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            source = root / "src" / "eu" / "only" / "sdk" / "x.c"
            source.parent.mkdir(parents=True)
            source.write_text(text)
            table = root / "files_only.tsv"
            table.write_text("file\ttext\tend\trodata\tdata\tbss\texcept\n"
                             + ("src/eu/only/sdk/x.c\t00200000\t00200020\t-\t-\t-\t-\n" if listed else ""))
            funcs = [("func_00200000", 0x200000, 16, "code"), ("func_00200010", 0x200010, 8, "code"),
                     ("func_00200020", 0x200020, 8, "code")]
            with mock.patch.object(version_src, "ROOT", root), \
                    mock.patch.object(version_units, "VERSIONS", root / "src"), \
                    mock.patch.object(version_src, "only_table", lambda key: table), \
                    mock.patch.object(todo, "functions", lambda key="us": funcs), \
                    mock.patch.object(classify_asm, "read_table", lambda path=None: kinds):
                return version_src.only_problems("eu")

    WHOLE = "s32 func_eu_00200000(void)\n{\n    return 0;\n}\n\nLINKER_REMNANT(func_eu_00200010);\n"

    def test_a_file_only_the_version_links_accounts_for_its_whole_range(self):
        self.assertEqual(self.only_problems(self.WHOLE, {"func_00200010": "remnant"}), [])
        # its remnant marked as hand-written assembly, or not classified at all
        self.assertIn("should be LINKER_REMNANT", self.only_problems(
            self.WHOLE.replace("LINKER_REMNANT", "ASM_FUNC"), {"func_00200010": "remnant"})[0])
        self.assertIn("should be INCLUDE_ASM", self.only_problems(self.WHOLE, {})[0])
        # a function of its range it neither defines nor marks
        problems = self.only_problems(self.WHOLE.split("LINKER")[0], {"func_00200010": "remnant"})
        self.assertIn("neither defines nor marks func_eu_00200010", problems[0])
        # a definition outside its range
        problems = self.only_problems(self.WHOLE + "s32 func_eu_00200020(void)\n{\n    return 1;\n}\n",
                                      {"func_00200010": "remnant"})
        self.assertIn("defines func_eu_00200020, which is not a function of its .text range", problems[0])
        # a file the table does not list
        self.assertIn("is not listed in", self.only_problems(self.WHOLE, {}, listed=False)[0])

    def test_a_file_only_the_version_links_is_built_without_its_markers(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            source = root / "src" / "eu" / "only" / "sdk" / "x.c"
            source.parent.mkdir(parents=True)
            source.write_text(self.WHOLE)
            with mock.patch.object(version_src, "ROOT", root), \
                    mock.patch.object(version_units, "VERSIONS", root / "src"), \
                    mock.patch.object(paths, "BUILD", root / "matching" / "build"):
                unit = version_src.only_unit(source, "eu")
                self.assertEqual(unit, root / "matching" / "build" / "eu" / "only" / "sdk" / "x.c")
                self.assertEqual(version_src.only_object(source, "eu"), unit.with_suffix(".o"))
                text = unit.read_text()
        self.assertTrue(text.startswith("#define VERSION_EU 1\n"))
        self.assertNotIn("LINKER_REMNANT", text)
        self.assertIn("s32 func_eu_00200000(void)", text)

    def test_a_name_with_a_version_reaches_that_version_alone(self):
        r = check.Resolver.__new__(check.Resolver)
        r.functions, r.symbols, r.translation, r.paired, r.key = {}, {}, {}, None, "eu"
        self.assertEqual(r.address("func_eu_001387C8"), 0x1387C8)
        r.key = "us"
        self.assertIsNone(r.address("func_eu_001387C8"))
        self.assertIsNone(r.address("D_eu_00263710"))
        r.key = "eu"
        self.assertEqual(r.address("D_eu_00263710"), 0x263710)

    def test_a_constructor_only_one_version_has_reaches_it_by_its_compiler_symbol(self):
        r = check.Resolver.__new__(check.Resolver)
        r.functions, r.symbols, r.translation, r.paired, r.key = {}, {}, {}, None, "eu"
        rows = {"__13PalTextReaderPUsP4Fonti": "func_eu_0015DCB8"}
        with mock.patch.object(layout_tables, "generated_functions", return_value=rows):
            self.assertEqual(r.address("__13PalTextReaderPUsP4Fonti"), 0x15DCB8)
            r.key = "us"
            self.assertIsNone(r.address("__13PalTextReaderPUsP4Fonti"))

    def test_a_global_paired_by_hand_reaches_its_version_address(self):
        with tempfile.TemporaryDirectory() as tmp:
            table = Path(tmp) / "data_map.tsv"
            table.write_text("us\teu\tevidence\nD_00262258\t00263564\tthe same word, read the same way\n")
            pairs = check.data_pairs("eu", table)
        self.assertEqual(pairs, {0x262258: 0x263564})
        r = check.Resolver.__new__(check.Resolver)
        # The code pairs the word before it; the hand pair outranks that pair's offset for its own
        # word, and places nothing around it: the next word stays with the code's pair.
        r.functions, r.symbols, r.paired, r.key, r.placed, r.extent = {}, {}, None, "eu", {}, {}
        r.translation = {0x262250: 0x263550, 0x262300: 0x263600}
        self.assertEqual(r.address("D_00262258"), 0x263558)
        r.hand = pairs
        self.assertEqual(r.address("D_00262258"), 0x263564)
        self.assertEqual(r.address("D_0026225C"), 0x26355C)
        self.assertEqual(r.place(0x262258, 4), 0x263564)


class VersionInlineTest(unittest.TestCase):
    """A shared file that writes a version's code under its macro: each version's view of it, what it
    defines for the version alone, and the version's unit of it."""

    SHARED = (
        '#include "common.h"\n'
        "#ifdef VERSION_EU\n"
        "s32 func_00100010(void)\n"
        "{\n"
        "    return 2;\n"
        "}\n"
        "#else\n"
        "s32 func_00100010(void)\n"
        "{\n"
        "    return 1;\n"
        "}\n"
        "#endif\n"
        "\n"
        "s32 func_00100020(s32 a)\n"
        "{\n"
        "#ifdef VERSION_EU\n"
        "    a += 50;\n"
        "#else\n"
        "    a += 60;\n"
        "#endif\n"
        "#if 0\n"
        "    a = 3;\n"
        "#endif\n"
        "    return a;\n"
        "}\n"
        "\n"
        "#ifdef VERSION_EU\n"
        "s32 D_eu_00200000[2] = {1, 2};\n"
        "\n"
        "void func_eu_00100100(void)\n"
        "{\n"
        "}\n"
        "#endif\n"
        "\n"
        "s32 func_00100030(void) { return 3; }\n"
    )

    def test_each_version_sees_its_own_branch_at_the_same_offsets(self):
        eu, us = version_units.active(self.SHARED, "eu"), version_units.active(self.SHARED, "us")
        for seen in (eu, us):
            self.assertEqual([len(l) for l in seen.split("\n")], [len(l) for l in self.SHARED.split("\n")])
            self.assertNotIn("VERSION_EU", seen)
            self.assertIn("#if 0\n    a = 3;\n#endif\n", seen)     # any other conditional stays whole
        self.assertIn("return 2;", eu)
        self.assertNotIn("return 1;", eu)
        self.assertIn("a += 50;", eu)
        self.assertNotIn("a += 60;", eu)
        self.assertIn("return 1;", us)
        self.assertNotIn("func_eu_00100100", us)
        negated = "#if !defined(VERSION_EU)\nx\n#endif\n"
        self.assertEqual(version_units.active(negated, "eu").split(), [])
        self.assertEqual(version_units.active(negated, "us").split(), ["x"])

    def test_a_version_conditional_tests_the_macro_alone(self):
        for text in ("#if defined(VERSION_EU) && X\n#endif\n", "#ifdef VERSION_EU\n#elif X\n#endif\n",
                     "#if X\n#elif defined(VERSION_EU)\n#endif\n", "#ifdef VERSION_EU\n", "#endif\n"):
            with self.assertRaises(version_units.VersionSourceError):
                version_units.active(text, "eu")

    def test_a_conditional_in_a_comment_is_no_directive_and_one_is_written_on_one_line(self):
        commented = "/* write\n#ifdef VERSION_EU\n   here */\nx\n"
        self.assertEqual(version_units.active(commented, "eu"), commented)
        with self.assertRaises(version_units.VersionSourceError):
            version_units.active("#ifdef \\\nVERSION_EU\nx\n#endif\n", "eu")
        other = "#if A && \\\n    B\nx\n#endif\n"
        self.assertEqual(version_units.active(other, "eu"), other)

    def test_a_method_or_constructor_written_for_the_version_is_its_own(self):
        text = (
            "#ifdef VERSION_EU\n"
            "Reader::Reader(u16* text)\n{\n}\n"
            "#endif\n"
            "s32 Font::Width(s32 key)\n"
            "{\n"
            "#ifdef VERSION_EU\n"
            "    return 2;\n"
            "#else\n"
            "    return 1;\n"
            "#endif\n"
            "}\n"
            "s32 Font::Height(void) { return 0; }\n"
        )
        members = {"func_eu_00100100": ("Reader", "Reader"), "func_00100200": ("Font", "Width"),
                   "func_00100300": ("Font", "Height")}
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(version_units, "members", return_value=members):
            shared = Path(tmp) / "shared.cpp"
            shared.write_text(text)
            own = version_units.own_inline(shared, "eu")
            self.assertEqual(version_units.definition_span(text, "func_eu_00100100", "eu")[0], text.index("Reader::"))
            with self.assertRaises(version_units.VersionSourceError):
                version_units.definition_span(text, "func_eu_00100100", "us")
        self.assertEqual(sorted(own), ["func_00100200", "func_eu_00100100"])

    def test_a_candidate_is_built_as_the_versions_unit(self):
        with tempfile.TemporaryDirectory() as tmp:
            shared = Path(tmp) / "shared.cpp"
            shared.write_text(self.SHARED)
            candidate = self.SHARED.replace("return 3;", "return 33;")
            self.assertEqual(version_units.candidate_text(candidate, shared, "us"), candidate)
            with mock.patch.dict(version_units._LAYOUTS, {"eu": ({"func_00100010": 1, "func_00100020": 2,
                                                                 "func_00100030": 3}, {})}):
                unit = version_units.candidate_text(candidate, shared, "eu", ("func_00100030",))
        self.assertEqual(unit, "#define VERSION_EU 1\n" + candidate)

    def test_a_definition_is_found_where_the_version_compiles_it(self):
        for key, value in (("eu", 2), ("us", 1)):
            start, end = version_units.definition_span(self.SHARED, "func_00100010", key)
            self.assertIn("return %d;" % value, self.SHARED[start:end])
        self.assertEqual([m.group(1) for m in version_units.definitions(self.SHARED, "us")],
                         ["func_00100010", "func_00100020", "func_00100030"])
        self.assertEqual([m.group(1) for m in version_units.definitions(self.SHARED, "eu")],
                         ["func_00100010", "func_00100020", "func_eu_00100100", "func_00100030"])

    def test_what_the_file_writes_for_the_version_alone(self):
        with tempfile.TemporaryDirectory() as tmp:
            shared = Path(tmp) / "shared.cpp"
            shared.write_text(self.SHARED)
            own = version_units.own_inline(shared, "eu")
        self.assertEqual(sorted(own), ["D_eu_00200000", "func_00100010", "func_00100020", "func_eu_00100100"])

    def test_a_function_pal_lacks_is_left_out_under_its_macro(self):
        import version_check
        us = {n: (a, 4, "code") for n, a in (("func_00100010", 0x100010), ("func_00100020", 0x100020),
                                              ("func_00100030", 0x100030))}
        layouts = {"eu": ({"func_00100010": 0x100010, "func_00100020": 0x100020}, {})}
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(version_units._LAYOUTS, layouts), \
                mock.patch.object(layout_tables, "read_functions", return_value=us), \
                mock.patch.object(version_units, "members", return_value={}):
            shared = Path(tmp) / "shared.cpp"
            shared.write_text(self.SHARED)
            with mock.patch.object(version_units, "linked_sources", return_value=[shared]):
                problems = version_check.lacked_problems()
                self.assertEqual(len(problems), 1)
                self.assertIn("PAL lacks func_00100030", problems[0])
                shared.write_text(self.SHARED.replace("s32 func_00100030(void) { return 3; }\n",
                                                      "#ifndef VERSION_EU\ns32 func_00100030(void) { return 3; }\n#endif\n"))
                self.assertEqual(version_check.lacked_problems(), [])

    def test_a_method_or_constructor_pal_lacks_is_left_out_under_its_macro(self):
        # members() reads the real layout/us/generated.tsv: Font::Width is func_0015CA60, the
        # WorldLoadRequest constructor func_001E4E38; PAL's map pairs neither here.
        import version_check
        text = ("s32 Font::Width(s32 key)\n{\n    return key;\n}\n"
                "WorldLoadRequest::WorldLoadRequest(void)\n{\n}\n")
        us = {"func_0015CA60": (0x15CA60, 8, "code"), "func_001E4E38": (0x1E4E38, 8, "code")}
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(version_units._LAYOUTS, {"eu": ({}, {})}), \
                mock.patch.object(layout_tables, "read_functions", return_value=us):
            shared = Path(tmp) / "shared.cpp"
            shared.write_text(text)
            with mock.patch.object(version_units, "linked_sources", return_value=[shared]):
                problems = version_check.lacked_problems()
                shared.write_text("#ifndef VERSION_EU\n" + text + "#endif\n")
                left_out = version_check.lacked_problems()
        self.assertEqual(len(problems), 2)
        self.assertIn("PAL lacks func_0015CA60", problems[0])
        self.assertIn("PAL lacks func_001E4E38", problems[1])
        self.assertEqual(left_out, [])

    def test_the_unit_keeps_the_conditionals_and_puts_the_older_form_in_the_versions_code(self):
        layouts = {"eu": ({"func_00100010": 0x100010, "func_eu_00100018": 0x100018, "func_00100020": 0x100030,
                           "func_00100030": 0x100040, "func_eu_00100100": 0x100100},
                          {"func_eu_00100018": "func_00100010", "func_eu_00100100": "func_00100020"})}
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(version_units._LAYOUTS, layouts):
            shared = Path(tmp) / "shared.cpp"
            shared.write_text(self.SHARED)
            after, replaced = Path(tmp) / "func_eu_00100018.cpp", Path(tmp) / "func_00100030.cpp"
            after.write_text("void func_eu_00100018(void)\n{\n}\n")
            replaced.write_text("s32 func_00100030(void) { return 30; }\n")
            text = version_units.unit_text(shared, {"func_eu_00100018": after, "func_00100030": replaced})
        self.assertTrue(text.startswith("#define VERSION_EU 1\n" + self.SHARED[:self.SHARED.index("#else")]))
        self.assertIn("#else\ns32 func_00100010(void)\n{\n    return 1;\n}\n#endif\n", text)
        # the function only the version has goes after the version's definition of the one before it
        self.assertLess(text.index("return 2;"), text.index("func_eu_00100018"))
        self.assertLess(text.index("func_eu_00100018"), text.index("#else"))
        self.assertIn("return 30;", text)
        self.assertNotIn("return 3;", text)


class BlockerTest(unittest.TestCase):
    def test_permanent_blockers_come_first(self):
        self.assertEqual(todo.blocker({"vu", "rodata", "jtbl"}), "vu")
        self.assertEqual(todo.blocker({"system", "rodata"}), "system")
        self.assertEqual(todo.blocker({"handwritten", "jtbl"}), "handwritten")

    def test_jump_table_then_rodata_then_none(self):
        self.assertEqual(todo.blocker({"jtbl", "rodata"}), "jtbl")
        self.assertEqual(todo.blocker({"data", "rodata", "float"}), "rodata")
        self.assertEqual(todo.blocker({"calls", "data"}), "none")


class ClassifyAsmTest(unittest.TestCase):
    RET = ["addiu $sp, $sp, -0x10", "jr $ra", "nop"]

    def classify(self, listings, refs=None):
        funcs = [(n, a, 4 * len(b), k) for n, a, k, b in listings]
        return {r[0]: (r[3], r[4]) for r in classify_asm.classify(funcs, {n: b for n, _a, _k, b in listings}, refs or {})}

    def test_a_vu0_instruction_makes_a_function_handwritten(self):
        got = self.classify([("f", 0x100000, "code", ["vaddx.xyzw $vf1, $vf2, $vf3", "jr $ra", "nop"])])
        self.assertEqual(got["f"][0], "handwritten")

    def test_a_multimedia_instruction_does_too_unless_the_compiler_emits_it(self):
        got = self.classify([("mmi", 0x100000, "code", ["pcpyld $v0, $a0, $a1", "jr $ra", "nop"]),
                             ("por", 0x100010, "code", ["por $v0, $a0, $a1", "jr $ra", "nop"])])
        self.assertIn("mmi", got)
        self.assertNotIn("por", got)

    def test_a_vu0_instruction_in_the_compilers_frame_is_c_with_inline_assembly(self):
        body = ["lui $v0, 0x1", "addiu $sp, $sp, -0x20", "sq $ra, 0x0($sp)", "lqc2 $vf1, 0x0($a0)",
                "jal func_00100000", "nop", "lq $ra, 0x0($sp)", "jr $ra", "addiu $sp, $sp, 0x20"]
        self.assertEqual(self.classify([("f", 0x100000, "code", body)])["f"][0], "inline")
        unfreed = body[:-1] + ["nop"]  # a frame the function never frees is not the compiler's
        self.assertEqual(self.classify([("f", 0x100000, "code", unfreed)])["f"][0], "handwritten")

    def test_max_and_min_are_plain_c(self):
        # g++'s `>?` and `<?` operators emit them; a system call stub stays hand-written
        got = self.classify([("f", 0x100000, "code", ["max.s $f0, $f0, $f12", "jr $ra", "nop"]),
                             ("s", 0x100010, "code", ["addiu $v1, $zero, 0x3C", "syscall", "jr $ra", "nop"])])
        self.assertNotIn("f", got)
        self.assertEqual(got["s"][0], "handwritten")

    def test_the_disassemblers_mark_counts(self):
        got = self.classify([("f", 0x100000, "handwritten", self.RET)])
        self.assertEqual(got["f"][0], "handwritten")

    def test_a_leftover_word_after_a_return_is_a_remnant(self):
        got = self.classify([("f", 0x100000, "code", self.RET), ("r", 0x100010, "code", ["addiu $sp, $sp, 0x10"])])
        self.assertEqual(got["r"][0], "remnant")
        self.assertNotIn("f", got)

    def test_a_remnant_needs_its_conditions(self):
        base = ("f", 0x100000, "code", self.RET)
        frag = ["addiu $sp, $sp, 0x10"]
        self.assertNotIn("r", self.classify([base, ("r", 0x100014, "code", frag)]))               # not on 8 bytes
        got = self.classify([base, ("r", 0x100010, "code", ["j func_00100000", "nop"])])  # a jump
        self.assertNotEqual(got.get("r", ("",))[0], "remnant")  # (a game-code tail jump is handwritten)
        self.assertNotIn("r", self.classify([base, ("r", 0x100010, "code", frag)], {"r": 1}))     # reached
        before = ("g", 0x100000, "code", ["jr $ra", "nop", "addiu $v0, $zero, 1"])                  # ends on code
        self.assertNotIn("r", self.classify([before, ("r", 0x100010, "code", frag)]))

    def test_the_chain_stays_finished_across_remnants(self):
        got = self.classify([("f", 0x100000, "code", self.RET), ("a", 0x100010, "code", ["addiu $sp, $sp, 0x10"]),
                             ("b", 0x100018, "code", ["addiu $sp, $sp, 0x20"])])
        self.assertEqual(sorted(n for n in got if got[n][0] == "remnant"), ["a", "b"])


class SystemEvidenceTest(unittest.TestCase):
    """The #18 rules: kernel and system instructions, and stores before the frame."""

    def test_a_kernel_instruction_is_original_assembly(self):
        self.assertIn("syscall", classify_asm.handwritten(["addiu", "syscall", "jr", "nop"], "code"))
        self.assertIsNone(classify_asm.handwritten(["max.s", "jr", "nop"], "code"))

    def test_a_tail_jump_in_game_code_is_original_assembly(self):
        lines = ["j          func_001FA078", "daddu     $a0, $zero, $zero", "nop"]
        self.assertIn("tail jump", classify_asm.game_tail_jump(0x1000B8, lines))
        self.assertIsNone(classify_asm.game_tail_jump(0x20C138, lines))  # the library writes them

    def test_what_the_compiler_emits_is_not(self):
        self.assertIsNone(classify_asm.handwritten(["sqrt.s", "jr", "nop"], "code"))
        self.assertIsNone(classify_asm.handwritten(["div", "break", "mflo", "jr", "nop"], "code"))

    def test_stores_before_the_frame(self):
        lines = ["swc1 $f12, 0x0($a0)", "nop", "addiu $sp, $sp, -0x10", "sd $ra, 0x0($sp)", "jr $ra", "nop"]
        self.assertIn("frame", classify_asm.handwritten(classify_asm.ops_of(lines), "code", lines))
        normal = ["addiu $sp, $sp, -0x10", "sd $ra, 0x0($sp)", "nop", "sw $a0, 0x4($sp)", "jr $ra", "nop"]
        self.assertIsNone(classify_asm.handwritten(classify_asm.ops_of(normal), "code", normal))

    def test_pal_counts_its_own_table(self):
        # The functions only PAL has are classified in matching/config/eu/original_asm.tsv, under PAL's names.
        own = set(classify_asm.read_table(classify_asm.EU_TABLE))
        self.assertTrue(own)
        self.assertLessEqual(own, progress.original_asm("eu"))

    def test_a_multimedia_instruction_the_compiler_emits_does_not_block(self):
        # por moves a 128-bit value (a mode(TI) argument) between registers: plain C emits it.
        self.assertNotIn("mmi", todo.tags_of(["lq $a1, 0x10($sp)", "jal func_00118D30", "por $a0, $zero, $s1",
                                              "jr $ra"], "code"))
        self.assertIn("mmi", todo.tags_of(["pcpyld $v0, $a0, $a1", "jr $ra"], "code"))

    def test_the_divide_trap_and_sqrt_do_not_block(self):
        self.assertNotIn("system", todo.tags_of(["div $zero, $a0, $a1", "break 0, 7", "mflo $v0", "jr $ra"], "code"))
        self.assertIn("system", todo.tags_of(["break 1023, 1023", "jr $ra"], "code"))
        # A bare sqrt.s is written with include/fpu.h's Fpu::Sqrt; max.s still has no C form.
        self.assertNotIn("nonc", todo.tags_of(["sqrt.s $f0, $f12", "c.eq.s $f2, $f4", "jr $ra"], "code"))
        self.assertNotIn("nonc", todo.tags_of(["max.s $f0, $f12, $f13", "jr $ra"], "code"))  # g++ >?


class OriginalAsmTableTest(unittest.TestCase):
    """The committed layout/us/original_asm.tsv, which CI reads without a disc."""

    def setUp(self):
        self.table = classify_asm.read_table()
        self.funcs = {n: (a, s) for n, a, s, _k in todo.functions()}

    def test_every_row_is_a_function(self):
        for name in self.table:
            self.assertIn(name, self.funcs, name)

    def test_the_kinds_are_known(self):
        self.assertLessEqual(set(self.table.values()), {"handwritten", "inline", "remnant"})

    def test_no_function_is_both_original_assembly_and_c(self):
        self.assertEqual(sorted(set(self.table) & todo.finished()), [])


class ProgressCountTest(unittest.TestCase):
    def test_a_function_of_a_file_only_pal_links_is_counted_in_that_file(self):
        files = {"src/eu/only/sdk/x.c": {"text": 0x20A730, "end": 0x20A8B8}}
        with mock.patch.object(version_src, "only_files", lambda key: files):
            unit = progress.unit_of("eu")
        self.assertEqual(unit("func_0020A730", 0x20A730)[1], "src/eu/only/sdk/x.c")
        self.assertEqual(unit("func_0020A870", 0x20A870)[1], "src/eu/only/sdk/x.c")
        self.assertNotEqual(unit("func_0020A8B8", 0x20A8B8)[1], "src/eu/only/sdk/x.c")

    def test_original_assembly_counts_as_finished_but_not_as_exact_c(self):
        asm = progress.original_asm("us")
        inline = progress.inline_asm("us")  # empty once the last such function is matched from C
        self.assertTrue(asm)
        self.assertEqual(progress.finished("us"), progress.exact_c("us") | (asm - inline))
        self.assertEqual(progress.exact_c("us") & asm, set())

    def test_c_with_inline_assembly_is_c_to_match(self):
        inline = progress.inline_asm("us")
        self.assertEqual(progress.finished("us") & inline, set())
        kinds = todo.classified()  # the committed table only: CI has no disassembly
        self.assertTrue(all(kinds[name] == "inline" for name in inline))
        self.assertEqual(todo.blocker({"inline", "vu", "calls"}), "helper")
        self.assertEqual(todo.blocker({"inline", "calls"}), "none")

    def test_a_pal_function_follows_its_us_counterpart(self):
        pal = progress.original_asm("eu") - set(classify_asm.read_table(classify_asm.EU_TABLE))
        self.assertTrue(pal)
        self.assertLessEqual(len(pal), len(progress.original_asm("us")))

    def test_original_data_is_whole_data_units_apart_from_c(self):
        # Data that is original assembly (the .vutext microprograms) counts as matched data: each
        # row is a whole data unit of the layout, and no global C defines lies inside it.
        for key in ("us", "eu"):
            rows = progress.original_data(key)
            self.assertTrue(rows)
            units = {(s, e) for kind, _n, s, e, _c, _f in todo.layout(key) if kind == "data"}
            for addr, size in rows:
                self.assertIn((addr, addr + size), units)
                self.assertFalse([a for a, _s in progress.c_data(key) if addr <= a < addr + size])

    def test_units_are_the_proved_files(self):
        files = progress.proved_files()
        self.assertTrue(files)
        start, end, path = files[0]
        unit = progress.unit_of("us")
        self.assertEqual(unit("f", start), (start, path))
        self.assertEqual(unit("f", end - 4)[1], path if files[1][0] != end - 4 else files[1][2])
        # Code no proved file holds keeps its 16 KiB window.
        self.assertEqual(unit("f", 0x00300000), (0x00300000, None))
        # PAL's entry point is US's: it takes the same file.
        self.assertEqual(progress.unit_of("eu")("f", 0x00100000)[1], unit("f", 0x00100000)[1])


class EpilogueTailTest(unittest.TestCase):
    """A lone `jr $ra` that frees stack is the end of a stripped function, not a whole one."""

    def test_only_a_return_freeing_stack_is_a_tail(self):
        self.assertTrue(classify_asm.epilogue_tail(["jr         $ra", "addiu     $sp, $sp, 0x20", "nop", ""]))
        self.assertFalse(classify_asm.epilogue_tail(["jr         $ra", "nop"]))
        self.assertFalse(classify_asm.epilogue_tail(["jr         $ra", "addiu     $sp, $sp, -0x20"]))
        self.assertFalse(classify_asm.epilogue_tail(["addiu     $v0, $zero, 0x1", "jr         $ra",
                                                     "addiu     $sp, $sp, 0x20"]))


class PermuterTest(unittest.TestCase):
    """What matching/tools/permuter_setup.py hands the permuter's C parser, and what permuter_compile.py
    compiles for the score."""

    UNIT = ("typedef int s32;\n"
            "struct Base { s32 a; };\n"
            "struct Obj : Base { s32 b; void Run(); };\n"
            "void func_00100000(Obj* o)\n{\n    o->b = 1;\n}\n"
            "void Obj::Run()\n{\n    b = 2;\n}\n"
            "void func_00100010(Obj* o)\n{\n    func_00100000(o);\n}\n")

    def test_the_parser_sees_only_c(self):
        text = permuter_setup.isolate(self.UNIT, "func_00100010")
        self.assertIn("typedef int s32;", text)
        # a struct's fields are visible (a base class's first, no method), the original comes back
        # at compile time
        self.assertIn("struct Obj {\n s32 a; \ns32 b;\n};", text)
        self.assertIn('permuter_struct_Obj[] = "struct Obj : Base { s32 b; void Run(); };"', text)
        compiled = permuter_compile.with_aliases(text)
        self.assertIn("struct Obj : Base { s32 b; void Run(); };", compiled)
        self.assertNotIn("permuter_struct_", compiled)
        self.assertIn("PERM_IGNORE(void Obj::Run()", text)
        self.assertIn("void func_00100010(Obj* o)\n{\n    func_00100000(o);\n}", text)
        self.assertNotIn("PERM_IGNORE(void func_00100010", text)

    def test_a_class_with_a_base_gets_its_typedef(self):
        self.assertEqual({m.group(2) for m in permuter_setup.STRUCT.finditer(self.UNIT)}, {"Base", "Obj"})

    def test_cpp_calls_reach_the_compiler_through_aliases(self):
        body = "f32 func_00100020(f32 x)\n{\n    Obj o = Obj();\n    return Fpu::Sqrt(x);\n}"
        plain, aliases = permuter_setup.plain_calls(body, {"Obj"})
        self.assertIn("Obj o = make_Obj();", plain)
        self.assertIn("return Fpu__Sqrt(x);", plain)
        self.assertEqual(aliases, [("Fpu__Sqrt", "Fpu::Sqrt"), ("make_Obj", "Obj")])
        text = permuter_setup.isolate("struct Obj { s32 a; };\n" + body + "\n", "func_00100020")
        compiled = permuter_compile.with_aliases(text)
        self.assertIn("#define Fpu__Sqrt Fpu::Sqrt", compiled)
        self.assertNotIn("permuter_alias_", compiled)

    def test_nested_scopes_become_one_alias(self):
        body = "void func_00100030(Vec v)\n{\n    v = Vu0::Vec::Of(v);\n}"
        plain, aliases = permuter_setup.plain_calls(body, set())
        self.assertIn("v = Vu0__Vec__Of(v);", plain)
        self.assertEqual(aliases, [("Vu0__Vec__Of", "Vu0::Vec::Of")])

    def test_a_qualified_type_gets_an_alias_and_a_typedef(self):
        body = "void func_00100040(Vec* p)\n{\n    Vu0::Vec a = Vu0::Vec::Of(*p);\n    *(Vu0::Vec*)p = a;\n}"
        plain, aliases = permuter_setup.plain_calls(body, set())
        self.assertIn("Vu0__Vec a = Vu0__Vec__Of(*p);", plain)
        self.assertIn("*(Vu0__Vec*)p = a;", plain)
        self.assertEqual(permuter_setup.scoped_types(plain, aliases), ["Vu0__Vec"])
        text = permuter_setup.isolate(body + "\n", "func_00100040")
        self.assertIn("typedef struct Vu0__Vec Vu0__Vec;", text)
        compiled = permuter_compile.with_aliases(text)
        self.assertIn("#define Vu0__Vec Vu0::Vec", compiled)
        self.assertNotIn("typedef struct Vu0__Vec", compiled)
        # what a candidate copied back reads like again
        for alias, real in permuter_compile.ALIAS.findall(text):
            plain = re.sub(r"\b%s\b" % re.escape(alias), real, plain)
        self.assertIn("Vu0::Vec a = Vu0::Vec::Of(*p);", plain)
        self.assertIn("*(Vu0::Vec*)p = a;", plain)

    def test_a_qualified_name_in_a_string_stays(self):
        body = 'void func_00100041()\n{\n    func_00100000("A::B");\n}'
        plain, aliases = permuter_setup.plain_calls(body, set())
        self.assertIn('"A::B"', plain)
        self.assertEqual(aliases, [])

    def test_a_constructor_with_arguments_is_a_call(self):
        body = "void func_00100042(Obj* o)\n{\n    *o = Obj(1, 2);\n    sizeof(Obj);\n}"
        plain, aliases = permuter_setup.plain_calls(body, {"Obj"})
        self.assertIn("*o = make_Obj(1, 2);", plain)
        self.assertIn("sizeof(Obj);", plain)
        self.assertEqual(aliases, [("make_Obj", "Obj")])

    def test_a_direct_initialization_is_a_call_and_comes_back(self):
        body = "void func_00100043(Obj* o)\n{\n    Obj a(o->b, f(1, 2));\n    const Obj b(3);\n    Obj c;\n}"
        plain, _ = permuter_setup.plain_calls(body, {"Obj"})
        self.assertIn("Obj a = permuter_ctor_Obj(o->b, f(1, 2));", plain)
        self.assertIn("const Obj b = permuter_ctor_Obj(3);", plain)
        self.assertIn("Obj c;", plain)
        self.assertEqual(permuter_setup.ctor_declarations(plain), body)
        # a declaration of another type's call, or an empty one, is left alone
        other = "void func_00100044()\n{\n    return foo(1);\n    Obj d();\n}"
        self.assertEqual(permuter_setup.plain_calls(other, {"Obj"})[0], other)

    def test_a_for_loops_declaration_is_hoisted_and_comes_back(self):
        body = ("void func_00100050(s32 n)\n{\n    for (s32 j = 0; j < n; j++) {\n"
                "        for (u8* k = 0; k < 4; k++) g(j, k);\n    }\n    if (n) for (s32 q = 0; q < 2; q++) h(q);\n"
                "    for (s32 j = 1, m = 2; j < n; j++) h(m);\n}")
        plain, _ = permuter_setup.plain_calls(body, set())
        self.assertIn("{ s32 permuter_for_j; for (permuter_for_j = 0; permuter_for_j < n; permuter_for_j++) {", plain)
        self.assertIn("{ u8* permuter_for_k; for (permuter_for_k = 0;", plain)
        self.assertIn("if (n) for (s32 q = 0;", plain)         # a braceless body stays
        self.assertIn("for (s32 j = 1, m = 2;", plain)         # two variables stay
        self.assertEqual(permuter_setup.cpp_declarations(plain), body)
        # something else in the block, the loop's variable declared apart under its own name
        moved = plain.replace("{ s32 permuter_for_j; for", "{ s32 permuter_for_j; z(); for", 1)
        back = permuter_setup.cpp_declarations(moved)
        self.assertIn("{ s32 j; z(); for (j = 0; j < n; j++) {", back)
        self.assertNotIn("permuter_", back)

    def test_declarations_the_parser_needs_are_visible(self):
        unit = ("typedef int s32;\ntypedef float f32;\n"
                "struct __attribute__((aligned(16))) Vec { f32 x, y; };\n"
                "struct Rec : Vec { s32 n; f32 Len() { return x; } static s32 Count(); };\n"
                "struct Cls { static s32 K(s32 a) { return a; } };\n"
                "extern s32 D_00200000;\nextern s32 D_00200010[];\ns32 func_00100001(s32 a);\n"
                "s32 g = 4;\nvoid F(s32& r);\n"
                "void func_00100060(Rec* r)\n{\n    r->n = __builtin_fabsf(1.0f);\n}\n")
        text = permuter_setup.isolate(unit, "func_00100060")
        self.assertIn("permuter_struct_Vec[]", text)       # aligned: the plain view, the original at compile time
        self.assertIn("struct Rec {\n", text)
        self.assertIn("f32 x, y;", text)
        self.assertIn("extern s32 D_00200000;", text)
        self.assertNotIn("PERM_IGNORE(extern s32 D_00200000;)", text)
        self.assertIn("extern s32 D_00200010[];", text)
        self.assertIn("s32 func_00100001(s32 a);", text)
        self.assertIn("f32 __builtin_fabsf(f32 x);", text)
        self.assertIn("PERM_IGNORE(s32 g = 4;)", text)         # an initializer: not a declaration
        self.assertIn("PERM_IGNORE(void F(s32& r);)", text)    # a reference: C++
        self.assertIn("PERM_IGNORE(struct Cls {", text)        # no field: nothing to learn
        # with nothing visible, the old base
        plain = permuter_setup.isolate(unit, "func_00100060", visible=False)
        self.assertIn("PERM_IGNORE(extern s32 D_00200000;)", plain)
        self.assertNotIn("permuter_struct_", plain)

    def test_cpp_functions_the_parser_calls_have_a_return_type(self):
        unit = ("typedef float f32;\ntypedef unsigned u128;\n"
                "struct Vu0 { static u128 Dot(u128 a, u128 b) { return a; } static f32 ToFloat(u128 a) { return 0; }\n"
                "  struct Vec { u128 q; static Vec Of(u128 v) { Vec r; return r; } }; };\n"
                "void func_00100061(u128 a)\n{\n    f32 x = Vu0::ToFloat(Vu0::Dot(a, a));\n"
                "    Vu0::Vec v = Vu0::Vec::Of(a);\n}\n")
        text = permuter_setup.isolate(unit, "func_00100061")
        self.assertIn("f32 Vu0__ToFloat();", text)
        self.assertIn("u128 Vu0__Dot();", text)
        self.assertIn("Vu0__Vec Vu0__Vec__Of();", text)
        compiled = permuter_compile.with_aliases(text)
        self.assertNotIn("Vu0__ToFloat();", compiled)
        self.assertNotIn("Vu0__Vec__Of();", compiled)
        self.assertIn("#define Vu0__ToFloat Vu0::ToFloat", compiled)

    def test_a_local_reference_is_a_value_and_comes_back(self):
        body = "void func_00100046(Obj* o)\n{\n    Obj& r = *o;\n    r.b = r.a & 1;\n    o->move = 1;\n}"
        plain, _ = permuter_setup.plain_calls(body, {"Obj"})
        self.assertIn("Obj permuter_ref_r = *o;", plain)
        self.assertIn("permuter_ref_r.b = permuter_ref_r.a & 1;", plain)
        self.assertEqual(permuter_setup.cpp_declarations(plain), body)
        moved = "void func_00100047(Obj* o)\n{\n    Obj& move = *o;\n    o->move = move.a;\n}"
        plain, _ = permuter_setup.plain_calls(moved, {"Obj"})
        self.assertIn("o->move = permuter_ref_move.a;", plain)
        self.assertEqual(permuter_setup.cpp_declarations(plain), moved)

    def test_a_label_that_ends_a_block_gets_an_empty_statement(self):
        body = "void func_00100045()\n{\n    goto apply;\n    switch (1) {\n    case 1:\n    default:\n        break;\n    }\napply:\n    s32 x = 1;\n}"
        plain, _ = permuter_setup.plain_calls(body, set())
        self.assertIn("\napply: ;\n    s32 x = 1;", plain)
        self.assertIn("    case 1:\n    default:\n", plain)

    def test_only_the_function_keeps_its_body(self):
        text = permuter_compile.only_definition(self.UNIT, "func_00100010")
        self.assertIn("void func_00100000(Obj* o)\n;", text)
        self.assertIn("void Obj::Run()\n{\n    b = 2;\n}", text)
        self.assertIn("func_00100000(o);", text)


class DeclsTest(unittest.TestCase):
    """matching/tools/decls.py reads return types and what retail's callers do with $v0 and $f0."""

    def test_return_kinds(self):
        import decls
        text = ("void func_00100000(s32 a);\n"
                "void* func_00100008(void* p);\n"
                "static inline f32 func_00100010(void);\n"
                "const char* func_00100018(s32 i);\n"
                "s32 Obj::func_00100020(s32 x)\n{\n    return x;\n}\n"
                "    return func_00100000(1);\n")
        got = {n: (k, d) for n, k, _l, d in decls.signatures(text)}
        self.assertEqual(got, {"func_00100000": ("void", False), "func_00100008": ("value", False),
                               "func_00100010": ("float", False), "func_00100018": ("value", False),
                               "func_00100020": ("value", True)})

    def test_types_are_classified_as_pointer_or_integer(self):
        import decls
        types = decls.read_types(["typedef int s32;\ntypedef unsigned int u32;\ntypedef long long s64;\n"
                                  "typedef float f32;\ntypedef s32 Handle;\ntypedef void* (*MakeFn)(s32 a);\n"
                                  "enum Mode { A, B };\ntypedef enum { X, Y } Kind;\n"
                                  "typedef s32 Twice;\ntypedef void* Twice;\n"
                                  "typedef u64 U128 __attribute__((mode(TI)));\ntypedef unsigned long long u64;\n"])
        cls = lambda text: decls.classify(text, types)
        for text in ("s32", "u32", "s64", "Handle", "unsigned int", "static inline s32", "long", "bool", "Mode",
                     "enum Mode", "Kind", "u64", "U128", "const s32"):
            self.assertEqual(cls(text), "integer", text)
        for text in ("void*", "const char*", "World *", "u128*", "Foo&", "MakeFn"):
            self.assertEqual(cls(text), "pointer", text)
        for text in ("void", "f32", "float"):
            self.assertEqual(cls(text), "other", text)
        for text in ("ScriptValue", "Twice", "struct Foo", "Unseen"):
            self.assertEqual(cls(text), "unknown", text)

    def test_a_pointer_declared_as_an_integer_is_found(self):
        import decls
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "src" / "game").mkdir(parents=True)
            (root / "include").mkdir()
            (root / "src" / "game" / "a.cpp").write_text(
                "void* func_00100000(s32 a)\n{\n    return 0;\n}\n"
                "s32 func_00100008(s32 a)\n{\n    return a;\n}\n"
                "u32 func_00100010(s32 a)\n{\n    return a;\n}\n"
                "ScriptValue func_00100018(s32 a)\n{\n    return a;\n}\n")
            (root / "src" / "game" / "b.cpp").write_text(
                "s32 func_00100000(s32 a);\nvoid* func_00100008(s32 a);\nu32 func_00100010(s32 a);\n"
                "s32 func_00100018(s32 a);\n")
            (root / "include" / "c.h").write_text("typedef int s32;\ntypedef unsigned int u32;\ntypedef int Handle;\nHandle func_00100000(s32 a);\n")
            old = decls.ROOT
            decls.ROOT = root
            try:
                stats = {}
                rows = decls.problems(uses={}, bodies={}, stats=stats)
            finally:
                decls.ROOT = old
        got = sorted((str(r[0]), r[2], r[3], r[4]) for r in rows)
        self.assertEqual(got, [("include/c.h", "func_00100000", "integer", "defined pointer"),
                               ("src/game/b.cpp", "func_00100000", "integer", "defined pointer"),
                               ("src/game/b.cpp", "func_00100008", "pointer", "defined integer")])
        self.assertEqual(stats["unclassified"], 1)     # the class returned by value is not compared

    def test_the_expected_table_applies_to_pointer_and_integer_rows(self):
        import decls
        rows = [("src/game/a.cpp", 3, "func_00100000", "integer", "defined pointer"),
                ("src/game/a.cpp", 9, "func_00100008", "pointer", "defined integer")]
        left, known, stale = decls.split_expected(rows, {("func_00100000", "src/game/a.cpp", "integer"): "a script int"})
        self.assertEqual([r[2] for r in left], ["func_00100008"])
        self.assertEqual([r[2] for r in known], ["func_00100000"])
        self.assertEqual(stale, [])

    def test_expected_declarations_need_a_reason_and_must_not_go_stale(self):
        import decls
        rows = [("src/game/a.cpp", 3, "func_00100000", "void", "defined value"),
                ("src/game/b.cpp", 9, "func_00100008", "void", "defined value")]
        expected = {("func_00100000", "src/game/a.cpp", "void"): "retail's callers need it",
                    ("func_00100010", "src/game/c.cpp", "void"): "no longer reported"}
        left, known, stale = decls.split_expected(rows, expected)
        self.assertEqual([r[2] for r in left], ["func_00100008"])
        self.assertEqual([r[2] for r in known], ["func_00100000"])
        self.assertEqual(stale, [("func_00100010", "src/game/c.cpp")])
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "t.tsv")
            with open(path, "w") as f:
                f.write("function\tfile\tdeclared\treason\nfunc_00100000\tsrc/game/a.cpp\tvoid\t\n")
            with self.assertRaises(SystemExit):
                decls.read_expected(path)

    def test_what_an_instruction_does_with_the_result(self):
        import decls
        use = lambda text, reg: decls.register_use(*decls.operands(text), reg)
        self.assertEqual(use("sw $v0, 0x10($s0)", "$v0"), "read")
        self.assertEqual(use("daddu $s0, $v0, $zero", "$v0"), "read")
        self.assertEqual(use("lw $v0, 0x10($s0)", "$v0"), "write")
        self.assertEqual(use("lw $a0, 0x0($v0)", "$v0"), "read")
        self.assertEqual(use("beqz $v0, .L00100000", "$v0"), "read")
        self.assertEqual(use("mfc1 $v0, $f0", "$f0"), "read")
        self.assertEqual(use("mtc1 $zero, $f0", "$f0"), "write")
        self.assertEqual(use("swc1 $f0, 0x4($s0)", "$f0"), "read")
        self.assertIsNone(use("addiu $v1, $zero, 0x1", "$v0"))

    def test_callers_prove_a_result(self):
        import decls
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "text.s"
            path.write_text("glabel func_00100000\n"
                            "    /* - */  jal        func_00200000\n"
                            "    /* - */   nop\n"
                            "    /* - */  sw         $v0, 0x0($s0)\n"
                            "    /* - */  jal        func_00200008\n"
                            "    /* - */   nop\n"
                            "    /* - */  addiu      $v0, $zero, 0x1\n"
                            "    /* - */  jr         $ra\n"
                            "endlabel func_00100000\n")
            self.assertEqual(decls.result_uses(path), {"func_00200000": {"$v0"}})

    def _body(self, *lines):
        import decls
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "text.s"
            path.write_text("glabel func_00100000\n" + "".join(("  %s\n" if l.startswith(".L") else "    /* - */  %s\n") % l for l in lines)
                            + "endlabel func_00100000\n")
            return decls.function_bodies(path)["func_00100000"]

    def test_a_body_that_returns_a_value(self):
        import decls
        # Returns its first argument, set in the delay slot of the return.
        body = self._body("sw $a1, 0x0($a0)", "jr $ra", " daddu $v0, $a0, $zero")
        self.assertTrue(decls.returns_value(body))
        # A constant set on one path and the other: both returned.
        body = self._body("beqz $a0, .L00100010", " nop", "b .L00100014", " addiu $v0, $zero, 0x1",
                          ".L00100010:", "daddu $v0, $zero, $zero", ".L00100014:", "jr $ra", " nop")
        self.assertTrue(decls.returns_value(body))
        # A float result in $f0.
        body = self._body("lwc1 $f0, 0x4($a0)", "jr $ra", " nop")
        self.assertTrue(decls.returns_value(body, "$f0"))
        self.assertFalse(decls.returns_value(body, "$v0"))

    def test_a_body_that_only_uses_v0_as_scratch(self):
        import decls
        # Read after it is written: a temporary.
        body = self._body("lw $v0, 0x0($a0)", "sw $v0, 0x4($a0)", "jr $ra", " nop")
        self.assertFalse(decls.returns_value(body))
        # An address built with lui, kept as a pointer for a loop.
        body = self._body("lui $v0, %hi(D_00200000)", "addiu $v0, $v0, %lo(D_00200000)", "jr $ra", " nop")
        self.assertFalse(decls.returns_value(body))
        # Overwritten by a call: the callee's result, not a value this body set.
        body = self._body("addiu $v0, $zero, 0x1", "jal func_00200000", " nop", "jr $ra", " nop")
        self.assertFalse(decls.returns_value(body))
        # Set on one path only.
        body = self._body("beqz $a0, .L00100010", " nop", "addiu $v0, $zero, 0x1", ".L00100010:", "jr $ra", " nop")
        self.assertFalse(decls.returns_value(body))
        # A branch-likely runs its slot only when taken: the fall-through keeps the compare's value.
        body = self._body("sltiu $v0, $a0, 0x4", "bnel $v0, $zero, .L00100000", " addiu $v0, $zero, 0x60",
                          "jr $ra", " nop")
        self.assertFalse(decls.returns_value(body))
        # The VU0 move reads $v0.
        body = self._body("mfc1 $v0, $f0", "qmtc2.ni $v0, $vf2", "jr $ra", " nop")
        self.assertFalse(decls.returns_value(body))


class RegdiffTest(unittest.TestCase):
    """matching/tools/regdiff.py tells a register-only difference from one in the code."""

    def test_the_four_verdicts(self):
        import regdiff
        retail = [("00851021", "addu v0,a0,a1"), ("03e00008", "jr ra"), ("24420001", "addiu v0,v0,1")]
        self.assertEqual(regdiff.classify(retail, retail)[0], "EXACT")
        regs = [("00a41021", "addu v0,a1,a0"), ("03e00008", "jr ra"), ("24630001", "addiu v1,v1,1")]
        self.assertEqual(regdiff.classify(regs, retail)[0], "registers")
        moved = [retail[2], retail[0], retail[1]]
        self.assertEqual(regdiff.classify(moved, retail)[0], "order")
        other = [retail[0], retail[1], ("24420002", "addiu v0,v0,2")]
        self.assertEqual(regdiff.classify(other, retail), ("code", 2, 3))


class CompilerTagTest(unittest.TestCase):
    """`compiler` marks Sony's library code; config/cflags.tsv builds it with Sony's compiler."""

    def test_a_64_bit_save_in_the_prologue_is_tagged_and_does_not_block(self):
        lines = ["addiu $sp, $sp, -0x20", "sd $ra, 0x18($sp)", "sd $s0, 0x10($sp)", "jal func_00100000", "jr $ra"]
        self.assertIn("compiler", todo.tags_of(lines, "function"))
        self.assertEqual(todo.blocker(todo.tags_of(lines, "function")), "none")

    def test_an_sq_save_or_a_late_sd_is_not_the_compiler_blocker(self):
        self.assertNotIn("compiler", todo.tags_of(["addiu $sp, $sp, -0x10", "sq $ra, 0x0($sp)", "jr $ra"], "function"))
        late = ["nop"] * todo.PROLOGUE + ["sd $ra, 0x18($sp)"]
        self.assertNotIn("compiler", todo.tags_of(late, "function"))

    def test_its_other_tags_decide(self):
        self.assertEqual(todo.blocker({"compiler", "rodata", "jtbl"}), "jtbl")
        self.assertEqual(todo.blocker({"compiler", "vu"}), "vu")

    def test_the_library_files_name_sonys_compiler(self):
        import compile as cc
        # Sony's release, in its Windows build or (the toolchain's runtime) its Linux build.
        for path in sorted((versions.ROOT / "src" / "sdk").glob("*.cpp")):
            self.assertIn(cc.row_for(path)[1], ("2.9-ee-991111", "2.9-ee-991111-01"), path.name)
        self.assertEqual(cc.row_for(versions.ROOT / "src" / "game" / "00100000.cpp")[1], "2.95.3")


class NonmatchingTest(unittest.TestCase):
    """A near miss's verdict line, and the share of retail's bytes the report credits it with."""

    def verdict(self, line):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "func_00100000.cpp"
            path.write_text(nonmatching.SPDX + "\n" + line + "\nvoid func_00100000(void) {}\n")
            return nonmatching.verdict(path), nonmatching.share(path)

    def test_bytes_give_their_share(self):
        self.assertEqual(self.verdict("// BYTES 196/208 (94.2%), checked 2026-11-01"),
                         ((196, 208, "2026-11-01"), 100.0 * 196 / 208))

    def test_another_size_or_a_broken_file_gives_nothing(self):
        self.assertEqual(self.verdict("// SIZE 216/208, checked 2026-11-01")[1], 0.0)
        self.assertEqual(self.verdict("// BROKEN, checked 2026-11-01")[1], 0.0)

    def test_a_near_miss_stays_below_a_match(self):
        self.assertLess(self.verdict("// BYTES 208/208 (100.0%), checked 2026-11-01")[1], 100.0)

    def test_no_verdict_line(self):
        self.assertEqual(self.verdict("// some note"), (None, 0.0))

    def test_writing_a_verdict_replaces_the_old_one(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "func_00100000.cpp"
            path.write_text(nonmatching.SPDX + "\n// BYTES 1/8 (12.5%), checked 2026-10-01\n// note\n")
            nonmatching.write_verdict(path, "// BYTES 6/8 (75.0%), checked 2026-11-01")
            self.assertEqual(path.read_text().splitlines(),
                             [nonmatching.SPDX, "// BYTES 6/8 (75.0%), checked 2026-11-01", "// note"])


class PermuteTest(unittest.TestCase):
    LINES = ["void f(S* s)", "{", "    s->a = 1; /*P*/", "    s->b = 2; /*P*/", "    g(s);", "    s->c = 3;",
             "    s->d = 4;", "    if (s->a) {", "        return;", "    }", "}"]

    def test_marked_lines_form_runs(self):
        self.assertEqual(permute.groups(self.LINES, auto=False), [[2, 3]])

    def test_auto_takes_runs_of_simple_statements(self):
        self.assertEqual(permute.groups(self.LINES, auto=True), [[2, 3, 4, 5, 6]])

    def test_auto_stays_in_the_function(self):
        lines = ["void g(S* s)", "{", "    s->x = 1;", "    s->y = 2;", "}"] + self.LINES
        within = permute.function_lines(lines, "f", "us")
        self.assertEqual(within, (5, 16))
        self.assertEqual(permute.groups(lines, auto=True, within=within), [[7, 8, 9, 10, 11]])

    def test_every_order_is_tried(self):
        got = {tuple(c[2:4]) for c in permute.orders(self.LINES, [[2, 3]])}
        self.assertEqual(got, {("    s->a = 1; /*P*/", "    s->b = 2; /*P*/"), ("    s->b = 2; /*P*/", "    s->a = 1; /*P*/")})


class StructReturnTest(unittest.TestCase):
    def test_struct_pointer_return_is_a_definition(self):
        text = "struct Node_2003F8 *func_002003F8(struct Node_2003F8 *self, s32 a1) {\n    return self;\n}\n"
        self.assertEqual([m.group(1) for m in version_units.DEFINITION.finditer(text)], ["func_002003F8"])

    def test_struct_definitions_are_not(self):
        text = "struct Node_2003F8 {\n    s32 f0;\n};\nstruct Pad_1 *func_00100000(void);\n"
        self.assertEqual([m.group(1) for m in version_units.DEFINITION.finditer(text)], [])


class DecodedListingTest(unittest.TestCase):
    def test_raw_sqrt_word_is_named(self):
        # sqrt.s $f0, $f0 is 0x46000004 (little-endian bytes 04 00 00 46 in the listing)
        self.assertEqual(todo.decoded("    /* 1 2 04000046 */  c1         0x4").split()[0], "sqrt.s")
        self.assertEqual(todo.decoded("    /* 1 2 00000046 */  c1         0x0").split()[0], "c1")

    def test_other_lines_are_unchanged(self):
        self.assertEqual(todo.decoded("    /* 1 2 00000000 */  nop"), "nop")


class DefinitionTest(unittest.TestCase):
    def names(self, text):
        return [m.group(1) for m in version_units.definitions(text)]

    def test_definitions_and_declarations(self):
        text = ("s32 func_00100008(void* a, s32 b);\n"
                "void func_00100010(void) {}\n"
                "\n"
                "s32 func_00100018(u8* bits, s32 index)\n"
                "{\n"
                "    s32 mask = 1 << (index & 7);\n"
                "    return bits[index / 8] & mask;\n"
                "}\n"
                "struct __attribute__((aligned(16))) Quad_100018 {\n"
                "    s32 a, b, c, d;\n"
                "};\n"
                "u32 func_0010001C(u32 i) { if (i >= 10) return 0; return i; }\n"
                "void* func_00100020(void* self,\n"
                "                    s32 n)\n"
                "{\n"
                "    return self;\n"
                "}\n")
        # A one-line definition does not swallow the one after it, and a struct
        # with an attribute in front of its name is not a function; a one-line
        # definition with statements in its body is one.
        self.assertEqual(self.names(text), ["func_00100010", "func_00100018", "func_0010001C", "func_00100020"])

    def test_declaration_over_several_lines_is_not_a_definition(self):
        text = ("void func_0020CAF8(void* self, s32 a, s32 b,\n"
                "                   s32 c, s32 d);\n"
                "void func_0020C3F0(void* self,\n"
                "                   s32 n)\n"
                "{\n"
                "    func_0020CAF8(self, n, 0, 0, 0);\n"
                "}\n")
        self.assertEqual([m.group(1) for m in version_units.definitions(text)], ["func_0020C3F0"])

    def test_a_class_constructor_is_not_a_function_of_ours(self):
        text = ("Ctor_1E4E38::Ctor_1E4E38()\n{\n    f4 = 0;\n}\n"
                "void Node_100000::func_00100000(s32 n)\n{\n}\n")
        self.assertEqual([m.group(1) for m in version_units.definitions(text)], ["func_00100000"])


class CaseLabelTest(unittest.TestCase):
    def test_only_labels_inside_c_functions_are_provided(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d)
            (data / "rodata.s").write_text(".word .L00136628\n.word .L00200000\n")
            got = rebuild.case_labels([(0x1365F0, 0x58)], data)
        self.assertEqual(got, {".L00136628": 0x136628})


class RodataGlobalTest(unittest.TestCase):
    def test_a_named_constant_has_a_section_of_its_own(self):
        self.assertTrue(check.RODATA_GLOBAL.match(".rodata.D_00219668"))
        self.assertFalse(check.RODATA_GLOBAL.match(".rodata"))
        self.assertFalse(check.RODATA_GLOBAL.match(".rodata.str1"))


class WholeFileTest(unittest.TestCase):
    def test_an_address_in_a_whole_file_belongs_to_it(self):
        rows = {"src/game/value.cpp": {"text": 0x11AE78, "end": 0x11C128, "rodata": 0x2492F0,
                                       "data": 0x25C250, "bss": None, "except": None}}
        with mock.patch.object(layout_tables, "whole_files", return_value=rows):
            self.assertEqual(todo.source_of(0x11C0A8), "src/game/value.cpp")


class MapFixesTest(unittest.TestCase):
    US = [("func_A", 0x100, 24, "code", "a"), ("func_B", 0x118, 172, "code", "b")]
    EU = [("func_C", 0x200, 112, "code", "c"), ("func_D", 0x270, 516, "code", "d")]

    def test_a_fix_swaps_two_pairs_that_position_got_wrong(self):
        pairs = inventory.pair(self.EU, self.US)
        self.assertEqual([(e[0], u[0], how) for e, u, how in pairs],
                         [("func_C", "func_A", "order-size"), ("func_D", "func_B", "order-size")])
        fixed = inventory.apply_fixes(pairs, self.US, {"func_C": "func_B", "func_D": "func_A"})
        self.assertEqual([(e[0], u[0], how) for e, u, how in fixed],
                         [("func_C", "func_B", "fixed"), ("func_D", "func_A", "fixed")])

    def test_a_us_function_paired_twice_is_refused(self):
        pairs = inventory.pair(self.EU, self.US)
        with self.assertRaises(SystemExit):
            inventory.apply_fixes(pairs, self.US, {"func_C": "func_B"})


class MovedPairingTest(unittest.TestCase):
    """inventory.moved and inventory.drop_implausible: what position gets wrong."""

    def test_a_function_that_moved_is_paired_by_its_code(self):
        us = [("func_A", 0x100, 40, "code", "a"), ("func_B", 0x128, 40, "code", "b")]
        eu = [("func_X", 0x100, 44, "code", "x"), ("func_Y", 0x12C, 40, "code", "y")]
        pairs = [(eu[0], us[0], "order"), (eu[1], us[1], "order")]
        core_us = {"func_A": "1", "func_B": "2"}
        core_eu = {"func_X": "2", "func_Y": "1"}
        out = inventory.moved(pairs, us, core_us, core_eu)
        self.assertEqual([(e[0], u[0], how) for e, u, how in out],
                         [("func_X", "func_B", "moved"), ("func_Y", "func_A", "moved")])

    def test_two_unpaired_functions_are_left_to_similar(self):
        us = [("func_A", 0x100, 40, "code", "a")]
        eu = [("func_X", 0x100, 40, "code", "x")]
        out = inventory.moved([(eu[0], None, "none")], us, {"func_A": "1"}, {"func_X": "1"})
        self.assertEqual([(e[0], u, how) for e, u, how in out], [("func_X", None, "none")])

    def test_a_pair_by_position_of_very_different_sizes_is_dropped(self):
        us = [("func_A", 0x100, 4, "code", "a"), ("func_B", 0x104, 100, "code", "b")]
        eu = [("func_X", 0x100, 644, "code", "x"), ("func_Y", 0x384, 120, "code", "y")]
        pairs = [(eu[0], us[0], "order-size"), (eu[1], us[1], "order-size")]
        out = inventory.drop_implausible(pairs)
        self.assertEqual([(e[0], u and u[0], how) for e, u, how in out],
                         [("func_X", None, "none"), ("func_Y", "func_B", "order-size")])


class SimilarPairingTest(unittest.TestCase):
    """inventory.similar: unpaired functions between paired neighbors, by shape and callees."""

    BODY = ["addiu $sp, $sp, -N", "sq $ra, N($sp)", "jal N", "nop ", "lw $v0, N($a0)", "addu $v0, $v0, $a1",
            "lq $ra, N($sp)", "jr $ra", "addiu $sp, $sp, N", "nop "]

    def rows(self):
        us = [("func_A", 0x100, 40, "code", "a"), ("func_B", 0x128, 40, "code", "b"), ("func_C", 0x150, 40, "code", "c")]
        eu = [("func_A", 0x100, 40, "code", "a"), ("func_X", 0x128, 44, "code", "x"), ("func_C", 0x154, 40, "code", "c")]
        pairs = [(eu[0], us[0], "fingerprint"), (eu[1], None, "none"), (eu[2], us[2], "fingerprint")]
        return us, pairs

    def test_a_changed_copy_between_paired_neighbors_is_paired(self):
        us, pairs = self.rows()
        us_body = {"func_B": (self.BODY, ["func_A"])}
        eu_body = {"func_X": (self.BODY[:4] + ["lw $v0, N($a0)", "sll $v0, $v0, N"] + self.BODY[5:], ["func_A"])}
        out = inventory.similar(pairs, us, eu_body, us_body)
        self.assertEqual([(e[0], u and u[0], how) for e, u, how in out],
                         [("func_A", "func_A", "fingerprint"), ("func_X", "func_B", "similar"),
                          ("func_C", "func_C", "fingerprint")])

    def test_different_code_is_left_unpaired(self):
        us, pairs = self.rows()
        other = ["mtc1 $a0, $f0", "mul.s $f0, $f0, $f0", "jr $ra", "nop "] * 2
        out = inventory.similar(pairs, us, {"func_X": (other, [])}, {"func_B": (self.BODY, [])})
        self.assertEqual(out[1][1], None)

    def test_other_callees_are_left_unpaired(self):
        us, pairs = self.rows()
        out = inventory.similar(pairs, us, {"func_X": (self.BODY, ["func_C"])}, {"func_B": (self.BODY, ["func_A"])})
        self.assertEqual(out[1][1], None)

    def test_a_copy_outside_the_neighbors_window_is_left_unpaired(self):
        us, pairs = self.rows()
        pairs[1] = (("func_X", 0x200, 44, "code", "x"), None, "none")
        out = inventory.similar(pairs, us, {"func_X": (self.BODY, [])}, {"func_B": (self.BODY, [])})
        self.assertEqual(out[1][1], None)

    def test_two_equally_good_candidates_are_not_guessed(self):
        us, pairs = self.rows()
        pairs.insert(2, (("func_Y", 0x140, 44, "code", "y"), None, "none"))
        eu_body = {"func_X": (self.BODY, []), "func_Y": (self.BODY, [])}
        out = inventory.similar(pairs, us, eu_body, {"func_B": (self.BODY, [])})
        self.assertEqual([u for _, u, _ in out[1:3]], [None, None])


class AsmFuncTest(unittest.TestCase):
    @staticmethod
    def line(addr, word, text):
        # a listing line as splat writes it; the words are invented, not the game's
        return "    /" + "* %X %08X %s *" % (addr - 0xFF000, addr, word) + "/  " + text

    def setUp(self):
        self.listing = "\n".join([
            ".align 3", "nonmatching func_00100010, 0x10", "", "glabel func_00100010",
            self.line(0x100010, "11111111", "lw         $v0, 0x10($a0)"),
            self.line(0x100014, "22222222", "addiu      $t0, $zero, 0x1"),
            self.line(0x100018, "11223344", "vsub.xyzw  $vf1, $vf0, $vf0"),
            self.line(0x10001C, "33333333", "jr         $ra"),
            "endlabel func_00100010", self.line(0x100020, "00000000", "nop"), ""])

    def test_the_function_is_its_label_to_its_size(self):
        lines, size = asm_func.function_lines(self.listing, "func_00100010")
        self.assertEqual(size, 16)
        self.assertEqual(len(lines), 4)

    def test_registers_are_numbers_with_the_64_bit_names(self):
        out = asm_func.source(self.listing, "func_00100010")
        self.assertIn("lw         $2, 0x10($4)", out)
        self.assertIn("addiu      $12, $0, 0x1", out)
        self.assertIn("jr         $31", out)
        self.assertIn("\t.size\tfunc_00100010, 16", out)

    def test_a_vu0_instruction_is_written_as_its_word(self):
        out = asm_func.source(self.listing, "func_00100010")
        self.assertIn(".word\t0x44332211", out)

    def test_included_names_come_from_the_source(self):
        self.assertEqual(asm_func.included("INCLUDE_ASM(func_00100010);\nvoid f();\n INCLUDE_ASM( func_00100020 );"),
                         ["func_00100010", "func_00100020"])

    def test_a_jump_table_target_is_a_plain_label(self):
        self.assertEqual(asm_func.numeric("  jlabel .L00100014"), "  .L00100014:")

    def test_read_only_data_keeps_its_case_labels_and_writes_other_words(self):
        listing = "\n".join([
            ".align 3", "nonmatching jtbl_00200000", "", "dlabel jtbl_00200000",
            "    /" + "* 100000 00200000 14001000 *" + "/ .word .L00100014",
            "    /" + "* 100004 00200004 0000803F *" + "/ .float 1",
            "enddlabel jtbl_00200000", ""])
        out = asm_func.rodata_source(listing, "jtbl_00200000")
        self.assertIn("\t.align\t4", out)  # a jump table is aligned to 16, whatever splat wrote
        self.assertIn("\t.word\t.L00100014", out)
        self.assertIn("\t.word\t0x3F800000", out)
        self.assertIn("\t.size\tjtbl_00200000, 8", out)
        other = asm_func.rodata_source(listing.replace("jtbl_00200000", "D_00200008").replace(
            "00200000 14", "00200008 14"), "D_00200008")
        self.assertIn("\t.align\t3", other)  # aligned as its address is, whatever splat wrote

    def test_data_bytes_are_written_and_sized(self):
        listing = "\n".join(["nonmatching D_00260001", "", "dlabel D_00260001",
                              "    /" + "* 100001 00260001 *" + "/ .byte 0x80",
                              "    /" + "* 100002 00260002 *" + "/ .byte 0x10",
                              "enddlabel D_00260001", ""])
        out = asm_func.rodata_source(listing, "D_00260001")
        self.assertIn("\t.byte\t0x80", out)
        self.assertEqual(asm_func.label_size(listing, "D_00260001"), 2)
        self.assertEqual(asm_func.included_data("INCLUDE_DATA(D_00260001);\n"), ["D_00260001"])

    def test_read_only_data_without_an_align_takes_gcc_s(self):
        words = ["    /" + "* 100000 0020000%X 00000000 *" % i + "/ .word 0x00000000" for i in (0, 4)]
        listing = "\n".join(["nonmatching D_00200008", "", "dlabel D_00200008"] + words + ["enddlabel D_00200008", ""])
        self.assertIn("\t.align\t3", asm_func.rodata_source(listing, "D_00200008"))  # 8 bytes at 8
        one = "\n".join(["nonmatching D_00200004", "", "dlabel D_00200004", words[0], "enddlabel D_00200004", ""])
        self.assertIn("\t.align\t2", asm_func.rodata_source(one, "D_00200004"))


if __name__ == "__main__":
    unittest.main()
