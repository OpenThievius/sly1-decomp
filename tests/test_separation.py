# SPDX-License-Identifier: CC0-1.0
"""The build of the game reads nothing of the matching build (matching/README.md).

`make` runs the tools of tools/ its Makefile names. Every module they import, directly or through
another, must be one of tools/, and none may name a path under matching/ (its tools, tables,
discs or output) or put its tools on the import path. The matching build builds on these modules,
never the other way round. The Makefile, the linker scripts and the link lists name nothing under
matching/ either, and every file a version links is one of src/.
"""
import ast
import os
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / "tools"


def stdlib_modules():
    """The standard library's top-level module names: sys.stdlib_module_names from Python 3.10 on;
    before it, the interpreter's built-in modules and what its library folder (where os is) holds,
    site-packages, a third party's, aside."""
    if hasattr(sys, "stdlib_module_names"):
        return set(sys.stdlib_module_names)
    names = set(sys.builtin_module_names)
    lib = Path(os.__file__).parent
    for p in [*lib.iterdir(), *(lib / "lib-dynload").glob("*")]:
        if p.name != "site-packages" and (p.suffix in (".py", ".so", ".pyd") or (p / "__init__.py").exists()):
            names.add(p.name.split(".")[0])
    return names


STDLIB = stdlib_modules()


def imports(path):
    """The top-level module names a file imports, wherever in it the import statement is."""
    out = set()
    for node in ast.walk(ast.parse(path.read_text(), str(path))):
        if isinstance(node, ast.Import):
            out |= {a.name.split(".")[0] for a in node.names}
        elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
            out.add(node.module.split(".")[0])
    return out


def closure(start):
    """{module: its file} of every module `start` imports that is not the standard library's, and
    of start itself."""
    found, todo = {}, [start]
    while todo:
        name = todo.pop()
        if name in found or name in STDLIB:
            continue
        found[name] = TOOLS / ("%s.py" % name)
        if found[name].exists():
            todo += sorted(imports(found[name]))
    return found


def make_tools():
    """The modules of tools/ the Makefile runs."""
    return sorted(set(re.findall(r"tools/(\w+)\.py", (ROOT / "Makefile").read_text())))


class SeparationTest(unittest.TestCase):
    def test_the_build_imports_only_the_shared_tools(self):
        self.assertIn("compile", make_tools())
        for tool in make_tools():
            missing = sorted(name for name, path in closure(tool).items() if not path.exists())
            self.assertEqual(missing, [], "tools/%s.py imports modules that are not in tools/" % tool)

    def test_the_build_never_names_the_matching_flow(self):
        files = [ROOT / "Makefile"] + sorted((ROOT / "link").iterdir())
        for tool in make_tools():
            files += [path for _, path in sorted(closure(tool).items())]
        for path in files:
            self.assertIsNone(re.search(r"matching/|[\"']matching[\"']", path.read_text()),
                              "%s names a path of the matching build" % path.relative_to(ROOT))

    def test_each_version_links_only_files_of_src(self):
        sys.path.insert(0, str(TOOLS))
        import units
        for key in units.VERSIONS:
            files = units.link_list(key)
            self.assertTrue(files, key)
            for f in files:
                self.assertTrue(f.exists(), "link/%s.txt: %s does not exist" % (key, f))
                self.assertIn(ROOT / "src", f.parents, "link/%s.txt: %s is not in src/" % (key, f))


if __name__ == "__main__":
    unittest.main()
