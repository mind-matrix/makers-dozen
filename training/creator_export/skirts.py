"""Cuts skirts from scratch around the body as it stands, so that they hang level and even between the legs."""

import dataclasses

import numpy as np
from scipy.ndimage import gaussian_filter, gaussian_filter1d

from crafted import on_triangles
from tailor import NOWHERE, Cloth

COLUMNS = 44
DIRECTIONS = 224
ROW = 0.045
SLICE = 0.012
EASE = 0.007
HEM_LIP = 0.010
WAIST_LIP = 0.005
EVEN_AROUND = 7.0
EVEN_DOWN = 2.0
FOLDS = ((5, 0.45, 0.9), (8, 0.4, 2.3), (11, 0.15, 0.4))
"""Folds around a skirt: how many, their share in the whole, and where they start."""
FOLDS_FROM = 0.10
NEAR_SKIN = 24
EVEN_WEIGHTS = (1.2, 2.2)
QUAD = ((1, 0), (1, 1), (0, 1), (0, 0))
"""How far down and to the right the corners of a quad are."""
HALVES_APART = 1.5
PICTURE = 4.0


@dataclasses.dataclass(frozen=True)
class SkirtCut:
    """How far below the hip joints the hem is and how far above them the waist, how much further out the cloth is with
    each metre below the hips, and how deep its folds are at the hem. In metres."""

    waist: float
    hem: float
    flare: float
    folds: float


def outlines(body, middle, heights):
    """How far out the body reaches at each of `heights`, from the waist down, in `DIRECTIONS` around `middle`. Cloth
    hangs straight down from the widest place above."""
    angles = np.linspace(0.0, 2.0 * np.pi, DIRECTIONS, endpoint=False)
    ways = np.stack([np.sin(angles), np.cos(angles)], axis=1)
    skin = body.surface[np.flatnonzero(body.on_arms(body.influence) < 0.05)]
    reach = np.empty((len(heights), DIRECTIONS))
    for row, height in enumerate(heights):
        at = skin[np.abs(skin[:, 1] - height) < SLICE][:, [0, 2]] - middle
        reach[row] = (at @ ways.T).max(axis=0)
    return angles, ways, np.maximum.accumulate(reach, axis=0)


def closed_curve(reach, ways):
    """The curve around which every one of `ways` reaches as far as `reach`, evenly spaced from the middle of the front,
    and how long it is."""
    slope = (np.roll(reach, -1) - np.roll(reach, 1)) / (4.0 * np.pi / DIRECTIONS)
    curve = reach[:, None] * ways + slope[:, None] * np.stack([ways[:, 1], -ways[:, 0]], axis=1)
    curve = np.concatenate([curve, curve[:1]])
    along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(curve, axis=0), axis=1))])
    places = np.linspace(0.0, along[-1], COLUMNS, endpoint=False)
    return np.stack([np.interp(places, along, curve[:, axis]) for axis in (0, 1)], axis=1), along[-1]


def influence_of(body, places):
    """Which joints the cloth at `places`, a grid of rows and columns, follows: those of the skin around it."""
    tree, indices = body.armless
    distance, near = tree.query(places.reshape(-1, 3), k=NEAR_SKIN)
    shares = 1.0 / np.maximum(distance, 0.004) ** 2
    influence = np.einsum("vk,vkj->vj", shares / shares.sum(axis=1, keepdims=True), body.influence[indices[near]])
    influence = influence.reshape(*places.shape[:2], -1)
    down, around = EVEN_WEIGHTS
    influence = gaussian_filter1d(influence, down, axis=0, mode="nearest")
    influence = gaussian_filter1d(influence, around, axis=1, mode="wrap")
    return influence / influence.sum(axis=2, keepdims=True)


def laid_flat(places, girths, downs):
    """The texture coordinates of each quad of the grid, whose front and back are cut from one piece each: along the
    cloth from the middle of the piece, and down."""
    rows = len(places) - 1
    corners = np.empty((rows, COLUMNS, 4, 2))
    for column in range(COLUMNS):
        is_front = column < COLUMNS // 4 or column >= COLUMNS * 3 // 4
        middle = (0 if column < COLUMNS // 4 else COLUMNS) if is_front else COLUMNS // 2
        for row in range(rows):
            for corner, (down, right) in enumerate(QUAD):
                across = (column + right - middle) / COLUMNS * girths[row + down]
                corners[row, column, corner] = across + HALVES_APART * (1 if is_front else 2), downs[row + down]
    return corners.reshape(-1, 4, 2) / PICTURE


def skirt(cut, body, cage, triangles):
    """The cage of a skirt, bound to the skin at rest."""
    hips = body.places[body.joint("upperleg01.L")][1]
    count = int(round((cut.waist + cut.hem) / ROW)) + 1
    heights = np.linspace(hips + cut.waist, hips - cut.hem, count)
    trunk = body.surface[body.on_arms(body.influence) < 0.05]
    around_hips = trunk[np.abs(trunk[:, 1] - hips) < SLICE]
    middle = np.array([0.0, (around_hips[:, 2].max() + around_hips[:, 2].min()) / 2])
    angles, ways, reach = outlines(body, middle, heights)
    reach = gaussian_filter(reach, (EVEN_DOWN, EVEN_AROUND), mode=("nearest", "wrap")) + EASE
    below = np.maximum(hips - heights, 0.0)[:, None]
    waves = sum(share * np.cos(number * angles + start) for number, share, start in FOLDS)
    folded = cut.folds * np.clip((below - FOLDS_FROM) / max(cut.hem - FOLDS_FROM, 1e-3), 0.0, 1.0) ** 1.5
    curves = [closed_curve(row, ways) for row in reach + cut.flare * below]
    rings = np.stack([curve for curve, _ in curves])
    girths = np.array([girth for _, girth in curves])
    outwards = rings / np.linalg.norm(rings, axis=2, keepdims=True)
    turn = np.arctan2(rings[..., 0], rings[..., 1]) % (2.0 * np.pi)
    rings = rings + outwards * (folded * np.stack([np.interp(row, angles, waves, period=2.0 * np.pi) for row in turn]))[
        ..., None]

    rings = np.concatenate([rings[:1] - outwards[:1] * WAIST_LIP, rings, rings[-1:] - outwards[-1:] * HEM_LIP])
    heights = np.concatenate([heights[:1] - 0.001, heights, heights[-1:] + 0.001])
    girths = np.concatenate([girths[:1], girths, girths[-1:]])
    places = np.stack([rings[..., 0], np.repeat(heights[:, None], COLUMNS, axis=1), rings[..., 1] + middle[1]], axis=2)
    steps = np.linalg.norm(np.diff(places, axis=0), axis=2).mean(axis=1)
    corners = laid_flat(places, girths, np.concatenate([[0.0], np.cumsum(steps)]))

    influence = influence_of(body, places).reshape(-1, len(body.rest))
    turns, moves = body.skin(influence)
    points = np.linalg.solve(turns, (places.reshape(-1, 3) - moves)[..., None])[..., 0]
    vertex = lambda row, column: row * COLUMNS + column % COLUMNS
    quads = np.array([[vertex(row + down, column + right) for down, right in QUAD]
                      for row in range(len(places) - 1) for column in range(COLUMNS)])
    references, weights = on_triangles(points, cage, triangles)
    return Cloth(points, quads, corners, np.full_like(corners, NOWHERE), references, weights, influence)
