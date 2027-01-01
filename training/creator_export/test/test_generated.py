import pathlib

import numpy as np
import pytest
from scipy.spatial.transform import Rotation

from container import ArrayWriter, read_arrays
from generated import Made, MadeTake, RigMap, Skeleton, read_made, soles_of, write_made
from moves import Poser

ROOT = pathlib.Path(__file__).resolve().parents[3]
AHEAD, UP = np.array([0.0, 0.0, 1.0]), np.array([0.0, 1.0, 0.0])


@pytest.fixture(scope="module")
def skeleton():
    return read_made(read_arrays(ROOT / "data/motion/generated.mdca"))[0]


@pytest.fixture(scope="module")
def poser():
    return Poser(ROOT / "data/creator")


def resting(skeleton, frames=3):
    """Somebody at rest, by the turns of the joints and the places of the hips."""
    turns = np.tile(np.eye(3), (frames, len(skeleton.names), 1, 1))
    floor = skeleton.rest[:, 1].min()
    return turns, np.tile([0.0, -floor, 0.0], (frames, 1))


def test_reads_the_takes_it_wrote(tmp_path):
    rest, axes = np.array([0.0 * UP, UP]), np.tile(np.eye(3), (2, 1, 1))
    skeleton = Skeleton(["Hips", "Head"], np.array([-1, 0]), rest, axes)
    takes = [
        Made(
            {"name": name, "height": height},
            Rotation.random(2 * frames, random_state=frames).as_matrix().reshape(frames, 2, 3, 3),
            np.random.default_rng(frames).normal(size=(frames, 3)),
        )
        for name, height, frames in (("first", 0.5, 4), ("second", 1.0, 7))
    ]
    writer = ArrayWriter()
    write_made(skeleton, takes, writer)
    writer.write(tmp_path / "made.mdca")

    again, found = read_made(read_arrays(tmp_path / "made.mdca"))

    assert again.names == skeleton.names
    np.testing.assert_allclose(again.rest, skeleton.rest)
    np.testing.assert_allclose(again.axes, skeleton.axes)
    assert [take.about for take in found] == [take.about for take in takes]
    for take, meant in zip(found, takes):
        np.testing.assert_allclose(take.turns, meant.turns, atol=1e-3)
        np.testing.assert_allclose(take.hips, meant.hips, atol=1e-6)


def test_places_follow_the_turns_of_the_joints_before_them(skeleton):
    turns, hips = resting(skeleton)
    turns[:, 0] = Rotation.from_euler("y", 90.0, degrees=True).as_matrix()
    places = skeleton.places(turns, hips)

    hip, parent = skeleton.at("LeftLeg"), skeleton.at("Hips")
    np.testing.assert_allclose(places[0, hip], hips[0] + turns[0, 0] @ skeleton.rest[hip])
    assert skeleton.parents[hip] == parent
    shin, foot = skeleton.at("LeftShin"), skeleton.at("LeftFoot")
    np.testing.assert_allclose(places[0, foot] - places[0, shin], skeleton.rest[foot] - skeleton.rest[shin], atol=1e-9)


def test_at_rest_the_rig_stands_upright_with_its_arms_out(skeleton, poser):
    turns = RigMap(poser.retargeter, skeleton).turns(resting(skeleton)[0][0])

    np.testing.assert_allclose(turns["root"].apply(UP), UP, atol=1e-6)
    np.testing.assert_allclose(turns["head"].apply(AHEAD), AHEAD, atol=1e-6)
    for side, sign in (("L", 1.0), ("R", -1.0)):
        for upper, lower in (("upperarm01", "lowerarm01"), ("lowerarm01", "wrist")):
            bone = poser.retargeter.at(f"{lower}.{side}") - poser.retargeter.at(f"{upper}.{side}")
            way = turns[f"{upper}.{side}"].apply(bone / np.linalg.norm(bone))
            np.testing.assert_allclose(way, [sign, 0.0, 0.0], atol=0.05)
        ahead = turns[f"foot.{side}"].apply(AHEAD)
        assert ahead[2] > 0.95 and abs(ahead[1]) < 0.1


def test_soles_are_on_the_ground_at_rest_and_rise_with_the_body(skeleton):
    turns, hips = resting(skeleton)
    hips[1] += [0.0, 0.3, 0.0]

    soles = soles_of(skeleton, turns, skeleton.places(turns, hips))

    np.testing.assert_allclose(soles[1] - soles[0], 0.3, atol=1e-9)
    np.testing.assert_allclose(soles[0], soles[0, 0], atol=0.01)


def test_a_foot_on_something_is_as_high_as_it(skeleton, poser):
    turns, hips = resting(skeleton)
    stands = np.ones((len(hips), 2), dtype=bool)

    take = MadeTake(RigMap(poser.retargeter, skeleton), turns, hips, stands, np.array([[0.0, 0.5]] * len(hips)))

    np.testing.assert_allclose(take.steps["L"].clearance, 0.0)
    np.testing.assert_allclose(take.steps["R"].clearance, 0.5 / skeleton.leg)
