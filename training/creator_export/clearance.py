"""Tells how far the arms and the items of a posed character are from its body, so that no move leads through it."""

import numpy as np
from kit_body import KitBody, normals_of
from scipy.sparse import csr_matrix
from scipy.spatial import cKDTree

OF_ARM = ("upperarm", "elbowFlesh", "lowerarm", "wrist", "finger", "metacarpal")
"""How the names of the joints of an arm begin."""
OF_HOLE = 0.05
"""From which share of an arm on a point is next to the hole that the arm leaves."""
STATIONS = 9
"""At how many places along each bone of an arm its thickness is known."""


class PosedBody:
    """The skin of a body in one pose, without its arms. `is_edge` tells the points around the holes they leave."""

    def __init__(self, places, normals, is_edge):
        self.places, self.normals, self.is_edge, self.tree = places, normals, is_edge, cKDTree(places)

    def heights(self, points):
        """How far each point is above the skin, less than 0 inside of the body; endless next to a hole."""
        distance, near = self.tree.query(np.asarray(points, dtype=float))
        side = np.einsum("...c,...c->...", points - self.places[near], self.normals[near])
        return np.where(self.is_edge[near], np.inf, np.where(side < 0.0, -distance, distance))


class Clearance:
    """Poses the skin of the template body and measures how far things are from it."""

    def __init__(self, kit: KitBody):
        self.kit = kit
        self.influence, self.rig = csr_matrix(kit.influence), csr_matrix(kit.rig)
        self.arm_shares = {side: self._moved_by(side) for side in "LR"}
        self.side_of = {side: share > 0.5 for side, share in self.arm_shares.items()}
        self.girths = self._girths()

    def _moved_by(self, side):
        joints = [name.startswith(OF_ARM) and name.endswith(f".{side}") for name in self.kit.names]
        return self.kit.influence[:, joints].sum(axis=1)

    def _girths(self):
        """How thick the left arm is at `STATIONS` places along the upper arm and along the forearm."""
        rest, names = self.kit.rest, self.kit.names
        joints = [rest[names.index(f"{name}.L")] for name in ("upperarm01", "lowerarm01", "wrist")]
        skin, girths = self.kit.skin_points[self.side_of["L"]], []
        for start, end in zip(joints, joints[1:]):
            way = end - start
            along = (skin - start) @ way / (way @ way)
            off = np.linalg.norm(skin - start - along[:, None] * way, axis=1)
            at = np.linspace(0.0, 1.0, STATIONS)
            girths.append(np.array([off[(np.abs(along - share) < 0.06) & (off < 0.09)].mean() for share in at]))
        return girths

    def _posed(self, points, influence, turns, joints):
        matrices = turns.as_matrix()
        offsets = joints - np.einsum("jab,jb->ja", matrices, self.kit.rest)
        rows = np.concatenate([matrices, offsets[..., None]], axis=2).reshape(-1, 12)
        moved = (influence @ rows).reshape(-1, 3, 4)
        return np.einsum("pab,pb->pa", moved[..., :3], points) + moved[..., 3]

    def skin(self, turns, joints):
        """Every point of the skin when each joint is turned by `turns` and is at `joints`."""
        return self._posed(self.kit.skin_points, self.influence, turns, joints)

    def body(self, turns, joints):
        """The posed skin without the arms, as coarse as the cage that clothes are bound to."""
        places = self._posed(self.kit.cage, self.rig, turns, joints)
        normals = normals_of(places, self.kit.triangles)
        shares = np.maximum(self.arm_shares["L"], self.arm_shares["R"])[: len(places)]
        kept = shares <= 0.5
        return PosedBody(places[kept], normals[kept], shares[kept] > OF_HOLE)
