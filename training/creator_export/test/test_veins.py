import pathlib

import numpy as np
import pytest
from scipy.spatial import cKDTree

from container import read_arrays
from skin_lines import SPACING, line_points
from veins import KINDS, VEINS, bridge_between, listed, rising

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "creator"
STRENGTH = 7


def straight(start, end):
    count = int(np.linalg.norm(np.subtract(end, start)) / SPACING) + 1
    return line_points(np.linspace(start, end, count), 0.002, np.ones(count), 1)


@pytest.fixture
def skin():
    across, up = np.meshgrid(np.arange(-0.05, 0.25, 0.002), np.arange(-0.05, 0.15, 0.002))
    return cKDTree(np.column_stack([across.ravel(), up.ravel(), np.zeros(across.size)]))


def test_every_vein_has_a_number_of_its_own():
    numbers = [listed(v, side, kind) for v in range(len(VEINS)) for side in range(2) for kind in range(KINDS)]

    assert len(set(numbers)) == len(numbers)
    assert min(numbers) == 1
    assert max(numbers) < 256


def test_the_file_lists_every_vein():
    arrays = read_arrays(DATA / "veins.mdca")

    assert np.asarray(arrays["widths"]).size == len(VEINS) * 2 * KINDS


def test_a_vein_comes_up_from_the_depth():
    shares = rising(100)

    assert shares[0] < 0.01
    assert shares[-1] == 1.0
    assert (np.diff(shares) >= 0.0).all()


def test_a_bridge_joins_the_ends_of_two_veins(skin):
    first, second = straight((0.0, 0.0, 0.0), (0.06, 0.0, 0.0)), straight((0.11, 0.04, 0.0), (0.2, 0.04, 0.0))

    points = bridge_between(first, second, skin)

    ends = [line[line[:, STRENGTH] > 0.0][at, :3] for line, at in ((first, -1), (second, 0))]
    assert np.linalg.norm(points[[0, -1]] - ends, axis=1).max() < 0.005
    assert np.linalg.norm(np.diff(points, axis=0), axis=1).max() < 0.004


def test_a_bridge_into_the_side_of_a_vein_leaves_it_whole(skin):
    first, second = straight((0.0, 0.0, 0.0), (0.06, 0.0, 0.0)), straight((0.0, 0.05, 0.0), (0.2, 0.05, 0.0))

    points = bridge_between(first, second, skin, side_at=110)

    assert (second[:, STRENGTH] == 1.0).all()
    assert np.linalg.norm(points[-1] - second[110, :3]) < 0.005


def test_veins_too_far_apart_get_no_bridge(skin):
    first, second = straight((0.0, 0.0, 0.0), (0.02, 0.0, 0.0)), straight((0.5, 0.0, 0.0), (0.6, 0.0, 0.0))

    assert bridge_between(first, second, skin) is None
