"""Writes `items/moves.mdca`: how characters use the example items, posed by hand as key poses.

Every move of the upper body plays over a walk or a run; those with the crate move the whole body.
"""

import argparse
import pathlib

import numpy as np
from container import ArrayWriter
from moves import Frame, Item, Move, Path, Poser, Track, facing
from own_motion import finished, read_events, write_clips
from scipy.spatial.transform import Rotation
from steps import RATE

DATA = pathlib.Path(__file__).resolve().parents[2] / "data" / "creator"
HELD, CARRIED, AIMED = -50.0, -10.0, -50.0
"""The swivel of the right elbow when it holds the sword and of the left one when it carries and aims the rifle."""
BREATH = 4.0
"""How long the clips last that hold something still, in seconds."""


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
        self.poser = Poser(folder)
        self.sword, self.scabbard, self.rifle, self.crate = (
            Item(folder / "items" / f"{name}.mdca") for name in ("sword", "scabbard", "rifle", "crate")
        )

    def all(self):
        return [*self.with_sword(), *self.with_rifle(), *self.with_crate()]

    def beside(self, side):
        """The palm of an arm that hangs down."""
        return self.poser.hanging(side, *self.poser.stand())

    def with_sword(self):
        """The blade is along +Y of the sword, its edge ahead along -X."""
        blade = lambda place, ahead, edge: Frame(
            np.array(place, dtype=float), facing(place, np.cross(ahead, edge), ahead).turn
        )
        right, left = self.sword.grips["right"], self.scabbard.grips["left"]
        turned, upright = (24.0, 9.0, 0.0), (0.0, 0.0, 0.0)
        hangs = self.poser.resting(self.sword, "left-hip", turned)
        sheath = self.poser.resting(self.scabbard, "left-hip", turned)
        out = hangs.turn.apply([0.0, -1.0, 0.0])
        guard = blade((-0.17, 0.235, 0.300), (0.16, 0.86, 0.48), (0.05, -0.48, 0.87))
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
            events="0 free; 0.08 reach left scabbard 0.36; 0.12 reach right sword 0.44; 0.58 take right sword 0.3; "
            "1.02 release left 0.4",
        )
        yield Move(
            "swordHold",
            BREATH,
            {"R": held(breathing(guard), right)},
            elbows={"R": {0.0: HELD}},
            events="0 free",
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
            events="0 free",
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
            events="0 free; 0.05 reach left scabbard 0.45; 1.05 put left-hip sword 0.25; 1.22 release right 0.4; "
            "1.2 release left 0.4",
        )

    def with_rifle(self):
        """The barrel is along +Z of the rifle, its sight up along +Y."""
        along = lambda place, barrel, up=(0.0, 1.0, 0.0): facing(place, barrel, up)
        right, left = self.rifle.grips["right"], self.rifle.grips["left"]
        upright, reaching, aiming, braced = (0.0, 0.0, 0.0), (-12.0, -6.0, 8.0), (-22.0, 12.0, 2.0), (14.0, 5.0)
        slung = self.poser.resting(self.rifle, "back", reaching)
        ready = along((-0.085, 0.315, 0.215), (0.76, -0.42, 0.50))
        over = along((-0.056, 0.560, -0.004), (0.882, -0.358, -0.307), (-0.442, -0.856, -0.269))
        coming = Path({0.75: slung, 1.10: over, 1.60: ready, 1.75: ready})
        grab = slung @ right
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
            events="0 free; 0.30 reach right rifle 0.42; 0.76 take right rifle 0.3; 1.25 reach left rifle 0.45",
            swings={"R": (23 / RATE, 1.10, 1.60)},
        )
        carried = breathing(ready)
        yield Move(
            "rifleCarry",
            BREATH,
            {"R": held(carried, right), "L": held(carried, left)},
            elbows={"L": {0.0: CARRIED}},
            events="0 free",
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
            events="0 free; 0.02 look ahead; 0.05 put right-shoulder rifle 0.38",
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
            events="0 free",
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
            events="0 free; 0.02 fire rifle",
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
            events="0 free; 0.05 take right rifle 0.4; 0.3 look around",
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
            events="0 free; 0.1 release left 0.4; 1.08 put back rifle 0.25; 1.36 release right 0.4",
            swings={"R": (0.165, 0.715, 1.08)},
        )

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
        half_up = ahead((0.0, -0.430, 0.385), -4.0)
        crate = Path({0.95: ground, 1.05: ground, 1.50: half_up, 2.0: carried})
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
            "0 free; 0.02 look ahead; 0.45 reach both crate 0.5; 1.0 take both crate 0.3; 1.9 look around",
            part="body",
        )
        holding = breathing(carried)
        yield Move(
            "crateCarry",
            BREATH,
            {"R": held(holding, right), "L": held(holding, left)},
            chest=still((0.0, -5.0, 0.0)),
            events="0 free",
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
            "0 free; 0.02 look ahead; 0.85 put spot crate 0.2; 1.1 release both 0.45; 1.9 look around",
            part="body",
        )


AHEAD = 0.40


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--data", type=pathlib.Path, default=DATA)
    parser.add_argument("--out", type=pathlib.Path, default=DATA / "items" / "moves.mdca")
    options = parser.parse_args()
    moves = Moves(options.data)
    poser = moves.poser
    rig = poser.names, poser.parents, poser.rest, poser.limits, poser.muscles
    clips = {}
    for move in moves.all():
        rotations, pelvis, ankles, due = poser.play(move)
        events = [(due(time), *what) for time, *what in read_events(move.events, move.name)]
        clips[move.name] = (
            finished(move.name, rig, (rotations, pelvis, ankles, 0.0), events, move.loops, move.part),
            move.loops,
        )
        print(f"{move.name}: {len(rotations) / RATE:.2f} s")
    writer = ArrayWriter()
    write_clips(clips, writer)
    writer.write(options.out)


if __name__ == "__main__":
    main()
