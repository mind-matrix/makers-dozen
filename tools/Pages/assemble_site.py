#!/usr/bin/env python3
"""Assembles the GitHub Pages site: the Character Creator with its data, and a page that leads to it.

Layout of the output directory:
  index.html                       Leads to the Character Creator
  CharacterCreator/index.html      The Character Creator's page, beside its script and WebAssembly
  CharacterCreator/data/...        `data/creator` without what only bakes read, its arrays compressed with gzip

Exit status: 0 on success, 1 when an input is missing, 2 for bad arguments.
"""

import argparse
import gzip
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = ("character-creator.html", "character-creator.js", "character-creator.wasm")
ARRAYS = ".mdca"
AS_THEY_ARE = (".png", ".jpg", ".blend")
LANDING = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="refresh" content="0; url=CharacterCreator/">
<title>MakersDozen</title>
</head>
<body>
<p><a href="CharacterCreator/">Open the Character Creator</a></p>
</body>
</html>
"""


class SiteError(Exception):
    """An input the site needs is missing."""


def copy_program(program: Path, output: Path) -> None:
    """Copies the page, its script and its WebAssembly from the directory `program`."""
    for name in PROGRAM:
        source = program / name
        if not source.is_file():
            raise SiteError(f"{source} is missing")
        shutil.copyfile(source, output / ("index.html" if source.suffix == ".html" else name))


def copy_data(data: Path, output: Path) -> None:
    """Copies the arrays under `data` compressed, and the pictures and the blank Blender file as they are."""
    files = [path for path in sorted(data.rglob("*")) if path.suffix in (ARRAYS, *AS_THEY_ARE)]
    if not files:
        raise SiteError(f"{data} holds no data")
    for source in files:
        target = output / source.relative_to(data)
        target.parent.mkdir(parents=True, exist_ok=True)
        if source.suffix == ARRAYS:
            target.write_bytes(gzip.compress(source.read_bytes(), compresslevel=9, mtime=0))
        else:
            shutil.copyfile(source, target)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--program", type=Path, default=ROOT / "examples/CharacterCreator/web/release")
    parser.add_argument("--data", type=Path, default=ROOT / "data/creator")
    parser.add_argument("--output", type=Path, required=True, help="a directory that is new or empty")
    arguments = parser.parse_args()
    creator = arguments.output / "CharacterCreator"
    if arguments.output.exists() and any(arguments.output.iterdir()):
        parser.error(f"{arguments.output} is not empty")
    creator.mkdir(parents=True)
    try:
        copy_program(arguments.program, creator)
        copy_data(arguments.data, creator / "data")
    except SiteError as error:
        print(f"assembleSiteFailed: {error}", file=sys.stderr)
        return 1
    (arguments.output / "index.html").write_text(LANDING, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
