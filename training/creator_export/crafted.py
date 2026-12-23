"""Binds the pieces modelled here, shoes and teeth, to the body's cage and writes them like the garments cut from
outfits."""

import numpy as np
import trimesh
from scipy.spatial import cKDTree

import teeth
from container import ArrayWriter
from export_body import strongest
from landmarks import smoothstep
from sheets import Surface, mirrored
from shoes import DESIGNS, SIZE as SHOE_SIZE, Canvas, model

LEG = 0.30
SOCK_TOP = 0.150
SOCK_GAP = 0.0024
SHOWN_UNDER_SOCK = 0.016
SHADING_GAP = 0.006
TOES_BEND = (0.118, 0.150)
SOCK_IN_SHOE = 0.070
STEADY = ((0.226, 0.030, -0.060), (0.185, 0.008, 0.190), (0.270, 0.010, 0.150))
BALL = ((0.180, 0.0, 0.128), (0.268, 0.0, 0.112))
INSTEP = (0.212, 0.080, 0.060)
JAW_HINGES = ((0.066, 0.690, 0.052), (-0.066, 0.690, 0.052))
BEHIND_LIPS = (0.0, 0.665, 0.1507)
AROUND_LIPS = ((0.0, 0.677, 0.156), (0.0, 0.640, 0.152))
SKIN, STIFF, STIFF_ON_FLOOR = range(3)


class Body:
    """What the pieces need to know of the template body: its cage with the triangles over it, its joints' names, its
    skin as points, normals and triangles, and the height of the floor under its feet."""

    def __init__(self, cage, quads, names, skin):
        self.cage = cage
        self.names = names
        self.points, self.normals, self.faces = skin
        self.floor = self.points[:, 1].min()
        self.triangles = np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
        self.tree = cKDTree(cage)

    def nearest(self, place):
        """The cage's vertex closest to `place`, whose height is measured from the floor."""
        return int(self.tree.query(np.asarray(place) + [0.0, self.floor, 0.0])[1])

    def mirror_of(self, vertices):
        return self.tree.query(self.cage[vertices] * [-1.0, 1.0, 1.0])[1]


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


def steady(points, body, places):
    """Binds `points` to three vertices of the cage far apart, so that they keep their shape as one: the vertices, their
    weights and what is left upwards."""
    references = np.array([body.nearest(place) for place in places])
    corners = body.cage[references]
    system = np.stack([corners[:, 0], corners[:, 2], np.ones(3)])
    weights = np.linalg.solve(system, np.stack([points[:, 0], points[:, 2], np.ones(len(points))])).T
    offsets = np.zeros_like(points)
    offsets[:, 1] = points[:, 1] - weights @ corners[:, 1]
    return np.tile(references, (len(points), 1)), weights, offsets


def write(path, surface, bindings, influence, holds, scales, hidden, loose=None):
    """`holds` says what each vertex keeps to, as in `Garment.h`. `scales` are three pairs of cage vertices and how far
    apart each is along x, y and z on the template body. `loose` numbers the loose piece each vertex belongs to."""
    references, weights, offsets = bindings
    joints, joint_weights = strongest(surface.stencils @ influence)
    writer = ArrayWriter()
    writer.add("references", references.astype(np.uint16))
    writer.add("weights", weights.astype(np.float32))
    writer.add("offsets", offsets.astype(np.float32))
    writer.add("holds", holds.astype(np.uint8))
    writer.add("scaleReferences", np.array([pair for pair, _ in scales], dtype=np.uint16))
    writer.add("scaleLengths", np.array([length for _, length in scales], dtype=np.float32))
    writer.add("stencilRows", surface.stencils.indptr.astype(np.uint32))
    writer.add("stencilVertices", surface.stencils.indices.astype(np.uint16))
    writer.add("stencilWeights", surface.stencils.data.astype(np.float32))
    writer.add("surfaceJoints", joints)
    writer.add("surfaceWeights", joint_weights)
    writer.add("renderSources", surface.sources.astype(np.uint16))
    writer.add("renderUvs", np.round(surface.uvs * 65535).astype(np.uint16))
    writer.add("triangles", surface.triangles.astype(np.uint16))
    if loose is not None:
        numbers = [surface.stencils @ (loose == piece) > 0.5 for piece in range(1, loose.max() + 1)]
        writer.add("loosePieces", (np.arange(1, loose.max() + 1) @ np.array(numbers)).astype(np.uint8))
    writer.add("covered", np.packbits(hidden, bitorder="little"))
    writer.write(path)
    print(f"  {len(surface.triangles)} triangles, covers {hidden.sum()} skin vertices")


def export_teeth(name, body, rig, folder):
    """The jaws keep to three places far apart on the head, so that they fit behind the lips of any face."""
    jaws = teeth.model()
    teeth.paint(jaws, folder / name)
    height = body.floor
    on_template = lambda place: np.asarray(place) - [0.0, height, 0.0]
    bindings = steady(jaws.points, body, [on_template(place) for place in JAW_HINGES + (BEHIND_LIPS,)])
    influence = np.zeros((len(jaws.points), rig.shape[1]))
    influence[~jaws.is_lower, body.names.index("head")] = 1.0
    influence[jaws.is_lower, body.names.index("jaw")] = 1.0
    left, right, lips = (body.nearest(on_template(place)) for place in JAW_HINGES + (BEHIND_LIPS,))
    above, under = (body.nearest(on_template(place)) for place in AROUND_LIPS)
    scales = pairs_apart(body, (left, right), (above, under), (lips, left))
    surface = Surface(jaws.points, jaws.quads, jaws.corners, teeth.SIZE)
    nothing = np.zeros(len(body.points), dtype=bool)
    write(folder / f"{name}.mdca", surface, bindings, influence, np.full(len(jaws.points), STIFF), scales, nothing)


def pairs_apart(body, *pairs):
    return [
        ((first, second), abs(body.cage[first, axis] - body.cage[second, axis])) for axis, (first, second) in enumerate(pairs)
    ]


def left_foot(body):
    """The skin of the left foot and leg, with heights from the floor."""
    near = (body.points[:, 0] > 0.10) & (body.points[:, 1] < body.floor + LEG)
    kept = np.nonzero(near)[0]
    number = np.full(len(body.points), -1)
    number[kept] = np.arange(len(kept))
    faces = number[body.faces[near[body.faces].all(axis=1)]]
    return body.points[kept] - [0.0, body.floor, 0.0], body.normals[kept], faces


def export_shoes(name, body, rig, folder):
    design, paint = DESIGNS[name]
    points, normals, faces = left_foot(body)
    shoe = model(design, points, normals, faces, SOCK_TOP)
    canvas = Canvas(shoe, trimesh.Trimesh(points - normals * SHADING_GAP, faces, process=False))
    paint(canvas)
    canvas.finish(folder / name)

    lifted = shoe.points + [0.0, body.floor, 0.0]
    references, weights, offsets = steady(lifted, body, STEADY)
    offsets[:, 1] = shoe.points[:, 1]
    sock = shoe.is_sock & (shoe.points[:, 1] > SOCK_IN_SHOE)
    references[sock], weights[sock] = on_triangles(lifted[sock], body.cage, body.triangles)
    under = np.einsum("vk,vkc->vc", weights[sock], body.cage[references[sock]])
    out = lifted[sock] - under
    ring = lifted[sock] - lifted[sock].mean(axis=0)
    ring[:, 1] = 0.0
    offsets[sock] = out + SOCK_GAP * ring / np.linalg.norm(ring, axis=1, keepdims=True)

    joint = lambda label: body.names.index(label)
    influence = np.zeros((len(lifted), rig.shape[1]))
    bends = smoothstep(*TOES_BEND, shoe.points[:, 2])
    influence[:, joint("foot.L")] = 1.0 - bends
    influence[:, joint("toe2-1.L")] = bends
    influence[sock] = np.einsum("vk,vkj->vj", weights[sock], rig[references[sock]])
    influence = np.maximum(influence, 0.0)
    influence /= influence.sum(axis=1, keepdims=True)

    swapped = np.array([
        body.names.index(label[:-1] + {"L": "R", "R": "L"}[label[-1]]) if label[-2:] in (".L", ".R") else index
        for index, label in enumerate(body.names)
    ])
    both, quads, corners = mirrored(lifted, shoe.quads, shoe.corners)
    bindings = (
        np.concatenate([references, body.mirror_of(references)]),
        np.tile(weights, (2, 1)),
        np.concatenate([offsets, offsets * [-1.0, 1.0, 1.0]]),
    )
    surface = Surface(both, quads, corners, SHOE_SIZE)
    instep = body.nearest(INSTEP), body.nearest((INSTEP[0], 0.0, INSTEP[2]))
    inner, outer = map(body.nearest, BALL)
    scales = pairs_apart(body, (inner, outer), instep, (body.nearest(STEADY[0]), inner))
    hidden = (np.abs(body.points[:, 0]) > 0.10) & (body.points[:, 1] < body.floor + SOCK_TOP - SHOWN_UNDER_SOCK)
    write(folder / f"{name}.mdca", surface, bindings, np.concatenate([influence, influence[:, swapped]]),
          np.tile(np.where(sock, SKIN, STIFF_ON_FLOOR), 2), scales, hidden,
          np.concatenate([shoe.is_bow * 1, shoe.is_bow * 2]))
