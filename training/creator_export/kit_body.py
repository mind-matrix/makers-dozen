"""The body that developers model clothes and items around, as `body.mdca` holds it: an average adult at rest."""

import numpy as np
from container import read_arrays
from drape import StandingBody
from scipy.sparse import csr_matrix

PARTS = {
    "head": ("neck03", "head", "eye", "lid", "jaw", "mouth", "cheek", "brow"),
    "neck": ("neck01", "neck02"),
    "chest": ("spine01", "spine02", "clavicle", "shoulder01", "shoulderFlesh"),
    "waist": ("spine03", "spine04"),
    "hips": ("spine05", "root", "pelvis", "hipFlesh"),
    "upper-arms": ("upperarm", "elbowFlesh"),
    "forearms": ("lowerarm",),
    "hands": ("wrist", "metacarpal", "finger"),
    "thighs": ("upperleg", "kneeFlesh"),
    "shins": ("lowerleg",),
    "feet": ("foot", "toe"),
}
"""The parts of the body in the order of `BodyPart` in `GarmentWear.h`, and how the names of their joints begin."""


def unit(vectors):
    return vectors / np.maximum(np.linalg.norm(vectors, axis=-1, keepdims=True), 1e-12)


def normals_of(points, triangles):
    """The normal of each point: the mean of those of the triangles around it by their areas."""
    corners = points[triangles]
    across = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    normals = np.zeros_like(points)
    for corner in range(3):
        np.add.at(normals, triangles[:, corner], across)
    return unit(normals)


class KitBody(StandingBody):
    """The template body. `cage` are the points that clothes are bound to, the first points of the finer `skin`, whose
    triangles are `faces`. `rig` is how much each joint moves each point of the cage, `flesh_limbs` how much the joints
    of the limbs move the flesh, whose points come last."""

    def __init__(self, folder):
        arrays, motion = read_arrays(folder / "body.mdca"), read_arrays(folder / "motion.mdca")
        self.cage = arrays["cageTemplate"].astype(float)
        rows, columns = arrays["stencilRows"].ravel(), arrays["stencilVertices"].ravel()
        stencils = csr_matrix((arrays["stencilWeights"].ravel(), columns, rows), (len(rows) - 1, len(self.cage)))
        self.skin_points = stencils @ self.cage
        self.uvs = arrays["renderUvs"] / 65535.0
        self.render_faces = arrays["triangles"].astype(int)
        self.render_sources = arrays["renderSources"].ravel().astype(int)
        self.faces = self.render_sources[self.render_faces]
        self.skin_normals = normals_of(self.skin_points, self.faces)
        super().__init__(arrays, motion, self.skin_points, self.skin_normals)
        self.parents = arrays["jointParents"].ravel()
        self.rig = self.influence[: len(self.cage)]
        self.cage_normals = self.skin_normals[: len(self.cage)]
        quads = self.faces[::2, 0].reshape(-1, 4)
        self.triangles = np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
        self.flesh_limbs = arrays["fleshLimbs"] / 255.0
        self.floor = self.skin_points[:, 1].min()
        corners = self.skin_points[self.faces]
        sizes = np.linalg.norm(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]), axis=1) / 6.0
        self.areas = np.bincount(self.faces.ravel(), np.repeat(sizes, 3), len(self.skin_points))
        self.part_of = self.parts_by(self.influence).argmax(axis=1)

    def cage_point(self, place):
        """The point of the cage closest to `place`, whose height is measured from the floor."""
        return int(np.linalg.norm(self.cage - place - [0.0, self.floor, 0.0], axis=1).argmin())

    def parts_by(self, influence):
        """How much of `influence` each part of the body has."""
        shares = np.zeros((len(influence), len(PARTS)))
        for joint, name in enumerate(self.names):
            part = next(index for index, begins in enumerate(PARTS.values()) if name.startswith(begins))
            shares[:, part] += influence[:, joint]
        return shares

    def height_over(self, points):
        """How high each point is above the skin closest to it, less than 0 inside of the body, and which skin that
        is."""
        distance, near = self.bare[0].query(points, k=6)
        off = points[:, None] - self.skin_points[near]
        heights = np.einsum("pkc,pkc->pk", off, self.skin_normals[near])
        share = 1.0 / np.maximum(distance, 1e-4) ** 2
        height = (heights * share).sum(axis=1) / share.sum(axis=1)
        far = distance[:, 0] > 0.02
        height[far] = np.sign(heights[far, 0]) * distance[far, 0]
        return height, near[:, 0]
