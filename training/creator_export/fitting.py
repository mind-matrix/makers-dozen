"""Binds cloth to the body, works out what of the skin it hides, and writes the nodes it swings with."""

import numpy as np
import trimesh
from drape import smoothstep
from influences import ahead_of_the_rest, strongest_nodes
from scipy.sparse import coo_matrix, csr_matrix, diags
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

SMALLEST_BARE = 700
NEAR_SKIN = 8
LOOK_INTO_OPENINGS = 3.0
LYING_ON_SKIN = 0.005
SKIN_REACH = (0.03, 0.06)
LEAST_AGREEMENT = 0.02
SKIN_EVENED = 6
OPENING_POINTS = 24


def on_triangles(points, cage, triangles):
    """The cage triangle closest to each point and the weights of its corners at the closest place."""
    tree = cKDTree(cage[triangles].mean(axis=1))
    candidates = tree.query(points, k=24)[1]
    corners = cage[triangles[candidates]].reshape(-1, 3, 3)
    closest = trimesh.triangles.closest_point(corners, np.repeat(points, candidates.shape[1], axis=0))
    far = np.linalg.norm(closest.reshape(*candidates.shape, 3) - points[:, None], axis=2)
    best = far.argmin(axis=1)
    rows = np.arange(len(points))
    chosen = triangles[candidates[rows, best]]
    places = closest.reshape(*candidates.shape, 3)[rows, best]
    weights = trimesh.triangles.points_to_barycentric(cage[chosen], places)
    return chosen, weights


def smoothed(weights, quads, count, steps):
    pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
    near = csr_matrix(
        (
            np.ones(len(pairs) * 2),
            (np.concatenate([pairs[:, 0], pairs[:, 1]]), np.concatenate([pairs[:, 1], pairs[:, 0]])),
        ),
        (count, count),
    )
    average = diags(1.0 / np.maximum(np.asarray(near.sum(axis=1)).ravel(), 1)) @ near
    for _ in range(steps):
        weights = 0.5 * weights + 0.5 * (average @ weights)
    return weights


def covered_skin(room, body_faces, reach, margin):
    """The skin vertices covered by a garment that stands `room` off them, away from its hems."""
    count = len(room)
    hidden = room < reach
    pairs = np.concatenate([body_faces[:, [0, 1]], body_faces[:, [1, 2]], body_faces[:, [2, 0]]])
    bare = pairs[~hidden[pairs].any(axis=1)]
    _, patch = connected_components(coo_matrix((np.ones(len(bare)), bare.T), (count, count)), directed=False)
    borders = np.zeros(count, dtype=bool)
    borders[pairs[hidden[pairs].any(axis=1)]] = True
    is_beside = np.bincount(patch, borders & ~hidden)[patch] > 0
    hidden |= is_beside & (np.bincount(patch)[patch] < SMALLEST_BARE)
    for _ in range(margin):
        exposed = ~hidden
        grown = exposed.copy()
        np.logical_or.at(grown, pairs[:, 0], exposed[pairs[:, 1]])
        np.logical_or.at(grown, pairs[:, 1], exposed[pairs[:, 0]])
        hidden = ~grown
    return hidden


def skin_under(surface, normals, quads, carried, body):
    """The influences of the skin that each point of a garment lies on and the direction away from it, evened out over
    the cloth so that neighbours keep to one line. The influences turn into the garment's own, `carried`, where it
    stands off the skin."""
    tree, _, skin_normals = body.bare
    distance, near = tree.query(surface, k=NEAR_SKIN)
    agreement = np.einsum("vkc,vc->vk", skin_normals[near], normals)
    share = np.maximum(agreement, LEAST_AGREEMENT) / np.maximum(distance, 1e-3) ** 2
    share /= share.sum(axis=1, keepdims=True)
    skin = np.einsum("vk,vkj->vj", share, body.influence[near])
    away = np.einsum("vk,vkc->vc", share, skin_normals[near])
    lies = 1.0 - smoothstep(*SKIN_REACH, distance[:, 0])
    influence = smoothed(carried + (skin - carried) * lies[:, None], quads, len(surface), SKIN_EVENED)
    away = smoothed(away, quads, len(surface), SKIN_EVENED)
    return influence, away / np.maximum(np.linalg.norm(away, axis=1, keepdims=True), 1e-9)


def rim_of(faces):
    """The points of a mesh that lie on its rims."""
    edges = np.concatenate([faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]])
    sides, uses = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
    return np.unique(sides[uses == 1])


def seen_through_openings(body_points, rim, room):
    """The skin vertices a look into a garment's openings, whose rims have the points `rim`, reaches: further in the
    wider an opening stands off, but none that the garment lies on."""
    gap, _ = cKDTree(body_points).query(rim)
    distance, points = cKDTree(rim).query(body_points, k=OPENING_POINTS)
    return (distance < gap[points] * LOOK_INTO_OPENINGS).any(axis=1) & (room > LYING_ON_SKIN)


def add_nodes(writer, nodes, stencils, points, influence, body, still, over_legs, inward):
    """Adds the nodes a garment swings with, and which of them every vertex follows. `nodeDown` is where down is, at
    rest, for the cloth of someone standing, `linkStretch` how much longer a link is then than at rest, `hangsOverLegs`
    whether the garment hangs over the legs rather than around each, and `inwardShare` the share of the way to the body
    its cloth may move. The vertices that are `still` follow no node, and legs do not push those of sleeves aside."""
    turns, moves = body.skin(influence[nodes.vertices])
    places = points[nodes.vertices]
    standing = np.einsum("vab,vb->va", turns, places) + moves
    first, second = nodes.links.T
    length = lambda at: np.linalg.norm(at[first] - at[second], axis=1)
    down = np.linalg.solve(turns, np.tile([0.0, -1.0, 0.0], (len(places), 1))[..., None])[..., 0]
    down /= np.linalg.norm(down, axis=1, keepdims=True)
    followed, shares = strongest_nodes(ahead_of_the_rest((stencils @ nodes.shares).toarray()))
    shares[stencils @ still.astype(float) > 0.5] = 0
    writer.add("nodeVertices", nodes.vertices.astype(np.uint16))
    writer.add("nodeSwing", nodes.swing.astype(np.float32))
    writer.add("nodeDown", down.astype(np.float32))
    writer.add("nodeLinks", nodes.links.astype(np.uint16))
    writer.add("linkStretch", np.clip(length(standing) / np.maximum(length(places), 1e-4), 0.5, 2.0).astype(np.float32))
    writer.add("nodeTriangles", nodes.triangles.astype(np.uint16))
    writer.add("surfaceNodes", followed.astype(np.uint16))
    writer.add("surfaceNodeShares", shares)
    writer.add("surfaceIsSleeve", (stencils @ body.on_arms(influence) > 0.5).astype(np.uint8))
    writer.add("hangsOverLegs", np.array([over_legs], dtype=np.uint8))
    writer.add("inwardShare", np.array([inward], dtype=np.float32))
    print(f"  {len(places)} nodes, {len(nodes.links)} links, {len(nodes.triangles)} triangles, {still.sum()} still")


def add_broad_fit(writer, fit, factors):
    """Adds the spots a top hangs from and how it does. `factors` is what the offsets are scaled by."""
    writer.add("spotReferences", fit.references.astype(np.uint16))
    writer.add("spotReferenceShares", fit.reference_shares.ravel())
    writer.add("hungVertices", fit.vertices.astype(np.uint16))
    writer.add("hungHold", fit.hold)
    writer.add("hungSpots", fit.spots)
    writer.add("hungSpotShares", fit.shares)
    writer.add("hungOffsets", (fit.offsets / factors).astype(np.float32))
    print(f"  {len(fit.vertices)} vertices hang from {len(fit.reference_shares)} spots")


def steady(points, body, places):
    """Binds `points` to three vertices of the cage far apart, so that they keep their shape as one: the vertices, their
    weights and what is left upwards."""
    references = np.array([body.cage_point(place) for place in places])
    corners = body.cage[references]
    system = np.stack([corners[:, 0], corners[:, 2], np.ones(3)])
    weights = np.linalg.solve(system, np.stack([points[:, 0], points[:, 2], np.ones(len(points))])).T
    offsets = np.zeros_like(points)
    offsets[:, 1] = points[:, 1] - weights @ corners[:, 1]
    return np.tile(references, (len(points), 1)), weights, offsets


def pairs_apart(body, *pairs):
    return [
        ((first, second), abs(body.cage[first, axis] - body.cage[second, axis]))
        for axis, (first, second) in enumerate(pairs)
    ]
