"""The default body's joints as the recorded clips hold them, and the few joints that carry a point best through them.

The application moves every vertex with four joints at most. Cloth over a shoulder follows more: the arm, the shoulder,
the collarbone, the neck and the spine all pull at it. Leaving out the weakest would let neighbours that lose different
ones come apart, so the four and their weights are those that keep each vertex closest to where all its joints take it.
"""

import itertools

import numpy as np

INFLUENCES = 4
CANDIDATES = 7
FRAMES = {"idle": 2, "walk": 4, "run": 4, "wave": 4, "clap": 4, "jump": 4, "kick": 4, "punch": 4}
BESIDE = 0.03
KEEP_WEIGHTS = 1e-4
BLOCK = 2000


def rotations_of(turns):
    """The rotation matrices of unit quaternions with x, y, z before w."""
    x, y, z, w = np.moveaxis(turns, -1, 0)
    return np.stack([
        np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], axis=1),
        np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], axis=1),
        np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], axis=1),
    ], axis=1)


def pose(body, motion, clip, frame):
    """The turn and the move of each joint of `body` from rest to the frame `frame` of `clip`."""
    rest, parents = body["jointTemplate"].astype(np.float64), body["jointParents"].ravel()
    recorded = np.tile([0.0, 0.0, 0.0, 1.0], (len(parents), 1))
    recorded[motion["joints"].ravel()] = motion[f"{clip}Turns"][frame].reshape(-1, 4)
    local = rotations_of(recorded / np.linalg.norm(recorded, axis=1, keepdims=True))
    turns, places = np.empty_like(local), np.empty((len(parents), 3))
    for joint, parent in enumerate(parents):
        if parent < 0:
            turns[joint], places[joint] = local[joint], rest[joint]
            continue
        turns[joint] = turns[parent] @ local[joint]
        places[joint] = places[parent] + turns[parent] @ (rest[joint] - rest[parent])
    return turns, places - np.einsum("jab,jb->ja", turns, rest)


class FewJoints:
    """Finds the few joints of `body` that move points as all of their influences do throughout the clips of
    `motion`."""

    def __init__(self, body, motion):
        poses = [pose(body, motion, clip, frame) for clip, count in FRAMES.items()
                 for frame in np.linspace(0, len(motion[f"{clip}Turns"]), count, endpoint=False).astype(int)]
        self.turns = np.stack([turns for turns, _ in poses])
        self.moves = np.stack([moves for _, moves in poses])

    def carrying(self, points, normals, influence):
        """The joints of each point and their weights, whole numbers that sum to 255."""
        joints, weights, error = zip(*(
            self._carrying(points[at : at + BLOCK], normals[at : at + BLOCK], influence[at : at + BLOCK])
            for at in range(0, len(points), BLOCK)))
        joints, weights, error = np.concatenate(joints), np.concatenate(weights), np.concatenate(error)
        print(f"  four joints are {error.mean() * 1e3:.2f} mm off all of them, {error.max() * 1e3:.1f} mm at most")
        whole = np.floor(weights * 255).astype(int)
        whole[np.arange(len(whole)), weights.argmax(axis=1)] += 255 - whole.sum(axis=1)
        return joints.astype(np.uint8), whole.astype(np.uint8)

    def _carrying(self, points, normals, influence):
        rows = np.arange(len(points))
        candidates = np.argsort(-influence, axis=1)[:, :CANDIDATES]
        shares = np.take_along_axis(influence, candidates, axis=1)
        places = np.stack([points, points + normals * BESIDE], axis=1)
        turned = np.einsum("fjab,vpb->vfpaj", self.turns, places) + np.moveaxis(self.moves, 1, 2)[None, :, None]
        whole = np.einsum("vfpaj,vj->vfpa", turned, influence)
        apart = np.take_along_axis(turned, candidates[:, None, None, None], axis=4) - whole[..., None]
        apart = apart.reshape(len(points), -1, CANDIDATES)
        spread = np.einsum("vra,vrb->vab", apart, apart) / (apart.shape[1] / 3.0)
        best, weights = np.full(len(points), np.inf), np.empty((len(points), INFLUENCES))
        joints = np.empty((len(points), INFLUENCES), dtype=int)
        for chosen in map(list, itertools.combinations(range(CANDIDATES), INFLUENCES)):
            among = spread[:, chosen][:, :, chosen]
            held = np.linalg.inv(among + np.eye(INFLUENCES) * KEEP_WEIGHTS)
            kept = np.einsum("vab,vb->va", held, shares[:, chosen]) * KEEP_WEIGHTS
            alike = held.sum(axis=2)
            found = kept + alike * ((1.0 - kept.sum(axis=1)) / alike.sum(axis=1))[:, None]
            found = np.maximum(found, 0.0)
            found /= found.sum(axis=1, keepdims=True)
            error = np.einsum("va,vab,vb->v", found, among, found)
            better = error < best
            best[better], weights[better] = error[better], found[better]
            joints[better] = candidates[rows[better][:, None], np.array(chosen)[None]]
        return joints, weights, np.sqrt(np.maximum(best, 0.0))
