"""What is tied around the neck."""

import numpy as np
from accessory_jewellery import neck_band
from accessory_model import SECOND, Model, shifted
from accessory_shapes import joined, slab, tube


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
        (0.0190, 0.0110, 0.013),
        (0.0205, 0.0125, 0.010),
        (0.0180, 0.0118, 0.0),
        (0.0135, 0.0095, -0.014),
        (0.0120, 0.0070, -0.018),
    ]
    turns = np.linspace(0.0, 2.0 * np.pi, 21)
    shape = np.stack([np.stack([np.sin(turns) * w, np.full(21, y), np.cos(turns) * d], axis=1) for w, d, y in rings])
    lump = joined(slab(shape + knot, 0.0015))
    return tie(joined(blade, behind, lump.held(knot), neck_band(adult, 0.0110)))


def bow_tie(adult):
    knot = adult.touch((0.0, 0.760, 0.4), (0.0, 0.0, -1.0))[0] + [0.0, 0.0, 0.011]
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
    rises = np.linspace(-1.0, 1.0, 9)
    lump = np.stack([np.zeros(9), rises * 0.0110, 0.0010 + 0.0025 * (1.0 - rises**2)], axis=1)
    parts.append(tube(lump, 0.0085, 14, material=SECOND, sizes=np.stack([0.85 + 0.15 * rises**2] * 2, axis=1)))
    return tie(joined(joined(parts).moved(shift=knot).held(knot), neck_band(adult, 0.0150)), 0.35, shifted(y=0.012))
