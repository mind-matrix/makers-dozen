"""How the chest settles under clothes, which hold it in an even curve that has none of the skin's small shapes."""

import numpy as np
from scipy.spatial.distance import cdist

CHEST = (0.62, 0.82)
ASIDE = (0.03, 0.18)
"""Between which shares of the body's height, and how far to a side in metres, the chest is searched for its most finely
meshed place."""
FINEST = 24
INNER, OUTER = 0.034, 0.055
"""How far from the middle of such a place its vertices settle, and how far those are that they settle between, in
metres."""
EVENNESS = 1e-5
"""How little what settles keeps of its own shape, for each square metre that a vertex stands for. At 0 it keeps all."""


def curve(distances):
    """The bend of a thin plate between places `distances` apart."""
    return distances**2 * np.log(np.maximum(distances, 1e-9))


def settling(cage, triangles):
    """Where the vertices of `cage` go under clothes: for the left and the right side the vertices that settle, those
    they settle between, and the share of each of the latter in each of the former."""
    edges = np.concatenate([triangles[:, [0, 1]], triangles[:, [1, 2]], triangles[:, [2, 0]]])
    lengths = np.linalg.norm(cage[edges[:, 0]] - cage[edges[:, 1]], axis=1)
    ends, both = np.concatenate([edges[:, 0], edges[:, 1]]), np.concatenate([lengths, lengths])
    counts = np.bincount(ends, minlength=len(cage))
    spacing = np.where(counts > 0, np.bincount(ends, both, len(cage)) / np.maximum(counts, 1), np.inf)
    height = (cage[:, 1] - cage[:, 1].min()) / np.ptp(cage[:, 1])
    on_chest = (height > CHEST[0]) & (height < CHEST[1])
    on_chest &= cage[:, 2] > cage[on_chest, 2].mean()
    sides = []
    for side in (1.0, -1.0):
        aside = cage[:, 0] * side
        candidates = np.flatnonzero(on_chest & (aside > ASIDE[0]) & (aside < ASIDE[1]))
        middle = cage[candidates[np.argsort(spacing[candidates])[:FINEST]]].mean(axis=0)
        away = np.linalg.norm(cage - middle, axis=1)
        inner, between = np.flatnonzero(away < INNER), np.flatnonzero(away < OUTER)
        _, _, axes = np.linalg.svd(cage[between] - cage[between].mean(axis=0), full_matrices=False)
        flat = (cage - middle) @ axes[:2].T
        plane = np.concatenate([np.ones((len(between), 1)), flat[between]], axis=1)
        bends = curve(cdist(flat[between], flat[between]))
        bends += np.diag((away[between] < INNER) * EVENNESS / spacing[between] ** 2)
        bends = np.block([[bends, plane], [plane.T, np.zeros((3, 3))]])
        reach = np.concatenate(
            [curve(cdist(flat[inner], flat[between])), np.ones((len(inner), 1)), flat[inner]], axis=1
        )
        sides.append((inner, between, np.linalg.solve(bends, reach.T).T[:, : len(between)]))
    return sides


def add_settling(writer, cage, triangles):
    for name, (inner, between, shares) in zip(("Left", "Right"), settling(cage, triangles)):
        writer.add(f"settled{name}", inner.astype(np.uint16))
        writer.add(f"settledBetween{name}", between.astype(np.uint16))
        writer.add_quantized(f"settledShares{name}", shares)
