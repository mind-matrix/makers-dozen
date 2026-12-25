"""The panels a garment is sewn from: finds them in an outfit's texture coordinates, lays each out flat in metres with
the grain of its cloth running down, and packs them into a texture of their own.

So one cloth fits every garment: stripes run down the trunk and along the sleeves, checks have one size everywhere, and
a picture lies upright at a place measured in metres.
"""

import dataclasses
import enum

import numpy as np
from scipy.sparse import coo_matrix, diags
from scipy.sparse.csgraph import connected_components
from scipy.sparse.linalg import splu

SAME_CORNER = 20000
"""How finely texture coordinates count as different, in parts of the texture."""
SNAP = np.cos(np.radians(24.0))
"""How close the way down must be to an axis of the outfit's texture to run along it, as its cloth does."""
GAP = 0.006
RING_SHARE = 0.25
"""The least share of a panel that must face either way for it to go around the body."""
MIDDLE = 0.08
FACING = 0.80
CHEST = 0.40
HIPS = 0.02
THIGH = -0.12
UPPER_ARM = 0.13
COLLAR = 0.53
"""How high, in metres at rest, a panel's middle is that lies around the neck."""
STEEP = 0.75
"""How much of the way up its cloth faces where a trunk is no longer steep enough for level threads."""
LEVEL_WITHIN = 0.08
"""How soon threads across a trunk are level, in metres. Less stretches the cloth more."""
LEAST_PULL = 0.05
"""The least share of an even triangle's pull that a thin one has on its corners."""
ROUNDS = 40
MIDDLE_STRIP = 0.025
"""How wide the strip next to the middle of a trunk is that says how far down the cloth each height lies."""


class Place(enum.IntEnum):
    """Where on the body a panel is. The application lays pictures on the same places."""

    FRONT = 0
    BACK = 1
    LEFT_SLEEVE = 2
    RIGHT_SLEEVE = 3
    LEFT_LEG = 4
    RIGHT_LEG = 5
    ELSEWHERE = 6


@dataclasses.dataclass
class Panel:
    """One panel: its quads, its place, and the matrix that takes texture coordinates of the outfit to metres to the
    right, as seen from outside, and down, from the middle of its place."""

    quads: np.ndarray
    place: Place
    to_metres: np.ndarray

    def lay(self, corners):
        return corners @ self.to_metres[:, :2].T + self.to_metres[:, 2]


def islands_of(corners):
    """Which connected part of the texture each quad lies on, given the coordinates of its corners."""
    keys = np.round(corners.reshape(-1, 2) * SAME_CORNER).astype(int)
    _, ids = np.unique(keys, axis=0, return_inverse=True)
    ids = ids.reshape(-1, 4)
    pairs = np.concatenate([ids[:, [k, (k + 1) % 4]] for k in range(4)])
    count = ids.max() + 1
    _, island = connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (count, count)), directed=False)
    _, numbers = np.unique(island[ids[:, 0]], return_inverse=True)
    return numbers.ravel()


def area_vectors(points):
    """Half the cross product of each quad's diagonals: its area and the way it faces."""
    return 0.5 * np.cross(points[:, 2] - points[:, 0], points[:, 3] - points[:, 1])


def flat_areas(corners):
    first, second = corners[:, 2] - corners[:, 0], corners[:, 3] - corners[:, 1]
    return 0.5 * (first[:, 0] * second[:, 1] - first[:, 1] * second[:, 0])


def slope_of(values, corners):
    """The gradient of `values` over texture coordinates, by least squares."""
    system = np.concatenate([corners - corners.mean(axis=0), np.ones((len(corners), 1))], axis=1)
    return np.linalg.lstsq(system, values, rcond=None)[0][:2]


class PanelFinder:
    """Finds the panels of a garment on the standing body `body`."""

    def __init__(self, points, quads, corners, influence, body, is_top):
        self.points, self.quads, self.corners = points, quads, corners
        self.on_arms = body.on_arms(influence)
        self.is_top = is_top
        self.has_legs = not is_top
        self.arms = [[body.rest[body.joint(f"{bone}.{side}")] for bone in ("upperarm01", "lowerarm01", "wrist")]
                     for side in "LR"]

    def panels(self):
        islands = islands_of(self.corners)
        return [self._panel(half) for island in range(islands.max() + 1)
                for half in self._halves(np.flatnonzero(islands == island))]

    def _halves(self, quads):
        """The connected pieces of `quads` cut at the sides of the body when they go all the way around it."""
        middles = self.points[self.quads[quads]].mean(axis=1)
        faces_front = area_vectors(self.points[self.quads[quads]])[:, 2] > 0
        if abs(middles[:, 0].mean()) > 0.05 or min(faces_front.mean(), 1 - faces_front.mean()) < RING_SHARE:
            return [quads]
        self.has_legs = False
        is_front = middles[:, 2] > (middles[:, 2].max() + middles[:, 2].min()) / 2
        halves = []
        for half in (quads[is_front], quads[~is_front]):
            pieces = islands_of(self.corners[half])
            halves += [half[pieces == piece] for piece in range(pieces.max() + 1)]
        return halves

    def _place(self, middle, facing, on_arms):
        if on_arms > 0.5:
            return Place.LEFT_SLEEVE if middle[0] > 0 else Place.RIGHT_SLEEVE
        if self.has_legs and abs(middle[0]) > 0.05:
            return Place.LEFT_LEG if middle[0] > 0 else Place.RIGHT_LEG
        if self.is_top and middle[1] > COLLAR:
            return Place.ELSEWHERE
        return Place.FRONT if facing[2] > -0.2 else Place.BACK

    def _along_arm(self, places, side):
        """How far down the arm each place is, and the way out of the arm there that is its top."""
        shoulder, elbow, wrist = self.arms[side]
        upper, lower = elbow - shoulder, wrist - elbow
        first = np.clip((places - shoulder) @ upper / (upper @ upper), -1.0, 1.0) * np.linalg.norm(upper)
        second = np.maximum((places - elbow) @ lower / np.linalg.norm(lower), 0.0)
        down = upper / np.linalg.norm(upper)
        top = np.array([0.0, 1.0, 0.0]) - down * down[1]
        return first + second, top / np.linalg.norm(top)

    def _panel(self, quads):
        places = self.points[self.quads[quads]]
        corners = self.corners[quads]
        facing = area_vectors(places)
        sizes = np.linalg.norm(facing, axis=1)
        flat = flat_areas(corners)
        middle = (places.mean(axis=1) * sizes[:, None]).sum(axis=0) / sizes.sum()
        place = self._place(middle, facing.sum(axis=0) / sizes.sum(), self.on_arms[self.quads[quads]].mean())
        all_places, all_corners = places.reshape(-1, 3), corners.reshape(-1, 2)
        scale = np.sqrt(sizes.sum() / max(np.abs(flat).sum(), 1e-12))
        if place in (Place.LEFT_SLEEVE, Place.RIGHT_SLEEVE):
            below, top = self._along_arm(all_places, place == Place.RIGHT_SLEEVE)
        elif place == Place.ELSEWHERE:
            below, top = np.hypot(all_places[:, 0], all_places[:, 2]), np.array([0.0, 0.0, 1.0])
        else:
            below, top = -all_places[:, 1], np.array([0.0, 0.0, -1.0 if place == Place.BACK else 1.0])
        down = slope_of(below, all_corners)
        down /= max(np.linalg.norm(down), 1e-12)
        axis = np.eye(2)[np.abs(down).argmax()] * np.sign(down[np.abs(down).argmax()])
        if place == Place.ELSEWHERE:
            spans = np.ptp(all_corners, axis=0)
            axis = np.eye(2)[spans.argmin()]
            axis = axis * (1.0 if axis @ down >= 0 else -1.0)
        if place == Place.ELSEWHERE or axis @ down > SNAP:
            down = axis
        # Quads run counterclockwise as seen from outside, where the texture's v points down.
        is_mirrored = flat.sum() > 0
        right = np.array([down[1], -down[0]]) * (-1.0 if is_mirrored else 1.0)
        turn = np.stack([right, down]) * scale
        metres = all_corners @ turn.T
        faces_top = facing @ top / np.maximum(sizes, 1e-12) > FACING
        shown = np.repeat(faces_top, 4) if faces_top.any() else np.ones(len(metres), dtype=bool)
        offset = np.array([-metres[shown, 0].mean(), 0.0])
        if place in (Place.FRONT, Place.BACK):
            near = np.abs(all_places[:, 0]) < max(MIDDLE, np.abs(all_places[:, 0]).min() + 0.02)
            across = all_places[near, 0] * (-1.0 if place == Place.BACK else 1.0)
            offset[0] = (across - metres[near, 0]).mean()
            shown = near
        zero = {Place.LEFT_SLEEVE: UPPER_ARM, Place.RIGHT_SLEEVE: UPPER_ARM, Place.LEFT_LEG: -THIGH,
                Place.RIGHT_LEG: -THIGH, Place.ELSEWHERE: 0.0}.get(place, -CHEST if self.is_top else -HIPS)
        level = below[shown] - zero
        weight = np.exp(-(level / 0.08) ** 2) + 1e-6
        offset[1] = ((level - metres[shown, 1]) * weight).sum() / weight.sum()
        return Panel(quads, place, np.concatenate([turn, offset[:, None]], axis=1))


def middle_line(heights, ahead):
    """How far down the cloth of a trunk each height lies: a function of heights, given how far ahead the cloth is next
    to the middle of the body at the heights `heights`. It is 0 at the chest."""
    curve = np.polyfit(heights, ahead, 5)
    steps = np.linspace(heights.min(), heights.max(), 200)
    lengths = np.hypot(np.diff(steps), np.diff(np.polyval(curve, steps)))
    down = np.concatenate([[0.0], np.cumsum(lengths[::-1])])[::-1]
    down -= np.interp(CHEST, steps, down)

    def at(places):
        inside = np.clip(places, steps[0], steps[-1])
        return np.interp(inside, steps, down) + inside - places

    return at


def laid_true(flat, places, is_trunk):
    """The corners `flat` of a panel's quads, in metres, laid out anew so that every thread is as long as on the body,
    where they are at `places`, and those across a trunk run level where its cloth hangs steeply. An outfit's own
    texture stretches its cloth and lets it sag to the sides, and a line of text or a circle with it.

    Alternates between turning every triangle to where it lies and laying them all out as close to that as they go
    together (Liu et al., A Local/Global Approach to Mesh Parameterization, 2008)."""
    keys = np.round(flat.reshape(-1, 2) * SAME_CORNER).astype(int)
    _, first, ids = np.unique(keys, axis=0, return_index=True, return_inverse=True)
    ids, count = ids.reshape(-1, 4), len(first)
    laid, on_body = flat.reshape(-1, 2)[first].copy(), places.reshape(-1, 3)[first]
    triangles = np.concatenate([ids[:, [0, 1, 2]], ids[:, [0, 2, 3]]])
    corners = on_body[triangles]
    along, aside = corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]
    length = np.maximum(np.linalg.norm(along, axis=1), 1e-9)
    over = np.einsum("tk,tk->t", along, aside) / length
    across = np.linalg.norm(np.cross(along, aside), axis=1) / length
    kept = across > 1e-6
    triangles, length, over, across = triangles[kept], length[kept], over[kept], across[kept]
    side = np.sign(flat_areas(flat).sum())
    zero = np.zeros_like(length)
    alone = np.stack([np.stack([zero, zero], 1), np.stack([length, zero], 1), np.stack([over, across * side], 1)], 1)
    edges = [(1, 2, 0), (2, 0, 1), (0, 1, 2)]
    pulls = [np.clip(np.einsum("tk,tk->t", alone[:, a] - alone[:, c], alone[:, b] - alone[:, c]) / (length * across),
                     LEAST_PULL, 1.0 / LEAST_PULL) / 2 for a, b, c in edges]
    ties = sum(coo_matrix((pull, (triangles[:, a], triangles[:, b])), (count, count))
               for (a, b, _), pull in zip(edges, pulls)).tocsr()
    ties = ties + ties.T
    system = diags(np.asarray(ties.sum(axis=1)).ravel()) - ties
    hold, level = np.full(count, 1e-9), laid[:, 1].copy()
    if is_trunk:
        up = np.zeros((count, 3))
        for corner in range(4):
            np.add.at(up, ids[:, corner], area_vectors(places))
        area = np.linalg.norm(up, axis=1) / 4
        up = np.abs(up[:, 1]) / np.maximum(4 * area, 1e-12)
        off = np.abs(on_body[:, 0])
        strip = (off < off.min() + MIDDLE_STRIP) & (up < STEEP)
        level = middle_line(on_body[strip, 1], on_body[strip, 2])(on_body[:, 1])
        hold += area * np.clip(1.0 - up / STEEP, 0.0, 1.0) / LEVEL_WITHIN ** 2
    solve_across = splu((system + diags(np.full(count, 1e-9))).tocsc())
    solve_down = splu((system + diags(hold)).tocsc())
    middle = laid.mean(axis=0)
    for _ in range(ROUNDS):
        spread = np.zeros((len(triangles), 2, 2))
        for (a, b, _), pull in zip(edges, pulls):
            spread += pull[:, None, None] * np.einsum("ti,tj->tij", laid[triangles[:, a]] - laid[triangles[:, b]],
                                                      alone[:, a] - alone[:, b])
        angle = np.arctan2(spread[:, 1, 0] - spread[:, 0, 1], spread[:, 0, 0] + spread[:, 1, 1])
        turn = np.stack([np.stack([np.cos(angle), -np.sin(angle)], 1), np.stack([np.sin(angle), np.cos(angle)], 1)], 1)
        wanted = np.zeros((count, 2))
        for (a, b, _), pull in zip(edges, pulls):
            step = pull[:, None] * np.einsum("tij,tj->ti", turn, alone[:, a] - alone[:, b])
            np.add.at(wanted, triangles[:, a], step)
            np.add.at(wanted, triangles[:, b], -step)
        laid = np.stack([solve_across.solve(wanted[:, 0]), solve_down.solve(wanted[:, 1] + hold * level)], axis=1)
        laid[:, 0] += middle[0] - laid[:, 0].mean()
        laid[:, 1] += 0.0 if is_trunk else middle[1] - laid[:, 1].mean()
    return laid[ids]


def pack(sizes, side):
    """Where rectangles of `sizes` fit into a square of `side`, tallest first on shelves; `None` when they do not."""
    places = np.zeros((len(sizes), 2))
    shelves = []
    top = 0.0
    for index in np.argsort(-sizes[:, 1]):
        width, height = sizes[index]
        for shelf in shelves:
            for hole in shelf["holes"]:
                if hole[2] >= width and hole[3] >= height:
                    places[index] = hole[:2]
                    x, y, w, h = hole
                    shelf["holes"].remove(hole)
                    shelf["holes"] += [(x, y + height, width, h - height), (x + width, y, w - width, h)]
                    break
            else:
                continue
            break
        else:
            if top + height > side or width > side:
                return None
            places[index] = 0.0, top
            shelves.append({"holes": [(width, top, side - width, height)]})
            top += height
    return places


def packed(panels, corners, places):
    """New texture coordinates of `corners` with the panels packed closely, the side of the texture in metres, and what
    to add to a place in the texture, in metres, to have the place on each panel. Trunks and sleeves are laid out as the
    cloth is on the body when there are `places`, those of `corners` on it."""
    flat = [panel.lay(corners[panel.quads]) for panel in panels]
    if places is not None:
        flat = [laid_true(laid, places[panel.quads], panel.place in (Place.FRONT, Place.BACK))
                if panel.place != Place.ELSEWHERE else laid for panel, laid in zip(panels, flat)]
    least = np.array([places.reshape(-1, 2).min(axis=0) for places in flat]) - GAP / 2
    sizes = np.array([places.reshape(-1, 2).max(axis=0) for places in flat]) + GAP / 2 - least
    side = np.sqrt(sizes.prod(axis=1).sum())
    while (places := pack(sizes, side)) is None:
        side *= 1.01
    laid = np.zeros_like(corners)
    for panel, flat_places, at, low in zip(panels, flat, places, least):
        laid[panel.quads] = (flat_places - low + at) / side
    return laid, side, least - places
