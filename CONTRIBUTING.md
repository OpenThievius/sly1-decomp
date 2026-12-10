# Contributing

Thank you for wanting to help. Two files hold the rules: [AGENTS.md](AGENTS.md), which serves
people and agents equally, and [LEGAL.md](LEGAL.md). Matching work has rules of its own on top:
[matching/AGENTS.md](matching/AGENTS.md).

## In four steps

1. Get the compiler ready and build the game ([README](README.md#building-the-game),
   [docs/TOOLCHAIN.md](docs/TOOLCHAIN.md)). For matching work, also your own disc and the
   Python tools ([matching/README.md](matching/README.md)).
2. Choose a task from [docs/ROADMAP.md](docs/ROADMAP.md). During the project's setup phase, the
   build, the file split and qualifying the compiler come before single functions.
3. Run `make check` (the source checks, `python3 -m unittest discover -s tests` and
   `python3 tests/check_repository.py`); after a change to the matching build, also
   `python3 -m unittest discover -s matching/tests -t matching/tests`, and with your disc
   `python3 matching/tools/verify.py` after a change to `src/`.
4. Push a branch of your fork and open a pull request against `master`. State what you checked.

## Rules

| Rule | Details |
|---|---|
| Work things out yourself | Your sources are the retail executable of a disc you own and public hardware documentation; nothing is taken from anyone else's work. The toolchain's library archives may be read only as AGENTS.md's archive rule says. Not allowed: other decompilations or ports of this game, third-party code, the May 2002 prototype ([docs/PROTOTYPE.md](docs/PROTOTYPE.md)), Sony's SDK source, samples or headers, and leaked or NDA material. |
| Nothing proprietary | Game data, SDK files and toolchain files stay out of the repository, issues, pull requests and chats. That includes what a tool produced from your own disc. Use words to describe what you see. `tests/check_repository.py` has to pass. |
| CC0 1.0 | Contributing dedicates your work to the public domain under CC0 1.0 ([LICENSE](LICENSE)). Each new source file begins with `SPDX-License-Identifier: CC0-1.0`. |
| Plain, short docs | Use plain English and short sentences, with lists and tables where useful. If you cut a doc down, every number, path, command, decision and link must remain. |
| American spelling | Docs, comments, commit messages, tool output and readable names use American English: color, center, gray, initializer, normalize, behavior, license, canceled, labeled. The game's own text and quoted legal text stay as they are. |

## Commits

Messages follow [Conventional Commits](https://www.conventionalcommits.org/). The shape:

```
type(scope): short summary

What changed and why, wrapped at 72 columns, and what you verified.
```

- **Type** is one of `feat`, `fix`, `docs`, `refactor`, `perf`, `test`, `build`, `ci`, `revert`,
  `chore` (for regenerated files and imports) or `style` (for formatting alone).
- **Scope** names a part (`tools`, `config`, `docs`, `policy`, `progress`) or a version (`us`,
  `eu`). A narrower scope such as `us/splat` is fine.
- **Summary**: lower case, no final full stop, telling what the change does or what holds
  afterwards.
- **Body**: prose giving the change, the reason, and the commands you ran to check it along
  with their output.
- Each commit is one logical change and leaves the tools and checks working. Put large
  regenerated output into a commit of its own.
- Add no `Co-authored-by:` line or any other trailer crediting an AI tool.

Examples:

```
fix(tools): read the Mode 1 sectors of a raw CD image
feat(us): split SCUS_971.98 by source file
feat(us): func_0012A4C8 exact match
```

## Pull requests

- Keep each pull request to a single topic. Its title reads like a commit summary.
- List the commands you ran to verify it and what they gave.
- Leave out every generated or disc-derived file.

## Each other

A decompilation is a team effort. When you disagree, do it kindly and about the code, never
the person. Share your findings. Be patient with other people's work; a pull request often
cost someone an evening.

## AI assistants

Assistants are welcome, under the same rules. Whoever submits the work answers for it, however
it was produced, and must be able to explain it. An assistant also:

- pushes, opens pull requests or publishes only on request;
- reports its checks truthfully, including failures;
- follows [AGENTS.md](AGENTS.md).
