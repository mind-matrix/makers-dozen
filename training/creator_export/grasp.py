"""Closes a hand so that every joint stays within its limits and no finger passes through another or the palm.

A hand pose is, for each of the fifteen joints of the fingers, how far it is bent, twisted and leant from rest, in degrees,
as `limits.py` has it for a left hand. The fingers are taken as capsules as thick as the skin around them.
"""

import numpy as np
from scipy.optimize import least_squares

FINGERS = range(1, 6)
JOINTS = [f"finger{finger}-{joint}" for finger in FINGERS for joint in (1, 2, 3)]
FREE = {"finger1-1": (1, 1, 1), "finger1-2": (1, 0.3, 0.3), "finger1-3": (1, 0, 0),
        **{f"finger{finger}-1": (1, 0.3, 1) for finger in range(2, 6)},
        **{f"finger{finger}-{joint}": (1, 0, 0) for finger in range(2, 6) for joint in (2, 3)}}
"""How freely each joint may bend, twist and lean while a pose is looked for."""
SOFT = 0.0022
"""How far two fingers press into each other where they touch, in metres."""
TIP = 0.8
"""How far the last bone reaches past its joint, over the bone before it."""


class Hand:
    """The left hand of the rig whose joints have `limits`, and the skin `surface` that follows them by `weights`."""

    def __init__(self, limits, names, surface, weights):
        self.limits = limits
        at = lambda name: limits.places[names.index(f"{name}.L")]
        self.wrist = at("wrist")
        self.rest = {name: at(name) for name in JOINTS}
        for finger in FINGERS:
            near, far = self.rest[f"finger{finger}-2"], self.rest[f"finger{finger}-3"]
            self.rest[f"finger{finger}-4"] = far + (far - near) * TIP
        self.index = {name: limits.joints.index(names.index(f"{name}.L")) for name in JOINTS}
        self.radius = {}
        for finger in FINGERS:
            for joint in (1, 2, 3):
                follows = weights[:, names.index(f"finger{finger}-{joint}.L")]
                self.radius[finger, joint] = self._thickness(
                    surface[follows > 0.8 * follows.max()], self.rest[f"finger{finger}-{joint}"],
                    self.rest[f"finger{finger}-{joint + 1}"])
            self.radius[finger, 0] = 0.0115 if finger > 1 else 0.0125

    @staticmethod
    def _thickness(points, start, end):
        along = (end - start) / np.linalg.norm(end - start)
        off = points - start
        return float(np.median(np.linalg.norm(off - np.outer(off @ along, along), axis=1)))

    def bones(self, pose):
        """The ends of every bone of the fingers in `pose`, by finger and joint; 0 is the bone in the palm."""
        found = {}
        for finger in FINGERS:
            turn, before = None, self.rest[f"finger{finger}-1"]
            place = before
            if finger > 1:
                found[finger, 0] = (self.wrist + (before - self.wrist) * 0.35, before)
            for joint in (1, 2, 3):
                name = f"finger{finger}-{joint}"
                own = self.limits.turns(self.index[name], np.radians(pose[name])[None])[0]
                turn = own if turn is None else turn * own
                after = place + turn.apply(self.rest[f"finger{finger}-{joint + 1}"] - self.rest[name])
                found[finger, joint] = (place, after)
                place = after
        return found

    def gaps(self, bones):
        """How far apart the skins of every two bones are that no joint connects; negative where they overlap."""
        found = {}
        keys = list(bones)
        for at, first in enumerate(keys):
            for second in keys[at + 1 :]:
                same = first[0] == second[0] and abs(first[1] - second[1]) < 2
                roots = first[1] <= 1 and second[1] <= 1 and (first[1] == 0 or second[1] == 0)
                if same or roots:
                    continue
                away = segments_apart(*bones[first], *bones[second])
                found[first, second] = away - self.radius[first] - self.radius[second]
        return found

    def solve(self, goal, touching, thumb_holds):
        """The pose closest to `goal` in which nothing passes through anything else. The bones of each pair in `touching`
        are drawn to each other. `thumb_holds` is how much the goal counts for the thumb,
        over how much it does for the others."""
        kinds = [(name, way) for name in JOINTS for way in range(3) if FREE[name][way] > 0]
        start = np.array([goal[name][way] for name, way in kinds], dtype=float)
        low = np.degrees([self.limits.least[self.index[name]][way] for name, way in kinds])
        high = np.degrees([self.limits.most[self.index[name]][way] for name, way in kinds])
        strict = np.array([(thumb_holds if name[6] == "1" else 1.0) / FREE[name][way] for name, way in kinds])

        def posed(values):
            pose = {name: list(goal[name]) for name in JOINTS}
            for (name, way), value in zip(kinds, values):
                pose[name][way] = value
            return pose

        def cost(values):
            gaps = self.gaps(self.bones(posed(values)))
            through = [min(gap + SOFT, 0.0) * 4000.0 for gap in gaps.values()]
            drawn = [(gaps[tuple(sorted(pair))] + SOFT * 0.5) * 260.0 for pair in touching]
            linked = [(values[kinds.index((f"finger{finger}-3", 0))] - 0.62 * values[kinds.index((f"finger{finger}-2", 0))]) * 0.02
                      for finger in range(2, 6)]
            return np.concatenate([(values - start) * strict * 0.03, through, drawn, linked])

        found = least_squares(cost, np.clip(start, low + 0.5, high - 0.5), bounds=(low, high), max_nfev=60)
        return {name: np.array(ways) for name, ways in posed(found.x).items()}


def bent(thumb, *fingers):
    """A pose from the three joints of the thumb and, for each other finger, how far each joint is bent and the first one
    leant."""
    ways = [thumb, *([(first, 0.0, lean), (second, 0.0, 0.0), (third, 0.0, 0.0)] for first, second, third, lean in fingers)]
    return {name: np.array(way, dtype=float) for name, way in zip(JOINTS, (way for finger in ways for way in finger))}


SIDE_BY_SIDE = [((finger, bone), (finger + 1, bone)) for finger in (2, 3, 4) for bone in (1, 2)]
INTO_THE_PALM = [((finger, 0), (finger, 3)) for finger in (2, 3, 4, 5)]
OVER_THE_FINGERS = [((1, 3), (2, 2)), ((1, 3), (3, 2))]


def hand_poses(hand):
    """The poses of the hands that the clips need, by name."""
    poses = {
        "relaxed": (((6, 4, -3), (10, 0, 3), (10, 0, 0)), (8, 14, 8, -8), (11, 19, 11, 0), (14, 23, 13, 4), (17, 25, 15, 13)),
        "open": (((0, 0, 0), (2, 0, 0), (3, 0, 0)), (2, 4, 2, -5), (3, 5, 3, 0), (4, 6, 3, 3), (5, 7, 4, 9)),
        "loose fist": (((2, 8, -4), (18, 6, 14), (26, 0, 0)), (46, 58, 34, -12), (50, 62, 37, 0), (53, 64, 39, 6), (55, 66, 40, 16)),
        "fist": (((7, 23, -17), (47, 16, 34), (45, 20, 12)), (80, 98, 50, -14), (82, 100, 55, 0), (82, 100, 55, 8), (78, 98, 55, 18)),
    }
    touching = {"loose fist": SIDE_BY_SIDE, "fist": SIDE_BY_SIDE + INTO_THE_PALM + OVER_THE_FINGERS}
    found = {name: hand.solve(bent(*pose), touching.get(name, []), 0.6 if name == "fist" else 1.0)
             for name, pose in poses.items()}
    for name, pose in found.items():
        print(f"{name}: fingers at most {-min(hand.gaps(hand.bones(pose)).values()) * 1000:.1f} mm into each other")
    return found


def segments_apart(a, b, c, d):
    """How far the line from `a` to `b` is from that from `c` to `d`."""
    first, second, between = b - a, d - c, a - c
    ff, ss, fs = first @ first, second @ second, first @ second
    fb, sb = first @ between, second @ between
    lone = ff * ss - fs * fs
    s = np.clip((fs * sb - fb * ss) / lone, 0.0, 1.0) if lone > 1e-12 else 0.0
    t = np.clip((fs * s + sb) / ss, 0.0, 1.0)
    s = np.clip((fs * t - fb) / ff, 0.0, 1.0)
    return float(np.linalg.norm(between + first * s - second * t))
