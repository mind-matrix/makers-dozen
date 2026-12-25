"""Cuts new garments from the outfits: takes the sleeves off a top and lengthens tops and skirts."""

import dataclasses

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

from crafted import on_triangles
from finish import Rim, rims_by_kind
from panels import PanelFinder

ROW = 0.028
PLAIN_ABOVE_HEM = 0.05
"""How much of the cloth above an old hem may show its stitches, in metres."""
ARMHOLE_HEIGHTS = (0.372, 0.47)
ARMHOLE_WIDTHS = (0.140, 0.205)
ROUNDINGS = 12
LIP_HEIGHT = 0.006
LIP_WIDTH = 0.010
NOWHERE = -1.0
"""The place in an outfit's picture of cloth it does not show."""


@dataclasses.dataclass
class Cloth:
    """The cage of a garment: `points` at rest, `quads`, the texture coordinates `corners` of their corners in the
    outfit's texture, `sampled`, where each corner takes its picture from, `NOWHERE` when it is plain, and the binding
    of every point."""

    points: np.ndarray
    quads: np.ndarray
    corners: np.ndarray
    sampled: np.ndarray
    references: np.ndarray
    weights: np.ndarray
    influence: np.ndarray

    def only(self, quads):
        """The cloth with nothing but `quads`."""
        used, numbers = np.unique(self.quads[quads], return_inverse=True)
        return Cloth(self.points[used], numbers.reshape(-1, 4), self.corners[quads], self.sampled[quads],
                     self.references[used], self.weights[used], self.influence[used])


def width_at(height):
    """How wide a sleeveless top is at `height`, from its middle, in metres at rest: narrow on the shoulders, and round
    out to the sides under the arms."""
    share = np.clip((ARMHOLE_HEIGHTS[1] - height) / (ARMHOLE_HEIGHTS[1] - ARMHOLE_HEIGHTS[0]), 0.0, 1.0)
    width = ARMHOLE_WIDTHS[1] - (ARMHOLE_WIDTHS[1] - ARMHOLE_WIDTHS[0]) * np.sqrt(1.0 - share ** 2)
    return np.where(height > ARMHOLE_HEIGHTS[0], width, np.inf)


def on_armhole(points):
    """The place on the line of the armholes closest to each point, as seen from the front."""
    heights = np.linspace(*ARMHOLE_HEIGHTS, 200)
    line = np.concatenate([np.stack([np.linspace(0.40, ARMHOLE_WIDTHS[1], 100), np.full(100, ARMHOLE_HEIGHTS[0])], 1),
                           np.stack([width_at(heights + 1e-9), heights], 1),
                           np.stack([np.full(100, ARMHOLE_WIDTHS[0]), np.linspace(ARMHOLE_HEIGHTS[1], 0.60, 100)], 1)])
    _, near = cKDTree(line).query(np.stack([np.abs(points[:, 0]), points[:, 1]], axis=1))
    return np.stack([line[near, 0] * np.sign(points[:, 0]), line[near, 1], points[:, 2]], axis=1)


def on_forearms(cloth, quads, body):
    """Which of `quads` belong to pieces of `cloth` that nothing but arms hold, the lower ends of cut sleeves."""
    corners = cloth.quads[quads]
    sides = np.concatenate([corners[:, [k, (k + 1) % 4]] for k in range(4)])
    count = len(cloth.points)
    _, piece = connected_components(coo_matrix((np.ones(len(sides)), sides.T), (count, count)), directed=False)
    held = np.bincount(piece, body.on_arms(cloth.influence)) / np.bincount(piece)
    return held[piece[corners[:, 0]]] > 0.5


def sleeveless(cloth, body, cage, triangles):
    """`cloth` without its sleeves. The quads around the armholes end where the line of the armhole crosses the cloth,
    and so do their places in its picture."""
    is_top = True
    panels = PanelFinder(cloth.points, cloth.quads, cloth.corners, cloth.influence, body, is_top).panels()
    halves = np.concatenate([cloth.quads[:, [0, 1, 2]], cloth.quads[:, [0, 2, 3]]])
    laid = np.concatenate([cloth.corners[:, [0, 1, 2]], cloth.corners[:, [0, 2, 3]]])
    panel_of = np.empty(len(cloth.quads), dtype=int)
    for number, panel in enumerate(panels):
        panel_of[panel.quads] = number

    middles = cloth.points[cloth.quads].mean(axis=1)
    kept = np.flatnonzero(np.abs(middles[:, 0]) < width_at(middles[:, 1]))
    kept = kept[~on_forearms(cloth, kept, body)]
    top = cloth.only(kept)
    rim = np.unique(rims_by_kind(top.points, top.quads, np.zeros(len(top.points)), is_top)[Rim.ARMHOLE])
    ends = top.points[rim]
    for _ in range(ROUNDINGS):
        near, shares = on_triangles(on_armhole(ends), cloth.points, halves)
        ends = np.einsum("vk,vkc->vc", shares, cloth.points[near])
    top.points[rim] = ends
    top.references[rim], top.weights[rim] = on_triangles(ends, cage, triangles)
    place_of = dict(zip(rim, range(len(rim))))
    for index, quad in enumerate(top.quads):
        for corner in [corner for corner in range(4) if quad[corner] in place_of]:
            mine = np.flatnonzero(np.tile(panel_of == panel_of[kept[index]], 2))
            numbers = np.arange(3 * len(mine)).reshape(-1, 3)
            end = ends[[place_of[quad[corner]]]]
            near, shares = on_triangles(end, cloth.points[halves[mine]].reshape(-1, 3), numbers)
            top.corners[index, corner] = shares[0] @ laid[mine].reshape(-1, 2)[near[0]]
    top.sampled = top.corners.copy()
    return top


def without_lip(cloth, hem):
    """`cloth` without the narrow ring of quads that turns its hem, whose edges are `hem`, inwards; `None` when it has
    none."""
    touches = np.isin(cloth.quads, np.unique(hem)).sum(axis=1) >= 2
    heights = np.ptp(cloth.points[cloth.quads, 1], axis=1)
    lip = touches & (heights < LIP_HEIGHT)
    return cloth.only(np.flatnonzero(~lip)) if lip.sum() > 0.8 * len(hem) else None


def lengthened(cloth, until, flare, body, cage, triangles, rig, is_top):
    """`cloth` with its hem as low as `until`, in metres at rest, and wider by the share `flare` of each metre. Its last
    quads are new, and their place in the outfit's picture is nowhere, below 0."""
    hem_of = lambda one: rims_by_kind(one.points, one.quads, body.on_arms(one.influence), is_top)[Rim.HEM]
    open_ended = without_lip(cloth, hem_of(cloth))
    has_lip = open_ended is not None
    cloth = open_ended if has_lip else cloth
    edges = hem_of(cloth)
    hem = {tuple(edge) for edge in edges}
    level = cloth.points[edges, 1].mean()
    rows = max(int(round((level - until) / ROW)), 1)
    panels = PanelFinder(cloth.points, cloth.quads, cloth.corners, cloth.influence, body, is_top).panels()
    panel_of = np.empty(len(cloth.quads), dtype=int)
    for number, panel in enumerate(panels):
        panel_of[panel.quads] = number

    at_hem = np.unique(edges)
    number_of = {vertex: index for index, vertex in enumerate(at_hem)}
    starts = cloth.points[at_hem]
    centre = np.array([0.0, starts[:, 2].mean()])
    outwards = starts[:, [0, 2]] - centre
    girth = np.maximum(np.linalg.norm(outwards, axis=1, keepdims=True), 0.05)
    count = len(cloth.points)
    points, wider, drops = [cloth.points], [np.ones(len(starts))], [np.zeros(len(starts))]
    for row in range(1, rows + 1 + has_lip):
        is_lip = row > rows
        drop = (starts[:, 1] - until) * min(row / rows, 1.0)
        grown = 1.0 + flare * drop[:, None] / girth - (LIP_WIDTH / girth if is_lip else 0.0)
        wider.append(1.0 + flare * drop / girth.ravel())
        drops.append(drop + LIP_WIDTH * is_lip)
        sideways = centre + outwards * grown
        points.append(np.stack([sideways[:, 0], starts[:, 1] - drop, sideways[:, 1]], axis=1))
    vertex = lambda which, row: which if row == 0 else count + (row - 1) * len(at_hem) + number_of[which]

    sampled = cloth.sampled.copy()
    from_hem, _ = cKDTree(starts).query(cloth.points)
    sampled[from_hem[cloth.quads] < PLAIN_ABOVE_HEM] = NOWHERE
    new_quads, new_corners = [], []
    for index, quad in enumerate(cloth.quads):
        panel = panels[panel_of[index]]
        offset, back = panel.to_metres[:, 2], np.linalg.inv(panel.to_metres[:, :2])
        for side in range(4):
            a, b = quad[side], quad[(side + 1) % 4]
            if (min(a, b), max(a, b)) not in hem:
                continue
            laid = [panel.lay(cloth.corners[index, corner]) for corner in (side, (side + 1) % 4)]

            def corner(end, row):
                which = number_of[(a, b)[end]]
                return back @ (laid[end] * [wider[row][which], 1.0] + [0.0, drops[row][which]] - offset)

            for row in range(rows + has_lip):
                new_quads.append([vertex(b, row), vertex(a, row), vertex(a, row + 1), vertex(b, row + 1)])
                new_corners.append([corner(1, row), corner(0, row), corner(0, row + 1), corner(1, row + 1)])
    added = np.concatenate(points[1:])
    references, weights = on_triangles(added, cage, triangles)
    influence = np.einsum("vk,vkj->vj", weights, rig[references])
    return Cloth(np.concatenate(points), np.concatenate([cloth.quads, new_quads]),
                 np.concatenate([cloth.corners, new_corners]),
                 np.concatenate([sampled, np.full((len(new_quads), 4, 2), NOWHERE)]),
                 np.concatenate([cloth.references, references]), np.concatenate([cloth.weights, weights]),
                 np.concatenate([cloth.influence, influence]))
