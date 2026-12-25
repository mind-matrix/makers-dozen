"""Imports MakeHuman system assets (clothes, shoes, hair) into the MakersDozen wardrobe.

MakeHuman's system assets are released under CC0 1.0, as each file of their asset pack states. Run it on the
folder the pack is unpacked in, with MakeHuman's `3dobjs/base.npz`, its base mesh, beside them:

    python import_makehuman.py --data <makehuman data> --wardrobe ../../data/wardrobe \
        --anny ../../data/anny/anny.mdanny clothes/male_casualsuit03 clothes/shoes01 hair/short02

MakeHuman binds most clothes and some hair to helper geometry around its base mesh (tights, a hair shell), which
the Anny body lacks. Each such garment vertex is bound again to the base mesh's body: the point its old binding
names on the helper is moved to the closest point on a body triangle, and the vertex keeps its place through an
offset from that point, so it follows the body part the helper followed. `--anny` names the Anny model, whose
vertex list says which base mesh vertices the body has.

Each asset becomes a `.mhclo` binding with a `license` line, an `.obj` mesh (faces and texture coordinates read
from the asset's `.obj`, or from the compiled `.npz` MakeHuman ships in its place, and positions where the asset's
own bindings put them on the base mesh), an `.mhmat` material and its diffuse, normal and ambient occlusion
textures, scaled down to at most `--texture-size` pixels. Materials MakeHuman marks transparent (hair, eyebrows) keep
their alpha and stay transparent, so the tools draw them as cutouts.

MakeHuman's `shininess` belongs to its own lit-sphere shading and does not translate to a physically based surface,
so the material gets a `roughness` line instead: the value given after the asset as `asset=roughness`, or else the
starting value for the asset's kind in `ROUGHNESS`.

The jeans were photographed with their maker's name on the leather patch. CC0 does not cover trademarks, so the
names in `LETTERING` are covered with the leather beside them, in every picture of the asset.

`--sway asset=stiffness` gives the asset's `.mhclo` a `sway` line, so that the part of it hanging below the bone it
follows, such as long hair below the ears, sways on spring chains of that stiffness in [0, 1].
"""

import argparse
import json
import pathlib
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

AUTHOR = "MakeHuman Team"
LICENCE = "CC0 1.0"
SOURCE = "MakeHuman system assets"
SCALE_KEYS = ("x_scale", "y_scale", "z_scale")
BODY_GROUP = 0
NEAREST_TRIANGLES = 48
ANCHOR_CHUNK = 512
ROUGHNESS = {"clothes": 0.85, "shoes": 0.5, "hair": 0.45, "eyebrows": 0.6, "eyelashes": 0.6}
LETTERING_PICTURE = 2048
LETTERING = {
    "clothes/male_casualsuit02": (1024.9, 896.9, 1.05),
    "clothes/male_casualsuit03": (1107.1, 64.0, 1.07),
    "clothes/male_casualsuit04": (1046.4, 902.9, 1.05),
    "clothes/male_casualsuit05": (783.8, 1197.2, 0.86),
    "clothes/male_casualsuit06": (1005.8, 951.8, 1.0),
    "clothes/female_casualsuit01": (1004.4, 951.6, 1.0),
}
LETTERING_OUTLINE = ((2.6, -13.8), (47.5, -4.9), (45.8, 8.0), (-1.6, 1.3))
LETTERING_TO_BARE_LEATHER = (49, 6)
BLENDING_STEPS = 600
TEXTURE_FIELDS = (
    ("diffuseTexture", "diffuse", "RGB"),
    ("normalmapTexture", "normal", "RGB"),
    ("aomapTexture", "ao", "L"),
)


def read_anny_base_vertices(path):
    with path.open("rb") as stream:
        stream.read(8)
        (length,) = struct.unpack("<Q", stream.read(8))
        header = json.loads(stream.read(length))
        start = stream.tell()
        info = next(array for array in header["arrays"] if array["name"] == "baseMeshVertexIndices")
        dtype = np.dtype(info["dtype"])
        stream.seek(start + info["offset"])
        count = int(np.prod(info["shape"]))
        return np.frombuffer(stream.read(count * dtype.itemsize), dtype=dtype).astype(np.int64)


class BaseBody:
    def __init__(self, data, anny_vertices):
        compiled = np.load(data / "3dobjs" / "base.npz", allow_pickle=False)
        self.coords = compiled["coord"].astype(np.float64)
        has = np.zeros(len(self.coords), dtype=bool)
        has[anny_vertices] = True
        self.has = has
        quads = compiled["fvert"][compiled["group"] == BODY_GROUP].astype(np.int64)
        quads = quads[has[quads].all(axis=1)]
        triangles = np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
        triangles = triangles[(triangles[:, 1] != triangles[:, 2]) & (triangles[:, 0] != triangles[:, 2])]
        self.triangles = triangles
        self.centres = self.coords[triangles].mean(axis=1)
        self.vertices = np.unique(triangles)

    def nearest_vertex(self, point):
        return int(self.vertices[np.argmin(((self.coords[self.vertices] - point) ** 2).sum(axis=1))])

    def closest(self, points):
        bindings = []
        for start in range(0, len(points), ANCHOR_CHUNK):
            chunk = points[start:start + ANCHOR_CHUNK]
            distances = ((chunk[:, None, :] - self.centres[None, :, :]) ** 2).sum(axis=2)
            candidates = np.argpartition(distances, NEAREST_TRIANGLES, axis=1)[:, :NEAREST_TRIANGLES]
            for point, near in zip(chunk, candidates):
                corners = self.coords[self.triangles[near]]
                weights = closest_weights(point, corners)
                places = (weights[:, :, None] * corners).sum(axis=1)
                best = int(np.argmin(((places - point) ** 2).sum(axis=1)))
                bindings.append((self.triangles[near[best]], weights[best]))
        return bindings


def closest_weights(point, corners):
    a, b, c = corners[:, 0], corners[:, 1], corners[:, 2]
    ab, ac = b - a, c - a
    normal = np.cross(ab, ac)
    area = (normal ** 2).sum(axis=1)
    area[area == 0.0] = 1.0e-30
    projected = point - ((point - a) * normal).sum(axis=1)[:, None] * normal / area[:, None]
    v = (np.cross(projected - a, ac) * normal).sum(axis=1) / area
    w = (np.cross(ab, projected - a) * normal).sum(axis=1) / area
    weights = np.stack([1.0 - v - w, v, w], axis=1)
    inside = (weights >= 0.0).all(axis=1)
    for index in np.nonzero(~inside)[0]:
        weights[index] = edge_weights(point, corners[index])
    return weights


def edge_weights(point, triangle):
    best = None
    for first, second in ((0, 1), (1, 2), (2, 0)):
        start, end = triangle[first], triangle[second]
        direction = end - start
        span = float(direction @ direction)
        t = 0.0 if span == 0.0 else min(max(float((point - start) @ direction) / span, 0.0), 1.0)
        place = start + t * direction
        distance = float(((place - point) ** 2).sum())
        if best is None or distance < best[0]:
            weights = np.zeros(3)
            weights[first] = 1.0 - t
            weights[second] += t
            best = (distance, weights)
    return best[1]


def placed(bindings, scales, body):
    positions = []
    for tokens in bindings:
        if len(tokens) == 1:
            positions.append(body.coords[int(tokens[0])])
            continue
        refs = [int(token) for token in tokens[:3]]
        weights = np.array([float(token) for token in tokens[3:6]])
        offset = np.array([float(token) for token in tokens[6:9]])
        positions.append((weights[:, None] * body.coords[refs]).sum(axis=0) + offset * scales)
    return np.array(positions)


def scale_factors(lines, body):
    factors = np.ones(3)
    for line in lines:
        key, first, second, distance = line.split()
        axis = SCALE_KEYS.index(key)
        factors[axis] = abs(body.coords[int(first), axis] - body.coords[int(second), axis]) / float(distance)
    return factors


def body_scales(lines, body):
    result = []
    for line in lines:
        key, first, second, distance = line.split()
        axis = SCALE_KEYS.index(key)
        refs = [int(first), int(second)]
        moved = [ref if body.has[ref] else body.nearest_vertex(body.coords[ref]) for ref in refs]
        if moved != refs:
            span = abs(body.coords[refs[0], axis] - body.coords[refs[1], axis])
            new_span = abs(body.coords[moved[0], axis] - body.coords[moved[1], axis])
            distance = f"{float(distance) * new_span / span:.4f}"
        result.append(f"{key} {moved[0]} {moved[1]} {distance}")
    return result


def body_hidden(lines, body):
    hidden = []
    for line in lines:
        tokens = line.split()
        index = 0
        while index < len(tokens):
            if index + 2 < len(tokens) and tokens[index + 1] == "-":
                hidden.extend(range(int(tokens[index]), int(tokens[index + 2]) + 1))
                index += 3
            else:
                hidden.append(int(tokens[index]))
                index += 1
    kept = [vertex for vertex in hidden if vertex < len(body.has) and body.has[vertex]]
    return [" ".join(str(vertex) for vertex in kept[start:start + 16]) for start in range(0, len(kept), 16)]


def rebind(bindings, positions, scales, body):
    moving = [index for index, tokens in enumerate(bindings)
              if not body.has[[int(token) for token in tokens[:min(3, len(tokens))]]].all()]
    result = list(bindings)
    if not moving:
        return result
    anchors = []
    for index in moving:
        tokens = bindings[index]
        if len(tokens) == 1:
            anchors.append(body.coords[int(tokens[0])])
        else:
            weights = np.array([float(token) for token in tokens[3:6]])
            anchors.append((weights[:, None] * body.coords[[int(token) for token in tokens[:3]]]).sum(axis=0))
    for index, (triangle, weights) in zip(moving, body.closest(np.array(anchors))):
        offset = (positions[index] - (weights[:, None] * body.coords[triangle]).sum(axis=0)) / scales
        result[index] = [str(int(vertex)) for vertex in triangle]
        result[index] += [f"{weight:.5f}" for weight in weights] + [f"{value:.5f}" for value in offset]
    return result


def read_proxy(path):
    header = {"scales": [], "material": None, "obj_file": None, "name": path.stem}
    bindings = []
    hidden = []
    section = None
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        tokens = line.split()
        key = tokens[0]
        if key[0].isdigit() or key[0] == "-":
            if section == "verts":
                bindings.append(tokens)
            elif section == "delete_verts":
                hidden.append(" ".join(tokens))
            continue
        if key == "verts":
            section = "verts"
        elif key == "delete_verts":
            section = "delete_verts"
        else:
            if key in SCALE_KEYS:
                header["scales"].append(line)
            elif key in ("material", "obj_file", "name"):
                header[key] = tokens[1]
    for tokens in bindings:
        if len(tokens) not in (1, 9):
            sys.exit(f"{path}: a binding has {len(tokens)} fields")
    return header, bindings, hidden


def read_mesh(folder, stem):
    obj = folder / f"{stem}.obj"
    if obj.exists():
        return obj.read_text(encoding="utf-8")
    compiled = np.load(folder / f"{stem}.npz", allow_pickle=False)
    coords = compiled["coord"]
    uvs = compiled["texco"]
    faces = compiled["fvert"]
    face_uvs = compiled["fuvs"]
    lines = [f"v {x:.6f} {y:.6f} {z:.6f}" for x, y, z in coords]
    lines += [f"vt {u:.6f} {v:.6f}" for u, v in uvs]
    for corners, corner_uvs in zip(faces, face_uvs):
        pairs = []
        for vertex, uv in zip(corners, corner_uvs):
            pair = f"{vertex + 1}/{uv + 1}"
            if not pairs or pair != pairs[-1]:
                pairs.append(pair)
        if len(pairs) > 3 and pairs[-1] == pairs[0]:
            pairs.pop()
        lines.append("f " + " ".join(pairs))
    return "\n".join(lines) + "\n"


def read_material(path):
    fields = {}
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.split("#", 1)[0].strip()
        if line:
            key, _, value = line.partition(" ")
            fields[key] = value.strip()
    return fields


def lettering_in(asset, size):
    """The corners of the maker's name in a picture of `asset` of `size` pixels, and the way to bare leather."""
    x, y, scale = LETTERING[asset]
    factor = size[0] / LETTERING_PICTURE
    corners = [((x + scale * across) * factor, (y + scale * down) * factor) for across, down in LETTERING_OUTLINE]
    return corners, tuple(round(scale * way * factor) for way in LETTERING_TO_BARE_LEATHER)


def covered(image, corners, way):
    """`image` with what lies `way` pixels beside the outline `corners` in its place, evened out to fit the rim."""
    stencil = Image.new("1", image.size)
    ImageDraw.Draw(stencil).polygon(corners, fill=1)
    is_covered = np.asarray(stencil)
    pixels = np.asarray(image).astype(np.float64)
    pixels = pixels.reshape(*is_covered.shape, -1)
    patch = np.roll(pixels, (-way[1], -way[0]), axis=(0, 1))
    rows, columns = np.nonzero(is_covered)
    window = np.s_[rows.min() - 1 : rows.max() + 2, columns.min() - 1 : columns.max() + 2]
    inside = is_covered[window]
    step = np.where(inside[..., None], 0.0, (pixels - patch)[window])
    for _ in range(BLENDING_STEPS):
        around = sum(np.roll(step, by, axis) for axis in (0, 1) for by in (-1, 1)) / 4
        step[inside] = around[inside]
    pixels[window][inside] = (patch[window] + step)[inside]
    return Image.fromarray(np.clip(np.rint(pixels), 0, 255).astype(np.uint8).reshape(np.asarray(image).shape))


def write_texture(source, target, size, mode, asset=None):
    image = Image.open(source)
    image = image.convert(mode)
    if asset in LETTERING:
        image = covered(image, *lettering_in(asset, image.size))
    if max(image.size) > size:
        image = image.resize((size, size), Image.LANCZOS)
    image.save(target, optimize=True)


def default_roughness(asset):
    kind = pathlib.PurePosixPath(asset).parts[0]
    name = pathlib.PurePosixPath(asset).name
    return ROUGHNESS["shoes"] if name.startswith("shoes") else ROUGHNESS[kind]


def import_asset(data, asset, wardrobe, size, body, roughness, sway):
    folder = data / asset
    stem = folder.name
    header, bindings, hidden = read_proxy(folder / f"{stem}.mhclo")
    material = read_material(folder / (header["material"] or f"{stem}.mhmat"))
    transparent = material.get("transparent", "False") == "True"
    mesh = read_mesh(folder, pathlib.Path(header["obj_file"] or f"{stem}.obj").stem)
    vertex_count = sum(1 for line in mesh.splitlines() if line.startswith("v "))
    if vertex_count != len(bindings):
        sys.exit(f"{asset}: {len(bindings)} bindings for {vertex_count} vertices")
    scales = scale_factors(header["scales"], body)
    positions = placed(bindings, scales, body)
    bindings = rebind(bindings, positions, scales, body)
    hidden = body_hidden(hidden, body)
    vertices = iter(positions)
    mesh = "\n".join("v {:.6f} {:.6f} {:.6f}".format(*next(vertices)) if line.startswith("v ") else line
                     for line in mesh.splitlines()) + "\n"

    lines = [
        f"# {stem} from the {SOURCE} ({asset}), released under CC0 1.0 by the MakeHuman project",
        f"name {stem}",
        f"author {AUTHOR}",
        f"license {LICENCE}",
        f"obj_file {stem}.obj",
        f"material {stem}.mhmat",
    ]
    if sway is not None:
        lines.append(f"sway {sway:g}")
    lines += body_scales(header["scales"], body)
    lines.append("verts 0")
    lines += [" ".join(tokens) for tokens in bindings]
    if hidden:
        lines.append("delete_verts")
        lines += hidden
    (wardrobe / f"{stem}.mhclo").write_text("\n".join(lines) + "\n", encoding="utf-8")
    (wardrobe / f"{stem}.obj").write_text(f"# {stem} from the {SOURCE}, CC0 1.0\n" + mesh, encoding="utf-8")

    material_lines = [f"# {stem} from the {SOURCE}, CC0 1.0", f"name {stem}"]
    material_lines.append(f"diffuseColor {material.get('diffuseColor', '1.0 1.0 1.0')}")
    material_lines.append(f"roughness {roughness:.2f}")
    for field, suffix, mode in TEXTURE_FIELDS:
        texture = material.get(field)
        if texture:
            target = f"{stem}_{suffix}.png"
            keeps_alpha = transparent and field == "diffuseTexture"
            write_texture(folder / texture, wardrobe / target, size, "RGBA" if keeps_alpha else mode, asset)
            material_lines.append(f"{field} {target}")
    if transparent:
        material_lines.append("transparent True")
        material_lines.append("backfaceCull False")
    (wardrobe / f"{stem}.mhmat").write_text("\n".join(material_lines) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--data", type=pathlib.Path, required=True)
    parser.add_argument("--wardrobe", type=pathlib.Path, required=True)
    parser.add_argument("--anny", type=pathlib.Path, required=True)
    parser.add_argument("--texture-size", type=int, default=2048)
    parser.add_argument("--sway", action="append", default=[], metavar="ASSET=STIFFNESS")
    parser.add_argument("assets", nargs="+")
    arguments = parser.parse_args()
    arguments.wardrobe.mkdir(parents=True, exist_ok=True)
    body = BaseBody(arguments.data, read_anny_base_vertices(arguments.anny))
    sways = {}
    for argument in arguments.sway:
        asset, _, value = argument.partition("=")
        stiffness = float(value)
        if not 0.0 <= stiffness <= 1.0:
            sys.exit(f"--sway {argument}: the stiffness must be in [0, 1]")
        sways[asset] = stiffness
    for argument in arguments.assets:
        asset, _, value = argument.partition("=")
        roughness = float(value) if value else default_roughness(asset)
        sway = sways.get(asset)
        import_asset(arguments.data, asset, arguments.wardrobe, arguments.texture_size, body, roughness, sway)


if __name__ == "__main__":
    main()
