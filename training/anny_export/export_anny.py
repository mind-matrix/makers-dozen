"""Exports the Anny body model to the MakersDozen container read by the C++ tools.

Run once per Anny release, with Anny installed in the interpreter:

    python export_anny.py --model <out>/anny.mdanny --golden <out>/anny_golden.mdanny

The container is a magic string, a little-endian u64 header length, a JSON header naming each array with its
dtype, shape and byte offset, and the raw little-endian array bytes. The golden file holds phenotype inputs and
Anny's own rest vertices and rest bone poses for them, so the C++ evaluator is checked against Anny itself.
"""

import argparse
import json
import struct
import sys
from importlib import metadata

import numpy as np
import torch

import anny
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


def main(arguments):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--model", required=True, help="path of the exported model container")
    parser.add_argument("--golden", required=True, help="path of the golden reference container")
    options = parser.parse_args(arguments)
    model = anny.Anny()
    model.requires_grad_(False)
    export_model(model, options.model)
    export_golden(model, options.golden)


if __name__ == "__main__":
    main(sys.argv[1:])
