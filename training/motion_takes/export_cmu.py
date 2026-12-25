"""Writes the CMU captures as dm_control fitted them to one body as BVH files, which `md motion prepare` reads with
`data/motion/sources/cmu-dm-control.source.json`.

    python export_cmu.py --captures cmu_2020_dfe3e9e0.h5 --out <directory> [CMU_016_15 ...]

A BVH file holds every joint where the capture has it, in metres, with y up. Its rest pose is that of the captured
person standing: the fit bends the knees and tilts the trunk and head the same way in everything one person does, and
counting every turn from how they stand takes that out. Arms and legs rest as people stand on average, the trunk and
head as this person does.
"""

import argparse
import pathlib

import h5py
import numpy as np
from scipy.spatial.transform import Rotation

LEG = ("femur", "tibia", "foot", "toes")
ARM = ("clavicle", "humerus", "radius", "wrist", "hand", "fingers", "thumb")
TRUNK = ("root", "lowerback", "upperback", "thorax", "lowerneck", "upperneck", "head", "crown")
BODIES = (
    "root", *(f"l{name}" for name in LEG), "rhipjoint", *(f"r{name}" for name in LEG), *TRUNK[1:],
    *(f"l{name}" for name in ARM), *(f"r{name}" for name in ARM),
)
"""The bodies of a capture, in the file's order."""
HIPS = "hips"
"""A joint half way between the hip joints that turns with the root, which lies well above and behind them."""
NAMES = (*BODIES, HIPS)
PARENTS = {name: parent for parent, name in zip(TRUNK, TRUNK[1:])} | {
    f"{side}{name}": f"{side}{parent}" if parent else top
    for side in "lr"
    for chain, top in ((LEG, "root"), (ARM[:6], "thorax"), (("thumb",), f"{side}hand"))
    for parent, name in zip(("", *chain), chain)
} | {"rhipjoint": "root", HIPS: "root"}
Z_UP = Rotation.from_euler("x", -90, degrees=True)
CHANNELS = "ZXY"
STANDING_TRUNK = 0.93
"""How far up the thorax points, at least, when someone stands."""
STANDING_KNEE = np.radians(35.0)
STANDING_SPEED = 0.15
STANDING_WIDTH = 0.35
"""How far an ankle is from under the hips, at most, in metres."""
PERSONS_SHARE = 200
"""How many frames of standing count as much for a person's own rest pose as what people have in common."""


def person_of(take):
    """Who was captured, from a name such as `CMU_016_15`."""
    return take.split("_")[1]


def index(name):
    return NAMES.index(name)


def mean_turn(turns):
    """The mean of rotation matrices (n, ..., 3, 3), or of weighted sums of them."""
    u, _, v = np.linalg.svd(turns)
    u[..., -1] *= np.linalg.det(u @ v)[..., None]
    return u @ v


def read_take(group):
    """Every joint's place (frames, 32, 3) and turn (frames, 32, 3, 3), y up, and the time between frames."""
    walker = group["walkers/walker_0"]
    places, turns = walker["body_positions"][()], walker["body_quaternions"][()]
    frames = places.shape[1]
    places = places.reshape(-1, 3, frames).transpose(2, 0, 1)
    turns = turns.reshape(-1, 4, frames).transpose(2, 0, 1)[..., [1, 2, 3, 0]]
    up = Z_UP.as_matrix()
    matrices = Rotation.from_quat(turns.reshape(-1, 4)).as_matrix().reshape(frames, -1, 3, 3)
    middle = places[:, [index("lfemur"), index("rfemur")]].mean(1, keepdims=True)
    places = np.concatenate([places, middle], axis=1) @ up.T
    return places, up @ np.concatenate([matrices, matrices[:, :1]], axis=1), float(group.attrs["dt"])


def headings(places):
    """The turn about y of each frame, from where the hips point."""
    across = places[:, index("lfemur")] - places[:, index("rfemur")]
    turned = np.zeros_like(across)
    turned[:, 1] = np.arctan2(-across[:, 2], across[:, 0])
    return Rotation.from_rotvec(turned).as_matrix()


def standing(places, turns, seconds):
    """Which frames show someone standing upright, feet still under the hips and knees straight."""
    still = np.ones(len(places), dtype=bool)
    for side in "lr":
        hip, knee, ankle = (places[:, index(side + name)] for name in LEG[:3])
        thigh, shin = knee - hip, ankle - knee
        cosine = (thigh * shin).sum(1) / np.linalg.norm(thigh, axis=1) / np.linalg.norm(shin, axis=1)
        speed = np.linalg.norm(np.gradient(ankle, seconds, axis=0), axis=1) if len(places) > 1 else np.zeros(1)
        still &= (cosine > np.cos(STANDING_KNEE)) & (speed < STANDING_SPEED)
        still &= np.linalg.norm((ankle - hip)[:, [0, 2]], axis=1) < STANDING_WIDTH
    return still & (turns[:, index("thorax"), 1, 1] > STANDING_TRUNK)


def mirrored(turns):
    """`turns` (32, 3, 3) of a body with left and right swapped; the axes of a left body mirror those of the right."""
    flip = np.diag([-1.0, 1.0, 1.0])
    other = {"l": "r", "r": "l"}
    across = [other.get(name[0], "") + name[1:] for name in NAMES]
    order = [index(name) if name in NAMES else own for own, name in enumerate(across)]
    return flip @ turns[order] @ flip


class Rests:
    """How people stand: every body's turn relative to where the hips point."""

    def __init__(self):
        self.sums = {}
        self.counts = {}

    def add(self, person, places, turns, seconds):
        frames = standing(places, turns, seconds)
        if frames.any():
            facing = headings(places[frames])[:, None].swapaxes(-1, -2)
            total = (facing @ turns[frames]).sum(0)
            self.sums[person] = self.sums.get(person, 0.0) + total
            self.counts[person] = self.counts.get(person, 0) + int(frames.sum())

    def common(self):
        """How people stand on average, the same on both sides."""
        mean = mean_turn(sum(self.sums[person] / self.counts[person] for person in self.sums))
        return mean_turn(mean + mirrored(mean))

    def of(self, person):
        rest = self.common()
        if person in self.sums:
            own = mean_turn(rest * PERSONS_SHARE + self.sums[person])
            trunk = [index(name) for name in (*TRUNK, HIPS)]
            rest[trunk] = own[trunk]
        return rest


def bone_offsets(places, turns):
    """Each body's place seen from its parent, which is the same in every frame."""
    offsets = np.zeros((len(NAMES), 3))
    for name, parent in PARENTS.items():
        away = places[:, index(name)] - places[:, index(parent)]
        offsets[index(name)] = np.einsum("nba,nb->na", turns[:, index(parent)], away).mean(0)
    return offsets


def relative_pose(places, turns, rest):
    """The rest offsets of a skeleton that rests as `rest`, and each joint's turns from there, seen from its parent."""
    offsets = bone_offsets(places, turns)
    world = turns @ rest.swapaxes(-1, -2)
    local = world.copy()
    for name, parent in PARENTS.items():
        local[:, index(name)] = world[:, index(parent)].swapaxes(-1, -2) @ world[:, index(name)]
        offsets[index(name)] = rest[index(parent)] @ offsets[index(name)]
    return offsets, local


def write_bvh(path, offsets, places, local, seconds):
    lines, order = ["HIERARCHY"], []

    def joint(name, depth):
        pad = "  " * depth
        order.append(index(name))
        channels = "6 Xposition Yposition Zposition" if depth == 0 else "3"
        channels += "".join(f" {axis}rotation" for axis in CHANNELS)
        offset = " ".join(f"{value:.6f}" for value in offsets[index(name)])
        lines.extend([f"{pad}{'JOINT' if depth else 'ROOT'} {name}", pad + "{", f"{pad}  OFFSET {offset}"])
        lines.append(f"{pad}  CHANNELS {channels}")
        children = [child for child in NAMES if PARENTS.get(child) == name]
        for child in children:
            joint(child, depth + 1)
        if not children:
            lines.extend([f"{pad}  End Site", pad + "  {", f"{pad}    OFFSET 0 0.01 0", pad + "  }"])
        lines.append(pad + "}")

    joint("root", 0)
    lines.extend(["MOTION", f"Frames: {len(places)}", f"Frame Time: {seconds:.8f}"])
    angles = Rotation.from_matrix(local[:, order].reshape(-1, 3, 3)).as_euler(CHANNELS, degrees=True)
    rows = np.concatenate([places[:, index("root")], angles.reshape(len(places), -1)], axis=1)
    lines.extend(" ".join(f"{value:.4f}" for value in row) for row in rows)
    path.write_text("\n".join(lines) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--captures", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("takes", nargs="*")
    arguments = parser.parse_args()
    arguments.out.mkdir(parents=True, exist_ok=True)
    with h5py.File(arguments.captures, "r") as file:
        rests = Rests()
        for name in file:
            rests.add(person_of(name), *read_take(file[name]))
        for name in arguments.takes or file:
            places, turns, seconds = read_take(file[name])
            offsets, local = relative_pose(places, turns, rests.of(person_of(name)))
            write_bvh(arguments.out / f"{name}.bvh", offsets, places, local, seconds)


if __name__ == "__main__":
    main()
