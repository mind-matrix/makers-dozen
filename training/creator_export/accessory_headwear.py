"""Hats, helmets, bands and headphones."""

import numpy as np
from accessory_body import HEAD_MIDDLE
from accessory_model import DARK, MAIN, SECOND, STIFF, THIRD, Model, scaled, shifted
from accessory_shapes import (
    about,
    ball,
    block,
    circle,
    cut_stone,
    frame,
    grid,
    joined,
    lathe,
    ring,
    rounded,
    slab,
    sweep,
    tube,
    unit,
    welded,
)
from scipy.interpolate import PchipInterpolator

MIDDLE = np.array(HEAD_MIDDLE)
OVER_THE_HEAD = 0.0055
"""How far the crown of a hat stays off the skull at least, in metres."""
BAND_OVER = 0.0018
"""How far off the crown of a hat its band lies, in metres."""
CROWN_ROWS = 14
AROUND = 0.092
"""The radius that places on hats are measured with around the head, in metres."""


def smoothstep(low, high, value):
    t = np.clip((value - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def bump(value, middle, width):
    return np.exp(-(((value - middle) / width) ** 2))


def fading(shares):
    """What tells one side of a dome from another, gone at its top."""
    return 1.0 - smoothstep(0.5, 1.0, shares)


def ways(turns, rises):
    """The directions `turns` around the head from the front to its left and `rises` up, both in degrees."""
    turns, rises = np.radians(turns), np.radians(rises)
    return np.stack([np.sin(turns) * np.cos(rises), np.sin(rises), np.cos(turns) * np.cos(rises)], axis=-1)


def turns_of(steps):
    return np.linspace(0.0, 360.0, steps, endpoint=False)


def rim_on_plane(reach, turns, front, back, gap):
    """How high a head that reaches `reach` in every direction gets to the plane that crosses its front at the height
    `front` and its back at `back`, in degrees."""
    slope = (front - back) / 0.2
    low, high = np.full(len(turns), -75.0), np.full(len(turns), 80.0)
    for _ in range(24):
        rises = (low + high) / 2.0
        way = ways(turns, rises)
        points = MIDDLE + way * (reach(way) + gap)[:, None]
        above = points[:, 1] > front + (points[:, 2] - 0.155) * slope
        high, low = np.where(above, rises, high), np.where(above, low, rises)
    return (low + high) / 2.0


def shell(reach, turns, rims, gap, rows, thickness=0.0025, tuck=10.0, material=MAIN, inner=DARK):
    """A dome over a head that reaches `reach` in every direction, from the elevations `rims` to its top,
    `gap(turns, rises, shares)` away from that. Its edge folds over to its inside."""
    shares = np.linspace(0.0, 1.0, rows) ** 0.9
    rises = rims[None] + (90.0 - rims[None]) * shares[:, None]
    around = np.broadcast_to(turns, rises.shape)
    way = ways(around, rises)
    away = reach(way) + gap(around, rises, np.broadcast_to(shares[:, None], rises.shape))
    outer = MIDDLE + way * away[..., None]
    outer[-1] = outer[-1].mean(axis=0)
    climb = np.concatenate(
        [np.zeros((1, len(turns))), np.cumsum(np.linalg.norm(np.diff(outer, axis=0), axis=2), axis=0)]
    )
    places = np.stack([np.radians(np.unwrap(around, axis=1, period=360.0)) * AROUND, climb], axis=2)
    closing = lambda values: np.concatenate([values, values[:, :1]], axis=1)
    last = closing(places)
    last[:, -1, 0] += 2.0 * np.pi * AROUND
    dome = welded(grid(closing(outer)[::-1], last[::-1], material))
    lower = ways(turns, rims + tuck)
    base = MIDDLE + ways(turns, rims) * (away[0] - thickness)[:, None]
    lining = MIDDLE + lower * (reach(lower) + gap(turns, rims + tuck, np.zeros(len(turns))) - thickness)[:, None]
    edge = (outer[0] + base) / 2.0 + np.array([0.0, -thickness * 0.5, 0.0])
    fold = welded(grid(closing(np.stack([outer[0], edge, base])), None, material))
    return joined(dome, fold, welded(grid(closing(np.stack([base, lining])), None, inner))), outer


def beanie(adult):
    turns = turns_of(56)
    rims = rim_on_plane(adult.skull, turns, 0.968, 0.866, 0.0045)
    slouch = lambda t, r, s: (
        0.0045
        + 0.012 * smoothstep(0.35, 1.0, s)
        + 0.012 * smoothstep(0.2, 0.6, s) * fading(s) * bump(np.abs(((t + 180.0) % 360.0) - 180.0), 180.0, 80.0)
        + 0.0012 * np.sin(np.radians(t) * 5.0) * s * (1.0 - s) * 4.0
    )
    crown, _ = shell(adult.skull, turns, rims, slouch, 16, 0.002)
    height = np.linspace(-0.002, 0.046, 6)
    lift = 0.0085 + 0.0030 * np.sin(np.linspace(0.0, np.pi, 6))
    rows = []
    for up, off in zip(height, lift):
        way = ways(turns, rims + np.degrees(up / 0.095))
        rows.append(MIDDLE + way * (adult.skull(way) + off)[:, None])
    band = np.stack(rows[::-1])
    along = np.radians(turns) * AROUND
    places = np.stack(np.broadcast_arrays(along[None], height[::-1, None]), axis=2)
    cuff = slab(
        np.concatenate([band, band[:, :1]], axis=1),
        0.0035,
        np.concatenate([places, places[:, :1] + [2.0 * np.pi * AROUND, 0.0]], axis=1),
        SECOND,
    )
    return Model(
        joined(crown, cuff),
        spacing=0.05,
        clearance=0.0035,
        up=shifted(y=0.014, z=-0.006),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def visor(adult, turns, rims, gap, length, droop, arch, reach, steps=(33, 8), middle=0.0):
    """A curved peak at the elevations `rims` of a cap, around the turn `middle`. It narrows to nothing `reach` degrees
    to either side, and its inner edge lies within the cap."""
    across = np.sin(np.linspace(-0.5, 0.5, steps[0]) * np.pi) * reach
    out = np.linspace(0.0, 1.0, steps[1])
    rise = np.interp((across + middle) % 360.0, np.append(turns, 360.0), np.append(rims, rims[0])) + 1.2
    way = ways(across + middle, rise)
    base = MIDDLE + way * (adult.dome(way) + gap)[:, None]
    share = np.sqrt(np.clip(1.0 - (np.abs(across) / reach) ** 2.4, 0.0, 1.0))
    ahead = np.array([0.0, -np.sin(np.radians(droop)), np.cos(np.radians(droop)) * np.cos(np.radians(middle))])
    away = out[:, None] * (share * length)[None]
    points = base[None] + ahead * away[..., None]
    side = (base[:, 0] / 0.07) ** 2
    points[..., 1] -= arch * side[None] * out[:, None] * share[None]
    places = np.stack(np.broadcast_arrays(points[..., 0], (out * length)[:, None]), axis=2)
    return slab(points, 0.0028, places, MAIN, SECOND)


def cap_crown(adult, front, back):
    turns = turns_of(48)
    rims = rim_on_plane(adult.dome, turns, front, back, 0.006)
    panel = lambda t: np.abs(np.cos(np.radians(t) * 3.0 + np.pi / 2.0))
    front_of = lambda t: bump(np.abs(((t + 180.0) % 360.0) - 180.0), 0.0, 70.0)
    stand = lambda t, r, s: (
        0.006
        + 0.009 * smoothstep(0.05, 0.6, s)
        + 0.012 * front_of(t) * smoothstep(0.02, 0.45, s) * fading(s)
        - 0.0011 * bump(panel(t), 0.0, 0.16) * smoothstep(0.02, 0.1, s) * fading(s)
    )
    crown, outer = shell(adult.dome, turns, rims, stand, 15)
    top = outer[-1, 0]
    button = lathe([(0.0062, -0.002), (0.006, 0.0015), (0.004, 0.003), (0.0, 0.0036)], 14, SECOND).moved(shift=top)
    return turns, rims, joined(crown, button.held(top))


def baseball_cap(adult):
    turns, rims, crown = cap_crown(adult, 0.962, 0.902)
    peak = visor(adult, turns, rims, 0.0045, 0.070, 14.0, 0.016, 64.0)
    return Model(
        joined(crown, peak),
        holds=whole_head(),
        clearance=0.003,
        up=shifted(y=0.012, z=-0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def cap_backwards(adult):
    turns, rims, crown = cap_crown(adult, 0.970, 0.900)
    peak = visor(adult, turns, rims, 0.0045, 0.068, 38.0, 0.015, 60.0, middle=180.0)
    return Model(
        joined(crown, peak),
        holds=whole_head(),
        clearance=0.003,
        up=shifted(y=0.012, z=0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def whole_head():
    """The skull as a single place to hold on to."""
    return [(MIDDLE + [0.0, 0.05, 0.0], 0.105, None)]


def brimmed(adult, front, back, gap, crown_rows, brim, band_height, steps=56):
    """A hat whose crown is given as (height, share of the rim's outline) rows and whose brim as (out, up) steps, either
    of them numbers or functions of the turn. A band lies around the foot of the crown, with one edge in the brim and
    the other in the crown."""
    turns = turns_of(steps)
    rims = rim_on_plane(adult.dome, turns, front, back, gap)
    way = ways(turns, rims)
    foot = MIDDLE + way * (adult.dome(way) + gap)[:, None]
    middle = foot.mean(axis=0)
    outward = unit((foot - middle) * [1.0, 0.0, 1.0])
    value = lambda entry: np.asarray(entry(turns) if callable(entry) else np.full(steps, float(entry)))
    slope = (front - back) / 0.2
    ups = np.stack([np.zeros(steps)] + [value(up) for up, _ in crown_rows])
    shares = np.stack([np.ones(steps)] + [value(share) for _, share in crown_rows])
    lengths = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(ups[:, 0]), np.diff(shares[:, 0]) * 0.09))])
    at = np.linspace(0.0, lengths[-1], CROWN_ROWS + 1)[1:]
    rows = [
        foot
        + np.stack([np.zeros(steps), up, np.zeros(steps)], axis=1)
        + (middle - foot) * [1.0, 0.0, 1.0] * (1.0 - share)[:, None]
        + np.array([0.0, 1.0, 0.0]) * ((middle - foot)[:, 2] * slope * (1.0 - share))[:, None]
        for up, share in zip(PchipInterpolator(lengths, ups)(at), PchipInterpolator(lengths, shares)(at))
    ]
    room = min((np.linalg.norm(row - MIDDLE, axis=1) - adult.skull(row - MIDDLE)).min() for row in rows)
    if room < OVER_THE_HEAD:
        raise ValueError(f"the crown of the hat is only {room * 1000.0:.1f} mm over the head")
    skirt = [foot + outward * value(out)[:, None] + np.array([0.0, 1.0, 0.0]) * value(up)[:, None] for out, up in brim]
    points = np.stack(rows[::-1] + [foot] + skirt)
    points = np.concatenate([points, points[:, :1]], axis=1)
    lengths = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(points[:, 0], axis=0), axis=1))])
    around = np.radians(np.linspace(0.0, 360.0, steps + 1)) * AROUND
    places = np.stack(np.broadcast_arrays(around[None], lengths[:, None]), axis=2)
    body = slab(points, 0.0022, places, MAIN, MAIN)
    out, up = value(brim[0][0]), value(brim[0][1])
    sunk = foot + np.array([0.0, 1.0, 0.0]) * (up * BAND_OVER / out - 0.0008)[:, None]
    rising = [row + outward * BAND_OVER for row in [sunk, *band_rows(rows, foot, band_height)]]
    closing = [
        band_rows(rows, foot, band_height + rise)[-1] + outward * BAND_OVER * share
        for rise, share in [(0.0012, 0.8), (0.0024, 0.35), (0.0034, -0.4)]
    ]
    low = np.stack(rising + closing)
    ribbon = np.concatenate([low, low[:, :1]], axis=1)
    band = slab(ribbon[::-1], 0.001, None, SECOND)
    return joined(body, band)


def band_rows(rows, foot, height, count=4):
    """The foot of a crown up to `height` above its rim."""
    line = np.stack([foot] + rows)
    rises = np.linspace(0.0005, height, count)
    result = []
    for rise in rises:
        lengths = np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=2), axis=0)
        before = np.concatenate([np.zeros((1, line.shape[1])), lengths])
        step = np.clip((before[1:] < rise).sum(axis=0), 0, len(rows) - 1)
        index = np.arange(line.shape[1])
        share = (rise - before[step, index]) / np.maximum(before[step + 1, index] - before[step, index], 1e-9)
        result.append(
            line[step, index] + (line[step + 1, index] - line[step, index]) * np.clip(share, 0.0, 1.0)[:, None]
        )
    return result


def hat(solid, tilt=0.012):
    return Model(
        solid,
        holds=whole_head(),
        clearance=0.003,
        up=shifted(y=tilt, z=-0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def bucket_hat(adult):
    crown = [(0.022, 1.0), (0.055, 0.985), (0.080, 0.95), (0.094, 0.87), (0.102, 0.70), (0.107, 0.40), (0.108, 0.0)]
    brim = [(0.004, -0.004), (0.018, -0.016), (0.034, -0.029), (0.050, -0.042)]
    return hat(brimmed(adult, 0.957, 0.914, 0.007, crown, brim, 0.012))


def fedora(adult):
    side = lambda t: np.abs(np.sin(np.radians(t)))
    ahead = lambda t: np.clip(np.cos(np.radians(t)), 0.0, 1.0)
    dent = lambda height, depth=0.0: lambda t: height - depth * side(t) ** 6 + 0.006 * ahead(t)
    pinch = lambda share, by: (
        lambda t: (
            share
            - by * bump(((t + 180.0) % 360.0) - 180.0, 42.0, 20.0)
            - by * bump(((t + 180.0) % 360.0) - 180.0, -42.0, 20.0)
        )
    )
    crown = [
        (0.020, 0.995),
        (0.048, 0.970),
        (dent(0.080), pinch(0.945, 0.03)),
        (dent(0.106), pinch(0.90, 0.06)),
        (dent(0.119), pinch(0.80, 0.07)),
        (dent(0.117, 0.003), pinch(0.62, 0.04)),
        (0.110, 0.36),
        (0.108, 0.0),
    ]
    curl = lambda out, up: lambda t: up + 0.35 * out * side(t) ** 2 - 0.10 * out * ahead(t)
    brim = [(0.006, -0.001)] + [(out, curl(out, 0.002)) for out in (0.018, 0.034, 0.050, 0.060)]
    return hat(brimmed(adult, 0.960, 0.916, 0.007, crown, brim, 0.026))


def sun_hat(adult):
    wave = lambda out: (
        lambda t: -0.0045 * (out / 0.05) ** 1.3 + 0.008 * (out / 0.11) ** 2 * np.sin(np.radians(t) * 3.0 + 0.6)
    )
    crown = [(0.030, 1.0), (0.062, 0.975), (0.086, 0.92), (0.098, 0.80), (0.105, 0.55), (0.108, 0.28), (0.1085, 0.0)]
    brim = [(0.006, -0.002)] + [(out, wave(out)) for out in (0.025, 0.045, 0.065, 0.085, 0.105)]
    return hat(brimmed(adult, 0.960, 0.914, 0.007, crown, brim, 0.028))


def over_the_dome(adult, across, along, lift, tilt=0.0):
    """The places `lift` outside of the dome over the head on lines from its front to its back. `along` counts the
    degrees on a line from the front, `across` how many degrees it leans to the left, and `tilt` how many the ends of
    all lines lie above the middle of the head in front and below it behind."""
    turn, angle = np.radians(across), np.radians(along)
    way = np.stack(
        np.broadcast_arrays(np.sin(turn) * np.sin(angle), np.cos(turn) * np.sin(angle), np.cos(angle)), axis=-1
    )
    way = way @ about((1, 0, 0), -tilt).T
    return MIDDLE + way * (adult.dome(way) + lift)[..., None]


def ridge(adult, across, half, along, low, high, tilt=0.0, material=MAIN, columns=9):
    """A rounded strip over the dome of the head, `half` degrees to either side of the line `across`, that stands from
    `low` to `high` over the dome; `high` may be a number for each of the degrees `along` the line."""
    side = np.linspace(-1.0, 1.0, columns)
    side = np.sign(side) * np.abs(side) ** 0.7
    rounding = (1.0 - np.abs(side) ** 5.0)[None]
    high = np.broadcast_to(np.asarray(high, dtype=float), len(along))[:, None]
    points = over_the_dome(adult, across + side[None] * half, along[:, None], low + (high - low) * rounding, tilt)
    return grid(points[:, ::-1], None, material)


def hard_hat(adult):
    turns = turns_of(56)
    rims = rim_on_plane(adult.dome, turns, 0.972, 0.905, 0.014)
    raised = lambda t, r, s: 0.014 + 0.016 * smoothstep(0.0, 0.7, s)
    dome, _ = shell(adult.dome, turns, rims, raised, 18, 0.0035)
    along = np.linspace(38.0, 146.0, 26)
    height = 0.021 + 0.0135 * np.sin(np.linspace(0.0, np.pi, 26)) ** 0.5
    ribs = [ridge(adult, across, 4.6, along, 0.016, height - 0.0007 * (across != 0.0)) for across in (-17.0, 0.0, 17.0)]
    way = ways(turns, rims)
    foot = MIDDLE + way * (adult.dome(way) + 0.014)[:, None]
    outward = unit((foot - foot.mean(axis=0)) * [1.0, 0.0, 1.0])
    ahead = np.clip(np.cos(np.radians(turns)), 0.0, 1.0) ** 2
    rows = [foot - outward * 0.0015 + [0.0, 0.0015, 0.0]] + [
        foot
        + outward * ((0.007 + 0.028 * ahead) * share)[:, None]
        + np.array([0.0, 1.0, 0.0]) * (-(0.002 + 0.008 * ahead) * share)[:, None]
        for share in (0.35, 0.7, 1.0)
    ]
    brim = np.stack(rows)
    brim = slab(np.concatenate([brim, brim[:, :1]], axis=1), 0.003)
    inner = band_around(adult, 0.974, 0.900, 0.028, 0.005, 0.0035, SECOND, 40)
    return Model(
        joined(dome, ribs, brim, inner),
        holds=whole_head(),
        clearance=0.004,
        up=shifted(y=0.010, z=-0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def band_around(adult, front, back, width, gap, thickness, material=MAIN, steps=48, bulge=0.0):
    """A band of `width` around the head above the plane from `front` to `back`."""
    turns = turns_of(steps)
    rims = rim_on_plane(adult.skull, turns, front, back, gap)
    rises = np.linspace(0.0, width, 6)
    rows = []
    for rise in rises[::-1]:
        way = ways(turns, rims + np.degrees(rise / 0.098))
        rows.append(MIDDLE + way * (adult.skull(way) + gap + bulge * np.sin(np.pi * rise / width))[:, None])
    points = np.stack(rows)
    points = np.concatenate([points, points[:, :1]], axis=1)
    around = np.radians(np.linspace(0.0, 360.0, steps + 1)) * AROUND
    places = np.stack(np.broadcast_arrays(around[None], rises[::-1, None]), axis=2)
    return slab(points, thickness, places, material)


def motorcycle_helmet(adult):
    """An open helmet with a tinted shield that hangs from a hinge on each side."""
    turns = turns_of(80)
    away = np.abs(((turns + 180.0) % 360.0) - 180.0)
    rims = 27.0 - 78.0 * smoothstep(50.0, 80.0, away) + 8.0 * smoothstep(110.0, 160.0, away)
    gap = lambda t, r, s: 0.030 + 0.006 * smoothstep(0.0, 1.0, s)
    dome, outer = shell(adult.dome, turns, rims, gap, 22, 0.020, 8.0)
    trim = tube(outer[0] + (MIDDLE - outer[0]) * 0.02, 0.0035, 8, True, SECOND)
    wide = 88.0
    across = np.sin(np.linspace(-0.5, 0.5, 33) * np.pi) * wide
    share = np.sqrt(np.clip(1.0 - (np.abs(across) / wide) ** 4, 0.0, 1.0))
    hinge = 6.0
    top, bottom = hinge + 7.0 + 23.0 * share, hinge - 7.0 - 27.0 * share
    rise = top[None] + (bottom - top)[None] * np.linspace(0.0, 1.0, 12)[:, None]
    around = np.broadcast_to(across, rise.shape)
    radius = adult.dome(ways(around, np.maximum(rise, -6.0))) + 0.0400
    radius = radius + 0.020 * np.cos(np.radians(around)) ** 2 * smoothstep(38.0, 10.0, rise)
    shield = grid(MIDDLE + ways(around, rise) * radius[..., None], None, THIRD)
    hinges = []
    for side in (-1.0, 1.0):
        at = ways(np.array([80.0 * side]), np.array([hinge]))[0]
        spot = MIDDLE + at * (adult.dome(at[None])[0] + 0.0305)
        disc = block(circle(0.016, 24), 0.0135, 0.002, SECOND)
        hinges.append(disc.moved(frame(at * [1.0, 0.0, 1.0], (0, 1, 0)), spot).held())
    return Model(
        joined(dome, trim, shield, hinges),
        holds=whole_head(),
        clearance=0.008,
        up=shifted(y=0.008),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def bicycle_helmet(adult):
    """A dark shell under seven ribs that run from a band in front to one behind."""
    turns = turns_of(64)
    rims = rim_on_plane(adult.dome, turns, 0.962, 0.900, 0.012)
    lining, _ = shell(adult.dome, turns, rims + 2.0, lambda t, r, s: 0.012 + 0.0 * s, 14, 0.004, 8.0, DARK)
    away = np.abs(((turns + 180.0) % 360.0) - 180.0)
    height = 0.030 + 0.012 * bump(away, 0.0, 45.0) + 0.012 * bump(away, 180.0, 45.0)
    profile = np.array([[0.0, 0.006], [0.0, 0.020], [0.10, 0.0265], [0.35, 0.0290], [0.70, 0.0275], [0.92, 0.021]])
    profile = np.concatenate([profile, [[1.0, 0.008], [0.0, 0.006]]])
    rows = []
    for share, lift in profile[::-1]:
        way = ways(turns, rims + np.degrees(height * share / 0.105))
        rows.append(MIDDLE + way * (adult.dome(way) + lift)[:, None])
    points = np.stack(rows)
    band = welded(grid(np.concatenate([points, points[:, :1]], axis=1)))
    along = np.linspace(14.0, 166.0, 27)
    high = 0.0295 - 0.012 * np.maximum(smoothstep(30.0, 14.0, along), smoothstep(150.0, 166.0, along))
    ribs = [
        ridge(adult, across, 7.2, along, 0.010, high, 16.0) for across in (-66.0, -44.0, -22.0, 0.0, 22.0, 44.0, 66.0)
    ]
    straps = [strap_under_chin(adult, side) for side in (-1.0, 1.0)]
    return Model(
        joined(lining, band, ribs, straps),
        holds=whole_head(),
        clearance=0.005,
        up=shifted(y=0.010, z=-0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def strap_under_chin(adult, side):
    """A webbing strap from in front of an ear to the middle under the chin."""
    turns = np.linspace(78.0, 0.0, 12) * side
    rises = np.concatenate([np.linspace(8.0, -62.0, 8), np.linspace(-66.0, -74.0, 4)])
    way = ways(turns, rises)
    reach = lambda ways: np.nan_to_num(np.array([adult.reach(MIDDLE, one) for one in ways]), nan=0.11)
    away = reach(way)
    for _ in range(6):
        away[1:-1] = np.maximum(away[1:-1], away[1:-1] * 0.5 + (away[2:] + away[:-2]) * 0.25)
    curve = MIDDLE + way * (away + 0.003)[:, None]
    for _ in range(4):
        curve[1:-1] = curve[1:-1] * 0.5 + (curve[2:] + curve[:-2]) * 0.25
        way = unit(curve - MIDDLE)
        curve = MIDDLE + way * np.maximum(np.linalg.norm(curve - MIDDLE, axis=1), reach(way) + 0.0025)[:, None]
    under = way[:1] + [[0.0, 0.12, 0.0]]
    curve = np.concatenate([MIDDLE + under * (adult.dome(unit(under)) + 0.0125)[:, None], curve])
    way = np.concatenate([unit(under), way])
    return sweep(
        curve, rounded(0.0145, 0.0014, 0.0005, 1), up=np.cross(unit(np.gradient(curve, axis=0)), way), material=SECOND
    )


def over_the_top(adult, gap, low, z=0.05, steps=33, lean=0.0):
    """The curve over the head from its right side to its left at the elevation `low`."""
    angles = np.linspace(-90.0 - low, 90.0 + low, steps) if low < 0 else np.linspace(-90.0 + low, 90.0 - low, steps)
    turn = np.radians(angles)
    way = np.stack([np.sin(turn), np.cos(turn), np.full(steps, np.tan(np.radians(lean)))], axis=1)
    way = unit(way)
    start = MIDDLE + [0.0, 0.0, z - MIDDLE[2]]
    return start + way * (adult.skull(way) + gap)[:, None], way


def hair_band(adult):
    curve, way = over_the_top(adult, 0.0065, -12.0, lean=18.0)
    sizes = np.stack(
        [np.interp(np.abs(np.linspace(-1, 1, len(curve))), [0.0, 0.7, 1.0], [1.0, 0.85, 0.45]), np.ones(len(curve))],
        axis=1,
    )
    sideways = np.cross(unit(np.gradient(curve, axis=0)), way)
    band = sweep(curve, rounded(0.016, 0.0036, 0.0016, 3), up=sideways, sizes=sizes)
    return Model(
        band,
        holds=whole_head(),
        clearance=0.002,
        along=shifted(z=0.022),
        up=shifted(y=0.01),
        grow=scaled(MIDDLE, 0.05),
        growth=0.35,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def sweat_band(adult):
    band = band_around(adult, 0.968, 0.905, 0.044, 0.0045, 0.0042, bulge=0.0035, steps=56)
    stripe = band_around(adult, 0.9835, 0.9205, 0.012, 0.0088, 0.0012, SECOND, 56)
    return Model(
        joined(band, stripe),
        spacing=0.05,
        clearance=0.002,
        up=shifted(y=0.014),
        grow=scaled(MIDDLE, 0.04),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def crown(adult):
    steps = 80
    turns = turns_of(steps)
    rims = rim_on_plane(adult.dome, turns, 0.984, 0.962, 0.004)
    way = ways(turns, rims)
    foot = MIDDLE + way * (adult.dome(way) + 0.004)[:, None]
    outward = unit((foot - foot.mean(axis=0)) * [1.0, 0.0, 1.0])
    peak = 1.0 - np.abs((turns / 45.0) % 1.0 - 0.5) * 2.0
    peak = 1.0 - peak
    top = 0.024 + 0.030 * peak**1.4
    rows = [
        foot
        + np.array([0.0, 1.0, 0.0]) * (top * share)[:, None]
        + outward * (0.010 * (top * share / 0.05) ** 1.5)[:, None]
        for share in np.linspace(1.0, 0.0, 6)
    ]
    points = np.stack(rows)
    wall = slab(np.concatenate([points, points[:, :1]], axis=1), 0.0016)
    ups = np.array([0.0, 1.0, 0.0])
    rail = lambda rise, size: tube(foot + ups * rise + outward * 0.001, size, 6, True)
    jewels = []
    for index in range(0, steps, 10):
        tip = points[0, index]
        if peak[index] > 0.5:
            jewels.append(ball(0.0034, 10, SECOND).moved(shift=tip + ups * 0.002).held())
        spot = foot[index] + ups * 0.0125 + outward[index] * 0.0022
        size = 0.0052 if peak[index] > 0.5 else 0.0036
        stone = cut_stone(size, THIRD, 6).moved(frame(outward[index], ups), spot)
        seat = lathe([(size * 1.12, -0.0015), (size * 1.16, 0.0008), (size * 0.98, 0.0012)], 14)
        seat = seat.moved(frame(outward[index], ups) @ about((1, 0, 0), 90.0), spot)
        jewels += [stone.held(spot), seat.held(spot)]
    return Model(
        joined(wall, rail(0.0025, 0.0022), rail(0.0215, 0.0017), jewels),
        holds=whole_head(),
        clearance=0.003,
        up=shifted(y=0.012),
        grow=scaled(MIDDLE, 0.08),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def tiara(adult):
    steps = 61
    turns = np.linspace(-88.0, 88.0, steps)
    rims = np.interp(np.abs(turns), [0.0, 88.0], [44.0, 36.0])
    way = ways(turns, rims)
    foot = MIDDLE + way * (adult.skull(way) + 0.0045)[:, None]
    stand = unit(np.cross(unit(np.gradient(foot, axis=0)), way) * np.array([1.0, 1.0, 1.0]))
    stand = stand * np.sign(stand[:, 1:2])
    up = unit(stand * 0.7 + way * 0.35)
    parts = [tube(foot, 0.0015, 7), tube(foot + up * 0.006, 0.0008, 5)]
    marks = np.array([-66.0, -46.0, -27.0, -9.5, 9.5, 27.0, 46.0, 66.0])
    at = lambda turn: np.array([np.interp(turn, turns, foot[:, axis]) for axis in range(3)])
    rise = lambda turn: unit(np.array([np.interp(turn, turns, up[:, axis]) for axis in range(3)]))
    for mark in marks:
        parts.append(tube(np.stack([at(mark), at(mark) + rise(mark) * 0.006]), 0.0008, 5))
    for left, right in zip(marks[:-1], marks[1:]):
        middle = (left + right) / 2.0
        height = 0.009 + 0.026 * np.cos(np.radians(middle * 1.15))
        bow = np.sin(np.linspace(0.0, np.pi, 13))
        swing = middle + (right - left) * 0.5 * np.cos(np.linspace(np.pi, 0.0, 13)) * (1.0 + 0.10 * bow)
        arch = np.stack([at(turn) + rise(turn) * (0.006 + height * lift) for turn, lift in zip(swing, bow)])
        parts.append(tube(arch, 0.0009, 4))
        facing = unit(np.cross(rise(middle), at(middle + 1.0) - at(middle - 1.0)))
        facing = facing * np.sign(facing @ (at(middle) - MIDDLE))
        for lift, size in ((0.0095, 0.0024), (0.006 + height * 0.52, 0.0022 + 0.09 * height), (0.008 + height, 0.0021)):
            spot = at(middle) + rise(middle) * lift
            parts.append(
                cut_stone(size, THIRD, 5).moved(frame(facing, rise(middle)), spot + facing * 0.0004).held(spot)
            )
            parts.append(ring(size, 0.0005, 10, 4).moved(frame(facing, rise(middle)), spot).held(spot))
        parts.append(tube(np.stack([at(middle) + rise(middle) * 0.006, at(middle) + rise(middle) * height]), 0.0006, 5))
    return Model(
        joined(parts),
        holds=whole_head(),
        clearance=0.002,
        along=shifted(z=0.014, y=-0.006),
        up=shifted(y=0.006),
        grow=scaled(MIDDLE, 0.05),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )


def headphones(adult):
    top = MIDDLE[1] + adult.skull(np.array([[0.0, 1.0, 0.0]]))[0] + 0.013
    wide, low, bend = 0.1075, 0.918, 2.0 / 2.35
    turn = np.linspace(-np.pi / 2.0, np.pi / 2.0, 41)
    curve = np.stack(
        [
            np.sign(turn) * np.abs(np.sin(turn)) ** bend * wide,
            low + (top - low) * np.cos(turn).clip(0.0) ** bend,
            np.full(41, 0.046),
        ],
        axis=1,
    )
    curve[0, 1] = curve[-1, 1] = low
    sideways = np.broadcast_to([0.0, 0.0, 1.0], curve.shape)
    sizes = np.stack([np.interp(np.abs(turn), [0.0, 0.9, 1.5], [1.0, 0.9, 0.55]), np.ones(41)], axis=1)
    band = sweep(curve, rounded(0.026, 0.0045, 0.0020, 3), up=sideways, sizes=sizes)
    inward = unit(np.array([0.0, 0.95, 0.046]) - curve[11:-11]) * 0.0055
    pad = sweep(curve[11:-11] + inward, rounded(0.021, 0.0075, 0.0034, 3), up=sideways[11:-11], material=SECOND)
    parts = [band, pad]
    for side in (-1.0, 1.0):
        turned = frame((side, 0.0, 0.06), (0.0, 1.0, 0.0))
        spot = np.array([0.099 * side, 0.885, 0.046])
        cushion = lathe(
            [
                (0.018, 0.000),
                (0.024, 0.009),
                (0.031, 0.011),
                (0.038, 0.007),
                (0.040, -0.002),
                (0.038, -0.012),
                (0.030, -0.016),
            ][::-1],
            32,
            SECOND,
        )
        cup = lathe(
            [(0.0365, 0.006), (0.0385, 0.012), (0.036, 0.020), (0.030, 0.0245), (0.018, 0.026), (0.0, 0.0263)], 32
        )
        plate = lathe([(0.0175, 0.0255), (0.0165, 0.0272), (0.0, 0.0276)], 28, THIRD)
        lying = turned @ about((1, 0, 0), 90.0)
        for one in (cushion, cup, plate):
            parts.append(one.moved(scale=(0.86, 1.0, 1.0)).moved(lying, spot))
        arm = block(rounded(0.013, 0.066, 0.006), 0.0060, 0.002)
        parts.append(arm.moved(frame((side, 0.0, 0.0), (0.0, 1.0, 0.0)), [0.1055 * side, 0.922, 0.046]))
    return Model(
        joined(parts),
        holds=whole_head(),
        clearance=None,
        along=shifted(z=0.012),
        up=shifted(y=0.008),
        grow=scaled(MIDDLE, 0.05),
        growth=0.0,
        joints=("head",),
        presses=True,
        stiffness=STIFF,
    )
