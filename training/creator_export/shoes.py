"""Models shoes around the template body's left foot and paints them.

A shoe is made of sheets: its upper, from the edge of the sole to the opening for the foot and to the ridge over the
toes, the rim and lining of the opening, a tongue, laces with a bow, a sole and a sock. Places are in metres: x to the
body's left, y up from the floor the bare foot stands on, z forwards from the ankle.
"""

import dataclasses

import cv2
import numpy as np
from scipy.spatial import cKDTree

from landmarks import smoothstep
from sheets import Cage, Chart, Surface, bumps, curve, grain, spread

SIZE = 1024
AROUND, UP = 21, 8
RIM = ((0.35, 0.55), (0.95, 0.60), (1.70, 0.10), (1.90, -1.00), (1.95, -2.60))
UPPER, RIMS, TONGUE, LACES, SOLE, TREAD, SOCK = range(7)
CHARTS = {
    "lateral": Chart(0, 0, 1024, 300),
    "medial": Chart(0, 300, 1024, 600),
    "lateral_rim": Chart(0, 600, 512, 650),
    "medial_rim": Chart(512, 600, 1024, 650),
    "sole": Chart(0, 650, 1024, 762),
    "tread": Chart(0, 762, 560, 1024),
    "tongue": Chart(560, 762, 780, 1024),
    "laces": Chart(780, 762, 1024, 842),
    "sock": Chart(780, 842, 1024, 1024),
}

LATERAL_EDGE = (
    (0.2260, -0.0555), (0.2400, -0.0525), (0.2520, -0.0415), (0.2590, -0.0220), (0.2615, 0.0050), (0.2630, 0.0350),
    (0.2675, 0.0680), (0.2730, 0.1000), (0.2735, 0.1280), (0.2680, 0.1530), (0.2560, 0.1750), (0.2370, 0.1945),
    (0.2110, 0.2045),
)
MEDIAL_EDGE = (
    (0.2260, -0.0555), (0.2120, -0.0525), (0.2000, -0.0415), (0.1920, -0.0220), (0.1890, 0.0050), (0.1880, 0.0350),
    (0.1825, 0.0680), (0.1745, 0.1000), (0.1715, 0.1280), (0.1725, 0.1530), (0.1785, 0.1770), (0.1910, 0.1965),
    (0.2110, 0.2045),
)
RIDGE_PLACES = (0.058, 0.075, 0.090, 0.105, 0.120, 0.140, 0.160, 0.175, 0.190, 0.2045)
RIDGE_ACROSS = (0.2175, 0.2090, 0.2045, 0.2010, 0.1990, 0.1985, 0.2015, 0.2050, 0.2085, 0.2110)
RIDGE_BENDS = 0.031


@dataclasses.dataclass(frozen=True)
class Design:
    """The shape of a shoe: the opening's edge on either side from the heel to the front corner, where the throat ends,
    how high the ridge is at `RIDGE_PLACES`, how thick the rim is, and the sole."""

    lateral_collar: tuple
    medial_collar: tuple
    throat_end: float
    throat_half_width: float
    ridge: tuple
    rim: float
    throat_rim: float
    ground: float
    wall_places: tuple
    wall_heights: tuple
    flare: float
    heel_block: float
    toe_longer: float
    eyelets: int
    lace_width: float
    lace_thickness: float
    tongue_thickness: float
    tongue_top: tuple


TRAINER = Design(
    lateral_collar=((0.2260, 0.069, -0.0510), (0.2440, 0.064, -0.0430), (0.2585, 0.056, -0.0230), (0.2645, 0.053, 0.0000),
                    (0.2625, 0.057, 0.0230), (0.2545, 0.070, 0.0440), (0.2395, 0.084, 0.0590)),
    medial_collar=((0.2260, 0.069, -0.0510), (0.2070, 0.064, -0.0430), (0.1910, 0.057, -0.0230), (0.1835, 0.055, 0.0000),
                   (0.1845, 0.059, 0.0230), (0.1905, 0.071, 0.0440), (0.1985, 0.084, 0.0590)),
    throat_end=0.116,
    throat_half_width=0.0165,
    ridge=(0.0890, 0.0775, 0.0685, 0.0600, 0.0535, 0.0475, 0.0440, 0.0400, 0.0310, 0.0120),
    rim=0.0042,
    throat_rim=0.0012,
    ground=-0.0150,
    wall_places=(-0.06, 0.00, 0.06, 0.12, 0.17, 0.205),
    wall_heights=(0.0120, 0.0095, 0.0060, 0.0030, 0.0050, 0.0105),
    flare=0.0062,
    heel_block=0.0,
    toe_longer=0.0,
    eyelets=6,
    lace_width=0.0066,
    lace_thickness=0.0022,
    tongue_thickness=0.0058,
    tongue_top=((0.2180, 0.0930, 0.0560), (0.2180, 0.1040, 0.0525), (0.2180, 0.1120, 0.0515)),
)
DERBY = Design(
    lateral_collar=((0.2260, 0.062, -0.0490), (0.2430, 0.058, -0.0415), (0.2565, 0.050, -0.0225), (0.2620, 0.047, 0.0000),
                    (0.2610, 0.051, 0.0230), (0.2535, 0.064, 0.0440), (0.2370, 0.0805, 0.0605)),
    medial_collar=((0.2260, 0.062, -0.0490), (0.2080, 0.058, -0.0415), (0.1925, 0.051, -0.0225), (0.1860, 0.049, 0.0000),
                   (0.1865, 0.053, 0.0230), (0.1925, 0.065, 0.0440), (0.2005, 0.0805, 0.0605)),
    throat_end=0.104,
    throat_half_width=0.0110,
    ridge=(0.0860, 0.0755, 0.0665, 0.0580, 0.0515, 0.0450, 0.0405, 0.0360, 0.0275, 0.0100),
    rim=0.0016,
    throat_rim=0.0010,
    ground=-0.0150,
    wall_places=(-0.06, 0.02, 0.03, 0.12, 0.17, 0.215),
    wall_heights=(-0.0010, -0.0010, -0.0010, -0.0010, -0.0005, 0.0005),
    flare=0.0048,
    heel_block=0.0075,
    toe_longer=0.009,
    eyelets=4,
    lace_width=0.0032,
    lace_thickness=0.0026,
    tongue_thickness=0.0030,
    tongue_top=((0.2185, 0.0880, 0.0585), (0.2185, 0.0950, 0.0560), (0.2185, 0.1000, 0.0550)),
)


@dataclasses.dataclass
class Shoe:
    """A modelled left shoe: its cage, how far along the foot each vertex bends with the toes, which vertices follow the
    leg's skin like a sock, what the painter wants to know about every vertex, and which are part of the tied bow."""

    points: np.ndarray
    quads: np.ndarray
    corners: np.ndarray
    parts: np.ndarray
    is_sock: np.ndarray
    along: np.ndarray
    height: np.ndarray
    from_opening: np.ndarray
    from_throat: np.ndarray
    is_bow: np.ndarray


class Last:
    """The curves a shoe is built on."""

    def __init__(self, design):
        self.design = design
        z = np.array(RIDGE_PLACES)
        self.ridge = lambda at: np.stack(
            [np.interp(at, z, RIDGE_ACROSS), curve_through(z, design.ridge, at), at], axis=-1
        )
        places = np.linspace(0, 1, AROUND)
        self.places = places
        self.corner, self.end = 9, 14
        self.edges, self.tops = [], []
        for edge, collar, sign in ((LATERAL_EDGE, design.lateral_collar, 1.0), (MEDIAL_EDGE, design.medial_collar, -1.0)):
            plan = curve(np.array(edge), places)
            plan[:, 1] += design.toe_longer * smoothstep(0.13, 0.205, plan[:, 1])
            wall = np.interp(plan[:, 1], design.wall_places, design.wall_heights)
            self.edges.append(np.stack([plan[:, 0], wall - 0.003, plan[:, 1]], axis=1))
            self.tops.append(self._top(np.array(collar), sign))

    def _top(self, collar, sign):
        """The upper edge of the upper: around the opening, along the throat, then on the ridge to the toes."""
        design = self.design
        top = np.empty((AROUND, 3))
        top[: self.corner + 1] = curve(collar, np.linspace(0, 1, self.corner + 1))
        throat = np.linspace(collar[-1][2], design.throat_end, self.end - self.corner + 1)[1:]
        share = (throat - collar[-1][2]) / (design.throat_end - collar[-1][2])
        aside = design.throat_half_width * np.sqrt(np.maximum(1.0 - share**5, 0.0))
        places = self.ridge(throat)
        places[:, 0] += sign * aside
        places[:, 1] -= aside**2 / (2 * RIDGE_BENDS)
        top[self.corner + 1 : self.end + 1] = places
        toes = np.linspace(design.throat_end, 0.176 + design.toe_longer * 0.6, AROUND - self.end)[1:]
        top[self.end + 1 :] = self.ridge(toes)
        return top

    def upper(self, side):
        """The upper's outer surface by row, from the sole up, and column, from the heel to the toes."""
        edge, top = self.edges[side], self.tops[side]
        plan = np.gradient(edge[:, [0, 2]], axis=0)
        sign = 1.0 if side == 0 else -1.0
        out = np.stack([plan[:, 1], np.zeros(AROUND), -plan[:, 0]], axis=1) * sign
        out /= np.linalg.norm(out, axis=1, keepdims=True)
        out[0], out[-1] = (0.0, 0.0, -1.0), (0.0, 0.0, 1.0)
        round_ = np.interp(self.places, (0.0, 0.25, 0.45, 0.62, 0.80, 1.0), (0.0, 0.15, 0.45, 0.85, 1.0, 1.0))[:, None]
        swell = np.interp(self.places, (0.0, 0.12, 0.30, 0.50, 0.70, 1.0), (5.0, 4.5, 3.5, 1.5, 0.8, 0.0))[:, None]
        rows = []
        for v in np.linspace(0, 1, UP):
            angle = v * np.pi / 2
            level = edge + (top - edge) * v
            bent = edge + (top - edge) * np.array([1 - np.cos(angle), np.sin(angle) ** 0.88, 1 - np.cos(angle)])
            rows.append(level + (bent - level) * round_ + out * (swell * 0.001 * np.sin(np.pi * v**0.75)))
        return np.array(rows)


def curve_through(z, heights, at):
    from scipy.interpolate import PchipInterpolator

    return PchipInterpolator(z, heights)(at)


def fit_over(points, quads, skin, normals, least):
    """`points` pushed out until they are `least` off the skin, evenly around where they were pushed."""
    tree = cKDTree(skin)
    for _ in range(4):
        near = tree.query(points)[1]
        height = ((points - skin[near]) * normals[near]).sum(axis=1)
        pushes = normals[near] * np.maximum(least - height, 0.0)[:, None]
        points = points + spread(pushes, quads, 4)
    return points


def tube(cage, path, ups, width, thickness, chart, start=0.0, end=1.0, taper=None):
    """A lace along `path`, flat towards `ups`."""
    along = np.gradient(path, axis=0)
    along /= np.linalg.norm(along, axis=1, keepdims=True)
    across = np.cross(along, ups)
    across /= np.linalg.norm(across, axis=1, keepdims=True)
    ups = np.cross(across, along)
    sizes = np.ones(len(path)) if taper is None else taper
    rings = []
    for x, y in ((-0.5, -0.5), (0.5, -0.5), (0.5, 0.5), (-0.5, 0.5)):
        rings.append(path + across * (x * width * 1.35 * sizes)[:, None] + ups * (y * thickness * 1.35 * sizes)[:, None])
    grid = cage.add(np.array(rings))
    cage.sheet(np.concatenate([grid, grid[:1]]), chart, LACES, u=np.linspace(start, end, len(path)))
    return grid


def sock_rings(skin_mesh, low, high, rows, columns):
    """Rings around the leg just off its skin."""
    import trimesh

    caster = trimesh.ray.ray_pyembree.RayMeshIntersector(skin_mesh)
    angles = np.linspace(0, 2 * np.pi, columns, endpoint=False)
    ways = np.stack([np.sin(angles), np.zeros(columns), np.cos(angles)], axis=1)
    rings = []
    for height in np.linspace(low, high, rows):
        middle = np.array([0.2215, height, np.interp(height, (0.03, 0.08, 0.16), (0.020, 0.008, -0.004))])
        places, rays, _ = caster.intersects_location(np.tile(middle, (columns, 1)), ways, multiple_hits=False)
        ring = np.empty((columns, 3))
        ring[rays] = places
        rings.append(ring)
    return np.array(rings)


def model(design, skin, normals, faces, sock_top):
    """Builds a shoe over the skin of the left foot, whose height is measured from the floor."""
    import trimesh

    cage = Cage(SIZE)
    last = Last(design)
    along, height, opening = {}, {}, {}
    halves = [last.upper(0), last.upper(1)]
    grids = []
    for side, half in enumerate(halves):
        grid = cage.add(half)
        if side == 1:
            grid[:, 0], grid[:, -1] = grids[0][:, 0], grids[0][:, -1]
            grid[-1, last.end :] = grids[0][-1, last.end :]
        lengths = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(half[2], axis=0), axis=1))])
        rise = np.concatenate([np.zeros((1, AROUND)), np.cumsum(np.linalg.norm(np.diff(half, axis=0), axis=2), axis=0)])
        for row in range(UP):
            for column in range(AROUND):
                at = grid[row, column]
                along[at], height[at] = lengths[column], rise[row, column]
                opening[at] = rise[-1, column] - rise[row, column] if column <= last.end else 1.0
        chart = CHARTS["lateral" if side == 0 else "medial"]
        cage.sheet(grid[::-1], chart, UPPER, flip=side == 1, u=lengths / lengths[-1],
                   v=1 - np.median(rise / np.maximum(rise[-1], 1e-6), axis=1)[::-1])
        grids.append(grid)
    points, quads, _, _ = cage.finish()
    fitted = fit_over(points, quads, skin, normals, 0.0046)
    cage.points = list(fitted)
    halves = [fitted[grid] for grid in grids]

    inner = []
    for side, (half, grid) in enumerate(zip(halves, grids)):
        columns = last.end + 1
        rise = half[-1] - half[-2]
        rise /= np.linalg.norm(rise, axis=1, keepdims=True)
        ahead = np.gradient(half[-1], axis=0)
        out = np.cross(ahead, rise) * (-1.0 if side == 0 else 1.0)
        out /= np.linalg.norm(out, axis=1, keepdims=True)
        out[0] = (0.0, 0.0, -1.0)
        thick = np.interp(np.arange(AROUND), (0, last.corner - 1, last.corner + 1, last.end), (1, 1, 0, 0))
        thick = design.throat_rim + (design.rim - design.throat_rim) * thick
        rows = [grid[-1, :columns]]
        for inwards, upwards in RIM:
            ring = half[-1] - out * (inwards * thick)[:, None] + rise * (upwards * np.maximum(thick, 0.0022))[:, None]
            ring = cage.add(ring[:columns])
            if side == 1:
                ring[0] = inner[len(rows)][0]
            rows.append(ring)
        if side == 0:
            inner = rows
        chart = CHARTS["lateral_rim" if side == 0 else "medial_rim"]
        cage.sheet(np.array(rows)[::-1], chart, RIMS, flip=side == 1)

    add_sole(cage, design, last)
    add_tongue(cage, design, last)
    add_laces(cage, design, last, halves)
    first_of_bow = len(cage.points)
    add_bow(cage, design, last)

    first_of_sock = len(cage.points)
    rings = sock_rings(trimesh.Trimesh(skin, faces, process=False), 0.034, sock_top, 9, 18)
    grid = cage.add(rings)
    cage.sheet(np.concatenate([grid, grid[:, :1]], axis=1), CHARTS["sock"], SOCK)

    points, quads, corners, parts = cage.finish()
    count = len(points)
    fill = lambda values, rest: np.array([values.get(at, rest) for at in range(count)])
    throat = np.concatenate([half[-1, last.corner : last.end + 1] for half in halves])
    return Shoe(points, quads, corners, parts, np.arange(count) >= first_of_sock, fill(along, 0.0), fill(height, 0.0),
                fill(opening, 1.0), cKDTree(throat).query(points)[0],
                (np.arange(count) >= first_of_bow) & (np.arange(count) < first_of_sock))


def add_sole(cage, design, last):
    lateral, medial = last.edges
    ring = np.concatenate([lateral, medial[-2:0:-1]])
    plan = np.roll(ring, -1, axis=0) - np.roll(ring, 1, axis=0)
    out = np.stack([plan[:, 2], np.zeros(len(ring)), -plan[:, 0]], axis=1)
    out /= np.linalg.norm(out, axis=1, keepdims=True)
    z = ring[:, 2]
    toe = 0.2045 + design.toe_longer
    ground = design.ground + 0.0095 * smoothstep(0.140, toe + 0.010, z) ** 1.3 + 0.0025 * smoothstep(-0.040, -0.062, z)
    ground = ground + design.heel_block * smoothstep(0.012, 0.018, z) * (1.0 - smoothstep(0.060, 0.100, z))
    wall = ring[:, 1] + 0.003
    tall = wall - ground
    flare = design.flare
    level = lambda outwards, y: ring * [1, 0, 1] + out * outwards + np.stack([0 * z, y, 0 * z], axis=1)
    if design.heel_block > 0:
        profile = [(-0.0030, 1.0), (flare - 0.0010, 1.0), (flare, 0.86), (flare, 0.58), (flare - 0.0012, 0.50),
                   (flare - 0.0014, 0.10), (flare - 0.0022, 0.0)]
    else:
        profile = [(-0.0030, 1.03), (flare * 0.55, 1.0), (flare * 0.95, 0.88), (flare * 1.10, 0.55), (flare * 0.95, 0.26),
                   (flare * 0.85, 0.08), (flare * 0.45, 0.0)]
    rows = [cage.add(level(outwards, ground + tall * share)) for outwards, share in profile]
    grid = np.array(rows)
    lengths = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(np.concatenate([ring, ring[:1]]), axis=0), axis=1))])
    shares = np.array([share for _, share in profile])
    cage.sheet(np.concatenate([grid, grid[:, :1]], axis=1), CHARTS["sole"], SOLE, u=lengths / lengths[-1],
               v=np.linspace(0, 1, len(profile)) * 0.3 + (1 - shares / shares[0]) * 0.7)
    inner = cage.add(level(-0.0070, ground))
    places = {}

    def uv(at):
        x, _, forwards = cage.points[at]
        return CHARTS["tread"].at((forwards + 0.066) / (0.290), (x - 0.160) / 0.125, SIZE)

    def fill(*vertices):
        cage.quad(list(vertices), [uv(at) for at in vertices], TREAD)

    count = len(ring)
    for column in range(count):
        after = (column + 1) % count
        fill(grid[-1, after], grid[-1, column], inner[column], inner[after])
    middle = AROUND - 1
    for column in range(1, middle):
        left, right = cage.points[inner[column]], cage.points[inner[count - column]]
        between = cage.add([left + (right - left) * share for share in (0.25, 0.5, 0.75)])
        places[column] = [inner[column], *between, inner[count - column]]
    for column in range(1, middle - 1):
        for step in range(4):
            fill(places[column + 1][step], places[column][step], places[column][step + 1], places[column + 1][step + 1])
    heel, toe_row = places[1], places[middle - 1]
    fill(inner[0], heel[2], heel[1], heel[0])
    fill(inner[0], heel[4], heel[3], heel[2])
    fill(inner[middle], toe_row[0], toe_row[1], toe_row[2])
    fill(inner[middle], toe_row[2], toe_row[3], toe_row[4])


def add_tongue(cage, design, last):
    places = np.linspace(design.throat_end + 0.008, 0.066, 6)
    path = np.concatenate([last.ridge(places) - [0, 0.0026 + design.tongue_thickness * 0.4, 0], design.tongue_top])
    ahead = np.gradient(path, axis=0)
    ahead /= np.linalg.norm(ahead, axis=1, keepdims=True)
    outwards = np.cross(ahead, [1.0, 0.0, 0.0])
    outwards /= np.linalg.norm(outwards, axis=1, keepdims=True)
    outwards *= np.where(outwards[:, 1:].sum(axis=1, keepdims=True) < 0, -1.0, 1.0)
    share = np.linspace(0, 1, len(path))
    half = np.interp(share, (0, 0.3, 0.8, 1.0), (0.010, 0.0165, 0.0215, 0.0175)) * (design.throat_half_width / 0.0165) ** 0.4
    thick = np.interp(share, (0, 0.55, 1.0), (0.4, 0.55, 1.0)) * design.tongue_thickness
    loops = []
    for index, middle in enumerate(path):
        loop = []
        for x, up in ((-1, 0.5), (-0.6, 1), (0, 1), (0.6, 1), (1, 0.5), (0.98, 0), (0.55, -0.1), (0, -0.1), (-0.55, -0.1), (-0.98, 0)):
            aside = x * half[index]
            loop.append(middle + [aside, 0, 0] + outwards[index] * (up * thick[index] - aside**2 / (2 * RIDGE_BENDS)))
        loops.append(loop)
    grid = cage.add(np.array(loops))
    cage.sheet(np.concatenate([grid, grid[:, :1]], axis=1), CHARTS["tongue"], TONGUE)
    end = grid[-1]
    chart = CHARTS["tongue"]
    for step in range(4):
        vertices = [end[9 - step], end[8 - step], end[step + 1], end[step]]
        uvs = [chart.at((step + (k in (1, 2))) / 10.0, 0.97 + 0.03 * (k < 2), SIZE) for k in range(4)]
        cage.quad(vertices, uvs, TONGUE)


def add_laces(cage, design, last, halves):
    chart = CHARTS["laces"]
    columns = np.linspace(last.corner + 0.15, last.end - 0.75, design.eyelets)

    def eyelet(side, row):
        """The place of an eyelet and the way out of the shoe there."""
        half, column = halves[side], columns[row]
        low, share = int(column), column - int(column)
        at = lambda level: half[level, low] * (1 - share) + half[level, low + 1] * share
        rise = at(UP - 1) - at(UP - 2)
        rise /= np.linalg.norm(rise)
        ahead = half[UP - 1, low + 1] - half[UP - 1, low]
        out = np.cross(ahead, rise) * (-1.0 if side == 0 else 1.0)
        out /= np.linalg.norm(out)
        return at(UP - 1) - rise * 0.0062, out

    def crossing(start, end, over):
        (a, out_a), (b, out_b) = start, end
        crest = last.ridge(np.array((a[2] + b[2]) / 2)) + [0, 0.0024 + over, 0]
        lift = design.lace_thickness * 0.8
        path = np.array([
            a - out_a * 0.0012, a + out_a * lift, a * 0.62 + crest * 0.38 + out_a * (lift + 0.0016), crest,
            b * 0.62 + crest * 0.38 + out_b * (lift + 0.0016), b + out_b * lift, b - out_b * 0.0012,
        ])
        ups = np.array([out_a, out_a, out_a + [0, 0.7, 0], [0, 0.93, 0.36], out_b + [0, 0.7, 0], out_b, out_b])
        tube(cage, path, ups, design.lace_width, design.lace_thickness, chart, 0.0, 0.62)

    rows = design.eyelets
    crossing(eyelet(0, rows - 1), eyelet(1, rows - 1), 0.0)
    for row in range(rows - 1):
        crossing(eyelet(0, row + 1), eyelet(1, row), 0.0004)
        crossing(eyelet(1, row + 1), eyelet(0, row), 0.0004 + design.lace_thickness)


def add_bow(cage, design, last):
    """Two loops and two ends, tied over the first eyelets."""
    chart = CHARTS["laces"]
    z = 0.0690
    knot = last.ridge(np.array(z)) + [0, 0.0055 + design.lace_thickness, 0.002]
    up = np.array([0.0, 0.85, 0.53])
    width, thickness = design.lace_width * 0.86, design.lace_thickness * 0.9
    tube(cage, knot + np.array([[-0.0052, -0.0020, 0], [-0.0026, 0.0008, 0], [0, 0.0014, 0], [0.0026, 0.0008, 0], [0.0052, -0.0020, 0]]),
         np.tile(up, (5, 1)), width * 1.3, thickness * 1.7, chart, 0.0, 0.1)
    for sign in (-1.0, 1.0):
        loop = np.array([
            [0.002, 0.0, 0.0], [0.011, 0.0016, 0.0030], [0.022, -0.0035, 0.0085], [0.031, -0.0125, 0.0150], [0.0345, -0.0175, 0.0215],
            [0.0290, -0.0135, 0.0245], [0.0190, -0.0045, 0.0195], [0.0090, 0.0002, 0.0090], [0.0015, -0.0006, 0.0015],
        ]) * [sign, 1, 1]
        out = np.stack([loop[:, 0] / 0.031, np.full(len(loop), 0.8), np.full(len(loop), 0.5)], axis=1)
        tube(cage, knot + loop, out, width, thickness, chart, 0.05, 0.75)
        end = np.array([
            [0.001, -0.0004, 0.002], [0.0075, 0.0002, 0.0110], [0.0145, -0.0036, 0.0210], [0.0190, -0.0085, 0.0310], [0.0205, -0.0130, 0.0390],
        ]) * [sign, 1, 1]
        out = np.stack([end[:, 0] / 0.031, np.full(len(end), 0.85), np.full(len(end), 0.4)], axis=1)
        tube(cage, knot + end, out, width * 0.95, thickness, chart, 0.3, 0.7, np.array([1, 1, 1, 0.95, 0.75]))


class Canvas:
    """Colours and relief painted over a shoe, layer by layer."""

    def __init__(self, shoe, blockers):
        self.surface = Surface(shoe.points, shoe.quads, shoe.corners, SIZE)
        known = [shoe.points, shoe.along[:, None], shoe.height[:, None], shoe.from_opening[:, None], shoe.from_throat[:, None]]
        known = self.surface.of_cage(np.concatenate(known, axis=1))
        self.places = known[..., :3]
        self.x, self.y, self.z, self.along, self.rise, self.opening, self.throat = np.moveaxis(known, 2, 0) * 1000
        self.shade = self.surface.occlusion(blockers)
        self.colour = np.zeros((SIZE, SIZE, 3))
        self.relief = np.zeros((SIZE, SIZE))
        rows, columns = np.mgrid[0:SIZE, 0:SIZE] + 0.5
        self.of_chart = {}
        for name, chart in CHARTS.items():
            inside = (columns >= chart.left) & (columns < chart.right) & (rows >= chart.top) & (rows < chart.bottom)
            u = (columns - chart.left) / (chart.right - chart.left)
            v = (rows - chart.top) / (chart.bottom - chart.top)
            self.of_chart[name] = inside, np.clip(u, 0, 1), np.clip(v, 0, 1)

    def on(self, *names):
        return np.any([self.of_chart[name][0] for name in names], axis=0)

    def paint(self, where, colour):
        share = np.asarray(where, dtype=float)[..., None]
        self.colour = self.colour * (1 - share) + np.asarray(colour, dtype=float) * share

    def seam(self, distance, where, inset, thread, dash=2.6):
        """A row of stitches `inset` millimetres inside of the edge where `distance` is 0, both in millimetres."""
        down, across = np.gradient(cv2.GaussianBlur(distance, (0, 0), 2.0))
        size = np.maximum(np.hypot(across, down), 1e-6)
        scale = 1000 * np.linalg.norm(np.gradient(self.places, axis=1), axis=2)
        rows, columns = np.mgrid[0:SIZE, 0:SIZE]
        phase = (rows * across - columns * down) / size * np.median(scale[where]) / dash
        line = np.exp(-(((distance + inset) / 0.34) ** 2)) * where
        dashes = 0.35 + 0.65 * smoothstep(-0.55, 0.0, np.cos(2 * np.pi * phase))
        self.relief += 0.00022 * line * dashes - 0.00016 * np.exp(-(((distance + inset) / 0.8) ** 2)) * where
        self.paint(line * dashes * 0.85, thread)

    def finish(self, path):
        from PIL import Image

        shade = (0.30 + 0.70 * np.clip(self.shade * 1.15, 0, 1) ** 0.9)[..., None]
        hollow = self.relief - cv2.GaussianBlur(self.relief, (0, 0), 4.0)
        shade = shade * np.clip(1.0 + hollow[..., None] * 900.0, 0.72, 1.12)
        Image.fromarray(np.uint8(np.clip(self.colour * shade, 0, 255))).save(f"{path}_diffuse.jpg", quality=90, optimize=True)
        relief = cv2.GaussianBlur(self.relief, (0, 0), 0.6)
        Image.fromarray(bumps(relief, self.places)).save(f"{path}_normal.jpg", quality=92, optimize=True)


def inside_of(distance, soft=0.5):
    return 1.0 - smoothstep(-soft, soft, distance)


def paint_sock(canvas, colour, period):
    where, u, v = canvas.of_chart["sock"]
    ribs = 0.5 + 0.5 * np.cos(2 * np.pi * u * 330.0 / period)
    knit = 0.5 + 0.5 * np.cos(2 * np.pi * v * 125.0 / 1.4)
    canvas.paint(where, np.array(colour) * (0.80 + 0.20 * ribs * (0.7 + 0.3 * knit))[..., None])
    canvas.relief += where * (0.00045 * ribs + 0.00006 * knit)


def paint_laces(canvas, colour, weave):
    where, u, v = canvas.of_chart["laces"]
    twill = np.cos(2 * np.pi * (u * 26 + v * 8)) * np.cos(2 * np.pi * (u * 26 - v * 8))
    canvas.paint(where, np.array(colour) * (0.92 + 0.08 * twill)[..., None])
    canvas.relief += where * weave * twill


def paint_trainer(canvas):
    knit, suede, dark = np.array([118, 121, 125]), np.array([66, 69, 74]), np.array([44, 46, 50])
    x, y, z = canvas.x, canvas.y, canvas.z
    upper = canvas.on("lateral", "medial")
    rims = canvas.on("lateral_rim", "medial_rim")
    fine, broad = grain(SIZE, 0.8, 1), grain(SIZE, 14.0, 2)

    holes = np.sin(2 * np.pi * canvas.along / 2.6 + np.pi * (np.floor(canvas.rise / 1.5) % 2)) * np.sin(2 * np.pi * canvas.rise / 1.5 / 2)
    holes = smoothstep(0.30, 0.75, np.abs(holes))
    canvas.paint(upper, knit * (1.0 - 0.34 * holes + 0.03 * broad)[..., None])
    canvas.relief += upper * -0.00030 * holes

    toe = y - np.interp(z, (92, 110, 135, 160, 182, 205), (-4, 8, 21, 32, 47, 70))
    heel = z - np.interp(y, (0, 25, 50, 72), (14, 4, -14, -30))
    eyestay = canvas.throat - 14.0
    collar = canvas.opening - np.interp(z, (-60, 40, 62), (11, 9, 15))
    saddle = np.abs(z - (40 + 0.42 * y)) - (10.5 - 0.05 * y)
    lasting = canvas.rise - 9.0
    second = np.minimum(np.minimum(saddle, lasting), heel - 13.0)
    first = np.minimum(np.minimum(toe, heel), np.minimum(eyestay, collar))
    nap = (0.96 + 0.035 * fine + 0.05 * broad)[..., None]
    for distance, colour, thick in ((second, suede * 1.12, 0.00060), (first, suede, 0.00095)):
        canvas.paint(upper * inside_of(distance), colour * nap)
        canvas.relief *= 1.0 - upper * inside_of(distance)
        canvas.relief += upper * inside_of(distance, 0.45) * (thick + 0.00003 * fine)
        canvas.seam(distance, upper, 2.0, (150, 154, 160))
        canvas.seam(distance, upper, 4.2, (150, 154, 160))
    tab = np.maximum(np.abs(x - 226) - 9.0, z + 30.0)
    canvas.paint(upper * inside_of(tab), dark * nap)

    canvas.paint(rims, (128 + 5 * fine)[..., None] * np.array([1.0, 1.01, 1.04]))
    where, u, v = canvas.of_chart["tongue"]
    weave = np.sin(2 * np.pi * u * 40) * np.sin(2 * np.pi * v * 46)
    canvas.paint(where, knit * (0.94 - 0.22 * smoothstep(0.3, 0.8, np.abs(weave)))[..., None])
    canvas.relief += where * -0.00025 * smoothstep(0.3, 0.8, np.abs(weave))
    border = np.minimum(np.minimum(u, np.abs(0.45 - u)) * 110, (1 - v) * 110) - 6.0
    canvas.paint(where * inside_of(border), suede * nap)
    canvas.relief += where * inside_of(border) * 0.0006
    canvas.seam(border, where, 1.8, (150, 154, 160))
    paint_laces(canvas, (226, 224, 218), 0.00012)

    where = canvas.on("sole")
    ground = y + 15.0
    foam = np.array([229, 225, 216])
    canvas.paint(where, foam * (0.985 + 0.012 * grain(SIZE, 1.2, 3) + 0.010 * broad)[..., None])
    canvas.relief += where * 0.00005 * grain(SIZE, 1.5, 4)
    rubber = ground - (4.6 + 12.0 * smoothstep(181, 204, z))
    for level, depth in ((10.0, 0.0009), (13.5, 0.0006)):
        groove = np.exp(-(((ground - level - 3.0 * smoothstep(20, -50, z)) / 0.55) ** 2)) * where * (rubber > 1.0)
        canvas.relief -= depth * groove
        canvas.paint(groove * 0.35, foam * 0.55)
    canvas.paint(where * inside_of(rubber), np.array([47, 48, 51]) * (1 + 0.03 * fine)[..., None])
    canvas.relief += where * inside_of(rubber) * (0.0005 + 0.0005 * smoothstep(-0.2, 0.2, np.sin(2 * np.pi * canvas.of_chart["sole"][1] * 105)))

    where = canvas.on("tread")
    zigzag = np.sin(2 * np.pi * (z + 4.0 * np.abs(((x / 11.0) % 2) - 1)) / 8.5)
    lugs = smoothstep(-0.25, 0.10, zigzag)
    canvas.paint(where, np.array([52, 53, 56]) * (0.70 + 0.35 * lugs)[..., None])
    canvas.relief += where * 0.0016 * lugs
    paint_sock(canvas, (214, 214, 212), 3.4)


def paint_derby(canvas):
    brown = np.array([96, 56, 33])
    x, y, z = canvas.x, canvas.y, canvas.z
    upper = canvas.on("lateral", "medial")
    rims = canvas.on("lateral_rim", "medial_rim")
    fine, medium, broad = grain(SIZE, 0.9, 1), grain(SIZE, 3.0, 2), grain(SIZE, 26.0, 3)

    burnish = 1.0 - 0.34 * smoothstep(158, 206, z) - 0.24 * smoothstep(-22, -58, z)
    canvas.paint(upper, brown * (burnish * (1.0 + 0.055 * broad + 0.015 * medium))[..., None])
    canvas.relief += upper * (0.000016 * fine + 0.00002 * medium)
    for place, depth in ((108, 0.00030), (115, 0.00042), (122.5, 0.00036), (129, 0.00022)):
        bent = z - place - 5.0 * np.abs(x - 205) / 35.0 + 1.2 * grain(SIZE, 30.0, int(place))
        crease = np.exp(-((bent / 1.1) ** 2)) * smoothstep(16, 32, y) * upper
        canvas.relief -= depth * crease
        canvas.paint(crease * 0.25, brown * 0.62)

    cap = 152.0 + 0.10 * (y - 20) - z
    facing = np.minimum(canvas.throat - 17.0, z - np.interp(y, (0, 20, 45, 60, 80), (66, 68, 78, 90, 100)))
    counter = z - np.interp(y, (0, 25, 50, 62), (6, -6, -22, -34))
    top_line = canvas.opening - 5.0
    for distance, thick, rows in ((cap, 0.00075, (1.6, 3.6)), (facing, 0.00100, (1.8, 3.8)), (counter, 0.00060, (1.6,))):
        canvas.relief += upper * inside_of(distance, 0.35) * thick
        canvas.paint(upper * np.exp(-(((distance - 0.5) / 0.7) ** 2)) * 0.55, brown * 0.40)
        for inset in rows:
            canvas.seam(distance, upper, inset, (146, 100, 66), 2.0)
    canvas.seam(top_line, upper, 0.0, (146, 100, 66), 2.0)

    canvas.paint(rims, np.array([164, 122, 84]) * (1 + 0.02 * medium)[..., None])
    where, u, v = canvas.of_chart["tongue"]
    canvas.paint(where, brown * (0.92 + 0.04 * broad)[..., None])
    canvas.seam(np.minimum(np.minimum(u, np.abs(0.45 - u)) * 90, (1 - v) * 90) - 4.0, where, 0.0, (146, 100, 66), 2.0)
    canvas.relief += where * 0.000016 * fine
    paint_laces(canvas, (58, 36, 24), 0.00018)

    where = canvas.on("sole")
    ground = y + 15.0
    edge = np.array([45, 30, 22])
    canvas.paint(where, edge * (1 + 0.05 * medium)[..., None])
    layers = np.exp(-((((ground + 0.7) % 3.6 - 1.8) / 0.30) ** 2)) * (z < 17) * (ground < 11.5)
    canvas.relief -= where * 0.00025 * layers
    canvas.paint(where * layers * 0.5, edge * 0.45)
    where, u, v = canvas.of_chart["sole"]
    canvas.seam((0.16 - v) * 30.0, where, 0.0, (176, 136, 92), 3.0)
    where = canvas.on("tread")
    canvas.paint(where, np.array([150, 104, 66]) * (0.96 + 0.05 * broad)[..., None])
    canvas.paint(where * inside_of(z - 16.0, 0.8), np.array([48, 44, 42]))
    paint_sock(canvas, (52, 56, 66), 2.8)


DESIGNS = {"trainers": (TRAINER, paint_trainer), "leather_shoes": (DERBY, paint_derby)}
