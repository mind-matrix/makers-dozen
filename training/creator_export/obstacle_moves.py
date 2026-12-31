"""Moves over obstacles that nobody recorded, posed by hand: climbing an edge, and vaulting over a wall with a hand on
it.

A move is posed at an obstacle of one height. The front of the obstacle is at z = 0 and its foot at y = 0, all in metres
on the template body. What a character gains in height is left out of the pose, so that the obstacle may be higher or
lower.
"""

from dataclasses import dataclass, field

import numpy as np
from effort import efforts
from export_motion import NECK, SIDES, SOLE, TOE_LENGTH, Legs
from moves import SPINE, Path, Track, facing
from posing import Limbs
from roaming import Roamed, in_the_world
from scipy.spatial.transform import Rotation, Slerp
from steps import RATE

ON_TOP = ([0.0, -1.0, 0.0], [0.0, 0.0, 1.0])
"""Which way a palm looks and its fingers point on top of an edge."""


@dataclass(frozen=True)
class ObstacleMove:
    """Keys by time, in seconds. `hips` are at x, y and z, pitched ahead and rolled to the right by degrees; `chest` is
    yawed, pitched and leant from there and the head looks, in degrees; `feet` are the ankles at x, y and z and how far
    the toes are down, by side; `way` is how far the character is on the ground."""

    name: str
    seconds: float
    height: float
    hips: dict
    chest: dict
    look: dict
    feet: dict
    palms: dict
    arms: dict
    way: dict
    leaves: float
    lands: float
    stands: float
    """When its feet carry it again."""
    holds: dict = field(default_factory=dict)
    """From when to when a hand is on the obstacle, by side."""
    lifts: bool = False
    """Whether the character ends on top of the obstacle, and gains its height evenly between `leaves` and `lands`."""


@dataclass(frozen=True)
class Hold:
    """A hand on an obstacle from the frame `first` to `last`: where the palm is, across to the left and beyond the
    front of the obstacle, and the wrist's place from there and its quaternion. Lengths are in leg lengths."""

    first: int
    last: int
    across: float
    beyond: float
    wrist: np.ndarray
    turn: np.ndarray


@dataclass(frozen=True)
class PosedMove:
    """A move as `Roamed`, the frames where it leaves the ground, lands, stands again and ends, how high the obstacle is
    and how far from it the character is as it leaves the ground, in leg lengths, and its holds, left and right."""

    motion: Roamed
    frames: tuple
    height: float
    front: float
    holds: tuple


def on_edge(across, beyond, height):
    return facing([across, height + 0.012, beyond], *ON_TOP)


def eased(share):
    share = np.clip(share, 0.0, 1.0)
    return share * share * (3.0 - 2.0 * share)


def climb():
    """Onto an edge at the height of the eyes: hands on it, one foot against the wall, up on straight arms, one foot
    beside the hands and then the other."""
    edge = 1.50
    return ObstacleMove(
        name="climb",
        seconds=2.5,
        height=edge,
        hips={
            0.0: (0.0, 0.866, -0.44, 0.0, 0.0),
            0.30: (0.0, 0.76, -0.42, 8.0, 0.0),
            0.50: (0.0, 0.92, -0.36, 4.0, 0.0),
            0.72: (0.0, edge - 0.50, -0.28, 0.0, 2.0),
            0.98: (0.0, edge - 0.12, -0.20, 14.0, 3.0),
            1.20: (0.0, edge + 0.13, -0.14, 34.0, 4.0),
            1.45: (0.0, edge + 0.27, -0.05, 44.0, -4.0),
            1.70: (0.0, edge + 0.40, 0.10, 42.0, -3.0),
            2.00: (0.0, edge + 0.62, 0.27, 22.0, 0.0),
            2.40: (0.0, edge + 0.866, 0.42, 0.0, 0.0),
        },
        chest={
            0.0: (0.0, 0.0, 0.0),
            0.30: (0.0, 6.0, 0.0),
            0.72: (0.0, 2.0, 0.0),
            1.20: (0.0, 14.0, 0.0),
            1.45: (-6.0, 20.0, 0.0),
            1.70: (6.0, 18.0, 0.0),
            2.40: (0.0, 0.0, 0.0),
        },
        look={
            0.0: (0.0, -6.0, 0.0),
            0.30: (0.0, -24.0, 0.0),
            0.98: (0.0, -6.0, 0.0),
            1.20: (0.0, 18.0, 0.0),
            1.70: (0.0, 16.0, 0.0),
            2.40: (0.0, 0.0, 0.0),
        },
        feet={
            "L": {
                0.0: (0.15, 0.072, -0.46, 0.0),
                0.48: (0.15, 0.085, -0.46, 8.0),
                0.60: (0.15, 0.22, -0.44, 38.0),
                0.85: (0.14, edge - 1.02, -0.36, 42.0),
                1.20: (0.14, edge - 0.62, -0.30, 46.0),
                1.45: (0.18, edge - 0.40, -0.32, 44.0),
                1.62: (0.26, edge + 0.10, -0.24, 26.0),
                1.74: (0.24, edge + 0.20, 0.10, 6.0),
                1.90: (0.14, edge + 0.072, 0.36, 0.0),
            },
            "R": {
                0.0: (-0.15, 0.072, -0.44, 0.0),
                0.42: (-0.15, 0.085, -0.44, 8.0),
                0.52: (-0.14, 0.30, -0.36, 0.0),
                0.66: (-0.13, 0.56, -0.17, -52.0),
                0.84: (-0.13, 0.60, -0.17, -40.0),
                1.02: (-0.15, edge - 0.62, -0.26, 10.0),
                1.18: (-0.24, edge - 0.18, -0.34, 34.0),
                1.30: (-0.30, edge + 0.17, -0.16, 16.0),
                1.44: (-0.22, edge + 0.072, 0.13, 0.0),
                1.95: (-0.22, edge + 0.072, 0.13, 0.0),
                2.12: (-0.17, edge + 0.15, 0.30, 12.0),
                2.28: (-0.15, edge + 0.072, 0.40, 0.0),
            },
        },
        palms={
            "L": {
                0.0: facing([0.27, 0.80, -0.36], [-1.0, 0.0, 0.0], [0.0, -1.0, 0.3]),
                0.22: facing([0.24, edge - 0.10, -0.24], [0.0, -0.3, 1.0], [0.0, 1.0, 0.3]),
                0.40: on_edge(0.21, 0.055, edge),
                1.72: on_edge(0.21, 0.055, edge),
                1.95: facing([0.32, edge + 0.52, 0.34], [-0.8, -0.4, 0.0], [0.0, -0.8, 0.6]),
                2.40: facing([0.27, edge + 0.80, 0.50], [-1.0, 0.0, 0.0], [0.0, -1.0, 0.3]),
            },
            "R": {
                0.0: facing([-0.27, 0.80, -0.36], [1.0, 0.0, 0.0], [0.0, -1.0, 0.3]),
                0.20: facing([-0.24, edge - 0.10, -0.24], [0.0, -0.3, 1.0], [0.0, 1.0, 0.3]),
                0.36: on_edge(-0.21, 0.055, edge),
                1.62: on_edge(-0.21, 0.055, edge),
                1.90: facing([-0.32, edge + 0.52, 0.34], [0.8, -0.4, 0.0], [0.0, -0.8, 0.6]),
                2.40: facing([-0.27, edge + 0.80, 0.50], [1.0, 0.0, 0.0], [0.0, -1.0, 0.3]),
            },
        },
        arms={side: {0.0: 0.0, 0.16: 1.0, last: 1.0, 2.35: 0.0} for side, last in (("L", 1.90), ("R", 1.84))},
        way={0.0: -0.42, 0.45: -0.42, 1.10: -0.20, 1.60: 0.10, 2.30: 0.42, 2.5: 0.42},
        leaves=0.50,
        lands=1.24,
        stands=1.90,
        holds={"L": (0.40, 1.72), "R": (0.36, 1.62)},
        lifts=True,
    )


def vault():
    """Over a wall at a run, with the right hand on it and both legs over its other end."""
    wall = 0.95
    return ObstacleMove(
        name="vault",
        seconds=1.2,
        height=wall,
        hips={
            0.0: (0.0, 0.82, -1.18, 8.0, 0.0),
            0.16: (0.0, 0.81, -0.76, 6.0, 0.0),
            0.32: (0.02, 0.98, -0.36, 10.0, 12.0),
            0.48: (0.06, wall + 0.34, 0.06, 18.0, 34.0),
            0.62: (0.05, wall + 0.20, 0.48, 14.0, 22.0),
            0.80: (0.01, 0.82, 1.00, 12.0, 4.0),
            0.94: (0.0, 0.80, 1.40, 10.0, 0.0),
            1.20: (0.0, 0.84, 2.14, 8.0, 0.0),
        },
        chest={
            0.0: (12.0, 6.0, 0.0),
            0.16: (4.0, 8.0, 0.0),
            0.32: (14.0, 14.0, -8.0),
            0.48: (12.0, 20.0, -10.0),
            0.62: (4.0, 18.0, -4.0),
            0.80: (-8.0, 12.0, 0.0),
            1.20: (8.0, 6.0, 0.0),
        },
        look={
            0.0: (0.0, 10.0, 0.0),
            0.32: (-6.0, 24.0, 0.0),
            0.55: (0.0, 16.0, 0.0),
            0.80: (0.0, 6.0, 0.0),
            1.20: (0.0, 0.0, 0.0),
        },
        feet={
            "R": {
                0.0: (-0.09, 0.075, -0.92, 0.0),
                0.17: (-0.09, 0.085, -0.92, 12.0),
                0.30: (-0.06, 0.19, -0.86, 52.0),
                0.42: (0.14, 0.66, -0.56, 56.0),
                0.52: (0.34, wall + 0.17, -0.14, 34.0),
                0.62: (0.34, wall + 0.17, 0.32, 28.0),
                0.78: (0.10, 0.62, 0.62, 48.0),
                0.94: (-0.07, 0.40, 1.36, 20.0),
                1.08: (-0.09, 0.17, 1.96, -14.0),
                1.18: (-0.09, 0.075, 2.12, 0.0),
            },
            "L": {
                0.0: (0.09, 0.42, -1.56, 62.0),
                0.14: (0.12, 0.40, -0.96, 34.0),
                0.28: (0.32, 0.80, -0.30, 14.0),
                0.42: (0.52, wall + 0.20, 0.14, 8.0),
                0.54: (0.46, wall + 0.12, 0.52, 6.0),
                0.68: (0.22, 0.50, 0.98, -4.0),
                0.80: (0.10, 0.080, 1.16, -4.0),
                0.96: (0.09, 0.082, 1.16, 10.0),
                1.10: (0.09, 0.21, 1.24, 54.0),
                1.20: (0.09, 0.40, 1.52, 66.0),
            },
        },
        palms={
            "R": {
                0.0: facing([-0.26, 0.98, -0.92], [1.0, -0.2, 0.0], [0.0, 0.2, 1.0]),
                0.16: facing([-0.27, wall + 0.12, -0.34], [0.3, -0.9, 0.3], [0.0, 0.4, 1.0]),
                0.30: on_edge(-0.24, 0.12, wall),
                0.56: on_edge(-0.24, 0.12, wall),
                0.72: facing([-0.34, wall + 0.06, 0.52], [0.9, -0.4, 0.0], [0.0, 0.0, 1.0]),
                1.20: facing([-0.27, 0.90, 1.90], [1.0, 0.0, 0.0], [0.0, -0.3, 1.0]),
            },
            "L": {
                0.0: facing([0.25, 0.94, -1.34], [-1.0, 0.0, 0.0], [0.0, -0.7, 0.7]),
                0.16: facing([0.27, 0.98, -0.74], [-1.0, 0.0, 0.0], [0.0, -0.2, 1.0]),
                0.34: facing([0.40, wall + 0.48, 0.00], [-0.7, -0.6, 0.0], [0.3, 0.2, 1.0]),
                0.50: facing([0.52, wall + 0.62, 0.34], [-0.4, -0.9, 0.0], [0.6, 0.1, 0.8]),
                0.68: facing([0.42, wall + 0.34, 0.86], [-0.7, -0.6, 0.0], [0.2, 0.0, 1.0]),
                0.92: facing([0.27, 0.98, 1.56], [-1.0, 0.0, 0.0], [0.0, 0.0, 1.0]),
                1.20: facing([0.26, 0.90, 1.98], [-1.0, 0.0, 0.0], [0.0, -0.6, 0.8]),
            },
        },
        arms={"L": {0.0: 1.0, 1.2: 1.0}, "R": {0.0: 1.0, 1.2: 1.0}},
        way={0.0: -1.12, 0.32: -0.34, 0.80: 0.96, 1.20: 2.08},
        leaves=0.30,
        lands=0.80,
        stands=0.80,
        holds={"R": (0.30, 0.56)},
    )


class ObstaclePoser:
    """Poses the template body along an `ObstacleMove`."""

    def __init__(self, poser):
        self.poser = poser
        self.legs = Legs(poser.retargeter)
        rest = lambda name: poser.rest[poser.at(name)]
        self.sole = 0.072 - rest("foot.L")[1]
        """How much higher than in the rig's own space everything is over the floor."""
        self.hip = {side: rest(f"upperleg01.{side}") for side in SIDES}

    def trunk(self, hips, chest, look):
        """The turns of trunk and head, with the arms hanging, and where the first joint is."""
        poser = self.poser
        x, y, z, pitch, roll = hips
        leant = Rotation.from_euler("YXZ", [0.0, pitch, roll], degrees=True)
        turns, _ = poser.stand(chest, look)
        for name in ("root", *SPINE):
            turns[name] = leant * turns[name]
        way = Slerp([0.0, 1.0], Rotation.concatenate([turns["spine01"], turns["head"]]))
        for name, share in NECK.items():
            turns[name] = way(share)
        for side in SIDES:
            turns.update(poser.hung_arm(side, turns))
        middle = 0.5 * (self.hip["L"] + self.hip["R"]) - poser.rest[0]
        return turns, np.array([x, y - self.sole, z]) - leant.apply(middle)

    def play(self, move):
        """The `move` as a `PosedMove`."""
        poser = self.poser
        frames = int(round(move.seconds * RATE)) + 1
        times = np.arange(frames) / RATE
        hips, chest, look = Track(move.hips), Track(move.chest), Track(move.look)
        stood = [self.trunk(hips(time), chest(time), look(time)) for time in times]
        for side in SIDES:
            shares = Track({time: (share,) for time, share in move.arms[side].items()})
            lifted = {
                time: facing(key.place - [0.0, self.sole, 0.0], key.turn.apply([0, 0, 1]), key.turn.apply([0, 1, 0]))
                for time, key in move.palms[side].items()
            }
            goals = poser.arm(side, Path(lifted), stood, times)
            relaxed, spread = (poser.retargeter.hands[name] for name in ("relaxed", "open"))
            start, end = move.holds.get(side, (np.inf, np.inf))
            for time, (turns, _), goal in zip(times, stood, goals):
                share = float(np.clip(shares(time)[0], 0.0, 1.0))
                flat = float(eased((time - start + 0.12) / 0.12) * (1.0 - eased((time - end) / 0.15)))
                curled = {name: relaxed[name] + (spread[name] - relaxed[name]) * flat for name in relaxed}
                reached = dict(turns)
                poser.retargeter.set_arm(reached, side, *goal[:3], curled, goal[3])
                poser._mix_arm(side, turns, reached, share)
        feet = {side: Track(move.feet[side]) for side in SIDES}
        way = Track({time: (gone,) for time, gone in move.way.items()})
        gone = way(times)[:, 0]
        lifts = move.height * eased((times - move.leaves) / (move.lands - move.leaves)) if move.lifts else 0.0 * times
        rotations, pelvis, ankles = [], [], []
        for index, (time, (turns, place)) in enumerate(zip(times, stood)):
            local, soles = self.stand_on(
                poser.retargeter.local(turns), place, {side: feet[side](time) for side in SIDES}
            )
            rotations.append(local)
            pelvis.append((place - poser.rest[0] - [0.0, lifts[index], gone[index]]) / poser.leg)
            ankles.append((soles - [0.0, lifts[index], gone[index]]) / poser.leg)
        rotations, pelvis, ankles = np.array(rotations), np.array(pelvis), np.array(ankles).reshape(frames, 6)
        flips = np.cumprod(np.where((rotations[1:] * rotations[:-1]).sum(axis=2) < 0, -1.0, 1.0), axis=0)
        rotations[1:] *= flips[..., None]
        travel = np.zeros((frames, 3))
        travel[:-1, 2] = np.diff(gone) * RATE / poser.leg
        travel[-1] = travel[-2]
        path = np.stack([np.zeros(frames), gone], axis=1) / poser.leg
        body = in_the_world(poser.retargeter, rotations, pelvis, ankles, path, np.zeros(frames))
        moments = [int(round(time * RATE)) for time in (move.leaves, move.lands, move.stands)]
        return PosedMove(
            Roamed(rotations, pelvis, ankles, travel, efforts(body, poser.muscles)),
            (*moments, frames - 2),
            move.height / poser.leg,
            -gone[moments[0]] / poser.leg,
            tuple(self.hold(move, side) for side in SIDES),
        )

    def hold(self, move, side):
        """The `Hold` of a hand, or None for one that touches nothing."""
        if side not in move.holds:
            return None
        poser = self.poser
        first, last = (int(round(time * RATE)) for time in move.holds[side])
        palm = move.palms[side][move.holds[side][0]]
        word = {"L": "left", "R": "right"}[side]
        wrist = palm @ poser.points[f"{word}-palm"][1].undone()
        across, _, beyond = palm.place / poser.leg
        lies = (wrist.place - [palm.place[0], move.height, palm.place[2]]) / poser.leg
        return Hold(first, last, across, beyond, lies, wrist.turn.as_quat())

    def stand_on(self, local, place, feet):
        """`local` with the legs bent to where the `feet` are, and the x, height and z of the lowest point of each."""
        poser = self.poser
        limbs = Limbs(poser.rest, poser.parents, Rotation.from_quat(local).as_matrix(), place)
        soles = []
        for side, (x, y, z, down) in feet.items():
            hip, knee, foot = (poser.at(f"{name}.{side}") for name in ("upperleg01", "lowerleg01", "foot"))
            turn = Rotation.from_euler("x", down, degrees=True)
            limbs.turn(foot, (turn * poser.standing[f"foot.{side}"]).as_matrix())
            limbs.reach(hip, knee, foot, np.array([x, y - self.sole, z]))
            ankle = limbs.places[foot] + [0.0, self.sole, 0.0]
            points = [[across, -0.072, along] for across, along in (*SOLE, (0.0, self.legs.toe[side][2] + TOE_LENGTH))]
            lowest = ankle[1] + turn.apply(points)[:, 1].min()
            soles.append([ankle[0] - self.hip[side][0], lowest, ankle[2] - self.hip[side][2]])
        order = [list(feet).index(side) for side in SIDES]
        return Rotation.from_matrix(limbs.local).as_quat(), np.array(soles)[order]
