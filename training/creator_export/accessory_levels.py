"""Makes a coarser mesh of the same vertices for when an accessory is small on the screen."""

import numpy as np
from accessory_shapes import unit

EDGE_WEIGHT = 0.02
"""How strongly the outline of an open sheet keeps its place against its faces."""


def quadrics_of(points, faces):
    """What the squared distance from the planes around each point is made of."""
    a, b, c = (points[faces[:, k]] for k in range(3))
    crossed = np.cross(b - a, c - a)
    areas = np.linalg.norm(crossed, axis=1)
    normals = unit(crossed)
    planes = np.concatenate([normals, -(normals * a).sum(axis=1, keepdims=True)], axis=1)
    each = planes[:, :, None] * planes[:, None, :] * areas[:, None, None]
    result = np.zeros((len(points), 4, 4))
    for corner in range(3):
        np.add.at(result, faces[:, corner], each)
    return result, normals


def coarser(points, normals, materials, faces, share, passes=30):
    """About `share` of the triangles `faces`, whose corners are some of the same points. Each keeps to one of the
    `materials` of the points."""
    _, first, place = np.unique(np.round(points * 1e7).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    spots, place = points[first], place.reshape(-1)
    mesh = place[faces]
    owner = np.arange(len(faces))
    whole = lambda one: (one[:, 0] != one[:, 1]) & (one[:, 1] != one[:, 2]) & (one[:, 2] != one[:, 0])
    kept = whole(mesh)
    mesh, owner = mesh[kept], owner[kept]
    goal = int(len(faces) * share)
    quadrics, _ = quadrics_of(spots, mesh)
    for _ in range(passes):
        if len(mesh) <= goal:
            break
        edges = np.unique(np.sort(np.concatenate([mesh[:, [0, 1]], mesh[:, [1, 2]], mesh[:, [2, 0]]]), axis=1), axis=0)
        ways = np.concatenate([edges, edges[:, ::-1]])
        homogeneous = np.concatenate([spots[ways[:, 1]], np.ones((len(ways), 1))], axis=1)
        together = quadrics[ways[:, 0]] + quadrics[ways[:, 1]]
        lengths = np.linalg.norm(spots[ways[:, 0]] - spots[ways[:, 1]], axis=1)
        cost = np.einsum("ei,eij,ej->e", homogeneous, together, homogeneous) + EDGE_WEIGHT * 1e-6 * lengths**2
        starts = np.argsort(mesh.reshape(-1), kind="stable")
        at = np.searchsorted(mesh.reshape(-1)[starts], np.arange(len(spots) + 1))
        ring = lambda point: starts[at[point] : at[point + 1]] // 3
        locked = np.zeros(len(spots), dtype=bool)
        target = np.arange(len(spots))
        most = max((len(mesh) - goal) // 2, 1)
        taken = 0
        for index in np.argsort(cost)[: len(ways) // 2]:
            gone, stays = ways[index]
            if locked[gone] or locked[stays]:
                continue
            around = mesh[ring(gone)]
            moved = np.where(around == gone, stays, around)
            lasting = whole(moved)
            old, new = around[lasting], moved[lasting]
            across = lambda one: np.cross(spots[one[:, 1]] - spots[one[:, 0]], spots[one[:, 2]] - spots[one[:, 0]])
            if (
                len(new)
                and (
                    (across(old) * across(new)).sum(axis=1)
                    <= 0.2 * np.linalg.norm(across(old), axis=1) * np.linalg.norm(across(new), axis=1)
                ).any()
            ):
                continue
            target[gone] = stays
            quadrics[stays] += quadrics[gone]
            locked[around.reshape(-1)] = True
            locked[mesh[ring(stays)].reshape(-1)] = True
            taken += 1
            if taken >= most:
                break
        if taken == 0:
            break
        mesh = target[mesh]
        kept = whole(mesh)
        mesh, owner = mesh[kept], owner[kept]
    order = np.argsort(place, kind="stable")
    at = np.searchsorted(place[order], np.arange(len(spots) + 1))
    result = np.empty_like(mesh)
    for row, (corners, source) in enumerate(zip(mesh, owner)):
        for corner, spot in enumerate(corners):
            choices = order[at[spot] : at[spot + 1]]
            origin = faces[source, corner]
            fit = normals[choices] @ normals[origin] - 4.0 * (materials[choices] != materials[origin])
            result[row, corner] = choices[np.argmax(fit)]
    return result[np.ptp(materials[result], axis=1) == 0]
