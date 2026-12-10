# SPDX-License-Identifier: CC0-1.0
"""The build of the game reads nothing of the matching build (matching/README.md).

`make` runs tools/build.py. Every module it imports, directly or through another, must be one of
tools/, and none may name a path under matching/ (its tools, tables, discs or output) or put its
tools on the import path. The matching build builds on these modules, never the other way round.
"""
import ast
import re
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent / "tools"
STDLIB = set(sys.stdlib_module_names)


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


class SeparationTest(unittest.TestCase):
    def test_the_build_imports_only_the_shared_tools(self):
        missing = sorted(name for name, path in closure("build").items() if not path.exists())
        self.assertEqual(missing, [], "tools/build.py imports modules that are not in tools/")

    def test_the_build_never_names_the_matching_flow(self):
        for name, path in sorted(closure("build").items()):
            text = path.read_text()
            self.assertIsNone(re.search(r"matching/|[\"']matching[\"']", text),
                              "tools/%s.py names a path of the matching build" % name)


if __name__ == "__main__":
    unittest.main()
