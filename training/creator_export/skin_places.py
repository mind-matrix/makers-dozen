"""Paints how the skin lies in its textures: `skin_places.png` and `face_places.png`.

They hold how much skin the body's texture shows from side to side at the scale it has there, or 0 where the texture
shows none (red), how far a place is from where the texture is cut (green), and how far the crinkles run along the
texture's rows and not its columns (blue).
"""

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
from scipy.spatial import cKDTree

from export_skins import rasterize
from skin_zones import filled, in_bytes

SIZE = 256
MARGIN = 3
"""How far around the skin the textures are painted, in texels, so that smaller levels of them show skin alone."""
LEAST_METRES = 0.4
OCTAVES = 4.0
"""How often the largest scale doubles the least."""
ROOM = 0.03
"""The greatest distance from a cut that is told apart, in metres."""


def scales(points, uvs, triangles):
    """How many metres of the skin whose vertices are at `points` one unit of `uvs` covers at each of them."""
    corners, places = points[triangles], uvs[triangles]
    areas = np.linalg.norm(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]), axis=1)
    first, second = places[:, 1] - places[:, 0], places[:, 2] - places[:, 0]
    flat = np.abs(first[:, 0] * second[:, 1] - first[:, 1] * second[:, 0])
    skin, texture = np.zeros(len(points)), np.zeros(len(points))
    for corner in range(3):
        np.add.at(skin, triangles[:, corner], areas)
        np.add.at(texture, triangles[:, corner], flat)
    return np.sqrt(skin / np.maximum(texture, 1e-12))


def rooms(points, triangles):
    """How far each vertex is from the cuts of the texture, up to `ROOM`."""
    edges = np.sort(np.concatenate([triangles[:, [0, 1]], triangles[:, [1, 2]], triangles[:, [2, 0]]]), axis=1)
    edges, uses = np.unique(edges, axis=0, return_counts=True)
    cut = points[edges[uses == 1]]
    shares = np.linspace(0.0, 1.0, 5)[:, None, None]
    along = (cut[None, :, 0] * (1.0 - shares) + cut[None, :, 1] * shares).reshape(-1, 3)
    return np.minimum(cKDTree(along).query(points, distance_upper_bound=ROOM)[0], ROOM)


def paint_places(points, uvs, triangles, windows, rows):
    """The places for each of `windows`. `points` and `rows` are the skin and how far crinkles run along the rows of the
    texture at each of its vertices, which the body's texture has at `uvs`."""
    size = np.log2(scales(points, uvs, triangles) / LEAST_METRES) / OCTAVES
    vertices = np.column_stack([size, rooms(points, triangles) / ROOM, rows]).astype(np.float32)
    images = {}
    for window in windows:
        drawn, covered = rasterize(window.uvs, window.triangles, vertices, SIZE)
        image = in_bytes(filled(drawn, covered > 0))
        is_near = distance_transform_edt(covered == 0) <= MARGIN
        image[..., 0] = np.where(is_near, np.maximum(image[..., 0], 1), 0)
        images[window.name] = image
    return images


def write_places(images, folder):
    for name, image in images.items():
        Image.fromarray(image, "RGB").save(folder / f"{name}_places.png", optimize=True)
