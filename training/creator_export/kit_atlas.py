"""Puts the pictures of all materials of a model into one set: its colours, its normals and its finish, whose green says
how rough and whose blue how metallic it is."""

import io

import numpy as np
from gltf import KitError
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt

GUTTER = 6
"""How many texels of its own edge surround every material."""
STRIP = 24
"""How high the strip with the materials without pictures is, in texels."""
MOST_REPEATS = 8
QUALITY = {"colours": 90, "normals": 94, "finish": 88}


def encoded(linear):
    """Linear light as sRGB, from 0 to 1."""
    linear = np.clip(linear, 0.0, 1.0)
    return np.where(linear <= 0.0031308, linear * 12.92, 1.055 * linear ** (1 / 2.4) - 0.055)


def decoded(light):
    return np.where(light <= 0.04045, light / 12.92, ((light + 0.055) / 1.055) ** 2.4)


def sheet_of(picture, repeats, size, plain):
    """`picture`, repeated `repeats` times across and down, on `size` texels; the colour `plain` without one."""
    if picture is None:
        return np.tile(np.array(plain, dtype=float), (size[1], size[0], 1))
    tile = picture.resize((max(size[0] // repeats[0], 1), max(size[1] // repeats[1], 1)), Image.Resampling.LANCZOS)
    tiled = np.tile(np.asarray(tile, dtype=np.uint8), (repeats[1], repeats[0], 1))
    return np.asarray(Image.fromarray(tiled).resize(size, Image.Resampling.BILINEAR), dtype=float) / 255.0


def look_of(material, repeats, size):
    """The three pictures of a material on `size` texels, from 0 to 1."""
    colours = sheet_of(material.colours, repeats, size, (1.0, 1.0, 1.0))
    colours = encoded(decoded(colours) * material.colour)
    normals = sheet_of(material.normals, repeats, size, (0.5, 0.5, 1.0))
    normals[..., :2] = np.clip((normals[..., :2] - 0.5) * material.normal_strength + 0.5, 0.0, 1.0)
    finish = sheet_of(material.finish, repeats, size, (1.0, 1.0, 1.0))
    finish = finish * [0.0, material.roughness, material.metalness]
    return {"colours": colours, "normals": normals, "finish": finish}


def filled(picture, corners):
    """`picture` with every texel that no triangle uses, whose `corners` are in texels, as the closest that one does, so
    that no background shows along the seams from afar."""
    mask = Image.new("L", picture.shape[1::-1])
    draw = ImageDraw.Draw(mask)
    for triangle in corners - 0.5:
        draw.polygon([tuple(corner) for corner in triangle], fill=1, outline=1)
    is_free = np.asarray(mask) == 0
    if is_free.all():
        return picture
    rows, columns = distance_transform_edt(is_free, return_distances=False, return_indices=True)
    return picture[rows, columns]


class Atlas:
    """The pictures of a model, `side` texels wide and high, and where on them each corner of its triangles is."""

    def __init__(self, model, side):
        self.pictures = {name: np.zeros((side, side, 3)) for name in QUALITY}
        self.uvs = np.zeros_like(model.corner_uvs)
        used = [index for index in range(len(model.materials)) if (model.material_of == index).any()]
        pictured = [index for index in used if model.materials[index].has_pictures]
        plain = [index for index in used if index not in pictured]
        room = side - (STRIP if plain and pictured else 0)
        cells = int(np.ceil(np.sqrt(max(len(pictured), 1))))
        for place, index in enumerate(pictured):
            wide, high = side // cells, room // cells
            self._add(model, index, (place % cells * wide, place // cells * high), (wide, high))
        for place, index in enumerate(plain):
            wide, high = side // len(plain), STRIP if pictured else side
            self._add(model, index, (place * wide, side - high), (wide, high))

    def _add(self, model, index, corner, size):
        mine = model.material_of == index
        places, material = model.corner_uvs[mine], model.materials[index]
        first = np.floor(places.min(axis=(0, 1)) + 1e-4)
        repeats = np.maximum(np.ceil(places.max(axis=(0, 1)) - 1e-4) - first, 1).astype(int)
        if repeats.max() > MOST_REPEATS and material.has_pictures:
            raise KitError(
                f'The material "{material.name}" repeats its picture {repeats.max()} times. Bake it into one '
                f"picture for the whole garment, or repeat it {MOST_REPEATS} times at most."
            )
        gutter = min(GUTTER, min(size) // 4)
        inner = (size[0] - 2 * gutter, size[1] - 2 * gutter)
        share = (places - first) / repeats
        for name, picture in look_of(material, repeats, inner).items():
            picture = filled(picture, share * inner) if material.has_pictures else picture
            around = np.pad(picture, ((gutter, gutter), (gutter, gutter), (0, 0)), mode="edge")
            self.pictures[name][corner[1] : corner[1] + size[1], corner[0] : corner[0] + size[0]] = around
        if not material.has_pictures:
            share = np.full_like(share, 0.5)
        self.uvs[mine] = (np.array(corner) + gutter + share * inner) / self.pictures["colours"].shape[0]

    def file(self, name):
        """One of the pictures as the bytes of a JPEG file."""
        target = io.BytesIO()
        picture = Image.fromarray(np.round(self.pictures[name] * 255.0).astype(np.uint8))
        picture.save(target, "JPEG", quality=QUALITY[name], subsampling=2 if name == "colours" else 0, optimize=True)
        return np.frombuffer(target.getvalue(), dtype=np.uint8)
