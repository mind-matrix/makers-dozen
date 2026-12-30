"""Writes `body.mdca`: the adult body space, its subdivided surface, its rig and the follicles hair grows from.

    python export_body.py --anny ../../data/anny/anny.mdanny --skins <makehuman data>/skins/textures \
        --flesh <folder>/flesh.npz --out ../../data/creator

The body space holds Anny's shapes for adults only, reduced to principal components. The surface is one Catmull-Clark
step over Anny's cage. Anny's rig has no joints in the face besides the eyes, so the export adds lids, brows, cheeks,
mouth corners and a jaw. Its skin moves with those joints and with some that only carry flesh, as `export_flesh.py`
worked out.
"""

import argparse
import pathlib

import numpy as np
import trimesh
from PIL import Image

from anatomy import athlete, sculpt_muscles, vertex_normals, write_texture
from container import ArrayWriter, read_anny, to_engine
from creases import paint_creases, write_creases
from face_shapes import face_shapes
from follicles import FOLLICLE_GROUPS, grow_follicles
from influences import strongest
from landmarks import smoothstep
from muscles import muscle_names, render_muscles
from settling import add_settling
from relief import tangent_frames
from skin_places import paint_places, write_places
from skin_windows import of_head, windows
from skin_zones import crinkle_rows, paint_zones, write_zones
from template_body import TemplateBody
from veins import paint_veins, write_veins

COMPONENTS = 104
YOUTH = ("newborn", "baby", "child")
OCCLUSION_RAYS = 160
OCCLUSION_REACH = 0.16
THIN_RAYS = 24
THIN_LENGTH = 0.0055
TONGUE_REACH = (0.080, 0.132)
LID_LIGHT = 0.78
"""The least light of the studio on the upper lids, most of which lie folded away while the eyes are open."""
LIDS_REACH = (0.020, 0.034)
SHARPEST_BEND = 250.0
SMALL_COMPONENT = 0.012


def adult_basis(header, arrays, lips, extra_points):
    """The adult shapes as principal components: the mask of each shape, its coefficients, and each component's
    offsets of the cage's vertices, the bones' heads and the joints that are `extra_points` of the cage."""
    order = header["variationOrder"]
    mask = arrays["phenotypeMask"].astype(bool)
    adult = ~mask[:, [order.index(name) for name in YOUTH]].any(axis=1)
    vertices = lips.offsets(to_engine(arrays["blendshapes"]))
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


def paint_skin(on_trained, plain, is_head, lids, scan, out):
    """Writes the creases and the zones of the skin. `on_trained` is what `render_muscles` takes, `plain` the vertices
    of the template, `lids` the lines along the edges of the lids, and the folder `scan` has a scanned face and the
    regions of the skin."""
    points, faces, weights, names, joints, sources, uvs, triangles = on_trained
    normals = vertex_normals(points, faces)
    shown = windows(uvs, triangles)
    write_creases(
        paint_creases(points, normals, faces, weights, names, joints, sources, uvs, triangles, shown, is_head), out
    )
    relief = np.asarray(Image.open(scan / "face_relief.png")).astype(np.float64) - 32768.0
    regions = np.asarray(Image.open(scan / "skin_regions.png"))
    zones = paint_zones(points, plain, normals, weights, names, joints, sources, uvs, shown, relief, regions, lids)
    write_zones(zones, out)
    frames = tangent_frames(points, normals, sources, uvs, triangles)
    rows = crinkle_rows(points, normals, weights, names, joints, frames, sources)
    write_places(paint_places(points[sources], uvs, triangles, shown, rows), out)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--anny", type=pathlib.Path, required=True)
    parser.add_argument("--skins", type=pathlib.Path, required=True)
    parser.add_argument("--flesh", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args()

    header, arrays = read_anny(options.anny)
    body = TemplateBody(header, arrays)
    cage, landmarks, stencils, surface = body.cage, body.landmarks, body.stencils, body.surface
    sources, render_uvs, triangles, faces = body.sources, body.render_uvs, body.triangles, body.faces
    flesh = np.load(options.flesh)
    extra_joints = np.concatenate([body.face_joints, flesh["shares"]])
    names = body.names + flesh["names"].tolist()
    joint_template = np.concatenate([body.joint_template, flesh["shares"] @ cage])
    mask, coefficients, components = adult_basis(header, arrays, body.lips, extra_joints)

    mesh = trimesh.Trimesh(surface, faces, process=False)
    normals = np.array(mesh.vertex_normals)
    eyes = trimesh.util.concatenate(
        [trimesh.creation.icosphere(3, landmarks.eye_radius).apply_translation(centre) for centre in landmarks.eyes]
    )
    occlusion = ambient_occlusion(surface, normals, faces, eyes)
    from_eyes = np.min([np.linalg.norm(surface - centre, axis=1) for centre in landmarks.eyes], axis=0)
    softened = occlusion + (np.sqrt(occlusion) - occlusion) * (1.0 - smoothstep(*LIDS_REACH, from_eyes))
    on_lid = flesh["weights"][:, [names.index(f"lidUpper.{side}") for side in "LR"]].sum(axis=1)
    softened += np.maximum(LID_LIGHT - softened, 0.0) * on_lid
    in_mouth = 0.12 + 0.50 * smoothstep(*TONGUE_REACH, surface[:, 2])
    softened = np.where(stencils @ landmarks.is_tongue > 0.5, in_mouth, softened)
    joints, joint_weights = strongest(flesh["weights"])

    writer = ArrayWriter()
    writer.add_text("joints", names)
    writer.add("jointParents", np.array(body.parents + flesh["parents"].tolist(), dtype=np.int16))
    writer.add("jointTemplate", joint_template.astype(np.float32))
    writer.add("fleshDrivers", flesh["drivers"].astype(np.int16))
    writer.add("fleshPolynomials", flesh["coefficients"].astype(np.float32))
    writer.add("fleshLimbs", np.round(flesh["limbs"] * 255).astype(np.uint8), 1.0 / 255)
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
    trained = athlete(mask, coefficients, components, np.concatenate([cage, joint_template]), header["variationOrder"])
    trained_cage, trained_joints = trained[: len(cage)], dict(zip(names, trained[len(cage) :]))
    on_trained = (
        stencils @ trained_cage,
        faces,
        body.weights,
        names,
        trained_joints,
        sources,
        render_uvs / 65535.0,
        triangles,
    )
    muscles, follows, further = render_muscles(surface, *on_trained)
    writer.add("renderMuscles", muscles)
    writer.add("renderMuscleFollows", np.round(follows * 32767).astype(np.int16), 1.0 / 32767)
    writer.add("renderMuscleWays", np.round(further * 127).astype(np.int8), 1.0 / 127)
    writer.add("triangles", triangles.astype(np.uint16) if len(sources) < 65536 else triangles)
    thin = thinness(surface, normals, faces) * (surface[:, 1] > 0.6) * smoothstep(*LIDS_REACH, from_eyes)
    writer.add("surfaceThinness", np.round(thin * 255).astype(np.uint8))
    uvs = render_uvs / 65535.0
    is_head = of_head(uvs, triangles)
    writer.add("renderIsHead", is_head.astype(np.uint8))
    bending = np.clip(bend(surface, normals, faces) / SHARPEST_BEND, 0.0, 1.0)
    writer.add("surfaceCurvature", np.round(bending * 255).astype(np.uint8))
    bones = to_engine(arrays["templateBoneHeads"]).astype(np.float64)
    of_cage, of_bones = face_shapes(cage, landmarks.eyes), face_shapes(bones, landmarks.eyes)
    for name, offsets in of_cage.items():
        everything = np.concatenate([offsets, of_bones[name], extra_joints @ offsets])
        span = np.abs(everything).max()
        writer.add(name, np.round(everything / span * 127).astype(np.int8), span / 127)
    *lifts, texture = sculpt_muscles(
        trained_cage, trained_joints, stencils, faces, body.weights, names, sources, render_uvs / 65535.0, triangles
    )
    outwards = vertex_normals(stencils @ trained_cage, faces)[: len(cage)]
    for name, lift in zip(("chestMuscles", "otherMuscles"), lifts):
        offsets = np.concatenate([outwards * lift[:, None], np.zeros_like(joint_template)])
        span = np.abs(offsets).max()
        writer.add(name, np.round(offsets / span * 127).astype(np.int8), span / 127)
    write_texture(texture, options.out / "skin_muscles.png")
    write_veins(paint_veins(*on_trained), options.out)
    lids = [line for lines in landmarks.margins for line in lines]
    paint_skin(on_trained, surface, is_head, lids, options.anny.parent, options.out)
    for side, vertices in zip("LR", landmarks.eyeball_vertices):
        writer.add(f"eyeball{side}", vertices.astype(np.uint16))
    writer.add("lidMargins", np.array(landmarks.lid_middles, dtype=np.uint16))

    groups = grow_follicles(
        options.skins, surface, normals, faces, render_uvs / 65535.0, triangles, landmarks, stencils, occlusion
    )
    for name in FOLLICLE_GROUPS:
        group = groups[name]
        print(f"{name}: {len(group['threshold'])} follicles")
        writer.add(f"{name}Vertices", group["vertices"].astype(np.uint16))
        writer.add(f"{name}Places", np.round(group["places"] * 65535).astype(np.uint16))
        writer.add(f"{name}Directions", np.round(group["directions"] * 127).astype(np.int8))
        writer.add(f"{name}Thresholds", np.round(group["threshold"] * 255).astype(np.uint8))
        writer.add(f"{name}Lengths", np.round(group["length"] * 255).astype(np.uint8))
    add_settling(writer, cage, arrays["faces"].astype(int))
    writer.write(options.out / "body.mdca")


if __name__ == "__main__":
    main()
