"""Works out how flesh follows the bones, by simulating it.

A body whose skin only follows its joints by painted weights caves in at a bent elbow and folds over a lifted shoulder.
So a lattice of soft cells that keep their shape and their volume fills the template body, holds on to its bones, and is
brought into poses all over the range of every joint. What the skin does there is what its weights are fitted to.
"""

import numpy as np
import trimesh
from scipy.sparse import coo_matrix, csr_matrix, diags
from scipy.sparse.linalg import cg

CELL = 0.0135
VOLUME = 3.0
"""How much harder a cell holds its volume than its shape."""
PASSES = 18
"""How many times the cells find their shape and the nodes follow. A tenth of a millimetre is left then."""
CORNERS = np.array([[x, y, z] for x in (0, 1) for y in (0, 1) for z in (0, 1)])


class Lattice:
    """Cubes that fill a closed surface, each as stiff as the next."""

    def __init__(self, surface, faces, size=CELL):
        self.size = size
        mesh = trimesh.Trimesh(surface, faces, process=False)
        low = surface.min(axis=0) - size
        counts = np.ceil((surface.max(axis=0) - low) / size).astype(int) + 1
        grid = np.stack(np.meshgrid(*[np.arange(n) for n in counts], indexing="ij"), axis=-1).reshape(-1, 3)
        inside = self._inside(mesh, low + (grid + 0.5) * size)
        touched = np.unique(np.floor((surface - low) / size).astype(int), axis=0)
        cells = np.unique(np.concatenate([grid[inside], touched]), axis=0)
        corners = (cells[:, None] + CORNERS[None]).reshape(-1, 3)
        nodes, index = np.unique(corners, axis=0, return_inverse=True)
        self.cells = index.reshape(-1, 8)
        self.nodes = low + nodes * size
        lookup = {tuple(cell): at for at, cell in enumerate(cells)}
        place = (surface - low) / size
        base = np.floor(place).astype(int)
        home = np.array([lookup[tuple(cell)] for cell in base])
        share = place - base
        self.surface_nodes = self.cells[home]
        self.surface_shares = np.prod(np.where(CORNERS[None] == 1, share[:, None], 1.0 - share[:, None]), axis=2)
        self.spokes = (CORNERS - 0.5) * size

    @staticmethod
    def _inside(mesh, points):
        """Whether each point is inside, by most of three rays."""
        votes = np.zeros(len(points), dtype=int)
        caster = trimesh.ray.ray_pyembree.RayMeshIntersector(mesh)
        near = np.all((points > mesh.bounds[0]) & (points < mesh.bounds[1]), axis=1)
        for way in ([0.013, 0.021, 1.0], [1.0, 0.017, -0.011], [-0.02, 0.015, -1.0]):
            found = caster.intersects_id(points[near], np.tile(way, (near.sum(), 1)), multiple_hits=True)[1]
            votes[np.flatnonzero(near)] += np.bincount(found, minlength=near.sum()) % 2
        return votes >= 2

    def surface(self, nodes):
        return np.einsum("vk,vkc->vc", self.surface_shares, nodes[self.surface_nodes])


def matched(turned, volume):
    """The turn closest to each matrix, blended with the closest one that keeps the volume, `volume` times as heavy."""
    left, sizes, right = np.linalg.svd(turned)
    flipped = np.linalg.det(left @ right) < 0
    left[flipped, :, 2] *= -1
    sizes[flipped, 2] *= -1
    kept = np.maximum(sizes, 0.15)
    for _ in range(6):
        a, b, c = kept.T
        gradient = np.stack([b * c, a * c, a * b], axis=1)
        excess = a * b * c - 1.0
        kept = np.maximum(kept - gradient * (excess / np.maximum((gradient**2).sum(axis=1), 1e-9))[:, None], 0.15)
    mixed = (1.0 + volume * kept) / (1.0 + volume)
    return np.einsum("cab,cb,cbd->cad", left, mixed, right)


class Flesh:
    """A lattice whose nodes near the bones follow them."""

    def __init__(self, lattice, held):
        self.lattice, self.held = lattice, held
        count = len(lattice.nodes)
        cells = self.cells = lattice.cells[~held[lattice.cells].all(axis=1)]
        rows, columns = np.repeat(cells, 8, axis=1).ravel(), np.tile(cells, (1, 8)).ravel()
        values = np.tile((np.eye(8) - 1.0 / 8.0).ravel(), len(cells))
        whole = coo_matrix((values, (rows, columns)), (count, count)).tocsr()
        self.free = np.flatnonzero(~held)
        self.system = whole[self.free][:, self.free]
        self.coupling = whole[self.free][:, np.flatnonzero(held)]
        self.scaling = diags(1.0 / self.system.diagonal())
        self.gather = csr_matrix((np.ones(cells.size), (cells.ravel(), np.arange(cells.size))), (count, cells.size))
        self.unscale = 1.0 / (lattice.spokes**2).sum(axis=0)[0]

    def settle(self, guess, passes=PASSES):
        """Where the nodes come to rest, with the held ones where `guess` has them."""
        nodes = guess.copy()
        cells, spokes = self.cells, self.lattice.spokes
        fixed = self.coupling @ nodes[self.held]
        for _ in range(passes):
            corners = nodes[cells]
            turned = np.einsum("cka,kb->cab", corners - corners.mean(axis=1, keepdims=True), spokes) * self.unscale
            wanted = np.einsum("cab,kb->cka", matched(turned, VOLUME), spokes)
            pull = (self.gather @ wanted.reshape(-1, 3))[self.free] - fixed
            nodes[self.free] = np.stack([
                cg(self.system, pull[:, axis], nodes[self.free, axis], rtol=2e-4, maxiter=40, M=self.scaling)[0]
                for axis in range(3)
            ], axis=1)
        return nodes
