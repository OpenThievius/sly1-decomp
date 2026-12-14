# Contributing

Thank you for wanting to help. Two files hold the rules: [AGENTS.md](AGENTS.md), which serves
people and agents equally, and [LEGAL.md](LEGAL.md).

## In four steps

1. Get the compiler ready and build the game ([README](README.md#building-the-game),
   [docs/TOOLCHAIN.md](docs/TOOLCHAIN.md)).
2. Choose a task from [docs/ROADMAP.md](docs/ROADMAP.md).
3. Run `make check` (the source checks, `python3 -m unittest discover -s tests` and
   `python3 tests/check_repository.py`).
4. Push a branch of your fork and open a pull request against `master`. State what you checked.

## Rules

| Rule | Details |
|---|---|
| Work things out yourself | Your sources are the retail executable of a disc you own and public hardware documentation; nothing is taken from anyone else's work. The toolchain's library archives may be read only as AGENTS.md's archive rule says. Not allowed: other decompilations or ports of this game, third-party code, the May 2002 prototype ([matching/docs/PROTOTYPE.md](matching/docs/PROTOTYPE.md)), Sony's SDK source, samples or headers, and leaked or NDA material. |
| Nothing proprietary | Game data, SDK files and toolchain files stay out of the repository, issues, pull requests and chats. That includes what a tool produced from your own disc. Describe what you see in words. `tests/check_repository.py` has to pass. |
| CC0 1.0 | Contributing dedicates your work to the public domain under CC0 1.0 ([LICENSE](LICENSE)). Each new source file begins with `SPDX-License-Identifier: CC0-1.0`. |
| Plain, short docs | Use plain English and short sentences, with lists and tables where useful. When you shorten a doc, keep its facts: numbers, paths, commands, decisions and links. |
| American spelling | Docs, comments, commit messages, tool output and readable names use American English: color, center, gray, initializer, normalize, behavior, license, canceled, labeled. The game's own text and quoted legal text stay as they are. |

## Commits

Messages follow [Conventional Commits](https://www.conventionalcommits.org/). The shape:

```
type(scope): short summary

What changed and why, wrapped at 72 columns, and what you verified.
```

- **Type** is one of `feat`, `fix`, `docs`, `refactor`, `perf`, `test`, `build`, `ci`, `revert`,
  `chore` (for regenerated files and imports) or `style` (for formatting alone).
- **Scope** names a part (`tools`, `names`, `docs`, `matching`, `progress`) or a version (`us`,
  `eu`). A narrower scope such as `tools/vu` is fine.
- **Summary**: lower case, no final full stop, telling what the change does or what holds
  afterwards.
- **Body**: prose giving the change, the reason, and the commands you ran to check it along
  with their output.
- Each commit is one logical change and leaves the tools and checks working. Put large
  regenerated output into a commit of its own.
- Add no `Co-authored-by:` line or any other trailer crediting an AI tool.

Examples:

```
feat(tools): add a VU assembler, simulator and map of the microprograms
fix(eu): take the third kernel patch's handlers from the functions
feat(us): match ReadCycleCounter as C
```

## Pull requests

- Keep each pull request to a single topic. Its title reads like a commit summary.
- List the commands you ran to verify it and what they printed.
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
