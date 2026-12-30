"""The template body: Anny's adult cage without its eyes and teeth, the surface refined from it, and its rig."""

import numpy as np

from closed_lips import ClosedLips
from container import to_engine
from landmarks import FaceLandmarks
from subdivision import quads_of, render_vertices, subdivide, subdivide_corners

TONGUE_AT_REST = np.array([0.86, 0.72, 0.96])
FACE_JOINTS = {
    "lidUpper.L": "head",
    "lidUpper.R": "head",
    "lidLower.L": "head",
    "lidLower.R": "head",
    "jaw": "head",
    "mouthCorner.L": "head",
    "mouthCorner.R": "head",
    "cheek.L": "head",
    "cheek.R": "head",
    "browInner.L": "head",
    "browInner.R": "head",
    "browOuter.L": "head",
    "browOuter.R": "head",
}
"""The joints added to the face, and the parent of each."""


def with_tongue_at_rest(cage, is_tongue):
    """`cage` with its tongue lying between the lower teeth, where the template body has it against the upper ones."""
    lowest = np.array([0.0, cage[is_tongue, 1].min(), cage[is_tongue, 2].min()])
    return np.where(is_tongue[:, None], lowest + (cage - lowest) * TONGUE_AT_REST, cage)


class TemplateBody:
    """What Anny's export `header` and `arrays` hold of the template, in metres, facing +Z."""

    def __init__(self, header, arrays):
        cage = to_engine(arrays["templateVertices"]).astype(np.float64)
        quads, corners = quads_of(arrays["faces"], arrays["faceTextureCoordinates"])
        self.landmarks = FaceLandmarks(cage, quads)
        self.cage = with_tongue_at_rest(cage, self.landmarks.is_tongue)
        skin = self.landmarks.is_skin[quads[:, 0]] | self.landmarks.is_tongue[quads[:, 0]]
        self.quads = quads[skin]
        self.stencils, children = subdivide(len(cage), self.quads)
        uv = arrays["textureCoordinates"].astype(np.float64)
        uv = np.stack([uv[:, 0], 1.0 - uv[:, 1]], axis=1)
        self.sources, self.render_uvs, self.triangles = render_vertices(children, subdivide_corners(uv[corners[skin]]))
        self.surface = self.stencils @ self.cage
        self.faces = self.sources[self.triangles]
        labels = header["boneLabels"]
        self.names = labels + list(FACE_JOINTS)
        self.parents = header["boneParents"] + [self.names.index(parent) for parent in FACE_JOINTS.values()]
        self.face_joints = self.landmarks.joint_points(list(FACE_JOINTS))
        self.joint_template = np.concatenate([to_engine(arrays["templateBoneHeads"]), self.face_joints @ self.cage])
        weights = self._painted_weights(arrays, len(labels))
        jaw = self.names.index("jaw")
        self.lips = ClosedLips(
            self.cage, self.landmarks.is_skin, self.landmarks.is_lower_lip, weights[:, jaw], self.joint_template[jaw]
        )
        self.cage = self.lips.cage(self.cage)
        self.surface = self.stencils @ self.cage
        self.weights = self.stencils @ weights

    def _painted_weights(self, arrays, bones):
        """Dense skin weights of the cage over Anny's bones and the face joints."""
        count = len(self.cage)
        weights = np.zeros((count, len(self.names)))
        rows = np.repeat(np.arange(count), arrays["vertexBoneWeights"].shape[1])
        np.add.at(
            weights,
            (rows, arrays["vertexBoneIndices"].astype(np.int64).ravel()),
            arrays["vertexBoneWeights"].astype(np.float64).ravel(),
        )
        weights /= weights.sum(axis=1, keepdims=True)
        painted = self.landmarks.joint_weights(self.cage)
        total = np.clip(sum(painted.values()), 0.0, None)
        for index, name in enumerate(FACE_JOINTS):
            weights[:, bones + index] = painted[name] / np.maximum(total, 1.0)
        weights[:, :bones] *= (1.0 - np.minimum(total, 1.0))[:, None]
        return weights
