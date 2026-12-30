"""The two textures the skin is drawn with: one of the body, and one of the head, which shows it larger."""

import dataclasses

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

FACE = (0.8354, 0.5166)
"""A place on the bridge of the nose, in the texture of the body."""
HEAD_ROWS = (0.6405, 0.9945)
"""Between which columns of the body's texture the head lies, from the crown to the neck."""
HEAD_MIDDLE = 0.5166
"""The row of the body's texture that runs down the middle of the face."""
HEAD_WARP = (0.150, 0.186)
"""How the rows of the head's texture spread from the middle: by the first, and by the second times the cube."""


def of_head(uvs, triangles):
    """Which of the vertices at `uvs` belong to the piece of the texture that shows the head."""
    pairs = np.concatenate([triangles[:, [0, 1]], triangles[:, [1, 2]]])
    _, piece = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (len(uvs),) * 2), directed=False)
    return piece == piece[np.argmin(np.linalg.norm(uvs - FACE, axis=1))]


def on_head(uvs):
    """The places in the head's texture of places in the body's. `SkinWindow.slang` has the same."""
    first, cubed = HEAD_WARP
    reach = np.sqrt(first / (3.0 * cubed))
    turned = np.arcsinh((uvs[:, 1] - HEAD_MIDDLE) / (2.0 * cubed * reach**3)) / 3.0
    across = 2.0 * reach * np.sinh(turned)
    return np.stack([(uvs[:, 0] - HEAD_ROWS[0]) / (HEAD_ROWS[1] - HEAD_ROWS[0]), across * 0.5 + 0.5], axis=1)


@dataclasses.dataclass(frozen=True)
class Window:
    """A texture of the skin: where it shows each vertex, and the triangles it shows."""

    name: str
    uvs: np.ndarray
    triangles: np.ndarray


def windows(uvs, triangles):
    """The textures of the body and of the head, for vertices at `uvs` of the body's."""
    is_head = of_head(uvs, triangles)[triangles].all(axis=1)
    return (Window("skin", uvs, triangles[~is_head]), Window("face", on_head(uvs), triangles[is_head]))
