"""Retargets animation clips onto the creator's rig and writes them as `motion.mdca`.

    python export_motion.py --body ../../data/creator/body.mdca --clips <folder of convert_clips.mjs output> \
        --out ../../data/creator

A clip becomes, for every frame, each joint's rotation relative to its parent, from a rest pose in which every joint is
unturned; the pelvis's place; and where the ankles are. Lengths are in units of the source's hip height, so a body of
any size keeps its feet where the clip puts them.
"""

import argparse
import json
import pathlib

import numpy as np
from scipy.spatial.transform import Rotation, Slerp

from container import ArrayWriter, read_arrays

RATE = 30
CLIPS = (
    ("idle", "adventurer", "Idle_Neutral", True),
    ("walk", "adventurer", "Walk", True),
    ("run", "adventurer", "Run", True),
    ("wave", "adventurer", "Wave", True),
    ("clap", "worker", "Man_Clapping", True),
    ("jump", "worker", "Man_Jump", True),
    ("kick", "adventurer", "Kick_Right", True),
    ("punch", "adventurer", "Punch_Right", True),
    ("nod", "astronaut", "Yes", True),
)
SPINE = {
    "root": ("Hips",),
    "spine05": ("Hips",),
    "spine04": ("Hips", "Abdomen"),
    "spine03": ("Abdomen",),
    "spine02": ("Torso",),
    "spine01": ("Chest", "Torso"),
    "neck01": ("Chest", "Neck"),
    "neck02": ("Neck",),
    "neck03": ("Neck",),
    "head": ("Head",),
}
FINGERS = {"finger1": "Thumb", "finger2": "Index", "finger3": "Middle", "finger4": "Ring", "finger5": "Pinky"}
HANDS = ("Wrist", "Palm", "Middle1")
HAND_TWIST_IN_FOREARM = 0.6
Z_UP = np.array([[1.0, 0, 0, 0], [0, 0, 1.0, 0], [0, -1.0, 0, 0], [0, 0, 0, 1.0]])


def unit(vector):
    return vector / np.linalg.norm(vector)


def frame(along, across):
    """The rotation whose columns are `along`, `across` made perpendicular to it, and their cross product."""
    along = unit(along)
    across = unit(across - along * (across @ along))
    return np.stack([along, across, np.cross(along, across)], axis=1)


class Source:
    """A sampled source rig: node world matrices at rest and over a clip."""

    def __init__(self, path):
        data = json.loads(path.read_text())
        self.nodes, self.clips = data["nodes"], data["clips"]
        self.index = {node["name"]: index for index, node in enumerate(self.nodes)}
        self.rest = self._bind_pose(data)

    def _bind_pose(self, data):
        """The nodes' matrices in the pose the mesh was bound in, stood where the idle clip stands. The bind matrices
        are Z up, and scaled and moved by the mesh's quantization."""
        idle = self.world(next(clip for clip in self.clips if "Idle" in clip["name"]), 0.0)
        rest = [matrix.copy() for matrix in idle]
        for joint, inverse in zip(data["joints"], data["ibm"]):
            bound = np.linalg.inv(np.array(inverse, float).reshape(4, 4).T)
            rest[joint] = Z_UP @ bound
        hips = [self.find("UpperLeg.L"), self.find("UpperLeg.R")]
        feet = [self.find("Foot.L"), self.find("Foot.R")]
        span = lambda world: np.linalg.norm(world[hips[0]][:3, 3] - world[self.find("LowerLeg.L")][:3, 3])
        scale = span(idle) / span(rest)
        middle = lambda world, nodes: np.mean([world[node][:3, 3] for node in nodes], axis=0)
        for joint in data["joints"]:
            rest[joint][:3, :] *= scale
        shift = middle(idle, hips) - middle(rest, hips)
        shift[1] = (middle(idle, feet) - middle(rest, feet))[1]
        for joint in data["joints"]:
            rest[joint][:3, 3] += shift
        return rest

    def find(self, *names):
        for name in names:
            for candidate in (name, name.replace(".", ""), name.replace(".", "_")):
                if candidate in self.index:
                    return self.index[candidate]
        return None

    def world(self, clip, time):
        local = [[np.array(node["t"], float), np.array(node["r"], float), np.array(node["s"], float)] for node in self.nodes]
        for channel in clip["channels"] if clip else []:
            slot = {"translation": 0, "rotation": 1, "scale": 2}.get(channel["path"])
            if slot is not None:
                local[channel["node"]][slot] = self._sample(channel, time)
        matrices = [None] * len(self.nodes)

        def resolve(index):
            if matrices[index] is None:
                place, turn, scale = local[index]
                matrix = np.eye(4)
                matrix[:3, :3] = Rotation.from_quat(turn).as_matrix() * scale
                matrix[:3, 3] = place
                parent = self.nodes[index]["parent"]
                matrices[index] = matrix if parent < 0 else resolve(parent) @ matrix
            return matrices[index]

        return [resolve(index) for index in range(len(self.nodes))]

    @staticmethod
    def _sample(channel, time):
        times, values = np.array(channel["times"], float), np.array(channel["values"], float)
        if len(times) == 1 or time <= times[0]:
            return values[0]
        if time >= times[-1]:
            return values[-1]
        after = int(np.searchsorted(times, time, side="right"))
        blend = (time - times[after - 1]) / (times[after] - times[after - 1])
        if channel["path"] == "rotation":
            return Slerp([0.0, 1.0], Rotation.from_quat(values[after - 1 : after + 1]))(blend).as_quat()
        return values[after - 1] * (1 - blend) + values[after] * blend

    def place(self, world, index):
        return world[index][:3, 3]

    def turn(self, world, index):
        """How far `index` has turned from rest, in world space."""
        now, rest = world[index][:3, :3], self.rest[index][:3, :3]
        clean = lambda matrix: Rotation.from_matrix(matrix / np.linalg.norm(matrix, axis=0))
        return clean(now) * clean(rest).inv()


def average(turns):
    return turns[0] if len(turns) == 1 else Slerp([0.0, 1.0], Rotation.concatenate(turns))(0.5)


def twist_about(turn, axis):
    x, y, z, w = turn.as_quat()
    along = np.array([x, y, z]) @ axis
    length = np.hypot(along, w)
    return Rotation.identity() if length < 1e-6 else Rotation.from_quat([*(axis * along / length), w / length])


def part(turn, share):
    return Rotation.from_rotvec(turn.as_rotvec() * share)


class Retargeter:
    """Turns of the creator's joints that follow a source rig."""

    def __init__(self, names, parents, places, source):
        self.names, self.parents = names, parents
        self.at = lambda name: places[names.index(name)]
        self.source = source
        self.align = {}
        rest = lambda *candidates: source.place(source.rest, source.find(*candidates))
        self.rest = rest
        for side, sign in (("L", 1.0), ("R", -1.0)):
            at = lambda name: self.at(f"{name}.{side}")
            has_fingers = source.find(f"Middle1.{side}") is not None
            wrist = rest(*(f"{name}.{side}" for name in HANDS))
            upper, lower = rest(f"UpperArm.{side}"), rest(f"LowerArm.{side}")
            hinge = np.array([0.0, -sign, 0.0])
            own_hinge = np.cross(at("lowerarm01") - at("upperarm01"), at("wrist") - at("lowerarm01"))
            self.align[f"upper.{side}"] = frame(lower - upper, hinge) @ frame(
                at("lowerarm01") - at("upperarm01"), own_hinge
            ).T
            across = at("finger5-1") - at("finger2-1")
            backwards = np.array([0.0, 0.0, -1.0])
            if has_fingers:
                backwards = rest(f"Pinky2.{side}") - rest(f"Index2.{side}")
            self.align[f"lower.{side}"] = frame(wrist - lower, backwards) @ frame(at("wrist") - at("lowerarm01"), across).T
            fingers = rest(f"Middle2.{side}") - wrist if has_fingers else wrist - lower
            self.align[f"hand.{side}"] = frame(fingers, backwards) @ frame(at("finger3-1") - at("wrist"), across).T
            hinge = np.array([1.0, 0.0, 0.0])
            thigh, shin = rest(f"UpperLeg.{side}"), rest(f"LowerLeg.{side}")
            foot = rest(f"Foot.{side}")
            self.align[f"thigh.{side}"] = frame(shin - thigh, hinge) @ frame(
                at("lowerleg01") - at("upperleg01"), hinge
            ).T
            self.align[f"shin.{side}"] = frame(foot - shin, hinge) @ frame(at("foot") - at("lowerleg01"), hinge).T
            toes = at("toe3-1") - at("foot")
            self.align[f"foot.{side}"] = Rotation.from_euler("y", -np.arctan2(toes[0], toes[2])).as_matrix()
        self.hip = 0.5 * (rest("UpperLeg.L") + rest("UpperLeg.R"))
        self.ankle_height = 0.5 * (rest("Foot.L")[1] + rest("Foot.R")[1])
        self.scale = self.hip[1] - self.ankle_height

    def pose(self, world):
        """Every joint's turn in world space, by name, and the pelvis's and ankles' places."""
        source = self.source
        follow = lambda name, *candidates: source.turn(world, source.find(name, *candidates))
        turns = {}
        for joint, followed in SPINE.items():
            known = [follow(name) for name in followed if source.find(name) is not None]
            if known:
                turns[joint] = average(known[:2])
        for side in ("L", "R"):
            aligned = lambda name, turn: turn * Rotation.from_matrix(self.align[f"{name}.{side}"])
            clavicle = follow(f"Shoulder.{side}") if source.find(f"Shoulder.{side}") is not None else turns["spine01"]
            turns[f"clavicle.{side}"] = clavicle
            upper = aligned("upper", follow(f"UpperArm.{side}"))
            along = unit(self.at(f"lowerarm01.{side}") - self.at(f"upperarm01.{side}"))
            turning = clavicle.inv() * upper
            spin = twist_about(turning, along)
            turns[f"upperarm01.{side}"] = upper * part(spin, -0.5)
            turns[f"upperarm02.{side}"] = upper
            lower = aligned("lower", follow(f"LowerArm.{side}"))
            hand = aligned("hand", follow(*(f"{name}.{side}" for name in HANDS)))
            along = unit(self.at(f"wrist.{side}") - self.at(f"lowerarm01.{side}"))
            spin = twist_about(lower.inv() * hand, along)
            turns[f"lowerarm01.{side}"] = lower * part(spin, 0.15)
            turns[f"lowerarm02.{side}"] = lower * part(spin, HAND_TWIST_IN_FOREARM)
            turns[f"wrist.{side}"] = hand
            for finger, followed in FINGERS.items():
                for joint in range(1, 4):
                    offset = joint if finger == "finger1" else joint + 1
                    index = source.find(f"{followed}{offset}.{side}")
                    if index is not None:
                        turns[f"{finger}-{joint}.{side}"] = aligned("hand", source.turn(world, index))
            thigh = aligned("thigh", follow(f"UpperLeg.{side}"))
            along = unit(self.at(f"lowerleg01.{side}") - self.at(f"upperleg01.{side}"))
            spin = twist_about(turns["root"].inv() * thigh, along)
            turns[f"upperleg01.{side}"] = thigh * part(spin, -0.5)
            turns[f"upperleg02.{side}"] = thigh
            turns[f"lowerleg01.{side}"] = aligned("shin", follow(f"LowerLeg.{side}"))
            turns[f"foot.{side}"] = aligned("foot", follow(f"Foot.{side}"))
        place = lambda name: source.place(world, source.find(name))
        hip = 0.5 * (place("UpperLeg.L") + place("UpperLeg.R"))
        pelvis = (hip - self.hip) / self.scale
        ankles = []
        for side, sign in (("L", 1.0), ("R", -1.0)):
            ankle = place(f"Foot.{side}") - self.hip
            ankle[0] -= self.rest(f"UpperLeg.{side}")[0] - self.hip[0]
            ankle[1] = place(f"Foot.{side}")[1] - self.ankle_height
            ankles.append(ankle / self.scale)
        return turns, pelvis, np.concatenate(ankles)

    def local(self, turns):
        """The turns relative to each joint's parent; joints the source does not drive follow their parents."""
        world, result = [], []
        for index, name in enumerate(self.names):
            parent = self.parents[index]
            above = world[parent] if parent >= 0 else Rotation.identity()
            world.append(turns.get(name, above))
            result.append((above.inv() * world[-1]).as_quat())
        return np.array(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--body", type=pathlib.Path, required=True)
    parser.add_argument("--clips", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    options = parser.parse_args()
    body = read_arrays(options.body)
    names = bytes(body["joints"][:, 0]).decode().split("\n")
    parents = body["jointParents"][:, 0].astype(int)
    places = body["jointTemplate"].astype(float)

    writer = ArrayWriter()
    writer.add_text("clips", [name for name, *_ in CLIPS])
    writer.add("rate", np.array([RATE], dtype=np.float32))
    driven = np.zeros(len(names), dtype=bool)
    motions = []
    for name, model, clip_name, loops in CLIPS:
        source = Source(options.clips / f"{model}.json")
        retargeter = Retargeter(names, parents, places, source)
        clip = next(clip for clip in source.clips if clip["name"].split("|")[-1] == clip_name)
        duration = max(channel["times"][-1] for channel in clip["channels"])
        frames = max(int(round(duration * RATE)), 2)
        rotations, pelvis, ankles = [], [], []
        for step in range(frames + 1):
            turns, hip, feet = retargeter.pose(source.world(clip, duration * step / frames))
            rotations.append(retargeter.local(turns))
            pelvis.append(hip)
            ankles.append(feet)
        rotations = np.array(rotations)
        for step in range(1, len(rotations)):
            flip = (rotations[step] * rotations[step - 1]).sum(axis=1) < 0
            rotations[step][flip] *= -1
        driven |= (np.abs(rotations[..., :3]).max(axis=(0, 2)) > 1e-4)
        motions.append((name, rotations, np.array(pelvis), np.array(ankles), loops))
        seam = 2 * np.degrees(np.arccos(np.clip(np.abs((rotations[0] * rotations[-1]).sum(axis=1)), 0, 1))).max()
        print(f"{name}: {frames + 1} frames, loop seam {seam:.1f} degrees, scale {retargeter.scale:.3f}")
    used = np.nonzero(driven)[0]
    writer.add("joints", used.astype(np.uint16))
    for name, rotations, pelvis, ankles, _ in motions:
        writer.add(f"{name}Turns", np.round(rotations[:, used].reshape(len(rotations), -1) * 32767).astype(np.int16), 1 / 32767)
        writer.add(f"{name}Pelvis", pelvis.astype(np.float32))
        writer.add(f"{name}Ankles", ankles.astype(np.float32))
    writer.write(options.out / "motion.mdca")


if __name__ == "__main__":
    main()
