"""How steeply values rise over a surface, and the frames in which textures hold that."""

import numpy as np


def slopes(surface, normals, faces, share):
    """The gradient of `share` over the surface at each vertex."""
    a, b, c = (surface[faces[:, k]] for k in range(3))
    facing = np.cross(b - a, c - a)
    area = np.maximum((facing**2).sum(axis=1, keepdims=True), 1e-18)
    rises = share[faces]
    slope = (np.cross(facing, c - b) * rises[:, :1] + np.cross(facing, a - c) * rises[:, 1:2]
             + np.cross(facing, b - a) * rises[:, 2:3]) / area
    size = np.sqrt(area)
    total = np.stack([np.bincount(faces.ravel(), np.repeat(slope[:, k] * size[:, 0], 3), len(surface))
                      for k in range(3)], axis=1)
    total /= np.maximum(np.bincount(faces.ravel(), np.repeat(size[:, 0], 3), len(surface)), 1e-18)[:, None]
    return total - normals * (total * normals).sum(axis=1, keepdims=True)


def tangent_frames(surface, normals, sources, uvs, triangles):
    """The same tangents and bitangents as `RefinedSurface::tangents` works out."""
    corners = surface[sources[triangles]]
    first, second = corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]
    first_uv, second_uv = (uvs[triangles[:, k]] - uvs[triangles[:, 0]] for k in (1, 2))
    sign = np.where(first_uv[:, 0] * second_uv[:, 1] - second_uv[:, 0] * first_uv[:, 1] < 0, -1.0, 1.0)[:, None]
    along = (first * second_uv[:, 1:] - second * first_uv[:, 1:]) * sign
    across = (second * first_uv[:, :1] - first * second_uv[:, :1]) * sign
    spread = lambda values: np.stack([np.bincount(triangles.ravel(), np.repeat(values[:, k], 3), len(sources))
                                      for k in range(3)], axis=1)
    along, across, up = spread(along), spread(across), normals[sources]
    tangent = along - up * (up * along).sum(axis=1, keepdims=True)
    tangent /= np.maximum(np.linalg.norm(tangent, axis=1, keepdims=True), 1e-12)
    bitangent = np.cross(up, tangent)
    return tangent, bitangent * np.where((bitangent * across).sum(axis=1) < 0, -1.0, 1.0)[:, None]
