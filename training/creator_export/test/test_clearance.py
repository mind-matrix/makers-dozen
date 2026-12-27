import pathlib

import numpy as np
import pytest
from scipy.spatial.transform import Rotation

from clearance import STATIONS, Clearance
from kit_body import KitBody

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "creator"


@pytest.fixture(scope="module")
def kit():
    return KitBody(DATA)


@pytest.fixture(scope="module")
def clearance(kit):
    return Clearance(kit)


@pytest.fixture(scope="module")
def at_rest(kit, clearance):
    return clearance.body(Rotation.identity(len(kit.names)), kit.rest)


def test_a_point_ahead_of_the_belly_is_as_high_as_it_is_far(kit, at_rest):
    off = np.abs(kit.cage - kit.rest[kit.names.index("spine03")])
    middle = kit.cage[(off[:, 0] < 0.02) & (off[:, 1] < 0.02)]
    front = middle[middle[:, 2].argmax()]

    assert at_rest.heights(front + [0.0, 0.0, 0.05])[()] == pytest.approx(0.05, abs=0.01)


def test_a_point_in_the_belly_is_below_the_skin(kit, at_rest):
    assert at_rest.heights(kit.rest[kit.names.index("spine03")] + [0.0, 0.0, 0.05])[()] < -0.02


def test_a_shoulder_joint_is_next_to_the_hole_of_its_arm(kit, at_rest):
    assert np.isinf(at_rest.heights(kit.rest[kit.names.index("upperarm01.L")]))


def test_a_body_at_rest_has_the_skin_it_rests_with(kit, clearance):
    skin = clearance.skin(Rotation.identity(len(kit.names)), kit.rest)

    np.testing.assert_allclose(skin, kit.skin_points, atol=1e-4)


def test_heights_go_along_with_the_body(kit, clearance, at_rest):
    turn = Rotation.from_euler("yx", [70.0, 20.0], degrees=True)
    points = np.random.default_rng(1).uniform([-0.3, -0.3, -0.3], [0.3, 0.5, 0.3], (50, 3))

    turned = clearance.body(Rotation.concatenate([turn] * len(kit.names)), turn.apply(kit.rest))

    np.testing.assert_allclose(turned.heights(turn.apply(points)), at_rest.heights(points), atol=1e-4)


def test_an_arm_is_thinner_at_the_wrist_than_at_the_shoulder(clearance):
    upper, fore = clearance.girths

    assert len(upper) == len(fore) == STATIONS
    assert 0.02 < fore[-1] < upper[0] < 0.09
