"""Closes the gap that the lips of the template body, and of everybody made of it, have towards the corners."""

import numpy as np

from landmarks import smoothstep

LIPS_MEET = np.radians(1.3)
"""How far the creator turns the jaw up until the lips touch in the middle."""
PRESSED = 0.0004
"""How deep the lips lie in each other, so that no light gets between them."""
MIDDLE = (0.004, 0.011)
"""How far from the middle of the mouth the jaw alone closes it, and where the lips need all of the change."""
END = 0.0235
NEAR = 0.0018
"""How far to the side a vertex counts for how close the lips are."""
LIP_LINE = 0.661
REACH = (0.0026, 0.0075)
"""How far above and below their line the lips move with it, and where they no longer do, in metres."""
FRONT = 0.128


class ClosedLips:
    """Moves the lips of a cage so that they meet all along the mouth. Each lip goes half of the way. What it does to
    an offset of the cage follows from that offset alone, so a sum of offsets stays closed."""

    def __init__(self, cage, is_skin, is_lower, jaw_weights, jaw_pivot):
        """`is_lower` and `jaw_weights` hold one number per vertex, for how far it belongs to the lower lip and turns
        with the jaw about `jaw_pivot`."""
        x, y, z = cage.T
        lips = is_skin & (z > FRONT) & (np.abs(y - LIP_LINE) < REACH[1]) & (np.abs(x) < 0.036)
        self._moved = np.nonzero(lips)[0]
        uppers = self._touching(cage, lips & (is_lower < 0.2), 1.0)
        lowers = self._touching(cage, lips & (is_lower > 0.8), -1.0)
        around = x[self._moved]
        self._gaps = self._shares(around, uppers, x) - self._shares(around, lowers, x)
        away = np.abs(np.clip(np.abs(around), None, END) - np.abs(around))
        share = smoothstep(*MIDDLE, np.abs(around)) * (1.0 - smoothstep(0.0, 0.006, away))
        share *= 1.0 - smoothstep(*REACH, np.abs(y[self._moved] - LIP_LINE))
        self._share = share * (is_lower[self._moved] - 0.5)
        lifted = LIPS_MEET * (z - jaw_pivot[2]) * jaw_weights
        self._closed_by_jaw = -self._gaps @ lifted - PRESSED

    @staticmethod
    def _touching(cage, on_lip, up):
        """The vertices of a lip that lie closest to the other one, which is below it when `up` is 1."""
        found = np.nonzero(on_lip)[0]
        near = np.abs(np.abs(cage[found, 0])[:, None] - np.abs(cage[found, 0])) < NEAR
        near &= cage[found, 0][:, None] * cage[found, 0] > -(NEAR**2)
        edge = np.where(near, cage[found, 1] * up, np.inf).min(axis=1)
        return found[cage[found, 1] * up < edge + 0.0004]

    def _shares(self, around, touching, x):
        closeness = np.exp(-((np.clip(around, -END, END)[:, None] - x[touching]) ** 2) / (2.0 * NEAR**2))
        shares = np.zeros((len(around), len(x)))
        shares[:, touching] = closeness / closeness.sum(axis=1, keepdims=True)
        return shares

    def cage(self, cage):
        """`cage` with its lips closed once the jaw is turned up."""
        return self._moved_by(cage, self._gaps @ cage[:, 1] - self._closed_by_jaw)

    def offsets(self, offsets):
        """`offsets` of the cage, vertices in the last dimension but one, without what they add to the gap."""
        return self._moved_by(offsets, offsets[..., 1] @ self._gaps.T)

    def _moved_by(self, points, gaps):
        closed = np.array(points)
        closed[..., self._moved, 1] += self._share * gaps
        return closed
