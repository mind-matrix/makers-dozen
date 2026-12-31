"""Motion as a character sees it that goes along on the ground, and what turns motion in the world into that."""

import dataclasses

import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

from effort import Body
from steps import RATE
from turning import FRONT, UP

PATH_SPREAD = 0.2
HEADING_SPREAD = 0.25
"""Over how many seconds the way of the character and its heading are evened out."""
LEVEL = [0, 2]


@dataclasses.dataclass
class Roamed:
    """A stretch of motion on the creator's rig, frame by frame. Lengths are in units of leg lengths.

    `rotations` are each joint's, relative to its parent and the first one's to the character; `pelvis` is where the
    hips are from where they are at rest; `ankles` are the left and right ones along x and z from where each hip is at
    rest, with how high the sole is over the floor along y; `travel` is how fast the character goes on along x and z
    and, along y, turns to the left."""

    rotations: np.ndarray
    pelvis: np.ndarray
    ankles: np.ndarray
    travel: np.ndarray
    efforts: np.ndarray

    def __len__(self):
        return len(self.rotations)

    def cut(self, first, last):
        """The frames from `first` to before `last`."""
        fields = (getattr(self, field.name)[first:last] for field in dataclasses.fields(self))
        return Roamed(*fields)


def evened(track, seconds):
    """`track` without what comes and goes within `seconds`, going on at both ends as it does there."""
    beyond = min(int(np.ceil(4.0 * seconds * RATE)), len(track) - 1)
    longer = np.pad(track, [(beyond, beyond)] + [(0, 0)] * (track.ndim - 1), mode="reflect", reflect_type="odd")
    return gaussian_filter1d(longer, seconds * RATE, axis=0)[beyond : beyond + len(track)]


def about_up(angles):
    return Rotation.from_rotvec(np.outer(angles, UP))


def headings(turns):
    """Which way someone faces whose pelvis is turned by `turns` from facing +Z, in radians to the left."""
    ahead = turns.apply(FRONT)
    return np.unwrap(np.arctan2(ahead[:, 0], ahead[:, 2]))


def seen(turns, places):
    """`places` on the ground, along x and z, after `turns`."""
    whole = np.stack([places[:, 0], np.zeros(len(places)), places[:, 1]], axis=1)
    return turns.apply(whole)[:, LEVEL]


def travel_of(back, path, heading):
    """How fast someone goes on whose place is `path`, in leg lengths, and who faces `heading`, which `back` undoes."""
    travel = np.zeros((len(path), 3))
    travel[:-1, LEVEL] = seen(back[:-1], np.diff(path, axis=0)) * RATE
    travel[:-1, 1] = np.diff(heading) * RATE
    travel[-1] = travel[-2]
    return travel


def continued(rotations):
    """The same rotations by quaternions that do not flip from one frame to the next."""
    rotations = rotations.copy()
    signs = np.cumprod(np.where((rotations[1:] * rotations[:-1]).sum(axis=-1) < 0, -1.0, 1.0), axis=0)
    rotations[1:] *= signs[..., None]
    return rotations


def in_the_world(rig, rotations, pelvis, ankles, path, heading):
    """The body that moves about, rather than as its character sees it. `rig` has the names of the joints, their parents
    and where they are at rest."""
    names, parents, rest = rig
    leg = rest[names.index("upperleg01.L")][1] - rest[names.index("foot.L")][1]
    turns = about_up(heading)
    rotations = rotations.copy()
    rotations[:, 0] = (turns * Rotation.from_quat(rotations[:, 0])).as_quat()
    level = [1.0, 0.0, 1.0]
    whole = turns.apply(pelvis + rest[0] * level / leg) - rest[0] * level / leg
    whole[:, LEVEL] += path
    return Body(names, parents, rest, rotations, whole, ankles.reshape(-1, 6), 0.0, False)
