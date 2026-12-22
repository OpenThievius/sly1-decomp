# baserom: your own discs

This folder holds images of discs you own. The file name does not matter. An
`.iso` works, and so does the `.img`/`.bin` from a raw CD dump. Git ignores
every file here apart from this README, so none of it is ever committed or
shared ([LEGAL.md](../../LEGAL.md)).

Run the setup script on this folder, or point it at another one:

```sh
python3 matching/tools/setup.py                  # every image in matching/baserom/
python3 matching/tools/setup.py ~/path/to/discs  # or wherever they are
```

For each image, `setup.py` reads `SYSTEM.CNF` to find the boot executable,
identifies the release by that file's SHA-1, and saves it in
`matching/baserom/<version>/`.

| Version | Written to | SHA-1 |
|---|---|---|
| `us` | `matching/baserom/us/SCUS_971.98` | `57dc305db57932ad3f1122966cdb695d2e62a47a` |
| `eu` | `matching/baserom/eu/SCES_509.17` | `f23240fc4a3efd463a5b3617b9250da4d5fe842c` |

Checksums of the full disc images live in
[matching/config/versions.json](../config/versions.json).

Other discs:

- The May 2002 prototype is detected and skipped. The project takes nothing
  from it ([matching/docs/PROTOTYPE.md](../docs/PROTOTYPE.md)).
- Any other release (Greatest Hits, other regions) is reported as unknown.
