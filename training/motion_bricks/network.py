"""MotionBricks, which fills the gap between four poses and four others that come later.

It sees a gap from its own place: the last pose before the gap is over the middle of its world and faces along x.
"""

import dataclasses

import numpy as np
import onnxruntime
from scipy.spatial.transform import Rotation

from steps import RATE

POSES = 4
"""How many poses the network takes before a gap and at most after it."""
FRAMES_PER_TOKEN = 4
FEWEST_TOKENS, MOST_TOKENS = 6, 16
LENGTHS = range(FEWEST_TOKENS, 10)
TURNS_AT = 92
"""Where the joints' turns begin among the numbers of a frame that the network makes."""
LEFT_LEG, RIGHT_LEG = "LeftLeg", "RightLeg"


@dataclasses.dataclass(frozen=True)
class Poses:
    """Poses in a row: the joints' turns in the world as matrices and where the hips are."""

    turns: np.ndarray
    hips: np.ndarray

    def __len__(self):
        return len(self.hips)

    def __getitem__(self, frames):
        return Poses(self.turns[frames], self.hips[frames])

    def moved(self, way):
        return Poses(self.turns, self.hips + way)

    def turned(self, angle, about=(0.0, 0.0, 0.0), to=(0.0, 0.0, 0.0)):
        """The same poses turned to the left by `angle`, in radians, with what was at `about` at `to`."""
        turn = about_up(angle)
        return Poses(turn @ self.turns, (self.hips - about) @ turn.T + to)

    @staticmethod
    def joined(several):
        return Poses(np.concatenate([each.turns for each in several]), np.concatenate([each.hips for each in several]))


@dataclasses.dataclass(frozen=True)
class Gap:
    """What is `before` and `after` a gap, each four poses, and how many tokens of four frames the gap may have: it is
    made `4 * tokens - 6` frames long, of which the first is the last one before and the last the first one after."""

    before: Poses
    after: Poses
    tokens: tuple = tuple(LENGTHS)


@dataclasses.dataclass(frozen=True)
class Filled:
    """What the network made of a gap, and how sure it is, from 0 to 1, that the heel and the toes of the left foot and
    of the right one stand in each frame."""

    poses: Poses
    contacts: np.ndarray


def about_up(angle):
    cosine, sine = np.cos(angle), np.sin(angle)
    return np.array([[cosine, 0.0, sine], [0.0, 1.0, 0.0], [-sine, 0.0, cosine]])


def length_of(tokens):
    return FRAMES_PER_TOKEN * tokens - 6


def headings(skeleton, places):
    """Which way the hips at `places` face, in radians to the left of ahead."""
    across = places[:, skeleton.at(RIGHT_LEG)] - places[:, skeleton.at(LEFT_LEG)]
    return np.arctan2(across[:, 2], -across[:, 0])


class Network:
    """The network in the file at `path`, whose joints are those of `skeleton`, turned by its `axes`."""

    def __init__(self, path, skeleton, threads=1):
        options = onnxruntime.SessionOptions()
        options.intra_op_num_threads = threads
        self.session = onnxruntime.InferenceSession(str(path), options, providers=["CPUExecutionProvider"])
        self.skeleton = skeleton

    def fill(self, gaps):
        """What the network makes of each of the `gaps`."""
        filled = []
        for gap in gaps:
            inputs, turn, origin = self._seen(gap)
            (frames,), (tokens,) = self.session.run(None, {name: value[None] for name, value in inputs.items()})
            filled.append(self._made(frames, int(tokens), turn, origin))
        return filled

    def _seen(self, gap):
        """The network's inputs, and how it turned the world and moved it there."""
        skeleton = self.skeleton
        given = Poses.joined([gap.before, gap.after])
        places = skeleton.places(given.turns, given.hips)
        last = POSES - 1
        turn = about_up(headings(skeleton, places)[last] - 0.5 * np.pi)
        origin = given.hips[last] * [1.0, 0.0, 1.0]
        hips, places = (given.hips - origin) @ turn, (places - origin) @ turn
        turns = turn.T @ given.turns
        facing = headings(skeleton, places)
        following = np.array([1, 2, 3, 3, 5, 6, 7, 7])
        spins = np.angle(np.exp(1j * (facing[following] - facing))) * RATE
        speeds = (hips[following] - hips) * RATE
        columns = (turns @ np.swapaxes(skeleton.axes, 1, 2))[..., :2]
        poses = np.concatenate(
            [
                (places[:, 1:] - hips[:, None] * [1.0, 0.0, 1.0]).reshape(len(given), -1),
                np.swapaxes(columns, 2, 3).reshape(len(given), -1),
            ],
            axis=1,
        )
        known = np.ones(len(given), dtype=np.int32)
        moving = np.where(following == np.arange(len(given)), 0, 1).astype(np.int32)
        allowed = np.zeros(MOST_TOKENS - FEWEST_TOKENS + 1, dtype=np.int32)
        allowed[[tokens - FEWEST_TOKENS for tokens in gap.tokens]] = 1
        roots = np.column_stack([hips, np.cos(facing), np.sin(facing)])
        inputs = {
            "global_root_values": roots.astype(np.float32),
            "has_global_root_values": known,
            "local_root_values": np.column_stack([spins, speeds[:, 0], speeds[:, 2], hips[:, 1]]).astype(np.float32),
            "has_local_root_values": moving,
            "local_poses": poses.astype(np.float32),
            "has_local_poses": known,
            "allowed_pred_num_tokens": allowed,
        }
        return inputs, turn, origin

    def _made(self, frames, tokens, turn, origin):
        frames = frames[POSES - 1 :][: length_of(tokens)]
        joints = len(self.skeleton.names)
        first, second = np.moveaxis(frames[:, TURNS_AT : TURNS_AT + 6 * joints].reshape(-1, joints, 2, 3), 2, 0)
        first = first / np.linalg.norm(first, axis=-1, keepdims=True)
        third = np.cross(first, second)
        third = third / np.linalg.norm(third, axis=-1, keepdims=True)
        turns = np.stack([first, np.cross(third, first), third], axis=-1)
        poses = Poses(turn @ turns @ self.skeleton.axes, frames[:, :3] @ turn.T + origin)
        return Filled(poses, np.clip(frames[:, -4:], 0.0, 1.0))


def closed(gap, filled):
    """What fills the `gap`, changed evenly so that it begins with the last pose before it and ends with the first one
    after it."""
    poses = filled.poses
    share = np.linspace(0.0, 1.0, len(poses))[:, None]
    hips = poses.hips + (1.0 - share) * (gap.before.hips[-1] - poses.hips[0])
    hips = hips + share * (gap.after.hips[0] - poses.hips[-1])
    turns = poses.turns.copy()
    for joint in range(turns.shape[1]):
        turn = Rotation.from_matrix(turns[:, joint])
        begins = (Rotation.from_matrix(gap.before.turns[-1, joint]) * turn[0].inv()).as_rotvec()
        ends = (Rotation.from_matrix(gap.after.turns[0, joint]) * turn[-1].inv()).as_rotvec()
        adds = Rotation.from_rotvec((1.0 - share) * begins) * Rotation.from_rotvec(share * ends)
        turns[:, joint] = (adds * turn).as_matrix()
    return Poses(turns, hips)
