import numpy as np
from PIL import Image

from creases import FIRST_NUMBERS, KINDS, broken, tapered
from follicles import _lid_edge, _on_lid
from skin_grain import write_grain
from skin_places import paint_places, rooms, scales
from skin_windows import Window
from skin_zones import lid_edges

STRIP = np.array([[x, y, 0.0] for y in (0.0, 0.01) for x in (0.0, 0.01, 0.02, 0.03)])
STRIP_FACES = np.array([[0, 1, 5], [0, 5, 4], [1, 2, 6], [1, 6, 5], [2, 3, 7], [2, 7, 6]])


def test_the_grain_repeats_without_a_seam(tmp_path):
    write_grain(tmp_path)

    grain = np.asarray(Image.open(tmp_path / "skin_grain.jpg")).astype(float)
    inside = np.abs(np.diff(grain, axis=0)).mean()
    assert np.abs(grain[0] - grain[-1]).mean() < 1.5 * inside
    assert np.abs(grain[:, 0] - grain[:, -1]).mean() < 1.5 * inside
    assert np.abs(grain.mean(axis=(0, 1)) - 128.0).max() < 3.0


def test_the_clouds_repeat_without_a_seam(tmp_path):
    write_grain(tmp_path)

    clouds = np.asarray(Image.open(tmp_path / "skin_clouds.png")).astype(float)[..., :2]
    steepest = np.abs(np.diff(clouds, axis=0)).max(axis=(0, 1))
    assert (np.abs(clouds[0] - clouds[-1]).max(axis=0) <= 1.2 * steepest).all()
    assert (np.abs(clouds[:, 0] - clouds[:, -1]).max(axis=0) <= 1.2 * steepest).all()
    assert (np.abs(clouds.mean(axis=(0, 1)) - 128.0) < 12.0).all()


def test_no_two_kinds_of_crease_share_a_number():
    ranges = [range(FIRST_NUMBERS[kind.name], FIRST_NUMBERS[kind.name] + kind.numbers) for kind in KINDS]
    numbers = [number for taken in ranges for number in taken]

    assert len(set(numbers)) == len(numbers)
    assert min(numbers) == 1
    assert max(numbers) < 256


def test_a_crease_fades_at_its_ends():
    strength = tapered(50, (0.3, 0.3))

    assert strength[0] == 0.0
    assert strength[-1] == 0.0
    assert strength[25] == 1.0


def test_a_broken_line_stays_on_the_line():
    pieces = list(broken(np.random.default_rng(4), ((0.0, 0.0), (10.0, 0.0), (20.0, 0.0)), 3, 0.03))

    assert 1 <= len(pieces) <= 3
    assert all((piece[:, 1] == 0.0).all() and piece[0, 0] < piece[-1, 0] for piece in pieces)


def test_the_scale_of_a_texture_is_metres_per_unit():
    uvs = STRIP[:, :2] / 2.0

    assert np.allclose(scales(STRIP, uvs, STRIP_FACES), 2.0)


def test_room_is_the_way_to_the_edge():
    assert np.allclose(rooms(STRIP, STRIP_FACES), 0.0)


def test_only_places_with_skin_have_a_size():
    uvs = np.stack([STRIP[:, 0] * 20.0 + 0.2, STRIP[:, 1] * 20.0 + 0.4], axis=1)
    windows = (Window("strip", uvs, STRIP_FACES),)

    size = paint_places(STRIP, uvs, STRIP_FACES, windows, np.zeros(len(STRIP)))["strip"][..., 0]

    assert (size[110:145, 60:195] > 0).all()
    assert (size[:80] == 0).all()
    assert (size[180:] == 0).all()


def test_lashes_stand_on_triangles_of_the_lid():
    line = np.array([0, 1, 2, 3])

    thirds = _on_lid(STRIP, STRIP_FACES, line, 1.0)

    faces = {frozenset(face) for face in STRIP_FACES.tolist()}
    corners = zip(line[:-1].tolist(), line[1:].tolist(), thirds.tolist())
    assert all(frozenset(corner) in faces for corner in corners)


def test_the_edge_of_a_lid_has_the_points_between_its_vertices():
    apex = np.concatenate([STRIP, [[0.005, 0.0, 0.0]]])
    faces = np.array([[0, 8, 4], [8, 1, 4]])

    assert _lid_edge(apex, faces, np.array([0, 1])).tolist() in ([0, 8, 1], [0, 4, 1])


def test_only_places_near_the_lids_belong_to_their_edges():
    line = np.array([[0.0, 0.0, 0.0], [0.01, 0.0, 0.0]])
    places = np.array([[[0.005, 0.0, 0.0], [0.005, 0.05, 0.0]]])

    share = lid_edges(places, [line])

    assert share[0, 0] > 0.9
    assert share[0, 1] < 0.01
