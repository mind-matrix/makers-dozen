#!/usr/bin/env python3
"""Assembles the GitHub Pages site: the Character Creator with its data, the Vehicle Creator, and a landing page.

Layout of the output directory:
  index.html                       Leads to the Character Creator
  CharacterCreator/index.html      The Character Creator's page, beside its script, its WebAssembly and `licences.txt`
  CharacterCreator/data/...        `data/creator` without what only bakes read, its arrays compressed with gzip
  VehicleCreator/index.html        The Vehicle Creator's page, beside its script, its WebAssembly and `licences.txt`

Exit status: 0 on success, 1 when an input is missing, 2 for bad arguments.
"""

import argparse
import gzip
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = {"CharacterCreator": "character-creator", "VehicleCreator": "vehicle-creator"}
ARRAYS = ".mdca"
AS_THEY_ARE = (".png", ".jpg", ".blend", ".txt")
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


def copy_program(web: Path, program: str, output: Path) -> None:
    """Copies the page, the script and the WebAssembly of `program` from `web/release`, and `web/licences.txt`."""
    release = [web / "release" / f"{program}{suffix}" for suffix in (".html", ".js", ".wasm")]
    for source in (*release, web / "licences.txt"):
        if not source.is_file():
            raise SiteError(f"{source} is missing")
        shutil.copyfile(source, output / ("index.html" if source.suffix == ".html" else source.name))


def copy_data(data: Path, output: Path) -> None:
    """Copies the arrays under `data` compressed, and the pictures, texts and the blank Blender file as they are."""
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


def main(arguments: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--examples", type=Path, default=ROOT / "examples")
    parser.add_argument("--data", type=Path, default=ROOT / "data/creator")
    parser.add_argument("--output", type=Path, required=True, help="a directory that is new or empty")
    given = parser.parse_args(arguments)
    if given.output.exists() and any(given.output.iterdir()):
        parser.error(f"{given.output} is not empty")
    try:
        for directory, program in PROGRAMS.items():
            (given.output / directory).mkdir(parents=True)
            copy_program(given.examples / directory / "web", program, given.output / directory)
        copy_data(given.data, given.output / "CharacterCreator" / "data")
    except SiteError as error:
        print(f"assembleSiteFailed: {error}", file=sys.stderr)
        return 1
    (given.output / "index.html").write_text(LANDING, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
