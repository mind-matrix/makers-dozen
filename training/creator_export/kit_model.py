"""Takes the triangles and materials of a developer's model out of a glTF file and says what is wrong with it."""

import dataclasses
import io
import re

import numpy as np
from gltf import TRIANGLES, KitError
from kit_body import normals_of, unit
from PIL import Image

WELDED = 2e-5
"""Points closer than this are one, in metres."""
CREASE = np.cos(np.radians(50.0))
"""Where the faces at a point turn away from each other further than this, there is an edge."""
MOST_POINTS = 65535
OPENINGS = ("open", "open.left", "open.right")
"""The shape keys of what a model looks like when it is open, such as the strap of a watch, and when the strap around
the left or the right arm of whoever wears it has come off, such as that of a backpack."""


@dataclasses.dataclass
class Material:
    """How a part of a model looks. Pictures are PIL images, or `None`."""

    name: str
    colour: np.ndarray
    roughness: float
    metalness: float
    colours: Image.Image | None = None
    normals: Image.Image | None = None
    normal_strength: float = 1.0
    finish: Image.Image | None = None
    is_seen_through: bool = False

    @property
    def has_pictures(self):
        return any(picture is not None for picture in (self.colours, self.normals, self.finish))


@dataclasses.dataclass
class Model:
    """The `spots` of a model and its `triangles` over `points`, which are the spots, those on edges once for each side.
    The first points are the spots in order. `corner_uvs` has a place for each corner of the triangles, `material_of`
    and `part_of` which material and which of the `parts` a triangle belongs to."""

    spots: np.ndarray
    spot_of: np.ndarray
    triangles: np.ndarray
    corner_uvs: np.ndarray
    material_of: np.ndarray
    materials: list
    part_of: np.ndarray
    parts: list
    notes: list
    opened: dict = dataclasses.field(default_factory=dict)
    """Where the spots are in those of the shape keys `OPENINGS` that the file has, by name."""

    @property
    def faces(self):
        """The triangles over the spots."""
        return self.spot_of[self.triangles]

    def only(self, kept):
        """The model with only the `kept` triangles."""
        used, at = np.unique(self.spot_of[self.triangles[kept]].ravel(), return_inverse=True)
        corners = self.triangles[kept].ravel()
        points, first = np.unique(corners, return_index=True)
        extra = points[points >= len(self.spots)]
        number = np.full(len(self.spot_of), -1)
        number[used] = np.arange(len(used))
        number[extra] = len(used) + np.arange(len(extra))
        spot_number = np.full(len(self.spots), -1)
        spot_number[used] = np.arange(len(used))
        return dataclasses.replace(
            self,
            spots=self.spots[used],
            opened={name: spots[used] for name, spots in self.opened.items()},
            spot_of=np.concatenate([np.arange(len(used)), spot_number[self.spot_of[extra]]]),
            triangles=number[self.triangles[kept]],
            corner_uvs=self.corner_uvs[kept],
            material_of=self.material_of[kept],
            part_of=self.part_of[kept],
        )


def picture(file, entry):
    if entry is None:
        return None
    try:
        return Image.open(io.BytesIO(file.image(entry["index"]))).convert("RGB")
    except (KeyError, OSError) as failure:
        raise KitError("One of its pictures cannot be read. Use PNG or JPEG pictures.") from failure


def read_material(file, index):
    if index is None:
        return Material("none", np.ones(3), 0.8, 0.0)
    entry = file.json["materials"][index]
    finish = entry.get("pbrMetallicRoughness", {})
    normals = entry.get("normalTexture")
    return Material(
        entry.get("name", f"material {index}"),
        np.array(finish.get("baseColorFactor", (1.0, 1.0, 1.0, 1.0))[:3]),
        finish.get("roughnessFactor", 1.0),
        finish.get("metallicFactor", 1.0),
        picture(file, finish.get("baseColorTexture")),
        picture(file, normals),
        normals.get("scale", 1.0) if normals else 1.0,
        picture(file, finish.get("metallicRoughnessTexture")),
        entry.get("alphaMode", "OPAQUE") != "OPAQUE",
    )


def texture_places(file, primitive):
    """The places of a primitive's points on its pictures; `None` when it has none."""
    index = primitive.get("material")
    entry = file.json["materials"][index] if index is not None else {}
    finish = entry.get("pbrMetallicRoughness", {})
    used = [finish.get("baseColorTexture"), entry.get("normalTexture"), finish.get("metallicRoughnessTexture")]
    used = [texture for texture in used if texture is not None]
    moves = [texture.get("extensions", {}).get("KHR_texture_transform", {}) for texture in used]
    sets = {move.get("texCoord", texture.get("texCoord", 0)) for move, texture in zip(moves, used)}
    if len(sets) > 1 or any(move != moves[0] for move in moves):
        raise KitError(
            f'The pictures of the material "{entry.get("name", index)}" are laid out differently. Give all '
            "of them the same UV map and the same Mapping node."
        )
    name = f"TEXCOORD_{sets.pop() if sets else 0}"
    if name not in primitive["attributes"]:
        return None
    places = file.accessor(primitive["attributes"][name]).astype(float)
    if moves and moves[0]:
        turn = moves[0].get("rotation", 0.0)
        places = places * moves[0].get("scale", (1.0, 1.0))
        places = places @ np.array([[np.cos(turn), -np.sin(turn)], [np.sin(turn), np.cos(turn)]])
        places = places + moves[0].get("offset", (0.0, 0.0))
    return places


def standing_points(file, node, primitive, target=None):
    """The points of a primitive as its node, or the joints of its skin, place them, moved by the morph target
    `target`."""
    attributes = primitive["attributes"]
    points = file.accessor(attributes["POSITION"]).astype(float)
    if target is not None:
        points = points + file.accessor(primitive["targets"][target]["POSITION"])
    if "skin" not in file.nodes[node] or "JOINTS_0" not in attributes:
        matrix = file.world(node)
        return points @ matrix[:3, :3].T + matrix[:3, 3], np.linalg.det(matrix[:3, :3]) < 0.0
    skin = file.json["skins"][file.nodes[node]["skin"]]
    inverse = file.accessor(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float)
    joints = np.array([file.world(joint) for joint in skin["joints"]]) @ inverse
    moved, total = np.zeros_like(points), np.zeros((len(points), 1))
    for index in (0, 1):
        if f"JOINTS_{index}" in attributes:
            chosen = joints[file.accessor(attributes[f"JOINTS_{index}"]).astype(int)]
            weights = file.accessor(attributes[f"WEIGHTS_{index}"]).astype(float)
            moved += np.einsum("vk,vkab,vb->va", weights, chosen[:, :, :3, :3], points)
            moved += np.einsum("vk,vka->va", weights, chosen[:, :, :3, 3])
            total += weights.sum(axis=1, keepdims=True)
    return moved / np.maximum(total, 1e-9), False


def name_of(file, node):
    """What a node is called, without the number that Blender adds to a name that is taken."""
    return re.sub(r"\.\d{3}$", "", file.names[node])


def corners_of(file, name):
    """The corners of all triangles of the meshes that are called `name`."""
    found = [np.zeros((0, 3, 3))]
    for node, entry in enumerate(file.nodes):
        if "mesh" not in entry or name_of(file, node) != name:
            continue
        for primitive in file.json["meshes"][entry["mesh"]]["primitives"]:
            places, is_mirrored = standing_points(file, node, primitive)
            if "indices" in primitive:
                places = places[file.accessor(primitive["indices"]).astype(int)]
            corners = places.reshape(-1, 3, 3)
            found.append(corners[:, ::-1] if is_mirrored else corners)
    return np.concatenate(found)


def open_targets(mesh):
    """Which morph targets of `mesh` are the shape keys `OPENINGS`, by name, and whether it has others."""
    names = mesh.get("extras", {}).get("targetNames", [])
    count = max(len(primitive.get("targets", ())) for primitive in mesh["primitives"])
    targets = {name: names.index(name) for name in OPENINGS if name in names[:count]}
    return targets, count > len(targets)


def read_model(file, opens=False, but=()):
    """Everything the file shows, as one model, with what it looks like open when it `opens`. The meshes called one of
    `but` are left out."""
    points, triangles, uvs, material_of, part_of = [], [], [], [], []
    opened = {name: [] for name in OPENINGS}
    materials, numbers, parts, notes, count = [], {}, [], [], 0
    for node, entry in enumerate(file.nodes):
        if "mesh" not in entry or name_of(file, node) in but:
            continue
        parts.append(file.names[node])
        mesh = file.json["meshes"][entry["mesh"]]
        targets, has_others = open_targets(mesh)
        if has_others or targets and not opens:
            taken = f", but for {', '.join(targets)}" if opens and targets else ""
            notes.append(f"{file.names[node]}: its shape keys are left out{taken}.")
        for primitive in mesh["primitives"]:
            if primitive.get("mode", TRIANGLES) != TRIANGLES:
                notes.append(f"{file.names[node]}: its loose edges and points are left out.")
                continue
            places, is_mirrored = standing_points(file, node, primitive)
            if "indices" in primitive:
                corners = file.accessor(primitive["indices"]).reshape(-1, 3).astype(int)
            else:
                corners = np.arange(len(places) // 3 * 3).reshape(-1, 3)
            corners = corners[:, ::-1] if is_mirrored else corners
            if "COLOR_0" in primitive["attributes"]:
                notes.append(f"{file.names[node]}: its vertex colours are left out. Bake them into its picture.")
            index = primitive.get("material")
            if index not in numbers:
                numbers[index] = len(materials)
                materials.append(read_material(file, index))
            material = materials[numbers[index]]
            on_picture = texture_places(file, primitive)
            if on_picture is None and material.has_pictures:
                raise KitError(f"{file.names[node]} has pictures but no UV map. Unwrap it (UV > Smart UV Project).")
            if on_picture is None:
                on_picture = np.zeros((len(places), 2))
            points.append(places)
            for name, spots in opened.items():
                has_target = name in targets and "targets" in primitive
                spots.append(standing_points(file, node, primitive, targets[name])[0] if has_target else places)
            triangles.append(corners + count)
            uvs.append(on_picture[corners])
            material_of.append(np.full(len(corners), numbers[index]))
            part_of.append(np.full(len(corners), len(parts) - 1))
            count += len(places)
    if not triangles:
        raise KitError(f"{file.path} has no mesh with faces. Select the garment and export it with its mesh.")
    for name in {material.name for material in materials if material.is_seen_through}:
        notes.append(f'The material "{name}" is see-through; clothes are drawn solid.')
    points_of, points, triangles = points, np.concatenate(points), np.concatenate(triangles)
    if not np.isfinite(points).all():
        raise KitError("Some of its points are not at a place. Remove them (Mesh > Clean Up > Delete Loose).")
    spots, spot_of, first = welded(points)
    corners = spot_of[triangles]
    whole = (corners[:, 0] != corners[:, 1]) & (corners[:, 1] != corners[:, 2]) & (corners[:, 2] != corners[:, 0])
    corners = corners[whole]
    corners, spot_of = split_at_edges(spots, corners)
    model = Model(
        spots, spot_of, corners, np.concatenate(uvs)[whole], np.concatenate(material_of)[whole], materials,
        np.concatenate(part_of)[whole], parts, list(dict.fromkeys(notes)),
        {name: np.concatenate(spots)[first] for name, spots in opened.items()
         if opens and any(a is not b for a, b in zip(spots, points_of))},
    )  # fmt: skip
    return model.only(np.arange(len(corners)))


def welded(points):
    """The different places of `points`, which of them each point is, and the first point at each."""
    _, first, at = np.unique(np.round(points / WELDED).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    return points[first], at.reshape(-1), first


def split_at_edges(spots, faces):
    """Gives each side of an edge points of its own: the triangles over them, and the spot of each. The first are the
    spots themselves."""
    corners = spots[faces]
    normals = unit(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]))
    order = np.argsort(faces.ravel(), kind="stable")
    ends = np.cumsum(np.bincount(faces.ravel(), minlength=len(spots)))
    result, spot_of = faces.copy(), list(range(len(spots)))
    smooth = normals_of(spots, faces)
    sharp = (normals * smooth[faces].transpose(1, 0, 2)).sum(axis=2).T.ravel() < CREASE
    for spot in np.unique(faces.ravel()[sharp]):
        around = order[ends[spot - 1] if spot else 0 : ends[spot]]
        sides = []
        for corner in around:
            face = corner // 3
            side = next((side for side in sides if normals[side[0]] @ normals[face] > CREASE), None)
            if side is None:
                sides.append([face, corner])
            else:
                side.append(corner)
        for side in sides[1:]:
            for corner in side[1:]:
                result.ravel()[corner] = len(spot_of)
            spot_of.append(spot)
    return result, np.array(spot_of)
