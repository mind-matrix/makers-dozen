"""Hats, helmets, bands and headphones."""

import numpy as np
from accessory_body import HEAD_MIDDLE
from accessory_model import DARK, MAIN, SECOND, THIRD, Model, scaled, shifted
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

MIDDLE = np.array(HEAD_MIDDLE)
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


def rim_on_plane(adult, turns, front, back, gap):
    """How high the head reaches the plane that crosses its front at the height `front` and its back at `back`, in
    degrees."""
    slope = (front - back) / 0.2
    low, high = np.full(len(turns), -75.0), np.full(len(turns), 80.0)
    for _ in range(24):
        rises = (low + high) / 2.0
        way = ways(turns, rises)
        points = MIDDLE + way * (adult.skull(way) + gap)[:, None]
        above = points[:, 1] > front + (points[:, 2] - 0.155) * slope
        high, low = np.where(above, rises, high), np.where(above, low, rises)
    return (low + high) / 2.0


def shell(adult, turns, rims, gap, rows, thickness=0.0025, tuck=10.0, material=MAIN, inner=DARK):
    """A dome over the head from the elevations `rims` to its top, `gap(turns, rises, shares)` away from the skull. Its
    edge folds over to its inside."""
    shares = np.linspace(0.0, 1.0, rows) ** 0.9
    rises = rims[None] + (90.0 - rims[None]) * shares[:, None]
    around = np.broadcast_to(turns, rises.shape)
    way = ways(around, rises)
    away = adult.skull(way) + gap(around, rises, np.broadcast_to(shares[:, None], rises.shape))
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
    lining = MIDDLE + lower * (adult.skull(lower) + gap(turns, rims + tuck, np.zeros(len(turns))) - thickness)[:, None]
    edge = (outer[0] + base) / 2.0 + np.array([0.0, -thickness * 0.5, 0.0])
    fold = welded(grid(closing(np.stack([outer[0], edge, base])), None, material))
    return joined(dome, fold, welded(grid(closing(np.stack([base, lining])), None, inner))), outer


def beanie(adult):
    turns = turns_of(56)
    rims = rim_on_plane(adult, turns, 0.968, 0.866, 0.006)
    slouch = lambda t, r, s: (
        0.006
        + 0.012 * smoothstep(0.35, 1.0, s)
        + 0.012 * smoothstep(0.2, 0.6, s) * fading(s) * bump(np.abs(((t + 180.0) % 360.0) - 180.0), 180.0, 80.0)
        + 0.0012 * np.sin(np.radians(t) * 5.0) * s * (1.0 - s) * 4.0
    )
    crown, _ = shell(adult, turns, rims, slouch, 16, 0.003)
    height = np.linspace(-0.002, 0.046, 6)
    lift = 0.0095 + 0.0025 * np.sin(np.linspace(0.0, np.pi, 6))
    rows = []
    for up, off in zip(height, lift):
        way = ways(turns, rims + np.degrees(up / 0.095))
        rows.append(MIDDLE + way * (adult.skull(way) + off)[:, None])
    band = np.stack(rows[::-1])
    along = np.radians(turns) * AROUND
    places = np.stack(np.broadcast_arrays(along[None], height[::-1, None]), axis=2)
    cuff = slab(
        np.concatenate([band, band[:, :1]], axis=1),
        0.0045,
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
    )


def visor(adult, turns, rims, gap, length, droop, arch, reach, steps=(25, 7), middle=0.0):
    """A curved peak at the elevations `rims` of a cap, around the turn `middle`."""
    across = np.linspace(-reach, reach, steps[0])
    out = np.linspace(0.0, 1.0, steps[1])
    rise = np.interp((across + middle) % 360.0, np.append(turns, 360.0), np.append(rims, rims[0])) + 2.0
    way = ways(across + middle, rise)
    base = MIDDLE + way * (adult.skull(way) + gap)[:, None]
    share = np.sqrt(np.clip(1.0 - (np.abs(across) / reach) ** 2.4, 0.0, 1.0))
    ahead = np.array([0.0, -np.sin(np.radians(droop)), np.cos(np.radians(droop)) * np.cos(np.radians(middle))])
    points = base[None] + ahead * (out[:, None, None] * (share * length + 0.001)[None, :, None])
    side = (points[..., 0] / 0.07) ** 2
    points[..., 1] -= arch * side * (0.25 + 0.75 * out[:, None])
    places = np.stack(np.broadcast_arrays(points[..., 0], (out * length)[:, None]), axis=2)
    return slab(points, 0.0028, places, MAIN, SECOND)


def cap_crown(adult, front, back):
    turns = turns_of(48)
    rims = rim_on_plane(adult, turns, front, back, 0.007)
    panel = lambda t: np.abs(np.cos(np.radians(t) * 3.0 + np.pi / 2.0))
    front_of = lambda t: bump(np.abs(((t + 180.0) % 360.0) - 180.0), 0.0, 70.0)
    stand = lambda t, r, s: (
        0.007
        + 0.009 * smoothstep(0.05, 0.6, s)
        + 0.012 * front_of(t) * smoothstep(0.02, 0.45, s) * fading(s)
        - 0.0011 * bump(panel(t), 0.0, 0.16) * smoothstep(0.02, 0.1, s) * fading(s)
    )
    crown, outer = shell(adult, turns, rims, stand, 15)
    top = outer[-1, 0]
    button = lathe([(0.0062, -0.002), (0.006, 0.0015), (0.004, 0.003), (0.0, 0.0036)], 14, SECOND).moved(shift=top)
    return turns, rims, joined(crown, button.held(top))


def baseball_cap(adult):
    turns, rims, crown = cap_crown(adult, 0.962, 0.902)
    peak = visor(adult, turns, rims, 0.0055, 0.070, 14.0, 0.013, 66.0)
    return Model(
        joined(crown, peak),
        holds=whole_head(),
        clearance=0.003,
        up=shifted(y=0.012, z=-0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
    )


def cap_backwards(adult):
    turns, rims, crown = cap_crown(adult, 0.970, 0.900)
    peak = visor(adult, turns, rims, 0.0055, 0.068, 38.0, 0.012, 66.0, middle=180.0)
    return Model(
        joined(crown, peak),
        holds=whole_head(),
        clearance=0.003,
        up=shifted(y=0.012, z=0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
    )


def whole_head():
    """The skull as a single place to hold on to."""
    return [(MIDDLE + [0.0, 0.05, 0.0], 0.105, None)]


def brimmed(adult, front, back, gap, crown_rows, brim, band_height, steps=56):
    """A hat whose crown is given as (height, share of the rim's outline) rows and whose brim as (out, up) steps, either
    of them numbers or functions of the turn. A band lies around the foot of the crown."""
    turns = turns_of(steps)
    rims = rim_on_plane(adult, turns, front, back, gap)
    way = ways(turns, rims)
    foot = MIDDLE + way * (adult.skull(way) + gap)[:, None]
    middle = foot.mean(axis=0)
    outward = unit((foot - middle) * [1.0, 0.0, 1.0])
    value = lambda entry: np.asarray(entry(turns) if callable(entry) else np.full(steps, float(entry)))
    slope = (front - back) / 0.2
    rows = [
        foot
        + np.stack([np.zeros(steps), value(up), np.zeros(steps)], axis=1)
        + (middle - foot) * [1.0, 0.0, 1.0] * (1.0 - value(share))[:, None]
        + np.array([0.0, 1.0, 0.0]) * ((middle - foot)[:, 2] * slope * (1.0 - value(share)))[:, None]
        for up, share in crown_rows
    ]
    skirt = [foot + outward * value(out)[:, None] + np.array([0.0, 1.0, 0.0]) * value(up)[:, None] for out, up in brim]
    points = np.stack(rows[::-1] + [foot] + skirt)
    points = np.concatenate([points, points[:, :1]], axis=1)
    lengths = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(points[:, 0], axis=0), axis=1))])
    around = np.radians(np.linspace(0.0, 360.0, steps + 1)) * AROUND
    places = np.stack(np.broadcast_arrays(around[None], lengths[:, None]), axis=2)
    body = slab(points, 0.0022, places, MAIN, MAIN)
    low = np.stack([row + outward * 0.0012 for row in band_rows(rows, foot, band_height)])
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
    )


def bucket_hat(adult):
    crown = [(0.022, 1.0), (0.050, 0.975), (0.068, 0.94), (0.076, 0.86), (0.080, 0.70), (0.083, 0.40), (0.084, 0.0)]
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
        (dent(0.076), pinch(0.93, 0.05)),
        (dent(0.096), pinch(0.88, 0.09)),
        (dent(0.104), pinch(0.78, 0.09)),
        (dent(0.101, 0.004), pinch(0.62, 0.05)),
        (0.092, 0.36),
        (0.089, 0.0),
    ]
    curl = lambda out, up: lambda t: up + 0.35 * out * side(t) ** 2 - 0.10 * out * ahead(t)
    brim = [(0.006, -0.001)] + [(out, curl(out, 0.002)) for out in (0.018, 0.034, 0.050, 0.060)]
    return hat(brimmed(adult, 0.960, 0.916, 0.007, crown, brim, 0.026))


def sun_hat(adult):
    wave = lambda out: (
        lambda t: -0.0045 * (out / 0.05) ** 1.3 + 0.008 * (out / 0.11) ** 2 * np.sin(np.radians(t) * 3.0 + 0.6)
    )
    crown = [(0.030, 1.0), (0.060, 0.965), (0.080, 0.90), (0.090, 0.78), (0.095, 0.55), (0.097, 0.28), (0.0975, 0.0)]
    brim = [(0.006, -0.002)] + [(out, wave(out)) for out in (0.025, 0.045, 0.065, 0.085, 0.105)]
    return hat(brimmed(adult, 0.960, 0.914, 0.007, crown, brim, 0.028))


def hard_hat(adult):
    turns = turns_of(56)
    rims = rim_on_plane(adult, turns, 0.972, 0.905, 0.016)
    middle = lambda t: np.abs(np.sin(np.radians(t)))
    ridge = lambda t, r, s: (
        0.016
        + 0.018 * smoothstep(0.0, 0.7, s)
        + 0.0035
        * smoothstep(0.12, 0.3, s)
        * (bump(middle(t) * np.cos(np.radians(r)), 0.0, 0.06) + bump(middle(t) * np.cos(np.radians(r)), 0.26, 0.05))
    )
    dome, _ = shell(adult, turns, rims, ridge, 18, 0.0035)
    way = ways(turns, rims)
    foot = MIDDLE + way * (adult.skull(way) + 0.016)[:, None]
    outward = unit((foot - foot.mean(axis=0)) * [1.0, 0.0, 1.0])
    ahead = np.clip(np.cos(np.radians(turns)), 0.0, 1.0) ** 2
    rows = [foot - outward * 0.001] + [
        foot
        + outward * ((0.007 + 0.028 * ahead) * share)[:, None]
        + np.array([0.0, 1.0, 0.0]) * (-(0.002 + 0.008 * ahead) * share)[:, None]
        for share in (0.35, 0.7, 1.0)
    ]
    brim = np.stack(rows)
    brim = slab(np.concatenate([brim, brim[:, :1]], axis=1), 0.003)
    inner = band_around(adult, 0.974, 0.900, 0.028, 0.005, 0.0035, SECOND, 40)
    return Model(
        joined(dome, brim, inner),
        holds=whole_head(),
        clearance=0.004,
        up=shifted(y=0.010, z=-0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
    )


def band_around(adult, front, back, width, gap, thickness, material=MAIN, steps=48, bulge=0.0):
    """A band of `width` around the head above the plane from `front` to `back`."""
    turns = turns_of(steps)
    rims = rim_on_plane(adult, turns, front, back, gap)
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
    turns = turns_of(72)
    away = np.abs(((turns + 180.0) % 360.0) - 180.0)
    rims = 27.0 - 84.0 * smoothstep(52.0, 80.0, away) + 10.0 * smoothstep(110.0, 160.0, away)
    gap = lambda t, r, s: 0.030 + 0.006 * smoothstep(0.0, 1.0, s) - 0.003 * smoothstep(-10.0, -55.0, r)
    dome, outer = shell(adult, turns, rims, gap, 20, 0.020, 8.0)
    edge = outer[0] + (MIDDLE - outer[0]) * 0.02
    trim = tube(np.concatenate([edge]), 0.0035, 8, True, SECOND)
    across = np.linspace(-84.0, 84.0, 29)
    rise = np.linspace(40.0, -30.0, 12)
    lift = lambda t, r: 0.041 + 0.016 * np.cos(np.radians(t)) * smoothstep(40.0, 5.0, r)
    way = ways(across[None].repeat(len(rise), 0), rise[:, None].repeat(len(across), 1))
    base = np.maximum(adult.skull(way * [1.0, 0.0, 1.0] + [0.0, 0.25, 0.0], 0.3), 0.094)
    points = MIDDLE + way * (base + lift(across[None], rise[:, None]))[..., None]
    shield = grid(points, None, THIRD)
    hinges = []
    for side in (-1.0, 1.0):
        at = ways(np.array([84.0 * side]), np.array([7.0]))[0]
        spot = MIDDLE + at * (adult.skull(at[None])[0] + 0.036)
        disc = block(circle(0.017, 24), 0.007, 0.002, SECOND)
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
    )


def bicycle_helmet(adult):
    edges = np.array([0.0, 8.0, 11.0, 23.0, 26.0, 36.0, 39.0, 51.0, 54.0, 64.0, 67.0, 79.0, 82.0, 92.0, 100.0, 106.0])
    across = np.concatenate([edges[::-1], -edges[1:]])
    slots = [(8.0, 26.0), (36.0, 54.0), (64.0, 82.0)]
    along = np.concatenate(
        [
            np.linspace(0.0, 38.0, 8),
            np.linspace(41.0, 84.0, 9),
            np.linspace(88.0, 132.0, 9),
            np.linspace(136.0, 176.0, 8),
        ]
    )
    is_open = np.zeros((len(along), len(across)), dtype=bool)
    for low, high in slots:
        inside = (np.abs(across) > low + 1.0) & (np.abs(across) < high - 1.0)
        for start, stop in ((40.0, 85.0), (87.0, 133.0)):
            is_open |= inside & ((along > start) & (along < stop))[:, None]
    angle, turn = np.radians(along)[:, None], np.radians(across)[None]
    tilt = about((1, 0, 0), -20.0)
    way = np.stack(
        np.broadcast_arrays(np.sin(turn) * np.sin(angle), np.cos(turn) * np.sin(angle), np.cos(angle)), axis=2
    )
    way = way @ tilt.T
    skull = adult.skull(way, 0.16)
    lift = 0.030 + 0.006 * np.sin(angle) - 0.010 * smoothstep(70.0, 106.0, np.abs(across))[None]
    middle = MIDDLE + [0.0, 0.012, 0.0]
    points = middle + way * (skull + lift - 0.017 * is_open)[..., None]
    points[..., 1] -= 0.016 * bump(along, 0.0, 34.0)[:, None]
    outside = slab(points, 0.012, None, MAIN, DARK)
    count = (len(along) - 1) * (len(across) - 1)
    faces = outside.faces
    dark = np.zeros(len(outside.points), dtype=bool)
    dark[: points.shape[0] * points.shape[1]] = is_open.reshape(-1)
    first = (faces < len(dark)).all(axis=1) & (np.arange(len(faces)) < 2 * count)
    shell_faces = faces[first]
    recessed = dark[shell_faces].sum(axis=1) >= 3
    solid = split_material(outside, np.flatnonzero(first)[recessed], DARK)
    straps = [strap_under_chin(adult, side) for side in (-1.0, 1.0)]
    return Model(
        joined(solid, straps),
        holds=whole_head(),
        clearance=0.005,
        up=shifted(y=0.010, z=-0.004),
        grow=scaled(MIDDLE, 0.06),
        growth=0.0,
        joints=("head",),
        presses=True,
    )


def split_material(one, faces, material):
    """The solid with `faces` of another material, on points of their own."""
    moved, index = np.unique(one.faces[faces], return_inverse=True)
    corners = one.faces.copy()
    corners[faces] = index.reshape(-1, 3) + len(one.points)
    gathered = {
        name: np.concatenate([getattr(one, name), getattr(one, name)[moved]]) for name in ("points", "places", "pivots")
    }
    return type(one)(
        faces=corners, materials=np.concatenate([one.materials, np.full(len(moved), material)]), **gathered
    )


def strap_under_chin(adult, side):
    """A webbing strap from in front of an ear to the middle under the chin."""
    turns = np.linspace(78.0, 0.0, 12) * side
    rises = np.concatenate([np.linspace(8.0, -62.0, 8), np.linspace(-66.0, -74.0, 4)])
    way = ways(turns, rises)
    away = np.nan_to_num(np.array([adult.reach(MIDDLE, one) for one in way]), nan=0.11)
    for _ in range(6):
        away[1:-1] = np.maximum(away[1:-1], away[1:-1] * 0.5 + (away[2:] + away[:-2]) * 0.25)
    curve = MIDDLE + way * (away + 0.003)[:, None]
    for _ in range(4):
        curve[1:-1] = curve[1:-1] * 0.5 + (curve[2:] + curve[:-2]) * 0.25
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
    curve, way = over_the_top(adult, 0.0045, -12.0, lean=18.0)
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
    )


def sweat_band(adult):
    band = band_around(adult, 0.968, 0.905, 0.044, 0.0045, 0.0042, bulge=0.0035, steps=56)
    stripe = band_around(adult, 0.9835, 0.9205, 0.012, 0.0083, 0.001, SECOND, 56)
    return Model(
        joined(band, stripe),
        spacing=0.05,
        clearance=0.002,
        up=shifted(y=0.014),
        grow=scaled(MIDDLE, 0.04),
        growth=0.0,
        joints=("head",),
        presses=True,
    )


def crown(adult):
    steps = 80
    turns = turns_of(steps)
    rims = rim_on_plane(adult, turns, 0.984, 0.962, 0.006)
    way = ways(turns, rims)
    foot = MIDDLE + way * (adult.skull(way) + 0.006)[:, None]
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
    )


def headphones(adult):
    curve, way = over_the_top(adult, 0.012, 8.0, z=0.046, steps=29)
    sideways = np.cross(unit(np.gradient(curve, axis=0)), way)
    ends = np.array([[0.108 * side, 0.935, 0.046] for side in (-1.0, 1.0)])
    curve = np.concatenate([ends[:1], curve, ends[1:]])
    sideways = np.concatenate([sideways[:1], sideways, sideways[-1:]])
    for _ in range(3):
        curve[1:-1] = curve[1:-1] * 0.5 + (curve[2:] + curve[:-2]) * 0.25
    band = sweep(curve, rounded(0.026, 0.005, 0.0022, 3), up=sideways)
    pad = sweep(
        curve[8:-8] - (curve[8:-8] - MIDDLE) * 0.045,
        rounded(0.022, 0.007, 0.0032, 3),
        up=sideways[8:-8],
        material=SECOND,
    )
    parts = [band, pad]
    for side in (-1.0, 1.0):
        turned = frame((side, 0.0, 0.06), (0.0, 1.0, 0.0))
        spot = np.array([0.099 * side, 0.885, 0.046])
        np.array([0.84, 1.0, 1.0])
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
        arm = block(rounded(0.016, 0.062, 0.006), 0.006, 0.002)
        parts.append(arm.moved(turned, spot + [0.006 * side, 0.034, 0.0]))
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
    )
