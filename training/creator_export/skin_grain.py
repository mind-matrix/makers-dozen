"""Makes the tiles that skin is painted with, `skin_grain.jpg` and `skin_clouds.png`.

`skin_grain.jpg` holds three tiles of skin seen from close by, each the height of its surface. Red holds the pores of
the face, pits that lie between fine furrows. Green holds the furrows that cross all other skin and part it into little
facets. Blue holds the crinkles of thin old skin, which run along the tile's rows. All three go on past every edge where
they end at the other. No two characters need other tiles: how deep each one shows, and where, is up to the creator.

`skin_clouds.png` holds smooth noise that repeats too: clouds of bumps of three sizes (red), and bumps of one size
(green).
"""

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates
from scipy.spatial import cKDTree

SIZE = 512
QUALITY = 93
PORE_GAP = 15.0
"""How far pores lie apart at least, in texels."""
PORE_WIDTH = (2.2, 4.4)
FACET_GAPS = (17.0, 9.0)
CRINKLE_GAP = (74.0, 13.0)
"""How long and how wide the cushions between crinkles are, in texels."""
CLOUD_SIZE = 256
CLOUD_BUMPS = 16
"""How many of the largest bumps of the clouds lie side by side in their tile, and half of how many single ones do. The
same as `CLOUD_BUMPS` in `SkinWear.slang`."""


def noise(chance, down, across=None):
    """Smooth noise that repeats, with a mean of 0 and a spread of 1, whose bumps are about `down` texels high and
    `across` wide, or as wide as high."""
    sigma = (down, across or down)
    value = gaussian_filter(chance.standard_normal((SIZE, SIZE)), sigma, mode="wrap")
    return (value - value.mean()) / value.std()


def apart(chance, gap):
    """Points scattered over the tile, none closer to another than `gap`, across the edges too."""
    kept = np.empty((0, 2))
    for _ in range(24):
        darts = chance.uniform(0.0, SIZE, (int(4 * SIZE * SIZE / gap**2), 2))
        if len(kept):
            darts = darts[cKDTree(kept, boxsize=SIZE).query(darts)[0] > gap]
        close = cKDTree(darts, boxsize=SIZE).query_pairs(gap, output_type="ndarray")
        lost = np.unique(close.max(axis=1)) if len(close) else []
        kept = np.concatenate([kept, np.delete(darts, lost, axis=0)])
    return kept


def places():
    down, across = np.mgrid[0:SIZE, 0:SIZE]
    return np.stack([across, down], axis=-1).reshape(-1, 2).astype(np.float64)


def facets(chance, gap, bent=2.5, stretch=1.0, bends=6):
    """How far every texel is from the furrow between the two scattered points closest to it, in texels. The facets are
    `stretch` times as long along the rows as they are high, and the furrows wander by `bent` texels every `bends`."""
    shrunk = np.array([1.0 / stretch, 1.0])
    grid = (places() + np.stack([noise(chance, bends).ravel(), noise(chance, bends).ravel()], axis=1) * bent) * shrunk
    points = apart(chance, gap)
    points = np.concatenate([points + np.array([x, y]) * SIZE for x in (-1, 0, 1) for y in (-1, 0, 1)]) * shrunk
    away, near = cKDTree(points).query(grid, k=2)
    between = points[near[:, 1]] - points[near[:, 0]]
    across = np.maximum(np.linalg.norm(between, axis=1), 1e-6)
    return ((away[:, 1] ** 2 - away[:, 0] ** 2) / (2.0 * across)).reshape(SIZE, SIZE)


def furrows(distance, width):
    return np.exp(-((distance / width) ** 2) * 0.5) if width > 1.5 else np.exp(-distance / width)


def pores(chance):
    """The skin of a cheek: pits of all sizes, longer than wide and all leaning about one way, in a net of furrows."""
    points = apart(chance, PORE_GAP)
    sizes = chance.uniform(0.0, 1.0, len(points)) ** 1.8
    turns = np.radians(chance.normal(100.0, 22.0, len(points)))
    height = np.zeros((SIZE, SIZE))
    reach = 14
    for (x, y), size, turn in zip(points, sizes, turns):
        columns, rows = np.arange(int(x) - reach, int(x) + reach + 1), np.arange(int(y) - reach, int(y) + reach + 1)
        dx, dy = np.meshgrid(columns - x, rows - y)
        width = PORE_WIDTH[0] + (PORE_WIDTH[1] - PORE_WIDTH[0]) * size
        along, over = dx * np.cos(turn) + dy * np.sin(turn), dy * np.cos(turn) - dx * np.sin(turn)
        away = np.sqrt((along / (1.35 + 0.05 * along.clip(0.0, 6.0))) ** 2 + over**2) / width
        pit = np.exp(-(away**2.6)) - 0.16 * np.exp(-((away - 1.75) ** 2) * 3.0)
        height[np.ix_(rows % SIZE, columns % SIZE)] -= pit * (0.45 + 0.55 * size)
    net = furrows(facets(chance, PORE_GAP * 1.15, 4.0), 1.7) * (0.55 + 0.25 * noise(chance, 20))
    return height - 0.10 * net + 0.09 * noise(chance, 9) + 0.035 * noise(chance, 1.6)


def fine_lines(chance):
    """The facets of the skin of a limb: a coarse net of furrows with a finer one in it."""
    coarse, fine = (furrows(facets(chance, gap, 3.0, 1.35), 1.6 + gap * 0.03) for gap in FACET_GAPS)
    return -0.62 * coarse - 0.24 * fine + 0.10 * noise(chance, 7) + 0.03 * noise(chance, 1.4)


def crinkles(chance):
    """Thin old skin: long narrow cushions side by side, with sharp crinkles between them."""
    length, width = CRINKLE_GAP
    grid = places().reshape(SIZE, SIZE, 2)
    stretch = length / width
    lifted = facets(chance, width * 1.9, 9.0, stretch * 0.75, 24)
    second = facets(chance, width * 1.1, 6.0, stretch * 0.55, 18)
    cushion = 1.0 - np.exp(-lifted / 4.2)
    small = 1.0 - np.exp(-second / 2.4)
    waves = map_coordinates(
        noise(chance, 5, 26), (grid[..., 1] + 5.0 * noise(chance, 30), grid[..., 0]), order=1, mode="grid-wrap"
    )
    return 0.60 * cushion + 0.20 * small + 0.12 * waves + 0.03 * noise(chance, 1.6)


def levelled(height):
    """`height` without its slow changes, as bytes: the middle grey is its mean, and hardly any of it is cut off."""
    height = height - gaussian_filter(height, 40.0, mode="wrap")
    height = height - height.mean()
    span = np.percentile(np.abs(height), 99.8)
    return np.uint8(np.round(np.clip(height / span, -1.0, 1.0) * 127.0 + 128.0))


def bumps(chance, count):
    """Noise from 0 to 1 in a tile with `count` bumps side by side."""
    heights = chance.uniform(0.0, 1.0, (count, count))
    at = (np.arange(CLOUD_SIZE) + 0.5) * count / CLOUD_SIZE
    cell = at.astype(int)
    eased = (at - cell) ** 2 * (3.0 - 2.0 * (at - cell))
    rows = heights[cell] * (1.0 - eased[:, None]) + heights[(cell + 1) % count] * eased[:, None]
    return rows[:, cell] * (1.0 - eased) + rows[:, (cell + 1) % count] * eased


def clouds(chance):
    layers = [bumps(chance, CLOUD_BUMPS * 2**layer) * 0.5**layer for layer in range(3)]
    return np.stack([sum(layers) / 1.75, bumps(chance, CLOUD_BUMPS * 2), np.zeros((CLOUD_SIZE, CLOUD_SIZE))], axis=-1)


def write_grain(folder):
    chance = np.random.default_rng(23)
    image = np.stack([levelled(tile(chance)) for tile in (pores, fine_lines, crinkles)], axis=-1)
    Image.fromarray(image).save(folder / "skin_grain.jpg", quality=QUALITY, subsampling=0, optimize=True)
    drifting = np.uint8(np.round(clouds(chance) * 255.0))
    Image.fromarray(drifting).save(folder / "skin_clouds.png", optimize=True)
