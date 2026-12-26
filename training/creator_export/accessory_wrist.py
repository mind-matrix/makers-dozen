"""Watches and bracelets."""

import numpy as np
from accessory_jewellery import evenly, linked
from accessory_model import LIGHT, MAIN, SECOND, THIRD, Model
from accessory_shapes import Band, about, ball, block, joined, lathe, rounded, sweep, taut, tube, unit

STRAP_LIFT = 0.0004
"""How far a strap is off the skin, in metres."""


class Wrist:
    """The left wrist: the skin around it, the way to the hand and the way its back faces."""

    def __init__(self, adult, share, count=48):
        elbow, hand = adult.joint("lowerarm02.L"), adult.joint("wrist.L")
        knuckles = adult.joint("finger5-1.L") - adult.joint("finger2-1.L")
        self.along = unit(hand - elbow)
        back = np.cross(self.along, knuckles)
        self.back = unit(back - self.along * (back @ self.along))
        self.side = np.cross(self.along, self.back)
        self.middle = elbow + (hand - elbow) * share
        self.curve, self.ways = adult.around(self.middle, self.along, self.back, count, True, 4)
        self.turned = np.stack([np.cross(self.along, self.back), self.along, self.back], axis=1)

    def lifted(self, lift):
        return self.curve + self.ways * lift

    def on_back(self, one, lift):
        """`one`, which stands on z = 0 with y towards the hand, on the back of the wrist."""
        return one.moved(self.turned, self.curve[0] + self.back * lift)


def bracelet(solid, wrist, clearance, slack=0.03, growth=0.3):
    return Model(
        solid,
        spacing=0.014,
        clearance=clearance,
        lies=True,
        joints=("wrist.L", "lowerarm02.L"),
        up=lambda pivots: np.broadcast_to(wrist.along * -slack, pivots.shape),
        growth=growth,
    )


def loose_bracelet(solid, wrist, slack=0.024):
    """A stiff bracelet that keeps its shape."""
    return Model(
        solid.held(wrist.middle),
        holds=[(wrist.middle, 0.045, None)],
        joints=("wrist.L", "lowerarm02.L"),
        up=lambda pivots: np.broadcast_to(wrist.along * -slack, pivots.shape),
        growth=0.22,
    )


def strap_line(wrist, thickness, bar, lift):
    """The middle line of a strap that is pulled tight around the wrist from one side of a watch to the other. `bar` is
    how far from the middle of the watch and how high in it the strap is held, `lift` how far the watch is off the
    skin."""
    held = wrist.curve[0] + wrist.back * (lift + bar[1])
    bars = held + wrist.side * bar[0] * np.array([[1.0], [-1.0]])
    skin = wrist.lifted(STRAP_LIFT + thickness / 2.0)
    skin = skin[(skin - held) @ wrist.back < 0.0]
    from_middle = bars[0] - wrist.middle
    first = np.arctan2(from_middle @ wrist.side, from_middle @ wrist.back)
    turns = np.linspace(first, 2.0 * np.pi - first, 45)
    curve, _ = taut(np.concatenate([skin, bars]), wrist.middle, wrist.back, wrist.side, turns)
    for _ in range(4):
        curve[1:-1] = curve[1:-1] * 0.5 + (curve[2:] + curve[:-2]) * 0.25
    ahead = np.gradient(curve, axis=0)
    return Band(curve, unit(np.cross(ahead, wrist.along)), wrist.along)


def ribbon(band, width, thickness, taper, material=SECOND):
    """A strap along `band`, whose middle is `taper` times as wide as its ends."""
    share = np.abs(band.runs / band.length * 2.0 - 1.0)
    sizes = np.stack([taper + (1.0 - taper) * share, np.ones(len(share))], axis=1)
    outline = rounded(width, thickness, thickness * 0.42, 2)
    return sweep(band.curve, outline, up=band.up, material=material, sizes=sizes)


def strap(wrist, width, thickness, bar, lift):
    """A strap with a buckle, under the wrist, and a loop that holds its loose end."""
    band = strap_line(wrist, thickness, bar, lift)
    narrow = width * 0.86
    outline = rounded(0.0105, narrow + 0.0036, 0.0025, 3)
    hoop = tube(np.concatenate([outline, np.full((len(outline), 1), 0.0005)], axis=1), 0.0010, 6, True)
    pin = tube(np.stack([np.linspace(-0.0050, 0.0052, 7), np.zeros(7), np.full(7, 0.0008)], axis=1), 0.0008, 6)
    keeper = block(rounded(0.0050, narrow + 0.0022, 0.0008, 2), thickness + 0.0010, 0.0004, SECOND)
    keeper = keeper.moved(shift=(0.0130, 0.0, -thickness))
    laid = band.laid(joined(hoop, pin, keeper), band.length / 2.0, thickness / 2.0)
    return [ribbon(band, width, thickness, 0.86), laid]


def metal_strap(wrist, width, thickness, bar, lift, links=20):
    """A bracelet of links, each of a wide plate and a smaller one on its middle."""
    band = strap_line(wrist, thickness, bar, lift)
    long = band.length / links
    parts = [ribbon(band, width * 0.80, thickness * 0.55, 0.84, MAIN)]
    for index in range(links):
        run = (index + 0.5) * long
        wide = width * (0.84 + 0.16 * abs(run / band.length * 2.0 - 1.0))
        plate = block(rounded(long * 0.92, wide, 0.0009, 2), thickness, 0.0006, MAIN)
        middle = block(rounded(long * 0.92, wide * 0.40, 0.0009, 2), 0.0007, 0.0005, MAIN)
        parts += [band.placed(plate, run, -thickness / 2.0), band.placed(middle, run, thickness / 2.0 - 0.0001)]
    return parts


def dial(radius, height, hands=(-52.0, 60.0), marks=12, long=(0, 3, 6, 9)):
    """The marks and hands on a watch face."""
    parts = []
    for index in range(marks):
        turn = about((0, 0, 1), index * 360.0 / marks)
        size = (radius * 0.055, radius * 0.17) if index in long else (radius * 0.035, radius * 0.11)
        mark = block(rounded(*size, size[0] * 0.2, 1), radius * 0.016, radius * 0.004, LIGHT, 1)
        parts.append(mark.moved(shift=(0.0, radius * 0.84, 0.0)).moved(turn))
    for (width, length, rise), angle in zip(((0.075, 0.52, 0.030), (0.055, 0.78, 0.052)), hands):
        hand = block(
            np.array(
                [
                    [-width * 0.6, -0.12],
                    [width * 0.6, -0.12],
                    [width * 0.5, length * 0.85],
                    [0.0, length],
                    [-width * 0.5, length * 0.85],
                ]
            )
            * radius,
            radius * 0.018,
            radius * 0.004,
            LIGHT,
            1,
        )
        parts.append(hand.moved(shift=(0.0, 0.0, radius * rise)).moved(about((0, 0, 1), -angle)))
    second = block(rounded(radius * 0.018, radius * 1.0, radius * 0.005, 1), radius * 0.01, radius * 0.003, MAIN, 1)
    parts.append(second.moved(shift=(0.0, radius * 0.28, radius * 0.076)).moved(about((0, 0, 1), -168.0)))
    parts.append(
        lathe([(radius * 0.05, 0.0), (radius * 0.05, radius * 0.10), (0.0, radius * 0.10)], 10).moved(
            about((1, 0, 0), 90.0)
        )
    )
    return joined(parts).moved(shift=(0.0, 0.0, height))


def read_by(wearer_is_right, *parts):
    """The marks and hands `parts`, drawn with y up, as the wearer of a watch on the left or the right wrist reads them.
    A solid for the right one is mirrored later on."""
    turned = joined(parts).moved(about((0, 0, 1), 90.0))
    return turned.moved(scale=(1.0, -1.0, 1.0)) if wearer_is_right else turned


def upright(profile, steps=40, material=MAIN):
    """A round body turned about z."""
    return lathe(profile, steps, material).moved(about((1, 0, 0), 90.0))


def lugs(across, along, width, height):
    """The four horns of a watch that hold its strap, whose ends lie `across` from the middle."""
    horn = np.array(
        [[along * 0.55, 0.0, height * 0.80], [along * 0.85, 0.0, height * 0.62], [along * 1.06, 0.0, height * 0.22]]
    )
    outline = rounded(width, 0.0030, 0.0010, 2)
    return [
        sweep(horn * [side, 1.0, 1.0] + [0.0, up * across, 0.0], outline, up=(0.0, 1.0, 0.0))
        for side in (-1.0, 1.0)
        for up in (-1.0, 1.0)
    ]


def winder(radius, height, size=0.0021):
    """The knob at three o'clock."""
    knob = lathe([(size * 0.6, 0.0), (size, 0.0006), (size, 0.0026), (size * 0.7, 0.0032), (0.0, 0.0033)], 12)
    return knob.moved(about((0, 0, 1), -90.0), (radius, 0.0, height))


def watch(wrist, case, straps, lift):
    held = wrist.on_back(joined(case), lift)
    return bracelet(joined(held.held(wrist.curve[0] + wrist.back * lift), straps), wrist, 0.0016)


def round_watch(adult, is_right=False):
    """A plain round watch on a leather strap."""
    wrist = Wrist(adult, 0.80)
    body = upright(
        [
            (0.0150, 0.0),
            (0.0176, 0.0012),
            (0.0182, 0.0045),
            (0.0176, 0.0072),
            (0.0168, 0.0082),
            (0.0160, 0.0082),
            (0.0156, 0.0068),
        ]
    )
    face = upright([(0.0157, 0.0069), (0.0, 0.00695)], 40, THIRD)
    case = [
        body,
        face,
        read_by(is_right, dial(0.0153, 0.0070), winder(0.0180, 0.0042)),
        lugs(0.0102, 0.0205, 0.0030, 0.0070),
    ]
    parts = strap(wrist, 0.0180, 0.0022, (0.0202, 0.0030), 0.0012)
    return watch(wrist, case, parts, 0.0012)


def diver_watch(adult, is_right=False):
    """A heavy watch with a turning ring and a metal bracelet."""
    wrist = Wrist(adult, 0.80)
    body = upright([(0.0165, 0.0), (0.0192, 0.0012), (0.0200, 0.0050), (0.0196, 0.0078)])
    teeth = np.where(np.arange(72) % 3 == 0, 0.0192, 0.0199)
    turns = np.linspace(0.0, 2.0 * np.pi, 72, endpoint=False)
    turning = block(np.stack([np.cos(turns), np.sin(turns)], axis=1) * teeth[:, None], 0.0024, 0.0005).moved(
        shift=(0.0, 0.0, 0.0076)
    )
    inlay = upright([(0.0188, 0.0099), (0.0184, 0.0106), (0.0150, 0.0104), (0.0149, 0.0088)], 44, SECOND)
    pips = [
        block(rounded(0.0008, 0.0024 if index % 3 == 0 else 0.0012, 0.0002, 1), 0.0002, 0.00005, LIGHT, 1)
        .moved(shift=(0.0, 0.0168, 0.01045))
        .moved(about((0, 0, 1), index * 30.0))
        for index in range(12)
    ]
    face = upright([(0.0150, 0.0101), (0.0, 0.01012)], 40, THIRD)
    case = [
        body,
        turning,
        inlay,
        *pips,
        face,
        read_by(is_right, dial(0.0143, 0.0102), winder(0.0198, 0.0050, 0.0028)),
        *lugs(0.0104, 0.0225, 0.0034, 0.0080),
    ]
    parts = metal_strap(wrist, 0.0200, 0.0030, (0.0215, 0.0036), 0.0010)
    return watch(wrist, case, parts, 0.0010)


def square_watch(adult, is_right=False):
    """A slim rectangular dress watch."""
    wrist = Wrist(adult, 0.80)
    outline = rounded(0.0290, 0.0240, 0.0050, 5)
    body = block(outline, 0.0068, 0.0014, MAIN, 3)
    face = block(rounded(0.0246, 0.0196, 0.0030, 4), 0.0003, 0.0001, THIRD, 1).moved(shift=(0.0, 0.0, 0.0067))
    rail = np.concatenate([rounded(0.0148, 0.0192, 0.0016, 2), np.zeros((12, 1))], axis=1)
    line = tube(rail + [0.0, 0.0, 0.0071], 0.00018, 4, True, LIGHT)
    marks = dial(0.0088, 0.0071, marks=4, long=())
    case = [
        body,
        face,
        read_by(is_right, line, marks, winder(0.0118, 0.0036, 0.0018)),
        *lugs(0.0090, 0.0172, 0.0028, 0.0060),
    ]
    parts = strap(wrist, 0.0160, 0.0019, (0.0170, 0.0026), 0.0010)
    return watch(wrist, case, parts, 0.0010)


SEGMENTS = {"0": "abcdef", "1": "bc", "9": "abcdfg", "4": "bcfg", "2": "abged"}
"""The lit parts of digits, by the usual letters of a seven-part display."""


def digit(name, size):
    """A digit `size` high that stands on z = 0."""
    wide, thick = size * 0.5, size * 0.13
    upright_, lying = rounded(thick, size * 0.42, thick * 0.4, 1), rounded(wide * 0.95, thick, thick * 0.4, 1)
    spots = {
        "a": (0.0, 0.5, lying),
        "g": (0.0, 0.0, lying),
        "d": (0.0, -0.5, lying),
        "f": (-0.5, 0.25, upright_),
        "b": (0.5, 0.25, upright_),
        "e": (-0.5, -0.25, upright_),
        "c": (0.5, -0.25, upright_),
    }
    return [
        block(spots[part][2], size * 0.02, size * 0.005, LIGHT, 1).moved(
            shift=(spots[part][0] * wide, spots[part][1] * size, 0.0)
        )
        for part in SEGMENTS[name]
    ]


def smart_watch(adult, is_right=False):
    """A watch with a screen and a soft strap."""
    wrist = Wrist(adult, 0.80)
    body = block(rounded(0.0390, 0.0340, 0.0098, 7), 0.0098, 0.0030, MAIN, 4)
    glass = block(rounded(0.0366, 0.0316, 0.0088, 7), 0.0012, 0.0010, THIRD, 3).moved(shift=(0.0, 0.0, 0.0092))
    top = 0.0104
    shown = []
    for name, x in (("1", -0.0092), ("0", -0.0040), ("0", 0.0040), ("9", 0.0095)):
        shown += [one.moved(shift=(x, 0.0050, top)) for one in digit(name, 0.0078)]
    shown += [ball(0.0006, 6, LIGHT).moved(scale=(1.0, 1.0, 0.3)).moved(shift=(0.0, y, top)) for y in (0.0032, 0.0066)]
    for x, share in ((-0.0085, 0.75), (0.0, 0.5), (0.0085, 0.88)):
        turns = np.radians(90.0 - np.linspace(0.0, 360.0 * share, 14))
        arc = np.stack([np.cos(turns) * 0.0030 + x, np.sin(turns) * 0.0030 - 0.0088, np.full(14, top)], axis=1)
        shown.append(sweep(arc, rounded(0.0009, 0.0003, 0.0001, 1), up=(0.0, 0.0, 1.0), material=LIGHT))
    case = [body, glass, read_by(is_right, shown, winder(0.0165, 0.0052, 0.0028).moved(shift=(0.0, 0.0060, 0.0)))]
    band = strap_line(wrist, 0.0024, (0.0162, 0.0044), 0.0008)
    clasp = upright([(0.0036, 0.0), (0.0036, 0.0008), (0.0030, 0.0012), (0.0, 0.0012)], 16)
    parts = [ribbon(band, 0.0225, 0.0024, 0.90), band.laid(clasp, band.length / 2.0, 0.0011)]
    return watch(wrist, case, parts, 0.0008)


def oval_around(wrist, room, count=56):
    """An even oval around the wrist, `room` larger than it."""
    turns = np.linspace(0.0, 2.0 * np.pi, count, endpoint=False)
    off = wrist.curve - wrist.curve.mean(axis=0)
    wide, high = np.abs(off @ wrist.side).max() + room, np.abs(off @ wrist.back).max() + room
    middle = wrist.curve.mean(axis=0) - wrist.back * (room * 0.75)
    return middle + wrist.back * (np.cos(turns) * high)[:, None] + wrist.side * (np.sin(turns) * wide)[:, None]


def bangle(adult):
    wrist = Wrist(adult, 0.84)
    curve = oval_around(wrist, 0.0035)
    band = sweep(curve, rounded(0.0062, 0.0026, 0.0012, 3), True, up=wrist.along)
    edges = [tube(curve + wrist.along * side, 0.0017, 8, True, SECOND) for side in (-0.0032, 0.0032)]
    return loose_bracelet(joined(band, edges), wrist)


def chain_bracelet(adult):
    wrist = Wrist(adult, 0.86)
    curve, length = evenly(wrist.lifted(0.0024), 32)
    ways = unit(curve - curve.mean(axis=0))
    return bracelet(linked(curve, ways, length / 32.0 * 1.62, 0.0066, 0.00100), wrist, 0.0024)


def bead_bracelet(adult):
    wrist = Wrist(adult, 0.86)
    curve, length = evenly(wrist.lifted(0.0040), 24)
    radius = length / 24.0 / 2.0
    beads = [
        ball(radius * 1.01, 12, SECOND if index % 8 == 0 else MAIN).moved(shift=spot).held(spot)
        for index, spot in enumerate(curve)
    ]
    return bracelet(joined(beads), wrist, 0.0040)


def leather_cuff(adult):
    """A wide band with two rows of stitches and two studs."""
    wrist = Wrist(adult, 0.74)
    band = Band(wrist.lifted(0.0018), wrist.ways, wrist.along, True)
    leather = sweep(band.curve[:-1], rounded(0.0330, 0.0026, 0.0010, 2), True, up=wrist.along)
    count = int(band.length / 0.0056)
    stitch = block(rounded(0.0036, 0.0010, 0.0004, 1), 0.0004, 0.00015, SECOND, 1)
    stitches = [
        band.laid(stitch.moved(shift=(0.0, side, 0.0)), (index + 0.5) * band.length / count, 0.00125)
        for side in (-0.0138, 0.0138)
        for index in range(count)
    ]
    knob = upright([(0.0036, 0.0), (0.0034, 0.0010), (0.0022, 0.0020), (0.0, 0.0024)], 14, THIRD)
    knobs = [band.placed(knob.moved(shift=(0.0, side, 0.0)), 0.0, 0.0012) for side in (-0.0070, 0.0070)]
    return bracelet(joined(leather, stitches, knobs), wrist, 0.0018, 0.030, 0.0)
