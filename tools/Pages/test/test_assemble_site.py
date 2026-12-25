"""Tests of the site that `assemble_site.py` puts together."""

import gzip
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import assemble_site  # noqa: E402


@pytest.fixture
def sources(tmp_path: Path) -> dict[str, Path]:
    """A program, licences and data like the Character Creator's, a few bytes each."""
    program = tmp_path / "program"
    program.mkdir()
    for suffix in ("html", "js", "wasm"):
        (program / f"character-creator.{suffix}").write_text(suffix)
    licences = tmp_path / "licences.txt"
    licences.write_text("terms of the program")
    data = tmp_path / "data"
    (data / "export").mkdir(parents=True)
    (data / "body.mdca").write_bytes(b"MDCA")
    (data / "export" / "licences.txt").write_text("terms of the characters")
    (data / "README.md").write_text("notes")
    return {"program": program, "licences": licences, "data": data}


def assemble(sources: dict[str, Path], output: Path) -> int:
    options = [f"--{name}={path}" for name, path in sources.items()]
    return assemble_site.main([*options, f"--output={output}"])


def test_the_page_stands_beside_its_program_and_data(sources: dict[str, Path], tmp_path: Path) -> None:
    site = tmp_path / "site"
    assert assemble(sources, site) == 0
    creator = site / "CharacterCreator"
    assert (creator / "index.html").read_text() == "html"
    assert (creator / "character-creator.wasm").read_text() == "wasm"
    assert gzip.decompress((creator / "data" / "body.mdca").read_bytes()) == b"MDCA"
    assert not (creator / "data" / "README.md").exists()


def test_the_licences_of_the_program_and_of_the_characters_are_served(sources: dict[str, Path], tmp_path: Path) -> None:
    site = tmp_path / "site"
    assert assemble(sources, site) == 0
    assert (site / "CharacterCreator" / "licences.txt").read_text() == "terms of the program"
    assert (site / "CharacterCreator" / "data" / "export" / "licences.txt").read_text() == "terms of the characters"


def test_there_is_no_site_without_the_licences(sources: dict[str, Path], tmp_path: Path) -> None:
    sources["licences"].unlink()
    assert assemble(sources, tmp_path / "site") == 1


def test_an_output_that_holds_something_is_refused(sources: dict[str, Path], tmp_path: Path) -> None:
    site = tmp_path / "site"
    site.mkdir()
    (site / "kept.txt").write_text("kept")
    with pytest.raises(SystemExit):
        assemble(sources, site)
    assert (site / "kept.txt").read_text() == "kept"
