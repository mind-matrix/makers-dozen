import pathlib

import numpy as np
import pytest

from container import read_arrays
from generated import read_made

onnxruntime = pytest.importorskip("onnxruntime")
pytest.importorskip("cma")

from motion_bricks.flaws import Watched
from motion_bricks.make_takes import STAND, strides_of
from motion_bricks.network import POSES, TURNS_AT, Filled, Gap, Network, Poses, closed, length_of
from motion_bricks.postures import WRIST_OVER_TOP, postures
from motion_bricks.strides import asked_way
from motion_bricks.ways import ONTO, STYLES, Way
from steps import RATE

MADE = pathlib.Path(__file__).resolve().parents[3] / "data/motion/generated.mdca"
WALK = "walk stride 1.35 m/s"
NEAR = 1e-3
TOUCHING = 0.04
"""How deep the legs of a shipped take may be in each other, in metres: the leg of the measure is thicker than most."""


@pytest.fixture(scope="module")
def made():
    return read_made(read_arrays(MADE))


@pytest.fixture(scope="module")
def skeleton(made):
    return made[0]


@pytest.fixture(scope="module")
def strides(made):
    return strides_of(made[1])


class Still:
    """Stands in for the network's file: it makes frames in which nothing moves, and keeps what it is given."""

    def __init__(self, skeleton, tokens):
        columns = np.swapaxes(np.swapaxes(skeleton.axes, 1, 2)[..., :2], 1, 2).reshape(-1)
        self.frames = np.zeros((1, 80, TURNS_AT + len(columns) + 5), dtype=np.float32)
        self.frames[..., 1] = 1.0
        self.frames[..., TURNS_AT : TURNS_AT + len(columns)] = columns
        self.tokens, self.inputs = np.array([tokens]), None

    def run(self, _, inputs):
        self.inputs = inputs
        return self.frames, self.tokens


class Sliding:
    """Stands in for the network: it holds the pose before a gap and moves it evenly to the one after."""

    def __init__(self, skeleton):
        self.skeleton = skeleton

    def fill(self, gaps):
        filled = []
        for gap in gaps:
            count = length_of(min(gap.tokens))
            hips = np.linspace(gap.before.hips[-1], gap.after.hips[0], count)
            turns = np.repeat(gap.before.turns[-1:], count, axis=0)
            filled.append(Filled(Poses(turns, hips), np.zeros((count, 4))))
        return filled


@pytest.fixture
def still(monkeypatch, skeleton):
    session = Still(skeleton, 7)
    monkeypatch.setattr(onnxruntime, "InferenceSession", lambda *_, **__: session)
    return session


def test_the_network_sees_the_same_wherever_somebody_goes(still, skeleton, strides):
    whole = strides[WALK].repeated(2)
    gap = Gap(whole[:POSES], whole[30 : 30 + POSES])
    elsewhere = Gap(*(each.turned(1.0, to=(3.0, 0.0, -2.0)) for each in (gap.before, gap.after)))
    network = Network("soma.onnx", skeleton)

    network.fill([gap])
    seen = still.inputs
    network.fill([elsewhere])

    for name, value in seen.items():
        np.testing.assert_allclose(still.inputs[name], value, atol=1e-4, err_msg=name)


def test_what_the_network_makes_is_put_where_somebody_goes(still, skeleton, strides):
    before = strides[STAND].poses[:POSES].moved([5.0, 0.0, 2.0])

    (filled,) = Network("soma.onnx", skeleton).fill([Gap(before, before)])

    assert len(filled.poses) == length_of(7)
    np.testing.assert_allclose(filled.poses.hips[0], before.hips[-1] * [1.0, 0.0, 1.0] + [0.0, 1.0, 0.0], atol=1e-5)
    np.testing.assert_allclose(np.linalg.det(filled.poses.turns), 1.0, atol=1e-5)


def test_a_closed_gap_begins_and_ends_with_the_poses_around_it(skeleton, strides):
    whole = strides[WALK].repeated(2)
    gap = Gap(whole[:POSES], whole[30 : 30 + POSES])
    (filled,) = Sliding(skeleton).fill([gap])

    poses = closed(gap, filled)

    for at, meant in ((0, gap.before[POSES - 1 : POSES]), (-1, gap.after[0:1])):
        np.testing.assert_allclose(poses.hips[at], meant.hips[0], atol=1e-9)
        np.testing.assert_allclose(poses.turns[at], meant.turns[0], atol=1e-6)


def test_a_stride_goes_on_where_it_ends(strides):
    for stride in strides.values():
        if stride.gone is not None:
            steps = np.linalg.norm(np.diff(stride.repeated(2).hips, axis=0), axis=1)
            assert steps[len(stride.poses) - 1] < 1.5 * np.median(steps)


@pytest.mark.parametrize("turn", [0.0, 0.5 * np.pi, -np.pi])
def test_the_way_a_player_asks_for_ends_at_the_speed_and_heading_that_are_asked_for(turn):
    places, facing = asked_way(1.0, 3.0, turn, 4 * RATE)

    way = (places[-1] - places[-2]) * RATE
    np.testing.assert_allclose(way, [3.0 * np.sin(turn), 3.0 * np.cos(turn)], atol=0.01)
    np.testing.assert_allclose(facing[[0, -1]], [0.0, turn], atol=0.01)


@pytest.mark.parametrize("style", STYLES)
def test_planted_hands_and_feet_miss_their_places_by_no_more_than_is_told(skeleton, style):
    height = 1.3 if style == "climb" else 0.6
    for key in STYLES[style].keys(height, 0.1):
        numbers = {name: usual for name, (usual, _) in key.numbers.items()}
        poses, misses = postures(skeleton, key, numbers, height)
        places = skeleton.places(poses.turns, poses.hips)
        for side, word in (("L", "Left"), ("R", "Right")):
            if side in key.hands:
                wrist = [numbers[f"armx{side}"], height + WRIST_OVER_TOP, numbers[f"armz{side}"]]
                off = np.linalg.norm(places[:, skeleton.at(f"{word}Hand")] - wrist, axis=1)
                assert off.max() < misses + NEAR
            if side == key.foot:
                ankle = [numbers["footx"], height + numbers["footy"], numbers["footz"]]
                off = np.linalg.norm(places[:, skeleton.at(f"{word}Foot")] - ankle, axis=1)
                assert off.max() < misses + NEAR


@pytest.mark.parametrize("style", STYLES)
def test_a_way_goes_from_the_stride_before_to_the_one_after_without_a_gap(skeleton, strides, style):
    height = 1.3 if style == "climb" else 0.6
    stride = strides[WALK].poses[:POSES]
    way = Way(Sliding(skeleton), style, height, 0.1, stride, stride)

    poses, helds, flaws = way.made(way.usual)

    assert len(helds) == len(way.keys)
    assert np.linalg.norm(np.diff(poses.hips, axis=0), axis=1).max() < 0.25
    rises = poses.hips[-1, 1] - poses.hips[0, 1] - (stride.hips[0, 1] - stride.hips[-1, 1])
    np.testing.assert_allclose(rises, height if STYLES[style].goes == ONTO else 0.0, atol=1e-6)
    assert all(np.isfinite(flaw) and flaw >= 0.0 for flaw in flaws.values())


def test_legs_that_pass_through_each_other_are_seen(skeleton, strides):
    poses = strides[STAND].poses[:1]
    apart = Watched(skeleton, poses).crossing()[0]
    turns = poses.turns.copy()
    joint = [skeleton.at("Left" + name) for name in ("Leg", "Shin", "Foot", "ToeBase")]
    lean = np.radians(-16.0)
    across = np.array([[np.cos(lean), -np.sin(lean), 0.0], [np.sin(lean), np.cos(lean), 0.0], [0.0, 0.0, 1.0]])
    turns[:, joint] = across @ turns[:, joint]

    assert apart < 0.01
    assert Watched(skeleton, Poses(turns, poses.hips)).crossing()[0] > 0.05


def test_no_shipped_take_has_legs_that_pass_through_each_other(made):
    skeleton, takes = made
    for take in takes:
        assert Watched(skeleton, Poses(take.turns, take.hips)).crossing().max() < TOUCHING, take.about["name"]
