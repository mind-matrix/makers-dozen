"""Writes the creator's wardrobe: `garments/<name>.mdca` with its textures, from outfits `import_makehuman.py` bound to
the body.

    python ../makehuman_import/import_makehuman.py --data <makehuman data> --wardrobe <outfits> \
        --anny ../../data/anny/anny.mdanny --texture-size 2048 clothes/male_casualsuit06 ...
    python export_garments.py --anny ../../data/anny/anny.mdanny --body ../../data/creator/body.mdca \
        --motion ../../data/creator/motion.mdca --outfits <outfits> --out ../../data/creator

An outfit is one mesh of several connected parts; each garment takes some of them, so tops, bottoms and shoes combine
freely. A garment's vertices follow three cage vertices each, and its skin weights are theirs. `drape.py` cuts the
clothes looser than the outfits and lets them hang. The export finds the skin each garment covers by looking out from
the skin.
"""

import argparse
import dataclasses
import pathlib

import cv2
import numpy as np
import trimesh
from PIL import Image
from scipy.ndimage import gaussian_filter
from scipy.sparse import coo_matrix, csr_matrix, diags
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

from broad_fit import BroadFit
from container import ArrayWriter, read_anny, read_arrays, to_engine
from crafted import Body, export_shoes, export_teeth
from cuts import cuts_of, meeting_at_cuts, push_pull
from drape import (Loose, StandingBody, SwingNodes, button_pairs, collar_on_skin, drape, even_hems, held, one_hem,
                   smooth_underarms, smoothstep, spanning_back, under_others)
from export_body import ahead_of_the_rest, cage_weights, strongest
from export_skins import rasterize
from landmarks import FaceLandmarks
from posing import FewJoints
from shoes import DESIGNS
from subdivision import quads_of, render_vertices, subdivide, subdivide_corners

DECIMETRE = 0.1
DIP = 0.014
LOOSE_DIP = 0.026
ARMPIT = 0.17
ARMPIT_DIP = 0.048
SMALLEST_BARE = 700
HEM_STEP = 0.10
UNDER_ANOTHER = 0.12
BACKDROP_SPREAD = 30.0
BACKDROP_WIDTH = 9
NEAR_SKIN = 8
LOOK_INTO_OPENINGS = 3.0
LYING_ON_SKIN = 0.005
SKIN_REACH = (0.03, 0.06)
LEAST_AGREEMENT = 0.02
SKIN_EVENED = 6
UNDER_REACH = 0.08
UNDER_FADE = 0.02
OPENING_POINTS = 24
HOLD_SPANNING = 3
UNDERARM = 0.08
JACKET_UNDERARM = 0.04
TOP_EASE = (0.02, 0.34)
BOTTOM_EASE = (0.15, 0.42)
AXES = ("x_scale", "y_scale", "z_scale")


@dataclasses.dataclass
class Garment:
    """What a garment takes from an outfit: `parts` by index in order of the connected parts, `tint` to turn its cloth
    neutral so that the application can dye it, `above` to cut it at a height in decimetres, `reach`, how far off the
    skin it covers in metres, `follows` to move its cloth with the skin closest to it, for cloth that spans the legs,
    `margin`, how many vertices inwards from its hems the skin still shows, `folds`, the share kept of the folds painted
    on the outfit, `backdrop`, whether the plain colour behind the outfit's painted pieces shows at their seams and has
    to be painted over, and `loose`, how much looser than the outfit it is cut."""

    outfit: str
    parts: tuple
    tint: bool = False
    refine: bool = True
    above: float = -100.0
    smooth: int = 0
    logo: tuple = ()
    flat: bool = False
    size: int = 1024
    reach: float = 0.055
    follows: bool = False
    margin: int = 3
    folds: float = 1.0
    backdrop: bool = False
    loose: Loose = None


GARMENTS = {
    "tee": Garment("male_casualsuit06", (0,), tint=True, logo=("colour",), reach=0.11, margin=1, folds=0.15,
                   loose=Loose(trunk=0.08, sleeve=0.24, straight=0.45, length=0.02, swing=0.075)),
    "fitted_tee": Garment("female_casualsuit02", (2,), tint=True, logo=("emblem", "band"), reach=0.08, margin=1,
                          loose=Loose(trunk=0.05, sleeve=0.14, straight=0.25, length=0.01, swing=0.05)),
    "crop_top": Garment("female_sportsuit01", (0,), tint=True, logo=("emblem", "band"), reach=0.08, margin=1,
                        loose=Loose(trunk=0.06, sleeve=0.12, swing=0.03)),
    "striped_shirt": Garment("male_casualsuit03", (0,), reach=0.11, margin=1,
                             loose=Loose(trunk=0.07, sleeve=0.18, straight=0.4, length=0.02, swing=0.075)),
    "blouse": Garment("female_elegantsuit01", (1,), reach=0.11, margin=1, backdrop=True,
                      loose=Loose(trunk=0.12, sleeve=0.22, straight=0.4, length=0.02, swing=0.08)),
    "field_jacket": Garment("male_casualsuit05", (0, 1, 2), reach=0.11,
                            loose=Loose(swing=0.05, drapes=False, inward=0.0)),
    "suit_jacket": Garment("male_elegantsuit01", (1,), refine=False,
                           loose=Loose(swing=0.045, straight=0.6, drapes=False, inward=0.0)),
    "jeans": Garment("male_casualsuit06", (1,), margin=1, loose=Loose(leg=0.10, length=0.02, swing=0.025)),
    "slim_jeans": Garment("female_casualsuit01", (1,)),
    "leggings": Garment("female_sportsuit01", (1,), tint=True, flat=True),
    "skirt": Garment("female_elegantsuit01", (0,), tint=True, smooth=2, reach=0.40, follows=True, margin=7,
                     loose=Loose(flare=0.34, swing=0.10)),
    "denim_shorts": Garment("female_casualsuit02", (0,), loose=Loose(swing=0.012, drapes=False)),
    "sport_shorts": Garment("male_casualsuit04", (1,), tint=True, above=-2.6, flat=True, reach=0.11, margin=1,
                            loose=Loose(leg=0.24, length=0.02, swing=0.065)),
    "suit_trousers": Garment("male_elegantsuit01", (0,), logo=("band",), margin=1,
                             loose=Loose(leg=0.12, length=0.02, swing=0.045)),
}
CRAFTED = {**{name: export_shoes for name in DESIGNS}, "teeth": export_teeth}


def read_binding(path, cage_of):
    """A `.mhclo`'s bindings: per vertex three cage vertices, their weights and an offset, and the scale references."""
    references, weights, offsets, scales, mode = [], [], [], {}, ""
    for line in path.read_text().splitlines():
        tokens = line.split()
        if not tokens or line.startswith("#"):
            continue
        if tokens[0] in AXES:
            scales[tokens[0]] = (cage_of[int(tokens[1])], cage_of[int(tokens[2])], float(tokens[3]))
        elif tokens[0] == "verts":
            mode = "verts"
        elif tokens[0] == "delete_verts":
            mode = ""
        elif mode == "verts" and len(tokens) == 9:
            references.append([cage_of[int(token)] for token in tokens[:3]])
            weights.append([float(token) for token in tokens[3:6]])
            offsets.append([float(token) for token in tokens[6:9]])
        elif mode == "verts" and len(tokens) == 1:
            references.append([cage_of[int(tokens[0])]] * 3)
            weights.append([1.0, 0.0, 0.0])
            offsets.append([0.0, 0.0, 0.0])
        else:
            mode = "" if mode == "verts" else mode
    return np.array(references), np.array(weights), np.array(offsets), [scales[axis] for axis in AXES]


def read_mesh(path):
    """The quads of an `.obj` and the texture coordinates of their corners, `v` down."""
    uvs, quads, corners = [], [], []
    for line in path.read_text().splitlines():
        tokens = line.split()
        if not tokens:
            continue
        if tokens[0] == "vt":
            uvs.append([float(tokens[1]), 1.0 - float(tokens[2])])
        elif tokens[0] == "f":
            pairs = [token.split("/") for token in tokens[1:]]
            quads.append([int(pair[0]) - 1 for pair in pairs])
            corners.append([int(pair[1]) - 1 for pair in pairs])
    return np.array(quads), np.array(uvs)[np.array(corners)]


def axis_factors(cage, scales):
    """How much larger than the outfit's own body `cage` is along each axis."""
    return np.array([abs(cage[first, axis] - cage[second, axis]) / (length * DECIMETRE)
                     for axis, (first, second, length) in enumerate(scales)])


def bound_positions(cage, references, weights, offsets, scales):
    return (cage[references] * weights[:, :, None]).sum(axis=1) + offsets * DECIMETRE * axis_factors(cage, scales)


def levelled(points, quads, cut):
    """`points` with the hem of each leg, left in steps by cutting whole quads at the height `cut`, brought to one height."""
    edges = np.sort(np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)]), axis=1)
    edges, uses = np.unique(edges[edges[:, 0] != edges[:, 1]], axis=0, return_counts=True)
    rim = np.unique(edges[uses == 1])
    hem = rim[points[rim, 1] < cut + HEM_STEP]
    level = points.copy()
    for leg in (hem[points[hem, 0] > 0], hem[points[hem, 0] < 0]):
        level[leg, 1] = points[leg, 1].mean()
    return level


def smoothed(weights, quads, count, steps):
    pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
    near = csr_matrix((np.ones(len(pairs) * 2), (np.concatenate([pairs[:, 0], pairs[:, 1]]),
                                                np.concatenate([pairs[:, 1], pairs[:, 0]]))), (count, count))
    average = diags(1.0 / np.maximum(np.asarray(near.sum(axis=1)).ravel(), 1)) @ near
    for _ in range(steps):
        weights = 0.5 * weights + 0.5 * (average @ weights)
    return weights


def in_armpits(points, body):
    """Whether each point is where loose cloth is caught between arm and chest."""
    shoulders = np.stack([body.rest[body.joint(f"upperarm01.{side}")] for side in "LR"])
    far = np.linalg.norm(points[:, None] - shoulders, axis=2).min(axis=1)
    return (far < ARMPIT) & (points[:, 1] < shoulders[0, 1])


def room_under(body_points, body_normals, garment, dip):
    """How far a garment stands off each skin vertex, down to `-dip` where it lies under the skin and infinite where
    there is no cloth."""
    caster = trimesh.ray.ray_pyembree.RayMeshIntersector(garment)
    start = body_points - body_normals * dip[:, None]
    _, index_ray, places = caster.intersects_id(start, body_normals, return_locations=True, multiple_hits=False)
    room = np.full(len(body_points), np.inf)
    room[index_ray] = np.linalg.norm(places - start[index_ray], axis=1) - dip[index_ray]
    return room


def covered_skin(room, body_faces, reach, margin):
    """The skin vertices covered by a garment that stands `room` off them, away from its hems."""
    count = len(room)
    hidden = room < reach
    pairs = np.concatenate([body_faces[:, [0, 1]], body_faces[:, [1, 2]], body_faces[:, [2, 0]]])
    bare = pairs[~hidden[pairs].any(axis=1)]
    _, patch = connected_components(coo_matrix((np.ones(len(bare)), bare.T), (count, count)), directed=False)
    hidden |= np.bincount(patch)[patch] < SMALLEST_BARE
    for _ in range(margin):
        exposed = ~hidden
        grown = exposed.copy()
        np.logical_or.at(grown, pairs[:, 0], exposed[pairs[:, 1]])
        np.logical_or.at(grown, pairs[:, 1], exposed[pairs[:, 0]])
        hidden = ~grown
    return hidden


def skin_under(surface, normals, quads, carried, body):
    """The influences of the skin that each point of a garment lies on and the direction away from it, evened out over
    the cloth so that neighbours keep to one line. The influences turn into the garment's own, `carried`, where it
    stands off the skin."""
    tree, _, skin_normals = body.bare
    distance, near = tree.query(surface, k=NEAR_SKIN)
    agreement = np.einsum("vkc,vc->vk", skin_normals[near], normals)
    share = np.maximum(agreement, LEAST_AGREEMENT) / np.maximum(distance, 1e-3) ** 2
    share /= share.sum(axis=1, keepdims=True)
    skin = np.einsum("vk,vkj->vj", share, body.influence[near])
    away = np.einsum("vk,vkc->vc", share, skin_normals[near])
    lies = 1.0 - smoothstep(*SKIN_REACH, distance[:, 0])
    influence = smoothed(carried + (skin - carried) * lies[:, None], quads, len(surface), SKIN_EVENED)
    away = smoothed(away, quads, len(surface), SKIN_EVENED)
    return influence, away / np.maximum(np.linalg.norm(away, axis=1, keepdims=True), 1e-9)


def depths_within(surface, normals, faces, is_under):
    """How deep each point of a garment lies under the garment's own other layers, from 0 at their edges to 1.
    `is_under` are the points of layers that mostly lie under others, such as the shirt of a jacket."""
    depths = np.zeros(len(surface))
    if not is_under.any():
        return depths
    over = trimesh.Trimesh(surface, faces[~is_under[faces].any(axis=1)], process=False)
    points = np.flatnonzero(is_under)
    caster = trimesh.ray.ray_pyembree.RayMeshIntersector(over)
    _, hits, places = caster.intersects_id(surface[points], normals[points], return_locations=True, multiple_hits=False)
    covered = np.zeros(len(points), dtype=bool)
    covered[hits] = np.linalg.norm(places - surface[points[hits]], axis=1) < UNDER_REACH
    distance, _ = cKDTree(surface[points[~covered]]).query(surface[points[covered]])
    depths[points[covered]] = smoothstep(0.0, UNDER_FADE, distance)
    return depths


def seen_through_openings(body_points, garment, room):
    """The skin vertices a look into the garment's openings reaches, further in the wider an opening stands off, but
    none that the garment lies on."""
    sides, uses = np.unique(np.sort(garment.edges, axis=1), axis=0, return_counts=True)
    rim = garment.vertices[np.unique(sides[uses == 1])]
    gap, _ = cKDTree(body_points).query(rim)
    distance, points = cKDTree(rim).query(body_points, k=OPENING_POINTS)
    return (distance < gap[points] * LOOK_INTO_OPENINGS).any(axis=1) & (room > LYING_ON_SKIN)


def open_shade(shade, islands):
    """The shade painted on an outfit without the darkness where another of its garments lay over the cloth."""
    grain = max(shade.shape[0] // 256, 1)
    around = np.ones((12 * grain + 1,) * 2, dtype=np.uint8)
    hidden = cv2.dilate(np.uint8((shade < UNDER_ANOTHER) & (islands > 0)), around) > 0
    return push_pull(np.repeat(shade[..., None], 3, axis=2), islands * ~hidden)[..., 0] if hidden.any() else shade


def cloth_textures(outfits, garment, sources, uvs, triangles, target):
    """Crops the outfit's textures to the garment's texture coordinates and returns the coordinates in the crop.
    `sources` tells which vertices of the surface the vertices with the coordinates `uvs` are."""
    size = Image.open(outfits / f"{garment.outfit}_diffuse.png").size[0]

    def load(kind, mode):
        image = Image.open(outfits / f"{garment.outfit}_{kind}.png").convert(mode)
        return np.asarray(image.resize((size, size), Image.BICUBIC)).astype(np.float32)

    diffuse = load("diffuse", "RGB")
    _, covered = rasterize(uvs, triangles, np.zeros((len(uvs), 1)), size)
    islands = covered.astype(np.float32)
    if garment.backdrop:
        plain = np.uint8(np.abs(diffuse - diffuse[0, 0]).max(axis=2) < BACKDROP_SPREAD)
        plain = cv2.morphologyEx(plain, cv2.MORPH_OPEN, np.ones((BACKDROP_WIDTH, BACKDROP_WIDTH)))
        islands *= cv2.dilate(plain, np.ones((7, 7))) == 0
    if "colour" in garment.logo:
        spread = diffuse.max(axis=2) - diffuse.min(axis=2)
        mark = (gaussian_filter(spread, 1.0) > 7.0) | (gaussian_filter(diffuse.min(axis=2), 1.0) < 205.0)
        mark &= covered > 0
        mark = cv2.dilate(np.uint8(mark), np.ones((9, 9))) > 0
        diffuse = push_pull(diffuse, islands * ~mark)
    if "emblem" in garment.logo:
        orange = (diffuse[..., 0] > diffuse[..., 2] + 20) | (diffuse.min(axis=2) > 105)
        orange = cv2.dilate(np.uint8(orange & (covered > 0)), np.ones((13, 13))) > 0
        fill = push_pull(diffuse, islands * ~orange)
        grain = np.roll(diffuse - cv2.GaussianBlur(diffuse, (0, 0), 5.0), (0, size // 7), (0, 1))
        safe = ~np.roll(orange, (0, size // 7), (0, 1)) & (np.roll(covered, (0, size // 7), (0, 1)) > 0)
        diffuse = np.where(orange[..., None], fill + grain * safe[..., None], diffuse)
    if "band" in garment.logo:
        light = diffuse @ np.array([0.30, 0.59, 0.11], dtype=np.float32)
        dark = np.uint8((light < 0.80 * np.median(light[covered > 0])) & (covered > 0))
        band = cv2.dilate(cv2.morphologyEx(dark, cv2.MORPH_OPEN, np.ones((9, 9))), np.ones((15, 15))) > 0
        diffuse = push_pull(diffuse, islands * ~band)
    if garment.tint:
        light = diffuse @ np.array([0.30, 0.59, 0.11], dtype=np.float32)
        if garment.flat:
            light = np.full_like(light, 200.0)
        average = np.median(light[covered > 0])
        light = average + (light - average) * garment.folds
        light = np.clip(light / average, 0.25, 1.25) * 205.0
        diffuse = np.repeat(light[..., None], 3, axis=2)
    shade_path = outfits / f"{garment.outfit}_ao.png"
    if shade_path.exists():
        shade = open_shade(load("ao", "L") / 255.0, islands)
        shade = 1.0 + (shade / np.percentile(shade[covered > 0], 95) - 1.0) * garment.folds
        diffuse *= np.clip(0.5 + 0.5 * shade, 0.0, 1.0)[..., None]
    diffuse = np.where(islands[..., None] > 0, diffuse, push_pull(diffuse, islands))
    if garment.tint:
        light = meeting_at_cuts(np.log(np.maximum(diffuse, 1.0)).astype(np.float32), cuts_of(sources, uvs, islands))
        diffuse = np.exp(light)
    low, high = uvs.min(axis=0) - 3.0 / size, uvs.max(axis=0) + 3.0 / size
    low, high = np.maximum(np.floor(low * size), 0).astype(int), np.minimum(np.ceil(high * size), size).astype(int)
    crop = lambda image: cv2.resize(image[low[1] : high[1], low[0] : high[0]], (garment.size,) * 2, interpolation=cv2.INTER_AREA)
    Image.fromarray(np.uint8(np.clip(crop(diffuse), 0, 255))).save(f"{target}_diffuse.jpg", quality=90, optimize=True)
    normal_path = outfits / f"{garment.outfit}_normal.png"
    if normal_path.exists():
        normal = load("normal", "RGB")
        flat = np.array([128, 128, 255], dtype=np.float32)
        normal = np.where(islands[..., None] > 0, flat + (normal - flat) * garment.folds, flat)
        Image.fromarray(np.uint8(np.clip(crop(normal), 0, 255))).save(f"{target}_normal.jpg", quality=92, optimize=True)
    return (uvs * size - low) / (high - low)


def add_nodes(writer, nodes, stencils, points, influence, body, still, over_legs, inward):
    """Adds the nodes a garment swings with, and which of them every vertex follows. `nodeDown` is where down is, at
    rest, for the cloth of someone standing, `linkStretch` how much longer a link is then than at rest, `hangsOverLegs`
    whether the garment hangs over the legs rather than around each, and `inwardShare` the share of the way to the body
    its cloth may move. The vertices that are `still` follow no node, and legs do not push those of sleeves aside."""
    turns, moves = body.skin(influence[nodes.vertices])
    places = points[nodes.vertices]
    standing = np.einsum("vab,vb->va", turns, places) + moves
    first, second = nodes.links.T
    length = lambda at: np.linalg.norm(at[first] - at[second], axis=1)
    down = np.linalg.solve(turns, np.tile([0.0, -1.0, 0.0], (len(places), 1))[..., None])[..., 0]
    down /= np.linalg.norm(down, axis=1, keepdims=True)
    followed, shares = strongest(ahead_of_the_rest((stencils @ nodes.shares).toarray()))
    shares[stencils @ still.astype(float) > 0.5] = 0
    writer.add("nodeVertices", nodes.vertices.astype(np.uint16))
    writer.add("nodeSwing", nodes.swing.astype(np.float32))
    writer.add("nodeDown", down.astype(np.float32))
    writer.add("nodeLinks", nodes.links.astype(np.uint16))
    writer.add("linkStretch", np.clip(length(standing) / np.maximum(length(places), 1e-4), 0.5, 2.0).astype(np.float32))
    writer.add("nodeTriangles", nodes.triangles.astype(np.uint16))
    writer.add("surfaceNodes", followed.astype(np.uint16))
    writer.add("surfaceNodeShares", shares)
    writer.add("surfaceIsSleeve", (stencils @ body.on_arms(influence) > 0.5).astype(np.uint8))
    writer.add("hangsOverLegs", np.array([over_legs], dtype=np.uint8))
    writer.add("inwardShare", np.array([inward], dtype=np.float32))
    print(f"  {len(places)} nodes, {len(nodes.links)} links, {len(nodes.triangles)} triangles, {still.sum()} still")


def add_broad_fit(writer, fit, factors):
    """Adds the spots a top hangs from and how it does. `factors` is what the offsets are scaled by."""
    writer.add("spotReferences", fit.references.astype(np.uint16))
    writer.add("spotReferenceShares", fit.reference_shares.ravel())
    writer.add("hungVertices", fit.vertices.astype(np.uint16))
    writer.add("hungHold", fit.hold)
    writer.add("hungSpots", fit.spots)
    writer.add("hungSpotShares", fit.shares)
    writer.add("hungOffsets", (fit.offsets / factors).astype(np.float32))
    print(f"  {len(fit.vertices)} vertices hang from {len(fit.reference_shares)} spots")


def export(name, garment, options, rig, cage, cage_of, cage_normals, skin, body, few_joints):
    references, weights, offsets, scales = read_binding(options.outfits / f"{garment.outfit}.mhclo", cage_of)
    quads, corners = read_mesh(options.outfits / f"{garment.outfit}.obj")
    count = len(references)
    pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
    _, part = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (count, count)), directed=False)
    points = bound_positions(cage, references, weights, offsets, scales)
    keep = np.isin(part[quads[:, 0]], garment.parts) & (points[quads][:, :, 1].min(axis=1) > garment.above * DECIMETRE)
    quads, corners = quads[keep], corners[keep]
    used, quads = np.unique(quads, return_inverse=True)
    quads = quads.reshape(-1, 4)
    references, weights, offsets, points = references[used], weights[used], offsets[used], points[used]
    if garment.above > -100.0:
        level = levelled(points, quads, garment.above * DECIMETRE)
        offsets = offsets + (level - points) / (DECIMETRE * axis_factors(cage, scales))
        points = level
    influence = np.einsum("vk,vkj->vj", weights, rig[references])
    if garment.follows:
        distance, near = cKDTree(cage).query(points, k=NEAR_SKIN)
        share = 1.0 / np.maximum(distance, 1e-3) ** 2
        influence = np.einsum("vk,vkj->vj", share / share.sum(axis=1, keepdims=True), rig[near])
    influence = np.maximum(influence, 0.0)
    influence = smoothed(influence, quads, len(used), garment.smooth)
    influence /= influence.sum(axis=1, keepdims=True)
    is_top = points[:, 1].max() > body.rest[body.joint("upperarm01.L"), 1]
    drapes = garment.loose is not None and garment.loose.drapes
    if drapes:
        left, right = button_pairs(points, quads).T
        references[right], weights[right], influence[right] = references[left], weights[left], influence[left]
        followed = np.einsum("vk,vkc->vc", weights[right], cage[references[right]])
        offsets[right] = (points[right] - followed) / (DECIMETRE * axis_factors(cage, scales))
        hung = drape(points, quads, influence, body, garment.loose, is_top)
    if garment.loose is not None:
        straight = 0.0 if drapes else garment.loose.straight
        hung = spanning_back(hung if drapes else points, quads, influence, body, straight, is_top)
        if is_top:
            inner = UNDERARM if drapes else JACKET_UNDERARM
            hung, influence, spans = smooth_underarms(hung, points, quads, influence, body, inner)
            hung = even_hems(hung, quads, influence, body)
            hung = collar_on_skin(hung, quads, influence, body) if drapes else hung
            influence = one_hem(hung, quads, influence, body)
        offsets = offsets + (hung - points) / (DECIMETRE * axis_factors(cage, scales))
        points = hung
    quads_before = quads
    if garment.refine:
        stencils, quads = subdivide(len(used), quads)
        corners = subdivide_corners(corners)
    else:
        stencils = csr_matrix(np.eye(len(used)))
    sources, uvs, triangles = render_vertices(quads, corners)
    surface = stencils @ points
    carried = np.asarray(stencils @ influence)
    mesh = trimesh.Trimesh(surface, sources[triangles], process=False)
    normals = np.array(mesh.vertex_normals)
    joints, joint_weights = few_joints.carrying(surface, normals, carried)
    under_influence, away = skin_under(surface, normals, quads, carried, body)
    skin_joints, skin_weights = few_joints.carrying(surface, normals, under_influence)
    armpits = in_armpits(skin[0], body)
    dip = np.where(armpits, ARMPIT_DIP, LOOSE_DIP) if drapes else np.full(len(armpits), DIP)
    room = room_under(skin[0], skin[1], mesh, dip)
    hidden = covered_skin(room, skin[2], garment.reach, garment.margin)
    under = covered_skin(room, skin[2], garment.reach, 0)
    if drapes and is_top:
        hidden &= ~seen_through_openings(skin[0], mesh, room)
    folder = options.out / "garments"
    folder.mkdir(parents=True, exist_ok=True)
    uvs = cloth_textures(options.outfits, garment, sources, uvs / 65535.0, triangles, folder / name)

    writer = ArrayWriter()
    writer.add("references", references.astype(np.uint16))
    writer.add("weights", weights.astype(np.float32))
    writer.add("offsets", (offsets * DECIMETRE).astype(np.float32))
    writer.add("scaleReferences", np.array([[a, b] for a, b, _ in scales], dtype=np.uint16))
    writer.add("scaleLengths", np.array([length * DECIMETRE for _, _, length in scales], dtype=np.float32))
    writer.add("stencilRows", stencils.indptr.astype(np.uint32))
    writer.add("stencilVertices", stencils.indices.astype(np.uint16))
    writer.add("stencilWeights", stencils.data.astype(np.float32))
    writer.add("surfaceJoints", joints)
    writer.add("surfaceWeights", joint_weights)
    writer.add("skinJoints", skin_joints)
    writer.add("skinWeights", skin_weights)
    writer.add("skinNormals", np.round(away * 127).astype(np.int8), 1.0 / 127)
    writer.add("renderSources", sources.astype(np.uint16))
    writer.add("renderUvs", np.round(np.clip(uvs, 0, 1) * 65535).astype(np.uint16))
    writer.add("triangles", triangles.astype(np.uint16))
    writer.add("covered", np.packbits(hidden, bitorder="little"))
    if (under != hidden).any():
        writer.add("under", np.packbits(under, bitorder="little"))
    if garment.loose is not None and is_top:
        writer.add("holds", np.where(spans > 0.0, HOLD_SPANNING, 0).astype(np.uint8))
        fit = BroadFit(points, references, weights, cage, cage_normals, body.on_arms(rig), body, spans)
        add_broad_fit(writer, fit, axis_factors(cage, scales))
    if garment.loose is not None:
        still = under_others(points, quads_before, len(points))
        depths = depths_within(surface, normals, sources[triangles], stencils @ still.astype(float) > 0.5)
        if depths.any():
            writer.add("surfaceDepths", np.round(depths * 255).astype(np.uint8))
        nodes = SwingNodes(points, quads_before, held(points, body, is_top), garment.loose.swing,
                           TOP_EASE if is_top else BOTTOM_EASE, body.armpits())
        over_legs = is_top or garment.follows
        add_nodes(writer, nodes, stencils, points, influence, body, still, over_legs, garment.loose.inward)
    writer.write(folder / f"{name}.mdca")
    print(f"  {len(triangles)} triangles, covers {hidden.sum()} skin vertices")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--anny", type=pathlib.Path, required=True)
    parser.add_argument("--body", type=pathlib.Path, required=True)
    parser.add_argument("--motion", type=pathlib.Path, required=True)
    parser.add_argument("--outfits", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("names", nargs="*", default=[*GARMENTS, *CRAFTED])
    options = parser.parse_args()

    header, arrays = read_anny(options.anny)
    cage = to_engine(arrays["templateVertices"]).astype(np.float64)
    quads, _ = quads_of(arrays["faces"], arrays["faceTextureCoordinates"])
    rig = cage_weights(header, arrays, FaceLandmarks(cage, quads), cage)
    cage_of = {int(base): index for index, base in enumerate(arrays["baseMeshVertexIndices"])}
    body = read_arrays(options.body)
    stencils = csr_matrix(
        (body["stencilWeights"][:, 0], body["stencilVertices"][:, 0], body["stencilRows"][:, 0].astype(np.int64))
    )
    surface = stencils @ cage
    faces = body["renderSources"][:, 0].astype(np.int64)[body["triangles"]]
    skin = surface, np.array(trimesh.Trimesh(surface, faces, process=False).vertex_normals), faces
    motion = read_arrays(options.motion)
    standing = StandingBody(body, motion, *skin[:2])
    few_joints = FewJoints(body, motion)
    bound = Body(cage, quads, bytes(body["joints"][:, 0]).decode().split("\n"), skin)
    (options.out / "garments").mkdir(parents=True, exist_ok=True)
    for name in options.names:
        if name in CRAFTED:
            CRAFTED[name](name, bound, rig, options.out / "garments")
            continue
        export(name, GARMENTS[name], options, rig, cage, cage_of, skin[1][: len(cage)], skin, standing, few_joints)


if __name__ == "__main__":
    main()
