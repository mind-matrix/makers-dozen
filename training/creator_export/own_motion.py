"""Turns animations of a character of the creator, made in Blender or another program, into a motion file.

The animations are on the skeleton of an exported character or of the template, so its joints have their names. What
each animation does is told by its custom properties, which glTF keeps as the animation's extras:

    loops            true for a clip that goes on and on
    metresPerSecond  how fast the character travels in a clip that stays on the spot
    events           when something happens: a list of {"name": ..., "time": seconds, "payload": ...}, or a text such as
                     "0.4 grab right; 1.2 release right"

An event `free` lets the hand its payload names, `left`, `right` or `both`, touch the body from then on, and `guard`
keeps it out of the body again.
"""

import json
import re

import numpy as np
from scipy.spatial.transform import Rotation

from effort import Body, efforts
from gltf import KitError
from limits import JointLimits
from steps import RATE

LONGEST_NAME = 20
FEWEST_FRAMES = 4
SIDES = ("L", "R")
HANDS = {"left": (0,), "right": (1,), "both": (0, 1)}
FREE, GUARD = "free", "guard"
FREEING = 0.12
"""How many seconds a hand takes to be free to touch the body."""
TRAVELS = 0.15
"""How far, in leg lengths, a clip that loops has to get for the character to travel."""
NOTICED = 3.0
"""How many degrees beyond its limits a joint may go before that is reported."""
SOLE = ((-0.05, "foot"), (0.13, "foot"), (0.055, "toe2-1"))
"""Places of the sole, metres ahead of the joint that carries them."""
NEEDED = ("root", "upperleg01.L", "upperleg01.R", "foot.L", "foot.R", "toe2-1.L", "toe2-1.R")
WHOLE = "body"
OF_ARM = (
    *("clavicle", "shoulder", "upperarm", "lowerarm", "wrist", "finger", "metacarpal"),
    *("biceps", "triceps", "deltoid", "brachioradialis", "extensors", "flexors", "trapezius"),
)
OF_TRUNK = ("spine", "neck", "head", "chest", "abdomen", "oblique", "back", "shoulderBlade")
PARTS = {
    WHOLE: (("",), (".L", ".R")),
    "upper body": ((*OF_ARM, *OF_TRUNK), (".L", ".R")),
    "arms": (OF_ARM, (".L", ".R")),
    "left arm": (OF_ARM, (".L",)),
    "right arm": (OF_ARM, (".R",)),
}
"""The parts of the body that a clip can move: how the names of their joints and muscles begin, and their sides."""
KINDS = {
    "Joints": np.uint16, "Muscles": np.uint16, "Pelvis": np.float32, "Ankles": np.float32, "Speed": np.float32,
    "Free": np.float32,
}
"""The arrays that not every clip has, and the type of their numbers."""
EVENT = re.compile(r"^\s*([0-9.]+)\s+(\S+)\s*(.*?)\s*$")


def read_events(text, clip):
    """The time, name and payload of every event, in order."""
    if isinstance(text, str) and not text.lstrip().startswith("["):
        found = [EVENT.match(part) for part in text.split(";") if part.strip()]
        if not all(found):
            raise KitError(f'{clip}: the events are "{text}". Write them like "0.4 grab right; 1.2 release right".')
        events = [(float(match[1]), match[2], match[3]) for match in found]
    else:
        listed = json.loads(text) if isinstance(text, str) else text
        try:
            events = [(float(entry["time"]), str(entry["name"]), str(entry.get("payload", ""))) for entry in listed]
        except (KeyError, TypeError, ValueError) as failure:
            raise KitError(f"{clip}: every event needs a name and a time in seconds.") from failure
    return sorted(events)


def freedom(events, frames):
    """How far each hand may touch the body at every frame."""
    free = np.zeros((frames, 2))
    times = np.arange(frames) / RATE
    for time, name, payload in events:
        if name in (FREE, GUARD):
            for hand in HANDS.get(payload, HANDS["both"]):
                share = np.clip((times - time) / FREEING + 0.5, 0.0, 1.0)
                free[:, hand] += (float(name == FREE) - free[:, hand]) * share
    return free


class Skeleton:
    """The joints of the creator's rig in a file, `body` being the arrays of `body.mdca`."""

    def __init__(self, file, body):
        self.file = file
        self.names = bytes(body["joints"][:, 0]).decode().split("\n")
        self.parents = body["jointParents"][:, 0].astype(int)
        self.template = body["jointTemplate"].astype(float)
        nodes = {name: index for index, name in enumerate(file.names)}
        rests = {name: file.world(nodes[name]) for name in self.names if name in nodes} | file.rests()
        missing = [name for name in NEEDED if name not in rests or name not in nodes]
        if missing:
            raise KitError(
                f"{file.path.name} has no joint {missing[0]}. Animate a character that the Character Creator exported, "
                "or the one of the template, and do not rename its bones."
            )
        self.nodes = {
            name: nodes[name] for name in self.names if name in rests and name in nodes and "Flesh" not in name
        }
        self.rest_turns = {name: Rotation.from_matrix(unscaled(rests[name][:3, :3])) for name in self.nodes}
        self.rest_places = {name: rests[name][:3, 3] for name in self.nodes}
        self.leg = self.rest_places["upperleg01.L"][1] - self.rest_places["foot.L"][1]
        if self.leg <= 0.0:
            raise KitError(f"{file.path.name} does not stand upright. Export it with +Y up, as glTF asks for.")

    def sole(self, side, places, turns):
        """How high the lowest place of the sole of `side` is for joints at `places`, turned by `turns` from rest."""
        heights = []
        for ahead, joint in SOLE:
            name = f"{joint}.{side}"
            under = np.array([0.0, -self.rest_places[name][1], ahead])
            heights.append((places[name] + turns[name].apply(under))[:, 1])
        return np.min(heights, axis=0)

    def play(self, animation, times):
        """Where every joint is and how it is turned from rest at `times`, by name."""
        places, turns = self.file.sampled(animation, times)
        worlds = {}

        def world(node):
            if node not in worlds:
                local = self.file.local(node)
                turn = (
                    Rotation.from_quat(turns[node]) if node in turns else Rotation.from_matrix(unscaled(local[:3, :3]))
                )
                place = places.get(node, np.broadcast_to(local[:3, 3], (len(times), 3)))
                turn = Rotation.from_quat(np.broadcast_to(turn.as_quat(), (len(times), 4)))
                parent = self.file.parents[node]
                if parent >= 0:
                    above, at = world(parent)
                    scale = np.linalg.norm(self.file.world(parent)[:3, :3], axis=0)
                    place, turn = at + above.apply(place * scale), above * turn
                worlds[node] = turn, place
            return worlds[node]

        found = {name: world(node) for name, node in self.nodes.items()}
        return (
            {name: place for name, (_, place) in found.items()},
            {name: turn * self.rest_turns[name].inv() for name, (turn, _) in found.items()},
        )


def unscaled(matrix):
    return matrix / np.linalg.norm(matrix, axis=0)


def locals_of(skeleton, turns, frames):
    """The quaternion of every joint relative to its parent."""
    still = Rotation.from_quat(np.tile([0.0, 0.0, 0.0, 1.0], (frames, 1)))
    whole, rotations = [], np.zeros((frames, len(skeleton.names), 4))
    for index, name in enumerate(skeleton.names):
        above = whole[skeleton.parents[index]] if skeleton.parents[index] >= 0 else still
        whole.append(turns.get(name, above))
        rotations[:, index] = (above.inv() * whole[-1]).as_quat()
    flips = np.cumprod(np.where((rotations[1:] * rotations[:-1]).sum(axis=2) < 0, -1.0, 1.0), axis=0)
    rotations[1:] *= flips[..., None]
    return rotations


def covered(part, names):
    """Which of `names`, those of joints or muscles, `part` of the body has."""
    if part not in PARTS:
        raise KitError(f'"{part}" is no part of the body: use {", ".join(PARTS)}.')
    begins, sides = PARTS[part]
    moves = lambda name: name.startswith(begins) and (name[-2:] in sides or name[-2] != ".")
    return np.array([moves(name) and (part == WHOLE or "Flesh" not in name) for name in names])


def finished(name, rig, moved, events, loops, part=WHOLE):
    """The arrays of a clip, by how their names end. `moved` are the rotations of the joints for every frame, the ways
    of the pelvis and the ankles, and the speed."""
    names, parents, template, limits, muscles = rig
    rotations, pelvis, ankles, speed = moved
    rotations, beyond = limits.held(rotations)
    joints, tense = covered(part, names), covered(part, muscles)
    for joint, amount in sorted(beyond.items(), key=lambda entry: -entry[1]):
        if amount > NOTICED and joints[names.index(joint)]:
            print(f"  {name}: {joint} bends {amount:.0f} degrees further than a person's can. It is held back.")
    if loops:
        away = Rotation.from_quat(rotations[0, joints]).inv() * Rotation.from_quat(rotations[-1, joints])
        gap = np.degrees(away.magnitude().max())
        if gap > 15.0:
            print(f"  {name}: its end is {gap:.0f} degrees away from its start. Give it the same first and last pose.")
    seconds = (len(rotations) - 1) / RATE
    late = [event for event in events if event[0] > seconds + 1.0 / RATE]
    if late:
        raise KitError(f"{name}: the event {late[0][1]} is at {late[0][0]:.2f} s, after the clip has ended.")
    body = Body(names, parents, template, rotations, pelvis, ankles, speed, loops)
    arrays = {"Turns": rotations, "Efforts": efforts(body, muscles)[:, tense], "Events": events}
    if part == WHOLE:
        arrays |= {"Pelvis": pelvis, "Ankles": ankles, "Speed": np.array([speed])}
    else:
        arrays |= {"Joints": np.flatnonzero(joints), "Muscles": np.flatnonzero(tense)}
    free = freedom(events, len(rotations))
    if free.any():
        arrays["Free"] = free
    return arrays


def convert(skeleton, name, extras, animation, limits, muscles, loops):
    """The arrays of one clip, by how their names end."""
    if not name.isascii() or not 0 < len(name) <= LONGEST_NAME or "\n" in name:
        raise KitError(f'"{name}" is no name for a clip: use at most {LONGEST_NAME} plain letters.')
    seconds = skeleton.file.seconds(animation)
    frames = int(round(seconds * RATE)) + 1
    if frames < FEWEST_FRAMES:
        raise KitError(f"{name} lasts {seconds:.2f} seconds. Make it at least {(FEWEST_FRAMES - 1) / RATE:.2f}.")
    places, turns = skeleton.play(animation, np.minimum(np.arange(frames) / RATE, seconds))
    leg = skeleton.leg
    travel = places["root"][-1] - places["root"][0]
    travels = loops and np.hypot(travel[0], travel[2]) > TRAVELS * leg
    if travels and abs(travel[0]) > abs(travel[2]):
        raise KitError(f"{name} goes sideways. A clip that loops goes ahead, along +Z, or stays on the spot.")
    speed = travel[2] / (seconds * leg) if travels else float(extras.get("metresPerSecond", 0.0)) / leg
    ahead = np.outer(np.arange(frames) / (frames - 1) * (travel[2] if travels else 0.0), [0.0, 0.0, 1.0])
    pelvis = (places["root"] - ahead - skeleton.rest_places["root"]) / leg
    ankles = []
    for side in SIDES:
        at = (places[f"foot.{side}"] - ahead - skeleton.rest_places[f"upperleg01.{side}"]) / leg
        lowest = skeleton.sole(side, places, turns)
        ankles.append(np.stack([at[:, 0], np.maximum(lowest, 0.0) / leg, at[:, 2]], axis=1))
    rig = skeleton.names, skeleton.parents, skeleton.template, limits, muscles
    moved = locals_of(skeleton, turns, frames), pelvis, np.concatenate(ankles, axis=1), speed
    return finished(name, rig, moved, read_events(extras.get("events", []), name), loops, extras.get("part", WHOLE))


def write_motion(file, body, writer, wanted=None, looping=()):
    """Adds the clips of `file`, or those `wanted`, to `writer`, for bodies of `body`. Those in `looping` go on and
    on, like those whose extras say so. Returns the names of the clips."""
    skeleton = Skeleton(file, body)
    limits = JointLimits(skeleton.names, skeleton.template)
    muscles = bytes(body["muscles"][:, 0]).decode().split("\n")
    clips = {}
    for name, extras, animation in file.animations():
        if wanted and name not in wanted:
            continue
        if name in clips:
            raise KitError(f"There are two animations called {name}. Give each a name of its own.")
        loops = name in looping or bool(extras.get("loops", False))
        clips[name] = convert(skeleton, name, extras, animation, limits, muscles, loops), loops
    absent = sorted(set((*(wanted or ()), *looping)) - set(clips))
    if absent or not clips:
        raise KitError(
            f"{file.path.name} has no animation {absent[0] if absent else ''}".rstrip() + ". Export it with animations."
        )
    write_clips(clips, writer)
    return list(clips)


def write_clips(clips, writer):
    """Adds `clips`, the arrays of `finished` and whether the clip loops by name, to `writer`."""
    turning = [np.abs(arrays["Turns"][..., :3]).max(axis=(0, 2)) > 1e-4 for arrays, _ in clips.values()]
    used = np.flatnonzero(np.any(turning, axis=0))
    writer.add_text("clips", list(clips))
    writer.add("rate", np.array([RATE], dtype=np.float32))
    writer.add("loops", np.array([loops for _, loops in clips.values()], dtype=np.uint8))
    writer.add("joints", used.astype(np.uint16))
    for name, (arrays, _) in clips.items():
        own = arrays.get("Joints", used)
        turns = arrays["Turns"][:, own].reshape(len(arrays["Turns"]), -1)
        writer.add(f"{name}Turns", np.round(turns * 32767).astype(np.int16), 1 / 32767)
        writer.add(f"{name}Efforts", np.round(arrays["Efforts"] * 255).astype(np.uint8), 1 / 255)
        for ending, kind in KINDS.items():
            if ending in arrays:
                writer.add(f"{name}{ending}", arrays[ending].astype(kind))
        if arrays["Events"]:
            writer.add(f"{name}EventTimes", np.array([event[0] for event in arrays["Events"]], dtype=np.float32))
            writer.add_text(f"{name}Events", ["\t".join(event[1:]).rstrip("\t") for event in arrays["Events"]])
