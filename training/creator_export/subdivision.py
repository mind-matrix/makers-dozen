"""Catmull-Clark subdivision as sparse weights over the vertices of a quad cage."""

import numpy as np
from scipy.sparse import coo_matrix, csr_matrix


def quads_of(triangles, corners):
    """Joins each pair of consecutive triangles into a quad, with `corners` (per triangle corner) joined alike."""
    quads = np.empty((len(triangles) // 2, 4), dtype=np.int64)
    joined = np.empty_like(quads)
    for index in range(len(quads)):
        first, second = triangles[2 * index], triangles[2 * index + 1]
        lone = next(k for k in range(3) if first[k] not in second)
        other = next(k for k in range(3) if second[k] not in first)
        quads[index] = first[lone], first[(lone + 1) % 3], second[other], first[(lone + 2) % 3]
        joined[index] = (
            corners[2 * index][lone],
            corners[2 * index][(lone + 1) % 3],
            corners[2 * index + 1][other],
            corners[2 * index][(lone + 2) % 3],
        )
    return quads, joined


def subdivide(vertex_count, quads):
    """One Catmull-Clark step: the weights of each new vertex over the old ones, and the new quads.

    New vertices are the old ones in order, then one per edge, then one per quad; quad `q` becomes quads `4 q` to
    `4 q + 3`, one per corner.
    """
    quads = np.asarray(quads)
    face_count = len(quads)
    starts, ends = quads.ravel(), np.roll(quads, -1, axis=1).ravel()
    keys = np.stack([np.minimum(starts, ends), np.maximum(starts, ends)], axis=1)
    edges, edge_of = np.unique(keys, axis=0, return_inverse=True)
    edge_of = edge_of.reshape(-1)
    edge_count = len(edges)
    faces_of_corner = np.repeat(np.arange(face_count), 4)
    face_points = csr_matrix((np.full(face_count * 4, 0.25), (faces_of_corner, starts)), (face_count, vertex_count))
    edge_uses = np.bincount(edge_of, minlength=edge_count)
    ends_matrix = csr_matrix(
        (np.ones(edge_count * 2), (np.repeat(np.arange(edge_count), 2), edges.ravel())), (edge_count, vertex_count)
    )
    faces_of_edge = csr_matrix((np.ones(len(edge_of)), (edge_of, faces_of_corner)), (edge_count, face_count))
    interior = edge_uses == 2
    diagonal = lambda values: coo_matrix((values, (np.arange(len(values)), np.arange(len(values)))))
    edge_points = diagonal(np.where(interior, 0.25, 0.5)) @ ends_matrix + diagonal(
        np.where(interior, 0.25, 0.0)
    ) @ (faces_of_edge @ face_points)

    valence = np.bincount(edges.ravel(), minlength=vertex_count).astype(float)
    face_valence = np.bincount(starts, minlength=vertex_count).astype(float)
    boundary_edges = edges[~interior]
    on_boundary = np.zeros(vertex_count, dtype=bool)
    on_boundary[boundary_edges.ravel()] = True
    faces_of_vertex = csr_matrix((np.ones(len(starts)), (starts, faces_of_corner)), (vertex_count, face_count))
    neighbours = csr_matrix(
        (
            np.ones(edge_count * 2),
            (np.concatenate([edges[:, 0], edges[:, 1]]), np.concatenate([edges[:, 1], edges[:, 0]])),
        ),
        (vertex_count, vertex_count),
    )
    safe_valence = np.maximum(valence, 1)
    smooth = ~on_boundary & (valence >= 3)
    face_average = diagonal(np.where(smooth, 1.0 / np.maximum(face_valence, 1) / safe_valence, 0.0)) @ (
        faces_of_vertex @ face_points
    )
    edge_average = diagonal(np.where(smooth, 1.0 / safe_valence / safe_valence, 0.0)) @ (
        neighbours + diagonal(valence)
    )
    own = np.where(smooth, (valence - 3.0) / safe_valence, 1.0)
    boundary_neighbours = csr_matrix(
        (
            np.ones(len(boundary_edges) * 2),
            (
                np.concatenate([boundary_edges[:, 0], boundary_edges[:, 1]]),
                np.concatenate([boundary_edges[:, 1], boundary_edges[:, 0]]),
            ),
        ),
        (vertex_count, vertex_count),
    )
    boundary_degree = np.asarray(boundary_neighbours.sum(axis=1)).ravel()
    crease = on_boundary & (boundary_degree == 2)
    own = np.where(crease, 0.75, own)
    vertex_points = (
        diagonal(own) + face_average + edge_average + diagonal(np.where(crease, 0.125, 0.0)) @ boundary_neighbours
    )

    from scipy.sparse import vstack

    weights = vstack([csr_matrix(vertex_points), csr_matrix(edge_points), face_points]).tocsr()
    edge_ids = vertex_count + edge_of.reshape(face_count, 4)
    face_ids = vertex_count + edge_count + np.arange(face_count)
    children = np.empty((face_count * 4, 4), dtype=np.int64)
    for corner in range(4):
        children[corner::4] = np.stack(
            [quads[:, corner], edge_ids[:, corner], face_ids, edge_ids[:, (corner + 3) % 4]], axis=1
        )
    return weights, children


def subdivide_corners(values):
    """Splits per corner `values` (quads, 4, n) linearly, matching the quads `subdivide` returns."""
    centre = values.mean(axis=1)
    children = np.empty((len(values) * 4, 4, values.shape[2]))
    for corner in range(4):
        children[corner::4, 0] = values[:, corner]
        children[corner::4, 1] = (values[:, corner] + values[:, (corner + 1) % 4]) * 0.5
        children[corner::4, 2] = centre
        children[corner::4, 3] = (values[:, corner] + values[:, (corner + 3) % 4]) * 0.5
    return children


def render_vertices(quads, corner_uvs):
    """One vertex per distinct pair of mesh vertex and texture coordinates: its mesh vertex, its texture coordinates
    and the triangles over it, two per quad."""
    keys = np.concatenate([quads.reshape(-1, 1), np.round(corner_uvs.reshape(-1, 2) * 65535).astype(np.int64)], axis=1)
    unique, index = np.unique(keys, axis=0, return_inverse=True)
    index = index.reshape(-1, 4)
    triangles = np.empty((len(quads) * 2, 3), dtype=np.uint32)
    triangles[0::2] = index[:, [0, 1, 2]]
    triangles[1::2] = index[:, [0, 2, 3]]
    return unique[:, 0].astype(np.uint32), np.clip(unique[:, 1:], 0, 65535).astype(np.uint16), triangles
