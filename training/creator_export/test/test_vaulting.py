import pathlib

import numpy as np
import pytest
from scipy.spatial.transform import Rotation

from container import read_arrays
from roaming_file import read_roaming
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "creator"
MOST_TURN = 45.0
"""How far, in degrees, a joint of somebody turns in a frame at the most."""


@pytest.fixture(scope="module")
def vault():
    names = bytes(read_arrays(DATA / "body.mdca")["joints"][:, 0]).decode().split("\n")
    parts, _ = read_roaming(read_arrays(DATA / "roaming.mdca"), names)
    return next(part for part in parts if part.action == "vault")


def test_one_hand_is_on_the_wall_from_the_take_off_until_the_body_is_over_it(vault):
    leaves, lands, *_ = vault.marks.frames
    (hold,) = [hold for hold in vault.marks.holds if hold]

    assert abs(hold.first - leaves) <= 0.1 * RATE
    assert leaves < hold.last < lands


def test_the_feet_are_higher_than_the_ground_between_take_off_and_landing(vault):
    leaves, lands, *_ = vault.marks.frames
    soles = vault.motion.ankles[:, [1, 4]].min(axis=1)

    assert soles[(leaves + lands) // 2] > 0.2
    assert soles[lands] < 0.05


def test_it_goes_straight_ahead(vault):
    np.testing.assert_array_equal(vault.motion.travel[:, :2], 0.0)
    assert vault.motion.travel[:, 2].min() > 1.0


def test_no_joint_snaps(vault):
    turns = [Rotation.from_quat(vault.motion.rotations[:, joint]) for joint in range(vault.motion.rotations.shape[1])]

    assert max(np.degrees((turn[:-1].inv() * turn[1:]).magnitude()).max() for turn in turns) < MOST_TURN
