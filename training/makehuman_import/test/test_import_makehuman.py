"""Tests of how `import_makehuman.py` treats the pictures of an asset."""

import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import import_makehuman  # noqa: E402

CORNERS = [(20, 20), (60, 20), (60, 34), (20, 34)]
WAY = (60, 0)


def leather():
    """A picture that gets brighter towards the right and the bottom, with a grain that repeats."""
    down, across = np.mgrid[0:64, 0:160]
    grain = 6 * ((across + 3 * down) % 5 == 0)
    return (90 + 0.4 * across + 0.3 * down + grain)[..., None].repeat(3, axis=2)


def test_what_is_covered_looks_like_the_bare_leather_beside_it():
    bare = np.rint(leather())
    lettered = bare.copy()
    lettered[23:31, 24:56:4] = 20
    result = np.asarray(import_makehuman.covered(Image.fromarray(lettered.astype(np.uint8)), CORNERS, WAY)).astype(int)
    assert np.abs(result - bare).max() <= 2


def test_nothing_changes_outside_of_the_outline():
    lettered = leather().astype(np.uint8)
    lettered[:, 100:104] = 0
    result = np.asarray(import_makehuman.covered(Image.fromarray(lettered), CORNERS, WAY))
    is_outside = np.ones(result.shape[:2], bool)
    is_outside[20:35, 20:61] = False
    assert (result[is_outside] == lettered[is_outside]).all()


def test_a_grey_picture_stays_grey():
    grey = Image.fromarray(leather()[..., 0].astype(np.uint8))
    assert import_makehuman.covered(grey, CORNERS, WAY).mode == "L"


def test_the_outline_follows_the_size_of_the_picture():
    asset = "clothes/male_casualsuit06"
    whole, way = import_makehuman.lettering_in(asset, (2048, 2048))
    half, half_way = import_makehuman.lettering_in(asset, (1024, 1024))
    assert np.allclose(np.array(whole), 2 * np.array(half))
    assert abs(way[0] - 2 * half_way[0]) <= 1
