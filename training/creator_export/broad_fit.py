"""Binds the back of a top and the cloth under its arms to the broad shape of the body, not to the skin right there.

Cloth hangs straight from the shoulder blades to the seat. Bound to the skin, it would stand out from every back that is
less hollow than the one it was draped on. Under the arms, neighbours would follow the skin of the arm and that of the
ribs, and cross each other where those are closer than on the body it was draped on.
"""

import dataclasses

import numpy as np
from drape import BACKWARDS, BESIDE_ARMPIT, smoothstep
from export_body import ahead_of_the_rest, strongest_nodes


@dataclasses.dataclass(frozen=True)
class Spacing:
    """How far apart the vertices that spots are the mean of lie, and the spots; how far around it a spot takes the mean
    of the skin, and how far around it cloth hangs from it. In metres."""

    references: float
    spots: float
    spot_reach: float
    share_reach: float


BACK = Spacing(references=0.035, spots=0.075, spot_reach=0.085, share_reach=0.07)
UNDERARM = Spacing(references=0.030, spots=0.055, spot_reach=0.045, share_reach=0.045)
UNDERARM_AROUND = 0.20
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


def nearness(points, others, reach):
    """How close each of `others` is to each point, from 0 to 1."""
    return np.exp(-((points[:, None] - others[None]) ** 2).sum(axis=2) / (2.0 * reach * reach))


def unit(vectors):
    return vectors / np.maximum(np.linalg.norm(vectors, axis=1, keepdims=True), 1e-9)


class BroadFit:
    """Spots on the skin of a body and the `vertices` of a top that hang from them: its back, and under the arms the
    cloth that `spans` the creases. Every spot is the mean of the cage's vertices `references` by its row of
    `reference_shares`. A vertex goes `hold` of the way from where the skin takes it to `offsets` off the mean of its
    four `spots` by `shares`. The shares are whole numbers up to 255. Vertices may occur twice."""

    def __init__(self, points, references, weights, cage, cage_normals, on_arms, body, spans):
        self.points, self.cage, self.cage_normals = points, cage, cage_normals
        self.normals = unit(np.einsum("vk,vkc->vc", weights, cage_normals[references]))
        self.references = np.empty(0, dtype=int)
        self.reference_shares = np.empty((0, 0), dtype=np.uint8)
        self.vertices, self.hold = np.empty(0, dtype=int), np.empty(0, dtype=np.uint8)
        self.spots, self.shares = np.empty((0, 4), dtype=np.uint8), np.empty((0, 4), dtype=np.uint8)
        self._hang_back(on_arms, body, references)
        self._hang_underarms(body, spans)
        self.offsets = points[self.vertices] - self.means(cage)

    def _hang_back(self, on_arms, body, references):
        cage, normals = self.cage, self.cage_normals
        shoulder = body.rest[body.joint("upperarm01.L")][1]
        hips = body.rest[body.joint("upperleg01.L")][1]
        neck = body.rest[body.joint("neck01")][1]
        trunk = (on_arms < 0.05) & (cage[:, 1] < neck) & (cage[:, 1] > hips - BELOW_HIPS) & (normals[:, 2] < 0.0)
        hold = smoothstep(*BACKWARDS, -self.normals[:, 2])
        hold *= 1.0 - np.clip(on_arms[references].mean(axis=1), 0.0, 1.0)
        hold *= 1.0 - smoothstep(shoulder + BELOW_SHOULDER[0], shoulder + BELOW_SHOULDER[1], self.points[:, 1])
        for armpit in body.armpits():
            hold *= smoothstep(*BESIDE_ARMPIT, np.linalg.norm(self.points - armpit, axis=1))
        self._hang(np.flatnonzero(trunk), hold, BACK, self.normals)

    def _hang_underarms(self, body, spans):
        for armpit in body.armpits():
            around = np.linalg.norm(self.cage - armpit, axis=1) < UNDERARM_AROUND
            mine = np.sign(self.points[:, 0]) == np.sign(armpit[0])
            self._hang(np.flatnonzero(around), spans * mine, UNDERARM, None)

    def _hang(self, skin, hold, spacing, facing):
        """Hangs the points by `hold`, from 0 to 1, from new spots on the cage's vertices `skin`. They only hang from
        spots that face as `facing` does, if given."""
        cage, normals = self.cage, self.cage_normals
        references = skin[spread_out(cage[skin], spacing.references)]
        spots = skin[spread_out(cage[skin], spacing.spots)]
        near = nearness(cage[spots], cage[references], spacing.spot_reach)
        near *= np.maximum(normals[spots] @ normals[references].T, 0.0)
        near = np.round(near / near.max(axis=1, keepdims=True) * 255).astype(np.uint8)
        vertices = np.flatnonzero(hold > LEAST_SHARE)
        close = nearness(self.points[vertices], cage[spots], spacing.share_reach)
        if facing is not None:
            close *= np.maximum(facing[vertices] @ normals[spots].T, 0.0)
        chosen, shares = strongest_nodes(ahead_of_the_rest(close))
        before = self.reference_shares
        self.spots = np.concatenate([self.spots, chosen + len(before)])
        self.shares = np.concatenate([self.shares, shares])
        self.reference_shares = np.zeros((len(before) + len(near), before.shape[1] + near.shape[1]), dtype=np.uint8)
        self.reference_shares[: len(before), : before.shape[1]] = before
        self.reference_shares[len(before) :, before.shape[1] :] = near
        self.references = np.concatenate([self.references, references])
        self.vertices = np.concatenate([self.vertices, vertices])
        self.hold = np.concatenate([self.hold, np.round(hold[vertices] * 255).astype(np.uint8)])

    def means(self, cage):
        """The mean of the spots of every vertex on a body with `cage`."""
        shares = self.reference_shares / self.reference_shares.sum(axis=1, keepdims=True, dtype=float)
        places = shares @ cage[self.references]
        return np.einsum("vk,vkc->vc", self.shares / 255.0, places[self.spots])
