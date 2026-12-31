"""Models a sword with its scabbard, a pistol with its holster, a rifle, a crate, and what a watch or a backpack is set
down on, as examples of items for the creator's characters.

Run with the `bpy` module of Blender 4.2, then turn each model into an item:
    python examples/items.py models
    python creator_kit.py item models/sword.glb --out ../../data/creator/items/sword.mdca --picture-size 512
"""

import sys
from pathlib import Path

import bpy
import numpy as np

import bmesh
from mathutils import Matrix, Vector

SIDE = 512
SEED = 11
UPRIGHT = Matrix(((1, 0, 0), (0, 0, -1), (0, 1, 0)))
"""Takes the axes of glTF, +Y up and +Z to the front, to those of Blender."""


def noise(size, seed, stretch=(1, 1)):
    """Smooth noise from 0 to 1 that repeats, with `size` waves across."""
    across, down = max(size // stretch[0], 2), max(size // stretch[1], 2)
    grid = np.random.default_rng(seed).random((down, across))
    y, x = np.arange(SIDE) * down / SIDE, np.arange(SIDE) * across / SIDE
    row, column = np.floor(y).astype(int), np.floor(x).astype(int)
    ease = lambda share: share * share * (3.0 - 2.0 * share)
    v, u = ease(y - row)[:, None], ease(x - column)[None]
    at = lambda r, c: grid[np.ix_((row + r) % down, (column + c) % across)]
    return (at(0, 0) * (1 - u) + at(0, 1) * u) * (1 - v) + (at(1, 0) * (1 - u) + at(1, 1) * u) * v


def layered(size, seed, stretch=(1, 1)):
    return sum(noise(size * 2**octave, seed + octave, stretch) / 2 ** (octave + 1) for octave in range(4))


def mixed(first, second, share):
    return np.array(first) + (np.array(second) - np.array(first)) * share[..., None]


def steel():
    brushed = layered(16, SEED, (1, 16)) - 0.5
    spots = np.clip(layered(8, SEED + 9) * 2.2 - 1.1, 0.0, 1.0)
    return (
        mixed((0.62, 0.63, 0.65), (0.42, 0.42, 0.43), spots * 0.6),
        0.27 + 0.16 * brushed + 0.14 * spots,
        1.0,
        brushed * 0.3,
    )


def dark_metal():
    grain = layered(64, SEED + 1) - 0.5
    worn = np.clip(layered(12, SEED + 7) * 3.0 - 1.9, 0.0, 1.0)
    return mixed((0.075, 0.078, 0.085), (0.21, 0.21, 0.21), worn * 0.5), 0.42 + 0.12 * grain, 0.85, grain * 0.5


def polymer():
    grain = layered(96, SEED + 2) - 0.5
    return (
        mixed((0.062, 0.066, 0.058), (0.088, 0.092, 0.080), layered(6, SEED + 3)),
        0.62 + 0.2 * grain,
        0.0,
        grain * 1.4,
    )


def brass():
    spots = layered(10, SEED + 4)
    return (
        mixed((0.62, 0.45, 0.20), (0.33, 0.22, 0.10), np.clip(spots * 1.8 - 0.7, 0, 1)),
        0.33 + 0.25 * spots,
        1.0,
        spots * 0.4,
    )


def leather():
    pebbles = layered(56, SEED + 5) - 0.5
    broad = layered(6, SEED + 6)
    return mixed((0.055, 0.030, 0.018), (0.115, 0.062, 0.034), broad), 0.52 + 0.3 * pebbles, 0.0, pebbles * 2.2


def wood():
    bent = layered(4, SEED + 8, (1, 4)) * 0.9
    x = np.arange(SIDE)[None] / SIDE
    rings = 0.5 + 0.5 * np.sin((x * 9.0 + bent * 3.0) * 2.0 * np.pi)
    fibres = layered(96, SEED + 12, (1, 24))
    dark = np.clip(0.55 * rings**3 + 0.6 * (fibres - 0.35), 0.0, 1.0)
    grey = layered(3, SEED + 13)
    colour = mixed((0.25, 0.142, 0.070), (0.072, 0.036, 0.017), dark)
    return (
        mixed(colour, colour.mean(axis=2, keepdims=True) * np.array([1.05, 1.0, 0.92]), grey * 0.45),
        0.72 + 0.12 * fibres,
        0.0,
        (0.5 - dark) * 1.2,
    )


def webbing():
    y, x = np.mgrid[0:SIDE, 0:SIDE] / SIDE
    ribs = 0.5 + 0.5 * np.cos(x * 2 * np.pi * 24)
    threads = 0.5 + 0.5 * np.cos((y * 64 + np.floor(x * 24) * 0.5) * 2 * np.pi)
    height = ribs**0.5 * (0.7 + 0.3 * threads)
    return mixed((0.030, 0.032, 0.026), (0.085, 0.088, 0.070), height), 0.86 - 0.08 * height, 0.0, height * 5.0


def picture(name, values, is_colour):
    image = bpy.data.images.new(name, SIDE, SIDE, alpha=False, is_data=not is_colour)
    if is_colour:
        values = np.where(values < 0.0031308, values * 12.92, 1.055 * np.maximum(values, 1e-9) ** (1 / 2.4) - 0.055)
    values = np.clip(np.broadcast_to(values, (SIDE, SIDE, 3)), 0.0, 1.0)
    image.pixels.foreach_set(np.dstack([values, np.ones((SIDE, SIDE))]).astype(np.float32).ravel())
    image.file_format = "PNG"
    image.pack()
    return image


def material(make):
    """The material that `make` paints: its colours, roughness, metalness and height."""
    name = make.__name__
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    colours, rough, metal, height = make()
    slope = np.stack(
        [np.roll(height, 1, 1) - np.roll(height, -1, 1), np.roll(height, 1, 0) - np.roll(height, -1, 0)], -1
    )
    way = np.dstack([slope, np.ones((SIDE, SIDE))])
    way /= np.linalg.norm(way, axis=2, keepdims=True)
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    nodes, links = made.node_tree.nodes, made.node_tree.links
    shader = nodes["Principled BSDF"]
    finish = np.dstack([np.zeros((SIDE, SIDE)), rough, np.full((SIDE, SIDE), metal)])
    images = [picture(f"{name} {kind}", values, kind == "colour") for kind, values in
              (("colour", colours), ("finish", finish), ("relief", way * 0.5 + 0.5))]  # fmt: skip
    colour, look, relief = (nodes.new("ShaderNodeTexImage") for _ in range(3))
    colour.image, look.image, relief.image = images
    turned, parts = nodes.new("ShaderNodeNormalMap"), nodes.new("ShaderNodeSeparateColor")
    links.new(colour.outputs["Color"], shader.inputs["Base Color"])
    links.new(look.outputs["Color"], parts.inputs["Color"])
    links.new(parts.outputs["Green"], shader.inputs["Roughness"])
    links.new(parts.outputs["Blue"], shader.inputs["Metallic"])
    links.new(relief.outputs["Color"], turned.inputs["Color"])
    links.new(turned.outputs["Normal"], shader.inputs["Normal"])
    return made


class Thing:
    """A model in the making, in glTF's axes, and the empties that say where it is held."""

    def __init__(self):
        self.objects, self.random = [], np.random.default_rng(SEED)

    def add(self, mesh, look, size, name="part", bevel=0.0, along=1):
        """Adds a `bmesh` that shows its picture once every `size` metres, with the picture's height along the axis
        `along`."""
        if bevel > 0.0:
            sharp = [edge for edge in mesh.edges if edge.is_manifold and edge.calc_face_angle(0.0) > 0.6]
            bmesh.ops.bevel(mesh, geom=sharp, offset=bevel, segments=2, profile=0.6, affect="EDGES", clamp_overlap=True)
        bmesh.ops.recalc_face_normals(mesh, faces=mesh.faces)
        layer, shift = mesh.loops.layers.uv.new("UVMap"), self.random.random(2)
        others = [axis for axis in range(3) if axis != along]
        for face in mesh.faces:
            normal = [abs(value) for value in face.normal]
            across = others[0] if normal[others[1]] >= normal[others[0]] else others[1]
            up = along
            if normal[along] > max(normal[others[0]], normal[others[1]]):
                across, up = others
            for loop in face.loops:
                loop[layer].uv = (loop.vert.co[across] / size + shift[0], loop.vert.co[up] / size + shift[1])
            low = [np.floor(min(loop[layer].uv[axis] for loop in face.loops)) for axis in (0, 1)]
            for loop in face.loops:
                loop[layer].uv = (loop[layer].uv[0] - low[0], loop[layer].uv[1] - low[1])
        for vertex in mesh.verts:
            vertex.co = UPRIGHT @ vertex.co
        data = bpy.data.meshes.new(name)
        mesh.to_mesh(data)
        mesh.free()
        data.materials.append(material(look))
        made = bpy.data.objects.new(name, data)
        bpy.context.scene.collection.objects.link(made)
        for face in data.polygons:
            face.use_smooth = True
        self.objects.append(made)
        return made

    def box(self, middle, size, look, repeat=0.2, bevel=0.002, turn=None, along=1, taper=None):
        """A box; `taper` scales its end along an axis: the axis, the side and the scale of the other two."""
        mesh = bmesh.new()
        bmesh.ops.create_cube(mesh, size=1.0)
        for vertex in mesh.verts:
            if taper is not None and vertex.co[taper[0]] * taper[1] > 0:
                for axis, scale in zip([a for a in range(3) if a != taper[0]], taper[2]):
                    vertex.co[axis] *= scale
            vertex.co = Vector([value * length for value, length in zip(vertex.co, size)])
            vertex.co = (turn @ vertex.co if turn else vertex.co) + Vector(middle)
        return self.add(mesh, look, repeat, bevel=bevel, along=along)

    def rings(self, sections, look, repeat=0.2, sides=20, along=1, name="part", caps=True):
        """A shape through rings: for each the middle, the two half axes and optionally how square it is."""
        mesh, before = bmesh.new(), None
        for middle, first, second in sections:
            middle, first, second = (np.array(value, dtype=float) for value in (middle, first, second))
            angles = np.arange(sides) * 2.0 * np.pi / sides
            ring = [mesh.verts.new(middle + first * np.cos(angle) + second * np.sin(angle)) for angle in angles]
            if before:
                for index in range(sides):
                    after = (index + 1) % sides
                    mesh.faces.new((before[index], before[after], ring[after], ring[index]))
            elif caps:
                mesh.faces.new(ring[::-1])
            before = ring
        if caps:
            mesh.faces.new(before)
        return self.add(mesh, look, repeat, name=name, along=along)

    def tube(self, start, end, radius, look, repeat=0.2, sides=20, end_radius=None):
        start, end = np.array(start, dtype=float), np.array(end, dtype=float)
        way = (end - start) / np.linalg.norm(end - start)
        first = np.cross(way, [0.31, 0.95, 0.05] if abs(way[1]) < 0.9 else [1.0, 0.0, 0.0])
        first /= np.linalg.norm(first)
        second, last = np.cross(way, first), radius if end_radius is None else end_radius
        edge = min(0.0012, radius * 0.25, np.linalg.norm(end - start) * 0.3)
        sections = [
            (start, first * (radius - edge), second * (radius - edge)),
            (start + way * edge, first * radius, second * radius),
            (end - way * edge, first * last, second * last),
            (end, first * (last - edge), second * (last - edge)),
        ]
        return self.rings(sections, look, repeat, sides, along=int(np.abs(way).argmax()))

    def empty(self, name, place, out, up):
        """An empty whose +Z is `out` and whose +Y is `up`, in glTF's axes."""
        out, up = np.array(out, dtype=float), np.array(up, dtype=float)
        out /= np.linalg.norm(out)
        up -= out * (up @ out)
        up /= np.linalg.norm(up)
        turn = Matrix(np.stack([np.cross(up, out), up, out], axis=1))
        made = bpy.data.objects.new(name, None)
        made.matrix_world = (
            Matrix.Translation(UPRIGHT @ Vector(place)) @ (UPRIGHT @ turn @ UPRIGHT.transposed()).to_4x4()
        )
        made.empty_display_size = 0.04
        bpy.context.scene.collection.objects.link(made)
        self.objects.append(made)

    def raise_by(self, height):
        """Lifts everything by `height`."""
        for made in self.objects:
            made.matrix_world = Matrix.Translation((0.0, 0.0, height)) @ made.matrix_world

    def save(self, path):
        bpy.ops.object.select_all(action="DESELECT")
        for made in self.objects:
            made.select_set(True)
        bpy.ops.export_scene.gltf(filepath=str(path), use_selection=True, export_image_format="AUTO")


def blade_sections(length, widest, point, thickest):
    """How wide and thick a blade is on its way from the guard to its point."""
    for share in (0.0, 0.25, 0.5, 0.75, 0.88, 0.94, 0.975, 0.995):
        width = widest + (point - widest) * share
        if share > 0.86:
            width *= max(1.0 - ((share - 0.86) / 0.14) ** 1.7, 0.04)
        yield share * length, width / 2.0, thickest / 2.0 * (1.0 - 0.45 * share)


BELT = 0.150
"""How far from the middle of its grip a sword hangs from the belt, in metres."""
HANG = np.radians(50.0)
"""How far the point of a hanging sword is to the back, from straight down."""
TURNED = np.radians(11.0)
"""How far the grip of a hanging sword is turned away from the belly."""
ROLL = np.radians(100.0)
"""How far a hanging sword is rolled about its blade, from the edge ahead to the edge aside, so that the other hand
reaches the grip with a straight wrist."""


def hung(thing):
    """Hangs `thing`, whose blade is along +Y and whose edge is along -X, at the left hip."""
    blade = np.array([0.0, -np.cos(HANG), -np.sin(HANG)])
    edge = np.cos(ROLL) * np.array([0.0, -np.sin(HANG), np.cos(HANG)]) + np.sin(ROLL) * np.array([1.0, 0.0, 0.0])
    aside = np.array(Matrix.Rotation(TURNED, 3, "Y"))
    axes = np.stack([-edge, blade, np.cross(-edge, blade)]) @ aside.T
    out, up = axes[:, 0], axes[:, 1]
    thing.empty("on.left-hip", np.array([0.0, BELT, 0.0]) - out * 0.038, out, up)


BLADE = 0.62


def sword():
    thing = Thing()
    guard, length = 0.062, BLADE
    mesh, rows = bmesh.new(), []
    for up, wide, thick in blade_sections(length, 0.047, 0.030, 0.0056):
        groove = 0.35 if up < length * 0.62 else 1.0
        upper = [(-1, 0), (-0.86, 0.55), (-0.30, 1.0), (-0.16, groove), (0.16, groove), (0.30, 1.0), (0.86, 0.55)]
        outline = upper + [(-x, -z) for x, z in upper]
        rows.append([mesh.verts.new((x * wide, guard + up, z * thick)) for x, z in outline])
    for below, above in zip(rows, rows[1:]):
        for index in range(len(below)):
            after = (index + 1) % len(below)
            mesh.faces.new((below[index], below[after], above[after], above[index]))
    mesh.faces.new(rows[0])
    mesh.faces.new(rows[-1])
    blade = thing.add(mesh, steel, 0.36, "blade")
    blade.data.polygons.foreach_set("use_smooth", [False] * len(blade.data.polygons))

    bars = []
    for share in np.linspace(-1.0, 1.0, 13):
        flare = 0.0055 + 0.0035 * abs(share) ** 3
        bars.append(((share * 0.076, guard - 0.006 + 0.012 * share**2, 0.0), (0, flare, 0), (0, 0, flare * 1.15)))
    ends = [
        (np.array(m) + [np.sign(m[0]) * 0.002, 0, 0], np.array(a) * 0.6, np.array(b) * 0.6)
        for m, a, b in (bars[0], bars[-1])
    ]
    thing.rings([ends[0], *bars, ends[1]], steel, 0.2, 16, along=0)
    thing.box((0.0, guard - 0.004, 0.0), (0.030, 0.014, 0.021), steel, bevel=0.003)

    turns, grip = 9, []
    for step in range(turns * 8 + 1):
        up = -0.052 + 0.106 * step / (turns * 8)
        swell = 1.0 + 0.10 * np.sin((up + 0.052) / 0.106 * np.pi)
        ridge = 0.0009 * abs(np.sin(np.pi * step / 8.0)) ** 0.5
        grip.append(((0, up, 0), (0.0158 * swell + ridge, 0, 0), (0, 0, 0.0122 * swell + ridge)))
    thing.rings(grip, leather, 0.12, 24)
    for up, size in ((-0.054, 0.0165), (0.0545, 0.0165)):
        thing.rings(
            [
                ((0, up - 0.003, 0), (size, 0, 0), (0, 0, size * 0.8)),
                ((0, up + 0.003, 0), (size, 0, 0), (0, 0, size * 0.8)),
            ],
            brass,
            0.1,
        )
    half = [(-0.0125, 0.011), (-0.0115, 0.0135), (-0.0085, 0.022), (-0.0040, 0.0250)]
    profile = half + [(-z, r) for z, r in reversed(half)]
    wheel = [((0, -0.080, z), (r, 0, 0), (0, r, 0)) for z, r in profile]
    thing.rings(wheel, steel, 0.15, 32, along=1)
    thing.empty("grip.right.handle", (0.0, -0.004, -0.0135), (0, 0, 1), (-1.0, -0.22, 0))
    thing.empty("grip.left.handle", (0.0, -0.004, -0.0135), (0, 0, 1), (1.0, -0.22, 0))
    thing.empty("point", (0.0, guard + length, 0.0), (0, 0, 1), (0, 1, 0))
    hung(thing)
    return thing


def scabbard():
    thing = Thing()
    guard, length = 0.066, BLADE + 0.015
    shell = []
    for up, wide, _ in blade_sections(length, 0.058, 0.042, 0.0):
        shell.append(((0, guard + up, 0), (max(wide, 0.004), 0, 0), (0, 0, 0.0082 if wide > 0.006 else 0.003)))
    thing.rings(shell, leather, 0.22, 28)
    for low, high, spare in ((0.0, 0.050, 0.0014), (0.165, 0.185, 0.0012)):
        rows = [row for row in blade_sections(length, 0.058, 0.042, 0.0)]
        width = lambda up: np.interp(up, [row[0] for row in rows], [row[1] for row in rows])
        thing.rings(
            [
                ((0, guard + up, 0), (width(up) + spare, 0, 0), (0, 0, 0.0082 + spare))
                for up in (low, low + 0.002, high - 0.002, high)
            ],
            brass,
            0.12,
            28,
        )
    tip = [row for row in np.linspace(length * 0.84, length * 0.995, 7)]
    thing.rings(
        [
            (
                (0, guard + up, 0),
                (max(width(up), 0.004) + 0.0013, 0, 0),
                (0, 0, (0.0082 if up < length * 0.97 else 0.004) + 0.0013),
            )
            for up in tip
        ],
        brass,
        0.12,
        28,
    )
    hung(thing)
    thing.empty("grip.left.handle", (0.0, 0.092, 0.0105), (0, 0, -1), (1.0, 0.25, 0))
    return thing


def turned_x(degrees):
    return Matrix.Rotation(np.radians(degrees), 3, "X")


PISTOL_HANGS = np.radians(12.0)
"""How far the muzzle of a pistol in its holster is to the back, from straight down."""


DROP = 0.075
"""How far under the belt it hangs, so that the hand reaches it without folding the arm, in metres."""


def holstered(thing):
    """Hangs `thing`, whose barrel is along +Z and whose sight is up along +Y, at the right hip."""
    barrel = np.array([0.0, -np.cos(PISTOL_HANGS), -np.sin(PISTOL_HANGS)])
    sight = np.array([0.0, -np.sin(PISTOL_HANGS), np.cos(PISTOL_HANGS)])
    axes = np.stack([np.cross(sight, barrel), sight, barrel])
    thing.empty("on.right-hip", np.array([0.034, 0.010, 0.020 - DROP]), axes[:, 0] * -1.0, axes[:, 1])


def pistol():
    thing = Thing()
    dark, soft = dark_metal, polymer
    thing.box((0, 0.0305, 0.014), (0.0255, 0.0290, 0.190), dark, 0.2, 0.0035, along=2)
    for step in range(6):
        for side in (-1, 1):
            thing.box((side * 0.0128, 0.0310, -0.074 + step * 0.0056), (0.0016, 0.0220, 0.0026), dark, 0.2, 0.0005)
    thing.box((0.0128, 0.0370, 0.022), (0.0012, 0.0110, 0.0300), steel, 0.2, 0.0004, along=2)
    thing.box((0, 0.0070, 0.014), (0.0235, 0.0190, 0.182), soft, 0.12, 0.0035, along=2)
    thing.box((0, -0.0030, 0.075), (0.0200, 0.0050, 0.052), soft, 0.12, 0.0015, along=2)
    thing.box((0, 0.0030, -0.078), (0.0230, 0.0120, 0.030), soft, 0.12, 0.004, along=2)
    thing.tube((0, 0.0290, 0.100), (0, 0.0290, 0.1130), 0.0072, steel)
    thing.tube((0, 0.0290, 0.1110), (0, 0.0290, 0.1134), 0.0046, polymer)
    thing.box((0, 0.0475, -0.070), (0.0200, 0.0065, 0.0090), dark, 0.2, 0.0010)
    thing.box((0, 0.0470, 0.100), (0.0042, 0.0062, 0.0080), dark, 0.2, 0.0008)
    lean = turned_x(17)
    thing.box((0, -0.0440, -0.0545), (0.0270, 0.1060, 0.0430), soft, 0.12, 0.0105, lean, taper=(1, -1, (1.04, 0.98)))
    thing.box((0, -0.0975, -0.0705), (0.0285, 0.0085, 0.0500), dark, 0.12, 0.0025, lean)
    for side in (-1, 1):
        thing.box((side * 0.0132, -0.0480, -0.0560), (0.0020, 0.0620, 0.0300), soft, 0.05, 0.0008, lean)
    guard = [
        (0.0, 0.0000, 0.0420),
        (0.0, -0.0220, 0.0390),
        (0.0, -0.0275, 0.0250),
        (0.0, -0.0275, -0.0060),
        (0.0, -0.0200, -0.0250),
    ]
    for start, end in zip(guard, guard[1:]):
        thing.tube(start, end, 0.0034, soft, sides=10)
    thing.box((0, -0.0110, 0.0060), (0.0060, 0.0230, 0.0055), dark, 0.1, 0.0015, turned_x(-14))

    thing.empty("grip.right.trigger", (-0.018, -0.050, -0.068), (0.990, 0.000, -0.139), (0.129, 0.375, 0.918))
    thing.empty("grip.left.handle", (0.037, -0.055, -0.030), (-0.940, 0.000, -0.342), (-0.321, 0.342, 0.883))
    around = thing.box((0.0030, -0.0530, -0.0420), (0.0620, 0.0720, 0.0760), soft, 0.12, 0.018, lean)
    around.name = "around.left"
    thing.empty("muzzle", (0.0, 0.0290, 0.1140), (0, 0, 1), (0, 1, 0))
    holstered(thing)
    return thing


def holster():
    thing = Thing()
    rows = []
    for z, low, high, wide in (
        (-0.026, -0.016, 0.0505, 0.0195),
        (-0.020, -0.017, 0.0515, 0.0200),
        (0.010, -0.017, 0.0515, 0.0195),
        (0.050, -0.013, 0.0515, 0.0190),
        (0.095, -0.006, 0.0515, 0.0180),
        (0.118, -0.002, 0.0510, 0.0170),
        (0.124, 0.004, 0.0460, 0.0120),
    ):
        rows.append(((0.0, (low + high) / 2.0, z), (wide, 0.0, 0.0), (0.0, (high - low) / 2.0, 0.0)))
    thing.rings(rows, leather, 0.12, 28, along=2)
    thing.box((0.0215, 0.0180, 0.0060), (0.0060, 0.0560, 0.0780), leather, 0.12, 0.002, along=2)
    thing.box((0.0250, 0.0160, -0.0420), (0.0050, 0.0460, 0.1500), leather, 0.12, 0.002, along=2)
    thing.box((0.0290, 0.0160, -0.1080), (0.0060, 0.0500, 0.0420), leather, 0.12, 0.002, along=2)
    for z in (-0.016, 0.028):
        thing.tube((-0.0180, 0.0180, z), (-0.0215, 0.0180, z), 0.0052, brass, 0.05, 14)
    thing.box((-0.0040, 0.0540, -0.0130), (0.0300, 0.0050, 0.0240), leather, 0.12, 0.0015, along=2)
    holstered(thing)
    return thing


def rifle():
    thing = Thing()
    dark, soft = dark_metal, polymer
    thing.box((0, 0.045, 0.045), (0.036, 0.052, 0.215), dark, 0.25, 0.004, along=2)
    thing.box((0, 0.014, 0.020), (0.032, 0.022, 0.165), dark, 0.25, 0.003, along=2)
    thing.box((0, 0.074, 0.105), (0.021, 0.008, 0.335), dark, 0.25, 0.0012, along=2)
    for step in range(16):
        thing.box((0, 0.0800, -0.050 + step * 0.0207), (0.0212, 0.0052, 0.0105), dark, 0.25, 0.0008, along=2)
    for z, high, wide in ((0.165, 0.060, 0.047), (0.255, 0.057, 0.045), (0.345, 0.052, 0.042)):
        thing.box((0, 0.043, z + 0.032), (wide, high, 0.086), soft, 0.2, 0.009, along=2)
    for z in (0.180, 0.215, 0.250, 0.285, 0.320, 0.355):
        for side in (-1, 1):
            thing.box((side * 0.0222, 0.044, z), (0.004, 0.018, 0.018), dark, 0.2, 0.002, along=2)
    thing.tube((0, 0.045, 0.37), (0, 0.045, 0.545), 0.0088, dark)
    thing.tube((0, 0.045, 0.395), (0, 0.045, 0.415), 0.0135, dark)
    thing.tube((0, 0.045, 0.535), (0, 0.045, 0.600), 0.0128, dark)
    for z in (0.548, 0.562, 0.576):
        thing.tube((0, 0.045, z), (0, 0.045, z + 0.005), 0.0140, dark)

    thing.box((0, -0.040, -0.054), (0.027, 0.117, 0.036), soft, 0.12, 0.0115, turned_x(17), taper=(1, -1, (1.06, 0.92)))
    thing.box((0, -0.004, -0.030), (0.030, 0.026, 0.050), soft, 0.12, 0.006)
    guard = [
        (0.0, 0.004, 0.036),
        (0.0, -0.020, 0.032),
        (0.0, -0.026, 0.014),
        (0.0, -0.026, -0.012),
        (0.0, -0.018, -0.028),
    ]
    for start, end in zip(guard, guard[1:]):
        thing.tube(start, end, 0.0032, dark, sides=10)
    thing.box((0, -0.010, 0.004), (0.006, 0.024, 0.006), dark, 0.1, 0.0015, turned_x(-14))
    thing.box((0, -0.058, 0.078), (0.024, 0.135, 0.058), dark, 0.18, 0.004, turned_x(-9), taper=(1, -1, (1.0, 0.94)))
    thing.box((0, -0.126, 0.090), (0.028, 0.012, 0.062), soft, 0.18, 0.003, turned_x(-9))

    thing.tube((0, 0.040, -0.062), (0, 0.040, -0.285), 0.0150, dark)
    thing.box((0, 0.034, -0.225), (0.036, 0.062, 0.150), soft, 0.2, 0.010, taper=(2, -1, (1.0, 1.35)), along=2)
    thing.box((0, 0.018, -0.303), (0.037, 0.118, 0.022), soft, 0.2, 0.008)
    thing.box((0, 0.018, -0.3175), (0.034, 0.112, 0.011), soft, 0.05, 0.004)
    thing.box((0, 0.062, -0.225), (0.030, 0.018, 0.115), soft, 0.2, 0.007, along=2)

    thing.box((0, 0.102, 0.005), (0.024, 0.036, 0.046), dark, 0.2, 0.003)
    thing.tube((0, 0.135, -0.037), (0, 0.135, 0.045), 0.0185, dark, sides=28)
    thing.tube((0, 0.135, -0.045), (0, 0.135, -0.035), 0.0200, dark, sides=28)
    thing.tube((0, 0.135, 0.043), (0, 0.135, 0.055), 0.0205, dark, sides=28)
    thing.box((0.0195, 0.052, 0.050), (0.004, 0.017, 0.055), dark, 0.2, 0.001)
    thing.tube((0.020, 0.040, -0.024), (-0.020, 0.040, -0.024), 0.0050, dark, sides=14)

    thing.empty("grip.right.trigger", (-0.010, -0.063, -0.072), (0.809, 0.0, 0.588), (-0.552, 0.342, 0.76))
    aside, ahead = np.radians((15.0, 60.0))
    thing.empty("grip.left.handle", (0.004, 0.0165, 0.205), (-np.sin(aside), np.cos(aside), 0.0),
                (-np.cos(ahead) * np.cos(aside), -np.cos(ahead) * np.sin(aside), np.sin(ahead)))  # fmt: skip
    thing.empty("on.right-shoulder", (-0.030, -0.072, -0.323), (-0.2901, -0.2224, 0.9308), (0.1310, 0.9543, 0.2688))
    thing.empty("on.back", (0.045, 0.080, 0.152), (-1.0, 0.0, 0.0), (0.0, -0.8466, -0.5322))
    thing.empty("muzzle", (0.0, 0.045, 0.602), (0, 0, 1), (0, 1, 0))
    return thing


CRATE = (0.40, 0.300, 0.31)


def crate():
    thing = Thing()
    wide, high, deep = CRATE
    board, gap = 0.013, 0.003
    for side in (-1, 1):
        for row in range(3):
            tall = (high - 0.026) / 3.0
            up = 0.026 + tall * (row + 0.5) - high / 2.0
            thing.box(
                (0, up, side * (deep - board) / 2.0), (wide - 0.004, tall - gap, board), wood, 0.45, 0.0016, along=0
            )
            thing.box(
                (side * (wide - board) / 2.0, up, 0),
                (board, tall - gap, deep - 2 * board - 0.001),
                wood,
                0.45,
                0.0016,
                along=2,
            )
        for end in (-1, 1):
            thing.box(
                (end * (wide / 2.0 - 0.026), 0.013, side * (deep / 2.0 + 0.0055)),
                (0.044, high - 0.026, 0.011),
                wood,
                0.45,
                0.0018,
            )
        thing.box(
            (side * (wide / 2.0 - 0.055), -high / 2.0 + 0.007, 0), (0.050, 0.014, deep), wood, 0.45, 0.002, along=2
        )
    slats = 4
    for index in range(slats):
        z = (index + 0.5) / slats * deep - deep / 2.0
        thing.box((0, high / 2.0 + 0.0065, z), (wide + 0.012, 0.013, deep / slats - gap), wood, 0.45, 0.0018, along=0)
        thing.box((0, -high / 2.0 + 0.020, z), (wide - 0.006, 0.012, deep / slats - gap), wood, 0.45, 0.001, along=0)
    for x in (-1, 1):
        for z in (-1, 1):
            for up in (-0.092, 0.0, 0.092):
                thing.tube(
                    (x * (wide / 2 - 0.026), up, z * (deep / 2 + 0.010)),
                    (x * (wide / 2 - 0.026), up, z * (deep / 2 + 0.0125)),
                    0.0042,
                    dark_metal,
                    sides=10,
                )
    for hand, side in (("right", -1), ("left", 1)):
        thing.empty(f"grip.{hand}.flat", (side * wide / 2.0, 0.045, 0.015), (-side, 0.0, 0.0), (0.0, -0.62, 0.78))
    thing.empty("on.belly", (0.0, 0.0, -deep / 2.0 - 0.011), (0, 0, 1), (0, 1, 0))
    thing.raise_by(high / 2.0)
    return thing


def round_shape(thing, profile, look, repeat=0.3):
    """Adds what is round about +Y: `profile` has the radius at each height."""
    thing.rings([((0, up, 0), (0, 0, radius), (radius, 0, 0)) for radius, up in profile], look, repeat, 48)


def stand():
    """A small round table for what is worn on the wrist."""
    thing = Thing()
    foot = [(0.146, 0.000), (0.150, 0.004), (0.150, 0.012), (0.060, 0.022), (0.024, 0.034), (0.014, 0.060)]
    neck = [(0.014, 0.740), (0.024, 0.768), (0.090, 0.780), (0.090, 0.783)]
    round_shape(thing, foot + neck, dark_metal)
    round_shape(thing, [(0.146, 0.783), (0.150, 0.787), (0.150, 0.797), (0.147, 0.800)], wood, 0.45)
    thing.empty("top", (0.0, 0.800, 0.0), (0, 0, 1), (0, 1, 0))
    return thing


def stool():
    """A stool for what is worn on the back."""
    thing = Thing()
    wide, deep, high = 0.40, 0.34, 0.58
    for x in (-1, 1):
        for z in (-1, 1):
            thing.box((x * (wide / 2 - 0.030), (high - 0.03) / 2, z * (deep / 2 - 0.030)), (0.034, high - 0.03, 0.034),
                      wood, 0.45, 0.003, along=1)  # fmt: skip
        thing.box((x * (wide / 2 - 0.030), high - 0.065, 0), (0.018, 0.050, deep - 0.094), wood, 0.45, 0.002, along=2)
        thing.box((0, high - 0.065, x * (deep / 2 - 0.030)), (wide - 0.094, 0.050, 0.018), wood, 0.45, 0.002, along=0)
        thing.box((x * (wide / 2 - 0.030), 0.140, 0), (0.016, 0.026, deep - 0.094), wood, 0.45, 0.002, along=2)
    thing.box((0, 0.140, 0), (wide - 0.076, 0.026, 0.016), wood, 0.45, 0.002, along=0)
    for index in range(4):
        slat = deep / 4
        thing.box((0, high - 0.011, (index + 0.5) * slat - deep / 2), (wide, 0.022, slat - 0.003), wood, 0.45, 0.004,
                  along=0)  # fmt: skip
    thing.empty("top", (0.0, high, 0.0), (0, 0, 1), (0, 1, 0))
    return thing


THINGS = (sword, scabbard, pistol, holster, rifle, crate, stand, stool)


def main():
    folder = Path(sys.argv[1]).resolve()
    folder.mkdir(parents=True, exist_ok=True)
    wanted = sys.argv[2:]
    for make in THINGS:
        if not wanted or make.__name__ in wanted:
            bpy.ops.wm.read_factory_settings(use_empty=True)
            make().save(folder / f"{make.__name__}.glb")


main()
