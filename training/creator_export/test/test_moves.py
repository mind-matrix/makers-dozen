import pathlib

import numpy as np
import pytest

from container import read_arrays
from moves import Frame, Path, Track, facing, unhurried
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "creator"
LOOPS = ("swordHold", "rifleCarry", "rifleAim", "crateCarry")


@pytest.fixture(scope="module")
def moves():
    return read_arrays(DATA / "items" / "moves.mdca")


def test_a_track_passes_its_keys_and_rests_at_both_ends():
    track = Track({0.0: (0.0,), 0.5: (1.0,), 1.0: (3.0,)})

    np.testing.assert_allclose([track(time)[0] for time in (0.0, 0.5, 1.0)], [0.0, 1.0, 3.0], atol=1e-9)
    assert track(0.01)[0] < 0.002
    assert track(0.99)[0] > 2.998


def test_a_track_never_goes_past_its_keys():
    track = Track({0.0: (0.0,), 0.2: (1.0,), 0.8: (1.0,), 1.0: (0.4,)})

    values = [track(time)[0] for time in np.linspace(0.0, 1.0, 101)]

    assert min(values) >= -1e-9
    assert max(values) <= 1.0 + 1e-9


def test_a_path_faces_as_its_keys_do():
    start, end = facing((0, 0, 0), (0, 0, 1), (0, 1, 0)), facing((1, 0, 0), (1, 0, 0), (0, 1, 0))
    path = Path({0.0: start, 1.0: end})

    for time, key in ((0.0, start), (1.0, end)):
        np.testing.assert_allclose(path(time).place, key.place, atol=1e-9)
        np.testing.assert_allclose(path(time).turn.as_matrix(), key.turn.as_matrix(), atol=1e-9)


def test_a_frame_undone_leads_back():
    frame = facing((0.3, -0.2, 0.9), (1, 2, 3), (0, 1, 0))

    back = frame @ frame.undone()

    np.testing.assert_allclose(back.place, np.zeros(3), atol=1e-12)
    np.testing.assert_allclose(back.turn.as_matrix(), np.eye(3), atol=1e-12)
    assert isinstance(back, Frame)


def test_leaves_the_timing_of_slow_hands_alone():
    places = np.linspace((0.0, 0.0, 0.0), (0.5, 0.0, 0.0), RATE + 1)[:, None]

    np.testing.assert_allclose(unhurried(places, 2.0), np.arange(RATE + 1) / RATE, atol=1e-9)


def test_gives_fast_hands_more_time():
    places = np.linspace((0.0, 0.0, 0.0), (4.0, 0.0, 0.0), RATE + 1)[:, None]

    due = unhurried(places, 2.0)

    assert (np.linalg.norm(np.diff(places[:, 0], axis=0), axis=1) / np.diff(due)).max() == pytest.approx(2.0, rel=0.01)


@pytest.mark.parametrize("name", LOOPS)
def test_what_holds_an_item_loops_without_a_jump(moves, name):
    turns = moves[f"{name}Turns"].astype(float)
    turns = turns.reshape(len(turns), -1, 4)
    turns /= np.linalg.norm(turns, axis=2, keepdims=True)

    apart = np.degrees(2.0 * np.arccos(np.clip(np.abs((turns[0] * turns[-1]).sum(axis=1)), 0.0, 1.0)))

    assert apart.max() < 1.0
