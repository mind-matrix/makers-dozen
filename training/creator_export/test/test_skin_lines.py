import numpy as np
import pytest

from skin_lines import SkinOnTexture, level_points, line_points, wandering
from skin_windows import Window

SIDE = 0.1
SIZE = 100
CORNERS = np.array([[0.0, 0.0, 0.0], [SIDE, 0.0, 0.0], [SIDE, SIDE, 0.0], [0.0, SIDE, 0.0]])
UVS = CORNERS[:, :2] / SIDE
TRIANGLES = np.array([[0, 1, 2], [0, 2, 3]])


@pytest.fixture
def square():
    """The texture of a flat square of skin."""
    normals = np.tile([0.0, 0.0, 1.0], (4, 1))
    window = Window("square", UVS, TRIANGLES)
    return SkinOnTexture(CORNERS, normals, np.arange(4), UVS, TRIANGLES, window, SIZE)


def upright(at, width=0.002, strength=1.0, number=7):
    along = np.arange(0.0, SIDE, 0.001)
    points = np.column_stack([np.full(len(along), at), along, np.zeros(len(along))])
    return line_points(points, width, np.full(len(along), strength), number)


def test_a_wandering_line_keeps_its_ends():
    line = np.array([[0.0, 0.0], [0.05, 0.02], [0.1, 0.0]])

    places, ways = wandering(line, np.random.default_rng(1), (0.004, 0.02))

    assert np.allclose(places[[0, -1]], line[[0, -1]], atol=1e-6)
    assert np.allclose(np.linalg.norm(ways, axis=1), 1.0)
    assert np.linalg.norm(np.diff(places, axis=0), axis=1).max() < 0.002


def test_a_level_line_runs_where_the_field_is_zero():
    field = CORNERS[:, 0] - 0.03

    points = level_points(CORNERS, TRIANGLES, field, 0.001, np.ones(4), 5)

    assert np.allclose(points[:, 0], 0.03)
    assert points[:, 1].max() - points[:, 1].min() > 0.9 * SIDE
    assert (points[:, 8] == 5).all()


def test_a_texel_holds_the_way_to_its_line(square):
    image, _ = square.paint(upright(0.05), 0.01, 3.0)

    row = image[SIZE // 2]
    ways = row[row[:, 2] == 7][:, :2] / 254.0 * 2.0 - 1.0
    assert len(ways) > 8
    assert np.linalg.norm(ways, axis=1).min() < 0.1
    assert ways.min() < -0.4
    assert ways.max() > 0.4


def test_a_texel_far_from_every_line_holds_none(square):
    image, share = square.paint(upright(0.02), 0.01, 3.0)

    assert (image[:, 60:, 2] == 0).all() or (image[60:, :, 2] == 0).all()
    assert share < 0.25


def test_a_texel_between_two_lines_belongs_to_the_wider_one(square):
    lines = np.concatenate([upright(0.040, width=0.003, number=1), upright(0.048, width=0.001, number=2)])

    image, _ = square.paint(lines, 0.01, 3.0)

    assert np.count_nonzero(image[..., 2] == 1) > 2 * np.count_nonzero(image[..., 2] == 2)
