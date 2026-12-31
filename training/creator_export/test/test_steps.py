import numpy as np

from steps import RATE, Steps

LEG = 0.85


def foot(speeds):
    """The steps of a foot on the ground whose toes slide ahead at each of `speeds`, in metres a second."""
    ahead = np.concatenate([[0.0], np.cumsum(speeds)[:-1]]) / RATE
    toes = np.stack([0.0 * ahead, 0.0 * ahead, ahead], axis=1)
    return Steps(toes, toes - [0.0, 0.0, 0.15], np.zeros(len(speeds)), LEG)


def test_a_foot_that_drifts_while_the_body_goes_over_it_still_stands():
    speeds = np.concatenate([np.full(15, 3.0), np.full(10, 0.2), np.full(6, 0.72), np.full(15, 3.0)])

    stands = foot(speeds).stands

    assert stands[16:30].all()
    assert not stands[:14].any() and not stands[33:].any()


def test_a_foot_that_only_drifts_does_not_stand():
    speeds = np.concatenate([np.full(15, 0.1), np.full(15, 3.0), np.full(10, 0.72), np.full(15, 3.0)])

    assert not foot(speeds).stands[17:].any()
