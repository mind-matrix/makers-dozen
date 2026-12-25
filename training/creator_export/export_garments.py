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
from scipy.sparse import coo_matrix, csr_matrix, diags
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

from broad_fit import BroadFit
from container import ArrayWriter, read_anny, read_arrays, to_engine
from crafted import Body, export_shoes, export_teeth
from cuts import cuts_of, meeting_at_cuts, push_pull
from drape import (Loose, StandingBody, SwingNodes, button_pairs, chest_spanned, chest_that_spans, collar_on_skin, drape,
                   even_hems, four_beside, held, one_hem, out_of_the_trunk, smooth_underarms, smoothstep, spanning_back,
                   under_others, waistband_on_skin, widened)
from export_body import ahead_of_the_rest, strongest, strongest_nodes
from export_skins import rasterize
from finish import (PANEL_SIZE, SIZE, Finish, Rim, Sheet, islands_picture, moved_picture, rims_by_kind, save,
                    turned_normals)
from panels import PanelFinder, Place, packed
from pattern import Pattern
from shoes import DESIGNS
from skirts import SkirtCut, skirt
from subdivision import quads_of, render_vertices, subdivide, subdivide_corners
from tailor import Cloth, lengthened, sleeveless, together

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
BUTTON_LIGHT = 130
BUTTON_COLOUR = 30
BUTTON_AREA = (12, 400)
SHIRT_LIGHT = 110
TIE_COLOUR = 22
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
    """What a garment takes from an outfit: `parts` by index in order of the connected parts, `above` to cut it at a
    height in decimetres, `reach`, how far off the skin it covers in metres, `follows` to move its cloth with the skin
    closest to it, for cloth that spans the legs, `margin`, how many vertices inwards from its hems the skin still
    shows, and `loose`, how much looser than the outfit it is cut.

    `has_sleeves` leaves them away, and `until` and `flare` lengthen it: its new hem's height at rest, in metres, and
    how much wider it gets with each metre. A `skirt` is cut from scratch, and takes only the outfit's size.

    Of the outfit's picture it takes the `folds` painted on it, as a share, and the light and dark of its cloth, unless
    that `is_plain` and only its relief counts. `backdrop` is whether the plain colour behind the outfit's painted
    pieces shows at their seams, and `belt` whether a belt is painted on it; both are painted over. `under` are the
    parts worn under it, `fittings` finds its buttons, and `finish` is what is added."""

    outfit: str
    parts: tuple
    refine: bool = True
    above: float = -100.0
    smooth: int = 0
    reach: float = 0.055
    follows: bool = False
    margin: int = 3
    loose: Loose = None
    has_sleeves: bool = True
    skirt: SkirtCut = None
    until: float = None
    flare: float = 0.0
    folds: float = 1.0
    is_plain: bool = True
    backdrop: bool = False
    belt: bool = False
    under: tuple = ()
    fittings: str = ""
    finish: Finish = dataclasses.field(default_factory=Finish)


KNIT_EDGES = {Rim.CUFF: 0.018, Rim.HEM: 0.018, Rim.ARMHOLE: 0.012}
HEMMED = {Rim.HEM: 0.022, Rim.CUFF: 0.022}
TEE = Finish(bands={Rim.NECK: 0.020}, ribs=0.0050, stitches=KNIT_EDGES)
SWEATER = Finish(bands={Rim.NECK: 0.028, Rim.CUFF: 0.058, Rim.HEM: 0.058}, ribs=0.0085)
SEWN = Finish(seams=False)
GARMENTS = {
    "tee": Garment("male_casualsuit06", (0,), reach=0.11, margin=1, folds=0.2, finish=TEE,
                   loose=Loose(trunk=0.08, sleeve=0.24, straight=0.45, length=0.02, swing=0.075)),
    "fitted_tee": Garment("female_casualsuit02", (2,), reach=0.08, margin=1, folds=0.2, finish=TEE,
                          loose=Loose(trunk=0.05, sleeve=0.14, straight=0.25, length=0.01, swing=0.05)),
    "crop_top": Garment("female_sportsuit01", (0,), reach=0.08, margin=1, until=0.265, folds=0.2, finish=TEE,
                        loose=Loose(trunk=0.06, sleeve=0.12, swing=0.03)),
    "sleeveless_top": Garment("male_casualsuit06", (0,), reach=0.11, margin=1, has_sleeves=False,
                              folds=0.2,
                              finish=Finish(bands={Rim.NECK: 0.014, Rim.ARMHOLE: 0.014}, stitches={Rim.HEM: 0.018}),
                              loose=Loose(trunk=0.06, straight=0.4, length=0.02, swing=0.07)),
    "long_sleeved_tee": Garment("male_casualsuit02", (1,), reach=0.10, margin=1, folds=0.2, finish=TEE,
                                loose=Loose(trunk=0.07, sleeve=0.12, straight=0.4, length=0.01, swing=0.06)),
    "sweater": Garment("male_casualsuit02", (1,), reach=0.12, margin=1, folds=0.2, finish=SWEATER,
                       loose=Loose(trunk=0.15, sleeve=0.26, straight=0.5, length=0.02, swing=0.05)),
    "shirt": Garment("male_casualsuit03", (0,), reach=0.11, margin=1, fittings="bright",
                             finish=Finish(stitches=HEMMED),
                             loose=Loose(trunk=0.07, sleeve=0.18, straight=0.4, length=0.02, swing=0.075)),
    "blouse": Garment("female_elegantsuit01", (1,), reach=0.11, margin=1, backdrop=True, fittings="bright",
                      finish=Finish(stitches=HEMMED),
                      loose=Loose(trunk=0.12, sleeve=0.22, straight=0.4, length=0.02, swing=0.08)),
    "dress": Garment("female_casualsuit02", (2,), reach=0.40, margin=2, until=-0.33, flare=0.30, follows=True, smooth=2,
                     folds=0.2, finish=Finish(bands={Rim.NECK: 0.014}, stitches=KNIT_EDGES),
                     loose=Loose(trunk=0.05, sleeve=0.14, straight=0.10, swing=0.11)),
    "field_jacket": Garment("male_casualsuit05", (0, 1, 2), reach=0.11, is_plain=False, under=(2,), finish=SEWN,
                            loose=Loose(swing=0.05, drapes=False, inward=0.0)),
    "coat": Garment("male_casualsuit05", (0, 1, 2), reach=0.30, is_plain=False, under=(2,), until=-0.36, flare=0.16,
                    finish=Finish(stitches={Rim.HEM: 0.030}, seams=False),
                    loose=Loose(swing=0.09, drapes=False, inward=0.0)),
    "suit_jacket": Garment("male_elegantsuit01", (1,), refine=False, is_plain=False, fittings="suit",
                           loose=Loose(swing=0.045, straight=0.6, drapes=False, inward=0.0)),
    "jeans": Garment("male_casualsuit06", (1,), margin=1, is_plain=False, finish=SEWN,
                     loose=Loose(leg=0.10, length=0.02, swing=0.025)),
    "slim_jeans": Garment("female_casualsuit01", (1,), is_plain=False, finish=SEWN),
    "leggings": Garment("female_sportsuit01", (1,), finish=Finish(bands={Rim.WAIST: 0.035}, stitches={Rim.HEM: 0.015})),
    "cycling_shorts": Garment("female_sportsuit01", (1,), above=-1.75, margin=1,
                              finish=Finish(bands={Rim.WAIST: 0.035}, stitches={Rim.HEM: 0.015})),
    "skirt": Garment("female_elegantsuit01", (0,), skirt=SkirtCut(waist=0.125, hem=0.38, flare=0.07, folds=0.004),
                     reach=0.40, follows=True, margin=7,
                     finish=Finish(bands={Rim.WAIST: 0.030}, stitches={Rim.HEM: 0.025}),
                     loose=Loose(swing=0.09, drapes=False)),
    "long_skirt": Garment("female_elegantsuit01", (0,), skirt=SkirtCut(waist=0.125, hem=0.70, flare=0.14, folds=0.016),
                          reach=0.40, follows=True, margin=7,
                          finish=Finish(bands={Rim.WAIST: 0.030}, stitches={Rim.HEM: 0.025}),
                          loose=Loose(swing=0.13, drapes=False)),
    "denim_shorts": Garment("female_casualsuit02", (0,), is_plain=False, finish=SEWN,
                            loose=Loose(swing=0.012, drapes=False)),
    "sport_shorts": Garment("male_casualsuit04", (1,), above=-2.6, reach=0.11, margin=1,
                            finish=Finish(bands={Rim.WAIST: 0.035}, stitches={Rim.HEM: 0.020}),
                            loose=Loose(leg=0.24, length=0.02, swing=0.065)),
    "suit_trousers": Garment("male_elegantsuit01", (0,), belt=True, margin=1, is_plain=False,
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
    """`points` with the hem of each leg, left in steps by cutting whole quads at the height `cut`, brought to one
    height."""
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


def light_of(diffuse):
    return diffuse @ np.array([0.30, 0.59, 0.11], dtype=np.float32)


def without_belt(light, covered):
    """`light` with the dark band painted around the waist filled from the cloth around it."""
    dark = np.uint8((light < 0.80 * np.median(light[covered])) & covered)
    band = cv2.dilate(cv2.morphologyEx(dark, cv2.MORPH_OPEN, np.ones((9, 9))), np.ones((15, 15))) > 0
    return push_pull(light[..., None], np.float32(covered & ~band))[..., 0]


def bright_spots(diffuse, covered):
    """Buttons: small spots without colour that are much lighter than the cloth."""
    pale = (diffuse.min(axis=2) > BUTTON_LIGHT) & (np.ptp(diffuse, axis=2) < BUTTON_COLOUR) & covered
    count, labels, stats, _ = cv2.connectedComponentsWithStats(np.uint8(pale))
    size, shape = stats[:, cv2.CC_STAT_AREA], stats[:, cv2.CC_STAT_WIDTH] / stats[:, cv2.CC_STAT_HEIGHT]
    filled = size / (stats[:, cv2.CC_STAT_WIDTH] * stats[:, cv2.CC_STAT_HEIGHT])
    round_ones = (size > BUTTON_AREA[0]) & (size < BUTTON_AREA[1]) & (shape > 0.6) & (shape < 1.7) & (filled > 0.6)
    round_ones[0] = False
    return cv2.dilate(np.uint8(round_ones[labels]), np.ones((3, 3))).astype(np.float32)


class OutfitPicture:
    """What a garment takes from the picture of its outfit: the light and dark of its cloth, the shade its folds are
    in, its relief, and where clothes worn under it and its fittings are."""

    def __init__(self, outfits, garment, corners, under):
        path = lambda kind: outfits / f"{garment.outfit}_{kind}.png"
        size = Image.open(path("diffuse")).size[0]
        picture = lambda kind, mode: np.asarray(
            Image.open(path(kind)).convert(mode).resize((size, size), Image.BICUBIC)).astype(np.float32)
        flat = corners.reshape(-1, 2)
        count = np.arange(len(flat)).reshape(-1, 4)
        triangles = np.concatenate([count[:, [0, 1, 2]], count[:, [0, 2, 3]]])
        kinds, covered = rasterize(flat, triangles, np.repeat(np.float32(under), 4)[:, None], size)
        islands = np.float32(covered)
        covered = covered > 0
        under = kinds[..., 0] > 0.5
        diffuse = picture("diffuse", "RGB")
        if garment.backdrop:
            plain = np.uint8(np.abs(diffuse - diffuse[0, 0]).max(axis=2) < BACKDROP_SPREAD)
            plain = cv2.morphologyEx(plain, cv2.MORPH_OPEN, np.ones((BACKDROP_WIDTH, BACKDROP_WIDTH)))
            islands *= cv2.dilate(plain, np.ones((7, 7))) == 0
        self.fittings = np.zeros((size, size), dtype=np.float32)
        light = light_of(diffuse)
        if garment.fittings == "bright":
            self.fittings = bright_spots(diffuse, covered)
        elif garment.fittings == "suit":
            pale = cv2.morphologyEx(np.uint8((light > SHIRT_LIGHT) & covered), cv2.MORPH_OPEN, np.ones((5, 5)))
            under = cv2.dilate(pale, np.ones((9, 9))) > 0
            tie = np.uint8((np.ptp(diffuse, axis=2) > TIE_COLOUR) & covered)
            tie = cv2.morphologyEx(tie, cv2.MORPH_CLOSE, np.ones((25, 25)))
            tie = cv2.morphologyEx(tie, cv2.MORPH_OPEN, np.ones((15, 15)))
            self.fittings = np.float32(tie)
            under &= tie == 0
        self.under = np.float32(under)
        if garment.belt:
            light = without_belt(light, covered)
        shade = np.ones((size, size), dtype=np.float32)
        for zone in (covered & ~under & (self.fittings == 0), covered & under, covered & (self.fittings > 0)):
            if zone.any() and not garment.is_plain:
                shade[zone] = np.clip(light[zone] / max(np.median(light[zone]), 1.0), 0.25, 1.40)
        if garment.under:
            shade[under] = 1.0
        if path("ao").exists():
            sky = open_shade(picture("ao", "L") / 255.0, islands)
            sky = 1.0 + (sky / np.percentile(sky[covered], 95) - 1.0) * garment.folds
            shade *= np.clip(0.5 + 0.5 * sky, 0.0, 1.0)
        self.shade = push_pull(shade[..., None], islands)[..., 0]
        self.slopes = np.zeros((size, size, 2), dtype=np.float32)
        if path("normal").exists():
            normal = picture("normal", "RGB")[..., :2] / 127.5 - 1.0
            self.slopes = np.where(covered[..., None], normal * garment.folds, 0.0).astype(np.float32)


def paint_garment(path, garment, outfits, mesh, quads, corners, sampled, under, panels, side, rims):
    """Writes the pictures of a garment. `mesh` is its surface at rest, `corners` are its texture coordinates, `sampled`
    those in the picture of its outfit, `under` the quads worn under others and `panels` the number of each quad's."""
    count = np.arange(len(quads) * 4).reshape(-1, 4)
    triangles = np.concatenate([count[:, [0, 1, 2]], count[:, [0, 2, 3]]])
    uvs = corners.reshape(-1, 2)
    sheet = Sheet(np.asarray(mesh.vertices), quads.reshape(-1), uvs, triangles, side, rims)
    slopes = np.zeros((SIZE, SIZE, 2), dtype=np.float32)
    beneath, fittings = np.zeros((SIZE, SIZE), dtype=np.float32), np.zeros((SIZE, SIZE), dtype=np.float32)
    if (sampled >= 0.0).all(axis=(1, 2)).any():
        slopes, beneath, fittings = take_picture(sheet, garment, outfits, triangles, corners, sampled, under)
    island = islands_picture(uvs, triangles, np.repeat(panels, 4), SIZE)
    if garment.finish.seams:
        sheet.seams(island)
    for kind, inset in garment.finish.stitches.items():
        if kind in rims:
            sheet.stitch(kind, inset)
    for kind, width in garment.finish.bands.items():
        if kind in rims:
            sheet.band(kind, width, garment.finish.ribs)
    small = islands_picture(uvs, triangles, np.repeat(panels, 4), PANEL_SIZE)
    light = np.log(np.maximum(sheet.shade, 1e-3)).astype(np.float32)[..., None].repeat(3, axis=2)
    if garment.is_plain:
        sources, kept, _ = render_vertices(quads, corners)
        light = meeting_at_cuts(light, cuts_of(sources, kept / 65535.0, np.float32(sheet.shown)))
    sheet.shade = np.exp(light[..., 0])
    save(path, sheet, slopes, beneath, fittings, small)


def take_picture(sheet, garment, outfits, triangles, corners, sampled, under):
    """Lays what a garment takes from the picture of its outfit on `sheet`: its shade there, and its relief, what is
    worn under it and its fittings as pictures of their own."""
    uvs, old = corners.reshape(-1, 2), sampled.reshape(-1, 2)
    is_pictured = (sampled >= 0.0).all(axis=(1, 2))
    outfit = OutfitPicture(outfits, garment, sampled[is_pictured], under[is_pictured])
    is_shown = (old >= 0.0).all(axis=1).reshape(-1, 4)
    known, _ = rasterize(uvs, triangles, np.float32(is_shown.reshape(-1, 1)), SIZE)
    around = lambda picture: cv2.GaussianBlur(np.float32(picture), (0, 0), 3.0)
    share = around(known[..., 0] * sheet.shown) / np.maximum(around(sheet.shown), 1e-3)
    known = smoothstep(0.2, 0.8, share) * (known[..., 0] > 0.5)
    drawn = np.tile(is_shown.all(axis=1), 2)
    pictured = sheet.shown & (islands_picture(uvs, triangles[drawn], np.zeros(len(uvs)), SIZE) == 0)
    moved = lambda picture: moved_picture(picture, uvs, triangles[drawn], old, pictured)[..., 0]
    sheet.shade = 1.0 + (moved(outfit.shade) - 1.0) * known
    slopes = turned_normals(outfit.slopes, uvs, triangles[drawn], old, pictured) * known[..., None]
    return slopes, moved(outfit.under) * known, moved(outfit.fittings) * known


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
    followed, shares = strongest_nodes(ahead_of_the_rest((stencils @ nodes.shares).toarray()))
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


def cut_out(garment, outfits, rig, cage, cage_of, body, cage_triangles):
    """The cloth `garment` takes from its outfit, which of its quads are worn under the others, and the outfit's
    scale."""
    references, weights, offsets, scales = read_binding(outfits / f"{garment.outfit}.mhclo", cage_of)
    if garment.skirt is not None:
        cloth = skirt(garment.skirt, body, cage, cage_triangles)
        return cloth, np.zeros(len(cloth.quads), dtype=bool), scales
    quads, corners = read_mesh(outfits / f"{garment.outfit}.obj")
    count = len(references)
    pairs = np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)])
    _, part = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (count, count)), directed=False)
    points = bound_positions(cage, references, weights, offsets, scales)
    keep = np.isin(part[quads[:, 0]], garment.parts) & (points[quads][:, :, 1].min(axis=1) > garment.above * DECIMETRE)
    influence = np.einsum("vk,vkj->vj", weights, rig[references])
    cloth = Cloth(points, quads, corners, corners.copy(), references, weights, influence).only(np.flatnonzero(keep))
    under = np.isin(part[quads[keep, 0]], garment.under)
    if garment.above > -100.0:
        cloth.points = levelled(cloth.points, cloth.quads, garment.above * DECIMETRE)
    if not garment.has_sleeves:
        cloth = sleeveless(cloth, body, cage, cage_triangles)
        under = np.zeros(len(cloth.quads), dtype=bool)
    if garment.until is not None:
        is_top = cloth.points[:, 1].max() > body.rest[body.joint("upperarm01.L"), 1]
        inner = cloth.only(np.flatnonzero(under))
        outer = cloth.only(np.flatnonzero(~under))
        outer = lengthened(outer, garment.until, garment.flare, body, cage, cage_triangles, rig, is_top)
        cloth = together(outer, inner)
        under = np.arange(len(cloth.quads)) >= len(outer.quads)
    return cloth, under, scales


def export(name, garment, options, rig, cage, cage_of, cage_normals, skin, body, cage_triangles):
    cloth, under, scales = cut_out(garment, options.outfits, rig, cage, cage_of, body, cage_triangles)
    points, quads, influence = cloth.points, cloth.quads, cloth.influence
    references, weights = cloth.references, cloth.weights
    used = points
    on_cage = np.einsum("vk,vkc->vc", weights, cage[references])
    offsets = (points - on_cage) / (DECIMETRE * axis_factors(cage, scales))
    if garment.follows and garment.skirt is None:
        distance, near = cKDTree(cage).query(points, k=NEAR_SKIN)
        share = 1.0 / np.maximum(distance, 1e-3) ** 2
        near_by = np.einsum("vk,vkj->vj", share / share.sum(axis=1, keepdims=True), rig[near])
        arms = np.clip(body.on_arms(influence) * 2.0, 0.0, 1.0)[:, None]
        influence = near_by + (influence - near_by) * arms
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
        else:
            hung = waistband_on_skin(hung, quads, body)
        offsets = offsets + (hung - points) / (DECIMETRE * axis_factors(cage, scales))
        points = hung
    panels = PanelFinder(cloth.points, quads, cloth.corners, cloth.influence, body, is_top).panels()
    spanned = None
    if drapes and is_top:
        chest = chest_that_spans(points, influence, body)
        ways, beside = out_of_the_trunk(points, chest), four_beside(quads, len(points))
        spanned = chest_spanned(points, chest, ways, beside)
    corners, side, origins = packed(panels, cloth.corners, None if spanned is None else spanned[quads])
    panel_of = np.empty(len(quads), dtype=int)
    for number, panel in enumerate(panels):
        panel_of[panel.quads] = number
    rims = rims_by_kind(points, quads, body.on_arms(influence), is_top)
    is_laid = np.array([panel.place != Place.ELSEWHERE for panel in panels])[panel_of]
    pattern = None if spanned is None else Pattern(quads, corners, is_laid)
    sampled, quads_before = cloth.sampled, quads
    if garment.refine:
        stencils, quads = subdivide(len(used), quads)
        corners, sampled = subdivide_corners(corners), subdivide_corners(sampled)
        panel_of, under = np.repeat(panel_of, 4), np.repeat(under, 4)
        rims = rims_by_kind(stencils @ points, quads, np.asarray(stencils @ body.on_arms(influence)), is_top)
    else:
        stencils = csr_matrix(np.eye(len(used)))
    sources, uvs, triangles = render_vertices(quads, corners)
    surface = stencils @ points
    carried = np.asarray(stencils @ influence)
    mesh = trimesh.Trimesh(surface, sources[triangles], process=False)
    normals = np.array(mesh.vertex_normals)
    joints, joint_weights = strongest(carried)
    under_influence, away = skin_under(surface, normals, quads, carried, body)
    skin_joints, skin_weights = strongest(under_influence)
    armpits = in_armpits(skin[0], body)
    dip = np.where(armpits, ARMPIT_DIP, LOOSE_DIP) if drapes else np.full(len(armpits), DIP)
    room = room_under(skin[0], skin[1], mesh, dip)
    hidden = covered_skin(room, skin[2], garment.reach, garment.margin)
    beneath = covered_skin(room, skin[2], garment.reach, 0)
    if drapes and is_top:
        hidden &= ~seen_through_openings(skin[0], mesh, room)
    folder = options.out / "garments"
    folder.mkdir(parents=True, exist_ok=True)
    paint_garment(folder / name, garment, options.outfits, mesh, quads, corners, sampled, under, panel_of, side, rims)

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
    writer.add("renderUvs", uvs)
    writer.add("triangles", triangles.astype(np.uint16))
    writer.add("clothSide", np.array([side], dtype=np.float32))
    writer.add("panelPlaces", np.array([panel.place for panel in panels], dtype=np.uint8))
    writer.add("panelOrigins", origins.astype(np.float32))
    if pattern is not None:
        pattern.add(writer, spanned, garment.refine, uvs, sources, triangles)
    writer.add("covered", np.packbits(hidden, bitorder="little"))
    if (beneath != hidden).any():
        writer.add("under", np.packbits(beneath, bitorder="little"))
    if garment.loose is not None and is_top:
        writer.add("holds", np.where(spans > 0.0, HOLD_SPANNING, 0).astype(np.uint8))
        fit = BroadFit(points, references, weights, cage, cage_normals)
        fit.hang_top(body, body.on_arms(rig), spans)
        add_broad_fit(writer, fit, axis_factors(cage, scales))
    if garment.skirt is not None:
        fit = BroadFit(points, references, weights, cage, cage_normals)
        fit.hang_skirt(body.on_arms(rig))
        holds = np.zeros(len(points), dtype=np.uint8)
        holds[fit.vertices[fit.hold > 127]] = HOLD_SPANNING
        writer.add("holds", holds)
        add_broad_fit(writer, fit, axis_factors(cage, scales))
    still = under_others(points, quads_before, len(points))
    faces = np.einsum("vk,vkc->vc", weights, cage_normals[references])
    faces /= np.maximum(np.linalg.norm(faces, axis=1, keepdims=True), 1e-9)
    moves = widened(points, np.einsum("vk,vkc->vc", weights, cage[references]), faces,
                    np.maximum(held(points, body, is_top), still))
    writer.add("widens", (moves / axis_factors(cage, scales)).astype(np.float32))
    if drapes and is_top:
        spanning = np.flatnonzero(chest > 0.01)
        writer.add("ironedVertices", spanning.astype(np.uint16))
        writer.add("ironedHold", np.round(chest[spanning] * 255).astype(np.uint8))
        writer.add("ironedBeside", beside[spanning].astype(np.uint16))
        writer.add("ironedWays", ways[spanning].astype(np.float32))
    if garment.loose is not None:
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

    _, arrays = read_anny(options.anny)
    cage = to_engine(arrays["templateVertices"]).astype(np.float64)
    quads, _ = quads_of(arrays["faces"], arrays["faceTextureCoordinates"])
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
    rig = standing.influence[: len(cage)]
    bound = Body(cage, quads, bytes(body["joints"][:, 0]).decode().split("\n"), skin)
    (options.out / "garments").mkdir(parents=True, exist_ok=True)
    for name in options.names:
        if name in CRAFTED:
            CRAFTED[name](name, bound, rig, options.out / "garments")
            continue
        export(name, GARMENTS[name], options, rig, cage, cage_of, skin[1][: len(cage)], skin, standing, bound.triangles)


if __name__ == "__main__":
    main()
