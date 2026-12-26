"""Models a pair of leather gloves in the template, as an example of a garment for the creator's characters.

Run with the `bpy` module of Blender 4.2, then turn the model into a garment:
    python examples/gloves.py gloves.glb
    python creator_kit.py garment gloves.glb --out ../../data/creator/clothes/gloves.mdca --picture-size 512
"""

import sys
from pathlib import Path

import bpy
import numpy as np

import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

TEMPLATE = Path(__file__).resolve().parents[1] / "template" / "mannequin.blend"
CUFF = 0.062
"""How far up the forearm the gloves go from the wrist, in metres."""
THICKNESS = 0.0013
FLARE = 0.0022
"""How much further off the skin the hem is than the hand."""
HEM = 0.0010
FOLD = 0.006
LONGEST_EDGE = 0.008
SIDE = 1024
FINGER_RADIUS = 0.009
SEAM = 0.0011
STITCH = 0.0024
SEED = 5


def smoothstep(low, high, value):
    share = np.clip((np.asarray(value, dtype=float) - low) / (high - low), 0.0, 1.0)
    return share * share * (3.0 - 2.0 * share)


def unit(vectors):
    return vectors / np.maximum(np.linalg.norm(vectors, axis=-1, keepdims=True), 1e-12)


class Hand:
    """Where the parts of a hand are, in the scene's axes."""

    def __init__(self, rig, side):
        self.side = side
        head = lambda bone: np.array(rig.matrix_world @ rig.data.bones[f"{bone}.{side}"].head_local)
        self.wrist = head("wrist")
        self.up_arm = unit(head("lowerarm02") - self.wrist)
        self.knuckles = [head(f"finger{finger}-1") for finger in range(2, 6)]
        across = self.knuckles[3] - self.knuckles[0]
        back = unit(np.cross(across, self.knuckles[1] - self.wrist))
        self.back = back if back[2] > 0 else -back
        thumb = unit(head("finger1-3") - head("finger1-2"))
        self.thumb_back = unit(
            np.cross(np.cross(thumb, self.back), thumb) * 0.35
            + np.cross(thumb, self.knuckles[0] - head("finger1-2")) * (1.0 if side == "L" else -1.0) * 10.0
        )

    def along(self, points):
        """How far up the forearm from the wrist points are."""
        return (points - self.wrist) @ self.up_arm


def shares_of(mannequin, begins, side):
    """How much the bones whose names begin so move each vertex."""
    groups = {
        group.index for group in mannequin.vertex_groups if group.name.startswith(begins) and group.name.endswith(side)
    }
    return np.array(
        [sum(held.weight for held in vertex.groups if held.group in groups) for vertex in mannequin.data.vertices]
    )


def hand_mesh(mannequin, hand):
    """The skin of a hand and some of its forearm, cut straight at the cuff."""
    shares = shares_of(mannequin, ("wrist", "metacarpal", "finger", "lowerarm"), f".{hand.side}")
    mesh = bmesh.new()
    mesh.from_mesh(mannequin.data)
    mesh.verts.ensure_lookup_table()
    bmesh.ops.delete(mesh, geom=[mesh.verts[at] for at in np.flatnonzero(shares < 0.6)], context="VERTS")
    hem = hand.wrist + hand.up_arm * CUFF
    parts = mesh.verts[:] + mesh.edges[:] + mesh.faces[:]
    bmesh.ops.bisect_plane(mesh, geom=parts, plane_co=hem, plane_no=hand.up_arm, clear_outer=True)
    for _ in range(2):
        long = [edge for edge in mesh.edges if edge.calc_length() > LONGEST_EDGE]
        bmesh.ops.subdivide_edges(mesh, edges=long, cuts=1, use_grid_fill=True)
    bmesh.ops.triangulate(mesh, faces=mesh.faces, quad_method="BEAUTY", ngon_method="BEAUTY")
    return mesh


def tailored(mesh, skin, hand):
    """Moves the skin out to where leather lies, without nails and creases, and folds the hem in."""
    spots = mesh.verts[:]
    hem = {vertex for edge in mesh.edges if edge.is_boundary for vertex in edge.verts}
    inner = [vertex for vertex in spots if vertex not in hem]
    for _ in range(8):
        bmesh.ops.smooth_vert(mesh, verts=inner, factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)
        places = np.array([vertex.co for vertex in spots])
        far = THICKNESS + FLARE * smoothstep(0.015, CUFF, hand.along(places))
        for vertex, least in zip(spots, far):
            place, normal, _, _ = skin.find_nearest(vertex.co)
            height = (vertex.co - place).dot(normal)
            if height < least or vertex in hem:
                vertex.co += normal * (least - height)
    into = -Vector(hand.up_arm)
    middle = Vector(hand.wrist + hand.up_arm * CUFF)
    rim = [edge for edge in mesh.edges if edge.is_boundary]
    for out, along in ((-HEM, 0.0), (-HEM * 1.3, FOLD)):
        grown = bmesh.ops.extrude_edge_only(mesh, edges=rim)["geom"]
        for vertex in (part for part in grown if isinstance(part, bmesh.types.BMVert)):
            away = vertex.co - middle
            away -= into * away.dot(into)
            vertex.co += away.normalized() * out + into * along
        rim = [part for part in grown if isinstance(part, bmesh.types.BMEdge) and part.is_boundary]
    bmesh.ops.recalc_face_normals(mesh, faces=mesh.faces)


def unwrap(gloves):
    bpy.ops.object.select_all(action="DESELECT")
    gloves.select_set(True)
    bpy.context.view_layer.objects.active = gloves
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=1.25, island_margin=0.008)
    bpy.ops.object.mode_set(mode="OBJECT")


def on_texels(uvs, triangles, values):
    """`values` of the corners of triangles on every texel they cover, and which texels that are."""
    image, covered = np.zeros((SIDE, SIDE, values.shape[-1])), np.zeros((SIDE, SIDE), dtype=bool)
    for corners, own in zip(uvs[triangles] * SIDE - 0.5, values[triangles]):
        low = np.maximum(np.floor(corners.min(axis=0)).astype(int) - 1, 0)
        high = np.minimum(np.ceil(corners.max(axis=0)).astype(int) + 2, SIDE)
        x, y = np.meshgrid(np.arange(low[0], high[0]), np.arange(low[1], high[1]))
        (ax, ay), (bx, by), (cx, cy) = corners
        area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
        if abs(area) < 1e-9:
            continue
        second = ((x - ax) * (cy - ay) - (cx - ax) * (y - ay)) / area
        third = ((bx - ax) * (y - ay) - (x - ax) * (by - ay)) / area
        inside = np.minimum(np.minimum(second, third), 1.0 - second - third) >= -0.05
        shares = np.stack([1.0 - second - third, second, third], axis=-1)[inside]
        image[y[inside], x[inside]] = shares @ own
        covered[y[inside], x[inside]] = True
    return image, covered


def pebbles(places, size, numbers):
    """The grain of leather at `places` in space: 0 in the creases between its pebbles, 1 on top of them."""
    cells = np.floor(places / size).astype(int)
    first, second = np.full(len(places), 9.0), np.full(len(places), 9.0)
    for step in np.ndindex(3, 3, 3):
        cell = cells + np.array(step) - 1
        spot = numbers[(cell[:, 0] * 73 + cell[:, 1] * 179 + cell[:, 2] * 283) % len(numbers)]
        away = np.linalg.norm((cell + spot) * size - places, axis=1) / size
        second = np.minimum(second, np.maximum(first, away))
        first = np.minimum(first, away)
    return smoothstep(0.02, 0.35, second - first)


def leather(places, normals, on_finger, on_thumb, hand):
    """The height of the leather in metres and how much of each place is seam and stitch."""
    back = unit(hand.back + (hand.thumb_back - hand.back) * on_thumb[:, None])
    facing = (normals * back).sum(axis=1)
    level = 0.42 * smoothstep(0.35, 0.8, on_finger)
    side = np.abs(np.abs(facing) - level) * FINGER_RADIUS
    up = hand.along(places)
    side = np.where(up > CUFF - 0.004, 1.0, side)
    hem = np.abs(up - (CUFF - 0.006))
    ridges = np.full(len(places), 1.0)
    for first, second in zip(hand.knuckles, hand.knuckles[1:]):
        start = (first + second) / 2.0
        way = unit(hand.wrist + (start - hand.wrist) * 0.35 - start)
        off = places - start
        far = off @ way
        away = np.linalg.norm(off - far[:, None] * way - hand.back * (off @ hand.back)[:, None], axis=1)
        ridges = np.minimum(ridges, np.where((far > 0.012) & (far < 0.055) & (facing > 0.3), away, 1.0))
    seam = np.exp(-((side / SEAM) ** 2))
    ridge = np.exp(-((ridges / 0.0013) ** 2))
    dashes = 0.5 + 0.5 * np.cos(2.0 * np.pi * (places @ hand.up_arm) / STITCH)
    around = 0.5 + 0.5 * np.cos(2.0 * np.pi * (places @ unit(np.cross(hand.up_arm, hand.back))) / STITCH)
    stitch = np.exp(-((hem / 0.0005) ** 2)) * smoothstep(0.3, 0.6, around)
    stitch = np.maximum(stitch, np.exp(-((np.abs(side - 0.0019) / 0.0004) ** 2)) * smoothstep(0.35, 0.6, dashes))
    wrist = np.exp(-(((up - 0.004) / 0.012) ** 2)) * smoothstep(0.1, 0.6, -facing)
    gathers = np.sin(up * 2.0 * np.pi / 0.0042 + 1.5 * np.sin(places[:, 0] * 260.0)) * wrist
    height = -0.0006 * seam + 0.0009 * ridge + 0.00025 * stitch + 0.0004 * gathers
    return height, seam, stitch, ridge


def spread(image, covered, steps):
    """Fills texels beside covered ones with their neighbours' colour."""
    image, covered = image.copy(), covered.copy()
    for _ in range(steps):
        total, count = np.zeros_like(image), np.zeros(covered.shape)
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            total += np.roll(image * covered[..., None], step, axis)
            count += np.roll(covered, step, axis)
        new = ~covered & (count > 0)
        image[new] = total[new] / count[new][:, None]
        covered |= new
    return image


def picture(name, values, is_colour):
    image = bpy.data.images.new(name, SIDE, SIDE, alpha=False, is_data=not is_colour)
    image.pixels.foreach_set(np.dstack([values, np.ones((SIDE, SIDE))]).astype(np.float32).ravel())
    image.file_format = "PNG"
    image.pack()
    return image


def painted(gloves, hands, mannequin):
    """Paints the leather onto the gloves, from where every texel is on the hand."""
    mesh = gloves.data
    mesh.calc_loop_triangles()
    triangles = np.array([triangle.loops for triangle in mesh.loop_triangles])
    uvs = np.array([loop.uv for loop in mesh.uv_layers.active.data])
    spots = np.array([loop.vertex_index for loop in mesh.loops])
    places = np.array([vertex.co for vertex in mesh.vertices])
    normals = np.array([vertex.normal for vertex in mesh.vertices])
    skin = np.array([vertex.co for vertex in mannequin.data.vertices])
    on_finger = sum(shares_of(mannequin, ("finger",), side) for side in (".L", ".R"))
    on_thumb = sum(shares_of(mannequin, ("finger1",), side) for side in (".L", ".R"))
    near = np.array([np.linalg.norm(skin - place, axis=1).argmin() for place in places])
    held = np.concatenate([places, normals, on_finger[near, None], on_thumb[near, None]], axis=1)[spots]
    texels, covered = on_texels(uvs, triangles, held)
    flat = texels[covered]
    height, seam, stitch, ridge = (np.zeros(len(flat)) for _ in range(4))
    for hand in hands:
        own = flat[:, 0] > 0 if hand.side == "L" else flat[:, 0] <= 0
        found = leather(flat[own, :3], unit(flat[own, 3:6]), flat[own, 6], flat[own, 7], hand)
        for target, values in zip((height, seam, stitch, ridge), found):
            target[own] = values
    numbers = np.random.default_rng(SEED).random((4093, 3))
    fine, coarse = pebbles(flat[:, :3], 0.0011, numbers), pebbles(flat[:, :3], 0.011, numbers)
    height = height + 0.00007 * fine * (1.0 - stitch)

    relief = np.zeros((SIDE, SIDE, 1))
    relief[covered, 0] = height
    relief = spread(relief, covered, 3)[..., 0]
    corners = held[triangles][:, :, :3]
    sizes = np.linalg.norm(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]), axis=1).sum()
    flat_corners = uvs[triangles] * SIDE
    first, second = flat_corners[:, 1] - flat_corners[:, 0], flat_corners[:, 2] - flat_corners[:, 0]
    texel = np.sqrt(sizes / np.abs(first[:, 0] * second[:, 1] - first[:, 1] * second[:, 0]).sum())
    slope = np.stack([np.gradient(relief, axis=1), np.gradient(relief, axis=0)], axis=-1) / texel
    way = unit(np.dstack([-slope, np.ones((SIDE, SIDE))]))

    shade = 0.82 + 0.012 * coarse - 0.05 * (1.0 - fine) - 0.24 * seam + 0.05 * ridge
    colour = np.clip(shade, 0.0, 1.0)[:, None] * np.array([1.0, 0.985, 0.965])
    colour = colour + (np.array([0.62, 0.60, 0.57]) - colour) * stitch[:, None]
    rough = np.clip(0.44 + 0.10 * (1.0 - fine) + 0.15 * seam + 0.2 * stitch - 0.05 * ridge, 0.0, 1.0)
    pictures = []
    for name, values, is_colour in (("Colour", colour, True), ("Roughness", rough[:, None].repeat(3, 1), False)):
        image = np.zeros((SIDE, SIDE, 3))
        image[covered] = values
        pictures.append(picture(f"Glove {name}", spread(image, covered, 6), is_colour))
    pictures.append(picture("Glove Relief", spread(way * 0.5 + 0.5, covered, 4), False))
    return pictures


def dressed(gloves, pictures):
    material = bpy.data.materials.new("Leather")
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = nodes["Principled BSDF"]
    colour, rough, relief = (nodes.new("ShaderNodeTexImage") for _ in range(3))
    colour.image, rough.image, relief.image = pictures
    turned = nodes.new("ShaderNodeNormalMap")
    links.new(colour.outputs["Color"], shader.inputs["Base Color"])
    links.new(rough.outputs["Color"], shader.inputs["Roughness"])
    links.new(relief.outputs["Color"], turned.inputs["Color"])
    links.new(turned.outputs["Normal"], shader.inputs["Normal"])
    gloves.data.materials.clear()
    gloves.data.materials.append(material)


def main():
    bpy.ops.wm.open_mainfile(filepath=str(TEMPLATE))
    mannequin, rig = bpy.data.objects["Mannequin"], next(o for o in bpy.data.objects if o.type == "ARMATURE")
    skin = BVHTree.FromObject(mannequin, bpy.context.evaluated_depsgraph_get())
    hands = [Hand(rig, side) for side in "LR"]
    both = bmesh.new()
    for hand in hands:
        mesh = hand_mesh(mannequin, hand)
        tailored(mesh, skin, hand)
        single = bpy.data.meshes.new("hand")
        mesh.to_mesh(single)
        both.from_mesh(single)
    data = bpy.data.meshes.new("Gloves")
    both.to_mesh(data)
    gloves = bpy.data.objects.new("Gloves", data)
    bpy.data.collections["Garment"].objects.link(gloves)
    bpy.ops.object.select_all(action="DESELECT")
    unwrap(gloves)
    bpy.ops.object.shade_smooth()
    dressed(gloves, painted(gloves, hands, mannequin))
    bpy.ops.export_scene.gltf(
        filepath=str(Path(sys.argv[-1]).resolve()), use_selection=True, export_apply=True, export_image_format="AUTO"
    )


main()
