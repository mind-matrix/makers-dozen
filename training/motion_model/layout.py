"""Where each number sits in a frame of world features, layout 2, and the skeleton they describe."""

import dataclasses

import numpy as np

VERSION = 2
FRAME_SECONDS = 1.0 / 30.0
ROOT = 5
"""The numbers of the root: smoothed x, height, smoothed z, and the cosine and sine of the heading."""
CONTACTS = 4


def width(bones):
    """How many numbers a frame of a skeleton of `bones` bones holds: 252 for 27."""
    return ROOT + 9 * bones + CONTACTS


def bones_of(width_):
    """The number of bones of a frame `width_` numbers wide."""
    return (width_ - ROOT - CONTACTS) // 9


def positions(bones):
    """The slice that holds each bone's position, three numbers a bone."""
    return slice(ROOT, ROOT + 3 * bones)


def rotations(bones):
    """The slice that holds each bone's world rotation, its matrix's first two columns."""
    return slice(ROOT + 3 * bones, ROOT + 9 * bones)


def contacts(bones):
    """The slice that holds the contacts: left heel, left toe, right heel, right toe."""
    return slice(ROOT + 9 * bones, width(bones))


@dataclasses.dataclass(frozen=True)
class Skeleton:
    """The bones a clip animates: names, parents (-1 for the root, parents first) and rest transforms relative to the
    parent, rotations as quaternions (x, y, z, w)."""

    names: tuple
    parents: tuple
    rest_rotations: np.ndarray
    rest_offsets: np.ndarray

    @classmethod
    def of_clip(cls, clip):
        """The skeleton of `clip`, the parsed JSON of a `.clip.json` file."""
        bones = clip["bones"]
        return cls(
            tuple(bone["name"] for bone in bones),
            tuple(int(bone["parent"]) for bone in bones),
            np.array([bone["restRotation"] for bone in bones], dtype=np.float64),
            np.array([bone["restTranslation"] for bone in bones], dtype=np.float64),
        )

    def index(self, name):
        """The index of the bone `name`."""
        return self.names.index(name)


def matrices(quaternions):
    """The rotation matrices (..., 3, 3) of the unit `quaternions` (..., 4), written x, y, z, w."""
    x, y, z, w = np.moveaxis(np.asarray(quaternions, dtype=np.float64), -1, 0)
    rows = (
        (1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)),
        (2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)),
        (2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)),
    )
    return np.stack([np.stack(row, axis=-1) for row in rows], axis=-2)
