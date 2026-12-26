"""Earrings, piercings, necklaces and rings."""

import numpy as np
from accessory_model import MAIN, SECOND, THIRD, Model, shifted
from accessory_shapes import (
    Band,
    about,
    ball,
    block,
    cut_stone,
    frame,
    frames_along,
    joined,
    lathe,
    ring,
    rounded,
    sweep,
    taut,
    tube,
    unit,
)

UP = np.array([0.0, 1.0, 0.0])
LOBE = np.array([0.0790, 0.8598, 0.0517])
"""The middle of the hole in the left ear lobe."""
LOBE_FACE = np.array([0.0820, 0.8598, 0.0526])
LOBE_WAY = unit(np.array([0.95, 0.0, 0.31]))
"""The way the front of the left ear lobe faces."""


NECK = (0.786, 0.034, 0.27)
"""Where a band around the neck lies: the height and the depth of its middle, and how much higher its back is than its
front, over how far it lies behind."""
COLLAR = (0.777, 0.034, 0.34)
"""Where a band lies that is worn under a collar."""


def on(way, spot, up=UP):
    """What moves a solid that stands on z = 0 onto `spot`, facing along `way`."""
    return lambda one: one.moved(frame(way, up), spot)


def set_stone(radius, sides=8, material=THIRD, metal=MAIN):
    """A cut stone in a claw setting that stands on z = 0."""
    rise = radius * 0.95
    cup = lathe([(radius * 0.45, 0.0), (radius * 0.75, rise * 0.55), (radius * 0.98, rise)], 16, metal)
    cup = cup.moved(about((1, 0, 0), 90.0))
    claws = []
    for turn in np.radians(np.arange(4) * 90.0 + 45.0):
        out = np.array([np.cos(turn), np.sin(turn), 0.0])
        claws.append(
            tube(
                np.stack(
                    [
                        out * radius * 0.9 + [0, 0, rise * 0.6],
                        out * radius * 1.05 + [0, 0, rise * 1.05],
                        out * radius * 0.86 + [0, 0, rise * 1.28],
                    ]
                ),
                radius * 0.13,
                5,
                material=metal,
            )
        )
    return joined(cup, claws, cut_stone(radius, material, sides).moved(shift=(0.0, 0.0, rise)))


def earring(solid, pivot=LOBE, growth=0.6):
    return Model(
        solid.held(pivot),
        holds=[(pivot, 0.014, None)],
        keeps_size=True,
        joints=("head",),
        growth=growth,
        up=shifted(y=0.0025),
        along=shifted(z=-0.0025, x=-0.0006),
    )


def clutch():
    """What holds an earring from behind the lobe, with the post that runs through it."""
    behind = LOBE - LOBE_WAY * 0.0020
    post = tube(np.stack([behind, LOBE_FACE + LOBE_WAY * 0.0006]), 0.0004, 6)
    return joined(on(-LOBE_WAY, behind)(ball(1.0, 8).moved(scale=(0.0020, 0.0020, 0.0014))), post)


def stud_earring(adult):
    head = ball(0.0023, 14).moved(shift=LOBE_FACE + LOBE_WAY * 0.0014)
    return earring(joined(head, clutch()))


def gem_earring(adult):
    return earring(joined(on(LOBE_WAY, LOBE_FACE - LOBE_WAY * 0.0002)(set_stone(0.0027)), clutch()))


HOOP_WAY = unit(np.array([0.78, 0.0, -0.62]))
"""The way a hoop runs through the left ear lobe."""


def hoop_earring(adult, radius=0.0150, size=0.00115):
    turned = frame(np.cross(HOOP_WAY, UP), UP)
    hoop = ring(radius, size, 48, 8).moved(turned, LOBE - UP * (radius - 0.0002))
    return earring(hoop, growth=0.75)


def drop_earring(adult):
    hook = np.array(
        [[0.0, 0.0, 0.0], [0.0016, 0.0010, 0.0], [0.0042, 0.0002, 0.0], [0.0050, -0.0030, 0.0], [0.0050, -0.0072, 0.0]]
    )
    turned = frame(np.cross(LOBE_WAY, UP), UP)
    side = lambda one: one.moved(turned, LOBE)
    profile = [
        (0.0, -0.0290),
        (0.0020, -0.0286),
        (0.0036, -0.0268),
        (0.0042, -0.0245),
        (0.0036, -0.0215),
        (0.0022, -0.0178),
        (0.0009, -0.0148),
        (0.0007, -0.0140),
    ]
    middle = np.array([0.0050, 0.0, 0.0])
    drop = lathe(profile, 16, THIRD).moved(shift=middle)
    cap = lathe([(0.0011, -0.0150), (0.0017, -0.0142), (0.0010, -0.0126), (0.0, -0.0122)], 10).moved(shift=middle)
    bead = ball(0.0016, 10, SECOND).moved(shift=middle + [0.0, -0.0088, 0.0])
    link = ring(0.0010, 0.0003, 10, 4).moved(shift=middle + [0.0, -0.0112, 0.0])
    curve = tube(hook, 0.00042, 6)
    return earring(side(joined(curve, drop, cap, bead, link)))


def helix_ring(adult):
    spot = np.array([0.0880, 0.8885, 0.0345])
    along = unit(np.array([0.10, 0.93, 0.25]))
    hoop = ring(0.0046, 0.0006, 26, 7).moved(frame(along, (1.0, 0.0, 0.0)), spot + [-0.0030, 0.0, 0.0012])
    bead = ball(0.0013, 9, SECOND).moved(shift=spot + [0.0010, 0.0, -0.0010])
    return earring(joined(hoop, bead), spot, 0.35)


def piercing(solid, spot, up=None, along=None, joints=None, growth=0.5):
    return Model(
        solid.held(spot), holds=[(spot, 0.009, None)], keeps_size=True, joints=joints, growth=growth, up=up, along=along
    )


def nose_stud(adult):
    spot, way = adult.touch((0.10, 0.8660, 0.1560), (-1.0, 0.0, 0.0))
    return piercing(
        on(way, spot - way * 0.0004)(set_stone(0.0014, 6)), spot, shifted(y=0.0020), shifted(z=0.0015, x=-0.0011)
    )


def nose_ring(adult):
    spot, way = adult.touch((0.10, 0.8635, 0.1600), (-1.0, 0.0, 0.0))
    out = unit(way * [1.0, 0.0, 1.0])
    middle = spot - out * 0.0023 - UP * 0.0035
    return piercing(
        ring(0.0042, 0.00055, 28, 7).moved(frame(np.cross(out, UP), UP), middle),
        spot,
        shifted(y=0.0015),
        shifted(z=0.0015, x=-0.0011),
    )


def septum_ring(adult):
    spot, _ = adult.touch((0.0, 0.8505, 0.1650), (0.0, 1.0, 0.0))
    turns = np.radians(np.linspace(-62.0, 242.0, 26))
    size = 0.0056
    arc = np.stack([np.cos(turns), np.sin(turns), np.zeros(26)], axis=1) * size
    lean = frame((0.0, -0.30, 1.0), UP)
    balls = [ball(0.0014, 10, SECOND).moved(shift=arc[end]) for end in (0, -1)]
    hoop = joined(tube(arc, 0.00065, 7), balls).moved(lean, spot + [0.0, -0.0028, 0.0])
    return piercing(hoop, spot, shifted(y=0.0015))


def brow_barbell(adult):
    ends = [adult.touch((0.0440, y, 0.30), (0.0, 0.0, -1.0)) for y in (0.9345, 0.9225)]
    out = unit(ends[0][1] + ends[1][1])
    spot = (ends[0][0] + ends[1][0]) / 2.0
    knobs = [ball(0.0016, 12, SECOND).moved(shift=point + way * 0.0011) for point, way in ends]
    bar = tube(
        np.stack([ends[0][0] + ends[0][1] * 0.0006, spot - out * 0.0012, ends[1][0] + ends[1][1] * 0.0006]), 0.0006, 6
    )
    return piercing(joined(knobs, bar), spot, shifted(y=0.0015), shifted(x=0.0060, z=-0.0036))


def lip_ring(adult):
    low, way = adult.touch((0.0125, 0.8175, 0.30), (0.0, 0.0, -1.0))
    middle = low + [0.0, 0.0066, -0.0014]
    hoop = ring(0.0071, 0.00065, 30, 7).moved(frame((1.0, 0.0, 0.10), UP), middle)
    bead = ball(0.0014, 10, SECOND).moved(shift=middle + [0.0, -0.0010, 0.0070])
    return piercing(joined(hoop, bead), low, None, shifted(x=0.0060, z=-0.0022))


def labret_stud(adult):
    spot, way = adult.touch((0.0, 0.8135, 0.30), (0.0, 0.0, -1.0))
    return piercing(
        joined(ball(0.0019, 12).moved(shift=spot + way * 0.0010)), spot, shifted(y=0.0025), shifted(x=0.0120, z=-0.0030)
    )


def evenly(curve, count):
    """`count` points on the closed `curve`, equally far apart, and how long it is."""
    closed = np.concatenate([curve, curve[:1]])
    lengths = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(closed, axis=0), axis=1))])
    at = np.linspace(0.0, lengths[-1], count, endpoint=False)
    return np.stack([np.interp(at, lengths, closed[:, axis]) for axis in range(3)], axis=1), lengths[-1]


def loop(adult, nape, front, count, lift, bend=2.1, side=0.066):
    """The way of a necklace around the neck from the middle of the chest, whose front lies at the height `front` and
    whose back at `nape`: its points `lift` outside of the skin, the ways out and its length. It crosses the shoulders
    `side` metres from the middle; the lower `bend`, the more pointed its front."""
    top = np.array([side, nape - 0.022, 0.006])
    down = np.linspace(0.0, np.pi / 2.0, 60)[::-1]
    ahead = np.stack(
        [
            side * np.cos(down) ** (2.0 / bend),
            top[1] - (top[1] - front) * np.sin(down) ** (2.0 / bend),
            0.105 - 0.099 * np.cos(down) ** 1.5,
        ],
        axis=1,
    )
    back = np.linspace(0.0, np.pi / 2.0, 30)[1:]
    behind = np.stack(
        [side * np.cos(back), top[1] + (nape - top[1]) * np.sin(back), 0.006 - 0.042 * np.sin(back)], axis=1
    )
    half = np.concatenate([ahead, behind])
    curve, _ = evenly(np.concatenate([half, half[-2:0:-1] * [-1.0, 1.0, 1.0]]), 240)
    for step in range(8):
        near = adult.nearest(curve, 24)
        out = unit(adult.normals[near].mean(axis=1))
        off = adult.points[near].mean(axis=1) - curve
        curve = curve + out * (off * out).sum(axis=1, keepdims=True)
        for _ in range(4):
            curve = curve * 0.5 + (np.roll(curve, 1, axis=0) + np.roll(curve, -1, axis=0)) * 0.25
    curve, length = evenly(curve, count)
    out = unit(adult.normals[adult.nearest(curve, 24)].mean(axis=1))
    return curve + out * lift, out, length


def necklace(solid, lift, shorter, clearance=None):
    """A necklace that lies on whatever is on the chest. `shorter` is how far its front moves up when it is raised."""
    ahead = lambda pivots: np.clip((pivots[:, 2] - 0.02) / 0.11, 0.0, 1.0)[:, None] ** 1.3
    return Model(
        solid,
        spacing=0.026,
        clearance=lift if clearance is None else clearance,
        lies=True,
        up=lambda pivots: np.array([0.0, shorter, -shorter * 0.25]) * ahead(pivots),
        growth=0.5,
    )


def fine_chain(curve, radius=0.00085):
    """A thin chain as a string of small beads."""
    sizes = np.where(np.arange(len(curve)) % 2 == 0, 1.0, 0.45)
    return tube(curve, radius, 5, True, sizes=np.stack([sizes, sizes], axis=1))


def linked(curve, ways, length, wide, wire, corners=10):
    """A flat chain along the closed `curve`, whose faces look along `ways`: oval links as long and as wide as given,
    each twisted so that its ends pass through its neighbours."""
    along, _, _ = frames_along(curve, True)
    turns = np.linspace(0.0, 2.0 * np.pi, corners, endpoint=False)
    x, y = np.cos(turns), np.sin(turns)
    lean = np.radians(38.0) * x
    oval = np.stack([x * length / 2.0, y * np.cos(lean) * wide / 2.0, y * np.sin(lean) * wide / 2.0], axis=1)
    links = []
    for spot, ahead, way in zip(curve, along, ways):
        across = unit(np.cross(way, ahead))
        turned = np.stack([ahead, across, np.cross(ahead, across)], axis=1)
        links.append(tube(oval, wire, 5, True).moved(turned, spot).held(spot))
    return joined(links)


def chain_necklace(adult):
    curve, out, length = loop(adult, 0.788, 0.705, 74, 0.0022)
    return necklace(linked(curve, out, length / 74.0 * 1.62, 0.0066, 0.00095), 0.0022, 0.030)


def hanging(adult, front, count=230):
    curve, out, _ = loop(adult, 0.790, front, count, 0.0012, 1.5)
    return curve, out[0], fine_chain(curve)


def pendant_necklace(adult):
    curve, way, chain = hanging(adult, 0.680)
    spot = curve[0]
    down = unit(np.cross(np.cross(way, UP), way))
    profile = [
        (0.0, -0.0205),
        (0.0030, -0.0200),
        (0.0052, -0.0178),
        (0.0060, -0.0150),
        (0.0052, -0.0118),
        (0.0030, -0.0080),
        (0.0012, -0.0052),
        (0.0, -0.0044),
    ]
    turned = frame(way, UP)
    stone = lathe(profile, 18, THIRD, (1.0, 0.55)).moved(turned, spot + way * 0.0018)
    edge = np.array(profile)
    outline = np.concatenate(
        [
            np.stack([edge[:, 0], edge[:, 1], np.zeros(8)], axis=1),
            np.stack([-edge[-2:0:-1, 0], edge[-2:0:-1, 1], np.zeros(6)], axis=1),
        ]
    )
    rim = tube(outline * [1.06, 1.02, 1.0], 0.0009, 6, True).moved(turned, spot + way * 0.0014)
    bail = ring(0.0020, 0.0006, 14, 6).moved(turned @ about(UP, 90.0), spot - down * -0.0 - UP * 0.0022 + way * 0.0004)
    return necklace(joined(chain, joined(stone, rim, bail).held(spot)), 0.0012, 0.035)


def dog_tags(adult):
    curve, way, chain = hanging(adult, 0.640, 200)
    spot = curve[0]
    outline = rounded(0.0270, 0.0460, 0.0125, 6)
    tags = []
    for turn, lift, drop in ((6.0, 0.0008, -0.0265), (-9.0, 0.0028, -0.0262)):
        plate = block(outline, 0.0013, 0.0004)
        lines = [
            block(rounded(width, 0.0014, 0.0005, 1), 0.00035, 0.0001).moved(shift=(0.0, y, 0.0013))
            for y, width in ((0.0050, 0.0150), (0.0010, 0.0180), (-0.0030, 0.0120), (-0.0070, 0.0160))
        ]
        eye = ring(0.0024, 0.0004, 12, 5, SECOND).moved(shift=(0.0, 0.0200, 0.0010))
        tag = joined(plate, lines, eye).moved(shift=(0.0, drop + 0.0025, 0.0)).moved(about((0, 0, 1), turn))
        tags.append(tag.moved(frame(way, UP), spot + way * lift))
    return necklace(joined(chain, joined(tags).held(spot)), 0.0012, 0.040)


def pearl_necklace(adult):
    curve, _, length = loop(adult, 0.792, 0.722, 56, 0.0036)
    radius = length / 56.0 * 0.5
    pearls = [ball(radius * 1.02, 10, THIRD).moved(shift=spot).held(spot) for spot in curve]
    return necklace(joined(pearls), radius, 0.018)


def neck_band(adult, width, place=NECK, lift=0.0010):
    """A ribbon pulled tight around the neck, the places along its middle from the front around by the left, the ways
    out there and the way up."""
    middle, up = np.array([0.0, place[0], place[1]]), unit(np.array([0.0, 1.0, place[2]]))
    ahead, left = np.cross([1.0, 0.0, 0.0], up), np.array([1.0, 0.0, 0.0])
    skin, _ = adult.around(middle, -up, ahead, 96, True, 4)
    turns = np.linspace(0.0, 2.0 * np.pi, 72, endpoint=False)
    curve, _ = taut(skin, middle, ahead, left, turns)
    for _ in range(3):
        curve = curve * 0.5 + (np.roll(curve, 1, axis=0) + np.roll(curve, -1, axis=0)) * 0.25
    ways = unit(np.cross(np.roll(curve, -1, axis=0) - np.roll(curve, 1, axis=0), -up))
    ways = ways * np.sign((ways * (curve - middle)).sum(axis=1, keepdims=True))
    curve = curve + ways * (lift + 0.0008)
    band = sweep(curve, rounded(width, 0.0016, 0.0006, 2), True, up=np.broadcast_to(up, curve.shape))
    return band, curve, ways, up


def choker(adult):
    band, curve, ways, up = neck_band(adult, 0.0130)
    spot = curve[0] + ways[0] * 0.0008 - up * 0.0065
    ahead = unit(ways[0] * [0.0, 0.0, 1.0])
    turned = frame(ahead, UP)
    hang = spot + ahead * 0.0016
    clasp = block(rounded(0.0060, 0.0050, 0.0012, 2), 0.0014, 0.0004, SECOND)
    clasp = clasp.moved(frame(ways[0], up), spot + up * 0.0010 - ways[0] * 0.0004)
    small = ring(0.0021, 0.0006, 14, 6, SECOND).moved(turned @ about(UP, 90.0), hang - UP * 0.0022)
    hoop = ring(0.0062, 0.0009, 28, 7, SECOND).moved(turned, hang - UP * 0.0098)
    gem = cut_stone(0.0030, THIRD).moved(turned, hang - UP * 0.0098 + ahead * 0.0006)
    seat = ring(0.0031, 0.0007, 20, 6, SECOND).moved(turned, hang - UP * 0.0098)
    arms = [
        tube(np.array([[0.0030, 0.0, 0.0], [0.0060, 0.0, 0.0]]) @ about((0, 0, 1), turn).T, 0.0005, 5, material=SECOND)
        for turn in (0.0, 90.0, 180.0, 270.0)
    ]
    arms = joined(arms).moved(turned, hang - UP * 0.0098)
    return necklace(joined(band, joined(clasp, small, hoop, gem, seat, arms).held(curve[0])), 0.0018, 0.006)


def finger(adult, number, share=0.52):
    """The skin around the first link of a finger of the left hand, from the thumb, 1, to the little finger, 5: the
    points, the way of the finger, and the way its back faces."""
    first, second = ("finger1-2", "finger1-3") if number == 1 else (f"finger{number}-1", f"finger{number}-2")
    start, stop = adult.joint(first + ".L"), adult.joint(second + ".L")
    knuckles = adult.joint("finger5-1.L") - adult.joint("finger2-1.L")
    along = unit(stop - start)
    back = np.cross(along, knuckles)
    if number == 1:
        back = np.cross(along, adult.joint("finger2-1.L") - start)
    back = unit(back - along * (back @ along))
    middle = start + (stop - start) * share
    curve, _ = adult.around(middle, along, back, 28, True, 4)
    return curve, along, back


def finger_ring(solid, spot, along):
    return Model(
        solid.held(spot),
        holds=[(spot, 0.011, None)],
        growth=0.0,
        up=lambda pivots: np.broadcast_to(along * 0.004, pivots.shape),
        grow=None,
    )


def band_of(curve, along, width, thickness, sizes=None, material=MAIN):
    middle = curve.mean(axis=0)
    curve = curve + unit(curve - middle) * (thickness * 0.42)
    return sweep(
        curve,
        rounded(width, thickness, thickness * 0.45, 2 if width > 0.001 else 1),
        True,
        up=along,
        material=material,
        sizes=sizes,
    )


def band_ring(adult, number=4):
    curve, along, back = finger(adult, number)
    edge = [band_of(curve + along * offset, along, 0.0007, 0.0021, None, SECOND) for offset in (-0.0014, 0.0014)]
    return finger_ring(joined(band_of(curve, along, 0.0048, 0.0018), edge), curve.mean(axis=0), along)


def gem_ring(adult, number=4):
    curve, along, back = finger(adult, number)
    ways = unit(curve - curve.mean(axis=0))
    band = Band(curve + ways * 0.0008, ways, along, True)
    stones = [band.placed(set_stone(0.0031), 0.0, 0.0003)]
    stones += [band.placed(set_stone(0.0015, 5), run, 0.0003) for run in (-0.0050, 0.0050)]
    return finger_ring(joined(band_of(curve, along, 0.0021, 0.0017), stones), curve.mean(axis=0), along)


def signet_ring(adult, number=5):
    curve, along, back = finger(adult, number)
    turns = np.linspace(0.0, 360.0, len(curve), endpoint=False)
    near = np.exp(-((np.minimum(turns, 360.0 - turns) / 48.0) ** 2))
    band = band_of(curve, along, 0.0034, 0.0018, np.stack([1.0 + 1.5 * near, 1.0 + 0.5 * near], axis=1))
    face = block(rounded(0.0100, 0.0115, 0.0042, 5), 0.0016, 0.0004)
    stone = block(rounded(0.0078, 0.0092, 0.0034, 5), 0.0006, 0.0003, THIRD).moved(shift=(0.0, 0.0, 0.0014))
    return finger_ring(
        joined(band, on(back, curve[0] + back * 0.0008, along)(joined(face, stone))), curve.mean(axis=0), along
    )
