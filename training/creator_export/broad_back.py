"""Binds the back of a top to the broad shape of the back it hangs on instead of to the skin right under it.

Cloth hangs straight from the shoulder blades to the seat. Bound to the skin, it would stand out from every back that is
less hollow than the one it was draped on.
"""

import numpy as np
from drape import BACKWARDS, BESIDE_ARMPIT, smoothstep
from export_body import ahead_of_the_rest, strongest

REFERENCE_SPACING = 0.035
SPOT_SPACING = 0.075
SPOT_REACH = 0.085
SHARE_REACH = 0.07
BELOW_SHOULDER = (-0.10, 0.03)
BELOW_HIPS = 0.12
LEAST_SHARE = 0.01


def spread_out(points, spacing):
    """Indices of `points` that are at least `spacing` apart and leave none further than that from the closest."""
    chosen = [int(np.argmax(points[:, 1]))]
    away = np.linalg.norm(points - points[chosen[0]], axis=1)
    while away.max() > spacing:
        chosen.append(int(np.argmax(away)))
        away = np.minimum(away, np.linalg.norm(points - points[chosen[-1]], axis=1))
    return np.array(chosen)


def nearness(points, normals, others, other_normals, reach):
    """How close each of `others` is to each point, from 0 to 1, on the same side of the body."""
    apart = ((points[:, None] - others[None]) ** 2).sum(axis=2)
    return np.exp(-apart / (2.0 * reach * reach)) * np.maximum(normals @ other_normals.T, 0.0)


def unit(vectors):
    return vectors / np.maximum(np.linalg.norm(vectors, axis=1, keepdims=True), 1e-9)


class BroadBack:
    """Spots on the back of a body and the `vertices` of a garment that hang from them. Every spot is the mean of the
    cage's vertices `references` by its row of `reference_shares`. A vertex goes `hold` of the way from where the skin
    takes it to `offsets` off the mean of its four `spots` by `shares`. The shares are whole numbers up to 255."""

    def __init__(self, points, references, weights, cage, cage_normals, on_arms, body):
        shoulder = body.rest[body.joint("upperarm01.L")][1]
        hips = body.rest[body.joint("upperleg01.L")][1]
        neck = body.rest[body.joint("neck01")][1]
        trunk = (on_arms < 0.05) & (cage[:, 1] < neck) & (cage[:, 1] > hips - BELOW_HIPS) & (cage_normals[:, 2] < 0.0)
        trunk = np.flatnonzero(trunk)
        self.references = trunk[spread_out(cage[trunk], REFERENCE_SPACING)]
        spots = trunk[spread_out(cage[trunk], SPOT_SPACING)]
        near = nearness(
            cage[spots], cage_normals[spots], cage[self.references], cage_normals[self.references], SPOT_REACH
        )
        self.reference_shares = np.round(near / near.max(axis=1, keepdims=True) * 255).astype(np.uint8)

        normals = unit(np.einsum("vk,vkc->vc", weights, cage_normals[references]))
        hold = smoothstep(*BACKWARDS, -normals[:, 2]) * (1.0 - np.clip(on_arms[references].mean(axis=1), 0.0, 1.0))
        hold *= 1.0 - smoothstep(shoulder + BELOW_SHOULDER[0], shoulder + BELOW_SHOULDER[1], points[:, 1])
        for armpit in body.armpits():
            hold *= smoothstep(*BESIDE_ARMPIT, np.linalg.norm(points - armpit, axis=1))
        self.vertices = np.flatnonzero(hold > LEAST_SHARE)
        self.hold = np.round(hold[self.vertices] * 255).astype(np.uint8)
        near = nearness(points[self.vertices], normals[self.vertices], cage[spots], cage_normals[spots], SHARE_REACH)
        self.spots, self.shares = strongest(ahead_of_the_rest(near))
        self.offsets = points[self.vertices] - self.means(cage)

    def means(self, cage):
        """The mean of the spots of every vertex on a body with `cage`."""
        shares = self.reference_shares / self.reference_shares.sum(axis=1, keepdims=True, dtype=float)
        places = shares @ cage[self.references]
        return np.einsum("vk,vkc->vc", self.shares / 255.0, places[self.spots])

