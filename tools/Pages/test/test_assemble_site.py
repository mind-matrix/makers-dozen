"""Tests of the site that `assemble_site.py` puts together."""

import gzip
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import assemble_site  # noqa: E402


@pytest.fixture
def sources(tmp_path: Path) -> dict[str, Path]:
    """Both creators' programs and licences, and data like the Character Creator's, a few bytes each."""
    examples = tmp_path / "examples"
    for directory, program in (("CharacterCreator", "character-creator"), ("VehicleCreator", "vehicle-creator")):
        web = examples / directory / "web"
        (web / "release").mkdir(parents=True)
        for suffix in ("html", "js", "wasm"):
            (web / "release" / f"{program}.{suffix}").write_text(f"{program} {suffix}")
        (web / "licences.txt").write_text(f"terms of {program}")
    data = tmp_path / "data"
    (data / "export").mkdir(parents=True)
    (data / "body.mdca").write_bytes(b"MDCA")
    (data / "export" / "licences.txt").write_text("terms of the characters")
    (data / "README.md").write_text("notes")
    return {"examples": examples, "data": data}


def assemble(sources: dict[str, Path], output: Path) -> int:
    options = [f"--{name}={path}" for name, path in sources.items()]
    return assemble_site.main([*options, f"--output={output}"])


@pytest.mark.parametrize(
    ("directory", "program"), [("CharacterCreator", "character-creator"), ("VehicleCreator", "vehicle-creator")])
def test_each_page_stands_beside_its_program_and_licences(
        sources: dict[str, Path], tmp_path: Path, directory: str, program: str) -> None:
    site = tmp_path / "site"
    assert assemble(sources, site) == 0
    creator = site / directory
    assert (creator / "index.html").read_text() == f"{program} html"
    assert (creator / f"{program}.js").read_text() == f"{program} js"
    assert (creator / f"{program}.wasm").read_text() == f"{program} wasm"
    assert (creator / "licences.txt").read_text() == f"terms of {program}"


def test_the_characters_data_stands_beside_their_page_alone(sources: dict[str, Path], tmp_path: Path) -> None:
    site = tmp_path / "site"
    assert assemble(sources, site) == 0
    creator = site / "CharacterCreator"
    assert gzip.decompress((creator / "data" / "body.mdca").read_bytes()) == b"MDCA"
    assert not (creator / "data" / "README.md").exists()
    assert not (site / "VehicleCreator" / "data").exists()


def test_the_licences_of_the_characters_are_served(sources: dict[str, Path], tmp_path: Path) -> None:
    site = tmp_path / "site"
    assert assemble(sources, site) == 0
    assert (site / "CharacterCreator" / "data" / "export" / "licences.txt").read_text() == "terms of the characters"


@pytest.mark.parametrize("missing", ["licences.txt", "release/vehicle-creator.wasm"])
def test_there_is_no_site_without_a_creators_program_or_licences(
        sources: dict[str, Path], tmp_path: Path, missing: str) -> None:
    (sources["examples"] / "VehicleCreator" / "web" / missing).unlink()
    assert assemble(sources, tmp_path / "site") == 1


def test_an_output_that_holds_something_is_refused(sources: dict[str, Path], tmp_path: Path) -> None:
    site = tmp_path / "site"
    site.mkdir()
    (site / "kept.txt").write_text("kept")
    with pytest.raises(SystemExit):
        assemble(sources, site)
    assert (site / "kept.txt").read_text() == "kept"
