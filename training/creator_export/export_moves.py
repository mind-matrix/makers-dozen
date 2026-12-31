"""Writes `items/moves.mdca`: how characters use the example items, posed by hand as key poses.

Every move of the upper body plays over a walk or a run; those with the crate move the whole body.
"""

import argparse
import dataclasses
import multiprocessing
import os
import pathlib

import numpy as np
from container import ArrayWriter
from moves import Frame, Item, Move, Path, Poser, Track, WornItem, facing
from own_motion import finished, read_events, write_clips
from scipy.spatial.transform import Rotation
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[2] / "data" / "creator"
HELD, CARRIED, AIMED = 0.0, -10.0, -50.0
"""The swivel of the right elbow when it holds the sword and of the left one when it carries and aims the rifle."""
BREATH = 4.0
"""How long the clips last that hold something still, in seconds."""


TABLE, TABLE_AHEAD = 0.900, 0.480
"""How high a table is that something is picked up from, and how far ahead of the character it lies there."""
ON_ITS_LEFT = Rotation.from_matrix([[0.0, 1.0, 0.0], [-1.0, 0.0, 0.0], [0.0, 0.0, 1.0]])
"""How something is turned that lies on its left side with its barrel ahead."""


def shifted(frame, place):
    return Frame(frame.place + np.array(place, dtype=float), frame.turn)


def held(path, grip):
    """The path of a palm on the `grip` of an item that goes along `path`."""
    return lambda time: path(time) @ grip


def breathing(frame, times=5):
    """Keys that let a frame rise and sink once with the breath."""
    return Path(
        {
            BREATH * step / (times - 1): shifted(frame, (0.0, 0.004 * np.sin(2.0 * np.pi * step / (times - 1)), 0.0))
            for step in range(times)
        }
    )


def still(value):
    return Track({0.0: value})


class Moves:
    def __init__(self, folder):
        self.poser, self.folder = Poser(folder), folder
        self.sword, self.scabbard, self.pistol, self.rifle, self.crate = (
            Item(folder / "items" / f"{name}.mdca") for name in ("sword", "scabbard", "pistol", "rifle", "crate")
        )

    def all(self):
        return [
            *self.with_sword(),
            *self.with_pistol(),
            *self.with_rifle(),
            *self.with_crate(),
            *self.with_watch(),
            *map(mirrored_move, self.with_watch()),
            *self.with_pack(),
        ]

    def beside(self, side):
        """The palm of an arm that hangs down."""
        return self.poser.hanging(side, *self.poser.stand())

    def picking(self, name, item, flat, turned, ready, both=False, elbows=None):
        """Takes `item` off a table and brings it to where it is `ready`. It lies `flat`, given by how it is turned with
        its barrel ahead or its blade up, and `turned` degrees to the left."""
        right, left = item.grips["right"], item.grips["left"] if both else None
        lies = Rotation.from_euler("y", turned, degrees=True) * flat
        table = self.poser.kit.floor + TABLE + 0.022
        lying = Frame(np.array([-0.10, table, TABLE_AHEAD]) - lies.apply(right.place) * [1.0, 0.0, 1.0], lies)
        grab, upright, down = lying @ right, (0.0, 0.0, 0.0), (-8.0, 19.0, 0.0)
        over = shifted(grab, (-0.03, 0.11, -0.05))
        item_goes = Path({0.62: lying, 0.95: shifted(lying, (-0.02, 0.16, -0.09)), 1.45: ready})
        reach = Path({0.0: self.beside("R"), 0.36: over, 0.62: grab})
        waits = facing((0.13, 0.22, 0.26), (-0.55, 0.60, 0.10), (-0.35, 0.20, 0.90))
        palms = {"R": lambda time: held(item_goes, right)(time) if time > 0.62 else reach(time)}
        arms = {"R": Track({0.0: 0.0, 0.34: 1.0})}
        events = f"0.10 reach right {name} 0.48; 0.62 take right {name} 0.25"
        if both:
            palms["L"] = Path({0.0: waits, 0.85: waits, 1.45: ready @ left})
            arms["L"] = Track({0.60: 0.0, 1.10: 1.0})
            events += f"; 1.10 reach left {name} 0.36"
        return Move(
            f"{name}Pick",
            1.5,
            palms,
            arms,
            Track({0.0: upright, 0.50: down, 0.68: down, 1.30: upright}),
            Track({0.0: upright, 0.30: (0.0, 24.0, 0.0), 0.70: (0.0, 24.0, 0.0), 1.30: upright}),
            elbows=elbows or {},
            events=events,
        )

    def with_sword(self):
        """The blade is along +Y of the sword, its edge ahead along -X."""
        blade = lambda place, ahead, edge: Frame(
            np.array(place, dtype=float), facing(place, np.cross(ahead, edge), ahead).turn
        )
        right, left = self.sword.grips["right"], self.scabbard.grips["left"]
        turned, upright = (24.0, 9.0, 0.0), (0.0, 0.0, 0.0)
        flat = Rotation.from_matrix([[1.0, 0.0, 0.0], [0.0, 0.0, -1.0], [0.0, 1.0, 0.0]])
        hangs = self.poser.resting(self.sword, "left-hip", turned)
        sheath = self.poser.resting(self.scabbard, "left-hip", turned)
        out = hangs.turn.apply([0.0, -1.0, 0.0])
        guard = blade((-0.165, 0.235, 0.300), (0.13, 0.94, 0.32), (0.35, -0.34, 0.87))
        drawn = shifted(hangs, out * 0.56)
        passing = blade((0.0, 0.464, 0.459), (0.94, 0.14, 0.30), (-0.32, 0.60, 0.73))
        grab = hangs @ right
        over = Frame(grab.place + grab.turn.apply([0.0, 0.0, -0.13]) + [-0.05, 0.04, 0.06], grab.turn)
        near = Frame(grab.place - grab.turn.apply([0.0, 0.0, 0.05]), grab.turn)
        steadies = shifted(self.poser.hanging("L", *self.poser.stand(turned)), (0.05, 0.10, 0.02))

        def drawing(at):
            """The palms while the blade goes from the scabbard to the guard; `at` maps the seconds of a draw."""
            sword = Path({0.58: hangs, 0.96: drawn, 1.17: passing, 1.50: guard})
            reach = Path({0.0: self.beside("R"), 0.26: over, 0.46: near, 0.58: grab})
            return (
                lambda time: held(sword, right)(at(time)) if at(time) > 0.58 else reach(at(time)),
                Path({0.0: steadies, 0.45: sheath @ left, 1.05: sheath @ left, 1.5: steadies}),
            )

        chest = {0.0: upright, 0.50: turned, 0.60: turned, 0.96: (24.0, 1.0, 0.0), 1.20: (4.0, -2.0, 0.0), 1.5: upright}
        look = {0.0: upright, 0.35: (16.0, 16.0, 0.0), 0.65: (10.0, 8.0, 0.0), 1.0: upright}
        steady = {0.0: 0.0, 0.40: 1.0, 1.02: 1.0, 1.45: 0.0}
        to_guard, to_hip = (lambda time: time), (lambda time: 1.5 - time / 1.15)
        palms = drawing(to_guard)
        yield Move(
            "swordDraw",
            1.5,
            {"R": palms[0], "L": palms[1]},
            {"R": Track({0.0: 0.0, 0.30: 1.0}), "L": Track(steady)},
            Track(chest),
            Track(look),
            elbows={"R": {1.5: HELD}},
            events="0.08 reach left scabbard 0.36; 0.12 reach right sword 0.44; 0.30 free right; "
            "0.58 take right sword 0.45; 0.95 guard right; 1.02 release left 0.4",
        )
        yield Move(
            "swordHold",
            BREATH,
            {"R": held(breathing(guard), right)},
            elbows={"R": {0.0: HELD}},
            loops=True,
        )
        raised = blade((-0.27, 0.66, 0.02), (0.10, 0.62, -0.78), (0.10, 0.78, 0.62))
        falling = blade((-0.083, 0.558, 0.382), (-0.15, 0.99, 0.08), (0.66, 0.04, 0.75))
        cut = blade((0.066, 0.334, 0.453), (0.23, 0.67, 0.71), (0.89, -0.44, 0.13))
        through = blade((0.168, 0.118, 0.260), (0.71, -0.11, 0.69), (0.56, -0.51, -0.65))
        low = blade((0.047, 0.079, 0.342), (0.50, 0.30, 0.81), (0.33, -0.93, 0.14))
        sword = Path(
            {0.0: guard, 0.38: raised, 0.53: falling, 0.62: cut, 0.76: through, 0.90: through, 1.10: low, 1.45: guard}
        )
        yield Move(
            "swordSwing", 1.45, {"R": held(sword, right)},
            chest=Track({0.0: upright, 0.34: (-27.0, -4.0, -3.0), 0.60: (16.0, 9.0, 2.0), 0.78: (30.0, 14.0, 3.0),
                         0.92: (29.0, 13.0, 3.0), 1.45: upright}),
            fastest=6.0,
            look=Track({0.0: upright, 0.60: (4.0, 6.0, 0.0), 0.90: (6.0, 6.0, 0.0), 1.4: upright}),
            elbows={"R": {0.0: HELD, 1.5: HELD}},
        )  # fmt: skip
        palms = drawing(to_hip)
        back = lambda keys: Track({(1.5 - time) * 1.15: value for time, value in keys.items()})
        yield Move(
            "swordSheathe",
            1.72,
            {"R": palms[0], "L": palms[1]},
            {"R": Track({1.38: 1.0, 1.72: 0.0}), "L": back(steady)},
            back(chest),
            back(look),
            elbows={"R": {0.0: HELD}},
            events="0.05 reach left scabbard 0.45; 0.50 free right; 0.74 put left-hip sword 0.42; "
            "1.2 release left 0.4; 1.22 release right 0.4; 1.35 guard right",
        )
        yield self.picking("sword", self.sword, flat, 115.0, guard, elbows={"R": {1.5: HELD}})

    def with_pistol(self):
        """The barrel is along +Z of the pistol, its sight up along +Y. The left hand closes around the right one."""
        along = lambda place, barrel, up=(0.0, 1.0, 0.0): facing(place, barrel, up)
        right, left = self.pistol.grips["right"], self.pistol.grips["left"]
        upright, dipped, aiming = (0.0, 0.0, 0.0), (-7.0, 2.0, 6.0), (-10.0, 5.0, 0.0)
        hangs = self.poser.resting(self.pistol, "right-hip", dipped)
        ready = along((-0.050, 0.285, 0.345), (0.05, -0.53, 0.85))
        aimed = along((-0.040, 0.668, 0.480), (0.0, 0.0, 1.0))
        grab = hangs @ right
        over = Frame(grab.place + grab.turn.apply([0.0, 0.0, -0.09]) + [-0.05, 0.05, 0.0], grab.turn)
        out = shifted(hangs, hangs.turn.apply([0.0, 0.0, -0.080]) + [-0.008, 0.0, 0.020])
        tipped = along(hangs.place + [-0.012, 0.100, 0.085], (0.0, -0.80, 0.60))
        passing = along((-0.150, 0.265, 0.190), (0.02, -0.50, 0.86))
        waits = facing((0.17, 0.24, 0.28), (-0.62, 0.40, 0.10), (-0.30, 0.30, 0.90))

        def drawing(at):
            pistol = Path({0.44: hangs, 0.64: out, 0.84: tipped, 1.04: passing, 1.30: ready})
            reach = Path({0.0: self.beside("R"), 0.24: over, 0.44: grab})
            return (
                lambda time: held(pistol, right)(at(time)) if at(time) > 0.44 else reach(at(time)),
                Path({0.0: waits, 0.95: waits, 1.32: ready @ left}),
            )

        chest = {0.0: upright, 0.38: dipped, 0.64: dipped, 1.20: upright}
        look = {0.0: upright, 0.30: (-14.0, 14.0, 0.0), 0.58: (-10.0, 10.0, 0.0), 1.05: upright}
        palms, back = drawing(lambda time: time), lambda time: 1.30 - time / 1.10
        yield Move(
            "pistolDraw",
            1.35,
            {"R": palms[0], "L": palms[1]},
            {"R": Track({0.0: 0.0, 0.26: 1.0}), "L": Track({0.55: 0.0, 1.05: 1.0})},
            Track(chest),
            Track(look),
            events="0.08 reach right pistol 0.34; 0.20 free right; 0.44 take right pistol 0.25; "
            "1.08 reach left pistol 0.32; 0.90 guard right",
        )
        carried = breathing(ready)
        both = lambda path: {"R": held(path, right), "L": held(path, left)}
        yield Move("pistolCarry", BREATH, both(carried), loops=True)
        gaze = (0.0, 3.0, 4.0)
        yield Move(
            "pistolRaise",
            0.42,
            both(Path({0.0: ready, 0.38: aimed})),
            chest=Track({0.0: upright, 0.38: aiming}),
            look=Track({0.0: upright, 0.38: gaze}),
            events="0.02 look ahead",
        )
        yield Move(
            "pistolAim",
            BREATH,
            both(Path({0.0: aimed, BREATH: aimed})),
            chest=Track({BREATH * step / 4: (-10.0, 5.0 - 0.3 * np.sin(np.pi * step / 2), 0.0) for step in range(5)}),
            look=still(gaze),
            loops=True,
        )
        kicked = Frame(aimed.place + [0.0, 0.016, -0.022], Rotation.from_euler("x", -9.0, degrees=True) * aimed.turn)
        yield Move(
            "pistolFire",
            0.42,
            both(Path({0.0: aimed, 0.05: kicked, 0.12: kicked, 0.30: aimed})),
            chest=Track({0.0: aiming, 0.06: (-10.5, 3.6, 0.0), 0.30: aiming}),
            look=still(gaze),
            events="0.02 fire pistol",
        )
        yield Move(
            "pistolLower",
            0.5,
            both(Path({0.0: aimed, 0.45: ready})),
            chest=Track({0.0: aiming, 0.45: upright}),
            look=Track({0.0: gaze, 0.45: upright}),
            events="0.3 look around",
        )
        palms = drawing(back)
        keys_back = lambda keys: Track({(1.30 - time) * 1.10: value for time, value in keys.items()})
        yield Move(
            "pistolHolster",
            1.52,
            {"R": palms[0], "L": palms[1]},
            {"R": Track({1.05: 1.0, 1.52: 0.0}), "L": Track({0.20: 1.0, 0.70: 0.0})},
            keys_back(chest),
            keys_back(look),
            events="0.02 release left 0.30; 0.45 free right; 0.70 put right-hip pistol 0.22; 0.96 release right 0.50; "
            "1.18 guard right",
        )
        yield self.picking("pistol", self.pistol, ON_ITS_LEFT, 12.0, ready, both=True)

    def with_rifle(self):
        """The barrel is along +Z of the rifle, its sight up along +Y."""
        along = lambda place, barrel, up=(0.0, 1.0, 0.0): facing(place, barrel, up)
        right, left = self.rifle.grips["right"], self.rifle.grips["left"]
        upright, reaching, aiming, braced = (0.0, 0.0, 0.0), (-12.0, -6.0, 8.0), (-22.0, 12.0, 2.0), (14.0, 5.0)
        slung = self.poser.resting(self.rifle, "back", reaching)
        ready = along((-0.085, 0.315, 0.215), (0.76, -0.42, 0.50))
        grab = slung @ right
        by_hand = lambda place, barrel, up: shifted(
            along((0.0, 0.0, 0.0), barrel, up), place - (along((0.0, 0.0, 0.0), barrel, up) @ right).place
        )
        off = by_hand(grab.place + [-0.06, 0.05, -0.10], (0.50, -0.72, -0.48), (-0.72, -0.64, 0.20))
        behind = by_hand((-0.33, 0.67, -0.02), (0.43, 0.80, -0.41), (0.15, -0.49, -0.84))
        above = by_hand((-0.33, 0.64, 0.13), (0.26, 0.85, 0.43), (0.06, 0.43, -0.89))
        before = by_hand((-0.27, 0.48, 0.26), (0.15, 0.55, 0.82), (0.0, 0.83, -0.55))
        coming = Path({0.75: slung, 0.95: off, 1.15: behind, 1.32: above, 1.50: before, 1.75: ready})
        up = Frame(grab.place + grab.turn.apply([0.0, 0.0, -0.10]) + [-0.06, 0.06, 0.08], grab.turn)
        reach = Path({0.0: up, 0.55: up, 0.75: grab})
        waits = facing((0.12, 0.26, 0.30), (-0.45, 0.80, -0.10), (-0.60, 0.0, 0.80))

        def taking(at):
            return (
                lambda time: held(coming, right)(at(time)) if at(time) > 0.75 else reach(at(time)),
                Path({0.0: waits, 1.2: waits, 1.75: ready @ left}),
            )

        chest = {0.0: upright, 0.62: reaching, 0.78: reaching, 1.10: (-10.0, -3.0, 5.0), 1.65: upright}
        look = {0.0: upright, 0.60: (6.0, 5.0, 4.0), 1.0: (8.0, 5.0, 4.0), 1.5: (4.0, 8.0, 0.0), 1.75: upright}
        palms, back = taking(lambda time: time), lambda time: 1.75 - time / 1.1
        yield Move(
            "rifleTake",
            1.75,
            {"R": palms[0], "L": palms[1]},
            {"R": Track({0.05: 0.0, 0.58: 1.0}), "L": Track({0.90: 0.0, 1.35: 1.0})},
            Track(chest),
            Track(look),
            elbows={"L": {1.75: CARRIED}},
            events="0.30 reach right rifle 0.42; 0.40 free right; 0.76 take right rifle 0.3; "
            "1.42 reach left rifle 0.36; 1.40 guard right",
        )
        carried = breathing(ready)
        yield Move(
            "rifleCarry",
            BREATH,
            {"R": held(carried, right), "L": held(carried, left)},
            elbows={"L": {0.0: CARRIED}},
            loops=True,
        )
        aimed = self.poser.resting(self.rifle, "right-shoulder", aiming, {"R": braced})
        shoulders = {"R": lambda _: braced}
        natural = (6.0, 6.0)
        kicked = Frame(aimed.place + [0.0, 0.006, -0.02], Rotation.from_euler("x", -3.0, degrees=True) * aimed.turn)
        gaze = (-6.3, 20.0, 26.2)
        rising = Path({0.0: ready, 0.45: aimed})
        yield Move(
            "rifleRaise",
            0.5,
            {"R": held(rising, right), "L": held(rising, left)},
            chest=Track({0.0: upright, 0.45: aiming}),
            look=Track({0.0: upright, 0.45: gaze}),
            shoulders={"R": Track({0.0: natural, 0.45: braced})},
            elbows={"L": {0.0: CARRIED, 0.5: AIMED}},
            events="0.02 look ahead; 0.05 put right-shoulder rifle 0.38",
        )
        steady = Path({0.0: aimed, BREATH: aimed})
        yield Move(
            "rifleAim",
            BREATH,
            {"R": held(steady, right), "L": held(steady, left)},
            chest=Track({BREATH * step / 4: (-22.0, 12.0 - 0.35 * np.sin(np.pi * step / 2), 2.0) for step in range(5)}),
            look=still(gaze),
            shoulders=shoulders,
            elbows={"L": {0.0: AIMED}},
            loops=True,
        )
        recoil = Path({0.0: aimed, 0.05: kicked, 0.30: aimed})
        yield Move(
            "rifleFire",
            0.5,
            {"R": held(recoil, right), "L": held(recoil, left)},
            chest=Track({0.0: aiming, 0.06: (-24.0, 8.5, 2.0), 0.32: (-22.0, 12.3, 2.0), 0.5: aiming}),
            look=Track({0.0: gaze, 0.07: (-6.3, 17.5, 26.2), 0.3: gaze}),
            shoulders=shoulders,
            elbows={"L": {0.0: AIMED, 0.5: AIMED}},
            events="0.02 fire rifle",
        )
        falling = Path({0.0: aimed, 0.5: ready})
        yield Move(
            "rifleLower",
            0.55,
            {"R": held(falling, right), "L": held(falling, left)},
            chest=Track({0.0: aiming, 0.5: upright}),
            look=Track({0.0: gaze, 0.45: upright}),
            shoulders={"R": Track({0.0: braced, 0.45: natural})},
            elbows={"L": {0.0: AIMED, 0.55: CARRIED}},
            events="0.05 take right rifle 0.4; 0.3 look around",
        )
        palms = taking(back)
        back = lambda keys: Track({(1.75 - time) * 1.1: value for time, value in keys.items()})
        yield Move(
            "rifleSling",
            2.15,
            {"R": palms[0], "L": palms[1]},
            {"R": Track({1.28: 1.0, 1.85: 0.0}), "L": Track({0.45: 1.0, 0.95: 0.0})},
            back(chest),
            back(look),
            elbows={"L": {0.0: CARRIED}},
            events="0.02 release left 0.28; 0.35 free right; 1.08 put back rifle 0.25; 1.36 release right 0.4; "
            "1.50 guard right",
        )
        yield self.picking("rifle", self.rifle, ON_ITS_LEFT, 12.0, ready, both=True, elbows={"L": {1.5: CARRIED}})

    def with_crate(self):
        """The crate stands `AHEAD` metres in front of the character and is lifted with the legs."""
        right, left = self.crate.grips["right"], self.crate.grips["left"]
        ahead = lambda place, pitch=0.0: Frame(
            np.array(place, dtype=float), Rotation.from_euler("x", pitch, degrees=True)
        )
        ground = ahead((0.0, self.poser.kit.floor, AHEAD))
        carried = ahead((0.0, -0.045, 0.335), -6.0)
        low, upright = (0.0, 38.0, 0.0), (0.0, 0.0, 0.0)
        squat, tall = (0.0, -0.360, -0.115, 42.0), (0.0, 0.0, 0.0, 0.0)
        half_up = ahead((0.0, -0.430, 0.450), -4.0)
        over_knees = ahead((0.0, -0.250, 0.455), -5.0)
        crate = Path({0.95: ground, 1.05: ground, 1.50: half_up, 1.70: over_knees, 2.0: carried})
        aside = lambda grip, out: Frame((ground @ grip).place + [out * 0.09, 0.10, -0.03], (ground @ grip).turn)
        keys = {
            "R": {0.0: self.beside("R"), 0.70: aside(right, -1.0), 0.95: ground @ right},
            "L": {0.0: self.beside("L"), 0.70: aside(left, 1.0), 0.95: ground @ left},
        }
        reaches = {side: Path(rows) for side, rows in keys.items()}
        grips = {"R": right, "L": left}

        def lifting(at):
            follow = lambda side: (
                lambda time: held(crate, grips[side])(at(time)) if at(time) > 0.95 else reaches[side](at(time))
            )
            return {side: follow(side) for side in "RL"}

        root = {0.0: tall, 0.85: squat, 1.08: squat, 1.95: tall, 2.0: tall}
        chest = {
            0.0: upright,
            0.80: low,
            1.08: low,
            1.60: (0.0, 12.0, 0.0),
            1.92: (0.0, -5.0, 0.0),
            2.0: (0.0, -5.0, 0.0),
        }
        look = {0.0: upright, 0.5: (0.0, 34.0, 0.0), 1.2: (0.0, 30.0, 0.0), 1.9: upright}
        reach = {0.0: 0.0, 0.45: 1.0}
        yield Move(
            "crateLift",
            2.0,
            lifting(lambda time: time),
            {"R": Track(reach), "L": Track(reach)},
            Track(chest),
            Track(look),
            Track(root),
            "0.02 look ahead; 0.45 reach both crate 0.5; 1.0 take both crate 0.3; 1.9 look around",
            part="body",
        )
        holding = breathing(carried)
        yield Move(
            "crateCarry",
            BREATH,
            {"R": held(holding, right), "L": held(holding, left)},
            chest=still((0.0, -5.0, 0.0)),
            loops=True,
        )
        back = lambda keys: Track({(2.0 - time) * 1.05: value for time, value in keys.items()})
        yield Move(
            "crateDown",
            2.1,
            lifting(lambda time: 2.0 - time / 1.05),
            {"R": back(reach), "L": back(reach)},
            back(chest),
            back(look),
            back(root),
            "0.02 look ahead; 0.85 put spot crate 0.2; 1.1 release both 0.45; 1.9 look around",
            part="body",
        )

    def from_the_wrist(self, watch, on):
        """Where the `watch` is while its wearer's left palm is at `on` and the wrist is straight."""
        poser = self.poser
        at_rest = lambda point: Frame(poser.rest[poser.points[point][0]], Rotation.identity()) @ poser.points[point][1]
        worn = at_rest("left-palm").undone() @ at_rest("left-wrist") @ watch.rests["left-wrist"].undone()
        return on @ worn

    def with_watch(self):
        """A watch on the left wrist and a stand on the right, whose top is at `WATCH_STAND`."""
        watch = WornItem(self.folder, "round_watch", "left-wrist", "left")
        grip = watch.grips["right"]
        shown = facing((-0.030, 0.220, 0.400), (0.25, -0.93, 0.25), (-0.62, 0.0, 0.78))
        worn = self.from_the_wrist(watch, shown)
        top = np.array([*WATCH_STAND[:1], self.poser.kit.floor + WATCH_STAND[1], *WATCH_STAND[2:]])
        lies = Frame(top, Rotation.identity())
        off = Frame(worn.place + worn.turn.apply([0.0, 0.075, 0.0]) + [-0.02, 0.0, 0.03], worn.turn)
        item = Path({1.35: worn, 1.75: off, 2.45: shifted(lies, (0.02, 0.085, 0.0)), 2.75: lies, 2.85: lies})
        near = Frame((worn @ grip).place - (worn @ grip).turn.apply([0.0, 0.0, 0.07]), (worn @ grip).turn)
        after = Frame((lies @ grip).place + np.array([0.03, 0.07, -0.05]), (lies @ grip).turn)
        coming = Path({0.0: self.beside("R"), 0.70: near, 0.95: worn @ grip})
        leaving = Path({2.85: lies @ grip, 3.10: after, 3.60: self.beside("R")})

        def right(time):
            return coming(time) if time < 1.35 else (item(time) @ grip if time < 2.85 else leaving(time))

        left = Path({0.0: self.beside("L"), 0.60: shown, 1.80: shown, 2.60: self.beside("L")})
        upright = (0.0, 0.0, 0.0)
        chest = {0.0: upright, 0.6: (-3.0, 5.0, 0.0), 1.7: (-3.0, 5.0, 0.0), 2.6: (-14.0, 5.0, 0.0), 3.6: upright}
        look = {0.0: upright, 0.5: (4.0, 30.0, 0.0), 1.7: (0.0, 28.0, 0.0), 2.4: (-26.0, 26.0, 0.0),
                2.9: (-26.0, 26.0, 0.0), 3.5: upright}  # fmt: skip
        ways = {"R": right, "L": left}
        reach = {
            "R": {0.0: 0.0, 0.45: 1.0, 3.15: 1.0, 3.6: 0.0},
            "L": {0.0: 0.0, 0.40: 1.0, 1.85: 1.0, 2.5: 0.0},
        }
        off_events = (
            "0.02 look ahead; 0.55 reach right watch 0.4; 1.0 open watch 0.35; 1.3 take right watch 0.15;"
            "2.2 put spot watch 0.5; 2.88 release right 0.4; 3.3 look around"
        )
        yield Move("watchOff", 3.6, ways, {side: Track(keys) for side, keys in reach.items()}, Track(chest),
                   Track(look), events=off_events)  # fmt: skip
        on_events = (
            "0.02 look ahead; 0.35 reach right watch 0.4; 0.80 take right watch 0.5;"
            "2.2 put left-wrist watch 0.2; 2.35 close watch 0.35; 2.75 release right 0.4; 3.3 look around"
        )
        back = lambda keys: Track({3.6 - time: value for time, value in keys.items()})
        yield Move("watchOn", 3.6, {side: reversed_way(way, 3.6) for side, way in ways.items()},
                   {side: back(keys) for side, keys in reach.items()}, back(chest), back(look),
                   events=on_events)  # fmt: skip

    def with_pack(self):
        """A backpack, which comes off the right arm and then off the left one, and a stool in front on the right, whose
        top is at `PACK_STOOL`."""
        pack = WornItem(self.folder, "backpack", "back")
        grip = pack.grips["right"]
        strap = facing((-0.115, 0.400, 0.165), (0.35, -0.10, -0.93), (0.45, 0.85, 0.10))
        behind = facing((-0.330, 0.120, -0.130), (0.85, 0.0, 0.50), (0.15, -0.95, -0.25))
        crook = facing((0.080, 0.200, 0.380), (-0.84, -0.49, -0.24), (-0.17, -0.17, 0.97))
        aside = facing((-0.310, 0.090, 0.110), (0.95, 0.0, 0.30), (0.10, -0.80, 0.60))
        ahead = facing((-0.170, 0.180, 0.340), (0.70, -0.70, 0.10), (0.45, -0.10, 0.88))
        poser = self.poser
        at_rest = lambda point: Frame(poser.rest[poser.points[point][0]], Rotation.identity()) @ poser.points[point][1]
        hangs = crook @ at_rest("left-palm").undone() @ at_rest("left-forearm") @ pack.rests["left-forearm"].undone()
        top = np.array([PACK_STOOL[0], poser.kit.floor + PACK_STOOL[1], PACK_STOOL[2]])
        stands = Frame(top, Rotation.from_euler("y", 180.0, degrees=True))
        between_ = Frame(np.array([0.10, stands.place[1] + 0.10, 0.44]), Rotation.from_euler("y", -125.0, degrees=True))
        item = Path({2.25: hangs, 2.75: between_, 3.15: shifted(stands, (0.0, 0.09, 0.0)), 3.45: stands, 3.6: stands})
        loop = hangs @ grip
        near = Frame(loop.place + np.array([-0.06, 0.09, 0.03]), loop.turn)
        coming = Path({0.0: self.beside("R"), 0.45: strap, 0.60: strap, 1.05: behind, 1.30: aside, 1.52: ahead,
                       1.78: near, 2.05: loop, 2.25: loop})  # fmt: skip
        after = Frame((stands @ grip).place + np.array([-0.02, 0.06, -0.06]), (stands @ grip).turn)
        leaving = Path({3.6: stands @ grip, 3.85: after, 4.4: self.beside("R")})

        def right(time):
            return coming(time) if time < 2.25 else (item(time) @ grip if time < 3.6 else leaving(time))

        slipped = Frame(crook.place + np.array([0.02, -0.03, -0.16]), crook.turn)
        left = Path({0.0: self.beside("L"), 0.9: self.beside("L"), 1.4: crook, 2.25: crook, 2.65: slipped,
                     3.1: self.beside("L")})  # fmt: skip
        ways = {"R": right, "L": left}
        reach = {
            "R": {0.0: 0.0, 0.35: 1.0, 3.9: 1.0, 4.4: 0.0},
            "L": {0.0: 0.0, 0.9: 0.0, 1.3: 1.0, 2.65: 1.0, 3.1: 0.0},
        }
        upright = (0.0, 0.0, 0.0)
        chest = {0.0: upright, 0.5: (6.0, 4.0, 0.0), 1.0: (-10.0, 3.0, 4.0), 1.5: (-6.0, 6.0, -5.0),
                 2.2: (6.0, 9.0, -4.0), 3.3: (-10.0, 16.0, 0.0), 3.6: (-10.0, 16.0, 0.0), 4.4: upright}  # fmt: skip
        look = {0.0: upright, 0.5: (-16.0, 16.0, 0.0), 1.0: (-18.0, 10.0, 0.0), 1.6: (28.0, 24.0, 0.0),
                2.2: (26.0, 28.0, 0.0), 3.1: (-16.0, 30.0, 0.0), 3.6: (-16.0, 30.0, 0.0), 4.3: upright}  # fmt: skip
        root = {0.0: (0.0,) * 4, 2.3: (0.0,) * 4, 3.3: (0.0, -0.030, -0.030, 7.0), 3.6: (0.0, -0.030, -0.030, 7.0),
                4.3: (0.0,) * 4}  # fmt: skip
        off_events = (
            "0.02 look ahead; 0.55 open right pack 0.75; 1.0 put left-shoulder pack 0.45;"
            "1.2 open left pack 1.5; 1.42 put left-forearm pack 0.45; 1.6 reach right pack 0.45;"
            "2.1 take right pack 0.2; 3.0 put spot pack 0.45; 3.6 release right 0.4; 4.1 look around"
        )
        yield Move("packOff", 4.4, ways, {side: Track(keys) for side, keys in reach.items()}, Track(chest),
                   Track(look), Track(root), off_events, part="body")  # fmt: skip
        on_events = (
            "0.02 look ahead; 0.35 reach right pack 0.4; 0.95 take right pack 0.5;"
            "1.75 close left pack 1.5; 2.2 put left-forearm pack 0.2; 2.42 release right 0.4;"
            "2.7 put left-shoulder pack 0.4; 3.05 put back pack 0.45; 3.1 close right pack 0.75; 4.1 look around"
        )
        back = lambda keys: Track({4.4 - time: value for time, value in keys.items()})
        yield Move("packOn", 4.4, {side: reversed_way(way, 4.4) for side, way in ways.items()},
                   {side: back(keys) for side, keys in reach.items()}, back(chest), back(look), back(root), on_events,
                   part="body")  # fmt: skip


AHEAD = 0.45
WATCH_STAND = (-0.340, 0.800, 0.300)
"""Where the top of the stand for a watch is, above the floor, for a watch on the left wrist."""
PACK_STOOL = (-0.200, 0.580, 0.430)
"""Where the top of the stool for a backpack is, above the floor."""


def reversed_way(way, seconds):
    return lambda time: way(seconds - time)


def flipped(frame):
    """The mirror image of a frame, for the other side of the body."""
    across = np.diag([-1.0, 1.0, 1.0])
    return Frame(frame.place @ across, Rotation.from_matrix(across @ frame.turn.as_matrix() @ across))


def mirrored_move(move):
    """What `move` does on the left done on the right, and the other way around."""
    other = {"L": "R", "R": "L"}
    turned = lambda track: lambda time: track(time) * [-1.0, 1.0, -1.0]
    path = lambda way: lambda time: flipped(way(time))
    words = {"left": "right", "right": "left", "left-wrist": "right-wrist"}
    return dataclasses.replace(
        move,
        name=move.name.replace("watch", "rightWatch"),
        palms={other[side]: path(way) for side, way in move.palms.items()},
        arms={other[side]: track for side, track in move.arms.items()},
        chest=turned(move.chest),
        look=turned(move.look),
        events=" ".join(words.get(word, word) for word in move.events.split(" ")),
    )


def use(poser, moves):
    """Gives a process what `clip_of` works on."""
    clip_of.poser, clip_of.moves = poser, moves


def clip_of(index):
    """The clip of a move."""
    poser, move = clip_of.poser, clip_of.moves[index]
    rig = poser.names, poser.parents, poser.rest, poser.limits, poser.muscles
    rotations, pelvis, ankles, due = poser.play(move)
    events = [(due(time), *what) for time, *what in read_events(move.events, move.name)]
    print(f"{move.name}: {len(rotations) / RATE:.2f} s")
    return finished(move.name, rig, (rotations, pelvis, ankles, 0.0), events, move.loops, move.part)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--data", type=pathlib.Path, default=DATA)
    parser.add_argument("--out", type=pathlib.Path, default=DATA / "items" / "moves.mdca")
    options = parser.parse_args()
    moves = Moves(options.data)
    made = moves.all()
    longest_first = sorted(range(len(made)), key=lambda index: -made[index].seconds)
    with multiprocessing.get_context("fork").Pool(os.cpu_count(), use, (moves.poser, made)) as pool:
        clips = dict(zip(longest_first, pool.map(clip_of, longest_first, 1)))
    clips = {move.name: (clips[index], move.loops) for index, move in enumerate(made)}
    writer = ArrayWriter()
    write_clips(clips, writer)
    writer.write(options.out)


if __name__ == "__main__":
    main()
