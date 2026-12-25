import numpy as np
import pytest
from scipy.spatial.transform import Rotation

from motion_takes import export_cmu as cmu

SECONDS = 0.03


def body(turns, root=(0.3, 1.0, -0.2)):
    """Places of every joint of a body with bones of its own lengths whose joints are turned by `turns` in the world."""
    random = np.random.default_rng(3)
    offsets = random.normal(0.0, 0.2, (len(cmu.NAMES), 3))
    places = np.zeros(turns.shape[:2] + (3,))
    places[:, 0] = root
    for name, parent in cmu.PARENTS.items():
        joint, above = cmu.index(name), cmu.index(parent)
        places[:, joint] = places[:, above] + turns[:, above] @ offsets[joint]
    return places


def random_turns(frames, seed):
    count = frames * len(cmu.NAMES)
    return Rotation.random(count, random_state=seed).as_matrix().reshape(frames, len(cmu.NAMES), 3, 3)


def person(knees=0.0, trunk=0.0, frames=40):
    """Someone who stands still, legs hanging down, knees bent and trunk bowed by these angles."""
    turns = np.broadcast_to(np.eye(3), (frames, len(cmu.NAMES), 3, 3)).copy()
    bent = Rotation.from_euler("x", knees).as_matrix()
    bowed = Rotation.from_euler("x", trunk).as_matrix()
    places = np.zeros((frames, len(cmu.NAMES), 3))
    for side, x in (("l", 0.1), ("r", -0.1)):
        turns[:, cmu.index(side + "tibia")] = bent
        places[:, cmu.index(side + "femur")] = [x, 1.0, 0.0]
        places[:, cmu.index(side + "tibia")] = [x, 0.5, 0.0]
        places[:, cmu.index(side + "foot")] = np.array([x, 0.5, 0.0]) + bent @ [0.0, -0.5, 0.0]
    for name in cmu.TRUNK[1:]:
        turns[:, cmu.index(name)] = bowed
    return places, turns


def test_the_joints_of_a_file_are_where_the_capture_has_them():
    turns = random_turns(5, 1)
    places = body(turns)
    offsets, local = cmu.relative_pose(places, turns, random_turns(1, 2)[0])
    world = np.zeros_like(turns)
    world[:, 0] = local[:, 0]
    found = np.zeros_like(places)
    found[:, 0] = places[:, 0]
    for name, parent in cmu.PARENTS.items():
        joint, above = cmu.index(name), cmu.index(parent)
        found[:, joint] = found[:, above] + world[:, above] @ offsets[joint]
        world[:, joint] = world[:, above] @ local[:, joint]
    np.testing.assert_allclose(found, places, atol=1e-9)


def test_people_rest_as_they_stand():
    rests = cmu.Rests()
    places, turns = person(knees=0.3, trunk=0.1)
    rests.add("01", places, turns, SECONDS)
    rest = rests.of("01")
    np.testing.assert_allclose(rest[cmu.index("ltibia")], turns[0, cmu.index("ltibia")], atol=1e-9)
    np.testing.assert_allclose(rest[cmu.index("thorax")], turns[0, cmu.index("thorax")], atol=1e-9)


def test_a_persons_trunk_rests_as_their_own_and_their_legs_as_everyones():
    rests = cmu.Rests()
    rests.add("01", *person(knees=0.0, trunk=0.0, frames=20000), SECONDS)
    rests.add("02", *person(knees=0.3, trunk=0.2, frames=20000), SECONDS)
    pitch = lambda rest, name: Rotation.from_matrix(rest[cmu.index(name)]).as_euler("xyz")[0]
    assert pitch(rests.of("02"), "thorax") == pytest.approx(0.2, abs=0.01)
    assert pitch(rests.of("01"), "thorax") == pytest.approx(0.0, abs=0.01)
    assert pitch(rests.of("01"), "rtibia") == pytest.approx(0.15, abs=0.01)
    assert pitch(rests.of("03"), "thorax") == pytest.approx(0.1, abs=0.01)


def test_someone_who_walks_or_sits_does_not_stand():
    places, turns = person(knees=0.1)
    assert cmu.standing(places, turns, SECONDS).all()
    walking = places + np.arange(len(places))[:, None, None] * [0.0, 0.0, 0.03]
    assert not cmu.standing(walking, turns, SECONDS).any()
    assert not cmu.standing(*person(knees=1.5), SECONDS).any()


def test_a_file_lists_every_joint_and_frame(tmp_path):
    turns = random_turns(3, 4)
    places = body(turns)
    offsets, local = cmu.relative_pose(places, turns, random_turns(1, 5)[0])
    cmu.write_bvh(tmp_path / "take.bvh", offsets, places, local, SECONDS)
    text = (tmp_path / "take.bvh").read_text()
    names = [line.split()[1] for line in text.splitlines() if line.split()[0] in ("ROOT", "JOINT")]
    assert sorted(names) == sorted(cmu.NAMES)
    rows = text.split("Frame Time: 0.03000000\n")[1].splitlines()
    assert len(rows) == 3
    last = np.array(rows[2].split(), dtype=float)
    assert len(last) == 3 + 3 * len(cmu.NAMES)
    np.testing.assert_allclose(last[:3], places[2, 0], atol=1e-4)
    joint = names.index("lradius")
    turn = Rotation.from_euler("ZXY", last[3 + 3 * joint: 6 + 3 * joint], degrees=True).as_matrix()
    np.testing.assert_allclose(turn, local[2, cmu.index("lradius")], atol=1e-5)
