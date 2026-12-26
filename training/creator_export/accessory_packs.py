"""What is carried on the back."""

import numpy as np
from accessory_model import MAIN, SECOND, THIRD, Handling, Model
from accessory_shapes import block, circle, frame, joined, rounded, slab, solid, sweep, tube, unit
from scipy.spatial import cKDTree

UP = np.array([0.0, 1.0, 0.0])
TOP, BOTTOM = 0.690, 0.255
"""How high a backpack reaches on the back, from its upper to its lower end, in metres."""
HALF_WIDTH = 0.140
PANEL = (-0.0860, -0.0840)
"""How far behind the middle of the body the panel on the back is, at its upper and its lower end."""
SOFT = 0.006
"""How far a strap is off the skin, in metres."""
STRAP_POINTS = 49
WEB = 0.0072
"""How far outside of the middle of the pad of a strap its webbing is, in metres: enough to show from afar too."""
PADDED = 0.58
"""How much of a strap is padded, from its upper end."""
FALLS = 0.0011
"""How far a loose strap falls in a step, in metres."""


def eased(low, high, value):
    share = np.clip((value - low) / (high - low), 0.0, 1.0)
    return share * share * (3.0 - 2.0 * share)


def panel_at(y):
    """How far behind the middle of the body the back panel is at the height `y`."""
    return np.interp(y, [BOTTOM, TOP], PANEL[::-1])


def shell(top, bottom, half_width, depth, arch, power=3.4, rows=26, columns=44, rows_round=0.030, start=0.0):
    """A soft bag against the panel, whose upper corners are round over the height `arch`. `start` is how far behind the
    panel it begins. Its rows go down and its columns around it."""
    down = np.concatenate([1.0 - np.cos(np.linspace(0.0, np.pi, rows))]) / 2.0
    heights = top + (bottom - top) * down
    from_top, from_bottom = np.clip((top - heights) / arch, 0.0, 1.0), np.clip((heights - bottom) / rows_round, 0, 1)
    round_top, round_bottom = np.sqrt(1.0 - (1.0 - from_top) ** 2), np.sqrt(1.0 - (1.0 - from_bottom) ** 2)
    wide = half_width * (0.42 * round_top + 0.58 * from_top**0.35) * (0.90 + 0.10 * round_bottom)
    wide[0] = half_width * 0.02
    deep = depth * (0.25 + 0.75 * round_top) * (0.72 + 0.28 * round_bottom)
    deep = deep * (0.86 + 0.14 * eased(0.0, 1.0, down))
    turns = np.linspace(0.0, 2.0 * np.pi, columns, endpoint=False)
    across, behind = np.sin(turns), np.cos(turns)
    outline = lambda value: np.sign(value) * np.abs(value) ** (2.0 / power)
    x = wide[:, None] * outline(across)[None]
    out = np.where(behind > 0.0, outline(behind), outline(behind) * 0.16)
    z = panel_at(heights)[:, None] - start - deep[:, None] * (out + 0.16) / 1.16
    return np.stack([x, np.broadcast_to(heights[:, None], x.shape), z], axis=2)


def closed_bag(points, material):
    """The surface of `shell`'s `points`, with a lid and a floor."""
    rows, columns = points.shape[:2]
    index = np.arange(rows * columns).reshape(rows, columns)
    after = np.roll(index, -1, axis=1)
    a, b, c, d = index[:-1], index[1:], after[1:], after[:-1]
    faces = [np.stack(one, axis=-1).reshape(-1, 3) for one in ((a, c, b), (a, d, c))]
    lid, floor = points[0].mean(axis=0), points[-1].mean(axis=0)
    first, last = rows * columns, rows * columns + 1
    faces.append(np.stack([np.full(columns, first), after[0], index[0]], axis=1))
    faces.append(np.stack([np.full(columns, last), index[-1], after[-1]], axis=1))
    around = np.linalg.norm(np.diff(points, axis=1, append=points[:, :1]), axis=2)
    run = np.concatenate([np.zeros((rows, 1)), np.cumsum(around, axis=1)[:, :-1]], axis=1)
    places = np.stack([run, points[..., 1]], axis=2).reshape(-1, 2)
    places = np.concatenate([places, [[0.0, lid[1]], [0.0, floor[1]]]])
    return solid(np.concatenate([points.reshape(-1, 3), [lid, floor]]), np.concatenate(faces), places, material)


def on_shell(points, share_down, turns, lift=0.0):
    """The places on a `shell` at a share of its way down and at `turns` around it, `lift` outside of it."""
    rows, columns = points.shape[:2]
    row = np.clip(np.broadcast_to(share_down, np.shape(turns)) * (rows - 1), 0.0, rows - 1.001)
    column = np.asarray(turns) / (2.0 * np.pi) * columns
    low, left = np.floor(row).astype(int), np.floor(column).astype(int)
    down, along = (row - low)[:, None], (column - left)[:, None]
    at = lambda r, c: points[r, c % columns]
    upper = at(low, left) * (1.0 - along) + at(low, left + 1) * along
    lower = at(low + 1, left) * (1.0 - along) + at(low + 1, left + 1) * along
    place = upper * (1.0 - down) + lower * down
    out = np.cross(lower - upper, at(low, left + 1) - at(low, left))
    return place + unit(out) * lift, unit(out)


def seam(points, share_down, turns, radius, material):
    line, _ = on_shell(points, share_down, turns, radius * 0.25)
    return tube(line, radius, 6, material=material)


def evenly_along(points):
    """`STRAP_POINTS` places at equal distances along the line through `points`."""
    runs = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))])
    even = np.linspace(0.0, runs[-1], STRAP_POINTS)
    return np.stack([np.interp(even, runs, column) for column in points.T], axis=1)


class Strap:
    """The left shoulder strap: from the upper end of the panel over the shoulder and under the arm to its lower
    end."""

    def __init__(self, adult):
        self.top = np.array([0.052, 0.655, panel_at(0.655) + 0.002])
        self.end = np.array([0.122, 0.315, panel_at(0.315) + 0.002])
        self.worn, self.ways = self._worn(adult)
        self.length = np.linalg.norm(np.diff(self.worn, axis=0), axis=1).sum()

    def _worn(self, adult):
        guides = np.array(
            [self.top, (0.080, 0.738, -0.050), (0.098, 0.745, 0.015), (0.112, 0.670, 0.090), (0.122, 0.580, 0.150),
             (0.142, 0.480, 0.130), (0.160, 0.410, 0.040), self.end]
        )  # fmt: skip
        curve = evenly_along(guides)
        aside = curve[:, 0].copy()
        for _ in range(6):
            aside[1:-1] = aside[1:-1] * 0.5 + (aside[2:] + aside[:-2]) * 0.25
        for turn in range(600):
            if turn % 20 == 0:
                curve = evenly_along(curve)
            curve[1:-1] = curve[1:-1] * 0.4 + (curve[2:] + curve[:-2]) * 0.3
            curve[1:-1, 0] = aside[1:-1]
            near = adult.nearest(curve, 6)
            ways = unit(adult.normals[near].mean(axis=1))
            height = ((curve - adult.points[near].mean(axis=1)) * ways).sum(axis=1)
            pushed = np.maximum(SOFT - height, 0.0)
            pushed[[0, -1]] = 0.0
            curve = curve + ways * pushed[:, None]
        for _ in range(8):
            ways[1:-1] = unit(ways[1:-1] * 0.5 + (ways[2:] + ways[:-2]) * 0.25)
        return curve, ways

    def runs(self, points):
        """How far along the strap, or its mirror image, each of `points` is, as a share."""
        left = np.concatenate([np.abs(points[:, :1]), points[:, 1:]], axis=1)
        return cKDTree(self.worn).query(left)[1] / (STRAP_POINTS - 1)

    def follows(self, pivots):
        """How much each pivot goes along with the bag: the strap does more and more towards its ends."""
        runs, is_bag = self.runs(pivots), pivots[:, 0] == 0.0
        return np.where(is_bag, 1.0, np.maximum(1.0 - eased(0.03, 0.16, runs), eased(0.62, 0.97, runs)))

    def loose(self):
        """The middle line of the strap and its ways out when it hangs from the pack."""
        step = self.length / (STRAP_POINTS - 1)
        floor = BOTTOM + 0.006
        curve = evenly_along(
            np.array(
                [self.top, (0.060, 0.600, self.top[2] + 0.050), (0.070, 0.400, self.top[2] + 0.050),
                 (0.085, floor + 0.02, self.top[2] + 0.060), (0.130, floor, self.top[2] + 0.080),
                 (0.165, floor, self.top[2] + 0.030), self.end]
            )
        )  # fmt: skip
        for _ in range(4000):
            curve[1:-1] += [0.0, -FALLS, 0.0]
            for apart, stiff in ((1, 0.5), (2, 0.30), (5, 0.16)):
                way = curve[apart:] - curve[:-apart]
                long = np.linalg.norm(way, axis=1, keepdims=True)
                least = step * apart * (1.0 if apart == 1 else 0.985 if apart == 2 else 0.90)
                off = way / long * (long - least) * stiff * (1.0 if apart == 1 else long < least)
                curve[:-apart] += off
                curve[apart:] -= off
            curve[0], curve[-1] = self.top, self.end
            curve[1, 2] = max(curve[1, 2], self.top[2] + step * 0.8)
            curve[-2, 2] = max(curve[-2, 2], self.end[2] + step * 0.5)
            curve[:, 2] = np.maximum(curve[:, 2], panel_at(curve[:, 1]) + 0.006)
            curve[:, 1] = np.maximum(curve[:, 1], floor)
        across = np.array([1.0, 0.0, 0.0])
        return curve, unit(np.cross(np.gradient(curve, axis=0), across))

    def solids(self, curve, ways):
        """The strap along `curve`, whose outside is where the `ways` are."""
        ahead = unit(np.gradient(curve, axis=0))
        ups = unit(np.cross(ways, ahead))
        runs = np.linspace(0.0, 1.0, STRAP_POINTS)
        last = int(PADDED * (STRAP_POINTS - 1))
        wide = np.interp(runs[: last + 1], [0.0, 0.08, 0.20, 0.45, PADDED], [0.70, 0.86, 1.0, 1.0, 0.66])
        thick = np.interp(runs[: last + 1], [0.0, 0.06, PADDED - 0.02, PADDED], [0.5, 1.0, 1.0, 0.45])
        pad = sweep(curve[: last + 1], rounded(0.056, 0.0105, 0.0050, 3), up=ups[: last + 1], material=MAIN,
                    sizes=np.stack([wide, thick], axis=1))  # fmt: skip
        parts = [pad]
        for side in (-1.0, 1.0):
            hem = curve[: last + 1] + ups[: last + 1] * (side * 0.0265 * wide)[:, None]
            parts.append(sweep(hem, rounded(0.0062, 0.0085, 0.0028, 1), up=ups[: last + 1], material=SECOND,
                               sizes=np.stack([np.ones(last + 1), thick], axis=1),
                               pivots=curve[: last + 1]))  # fmt: skip
        lifted = np.full(STRAP_POINTS, WEB)
        lifted[last - 2 :] = np.linspace(WEB, 0.0014, STRAP_POINTS - last + 2)
        web = curve + ways * lifted[:, None]
        parts.append(sweep(web, rounded(0.0230, 0.0030, 0.0009, 1), up=ups, material=SECOND, pivots=curve))
        for run, size in ((PADDED + 0.012, 1.0), (0.34, 0.62)):
            at = int(round(run * (STRAP_POINTS - 1)))
            turn = np.stack([np.cross(ups[at], ways[at]), ups[at], ways[at]], axis=1)
            outline = rounded(0.022 * size, 0.034 * (0.5 + 0.5 * size), 0.004, 3)
            hoop = tube(np.concatenate([outline, np.full((len(outline), 1), 0.0022)], axis=1), 0.0021, 8, True, THIRD)
            bar = block(rounded(0.0042, 0.030 * (0.5 + 0.5 * size), 0.0012, 2), 0.0042, 0.0012, THIRD)
            parts.append(joined(hoop, bar).moved(turn, web[at]).held(curve[at]))
        return joined(parts)


def backpack(adult):
    """A school or city backpack: a main bag, a pocket with a zip on it, side pockets, a loop to carry it by and two
    padded straps."""
    main = shell(TOP, BOTTOM, HALF_WIDTH, 0.128, 0.150)
    lower = shell(BOTTOM + 0.270, BOTTOM + 0.012, HALF_WIDTH * 0.83, 0.052, 0.070, start=0.112)
    behind = np.linspace(-0.40, 0.40, 30) * np.pi
    parts = [closed_bag(main, MAIN), closed_bag(lower, MAIN)]
    arch = np.linspace(-0.5, 0.5, 45) * np.pi
    parts.append(seam(main, 0.30 - 0.17 * np.cos(arch), arch * 1.02, 0.0036, SECOND))
    parts.append(seam(main, 0.315 - 0.17 * np.cos(arch), arch * 1.02, 0.0022, THIRD))
    parts.append(seam(lower, np.full(30, 0.30), behind, 0.0030, SECOND))
    parts.append(seam(lower, np.full(30, 0.335), behind, 0.0018, THIRD))
    around = np.linspace(0.0, 2.0 * np.pi, 60)
    parts.append(seam(main, np.full(60, 0.905), around, 0.0034, SECOND))
    for side in (-1.0, 1.0):
        edge = np.linspace(0.05, 0.93, 40)
        parts.append(seam(main, edge, np.full(40, side * np.pi * 0.71), 0.0030, SECOND))
        pocket = np.linspace(0.36, 0.72, 16) * np.pi * side
        rows = [on_shell(main, np.full(16, down), pocket, lift)[0]
                for down, lift in ((0.62, 0.012), (0.70, 0.016), (0.82, 0.014), (0.93, 0.004))]  # fmt: skip
        sheet = np.stack(rows)
        parts.append(slab(sheet if side > 0 else sheet[:, ::-1], 0.0022, material=MAIN, inner=SECOND))
        parts.append(tube(rows[0], 0.0030, 7, material=SECOND))
    puller = on_shell(main, np.array([0.315 - 0.17 * np.cos(1.30 / 1.02)]), np.array([1.30]), 0.0036)
    parts.append(tube(np.array([puller[0][0], puller[0][0] + [0.004, -0.030, -0.001]]), 0.0024, 7, material=THIRD))
    puller = on_shell(lower, np.array([0.335]), np.array([1.10]), 0.0036)
    parts.append(tube(np.array([puller[0][0], puller[0][0] + [0.002, -0.026, -0.002]]), 0.0022, 7, material=THIRD))
    patch, way = on_shell(lower, np.array([0.62]), np.array([0.0]))
    label = block(rounded(0.060, 0.034, 0.005, 3), 0.0024, 0.0009, SECOND)
    parts.append(label.moved(frame(way[0] * [0.0, 1.0, 1.0], UP), patch[0]))
    loop = np.linspace(0.0, np.pi, 19)
    handle = np.stack([-0.040 * np.cos(loop), TOP - 0.016 + 0.046 * np.sin(loop) ** 0.8,
                       np.full(19, panel_at(TOP) - 0.014)], axis=1)  # fmt: skip
    wide = np.interp(np.sin(loop), [0.0, 0.6, 1.0], [1.9, 1.5, 1.0])
    sizes = np.stack([wide, np.full(19, 0.9)], axis=1)
    parts.append(sweep(handle, circle(0.0058, 10), up=(0.0, 0.0, 1.0), material=SECOND, sizes=sizes))
    core = np.array([0.0, 0.530, panel_at(0.530)])
    bag = joined(parts).held(core)

    strap = Strap(adult)
    worn, loose = strap.solids(strap.worn, strap.ways), strap.solids(*strap.loose())
    runs = strap.runs(worn.points)[:, None]
    worn.pivots = np.where((runs < 0.03) | (runs > 0.97), core, worn.pivots)
    whole = joined(bag, worn, worn.mirrored())
    opened = {"left": joined(bag, loose, worn.mirrored()).points, "right": joined(bag, worn, loose.mirrored()).points}
    middle = np.array([0.0, BOTTOM, panel_at(BOTTOM) - 0.060])
    held = np.array([0.0, TOP + 0.026, panel_at(TOP) - 0.014])
    return Model(
        whole,
        spacing=0.040,
        follows=strap.follows,
        clearance=0.0030,
        lies=True,
        growth=0.0,
        stiffness=0.03,
        handling=Handling(
            core,
            (middle, UP, np.array([0.0, 0.0, 1.0])),
            opened,
            [("right", "handle", held + [0.0, 0.012, -0.012], (0.0, -0.7, 0.7), (0.0, -0.7, -0.7))],
            {
                "left-shoulder": ((0.083, 0.413, 0.313), (0.64, 0.0, 0.77), UP),
                "left-forearm": ((0.0, 0.500, 0.025), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0)),
            },
        ),
    )
