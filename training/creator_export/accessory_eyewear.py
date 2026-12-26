"""Glasses and an eye patch."""

import numpy as np
from accessory_body import HEAD_MIDDLE
from accessory_model import MAIN, SECOND, STIFF, THIRD, Model, shifted
from accessory_shapes import about, ball, circle, frame, grid, joined, rounded, slab, sweep, taut, tube, unit, welded

EYE = np.array([0.0313, 0.9039, 0.129])
"""The middle of the left eye."""
FRONT = 0.1635
"""How far forward the bridge of glasses lies."""
WRAP = 1.6
"""How much glasses bend around the face: how far a point lies back, over the square of how far it is to the side."""
TILT = -7.0
"""How far the lower edge of glasses leans to the cheeks, in degrees."""
EAR_TOP = np.array([0.0785, 0.9105, 0.044])
"""Where the arm of glasses lies on the left ear."""
BEHIND_EAR = np.array([0.0765, 0.882, 0.0205])


def smoothstep(low, high, value):
    t = np.clip((value - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def onto_face(points, wrap=WRAP):
    """Takes what is drawn flat, x and y from between the eyes and z outwards, onto the front of glasses."""
    x, y, z = points[:, 0], points[:, 1], points[:, 2]
    way = np.stack([2.0 * wrap * x, np.zeros(len(x)), np.ones(len(x))], axis=1)
    curved = np.stack([x, y, -wrap * x * x], axis=1) + unit(way) * z[:, None]
    return curved @ about((1, 0, 0), TILT).T + [0.0, EYE[1] - 0.0015, FRONT]


def smooth_outline(corners, steps=40):
    """A closed smooth curve through `corners`."""
    corners = np.asarray(corners, dtype=float)
    count = len(corners)
    at = np.linspace(0.0, count, steps, endpoint=False)
    index = at.astype(int)
    t = (at - index)[:, None]
    a, b, c, d = (corners[(index + k) % count] for k in (-1, 0, 1, 2))
    return 0.5 * (2.0 * b + (c - a) * t + (2.0 * a - 5.0 * b + 4.0 * c - d) * t**2 + (3.0 * b - 3.0 * c + d - a) * t**3)


def flat(outline, z=0.0):
    return np.concatenate([outline, np.full((len(outline), 1), z)], axis=1)


def lens(outline, bulge=0.0022, rings=5):
    """A thin curved pane within `outline`."""
    middle = outline.mean(axis=0)
    shares = np.linspace(1.0, 0.0, rings)
    rows = np.stack([flat(middle + (outline - middle) * share, bulge * (1.0 - share**2)) for share in shares])
    rows = np.concatenate([rows, rows[:, :1]], axis=1)
    return welded(grid(rows[::-1, ::-1], rows[::-1, ::-1, :2], THIRD))


def arm(hinge, profile, material=MAIN, reach=1.0):
    """The left arm of glasses from its hinge to behind the ear."""
    points = [
        hinge,
        hinge * [0.0, 0.0, 0.0] + [hinge[0] + 0.0012, hinge[1] + 0.0003, hinge[2] - 0.010],
        [0.0770, 0.9100, 0.098],
        EAR_TOP,
        [0.0785, 0.9040, 0.0305],
        EAR_TOP + (BEHIND_EAR - EAR_TOP) * 0.62 + [0.0, 0.0, -0.004],
        BEHIND_EAR,
    ]
    points = np.array(points)
    if reach < 1.0:
        points = points[:4]
    lengths = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))])
    at = np.linspace(0.0, lengths[-1], 22)
    curve = np.stack([np.interp(at, lengths, points[:, axis]) for axis in range(3)], axis=1)
    for _ in range(3):
        curve[1:-1] = curve[1:-1] * 0.5 + (curve[2:] + curve[:-2]) * 0.25
    share = at / lengths[-1]
    heights = np.interp(share, [0.0, 0.3, 0.65, 0.9, 1.0], profile[1])
    sizes = np.stack([heights / profile[0], np.ones(len(at))], axis=1)
    outline = rounded(profile[0], profile[2], profile[2] * 0.42, 3)
    return sweep(curve, outline, up=(0.0, 1.0, 0.0), material=material, sizes=sizes)


def pads(gap=0.0075, low=-0.009):
    """The two pads on the nose with their wires."""
    parts = []
    for side in (-1.0, 1.0):
        spot = np.array([gap * side, low, -0.0095])
        turned = frame((side * 0.75, 0.1, 0.85), (0.0, 1.0, 0.0))
        parts.append(ball(1.0, 10, SECOND).moved(scale=(0.0028, 0.0056, 0.0012)).moved(turned, spot))
        wire = np.array(
            [
                [side * 0.0118, low + 0.004, -0.0004],
                [side * 0.0115, low + 0.004, -0.0060],
                [side * 0.0088, low + 0.001, -0.0085],
            ]
        )
        parts.append(tube(wire, 0.0005, 5))
    return parts


def held_by_face():
    """A front held by the brow and the nose, and arms by the ears."""
    back = lambda pivots: smoothstep(0.140, 0.055, pivots[:, 2])
    left, right = (lambda pivots, side=side: back(pivots) * (pivots[:, 0] * side > 0.0) for side in (1.0, -1.0))
    return [
        ((0.0, 0.915, 0.135), 0.052, lambda pivots: 1.0 - back(pivots)),
        ((0.0785, 0.900, 0.040), 0.030, left),
        ((-0.0785, 0.900, 0.040), 0.030, right),
    ]


def glasses(front, hinge, profile, wrap=WRAP):
    """Glasses with the parts `front`, drawn flat, and arms from `hinge`, also flat."""
    ahead = joined(front).bent(lambda points: onto_face(points, wrap))
    start = onto_face(np.array([hinge]), wrap)[0]
    left = arm(start, profile)
    share = lambda pivots: smoothstep(0.055, 0.140, pivots[:, 2])[:, None]
    grow = lambda pivots: (pivots - [0.0, EYE[1], FRONT]) * [0.12, 0.12, 0.0] * share(pivots)
    down = lambda pivots: np.array([0.0, 0.0065, -0.0010]) * share(pivots)
    return Model(
        joined(ahead, left, left.mirrored()), holds=held_by_face(), joints=("head",), up=down, grow=grow, growth=0.0
    )


def both(outline):
    """`outline` of the left lens and of the right one, both counter-clockwise."""
    return [outline, outline[::-1] * [-1.0, 1.0]]


def framed(outlines, width, depth, material=MAIN):
    rim = rounded(depth, width, min(width, depth) * 0.4, 2)
    return [sweep(flat(outline), rim, True, up=(0.0, 0.0, 1.0), material=material) for outline in outlines]


def round_glasses(adult):
    lenses = both(circle(0.0232, 36) + [0.0335, -0.003])
    bridge = tube(
        np.array(
            [
                [-0.0108, 0.0015, 0.0],
                [-0.006, 0.0048, 0.0014],
                [0.0, 0.0058, 0.0018],
                [0.006, 0.0048, 0.0014],
                [0.0108, 0.0015, 0.0],
            ]
        ),
        0.0010,
        7,
    )
    lugs = [
        tube(
            np.array([[0.0562 * side, 0.0010, 0.0], [0.0610 * side, 0.0035, 0.0], [0.0655 * side, 0.0040, -0.0008]]),
            0.0011,
            7,
        )
        for side in (-1.0, 1.0)
    ]
    front = [framed(lenses, 0.0016, 0.0024), [lens(outline) for outline in lenses], bridge, lugs, pads()]
    return glasses(
        [one for part in front for one in (part if isinstance(part, list) else [part])],
        (0.0655, 0.0040, -0.0012),
        (0.0020, [0.0024, 0.0020, 0.0022, 0.0034, 0.0036], 0.0016),
    )


def thick_front(outline, width, bridge, lug):
    lenses = both(outline)
    parts = framed(lenses, width, 0.0042) + [lens(one) for one in lenses]
    over = np.linspace(-1.0, 1.0, 9)
    parts.append(
        sweep(
            np.stack([over * 0.0105, bridge + 0.0024 * (1.0 - over**2), 0.0008 * (1.0 - over**2)], axis=1),
            rounded(0.0060, 0.0036, 0.0015, 2),
            up=(0.0, 1.0, 0.0),
        )
    )
    for side in (-1.0, 1.0):
        curve = np.array([lug[0], lug[1]]) * [side, 1.0, 1.0]
        parts.append(sweep(curve, rounded(0.0075, 0.0040, 0.0016, 2), up=(0.0, 1.0, 0.0)))
        stud = ball(1.0, 8, SECOND).moved(scale=(0.0019, 0.0008, 0.0006))
        parts.append(stud.moved(shift=(curve[0] + curve[1]) / 2.0 + [0.0, 0.0, 0.0021]))
    return parts


def square_glasses(adult):
    outline = smooth_outline(
        [
            (0.0580, 0.0120),
            (0.0590, 0.0020),
            (0.0545, -0.0155),
            (0.0470, -0.0215),
            (0.0260, -0.0215),
            (0.0165, -0.0150),
            (0.0125, 0.0020),
            (0.0140, 0.0125),
            (0.0230, 0.0150),
            (0.0490, 0.0155),
        ],
        40,
    )
    parts = thick_front(outline, 0.0036, 0.0045, [(0.0590, 0.0085, 0.0), (0.0672, 0.0085, -0.0010)])
    return glasses(parts, (0.0675, 0.0085, -0.0022), (0.0064, [0.0068, 0.0060, 0.0050, 0.0062, 0.0058], 0.0034))


def cat_eye_glasses(adult):
    outline = smooth_outline(
        [
            (0.0625, 0.0190),
            (0.0590, 0.0050),
            (0.0520, -0.0120),
            (0.0400, -0.0190),
            (0.0250, -0.0170),
            (0.0150, -0.0070),
            (0.0125, 0.0040),
            (0.0190, 0.0100),
            (0.0350, 0.0125),
            (0.0510, 0.0165),
        ],
        40,
    )
    parts = thick_front(outline, 0.0034, 0.0030, [(0.0610, 0.0160, 0.0), (0.0676, 0.0160, -0.0010)])
    return glasses(parts, (0.0678, 0.0155, -0.0022), (0.0054, [0.0080, 0.0056, 0.0044, 0.0056, 0.0050], 0.0032))


def aviator_glasses(adult):
    outline = smooth_outline(
        [
            (0.0600, 0.0100),
            (0.0610, -0.0040),
            (0.0540, -0.0220),
            (0.0400, -0.0300),
            (0.0260, -0.0250),
            (0.0140, -0.0080),
            (0.0115, 0.0040),
            (0.0170, 0.0120),
            (0.0340, 0.0148),
            (0.0510, 0.0150),
        ],
        44,
    )
    lenses = both(outline)
    bars = [
        tube(np.array([[-0.0125, 0.0050, 0.0], [0.0, 0.0062, 0.0012], [0.0125, 0.0050, 0.0]]), 0.0011, 7),
        tube(
            np.array(
                [
                    [-0.0260, 0.0142, 0.0],
                    [-0.0120, 0.0152, 0.0014],
                    [0.0, 0.0155, 0.0018],
                    [0.0120, 0.0152, 0.0014],
                    [0.0260, 0.0142, 0.0],
                ]
            ),
            0.0012,
            7,
        ),
    ]
    lugs = [
        tube(
            np.array([[0.0600 * side, 0.0085, 0.0], [0.0645 * side, 0.0100, 0.0], [0.0682 * side, 0.0095, -0.0010]]),
            0.0013,
            7,
        )
        for side in (-1.0, 1.0)
    ]
    parts = framed(lenses, 0.0015, 0.0022) + [lens(one, 0.0035) for one in lenses] + bars + lugs + pads(low=-0.011)
    return glasses(parts, (0.0682, 0.0095, -0.0014), (0.0020, [0.0026, 0.0022, 0.0024, 0.0036, 0.0038], 0.0016))


def half_rim_glasses(adult):
    outline = smooth_outline(
        [
            (0.0565, 0.0100),
            (0.0565, -0.0060),
            (0.0500, -0.0165),
            (0.0350, -0.0190),
            (0.0200, -0.0165),
            (0.0130, -0.0050),
            (0.0135, 0.0100),
            (0.0210, 0.0118),
            (0.0350, 0.0122),
            (0.0490, 0.0118),
        ],
        40,
    )
    lenses = both(outline)
    rims = []
    for one in lenses:
        upper = one[one[:, 1] > -0.0035]
        upper = upper[np.argsort(-np.arctan2(upper[:, 1] + 0.030, np.abs(upper[:, 0]) - 0.035))]
        rims.append(sweep(flat(upper), rounded(0.0032, 0.0030, 0.0012, 2), up=(0.0, 0.0, 1.0)))
    bridge = tube(np.array([[-0.0125, 0.0060, 0.0], [0.0, 0.0085, 0.0016], [0.0125, 0.0060, 0.0]]), 0.0012, 7)
    lugs = [
        tube(np.array([[0.0560 * side, 0.0075, 0.0], [0.0672 * side, 0.0080, -0.0010]]), 0.0015, 7)
        for side in (-1.0, 1.0)
    ]
    parts = rims + [lens(one) for one in lenses] + [bridge] + lugs + pads()
    return glasses(parts, (0.0672, 0.0080, -0.0014), (0.0034, [0.0036, 0.0030, 0.0030, 0.0044, 0.0044], 0.0022))


def sports_glasses(adult):
    across = np.linspace(-0.0680, 0.0680, 41)
    away = np.abs(across) / 0.068
    upper = 0.0165 - 0.0040 * away**2
    lower = -0.0270 * np.sqrt(np.clip(1.0 - away**3.2, 0.0, 1.0)) + 0.0190 * np.exp(-((across / 0.0105) ** 2)) + 0.0035
    lower = np.minimum(lower, upper - 0.0065)
    shares = np.linspace(0.0, 1.0, 8)
    rows = np.stack(
        [
            np.stack([across, upper + (lower - upper) * share, np.full(41, 0.0015 * np.sin(np.pi * share))], axis=1)
            for share in shares
        ]
    )
    pane = grid(rows, rows[..., :2], THIRD)
    bar = sweep(
        np.stack([across, upper + 0.0012, np.zeros(41)], axis=1), rounded(0.0052, 0.0044, 0.0018, 2), up=(0.0, 1.0, 0.0)
    )
    pad = [
        ball(1.0, 10, SECOND)
        .moved(scale=(0.0030, 0.0075, 0.0018))
        .moved(frame((side * 0.75, 0.1, 0.85), (0, 1, 0)), (side * 0.0085, -0.0070, -0.0100))
        for side in (-1.0, 1.0)
    ]
    stem = [
        tube(
            np.array([[side * 0.0096, -0.0070, 0.0003], [side * 0.0086, -0.0070, -0.0100]]), 0.0014, 7, material=SECOND
        )
        for side in (-1.0, 1.0)
    ]
    return glasses(
        [pane, bar, *pad, *stem],
        (0.0680, 0.0137, -0.0010),
        (0.0080, [0.0100, 0.0085, 0.0070, 0.0066, 0.0050], 0.0032),
        1.9,
    )


def strap_between(adult, left, right):
    """A strap pulled tight around the head from `left`, a place in front, by the left ear to `right`, with hair beneath
    it at the back."""
    back = np.array([0.0, 0.960, -0.060])
    up = unit(np.cross(left - back, right - back))
    up = up * np.sign(up[1])
    middle = np.array(HEAD_MIDDLE)
    middle[1] += (back - middle) @ up / up[1]
    ahead = unit(np.cross([1.0, 0.0, 0.0], up))
    side = np.cross(up, ahead)
    turn = lambda place: np.arctan2((place - middle) @ side, (place - middle) @ ahead)
    turns = np.linspace(turn(left) - 0.10, turn(right) + 0.10 + 2.0 * np.pi * (turn(right) < turn(left)), 64)
    ways = ahead * np.cos(turns)[:, None] + side * np.sin(turns)[:, None]
    away = np.full(len(turns), 0.09)
    over = 0.0016 + 0.0020 * smoothstep(0.2, -0.4, np.cos(turns))
    for _ in range(12):
        from_middle = middle + ways * away[:, None] - HEAD_MIDDLE
        away += adult.skull(from_middle) + over - np.linalg.norm(from_middle, axis=1)
    curve, _ = taut(middle + ways * away[:, None], middle, ahead, side, turns)
    return sweep(curve, rounded(0.0085, 0.0014, 0.0005, 1), up=up, material=SECOND)


def eye_patch(adult):
    """A patch over the left eye with a strap around the head."""
    outline = smooth_outline(
        [
            (0.0225, 0.0135),
            (0.0265, -0.0020),
            (0.0190, -0.0190),
            (0.0, -0.0265),
            (-0.0170, -0.0170),
            (-0.0215, 0.0010),
            (-0.0170, 0.0150),
            (0.0, 0.0180),
        ],
        40,
    )
    start = np.stack([outline[:, 0] * 0.6 + EYE[0] * 0.6, outline[:, 1] + EYE[1], np.full(len(outline), 0.06)], axis=1)
    way = unit(np.stack([(outline[:, 0] + EYE[0]) * 0.4, np.zeros(len(outline)), np.full(len(outline), 0.12)], axis=1))
    away = np.array([adult.reach(one, ahead) for one, ahead in zip(start, way)])
    edge = start + way * (away + 0.0022)[:, None]
    for _ in range(4):
        edge = edge * 0.5 + (np.roll(edge, 1, axis=0) + np.roll(edge, -1, axis=0)) * 0.25
    middle = np.array([EYE[0], EYE[1] - 0.002, 0.1515])
    shares = np.linspace(1.0, 0.0, 7)[:, None, None]
    sheet = middle + (edge - middle) * shares + np.array([0.004, 0.0, 0.010]) * shares * (1.0 - shares) ** 0.8
    closed = np.concatenate([sheet, sheet[:, :1]], axis=1)
    patch = slab(closed[::-1, ::-1], 0.0018, closed[::-1, ::-1, :2], MAIN)
    band = strap_between(
        adult, *(edge[np.argmax((edge - middle) @ way)] for way in ([1.0, 0.25, 0.0], [-1.0, 1.0, 0.0]))
    )
    return Model(
        joined(patch, band),
        spacing=0.025,
        clearance=0.0012,
        up=shifted(y=0.004),
        growth=0.0,
        joints=("head",),
        grow=lambda pivots: (
            (pivots - EYE) * smoothstep(0.05, 0.03, np.linalg.norm(pivots - EYE, axis=1))[:, None] * 0.12
        ),
        presses=True,
        stiffness=STIFF,
    )
