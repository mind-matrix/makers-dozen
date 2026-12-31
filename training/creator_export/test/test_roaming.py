import json
import pathlib

import numpy as np
import pytest
from scipy.spatial.transform import Rotation

from container import read_arrays
from moves import Poser
from obstacle_moves import ObstaclePoser, climb, vault
from roamed import Roamed, continued, evened
from roaming import looped
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "creator"


@pytest.fixture(scope="module")
def motion():
    return read_arrays(DATA / "roaming.mdca")


def stride(frames, period):
    """A motion of one joint that repeats itself every `period` frames."""
    phase = 2.0 * np.pi * np.arange(frames) / period
    half = 0.25 * np.sin(phase)
    rotations = np.stack([np.sin(half), 0.0 * half, 0.0 * half, np.cos(half)], axis=-1)[:, None]
    swing = np.stack([np.cos(phase), np.sin(phase), 0.0 * phase], axis=-1)
    return Roamed(
        rotations,
        0.05 * swing,
        np.concatenate([swing, -swing], axis=1),
        np.tile([0.0, 0.0, 1.5], (frames, 1)),
        half[:, None] ** 2,
    )


def test_evening_out_leaves_a_steady_way_alone():
    way = np.outer(np.arange(90.0), [0.05, 0.0, 0.1])

    np.testing.assert_allclose(evened(way, 0.2), way, atol=1e-9)


def test_evening_out_takes_out_what_a_stride_sways():
    sway = np.sin(2.0 * np.pi * np.arange(300) / (0.5 * RATE))

    assert np.abs(evened(sway, 0.2)[60:240]).max() < 0.05


def test_continued_quaternions_are_the_same_turns_without_flips():
    turned = stride(40, 40).rotations
    flipped = turned * np.where(np.arange(40) % 2 == 0, 1.0, -1.0)[:, None, None]

    smooth = continued(flipped)

    np.testing.assert_allclose(np.abs((smooth * turned).sum(axis=-1)), 1.0, atol=1e-9)
    assert (smooth[1:] * smooth[:-1]).sum(axis=-1).min() > 0.9


def test_a_loop_is_one_stride_that_follows_itself():
    period = round(1.1 * RATE)
    whole = looped(stride(4 * period, period), 0.8, 1.4)

    assert len(whole) == period
    steps = np.abs(np.diff(np.concatenate([whole.ankles, whole.ankles[:1]]), axis=0)).max(axis=1)
    assert steps[-1] < 1.2 * steps[:-1].max()


def test_a_stretch_shorter_than_a_loop_is_refused():
    with pytest.raises(ValueError, match="too short"):
        looped(stride(20, 20), 0.8, 1.4)


@pytest.mark.parametrize("move", [climb(), vault()], ids=lambda move: move.name)
def test_a_posed_move_holds_on_while_it_is_off_the_ground(move):
    assert 0.0 < move.leaves < move.lands <= move.stands <= move.seconds
    for first, last, *_ in move.holds.values():
        assert first < move.lands and last > move.leaves


def test_an_arm_that_touches_nothing_swings_as_told():
    move, poser = vault(), Poser(DATA)
    played = ObstaclePoser(poser).play(move)
    (side,) = {"L", "R"} - set(move.holds)
    for time, (ahead, _, _) in move.arms[side].items():
        joint = poser.names.index(f"upperarm01.{side}")
        way = poser.rest[poser.names.index(f"lowerarm01.{side}")] - poser.rest[joint]
        while poser.names[joint] != "spine01":
            way = Rotation.from_quat(played.motion.rotations[round(time * RATE), joint]).apply(way)
            joint = poser.parents[joint]
        assert np.degrees(np.arctan2(way[2], -way[1])) == pytest.approx(ahead, abs=12.0)


def test_the_stretches_fill_the_file(motion):
    first, frames = motion["stretches"][:, 0], motion["stretches"][:, 1]

    np.testing.assert_array_equal(first, np.concatenate([[0], np.cumsum(frames)[:-1]]))
    for name in ("turns", "pelvis", "ankles", "travel", "efforts"):
        assert len(motion[name]) == frames.sum()
    names = motion["names"].tobytes().decode().split("\n")
    assert len(names) == len(frames) and all(names)


def test_every_stretch_has_a_name_of_its_own(motion):
    names = bytes(motion["names"].ravel()).decode().strip("\0").split("\n")

    assert len(names) == len(motion["stretches"])
    assert len(set(names)) == len(names)


def test_every_action_is_a_stretch_with_its_moments_in_order(motion):
    actions = motion["actions"].tobytes().decode().split("\n")
    marks = motion["actionFrames"].astype(int)

    assert {"vault", "climb"} <= set(actions)
    assert len(marks) == len(actions)
    assert (np.diff(marks[:, :4], axis=1)[:, 1:] >= 0).all()
    assert set(marks[:, 0]) <= set(motion["stretches"][:, 0].astype(int))
    assert (motion["actionHeights"][:, 0] >= 0.0).all()


def test_every_take_is_credited(motion):
    takes = [json.loads(line) for line in motion["takes"].tobytes().decode().split("\n") if line]

    assert takes
    assert all(take["attribution"] and take["licence"] for take in takes)
