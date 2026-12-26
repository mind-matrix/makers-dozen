"""What is tied around the neck."""

import numpy as np
from accessory_jewellery import COLLAR, neck_band
from accessory_model import SECOND, Model, shifted
from accessory_shapes import joined, lathe, slab


KNOT = [(0.0, -1.0), (0.62, -0.96), (0.96, -0.72), (0.97, -0.35), (0.90, 0.0), (0.97, 0.35), (0.96, 0.72)]
KNOT = np.array([*KNOT, (0.62, 0.96), (0.0, 1.0)])
"""The outline of the knot of a bow: how far it reaches from its middle at which height, both in shares."""


def chest_line(adult, x, tops, lift):
    """The skin in front at the heights `tops` and `x` metres to the left of the middle, `lift` outside of it."""
    points = np.array([adult.touch((side, y, 0.4), (0.0, 0.0, -1.0))[0] for side, y in zip(x, tops)])
    return points + [0.0, 0.0, 1.0] * np.asarray(lift)[:, None]


def tie(solid, growth=0.0, up=None):
    return Model(solid, spacing=0.035, clearance=0.0012, lies=True, growth=growth, up=up)


def necktie(adult):
    knot = adult.touch((0.0, 0.758, 0.4), (0.0, 0.0, -1.0))[0] + [0.0, -0.002, 0.012]
    tops = np.linspace(knot[1] - 0.012, 0.300, 27)
    middle = chest_line(adult, np.zeros(27), tops, np.full(27, 0.0065))
    for _ in range(12):
        middle[1:-1, 2] = np.maximum(
            middle[1:-1, 2] * 0.5 + (middle[2:, 2] + middle[:-2, 2]) * 0.25, middle[1:-1, 2] - 1e-4
        )
    middle[0] = knot + [0.0, -0.012, 0.003]
    share = np.linspace(0.0, 1.0, 27)
    wide = np.interp(share, [0.0, 0.06, 0.90, 1.0], [0.0125, 0.0160, 0.0400, 0.0400])
    across = np.linspace(-1.0, 1.0, 9)
    points = middle[:, None] + np.stack(
        np.broadcast_arrays(wide[:, None] * across[None], np.zeros((1, 9)), 0.0022 * (1.0 - across[None] ** 2)), axis=2
    )
    tip = 0.045 * (1.0 - np.abs(across))
    points[-3:, :, 1] -= tip[None] * np.array([0.15, 0.55, 1.0])[:, None]
    places = np.stack(np.broadcast_arrays(points[..., 0], (middle[0, 1] - points[..., 1])), axis=2)
    blade = slab(points, 0.0016, places)
    behind = slab(points[:-4] * [0.55, 1.0, 1.0] + [0.0, 0.0, -0.0035], 0.0010, places[:-4])
    rings = [
        (0.0001, 0.0001, 0.009),
        (0.0110, 0.0060, 0.010),
        (0.0180, 0.0104, 0.0135),
        (0.0205, 0.0125, 0.010),
        (0.0180, 0.0118, 0.0),
        (0.0135, 0.0095, -0.014),
        (0.0120, 0.0070, -0.018),
    ]
    turns = np.linspace(0.0, 2.0 * np.pi, 21)
    shape = np.stack([np.stack([np.sin(turns) * w, np.full(21, y), np.cos(turns) * d], axis=1) for w, d, y in rings])
    lump = joined(slab(shape + knot, 0.0015))
    return tie(joined(blade, behind, lump.held(knot), neck_band(adult, 0.0110, COLLAR)[0]))


def bow_tie(adult):
    band, curve, _, _ = neck_band(adult, 0.0150, COLLAR)
    knot = curve[0] + [0.0, 0.0, 0.0072]
    parts = []
    for side in (-1.0, 1.0):
        for depth, size in ((0.0025, 1.0), (-0.0035, 0.94)):
            out, across = np.linspace(0.0, 1.0, 11), np.linspace(-1.0, 1.0, 9)
            wide = np.interp(out, [0.0, 0.15, 0.75, 1.0], [0.0085, 0.0120, 0.0245, 0.0235])
            fold = 0.0032 * np.cos(across * np.pi)[None] * np.exp(-((out / 0.35) ** 2))[:, None]
            wing = np.stack(
                np.broadcast_arrays(
                    side * (0.003 + 0.052 * size * out)[:, None],
                    wide[:, None] * size * across[None],
                    depth + fold - 0.012 * (out**2)[:, None],
                ),
                axis=2,
            )
            parts.append(slab(wing if side > 0 else wing[:, ::-1], 0.0016))
    parts.append(lathe(KNOT, 18, SECOND, (0.0090, 0.0074)).moved(scale=(1.0, 0.0118, 1.0)))
    return tie(joined(joined(parts).moved(shift=knot).held(knot), band), 0.35, shifted(y=0.012))
