"""Exports the Anny body model to the MakersDozen container read by the C++ tools.

Run once per Anny release, with Anny installed in the interpreter:

    python export_anny.py --model <out>/anny.mdanny --golden <out>/anny_golden.mdanny \
        --skin-regions <out>/skin_regions.png --wardrobe <out>/wardrobe

The container is a magic string, a little-endian u64 header length, a JSON header naming each array with its
dtype, shape and byte offset, and the raw little-endian array bytes. The golden file holds phenotype inputs and
Anny's own rest vertices and rest bone poses for them, so the C++ evaluator is checked against Anny itself.
The skin region image packs, in Anny's texture layout, the lips mask in red, the finger and toe nail masks in
green, the inside of the mouth in blue, and the eyes in alpha (255 eyeball, 170 iris, 85 eye socket), taken from
Anny's body part segmentation and the MPFB2 skin masks.

The wardrobe holds the seed garments, written as MakeHuman proxy files (.mhclo, .obj, .mhmat) against MakeHuman's
base mesh: each garment is a shell over the body faces that touch its bones, pushed out along the rest normals.
"""

import argparse
import json
import pathlib
import struct
import sys
from importlib import metadata

import numpy as np
import torch
from PIL import Image

import yaml

import anny
import anny.paths
from anny.models.phenotype import PHENOTYPE_VARIATIONS

MAGIC = b"MDANNY01"
FORMAT_VERSION = 1
GOLDEN_PHENOTYPES = [
    {},
    {"gender": 0.0, "age": 1.0, "muscle": 0.9, "weight": 0.8, "height": 0.7, "proportions": 0.2},
    {"gender": 1.0, "age": 0.1, "muscle": 0.3, "weight": 0.2, "height": 0.1, "proportions": 0.9},
    {"gender": 0.35, "age": 0.62, "muscle": 0.05, "weight": 1.0, "height": 1.0, "proportions": 0.5,
     "african": 0.9, "asian": 0.05, "caucasian": 0.3},
    {"gender": -0.4, "age": 1.6, "muscle": 0.5, "weight": -2.0, "height": 0.5, "proportions": 1.3,
     "cupsize": 0.9, "firmness": 0.1},
    {"african": 0.0, "asian": 0.0, "caucasian": 0.0},
]
PHENOTYPE_INPUTS = ["gender", "age", "muscle", "weight", "height", "proportions", "cupsize", "firmness",
                    "african", "asian", "caucasian"]
DEFAULT_PHENOTYPE_VALUE = 0.5
SKIN_REGION_SIZE = 1024
SEGMENT_COLOUR_TOLERANCE = 30
EYE_LEVELS = {"eye_back": 255, "eye_front": 170, "eye_cavity": 85}
MOUTH_SEGMENTS = ("mouth_cavity", "tongue")
ANNY_FROM_MAKEHUMAN_SCALE = 0.1
GARMENT_LICENCE = "MIT"
GARMENT_AUTHOR = "MakersDozen"
SIDES = (".L", ".R")
SEED_GARMENTS = {
    "tshirt": {
        "bones": ["spine01", "spine02", "spine03", "spine04", "spine05", "clavicle", "shoulder01", "upperarm01"],
        "thickness": 0.004,
        "colour": [0.24, 0.33, 0.52],
    },
    "trousers": {
        "bones": ["root", "pelvis", "upperleg01", "upperleg02", "lowerleg01", "lowerleg02"],
        "thickness": 0.005,
        "colour": [0.18, 0.18, 0.2],
    },
}


def write_container(path, header, arrays):
    entries = []
    blobs = []
    offset = 0
    for name, array in arrays:
        data = np.ascontiguousarray(array).astype(array.dtype.newbyteorder("<"), copy=False)
        entries.append({"name": name, "dtype": data.dtype.name, "shape": list(data.shape), "offset": offset,
                        "bytes": data.nbytes})
        blobs.append(data.tobytes())
        offset += data.nbytes
    header = dict(header, formatVersion=FORMAT_VERSION, arrays=entries)
    text = json.dumps(header, sort_keys=True).encode("utf-8")
    with open(path, "wb") as stream:
        stream.write(MAGIC)
        stream.write(struct.pack("<Q", len(text)))
        stream.write(text)
        for blob in blobs:
            stream.write(blob)


def as_f32(tensor):
    return tensor.detach().cpu().numpy().astype(np.float32)


def export_model(model, path):
    if model.bone_orientation != "cached":
        raise SystemExit(f"unsupported bone orientation {model.bone_orientation}")
    if model.rest_orientation_refiner is not None:
        raise SystemExit("unsupported rest orientation refiner")
    if model.facial_action_labels or model.local_change_labels:
        raise SystemExit("export the model without facial actions or local changes")
    anchors = {name: [float(value) for value in values] for name, values in model._make_phenotype_anchors().items()}
    variations = [variation for values in PHENOTYPE_VARIATIONS.values() for variation in values]
    header = {
        "annyVersion": metadata.version("anny"),
        "boneLabels": list(model.bone_labels),
        "boneParents": [int(parent) for parent in model.bone_parents],
        "phenotypeLabels": list(model.phenotype_labels),
        "variationGroups": {name: list(values) for name, values in PHENOTYPE_VARIATIONS.items()},
        "variationOrder": variations,
        "anchors": anchors,
        "extrapolatePhenotypes": bool(model.extrapolate_phenotypes),
        "rootIdentityOrientation": bool(model.root_identity_orientation),
        "licence": "Model data from Anny (Apache-2.0, NAVER Corp.) built on MakeHuman/MPFB2 assets (CC0-1.0).",
    }
    arrays = [
        ("templateVertices", as_f32(model.template_vertices)),
        ("blendshapes", as_f32(model.blendshapes)),
        ("templateBoneHeads", as_f32(model.template_bone_heads)),
        ("boneHeadsBlendshapes", as_f32(model.bone_heads_blendshapes)),
        ("boneTemplateOrientations", as_f32(model.bone_template_orientation_matrices)),
        ("boneOrientationBlendshapes", as_f32(model.bone_orientation_blendshapes)),
        ("phenotypeMask", model.stacked_phenotype_blend_shapes_mask.detach().cpu().numpy().astype(np.uint8)),
        ("phenotypeProjection", as_f32(model.phenotype_blendshape_projection)),
        ("vertexBoneWeights", as_f32(model.vertex_bone_weights)),
        ("vertexBoneIndices", model.vertex_bone_indices.detach().cpu().numpy().astype(np.uint16)),
        ("faces", model.faces.detach().cpu().numpy().astype(np.uint32)),
        ("textureCoordinates", as_f32(model.texture_coordinates)),
        ("faceTextureCoordinates", model.face_texture_coordinate_indices.detach().cpu().numpy().astype(np.uint32)),
        ("baseMeshVertexIndices", model.base_mesh_vertex_indices.detach().cpu().numpy().astype(np.uint32)),
    ]
    write_container(path, header, arrays)


def export_golden(model, path):
    inputs = []
    vertices = []
    poses = []
    for case in GOLDEN_PHENOTYPES:
        values = {name: float(case.get(name, DEFAULT_PHENOTYPE_VALUE)) for name in PHENOTYPE_INPUTS}
        with torch.no_grad():
            coefficients = model.get_phenotype_blendshape_coefficients(**values)
            rest = model.get_rest_model(coefficients)
        inputs.append([values[name] for name in PHENOTYPE_INPUTS])
        vertices.append(rest["rest_vertices"][0].cpu().numpy())
        poses.append(rest["rest_bone_poses"][0].cpu().numpy())
    header = {"annyVersion": metadata.version("anny"), "phenotypeInputs": PHENOTYPE_INPUTS}
    arrays = [
        ("phenotypes", np.asarray(inputs, dtype=np.float64)),
        ("restVertices", np.asarray(vertices, dtype=np.float64)),
        ("restBonePoses", np.asarray(poses, dtype=np.float64)),
    ]
    write_container(path, header, arrays)


def segment_mask(segmentation, colour):
    distance = np.abs(segmentation - np.asarray(colour, dtype=np.int32)).sum(axis=-1)
    return distance < SEGMENT_COLOUR_TOLERANCE


def skin_mask(data_directory, name):
    image = Image.open(data_directory / "mpfb2" / "textures" / f"mpfb_{name}.jpg").convert("L")
    return np.asarray(image.resize((SKIN_REGION_SIZE, SKIN_REGION_SIZE), Image.BILINEAR), dtype=np.uint8)


def export_skin_regions(path):
    data_directory = anny.paths.get_anny_root_dir() / "data"
    segmentation_image = Image.open(data_directory / "segmentation" / "body_parts_segmentation.png").convert("RGB")
    if segmentation_image.size != (SKIN_REGION_SIZE, SKIN_REGION_SIZE):
        raise SystemExit(f"unexpected segmentation size {segmentation_image.size}")
    segmentation = np.asarray(segmentation_image, dtype=np.int32)
    with open(data_directory / "segmentation" / "body_parts_segmentation.yaml") as stream:
        colours = yaml.safe_load(stream)["colors"]
    regions = np.zeros((SKIN_REGION_SIZE, SKIN_REGION_SIZE, 4), dtype=np.uint8)
    regions[..., 0] = skin_mask(data_directory, "lips")
    regions[..., 1] = np.maximum(skin_mask(data_directory, "fingernails"), skin_mask(data_directory, "toenails"))
    for segment in MOUTH_SEGMENTS:
        regions[segment_mask(segmentation, colours[segment]), 2] = 255
    for segment, colour in colours.items():
        level = EYE_LEVELS.get(segment.split(".")[0])
        if level is not None:
            regions[segment_mask(segmentation, colour), 3] = level
    Image.fromarray(regions, mode="RGBA").save(path, optimize=True)


def makehuman_frame(points):
    anny_points = np.asarray(points, dtype=np.float64)
    return np.stack([anny_points[:, 0], anny_points[:, 2], -anny_points[:, 1]], axis=1) / ANNY_FROM_MAKEHUMAN_SCALE


def vertex_normals(vertices, faces):
    corners = vertices[faces]
    face_normals = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    normals = np.zeros_like(vertices)
    for corner in range(3):
        np.add.at(normals, faces[:, corner], face_normals)
    lengths = np.linalg.norm(normals, axis=1, keepdims=True)
    return normals / np.maximum(lengths, 1e-12)


def garment_bone_ids(garment, bone_labels, names):
    ids = set()
    for name in names:
        matches = {index for index, label in enumerate(bone_labels) if label in {name, *(name + side for side in SIDES)}}
        if not matches:
            raise SystemExit(f"garment {garment} names bone {name}, which this model lacks")
        ids |= matches
    return ids


def write_garment(directory, name, definition, model):
    vertices = makehuman_frame(model.template_vertices.detach().cpu().numpy())
    faces = model.faces.detach().cpu().numpy()
    texture_coordinates = model.texture_coordinates.detach().cpu().numpy()
    corner_texture_indices = model.face_texture_coordinate_indices.detach().cpu().numpy()
    base_indices = model.base_mesh_vertex_indices.detach().cpu().numpy()
    weights = model.vertex_bone_weights.detach().cpu().numpy()
    bone_indices = model.vertex_bone_indices.detach().cpu().numpy()
    dominant = bone_indices[np.arange(len(weights)), np.argmax(weights, axis=1)]
    bones = garment_bone_ids(name, list(model.bone_labels), definition["bones"])
    covered = np.isin(dominant, list(bones))
    selected = covered[faces].any(axis=1)
    garment_faces = faces[selected]
    garment_vertices = np.unique(garment_faces)
    uncovered_faces = faces[~selected]
    hidden = np.setdiff1d(garment_vertices, np.unique(uncovered_faces))
    normals = vertex_normals(vertices, faces)
    neighbours = {}
    for face in garment_faces:
        for corner in range(3):
            neighbours.setdefault(int(face[corner]), (int(face[(corner + 1) % 3]), int(face[(corner + 2) % 3])))
    local = {int(vertex): index for index, vertex in enumerate(garment_vertices)}
    thickness = definition["thickness"] / ANNY_FROM_MAKEHUMAN_SCALE
    lines = [f"# Seed garment generated by export_anny.py from Anny {metadata.version('anny')}"]
    obj_lines = list(lines)
    for vertex in garment_vertices:
        x, y, z = vertices[vertex] + normals[vertex] * thickness
        obj_lines.append(f"v {x:.6f} {y:.6f} {z:.6f}")
    used_texture = np.unique(corner_texture_indices[selected])
    texture_local = {int(index): position for position, index in enumerate(used_texture)}
    for index in used_texture:
        u, v = texture_coordinates[index]
        obj_lines.append(f"vt {u:.6f} {v:.6f}")
    for face, texture_face in zip(garment_faces, corner_texture_indices[selected]):
        corners = " ".join(f"{local[int(vertex)] + 1}/{texture_local[int(texture)] + 1}"
                           for vertex, texture in zip(face, texture_face))
        obj_lines.append(f"f {corners}")
    (directory / f"{name}.obj").write_text("\n".join(obj_lines) + "\n")
    red, green, blue = definition["colour"]
    material = [f"name {name}", f"diffuseColor {red:.4f} {green:.4f} {blue:.4f}"]
    (directory / f"{name}.mhmat").write_text("\n".join(lines + material) + "\n")
    clothing = lines + [
        f"name {name}",
        f"author {GARMENT_AUTHOR}",
        f"license {GARMENT_LICENCE}",
        f"obj_file {name}.obj",
        f"material {name}.mhmat",
        "verts 0",
    ]
    for vertex in garment_vertices:
        first, second = neighbours[int(vertex)]
        ox, oy, oz = normals[vertex] * thickness
        clothing.append(f"{base_indices[vertex]} {base_indices[first]} {base_indices[second]} 1.0 0.0 0.0 "
                        f"{ox:.6f} {oy:.6f} {oz:.6f}")
    clothing.append("delete_verts")
    hidden_base = [int(base_indices[vertex]) for vertex in hidden]
    for start in range(0, len(hidden_base), 16):
        clothing.append(" ".join(str(index) for index in hidden_base[start:start + 16]))
    (directory / f"{name}.mhclo").write_text("\n".join(clothing) + "\n")


def export_wardrobe(model, directory):
    directory.mkdir(parents=True, exist_ok=True)
    for name, definition in SEED_GARMENTS.items():
        write_garment(directory, name, definition, model)


def main(arguments):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--model", required=True, help="path of the exported model container")
    parser.add_argument("--golden", required=True, help="path of the golden reference container")
    parser.add_argument("--skin-regions", required=True, help="path of the skin region image")
    parser.add_argument("--wardrobe", required=True, help="directory of the seed garments")
    options = parser.parse_args(arguments)
    model = anny.Anny()
    model.requires_grad_(False)
    export_model(model, options.model)
    export_golden(model, options.golden)
    export_skin_regions(options.skin_regions)
    export_wardrobe(model, pathlib.Path(options.wardrobe))


if __name__ == "__main__":
    main(sys.argv[1:])
