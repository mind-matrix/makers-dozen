"""Writes `body.mdca`: the adult body space, its subdivided surface, its rig and the follicles hair grows from.

    python export_body.py --anny ../../data/anny/anny.mdanny --skins <makehuman data>/skins/textures \
        --out ../../data/creator

The body space holds Anny's shapes for adults only, reduced to principal components. The surface is one Catmull-Clark
step over Anny's cage. Anny's rig has no joints in the face besides the eyes, so the export adds lids, brows, cheeks,
mouth corners and a jaw, with skin weights painted here.
"""

import argparse
import pathlib

import numpy as np
import trimesh

from anatomy import athlete, sculpt_muscles, vertex_normals, write_texture
from container import ArrayWriter, read_anny, to_engine
from face_shapes import face_shapes
from follicles import FOLLICLE_GROUPS, grow_follicles
from landmarks import FaceLandmarks, smoothstep
from muscles import muscle_names, render_muscles
from subdivision import quads_of, render_vertices, subdivide, subdivide_corners

COMPONENTS = 104
YOUTH = ("newborn", "baby", "child")
INFLUENCES = 4
OCCLUSION_RAYS = 160
OCCLUSION_REACH = 0.16
THIN_RAYS = 24
THIN_LENGTH = 0.0055
TONGUE_REACH = (0.080, 0.132)
TONGUE_AT_REST = np.array([0.86, 0.72, 0.96])
LIDS_REACH = (0.020, 0.034)
SHARPEST_BEND = 250.0
BLUSHES = [
    ((0.044, 0.692, 0.122), 0.026, 0.85),
    ((0.000, 0.691, 0.160), 0.017, 0.90),
    ((0.000, 0.630, 0.135), 0.018, 0.35),
]
SMALL_COMPONENT = 0.012
FACE_JOINTS = (
    ("lidUpper.L", "head"),
    ("lidUpper.R", "head"),
    ("lidLower.L", "head"),
    ("lidLower.R", "head"),
    ("jaw", "head"),
    ("mouthCorner.L", "head"),
    ("mouthCorner.R", "head"),
    ("cheek.L", "head"),
    ("cheek.R", "head"),
    ("browInner.L", "head"),
    ("browInner.R", "head"),
    ("browOuter.L", "head"),
    ("browOuter.R", "head"),
)


def adult_basis(header, arrays, extra_points):
    """The adult shapes as principal components: the mask of each shape, its coefficients, and each component's
    offsets of the cage's vertices, the bones' heads and the face joints."""
    order = header["variationOrder"]
    mask = arrays["phenotypeMask"].astype(bool)
    adult = ~mask[:, [order.index(name) for name in YOUTH]].any(axis=1)
    vertices = to_engine(arrays["blendshapes"])
    heads = to_engine(arrays["boneHeadsBlendshapes"])
    face = np.einsum("jv,bvk->bjk", extra_points, vertices)
    stacked = np.concatenate([vertices, heads, face], axis=1)
    shapes = arrays["phenotypeProjection"][adult] @ stacked.reshape(len(stacked), -1)
    left, sizes, right = np.linalg.svd(shapes, full_matrices=False)
    components = right[:COMPONENTS].reshape(COMPONENTS, -1, 3)
    coefficients = left[:, :COMPONENTS] * sizes[:COMPONENTS]
    error = np.abs(coefficients @ components.reshape(COMPONENTS, -1) - shapes).max()
    print(f"adult shapes {adult.sum()}, components {COMPONENTS}, largest error {error * 1000:.2f} mm")
    return mask[adult], coefficients, components


def cage_weights(header, arrays, landmarks, vertices):
    """Dense skin weights of the cage over Anny's bones and the face joints."""
    labels = header["boneLabels"]
    count = len(vertices)
    weights = np.zeros((count, len(labels) + len(FACE_JOINTS)))
    rows = np.repeat(np.arange(count), arrays["vertexBoneWeights"].shape[1])
    np.add.at(
        weights,
        (rows, arrays["vertexBoneIndices"].astype(np.int64).ravel()),
        arrays["vertexBoneWeights"].astype(np.float64).ravel(),
    )
    weights /= weights.sum(axis=1, keepdims=True)
    painted = landmarks.joint_weights(vertices)
    total = np.clip(sum(painted.values()), 0.0, None)
    excess = np.maximum(total, 1.0)
    for index, (name, _) in enumerate(FACE_JOINTS):
        weights[:, len(labels) + index] = painted[name] / excess
    weights[:, : len(labels)] *= (1.0 - np.minimum(total, 1.0))[:, None]
    return weights


def strongest(weights):
    """The strongest influences of each vertex as joint indices and weights that sum to 255."""
    order = np.argsort(-weights, axis=1)[:, :INFLUENCES]
    kept = np.take_along_axis(weights, order, axis=1)
    kept /= kept.sum(axis=1, keepdims=True)
    whole = np.floor(kept * 255).astype(int)
    whole[:, 0] += 255 - whole.sum(axis=1)
    return order.astype(np.uint8 if weights.shape[1] <= 256 else np.uint16), whole.astype(np.uint8)


def ahead_of_the_rest(shares, count=4):
    """The `count` largest shares of every row less the next one, so that they fade out before others take over."""
    order = np.argsort(-shares, axis=1)[:, : count + 1]
    most = np.take_along_axis(shares, order, axis=1)
    kept = np.zeros_like(shares)
    np.put_along_axis(kept, order[:, :count], most[:, :count] - most[:, count:] + 1e-6, axis=1)
    return kept / kept.sum(axis=1, keepdims=True)


def with_tongue_at_rest(cage, is_tongue):
    """`cage` with its tongue lying between the lower teeth, where the template body has it against the upper ones."""
    lowest = np.array([0.0, cage[is_tongue, 1].min(), cage[is_tongue, 2].min()])
    return np.where(is_tongue[:, None], lowest + (cage - lowest) * TONGUE_AT_REST, cage)


def ambient_occlusion(vertices, normals, triangles, blockers):
    """The share of the sky each vertex sees, with blockers further than `OCCLUSION_REACH` ignored."""
    mesh = trimesh.Trimesh(
        np.concatenate([vertices, blockers.vertices]),
        np.concatenate([triangles, blockers.faces + len(vertices)]),
        process=False,
    )
    caster = trimesh.ray.ray_pyembree.RayMeshIntersector(mesh)
    generator = np.random.default_rng(7)
    seen = np.zeros(len(vertices))
    normals = np.where(np.linalg.norm(normals, axis=1, keepdims=True) > 0.5, normals, [[0.0, 1.0, 0.0]])
    side = np.where(np.abs(normals[:, :1]) > 0.7, [[0.0, 1.0, 0.0]], [[1.0, 0.0, 0.0]])
    tangent = np.cross(side, normals)
    tangent /= np.linalg.norm(tangent, axis=1, keepdims=True)
    bitangent = np.cross(normals, tangent)
    for ray in range(OCCLUSION_RAYS):
        radius = np.sqrt((ray + generator.random(len(vertices))) / OCCLUSION_RAYS)
        angle = generator.random(len(vertices)) * 2 * np.pi
        up = np.sqrt(1 - radius**2)
        directions = (
            tangent * (radius * np.cos(angle))[:, None]
            + bitangent * (radius * np.sin(angle))[:, None]
            + normals * up[:, None]
        )
        origins = vertices + normals * 0.0004
        hit = caster.intersects_first(origins, directions)
        blocked = hit >= 0
        centre = mesh.triangles_center[np.maximum(hit, 0)]
        near = np.linalg.norm(centre - origins, axis=1) < OCCLUSION_REACH
        seen += ~(blocked & near)
    return seen / OCCLUSION_RAYS


def thinness(vertices, normals, triangles):
    """How much light passes through the body behind each vertex: near 1 where the far side is close."""
    mesh = trimesh.Trimesh(vertices, triangles, process=False)
    caster = trimesh.ray.ray_pyembree.RayMeshIntersector(mesh)
    generator = np.random.default_rng(5)
    through = np.zeros(len(vertices))
    for _ in range(THIN_RAYS):
        directions = -normals + generator.normal(0, 0.45, vertices.shape)
        directions /= np.linalg.norm(directions, axis=1, keepdims=True) + 1e-12
        origins = vertices - normals * 0.0005
        places, rays, _ = caster.intersects_location(origins, directions, multiple_hits=False)
        depth = np.full(len(vertices), np.inf)
        depth[rays] = np.linalg.norm(places - origins[rays], axis=1)
        through += np.exp(-depth / THIN_LENGTH)
    return through / THIN_RAYS


def bend(vertices, normals, triangles):
    """The mean curvature at each vertex, in 1 / m, averaged over its edges and smoothed over its neighbours."""
    edges = np.concatenate([triangles[:, [0, 1]], triangles[:, [1, 2]], triangles[:, [2, 0]]])
    along = vertices[edges[:, 1]] - vertices[edges[:, 0]]
    turned = normals[edges[:, 1]] - normals[edges[:, 0]]
    curvature = np.abs((along * turned).sum(axis=1)) / np.maximum((along**2).sum(axis=1), 1e-10)
    total, uses = np.zeros(len(vertices)), np.zeros(len(vertices))
    for column in range(2):
        np.add.at(total, edges[:, column], curvature)
        np.add.at(uses, edges[:, column], 1.0)
    average = total / np.maximum(uses, 1.0)
    for _ in range(3):
        spread = np.zeros(len(vertices))
        np.add.at(spread, edges[:, 0], average[edges[:, 1]])
        np.add.at(spread, edges[:, 1], average[edges[:, 0]])
        average = 0.5 * average + 0.5 * spread / np.maximum(uses, 1.0)
    return average


def blush(points):
    """How readily each vertex reddens: cheeks, nose, ears and chin."""
    x, y, z = points.T
    side = np.abs(x)
    amount = np.zeros(len(points))
    for centre, radius, strength in BLUSHES:
        away = np.linalg.norm((np.stack([side, y, z], axis=1) - np.array(centre)) / radius, axis=1)
        amount = np.maximum(amount, strength * np.exp(-(away**2) * 1.6))
    ear = smoothstep(0.0705, 0.076, side) * smoothstep(0.676, 0.684, y) * (1.0 - smoothstep(0.752, 0.760, y))
    return np.maximum(amount, 0.8 * ear)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--anny", type=pathlib.Path, required=True)
    parser.add_argument("--skins", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args()

    header, arrays = read_anny(options.anny)
    labels = header["boneLabels"]
    cage = to_engine(arrays["templateVertices"]).astype(np.float64)
    quads, corners = quads_of(arrays["faces"], arrays["faceTextureCoordinates"])
    landmarks = FaceLandmarks(cage, quads)
    cage = with_tongue_at_rest(cage, landmarks.is_tongue)
    skin_quads = landmarks.is_skin[quads[:, 0]] | landmarks.is_tongue[quads[:, 0]]
    quads, corners = quads[skin_quads], corners[skin_quads]

    mask, coefficients, components = adult_basis(header, arrays, landmarks.joint_points([n for n, _ in FACE_JOINTS]))
    stencils, children = subdivide(len(cage), quads)
    uv = arrays["textureCoordinates"].astype(np.float64)
    uv = np.stack([uv[:, 0], 1.0 - uv[:, 1]], axis=1)
    child_uvs = subdivide_corners(uv[corners])
    sources, render_uvs, triangles = render_vertices(children, child_uvs)

    surface = stencils @ cage
    faces = sources[triangles]
    mesh = trimesh.Trimesh(surface, faces, process=False)
    normals = np.array(mesh.vertex_normals)
    eyes = trimesh.util.concatenate(
        [trimesh.creation.icosphere(3, landmarks.eye_radius).apply_translation(centre) for centre in landmarks.eyes]
    )
    occlusion = ambient_occlusion(surface, normals, faces, eyes)
    from_eyes = np.min([np.linalg.norm(surface - centre, axis=1) for centre in landmarks.eyes], axis=0)
    softened = occlusion + (np.sqrt(occlusion) - occlusion) * (1.0 - smoothstep(*LIDS_REACH, from_eyes))
    in_mouth = 0.12 + 0.50 * smoothstep(*TONGUE_REACH, surface[:, 2])
    softened = np.where(stencils @ landmarks.is_tongue > 0.5, in_mouth, softened)
    weights = stencils @ cage_weights(header, arrays, landmarks, cage)
    joints, joint_weights = strongest(weights)

    writer = ArrayWriter()
    writer.add_text("joints", labels + [name for name, _ in FACE_JOINTS])
    names = labels + [name for name, _ in FACE_JOINTS]
    parents = header["boneParents"] + [names.index(parent) for _, parent in FACE_JOINTS]
    writer.add("jointParents", np.array(parents, dtype=np.int16))
    face_points = landmarks.joint_points([name for name, _ in FACE_JOINTS]) @ cage
    joint_template = np.concatenate([to_engine(arrays["templateBoneHeads"]), face_points])
    writer.add("jointTemplate", joint_template.astype(np.float32))
    writer.add_text("variations", header["variationOrder"])
    writer.add("shapeMask", mask.astype(np.uint8))
    writer.add("shapeCoefficients", coefficients.astype(np.float32))
    writer.add("cageTemplate", cage.astype(np.float32))
    largest = np.abs(components).reshape(COMPONENTS, -1).max(axis=1) * np.abs(coefficients).max(axis=0)
    large = largest > SMALL_COMPONENT
    split = COMPONENTS - np.argmax(large[::-1])
    spans = np.abs(components).reshape(COMPONENTS, -1).max(axis=1)
    wide = np.round(components[:split] / spans[:split, None, None] * 32767).astype(np.int16)
    narrow = np.round(components[split:] / spans[split:, None, None] * 127).astype(np.int8)
    print(f"components kept in 16 bits: {split}")
    writer.add("componentSpans", spans.astype(np.float32))
    writer.add("wideComponents", wide.reshape(split, -1), 1.0 / 32767)
    writer.add("narrowComponents", narrow.reshape(COMPONENTS - split, -1), 1.0 / 127)
    writer.add("stencilRows", stencils.indptr.astype(np.uint32))
    writer.add("stencilVertices", stencils.indices.astype(np.uint16))
    writer.add("stencilWeights", stencils.data.astype(np.float32))
    writer.add("surfaceJoints", joints)
    writer.add("surfaceWeights", joint_weights)
    writer.add("surfaceOcclusion", np.round(softened * 255).astype(np.uint8))
    writer.add("renderSources", sources.astype(np.uint16))
    writer.add("renderUvs", render_uvs)
    writer.add_text("muscles", muscle_names())
    muscles, follows = render_muscles(surface, normals, faces, weights, names, joint_template, sources,
                                      render_uvs / 65535.0, triangles)
    writer.add("renderMuscles", muscles)
    writer.add("renderMuscleFollows", np.round(follows * 32767).astype(np.int16), 1.0 / 32767)
    writer.add("triangles", triangles.astype(np.uint16) if len(sources) < 65536 else triangles)
    thin = thinness(surface, normals, faces) * (surface[:, 1] > 0.6) * smoothstep(*LIDS_REACH, from_eyes)
    writer.add("surfaceThinness", np.round(thin * 255).astype(np.uint8))
    writer.add("surfaceBlush", np.round(blush(surface) * 255).astype(np.uint8))
    bending = np.clip(bend(surface, normals, faces) / SHARPEST_BEND, 0.0, 1.0)
    writer.add("surfaceCurvature", np.round(bending * 255).astype(np.uint8))
    face_joints = landmarks.joint_points([name for name, _ in FACE_JOINTS])
    bones = to_engine(arrays["templateBoneHeads"]).astype(np.float64)
    of_cage, of_bones = face_shapes(cage, landmarks.eyes), face_shapes(bones, landmarks.eyes)
    for name, offsets in of_cage.items():
        everything = np.concatenate([offsets, of_bones[name], face_joints @ offsets])
        span = np.abs(everything).max()
        writer.add(name, np.round(everything / span * 127).astype(np.int8), span / 127)
    trained = athlete(mask, coefficients, components, np.concatenate([cage, joint_template]), header["variationOrder"])
    trained_cage, trained_joints = trained[: len(cage)], dict(zip(names, trained[len(cage) :]))
    *lifts, texture = sculpt_muscles(trained_cage, trained_joints, stencils, faces, weights, names, sources,
                                     render_uvs / 65535.0, triangles)
    outwards = vertex_normals(stencils @ trained_cage, faces)[: len(cage)]
    for name, lift in zip(("chestMuscles", "otherMuscles"), lifts):
        offsets = np.concatenate([outwards * lift[:, None], np.zeros_like(joint_template)])
        span = np.abs(offsets).max()
        writer.add(name, np.round(offsets / span * 127).astype(np.int8), span / 127)
    write_texture(texture, options.out / "skin_muscles.png")
    for side, vertices in zip("LR", landmarks.eyeball_vertices):
        writer.add(f"eyeball{side}", vertices.astype(np.uint16))
    writer.add("lidMargins", np.array(landmarks.lid_middles, dtype=np.uint16))

    groups = grow_follicles(options.skins, surface, normals, faces, render_uvs / 65535.0, triangles, landmarks, stencils, occlusion)
    for name in FOLLICLE_GROUPS:
        group = groups[name]
        print(f"{name}: {len(group['threshold'])} follicles")
        writer.add(f"{name}Vertices", group["vertices"].astype(np.uint16))
        writer.add(f"{name}Places", np.round(group["places"] * 65535).astype(np.uint16))
        writer.add(f"{name}Directions", np.round(group["directions"] * 127).astype(np.int8))
        writer.add(f"{name}Thresholds", np.round(group["threshold"] * 255).astype(np.uint8))
        writer.add(f"{name}Lengths", np.round(group["length"] * 255).astype(np.uint8))
    writer.write(options.out / "body.mdca")


if __name__ == "__main__":
    main()
