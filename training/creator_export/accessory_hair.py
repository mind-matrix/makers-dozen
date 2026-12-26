"""Hair clips."""

import numpy as np
from accessory_body import HEAD_MIDDLE
from accessory_headwear import ways
from accessory_jewellery import set_stone
from accessory_model import SECOND, THIRD, Model
from accessory_shapes import about, ball, block, frame, joined, lathe, rounded, slab, sweep, tube, unit
from accessory_ties import KNOT

MIDDLE = np.array(HEAD_MIDDLE)


def clip(adult, solid, turn, rise, lean):
    """A clip on the left side of the head at the elevation `rise` and the turn `turn` from the front. `solid` stands on
    z = 0; its x runs back along the head and is turned by `lean`, in degrees."""
    way = ways(np.array(turn), np.array(rise))
    spot = MIDDLE + way * adult.skull(way[None])[0]
    out = unit(adult.normals[adult.nearest(spot, 40)].mean(axis=0))
    back = np.array([0.0, 0.0, -1.0])
    turned = frame(out, np.cross(out, back)) @ about((0, 0, 1), lean)
    return Model(
        solid.moved(turned, spot).held(spot),
        holds=[(spot, 0.040, None)],
        clearance=0.0,
        lies=True,
        joints=("head",),
        keeps_size=True,
        growth=0.6,
        over_hair=True,
        up=lambda pivots: np.broadcast_to(np.array([-0.022, 0.036, 0.0]), pivots.shape),
        along=lambda pivots: np.broadcast_to(np.array([-0.012, 0.0, 0.045]), pivots.shape),
    )


def curved(radius):
    """Bends what lies along x around the head."""
    return lambda points: np.stack(
        [
            np.sin(points[:, 0] / radius) * (radius + points[:, 2]),
            points[:, 1],
            np.cos(points[:, 0] / radius) * (radius + points[:, 2]) - radius,
        ],
        axis=1,
    )


def barrette(adult):
    share = np.sin(np.linspace(-0.5, 0.5, 29) * np.pi)
    along = share * 0.032
    curve = np.stack([along, np.zeros(29), np.full(29, 0.0018)], axis=1)
    wide = np.maximum((1.0 - np.abs(share) ** 3.2).clip(0.0) ** 0.5, 0.10)
    sizes = np.stack([wide, np.maximum(wide**0.4, 0.5)], axis=1)
    plate = sweep(curve, rounded(0.0115, 0.0030, 0.0013, 3), up=(0, 1, 0), sizes=sizes)
    edges = [
        tube(
            np.stack([along * 0.965, 0.0046 * side * wide, 0.0018 + 0.0014 * sizes[:, 1]], axis=1),
            0.0006,
            5,
            material=SECOND,
        )
        for side in (-1.0, 1.0)
    ]
    stones = [
        set_stone(size, 8, THIRD, SECOND).moved(shift=(x, 0.0, 0.0030))
        for x, size in ((-0.0190, 0.0017), (-0.0100, 0.0022), (0.0, 0.0028), (0.0100, 0.0022), (0.0190, 0.0017))
    ]
    return clip(adult, joined(plate, edges, stones).bent(curved(0.095)), 68.0, 38.0, -18.0)


def bobby_pins(adult):
    pins = []
    for lean, y, lift in ((14.0, 0.004, 0.0), (-16.0, -0.004, 0.0012)):
        along = np.linspace(-0.026, 0.026, 27)
        wave = np.where(along > -0.006, 0.0008 * np.sin((along + 0.006) * 620.0), 0.0)
        leg = np.stack([along, np.zeros(27), 0.0014 + wave * 0.5], axis=1)
        pin = sweep(leg, rounded(0.0021, 0.0011, 0.0005, 2), up=(0, 1, 0))
        ends = [ball(0.00115, 8).moved(shift=leg[end]) for end in (0, -1)]
        pins.append(joined(pin, ends).moved(about((0, 0, 1), lean), (0.0, y, lift)))
    return clip(adult, joined(pins).bent(curved(0.095)), 62.0, 34.0, -8.0)


def snap_clip(adult):
    count = 40
    turns = np.linspace(0.0, 2.0 * np.pi, count, endpoint=False)
    outline = np.stack([np.cos(turns) * 0.0240 + 0.002, np.sin(turns) * (0.0062 + 0.0030 * np.cos(turns))], axis=1)
    inner = np.stack([np.cos(turns) * 0.0175 + 0.0035, np.sin(turns) * (0.0034 + 0.0018 * np.cos(turns))], axis=1)
    lift = lambda flat, height: np.concatenate([flat, np.full((count, 1), height)], axis=1)
    rows = np.stack(
        [lift(outline, 0.0004), lift(outline * 0.98, 0.0016), lift(inner * 1.06, 0.0024), lift(inner, 0.0012)]
    )
    rows = np.concatenate([rows, rows[:, :1]], axis=1)
    rim = slab(rows[::-1], 0.0008)
    tongue = block(np.stack([np.cos(turns) * 0.0145 + 0.0050, np.sin(turns) * 0.0019], axis=1), 0.0022, 0.0005, SECOND)
    return clip(adult, joined(rim, tongue).bent(curved(0.095)), 58.0, 36.0, -14.0)


def hair_bow(adult):
    """A ribbon bow: two loops, two tails and the knot."""
    parts = []
    for side in (-1.0, 1.0):
        turns = np.linspace(-0.92 * np.pi, 0.92 * np.pi, 25)
        across = np.linspace(-1.0, 1.0, 7)
        reach = 0.0215 + 0.0215 * np.cos(turns)
        rise = 0.0085 * np.sin(turns) * (0.55 + 0.45 * np.cos(turns * 0.5))
        wide = 0.0055 + 0.0095 * np.clip(reach / 0.043, 0.0, 1.0) ** 0.8
        pleat = 0.0012 * np.cos(across * np.pi * 2.0)[None] * (1.0 - reach / 0.043)[:, None]
        points = np.stack(
            np.broadcast_arrays(reach[:, None] * side, wide[:, None] * across[None], 0.0095 + rise[:, None] + pleat),
            axis=2,
        )
        points[..., 1] += 0.0040 * (reach / 0.043)[:, None]
        parts.append(slab(points if side > 0 else points[::-1], 0.0009))
        down = np.linspace(0.0, 1.0, 9)
        tail = np.stack(
            np.broadcast_arrays(
                (0.004 + 0.022 * down)[:, None] * side + across[None] * (0.004 + 0.005 * down[:, None]),
                (-0.004 - 0.036 * down)[:, None] - 0.005 * down[:, None] * np.abs(across)[None],
                0.0040 + 0.0022 * np.sin(down * 5.0)[:, None] + 0.0008 * np.cos(across * 5.0)[None],
            ),
            axis=2,
        )
        parts.append(slab(tail, 0.0009))
    knot = lathe(KNOT, 16, SECOND, (0.0064, 0.0060)).moved(scale=(1.0, 0.0094, 1.0))
    parts.append(knot.moved(shift=(0.0, 0.0, 0.0098)))
    return clip(adult, joined(parts).moved(scale=0.9), 100.0, 52.0, 0.0)


def petal(length, wide):
    """A petal that points along x, narrow at its foot and round at its tip."""
    along, across = np.sin(np.linspace(0.0, 0.5, 15) * np.pi)[:, None], np.linspace(-1.0, 1.0, 9)[None]
    foot = np.sin(np.pi / 2.0 * np.minimum(along / 0.60, 1.0)) ** 0.8
    tip = np.sqrt(np.maximum(1.0 - (np.maximum(along - 0.60, 0.0) / 0.402) ** 2, 0.0))
    return slab(
        np.stack(
            np.broadcast_arrays(
                along * length,
                wide * np.maximum(foot * tip, 0.05) * across,
                0.0040 * np.sin(along * 2.6) + 0.0030 * across**2 * along * tip,
            ),
            axis=2,
        ),
        0.0005,
    )


def flower_clip(adult):
    """Three rings of petals, each of which lies over its neighbour with one side, around a heart."""
    parts = []
    for count, length, wide, lift, tilt, start in (
        (5, 0.0260, 0.0122, 0.0022, 10.0, 0.0),
        (5, 0.0200, 0.0096, 0.0046, 20.0, 36.0),
        (5, 0.0138, 0.0068, 0.0068, 32.0, 10.0),
    ):
        leaf = petal(length, wide).moved(about((1, 0, 0), 14.0)).moved(about((0, 1, 0), -tilt))
        parts += [
            leaf.moved(about((0, 0, 1), start + index * 360.0 / count), (0.0, 0.0, lift)) for index in range(count)
        ]
    heart = lathe([(0.0030, -0.0040), (0.0046, 0.0), (0.0044, 0.0018), (0.0028, 0.0034), (0.0, 0.0040)], 16, SECOND)
    parts.append(heart.moved(about((1, 0, 0), 90.0), (0.0, 0.0, 0.0105)))
    for index in range(9):
        turn = index * 2.0 * np.pi / 9.0
        parts.append(ball(0.0008, 6, THIRD).moved(shift=(np.cos(turn) * 0.0036, np.sin(turn) * 0.0036, 0.0135)))
    return clip(adult, joined(parts), 74.0, 28.0, 0.0)
