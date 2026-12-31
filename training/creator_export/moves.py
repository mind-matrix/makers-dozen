"""Poses the creator's rig by hand: where the palms go, how the spine turns and where the eyes look.

A move is a list of key poses. The arms are worked out from where the palms are, so that an item, whose grips tell where
the palms go, moves along its own path and the arms follow it as a person's would.
"""

from dataclasses import dataclass, field

import numpy as np
from accessory_body import Adult
from clearance import Clearance
from container import read_arrays
from export_motion import HAND_TWIST_IN_FOREARM, SIDES, Hand, Retargeter, hand_poses, skin_of
from kit_body import KitBody, unit
from limits import JointLimits
from neck import NECK, set_neck
from posing import Limbs
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter1d, maximum_filter1d
from scipy.spatial.transform import Rotation, Slerp
from steps import RATE
from turning import between, part, shares, twist_about, twists_about

SPINE = {"spine05": 0.10, "spine04": 0.32, "spine03": 0.52, "spine02": 0.72, "spine01": 1.0}
"""How much of the turn of the chest each joint of the spine has made."""
ARM_JOINTS = ("clavicle", "shoulder", "upperarm", "lowerarm", "wrist", "finger", "metacarpal")
SWIVELS = np.radians(np.arange(-100.0, 101.0, 10.0))
"""The turns of an elbow about the line from shoulder to wrist that are tried, from where it hangs."""
ELBOW_HANGS = np.array([0.42, -1.0, -0.30])
"""Which way the left elbow points when nothing else asks for more, in the space of the chest."""
WRIST_BENDS, FOREARM_TWISTS, ELBOW_LIFTS = 32.0, 48.0, 55.0
"""The degrees by which a wrist bends, a forearm twists and an elbow lifts for which each is as unlikely."""
STEP = 7.0
"""The degrees an elbow swivels in a frame that are as unlikely."""
SHOULDER_REACHES = 16.0
"""How far a shoulder comes along with a hand that is far out, in degrees."""
SETTLED = 2.0
"""The degrees between an elbow and where a move wants it that are as unlikely."""
BEYOND = 5.0
"""The degrees by which a joint goes beyond a person's range that are as unlikely."""
CLOTHES = 0.008
"""How far an arm stays away from the skin of the body, in metres, so that there is room for clothes."""
INSIDE = 0.008
"""How far an arm is inside of the body, in metres, that is as unlikely."""
LONGEST = 0.995


@dataclass(frozen=True)
class Frame:
    """A place and a rotation."""

    place: np.ndarray
    turn: Rotation

    def __matmul__(self, other):
        return Frame(self.place + self.turn.apply(other.place), self.turn * other.turn)

    def undone(self):
        return Frame(-self.turn.inv().apply(self.place), self.turn.inv())


def facing(place, out, up):
    """The frame at `place` whose +Z is `out` and whose +Y is as good as `up`."""
    out = unit(np.array(out, dtype=float))
    up = np.array(up, dtype=float)
    up = unit(up - out * (up @ out))
    return Frame(np.array(place, dtype=float), Rotation.from_matrix(np.stack([np.cross(up, out), up, out], axis=1)))


def gently(turns, frames=1.6):
    """`turns` without corners, from the same first to the same last. The more `frames`, the rounder."""
    rows = turns.as_quat()
    rows[1:] *= np.cumprod(np.where((rows[1:] * rows[:-1]).sum(axis=1) < 0, -1.0, 1.0))[:, None]
    ends = np.concatenate([np.repeat(rows[:1], 8, axis=0), rows, np.repeat(rows[-1:], 8, axis=0)])
    return Rotation.from_quat(gaussian_filter1d(ends, frames, axis=0)[8:-8])


def between_frames(rows, at):
    """`rows`, one for each frame, at the frames `at` and between them."""
    low = np.minimum(at.astype(int), len(rows) - 2)
    share = (at - low).reshape(-1, *[1] * (rows.ndim - 1))
    return rows[low] * (1.0 - share) + rows[low + 1] * share


def unhurried(places, fastest):
    """When each frame is due so that none of the `places`, by frame, goes faster than about `fastest`."""
    speeds = np.linalg.norm(np.diff(places, axis=0), axis=2).max(axis=1) * RATE
    slower = gaussian_filter1d(maximum_filter1d(np.maximum(speeds / fastest, 1.0), 5), 2.0, mode="nearest")
    return np.concatenate([[0.0], np.cumsum(slower)]) / RATE


class Track:
    """Values that go from key to key, and rest at both ends and where they turn back."""

    def __init__(self, keys):
        times, values = zip(*sorted(keys.items()))
        self.times, values = np.array(times, dtype=float), np.array(values, dtype=float)
        still = np.concatenate([values[:1], values, values[-1:]])
        self.ways = PchipInterpolator([times[0] - 1.0, *times, times[-1] + 1.0], still)

    def __call__(self, time):
        return self.ways(np.clip(time, self.times[0], self.times[-1]))


class Path:
    """A frame that goes from key to key."""

    def __init__(self, keys):
        rows = {time: np.concatenate([key.place, *key.turn.as_matrix().T[1:]]) for time, key in keys.items()}
        self.track = Track(rows)

    def __call__(self, time):
        row = self.track(time)
        return facing(row[:3], row[6:], row[3:6])


@dataclass
class Move:
    """A clip in the making. The palms are paths by side; `arms` is how much of the way from hanging down to its path
    each arm is; the chest is yawed, pitched and leant, and the head looks, in degrees."""

    name: str
    seconds: float
    palms: dict = field(default_factory=dict)
    arms: dict = field(default_factory=dict)
    chest: Track = field(default_factory=lambda: Track({0.0: (0.0, 0.0, 0.0)}))
    look: Track = field(default_factory=lambda: Track({0.0: (0.0, 0.0, 0.0)}))
    root: Track = field(default_factory=lambda: Track({0.0: (0.0, 0.0, 0.0, 0.0)}))
    """How far the pelvis is from where it stands, in metres, and how far it is pitched."""
    events: str = ""
    loops: bool = False
    part: str = "upper body"
    fingers: dict = field(default_factory=dict)
    shoulders: dict = field(default_factory=dict)
    """How far a shoulder is raised and brought ahead, in degrees, by side; without one it follows the arm."""
    swings: dict = field(default_factory=dict)
    """The times, by side, between which an arm goes from bend to bend of its joints and not along its path."""
    elbows: dict = field(default_factory=dict)
    """By side, the degrees an elbow has swivelled from where it hangs at some times, so that clips that follow one
    another meet in one pose; a clip that loops keeps the one at 0."""
    fastest: float = 2.6
    """The speed of a hand, in metres a second, at which the clip takes more time than its keys tell."""


class Item:
    """The grips and resting places of an item as `creator_kit.py item` writes them."""

    def __init__(self, path):
        arrays = read_arrays(path)
        words = lambda name: bytes(arrays[name].ravel()).decode().strip("\0").split("\n") if name in arrays else []
        frames = lambda name: [
            Frame(place.astype(float), Rotation.from_quat(turn))
            for place, turn in zip(arrays[f"{name}Places"], arrays[f"{name}Turns"])
        ]
        self.grips = {
            word.split("\t")[0]: frame for word, frame in zip(words("grips"), frames("grip") if words("grips") else [])
        }
        self.rests = dict(zip(words("rests"), frames("rest") if words("rests") else []))


class WornItem:
    """The grips and resting places of an accessory that hands take off, as `export_accessories.py` writes them, for the
    template body."""

    def __init__(self, folder, name, point, variant=""):
        arrays, body = read_arrays(folder / "accessories" / f"{name}.mdca"), read_arrays(folder / "body.mdca")
        holds, prefix = read_arrays(folder / "holds.mdca"), f"{variant}/" if variant else ""
        adult, kit = Adult(body), KitBody(folder)
        words = lambda which: bytes(arrays[prefix + which].ravel()).decode().strip("\0").split("\n")
        core = arrays[f"{prefix}pivots"][int(arrays[f"{prefix}core"].ravel()[0])].astype(float)
        frame = arrays[f"{prefix}coreFrame"].ravel()
        self.worn = Frame(core + frame[:3], Rotation.from_quat(frame[3:]))
        """Where it is on the average adult at rest."""
        spine = lambda rest: np.linalg.norm(rest("head") - rest("root"))
        self.scale = spine(lambda joint: kit.rest[kit.names.index(joint)]) / spine(adult.joint)
        index = bytes(holds["points"].ravel()).decode().strip("\0").split("\n").index(point)
        place = holds["pointShares"][index].astype(float) @ adult.points[holds["pointSkin"][index].astype(int)]
        lies = self.worn.undone() @ Frame(place, Rotation.from_quat(holds["pointAxes"][index]))
        self.grips = {
            word.split("\t")[0]: frame for word, frame in zip(words("grips"), self._frames(arrays, prefix, "grip"))
        }
        self.rests = {point: self._sized(lies)}
        if f"{prefix}rests" in arrays:
            self.rests |= zip(words("rests"), self._frames(arrays, prefix, "rest"))

    def _sized(self, frame):
        return Frame(frame.place * self.scale, frame.turn)

    def _frames(self, arrays, prefix, kind):
        rows = zip(arrays[f"{prefix}{kind}Places"], arrays[f"{prefix}{kind}Turns"])
        return [self._sized(Frame(place.astype(float), Rotation.from_quat(turn))) for place, turn in rows]


class Poser:
    """The template body, posed from how it stands in the clip `idle`."""

    def __init__(self, folder):
        self.kit = KitBody(folder)
        body, motion = read_arrays(folder / "body.mdca"), read_arrays(folder / "motion.mdca")
        self.names, self.parents, self.rest = list(self.kit.names), self.kit.parents, self.kit.rest
        self.limits = JointLimits(self.names, self.rest)
        hands = hand_poses(Hand(self.limits, self.names, *skin_of(body)))
        self.retargeter = Retargeter(self.names, self.parents, self.rest, self.limits, hands)
        self.muscles = bytes(body["muscles"].ravel()).decode().strip("\0").split("\n")
        self.leg = self.rest[self.at("upperleg01.L"), 1] - self.rest[self.at("foot.L"), 1]
        self.pelvis, self.ankles = motion["idlePelvis"][0].astype(float), motion["idleAnkles"][0].astype(float)
        local = np.tile([0.0, 0.0, 0.0, 1.0], (len(self.names), 1))
        local[motion["joints"].ravel()] = motion["idleTurns"][0].reshape(-1, 4)
        whole = self.world(Rotation.from_quat(local / np.linalg.norm(local, axis=1, keepdims=True)))
        driven = {*motion["joints"].ravel(), *(self.at(name) for name in ("root", *SPINE, *NECK))}
        self.standing = {self.names[joint]: whole[self.names[joint]] for joint in driven}
        self._read_points(read_arrays(folder / "holds.mdca"))
        self.clearance, self.last_body = Clearance(self.kit), (None, None)

    def at(self, name):
        return self.names.index(name)

    def _read_points(self, holds):
        self.points = {}
        for index, name in enumerate(bytes(holds["points"].ravel()).decode().strip("\0").split("\n")):
            place = holds["pointShares"][index].astype(float) @ self.kit.cage[holds["pointSkin"][index].astype(int)]
            joint = int(holds["pointJoints"][index, 0])
            turn = Rotation.from_quat(holds["pointAxes"][index])
            self.points[name] = joint, Frame(place - self.rest[joint], turn)

    def world(self, local):
        turns = {}
        for index, name in enumerate(self.names):
            parent = self.parents[index]
            turns[name] = turns[self.names[parent]] * local[index] if parent >= 0 else local[index]
        return turns

    def place_of(self, turns, pelvis, name):
        """Where the joint `name` is when the first joint is at `pelvis`."""
        index, place, carried = self.at(name), np.zeros(3), np.zeros(3)
        while self.parents[index] >= 0:
            parent = self.parents[index]
            carried = carried + self.rest[index] - self.rest[parent]
            if self.names[parent] in turns:
                place, carried = place + turns[self.names[parent]].apply(carried), np.zeros(3)
            index = parent
        return place + pelvis

    def stand(self, chest=(0.0, 0.0, 0.0), look=(0.0, 0.0, 0.0), root=(0.0, 0.0, 0.0, 0.0)):
        """The turns of the trunk and head, and where the first joint is."""
        turns = dict(self.standing)
        pitched = Rotation.from_euler("x", root[3], degrees=True)
        yaw, pitch, lean = chest
        whole = Rotation.from_euler("YXZ", [yaw, pitch, lean], degrees=True)
        turns["root"] = pitched * turns["root"]
        for name, share in SPINE.items():
            turns[name] = pitched * part(whole, share) * self.standing[name]
        head = Rotation.from_euler("YXZ", look, degrees=True) * self.standing["head"]
        set_neck(turns, head)
        for side in SIDES:
            turns.update(self.hung_arm(side, turns))
        return turns, self.rest[0] + self.pelvis * self.leg + np.array(root[:3])

    @staticmethod
    def shrugged(side, chest, raised, ahead):
        """The turn of a shoulder that is raised and brought ahead by so many degrees, on a `chest` turned so."""
        ways = np.radians([0.0, -SIDES[side] * ahead, SIDES[side] * raised])
        return chest * Rotation.from_rotvec(ways)

    def on_point(self, name, turns, pelvis):
        """The frame of an attachment point of the posed body."""
        joint, frame = self.points[name]
        joint = self.names[joint]
        return Frame(self.place_of(turns, pelvis, joint), turns[joint]) @ frame

    def resting(self, item, point, chest=(0.0, 0.0, 0.0), shoulders=None):
        """Where `item` is when it lies at `point`, with each of the `shoulders` raised and ahead as `Move` says."""
        turns, pelvis = self.stand(chest)
        for side, (raised, ahead) in (shoulders or {}).items():
            turns[f"clavicle.{side}"] = self.shrugged(side, turns["spine01"], raised, ahead)
        return self.on_point(point, turns, pelvis) @ item.rests[point].undone()

    def hanging(self, side, turns, pelvis):
        """The palm of an arm that hangs down as the character stands."""
        arm = self.hung_arm(side, turns)
        word = {"L": "left", "R": "right"}[side]
        return self.on_point(f"{word}-palm", turns | arm, pelvis)

    def hung_arm(self, side, turns):
        """The turns of an arm that hangs down from the chest."""
        carried = turns["spine01"] * self.standing["spine01"].inv()
        return {
            name: carried * turn
            for name, turn in self.standing.items()
            if name.startswith(ARM_JOINTS) and name.endswith(f".{side}")
        }

    def _elbows(self, side, turns, shoulder, wrist, hand):
        """How unlikely each swivel of the elbow is, and the turns of the upper arm and forearm of each."""
        upper, lower, _ = self.retargeter.arm[side]
        long, short = np.linalg.norm(upper[0]), np.linalg.norm(lower[0])
        way = wrist - shoulder
        distance = np.clip(np.linalg.norm(way), abs(long - short) * 1.05, (long + short) * LONGEST)
        way = unit(way)
        hangs = turns["spine01"].apply(ELBOW_HANGS * [SIDES[side], 1.0, 1.0])
        down = unit(hangs - way * (hangs @ way))
        along = (distance**2 + long**2 - short**2) / (2.0 * distance)
        aside = np.sqrt(max(long**2 - along**2, 1e-8))
        found = []
        for swivel in SWIVELS:
            out = Rotation.from_rotvec(way * swivel).apply(down)
            elbow = way * along + out * aside
            axis = np.cross(elbow, way)
            upper_turn = between((upper[0], upper[1]), (elbow, axis))
            lower_turn = between((lower[0], upper[1]), (way * distance - elbow, axis))
            bent = lower_turn.inv() * hand
            twist = twist_about(bent, unit(lower[0]))
            cost = (
                (np.degrees((bent * twist.inv()).magnitude()) / WRIST_BENDS) ** 2
                + (np.degrees(twist.magnitude()) / FOREARM_TWISTS) ** 2
                + (np.degrees(swivel) / ELBOW_LIFTS) ** 2
            )
            found.append((cost, upper_turn, lower_turn))
        return found

    def _shoulder(self, side, turns, pelvis, wrist, shrug=None):
        """The turn of a shoulder, by `shrug` or for a hand whose wrist is at `wrist`, and where its arm begins."""
        chest = turns["spine01"]
        base = self.place_of(turns, pelvis, f"clavicle.{side}")
        arm = self.rest[self.at(f"upperarm01.{side}")] - self.rest[self.at(f"clavicle.{side}")]
        length = sum(np.linalg.norm(self.retargeter.arm[side][index][0]) for index in (0, 1))
        turn = chest if shrug is None else self.shrugged(side, chest, *shrug)
        for _ in range(3 if shrug is None else 0):
            start = base + turn.apply(arm)
            way = wrist - start
            upper = between((self.retargeter.arm[side][0][0], [0, 0, 1.0]), (way, chest.apply([0.02, 0.03, 1.0])))
            dropped = self.retargeter.dropped_shoulder(turns, side, upper)
            far = np.clip((np.linalg.norm(way) / length - 0.80) / 0.25, 0.0, 1.0)
            ahead = np.clip(chest.inv().apply(unit(way))[2], -0.6, 1.0)
            turn = (
                Rotation.from_rotvec(chest.apply([0.0, -SIDES[side], 0.0]) * np.radians(SHOULDER_REACHES * far * ahead))
                * dropped
            )
        return turn, base + turn.apply(arm)

    def arm(self, side, path, stood, times, shrugs=None, elbows=None):
        """The turns of an arm for every frame, whose palm goes along `path`, with its shoulder as `shrugs` says and
        its elbow swivelled by the degrees that `elbows` tells for some of the times."""
        word = {"L": "left", "R": "right"}[side]
        on_wrist = self.points[f"{word}-palm"][1].undone()
        costs, choices, shoulders = [], [], []
        for (turns, pelvis), time in zip(stood, times):
            wrist = path(time) @ on_wrist
            shoulder, start = self._shoulder(side, turns, pelvis, wrist.place, shrugs(time) if shrugs else None)
            found = self._elbows(side, turns, start, wrist.place, wrist.turn)
            costs.append([cost for cost, _, _ in found])
            choices.append(found)
            shoulders.append((shoulder, wrist.turn, start))
        costs = np.array(costs)
        for time, degrees in (elbows or {}).items():
            costs[np.abs(times - time).argmin()] += ((np.degrees(SWIVELS) - degrees) / SETTLED) ** 2
        swivels = self._smoothest(
            costs + self._beyond(side, stood, choices, shoulders) + self._inside(side, stood, choices, shoulders)
        )
        arms = []
        for found, (shoulder, hand, _), swivel in zip(choices, shoulders, swivels):
            low = min(int(swivel), len(SWIVELS) - 2)
            mixed = [
                Slerp([0.0, 1.0], Rotation.concatenate([found[low][which], found[low + 1][which]]))(swivel - low)
                for which in (1, 2)
            ]
            arms.append((*mixed, hand, shoulder))
        return arms

    def _beyond(self, side, stood, choices, shoulders):
        """How unlikely each swivel of the elbow in each frame is by how far it takes the arm beyond its range."""
        many = len(SWIVELS)
        repeated = lambda turns: Rotation.from_quat(np.repeat([turn.as_quat() for turn in turns], many, axis=0))
        flat = lambda which: Rotation.from_quat([found[which].as_quat() for frame in choices for found in frame])
        chest = repeated([turns["spine01"] for turns, _ in stood])
        shoulder, hand = (repeated([row[which] for row in shoulders]) for which in (0, 1))
        upper, lower = flat(1), flat(2)
        long, short = (unit(self.retargeter.arm[side][which][0]) for which in (0, 1))
        half = upper * shares(twists_about(shoulder.inv() * upper, long), -0.5)
        rolled = twists_about(lower.inv() * hand, short)
        near, far = lower * shares(rolled, 0.15), lower * shares(rolled, HAND_TWIST_IN_FOREARM)
        chain = {
            "clavicle": chest.inv() * shoulder,
            "upperarm01": shoulder.inv() * half,
            "upperarm02": half.inv() * upper,
            "lowerarm01": upper.inv() * near,
            "lowerarm02": near.inv() * far,
            "wrist": far.inv() * hand,
        }
        cost = np.zeros(len(upper))
        for name, turns in chain.items():
            joint = self.at(f"{name}.{side}")
            if joint in self.limits.joints:
                index = self.limits.joints.index(joint)
                ways = self.limits.ways(index, turns)
                over = ways - np.clip(ways, self.limits.least[index], self.limits.most[index])
                cost += (np.degrees(np.abs(over).max(axis=1)) / BEYOND) ** 2
        return cost.reshape(-1, many)

    def _inside(self, side, stood, choices, shoulders):
        """How unlikely each swivel of the elbow in each frame is by how far it takes the arm into the body."""
        upper, lower = (self.retargeter.arm[side][which][0] for which in (0, 1))
        costs = []
        for (turns, pelvis), found, (_, _, start) in zip(stood, choices, shoulders):
            elbows = start + np.array([turn.apply(upper) for _, turn, _ in found])
            wrists = elbows + np.array([turn.apply(lower) for _, _, turn in found])
            deepest = np.zeros(len(found))
            for ends, girths, first in zip(((start, elbows), (elbows, wrists)), self.clearance.girths, (0.5, 0.0)):
                for share, girth in zip(np.linspace(0.0, 1.0, len(girths)), girths):
                    if share >= first:
                        heights = self._body(turns, pelvis).heights(ends[0] + (ends[1] - ends[0]) * share)
                        deepest = np.maximum(deepest, girth + CLOTHES - heights)
            costs.append((deepest / INSIDE) ** 2)
        return np.array(costs)

    def _body(self, turns, pelvis):
        """The skin of the body without its arms as it stands with `turns`."""
        if self.last_body[0] is not turns:
            whole, places = [], []
            for index, name in enumerate(self.names):
                parent = self.parents[index]
                whole.append(turns.get(name, whole[parent] if parent >= 0 else Rotation.identity()))
                way = self.rest[index] - self.rest[parent]
                places.append(places[parent] + whole[parent].apply(way) if parent >= 0 else np.array(pelvis))
            self.last_body = turns, self.clearance.body(Rotation.concatenate(whole), np.array(places))
        return self.last_body[1]

    @staticmethod
    def _smoothest(costs):
        """The index into `SWIVELS` for every frame that is likely and never jumps."""
        degrees = np.degrees(SWIVELS)
        change = ((degrees[:, None] - degrees[None]) / STEP) ** 2
        total, before = costs[0], []
        for cost in costs[1:]:
            ways = total[:, None] + change
            before.append(ways.argmin(axis=0))
            total = ways.min(axis=0) + cost
        chosen = [int(total.argmin())]
        for back in reversed(before):
            chosen.append(int(back[chosen[-1]]))
        return np.clip(
            gaussian_filter1d(np.array(chosen[::-1], dtype=float), 2.0, mode="nearest"), 0, len(SWIVELS) - 1.001
        )

    def play(self, move):
        """Every joint's quaternion relative to its parent, where the pelvis is and where the ankles are, for every
        frame of `move`, and when in the clip each time of its keys is."""
        frames = int(round(move.seconds * RATE)) + 1
        times = np.arange(frames) / RATE
        stood = [self.stand(move.chest(time), move.look(time), move.root(time)) for time in times]
        for side in SIDES:
            elbows = move.elbows.get(side, {})
            if move.loops and elbows:
                elbows = dict.fromkeys(times, elbows[0.0])
            goals = (
                self.arm(side, move.palms[side], stood, times, move.shoulders.get(side), elbows)
                if side in move.palms
                else None
            )
            relaxed = self.retargeter.hands["relaxed"]
            held = self.retargeter.hands[move.fingers.get(side, "relaxed")]
            for frame, (turns, _) in enumerate(stood):
                turns.update(self.hung_arm(side, turns))
                if goals is None:
                    continue
                share = float(np.clip(move.arms[side](times[frame]), 0.0, 1.0)) if side in move.arms else 1.0
                curled = {name: relaxed[name] + (held[name] - relaxed[name]) * share for name in relaxed}
                goal = dict(turns)
                self.retargeter.set_arm(goal, side, *goals[frame][:3], curled, goals[frame][3])
                self._mix_arm(side, turns, goal, share)
            if side in move.swings:
                self._swing_arm(side, stood, move.swings[side])
        rotations, pelvis = [], []
        wrists = np.array([[self.place_of(turns, place, f"wrist.{side}") for side in SIDES] for turns, place in stood])
        for turns, place in stood:
            local = self.retargeter.local(turns)
            if move.part == "body":
                local = self._stand_on_feet(local, place)
            rotations.append(local)
            pelvis.append((place - self.rest[0]) / self.leg)
        rotations = np.array(rotations)
        flips = np.cumprod(np.where((rotations[1:] * rotations[:-1]).sum(axis=2) < 0, -1.0, 1.0), axis=0)
        rotations[1:] *= flips[..., None]
        pelvis, clock = np.array(pelvis), times
        if not move.loops:
            clock = unhurried(wrists, move.fastest)
            at = np.interp(np.arange(int(round(clock[-1] * RATE)) + 1) / RATE, clock, times) * RATE
            rotations, pelvis = between_frames(rotations, at), between_frames(pelvis, at)
            for joint in [self.at(name) for side in SIDES for name in self.arm_joints(side)]:
                rotations[:, joint] = gently(Rotation.from_quat(rotations[:, joint])).as_quat()
            rotations /= np.linalg.norm(rotations, axis=2, keepdims=True)
        ankles = np.tile(self.ankles.ravel(), (len(rotations), 1))
        return rotations, pelvis, ankles, lambda time: float(np.interp(time, times, clock))

    def _mix_arm(self, side, turns, goal, share):
        """Brings every joint of an arm of `turns` a `share` of the way to how it is bent in `goal`."""
        hung = dict(turns)
        for name in self.arm_joints(side):
            above = self.names[self.parents[self.at(name)]]
            for whole in (hung, goal):
                whole.setdefault(name, whole[above])
            bent = Rotation.concatenate([whole[above].inv() * whole[name] for whole in (hung, goal)])
            turns[name] = turns[above] * Slerp([0.0, 1.0], bent)(share)

    def _swing_arm(self, side, stood, times):
        """Brings an arm from how it is bent at one of the `times` to how it is bent at the next, without a stop."""
        keys = np.round(np.array(times) * RATE).astype(int)
        frames = np.arange(keys[0], keys[-1] + 1)
        share = (frames - keys[0]) / (keys[-1] - keys[0])
        eased = keys[0] + (keys[-1] - keys[0]) * share * share * (3.0 - 2.0 * share)
        bent = {}
        for name in self.arm_joints(side):
            above = self.names[self.parents[self.at(name)]]
            at_keys = Rotation.concatenate([stood[key][0][above].inv() * stood[key][0][name] for key in keys])
            bent[name] = above, gently(Slerp(keys, at_keys)(eased))
        for name, (above, turns) in bent.items():
            for frame, turn in zip(frames, turns):
                stood[frame][0][name] = stood[frame][0][above] * turn

    def arm_joints(self, side):
        """The names of the joints of the arm on `side`, down to the hand."""
        return [name for name in self.names if name.startswith(ARM_JOINTS) and name.endswith(f".{side}")]

    def _stand_on_feet(self, local, place):
        """`local` with the legs bent so that the feet stay where they stand."""
        limbs = Limbs(self.rest, self.parents, Rotation.from_quat(local).as_matrix(), place)
        for side, ankle in zip("LR", self.ankles.reshape(2, 3)):
            hip, knee, foot = (self.at(f"{name}.{side}") for name in ("upperleg01", "lowerleg01", "foot"))
            limbs.turn(foot, self.standing[f"foot.{side}"].as_matrix())
            goal = [self.rest[hip, 0], self.rest[foot, 1], self.rest[hip, 2]] + ankle * self.leg
            limbs.reach(hip, knee, foot, goal)
        return Rotation.from_matrix(limbs.local).as_quat()
