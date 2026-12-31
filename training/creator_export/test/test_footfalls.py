import numpy as np
import pytest
from scipy.spatial.transform import Rotation

from footfalls import Stance, calmed, footfalls, settled, stances, step_over
from roamed import Roamed
from steps import RATE

NAMES = ("root", "upperarm01.L")


def swinging(degrees, travel=0.0):
    """Someone whose arm is swung ahead by `degrees` in each frame and who goes ahead at `travel` legs a second."""
    count = len(degrees)
    arm = Rotation.from_rotvec(np.outer(degrees, [1.0, 0.0, 0.0]), degrees=True).as_quat()
    rotations = np.stack([np.tile([0.0, 0.0, 0.0, 1.0], (count, 1)), arm], axis=1)
    way = np.tile([0.0, 0.0, travel], (count, 1))
    return Roamed(rotations, np.zeros((count, 3)), np.zeros((count, 6)), way, np.zeros((count, 1)))


def arm_of(motion):
    return Rotation.from_quat(motion.rotations[:, 1]).as_rotvec(degrees=True)[:, 0]


def standing(count, *spans):
    """Whether each foot stands in each of `count` frames, by `spans` of a side, a first frame and an end."""
    stands = np.zeros((count, 2), dtype=bool)
    for side, first, end in spans:
        stands[first:end, side] = True
    return stands


def test_stances_come_in_the_order_in_which_they_begin():
    stands = standing(30, (0, 0, 8), (1, 6, 18), (0, 16, 30))

    assert stances(stands) == [Stance(0, 0, 8), Stance(1, 6, 18), Stance(0, 16, 30)]


def test_footfalls_are_those_of_the_step_that_leaves_the_ground():
    found = stances(standing(40, (1, 0, 5), (0, 4, 14), (1, 20, 31), (0, 29, 40)))

    side, falls = footfalls(found, 14)

    assert side == 0
    np.testing.assert_array_equal(falls, [4, 14, 20, 31])


@pytest.mark.parametrize(("share", "swings"), [(0.0, 60.0), (0.5, 40.0), (1.0, 20.0)])
def test_a_calmed_arm_goes_a_share_of_the_way_to_the_run(share, swings):
    leaps = standing(40, (1, 0, 5), (0, 4, 14), (1, 24, 34), (0, 33, 40))
    runs = standing(40, (1, 0, 5), (0, 8, 16), (1, 20, 28), (0, 32, 40))

    calm = calmed(swinging([60.0] * 40), leaps, 14, swinging([20.0] * 40), runs, NAMES, share)

    np.testing.assert_allclose(arm_of(calm), swings, atol=1e-6)


def test_settled_arms_swing_straight_from_one_moment_to_the_other():
    degrees = np.concatenate([np.full(10, 30.0), 30.0 + 50.0 * np.sin(np.linspace(0.0, np.pi, 20)), np.full(10, 0.0)])

    found = arm_of(settled(swinging(degrees), NAMES, 9 / RATE, 31 / RATE))

    np.testing.assert_allclose(found[:10], degrees[:10], atol=1e-6)
    np.testing.assert_allclose(found[31:], degrees[31:], atol=1e-6)
    assert (np.diff(found[9:32]) <= 1e-9).all()


def test_stepping_over_leaves_room_between_the_foot_that_stands_and_the_one_that_comes_down():
    motion = swinging([0.0] * 60, 0.5)
    stands = standing(60, (0, 0, 10), (1, 0, 30), (0, 28, 60), (1, 50, 60))
    path = np.arange(60) * 0.5 / RATE
    for side, (leaves, lands, stood, lies) in enumerate([(10, 28, 0.1, 0.9), (30, 50, 0.1, 0.9)]):
        share = np.clip((np.arange(60) - leaves) / (lands - leaves), 0.0, 1.0)
        motion.ankles[:, 3 * side + 1] = 0.6 * 4.0 * share * (1.0 - share)
        motion.ankles[:, 3 * side + 2] = stood + (lies - stood) * share - path

    found = step_over(motion, stands)

    assert (found.leaves, found.touches, found.stands) == (10, 28, 50)
    assert found.front + path[10] == pytest.approx(0.1 + 0.23)
    assert found.room == pytest.approx(0.9 - 0.07 - 0.33)
    assert 0.5 < found.height <= 0.6
