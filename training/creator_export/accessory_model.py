"""What describes an accessory before it is bound to the body: its solid, what holds it and how it can be moved."""

import dataclasses
from collections.abc import Callable

import numpy as np
from accessory_shapes import Solid

MAIN, SECOND, THIRD, DARK, LIGHT = range(5)
"""The materials of an accessory. The first three are the wearer's choice; linings and screws are dark, the marks on a
dial light."""
STIFF = 0.06
"""The stiffness of what goes around the head."""


@dataclasses.dataclass
class Model:
    """`up`, `along` and `grow` take pivots to how far they move when the accessory is raised, shifted or made larger
    all the way."""

    solid: Solid
    holds: list | None = None
    """What of the body it is held by: places with the distance around them that counts and a function that takes pivots
    to how much each follows that place. Without them, every pivot follows the skin around it."""
    spacing: float = 0.02
    """How far apart the places are that it follows without `holds`, in metres."""
    clearance: float | None = None
    """How far its pivots stay at least outside of what they lie on. Without one they stay where they are."""
    lies: bool = False
    """Whether its pivots keep to their height over what they lie on, and turn with it."""
    keeps_size: bool = False
    """Whether it stays as large as it is on larger and smaller people."""
    joints: tuple | None = None
    """The joint that carries all of it. Without one it moves as the skin beneath it does."""
    up: Callable | None = None
    along: Callable | None = None
    grow: Callable | None = None
    growth: float = 0.25
    """How much larger the solid gets around its pivots when it is made larger all the way."""
    over_hair: bool = False
    """Whether it lies on the hair instead of on the skin."""
    presses: bool = False
    """Whether it goes around the head, with hair that lies flat beneath it."""
    stiffness: float = 0.02
    """How far around a place that something lifts, such as a collar, the rest rises with it, in metres."""


def shifted(x=0.0, y=0.0, z=0.0):
    """Every pivot moved alike."""
    return lambda pivots: np.broadcast_to(np.array([x, y, z]), pivots.shape).copy()


def scaled(middle, share):
    """Every pivot moved away from `middle` by `share` of its distance."""
    return lambda pivots: (pivots - np.asarray(middle)) * share
