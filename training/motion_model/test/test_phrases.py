import pathlib

import pytest

from motion_model.captions import Phrases

FILES = sorted((pathlib.Path(__file__).resolve().parents[3] / "data/motion/captions").glob("*.phrases.json"))


@pytest.mark.parametrize("path", FILES, ids=lambda path: path.name)
def test_phrase_files_read_and_start_with_a_verb(path):
    phrases = Phrases.read(path)
    assert path.name == f"{phrases.source}.phrases.json"
    for _, wordings in phrases.movements:
        for wording in wordings:
            assert all(clause and clause[0].islower() for clause in wording)
            assert not wording[0].startswith("and ")


def test_a_style_joins_a_way_to_go():
    phrases = Phrases.read(next(path for path in FILES if path.name.startswith("100style")))
    assert phrases.movement("Robot_BW") == (("walk backward",),)
    assert phrases.manner("Robot_BW") == "like a robot"
    assert phrases.manner("Neutral_BW") is None
