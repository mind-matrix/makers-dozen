import numpy as np
import pytest

from footfalls import Stance, stances, step_over
from roamed import Roamed
from steps import RATE


def going(count, travel):
    """Someone who goes ahead for `count` frames at `travel` legs a second."""
    rotations = np.tile([0.0, 0.0, 0.0, 1.0], (count, 2, 1))
    way = np.tile([0.0, 0.0, travel], (count, 1))
    return Roamed(rotations, np.zeros((count, 3)), np.zeros((count, 6)), way, np.zeros((count, 1)))


def standing(count, *spans):
    """Whether each foot stands in each of `count` frames, by `spans` of a side, a first frame and an end."""
    stands = np.zeros((count, 2), dtype=bool)
    for side, first, end in spans:
        stands[first:end, side] = True
    return stands


def test_stances_come_in_the_order_in_which_they_begin():
    stands = standing(30, (0, 0, 8), (1, 6, 18), (0, 16, 30))

    assert stances(stands) == [Stance(0, 0, 8), Stance(1, 6, 18), Stance(0, 16, 30)]


def test_stepping_over_leaves_room_between_the_foot_that_stands_and_the_one_that_comes_down():
    motion = going(60, 0.5)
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
