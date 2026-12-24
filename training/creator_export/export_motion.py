"""Retargets motion capture onto the creator's rig and writes it as `motion.mdca`.

    python export_motion.py --body ../../data/creator/body.mdca --captures cmu_2020.h5 \
        --model humanoid_CMU_V2020.xml --out ../../data/creator

A clip becomes, for every frame, each joint's rotation relative to its parent, from a rest pose in which every joint is
unturned; the pelvis's place; where the ankles are along the floor; and how far above the floor the soles are. Lengths are
in units of the captured person's hip height, so a body of any size keeps its feet where the clip puts them. A foot that
stands on the floor stays in one place on it, flat or, once its heel rises, on its toes. Gestures nobody was captured making are set by the directions
of the arms, on top of the capture of someone standing.
"""

import argparse
import dataclasses
import pathlib

import h5py
import mujoco
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation, Slerp

from container import ArrayWriter, read_arrays

RATE = 30
SPINE = {
    "root": ("root",),
    "spine05": ("root",),
    "spine04": ("root", "lowerback"),
    "spine03": ("lowerback",),
    "spine02": ("upperback",),
    "spine01": ("thorax",),
}
NECK = {"neck01": 0.2, "neck02": 0.45, "neck03": 0.75, "head": 1.0}
LEG = ("femur", "tibia", "foot", "toes")
ARM = ("clavicle", "humerus", "radius", "wrist", "hand", "fingers", "thumb")
CAPTURED = (
    "root", *(f"l{name}" for name in LEG), "rhipjoint", *(f"r{name}" for name in LEG), "lowerback", "upperback", "thorax",
    "lowerneck", "upperneck", "head", "crown", *(f"l{name}" for name in ARM), *(f"r{name}" for name in ARM),
)
SIDES = {"L": 1.0, "R": -1.0}
FOOT_PARTS = ("foot", "toes")
STANDING_SPEED = 0.62
STANDING_HEIGHT = 0.07
FLAT_SPEEDS = (0.14, 0.42)
SHORTEST_STEP = 4
SWINGING_COUNTS = 0.06
SOLE = ((0.0, -0.050), (0.0, 0.130))
TOE_LENGTH = 0.055
LEAST_LIFT = 0.028
LIFTED_AFTER = 0.25
APART = {"walk": 0.062, "run": 0.030}
HAND_TWIST_IN_FOREARM = 0.6
Z_UP = Rotation.from_euler("x", -90, degrees=True)
KNEES_TOO_BENT = 16.0
ELBOWS_TOO_BENT = 9.0
HEAD_PITCH = 2.5
WRIST_SWING_KEPT = 0.3
SHOULDERS_DROP = 15.0
REST_ARM_BELOW_LEVEL = 50.0
FINGERS_CLOSE = {"finger2": 0.7, "finger3": 0.0, "finger4": 1.1, "finger5": 1.9}
FINGERS_CLOSE_WITHIN = 25.0
FINGERS_GATHER = {"finger2": 17.0, "finger3": -8.0, "finger4": -14.0, "finger5": 8.0}
FIST_CLOSED = 240.0
THUMB_PAD = np.array([0.88, 0.43, 0.20])
UP = np.array([0.0, 1.0, 0.0])
FRONT = np.array([0.0, 0.0, 1.0])

RELAXED = {"finger1": (13, 10, 10), "finger2": (8, 14, 6), "finger3": (11, 18, 8), "finger4": (14, 21, 9), "finger5": (16, 23, 10)}
LOOSE_FIST = {"finger1": (16, 22, 24), "finger2": (52, 66, 32), "finger3": (57, 70, 34), "finger4": (61, 72, 36), "finger5": (64, 74, 38)}
FIST = {
    "finger1": (30, 34, 40), "finger2": (78, 104, 16), "finger3": (84, 108, 32), "finger4": (82, 102, 20), "finger5": (74, 104, 14),
    "thumb": (
        ((-0.53, 0.85, 0.09), (0.90, 0.20, -0.15)),
        ((0.54, 0.71, 0.46), (0.60, -0.40, -0.70)),
        ((0.98, 0.19, 0.06), (0.20, -0.25, -0.95)),
    ),
}
OPEN = {"finger1": (0, 2, 4), "finger2": (2, 5, 3), "finger3": (3, 6, 4), "finger4": (4, 7, 4), "finger5": (5, 8, 5)}


@dataclasses.dataclass(frozen=True)
class Take:
    """A stretch of a capture, in seconds."""

    capture: str
    start: float
    end: float


@dataclasses.dataclass(frozen=True)
class Clip:
    """What becomes of the takes: a `loop` fades each into the next and the last into the first, a `cycle` is cut to the
    whole number of strides that meets itself best, a gesture lasts `seconds` on top of the take."""

    name: str
    kind: str
    hands: dict
    takes: tuple
    arms_in: float = 0.0
    seconds: float = 0.0


STANDING = (Take("CMU_015_05", 0.2, 8.0), Take("CMU_015_04", 0.2, 7.8))
CLIPS = (
    Clip("idle", "loop", RELAXED, STANDING, 5.0),
    Clip("walk", "cycle", RELAXED, (Take("CMU_016_15", 0.0, 3.8),), 5.0),
    Clip("run", "cycle", LOOSE_FIST, (Take("CMU_035_17", 0.0, 1.3),)),
    Clip("wave", "wave", RELAXED, STANDING[:1], 5.0, 4.2),
    Clip("clap", "clap", RELAXED, STANDING[:1], 5.0, 4.0),
    Clip("jump", "once", RELAXED, (Take("CMU_016_03", 0.15, 3.25),), 4.0),
    Clip("kick", "once", LOOSE_FIST, (Take("CMU_086_01", 26.75, 28.75),)),
    Clip("punch", "once", FIST, (Take("CMU_086_01", 16.4, 19.6),)),
    Clip("nod", "nod", RELAXED, STANDING[:1], 5.0, 2.2),
)


def unit(vector):
    return vector / np.linalg.norm(vector)


def frame(along, across):
    """The rotation whose columns are `along`, `across` made perpendicular to it, and their cross product."""
    along = unit(along)
    across = unit(across - along * (across @ along))
    return np.stack([along, across, np.cross(along, across)], axis=1)


def between(source, target):
    """The rotation that takes a frame's rows from `source` to `target`, each a pair of directions."""
    return Rotation.from_matrix(frame(*target) @ frame(*source).T)


def shortest(source, target):
    axis = np.cross(source, target)
    length = np.linalg.norm(axis)
    return Rotation.identity() if length < 1e-9 else Rotation.from_rotvec(axis / length * np.arctan2(length, source @ target))


def average(turns):
    return turns[0] if len(turns) == 1 else Slerp([0.0, 1.0], Rotation.concatenate(turns))(0.5)


def twist_about(turn, axis):
    x, y, z, w = turn.as_quat()
    along = np.array([x, y, z]) @ axis
    length = np.hypot(along, w)
    return Rotation.identity() if length < 1e-6 else Rotation.from_quat([*(axis * along / length), w / length])


def part(turn, share):
    return Rotation.from_rotvec(turn.as_rotvec() * share)


def straighten(upper, lower, hinge, along_upper, along_lower, degrees, least):
    """`lower` with the joint between it and `upper` opened by `degrees`, but left bent by `least` degrees."""
    axis = upper.apply(hinge)
    over, under = upper.apply(along_upper), lower.apply(along_lower)
    bend = np.degrees(np.arctan2(np.cross(over, under) @ axis, over @ under))
    return Rotation.from_rotvec(-axis * np.radians(np.clip(bend - least, 0.0, degrees))) * lower


def smooth(value):
    held = np.clip(value, 0.0, 1.0)
    return held * held * held * (held * (held * 6 - 15) + 10)


class Capture:
    """Someone's captured motion, turned to face forwards and stood on the floor: x to their left, y up.

    The captured head is not level when the person looks ahead, by an angle that differs between people. So the head is
    taken to look ahead on average over a take, and only how it moves from there is kept."""

    def __init__(self, file, model, take):
        self.names = CAPTURED
        still = mujoco.MjData(model)
        mujoco.mj_forward(model, still)
        bodies = [model.body("head" if name == "crown" else name).id for name in CAPTURED]
        self.rest_places = still.xpos[bodies]
        rest = Rotation.from_matrix(still.xmat[bodies].reshape(-1, 3, 3))
        group = file[take.capture]
        walker, step = group["walkers/walker_0"], float(group.attrs["dt"])
        places, turns = walker["body_positions"][()], walker["body_quaternions"][()]
        count = places.shape[1]
        places = places.reshape(-1, 3, count).transpose(2, 0, 1)
        turns = turns.reshape(-1, 4, count).transpose(2, 0, 1)[..., [1, 2, 3, 0]]
        times = np.arange(count) * step
        wanted = np.arange(int(round((take.end - take.start) * RATE)) + 1) / RATE + take.start
        wanted = wanted[wanted <= times[-1]]
        self.places = np.stack(
            [[np.interp(wanted, times, places[:, body, axis]) for axis in range(3)] for body in range(len(self.names))]
        ).transpose(2, 0, 1)
        self.places = Z_UP.apply(self.places.reshape(-1, 3)).reshape(self.places.shape)
        self.turns = [
            Z_UP * Slerp(times, Rotation.from_quat(turns[:, body]))(wanted) * rest[body].inv()
            for body in range(len(self.names))
        ]
        self._face_forwards()
        self.leg = self.length("lfemur", "ltibia") + self.length("ltibia", "lfoot")
        self.steps = {side: Steps(self, model, still, side.lower()) for side in SIDES}
        level = Rotation.from_euler("x", HEAD_PITCH, degrees=True)
        self.head_level = self.turns[self.names.index("head")].mean().inv() * level
        self.level = {side: self._level_foot(f"{side.lower()}foot") for side in SIDES}

    def length(self, a, b):
        return np.linalg.norm(self.place(a) - self.place(b), axis=1).mean()

    def place(self, name):
        return self.places[:, self.names.index(name)]

    def turn(self, name, moment):
        return self.turns[self.names.index(name)][moment]

    def _face_forwards(self):
        across = (self.place("lfemur") - self.place("rfemur")).mean(axis=0)
        turn = Rotation.from_euler("y", np.arctan2(across[2], across[0]))
        self.places = turn.apply(self.places.reshape(-1, 3)).reshape(self.places.shape)
        self.turns = [turn * turns for turns in self.turns]

    def _level_foot(self, name):
        """What the capture's foot is turned by when it stands flat on the floor."""
        height = self.place(name)[:, 1]
        speed = np.linalg.norm(np.gradient(self.place(name), axis=0), axis=1) * RATE
        flat = np.nonzero((height < np.quantile(height, 0.35)) & (speed < np.quantile(speed, 0.35)))[0]
        flat = flat if len(flat) else [int(np.argmin(height + speed))]
        turns = self.turns[self.names.index(name)][flat]
        return shortest(UP, unit(turns.inv().apply(UP).mean(axis=0)))


class Steps:
    """When a captured foot stands on the floor, and how high its sole is above the floor otherwise.

    The captured floor is not level, so the floor under a step is where the foot itself stood last and stands next."""

    def __init__(self, capture, model, still, prefix):
        lowest = np.min([self._heights(capture, model, still, prefix + part) for part in FOOT_PARTS], axis=0)
        toes, ankle = capture.place(prefix + "toes"), capture.place(prefix + "foot")
        speed = np.linalg.norm(np.gradient(toes[:, [0, 2]], axis=0), axis=1) * RATE
        slow = speed < STANDING_SPEED
        stands = slow & (lowest < np.median(lowest[slow]) + STANDING_HEIGHT)
        self.stands = self._without_short_steps(stands)
        moments = np.arange(len(lowest))
        floor = np.interp(moments, moments[self.stands], lowest[self.stands])
        self.clearance = np.where(self.stands, 0.0, np.maximum(lowest - floor, 0.0)) / capture.leg
        self.clearance = np.maximum(self.clearance, self._least_clearance(toes, moments) / capture.leg)
        ankle_speed = np.linalg.norm(np.gradient(ankle, axis=0), axis=1) * RATE
        share = np.clip((ankle_speed - FLAT_SPEEDS[0]) / (FLAT_SPEEDS[1] - FLAT_SPEEDS[0]), 0.0, 1.0)
        self.on_toes = gaussian_filter1d(self.stands.astype(float), 0.8, mode="nearest")
        self.flat = gaussian_filter1d(self.stands * (1.0 - share), 1.2, mode="nearest")
        self.shift = self._hold_still(toes, moments)

    @staticmethod
    def _heights(capture, model, still, name):
        """The height of the lowest point of the body `name` at every moment."""
        body = model.body(name).id
        rest = Rotation.from_matrix(still.xmat[body].reshape(3, 3))
        turns = capture.turns[capture.names.index(name)] * rest
        heights = []
        for shape in np.nonzero(model.geom_bodyid == body)[0]:
            radius, half = model.geom_size[shape][:2]
            along = Rotation.from_quat(model.geom_quat[shape][[1, 2, 3, 0]]).apply([0.0, 0.0, half])
            for end in (along, -along):
                heights.append((capture.place(name) + turns.apply(model.geom_pos[shape] + end))[:, 1] - radius)
        return np.min(heights, axis=0)

    @staticmethod
    def _without_short_steps(stands):
        edges = np.flatnonzero(np.diff(stands.astype(int))) + 1
        for first, last in zip([0, *edges], [*edges, len(stands)]):
            if 0 < first and last < len(stands) and last - first < SHORTEST_STEP:
                stands[first:last] = stands[first - 1]
        return stands

    def _stretches(self):
        """The first moment of every stretch the foot stands or swings through, and the moment after its last."""
        edges = np.flatnonzero(np.diff(self.stands.astype(int))) + 1
        return zip([0, *edges], [*edges, len(self.stands)])

    def _least_clearance(self, toes, moments):
        """How high a foot is lifted at least on its way to where it stands next, however low the capture has it."""
        least = np.zeros(len(toes))
        for first, last in self._stretches():
            if not self.stands[first]:
                way = np.linalg.norm((toes[last - 1] - toes[first])[[0, 2]])
                share = (moments[first:last] - first + 0.5) / (last - first)
                least[first:last] = LEAST_LIFT * min(way / LIFTED_AFTER, 1.0) * np.sin(np.pi * share)
        return least

    def _hold_still(self, toes, moments):
        """What to add to the foot's place on the floor so that its toes stay where they are while it stands."""
        shift = np.zeros((len(toes), 2))
        for first, last in self._stretches():
            if self.stands[first]:
                step = toes[first:last][:, [0, 2]]
                shift[first:last] = np.median(step, axis=0) - step
        for axis in range(2):
            shift[:, axis] = np.interp(moments, moments[self.stands], shift[self.stands, axis])
        return shift


def level(turn):
    """`turn` without what tilts it."""
    return shortest(turn.apply(UP), UP) * turn


def unrolled(turn):
    """`turn` without what lifts one side of a foot."""
    across = turn.apply([1.0, 0.0, 0.0])
    return shortest(across, unit(across * [1.0, 0.0, 1.0])) * turn


def towards(turn, goal, share):
    return Slerp([0.0, 1.0], Rotation.concatenate([turn, goal]))(np.clip(share, 0.0, 1.0))


class Retargeter:
    """Turns of the creator's joints that follow a capture."""

    def __init__(self, names, parents, places):
        self.names, self.parents = names, parents
        self.at = lambda name: places[names.index(name)]
        self.arm, self.leg, self.hand, self.curls, self.spreads, self.thumb = {}, {}, {}, {}, {}, {}
        for side in SIDES:
            at = lambda name: self.at(f"{name}.{side}")
            upper, lower = at("lowerarm01") - at("upperarm01"), at("wrist") - at("lowerarm01")
            along = unit(at("finger3-1") - at("wrist"))
            across = at("finger5-1") - at("finger2-1")
            square = unit(across - along * (across @ along))
            self.arm[side] = (
                (upper, np.cross(upper, lower)), (lower, across), (at("finger3-1") - at("wrist"), across)
            )
            hinge = np.array([1.0, 0.0, 0.0])
            toes = at("toe3-1") - at("foot")
            self.leg[side] = (
                (at("lowerleg01") - at("upperleg01"), hinge),
                (at("foot") - at("lowerleg01"), hinge),
                Rotation.from_euler("y", -np.arctan2(toes[0], toes[2])),
            )
            bends = [
                np.cross(at(f"finger{f}-2") - at(f"finger{f}-1"), at(f"finger{f}-3") - at(f"finger{f}-2")) for f in range(2, 6)
            ]
            curl = square * np.sign(square @ np.sum(bends, axis=0))
            ways = (at("finger1-2") - at("finger1-1"), at("finger1-3") - at("finger1-2"))
            self.hand[side] = np.stack([square, along, np.cross(curl, along)])
            pad = THUMB_PAD @ self.hand[side]
            self.curls[side] = (unit(np.cross(ways[1], pad)), curl)
            self.thumb[side] = [(way, pad) for way in (*ways, ways[1])]
            self.spreads[side] = self._spreads(at, np.cross(at("finger3-1") - at("wrist"), across))

    @staticmethod
    def _spreads(at, palm):
        """What turns each finger in the plane of the palm from beside the middle finger to where it is at rest."""
        palm = unit(palm)
        ways = {}
        for finger in range(2, 6):
            way = at(f"finger{finger}-3") - at(f"finger{finger}-1")
            ways[f"finger{finger}"] = unit(way - palm * (way @ palm))
        middle = ways["finger3"]
        return {
            name: palm * np.arctan2(np.cross(middle, way) @ palm, middle @ way) for name, way in ways.items()
        }

    def pose(self, capture, moment, clip):
        """Every joint's turn in world space, by name."""
        follow = lambda name: capture.turn(name, moment)
        turns = {joint: average([follow(name) for name in followed]) for joint, followed in SPINE.items()}
        head = follow("head") * capture.head_level
        for name, share in NECK.items():
            turns[name] = Slerp([0.0, 1.0], Rotation.concatenate([turns["spine01"], head]))(share)
        for side, sign in SIDES.items():
            prefix = side.lower()
            hinge = {"L": np.array([0.0, -0.8660254, 0.5]), "R": np.array([0.0, 0.8660254, -0.5])}[side]
            out, back = np.array([sign, 0.0, 0.0]), np.array([0.0, 0.0, -1.0])
            inwards = Rotation.from_rotvec(turns["spine01"].apply(FRONT) * np.radians(-sign * clip.arms_in))
            upper, lower, hand = self.arm[side]
            upper_turn = inwards * follow(f"{prefix}humerus") * between(upper, (out, hinge))
            lower_turn = inwards * follow(f"{prefix}radius") * between(lower, (out, back))
            hand_turn = inwards * follow(f"{prefix}hand") * between(hand, (out, back))
            below = -np.degrees(np.arcsin(turns["spine01"].inv().apply(upper_turn.apply(unit(upper[0])))[1]))
            drop = np.clip((below - REST_ARM_BELOW_LEVEL) / (90.0 - REST_ARM_BELOW_LEVEL), -1.0, 1.0) * SHOULDERS_DROP
            fall = Rotation.from_rotvec(turns["spine01"].apply(FRONT) * np.radians(-sign * drop))
            turns[f"clavicle.{side}"] = fall * follow(f"{prefix}clavicle")
            opened = straighten(
                upper_turn, lower_turn, unit(upper[1]), unit(upper[0]), unit(lower[0]), ELBOWS_TOO_BENT, 8.0
            )
            bent = lower_turn.inv() * hand_turn
            spin = twist_about(bent, unit(lower[0]))
            self.set_arm(turns, side, upper_turn, opened, opened * part(bent * spin.inv(), WRIST_SWING_KEPT) * spin, clip.hands)
            names = [capture.names.index(f"{prefix}{name}") for name in ("femur", "tibia", "foot")]
            thigh, shin, ankle = capture.rest_places[names]
            side_ways = np.array([1.0, 0.0, 0.0])
            own_thigh, own_shin, own_foot = self.leg[side]
            thigh_turn = follow(f"{prefix}femur") * between(own_thigh, (shin - thigh, side_ways))
            along = unit(self.at(f"lowerleg01.{side}") - self.at(f"upperleg01.{side}"))
            spin = twist_about(turns["root"].inv() * thigh_turn, along)
            turns[f"upperleg01.{side}"] = thigh_turn * part(spin, -0.5)
            turns[f"upperleg02.{side}"] = thigh_turn
            shin_turn = follow(f"{prefix}tibia") * between(own_shin, (ankle - shin, side_ways))
            turns[f"lowerleg01.{side}"] = straighten(
                thigh_turn, shin_turn, side_ways, unit(own_thigh[0]), unit(own_shin[0]), KNEES_TOO_BENT, 3.0
            )
            splay = Rotation.from_euler("y", -np.arctan2(*(capture.rest_places[names[2] + 1] - ankle)[[0, 2]]))
            turns[f"foot.{side}"] = follow(f"{prefix}foot") * capture.level[side] * splay.inv() * own_foot
        return turns

    def set_arm(self, turns, side, upper, lower, hand, fingers):
        along = unit(self.arm[side][0][0])
        spin = twist_about(turns[f"clavicle.{side}"].inv() * upper, along)
        turns[f"upperarm01.{side}"] = upper * part(spin, -0.5)
        turns[f"upperarm02.{side}"] = upper
        spin = twist_about(lower.inv() * hand, unit(self.arm[side][1][0]))
        turns[f"lowerarm01.{side}"] = lower * part(spin, 0.15)
        turns[f"lowerarm02.{side}"] = lower * part(spin, HAND_TWIST_IN_FOREARM)
        turns[f"wrist.{side}"] = hand
        thumb_axis, axis = self.curls[side]
        for joint, angle in enumerate(np.cumsum(fingers["finger1"]), start=1):
            turns[f"finger1-{joint}.{side}"] = hand * Rotation.from_rotvec(thumb_axis * np.radians(angle))
        for joint, (own, goal) in enumerate(zip(self.thumb[side], fingers.get("thumb", ())), start=1):
            turns[f"finger1-{joint}.{side}"] = hand * between(own, [np.array(way) @ self.hand[side] for way in goal])
        for finger, spread in self.spreads[side].items():
            total = np.cumsum(fingers[finger])
            closed = np.clip(total[-1] / FINGERS_CLOSE_WITHIN, 0.0, 1.0) * FINGERS_CLOSE[finger]
            closing = Rotation.from_rotvec(spread * -closed)
            lean = np.radians(FINGERS_GATHER[finger] * min(total[-1] / FIST_CLOSED, 1.0))
            square, along, palmwards = self.hand[side]
            hinge = np.cos(lean) * axis - np.sin(lean) * np.sign(axis @ square) * palmwards
            for joint, angle in enumerate(total, start=1):
                turns[f"{finger}-{joint}.{side}"] = hand * Rotation.from_rotvec(hinge * np.radians(angle)) * closing

    def point_arm(self, turns, side, share, upper_way, lower_way, hand_way, little_finger_way, fingers):
        """Brings an arm `share` of the way to where its parts point the given ways, in the chest's space."""
        chest = turns["spine01"]
        upper, lower, hand = self.arm[side]
        goals = (
            chest * between(upper, (upper_way, np.cross(upper_way, lower_way))),
            chest * between(lower, (lower_way, little_finger_way)),
            chest * between(hand, (hand_way, little_finger_way)),
        )
        joints = (f"upperarm02.{side}", f"lowerarm01.{side}", f"wrist.{side}")
        mixed = [Slerp([0, 1], Rotation.concatenate([turns[name], goal]))(share) for name, goal in zip(joints, goals)]
        curled = {name: tuple(np.array(RELAXED[name]) * (1 - share) + np.array(fingers[name]) * share) for name in RELAXED}
        self.set_arm(turns, side, *mixed, curled)

    def local(self, turns):
        """The turns relative to each joint's parent; joints the capture does not drive follow their parents."""
        world, result = [], []
        for index, name in enumerate(self.names):
            parent = self.parents[index]
            above = world[parent] if parent >= 0 else Rotation.identity()
            world.append(turns.get(name, above))
            result.append((above.inv() * world[-1]).as_quat())
        return np.array(result)


def direction(right, up, front):
    return unit(np.array([right, up, front], float))


def wave(retargeter, turns, seconds, length):
    share = smooth(seconds / 0.75) * smooth((length - seconds) / 0.8)
    swing = np.sin(2 * np.pi * 1.55 * (seconds - 0.55)) * smooth((seconds - 0.5) / 0.4) * smooth((length - 0.6 - seconds) / 0.5)
    late = np.sin(2 * np.pi * 1.55 * (seconds - 0.63)) * smooth((seconds - 0.5) / 0.4) * smooth((length - 0.6 - seconds) / 0.5)
    tilt = np.radians(-14 + 17 * swing)
    hand = np.radians(-14 + 30 * late)
    retargeter.point_arm(
        turns, "R", share, direction(-0.72, -0.62 + 0.04 * swing, 0.34), direction(np.sin(tilt), np.cos(tilt), 0.28),
        direction(np.sin(hand), np.cos(hand), 0.12), direction(-np.cos(hand), np.sin(hand), 0.05), OPEN,
    )


def clap(retargeter, turns, seconds, length):
    share = smooth(seconds / 0.7) * smooth((length - seconds) / 0.8)
    apart = 0.5 - 0.5 * np.cos(2 * np.pi * 2.6 * seconds)
    for side, sign in SIDES.items():
        lean = -0.52 + 0.30 * apart
        retargeter.point_arm(
            turns, side, share, direction(sign * (0.20 + 0.10 * apart), -0.90, 0.30), direction(sign * lean, 0.36, 0.80),
            direction(sign * (lean + 0.36), 0.62, 0.72), direction(sign * -0.05, -0.72, 0.62), OPEN,
        )
    return apart, share


def nod(turns, seconds):
    amount = np.sin(2 * np.pi * 1.25 * seconds) * smooth(seconds / 0.3) * smooth((2.2 - seconds) / 0.6)
    for name, degrees in (("neck02", 3.0), ("neck03", 6.0), ("head", 11.0)):
        pitch = Rotation.from_rotvec(turns["spine01"].apply([1.0, 0.0, 0.0]) * np.radians(degrees * amount + 0.25 * degrees * abs(amount)))
        turns[name] = pitch * turns[name]


def best_cycle(capture, shortest_cycle):
    """The first and last frame of the stretch whose ends have the most alike poses and speeds."""
    shape = capture.places - capture.places[:, :1]
    speed = np.gradient(shape, axis=0) * RATE * 0.12
    look = np.concatenate([shape, speed], axis=1)
    best = None
    for first in range(1, len(look) - 1):
        for last in range(first + int(shortest_cycle * RATE), len(look) - 1):
            cost = np.sqrt(((look[first] - look[last]) ** 2).sum(axis=1).mean()) - 0.004 * (last - first) / RATE
            if best is None or cost < best[0]:
                best = (cost, first, last)
    return best[1:]


def close_loop(rotations, *tracks):
    """Spreads what is missing between the last moment and the first over the whole loop."""
    count = len(rotations) - 1
    for joint in range(rotations.shape[1]):
        missing = (Rotation.from_quat(rotations[-1, joint]).inv() * Rotation.from_quat(rotations[0, joint])).as_rotvec()
        share = np.arange(count + 1)[:, None] / count
        rotations[:, joint] = (Rotation.from_quat(rotations[:, joint]) * Rotation.from_rotvec(missing * share)).as_quat()
    for track in tracks:
        track += (track[0] - track[-1]) * (np.arange(count + 1) / count)[:, None]


def fade_into(rotations, tracks, following, following_tracks, seconds):
    """What comes before, without its last `seconds`, which are faded into the start of what follows."""
    fade = int(seconds * RATE)
    kept = len(rotations) - fade
    following, following_tracks = following.copy(), [track.copy() for track in following_tracks]
    for step in range(fade):
        share = float(smooth((step + 0.5) / fade))
        for joint in range(rotations.shape[1]):
            pair = Rotation.from_quat(np.stack([rotations[kept + step, joint], following[step, joint]]))
            following[step, joint] = Slerp([0, 1], pair)(share).as_quat()
        for track, next_track in zip(tracks, following_tracks):
            next_track[step] = track[kept + step] * (1 - share) + next_track[step] * share
    return rotations[:kept], [track[:kept] for track in tracks], following, following_tracks


def loop_takes(takes, seconds):
    """The takes one after another, each faded into the next, and the last into the first."""
    parts = [(rotations, list(tracks)) for rotations, *tracks in takes]
    for index in range(len(parts)):
        after = (index + 1) % len(parts)
        kept, kept_tracks, following, following_tracks = fade_into(*parts[index], *parts[after], seconds)
        parts[index], parts[after] = (kept, kept_tracks), (following, following_tracks)
        if len(parts) == 1:
            parts[0] = (following[: len(kept)], [track[: len(kept)] for track in following_tracks])
    whole = lambda pieces: np.concatenate([*pieces, pieces[0][:1]])
    return whole([part[0] for part in parts]), [whole([part[1][i] for part in parts]) for i in range(len(parts[0][1]))]


class Legs:
    """Stands the creator's own legs, turned like the captured ones, on the floor."""

    def __init__(self, retargeter):
        at = retargeter.at
        self.scale = at("upperleg01.L")[1] - at("foot.L")[1]
        self.hips = {side: at(f"upperleg01.{side}") - at("root") for side in SIDES}
        self.links = {
            side: [
                at(f"{below}.{side}") - at(f"{above}.{side}")
                for above, below in (("upperleg01", "lowerleg01"), ("lowerleg01", "foot"))
            ]
            for side in SIDES
        }
        self.toe = {side: at(f"toe2-1.{side}") - at(f"foot.{side}") for side in SIDES}
        self.ankle = 0.0155 - self.toe["L"][1]

    @staticmethod
    def step(turns, side, steps, moment):
        """Sets the foot down, flat or on its toes, as much as it stands."""
        foot = turns[f"foot.{side}"]
        flat, on_toes = steps.flat[moment], steps.on_toes[moment]
        foot = towards(foot, unrolled(foot), on_toes)
        foot = towards(foot, level(foot), flat)
        heel_up = np.clip(-foot.apply(FRONT)[1] / 0.12, 0.0, 1.0)
        turns[f"foot.{side}"] = foot
        for toe in range(1, 6):
            turns[f"toe{toe}-1.{side}"] = towards(foot, level(foot), on_toes * heel_up)

    def ankles(self, turns):
        """The ankles from where the hips are at rest, had the pelvis only turned."""
        places = []
        for side in SIDES:
            thigh, shin = self.links[side]
            hip = turns["root"].apply(self.hips[side]) - self.hips[side]
            places.append(hip + turns[f"upperleg02.{side}"].apply(thigh) + turns[f"lowerleg01.{side}"].apply(shin))
        return np.array(places)

    def height(self, turns, clearances, stands):
        """The height of the pelvis over where it is at rest that puts the soles at `clearances` over the floor, in leg
        lengths; feet that stand count most."""
        heights = []
        for side, ankle, clearance in zip(SIDES, self.ankles(turns), clearances):
            foot, toes = turns[f"foot.{side}"], turns[f"toe1-1.{side}"]
            sole = [foot.apply([x, -self.ankle, z])[1] for x, z in SOLE]
            tip = foot.apply(self.toe[side]) + toes.apply([0.0, -self.ankle - self.toe[side][1], TOE_LENGTH])
            lowest = ankle[1] + min(*sole, tip[1])
            heights.append(clearance * self.scale - lowest - self.scale - self.ankle)
        return np.average(heights, weights=np.asarray(stands) + SWINGING_COUNTS) / self.scale


def standing_feet(retargeter, captures, clip):
    """How the feet stand while nobody walks: each foot's turn, and the ankles from where the hips are at rest."""
    legs = Legs(retargeter)
    turns, ankles = {side: [] for side in SIDES}, []
    for capture in captures:
        for moment in range(0, len(capture.places), 6):
            pose = retargeter.pose(capture, moment, clip)
            ankles.append(legs.ankles(pose)[:, [0, 2]] / legs.scale)
            for side in SIDES:
                turns[side].append(level(pose[f"foot.{side}"]))
    return {side: Rotation.concatenate(turns[side]).mean() for side in SIDES}, np.mean(ankles, axis=0)


def apart(across, legs, stands, least):
    """What to add to the feet's places `across` the way they travel so that both stand `least` leg lengths or more from
    the middle between them."""
    hips = np.array([legs.hips[side][0] for side in SIDES]) / legs.scale
    places = np.array([np.median(across[stands[index], index]) + hips[index] for index in range(2)])
    away = (places - places.mean()) * [1.0, -1.0]
    return np.maximum(least - away, 0.0) * [1.0, -1.0]


def retarget(retargeter, capture, clip, standing):
    first, last = 0, len(capture.places) - 1
    if clip.kind == "cycle":
        first, last = best_cycle(capture, 1.9 if clip.name == "walk" else 0.6)
    if clip.seconds > 0:
        last = int(round(clip.seconds * RATE))
    moments = np.arange(first, last + 1)
    stays = clip.kind not in ("cycle", "once")
    hips = 0.5 * (capture.place("lfemur") + capture.place("rfemur"))
    travel = np.broadcast_to(0.5 * (hips[first] + hips[last]), (len(moments), 3))
    speed = 0.0
    if clip.kind == "cycle":
        travel = np.linspace(0, 1, len(moments))[:, None] * (hips[last] - hips[first]) + hips[first]
        speed = np.linalg.norm((hips[last] - hips[first])[[0, 2]]) / ((last - first) / RATE) / capture.leg
    elif stays:
        travel = np.broadcast_to(hips[moments].mean(axis=0), travel.shape)
    legs = Legs(retargeter)
    steps = [capture.steps[side] for side in SIDES]
    rotations, heights, ankles, claps = [], [], [], []
    for moment in moments:
        turns = retargeter.pose(capture, moment, clip)
        for index, side in enumerate(SIDES):
            if stays:
                turns[f"foot.{side}"] = standing[0][side]
            else:
                legs.step(turns, side, steps[index], moment)
                continue
            turns.update({f"toe{toe}-1.{side}": standing[0][side] for toe in range(1, 6)})
        seconds = (moment - first) / RATE
        if clip.kind == "wave":
            wave(retargeter, turns, seconds, clip.seconds)
        elif clip.kind == "clap":
            claps.append(clap(retargeter, turns, seconds, clip.seconds))
        elif clip.kind == "nod":
            nod(turns, seconds)
        rotations.append(retargeter.local(turns))
        clearances = [0.0 if stays else step.clearance[moment] for step in steps]
        heights.append(legs.height(turns, clearances, [1.0 if stays else step.on_toes[moment] for step in steps]))
        ankles.append(legs.ankles(turns))
    rotations, ankles, claps = np.array(rotations), np.array(ankles) / legs.scale, np.array(claps)
    pelvis = (hips[moments] - travel) / capture.leg
    pelvis[:, 1] = heights
    ankles += pelvis[:, None]
    for index, side in enumerate(SIDES):
        step = steps[index]
        ankles[:, index, 1] = 0.0 if stays else step.clearance[moments]
        if stays:
            ankles[:, index, [0, 2]] = standing[1][index]
            continue
        foot = capture.place(f"{side.lower()}foot")[moments]
        captured = (foot[:, [0, 2]] + step.shift[moments] - travel[:, [0, 2]]) / capture.leg
        for axis, column in enumerate((0, 2)):
            ankles[:, index, column] = captured[:, axis] + np.mean(ankles[:, index, column] - captured[:, axis])
    if clip.kind == "cycle":
        ankles[:, :, 0] += apart(ankles[:, :, 0], legs, [step.stands[moments] for step in steps], APART[clip.name])
    elif not stays:
        start = np.mean(standing[1], axis=0) - ankles[0][:, [0, 2]].mean(axis=0)
        ankles[:, :, [0, 2]] += start
        pelvis[:, [0, 2]] += start
    for step in range(1, len(rotations)):
        flip = (rotations[step] * rotations[step - 1]).sum(axis=1) < 0
        rotations[step][flip] *= -1
    settle = 1.6 if clip.kind == "loop" else 0.7
    rotations = gaussian_filter1d(rotations, settle, axis=0, mode="nearest")
    rotations /= np.linalg.norm(rotations, axis=-1, keepdims=True)
    pelvis = gaussian_filter1d(pelvis, 1.5 if clip.kind == "cycle" else settle, axis=0, mode="nearest")
    if clip.kind == "cycle":
        places = ankles[:, :, [0, 2]].reshape(len(ankles), 4)
        close_loop(rotations, pelvis, places)
        ankles[:, :, [0, 2]] = places.reshape(len(ankles), 2, 2)
        ankles[-1, :, 1] = ankles[0, :, 1]
    return (rotations, pelvis, ankles.reshape(len(ankles), 6)), claps, speed


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--body", type=pathlib.Path, required=True)
    parser.add_argument("--captures", type=pathlib.Path, required=True)
    parser.add_argument("--model", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args()
    body = read_arrays(options.body)
    names = bytes(body["joints"][:, 0]).decode().split("\n")
    parents = body["jointParents"][:, 0].astype(int)
    retargeter = Retargeter(names, parents, body["jointTemplate"].astype(float))
    model = mujoco.MjModel.from_xml_path(str(options.model))

    writer = ArrayWriter()
    writer.add_text("clips", [clip.name for clip in CLIPS])
    writer.add("rate", np.array([RATE], dtype=np.float32))
    driven = np.zeros(len(names), dtype=bool)
    motions = []
    with h5py.File(options.captures, "r") as file:
        standing = standing_feet(retargeter, [Capture(file, model, take) for take in STANDING], CLIPS[0])
        for clip in CLIPS:
            parts = [retarget(retargeter, Capture(file, model, take), clip, standing) for take in clip.takes]
            (rotations, pelvis, ankles), claps, speed = parts[0]
            if clip.kind == "loop":
                rotations, (pelvis, ankles) = loop_takes([part[0] for part in parts], 1.6)
            motions.append((clip.name, rotations, pelvis, ankles, claps, speed))
            driven |= np.abs(rotations[..., :3]).max(axis=(0, 2)) > 1e-4
            seam = 2 * np.degrees(np.arccos(np.clip(np.abs((rotations[0] * rotations[-1]).sum(axis=1)), 0, 1))).max()
            print(f"{clip.name}: {len(rotations)} frames, loop seam {seam:.1f} degrees, {speed:.2f} leg lengths a second")
    used = np.nonzero(driven)[0]
    writer.add("joints", used.astype(np.uint16))
    for name, rotations, pelvis, ankles, claps, speed in motions:
        writer.add(f"{name}Turns", np.round(rotations[:, used].reshape(len(rotations), -1) * 32767).astype(np.int16), 1 / 32767)
        writer.add(f"{name}Pelvis", pelvis.astype(np.float32))
        writer.add(f"{name}Ankles", ankles.astype(np.float32))
        writer.add(f"{name}Speed", np.array([speed], dtype=np.float32))
        if len(claps):
            writer.add(f"{name}Palms", claps.astype(np.float32))
    writer.write(options.out / "motion.mdca")


if __name__ == "__main__":
    main()
