import numpy as np
import pytest

from closed_lips import END, LIP_LINE, LIPS_MEET, ClosedLips
from landmarks import smoothstep

FRONT = 0.14
JAW = np.array([0.0, 0.704, 0.054])


def lips_of(gap):
    """Two rows of vertices along the lips, upper then lower, that lie `gap` apart, and one vertex far from them."""
    across = np.linspace(-0.030, 0.030, 61)
    rows = [np.column_stack([across, np.full(61, LIP_LINE + side * gap / 2.0), np.full(61, FRONT)]) for side in (1, -1)]
    return np.concatenate([*rows, [[0.0, 0.9, FRONT]]])


@pytest.fixture
def cage():
    return lips_of(0.002)


@pytest.fixture
def is_lower():
    return np.concatenate([np.zeros(61), np.ones(61), [0.0]])


@pytest.fixture
def closed(cage, is_lower):
    return ClosedLips(cage, np.ones(len(cage), dtype=bool), is_lower, is_lower, JAW)


def gap_beside_the_middle(cage):
    """How far the lips of `cage` are apart between their middle and their corners, once the jaw is turned up."""
    lifted = LIPS_MEET * (FRONT - JAW[2])
    away = np.abs(cage[:61, 0])
    beside = (smoothstep(0.010, 0.011, away) == 1.0) & (away < END)
    return (cage[:61, 1] - cage[61:122, 1] - lifted)[beside]


def test_the_lips_meet_up_to_the_corners(cage, closed):
    assert gap_beside_the_middle(lips_of(0.004)).min() > 0.001
    assert np.abs(gap_beside_the_middle(closed.cage(cage))).max() < 0.0006


def test_a_shape_that_opens_the_corners_keeps_them_closed(cage, closed):
    opened = np.zeros_like(cage)
    opened[:61, 1] = 0.003

    before = gap_beside_the_middle(closed.cage(cage))
    after = gap_beside_the_middle(closed.cage(cage) + closed.offsets(opened))

    assert np.abs(after - before).max() < 0.0002


def test_offsets_add_up(cage, closed):
    chance = np.random.default_rng(3)
    first, second = chance.normal(0.0, 0.002, (2, *cage.shape))

    assert np.allclose(closed.offsets(first + second), closed.offsets(first) + closed.offsets(second))


def test_nothing_but_the_lips_moves(cage, closed):
    moved = closed.cage(cage)

    assert np.array_equal(moved[-1], cage[-1])
    assert np.array_equal(moved[:, [0, 2]], cage[:, [0, 2]])
