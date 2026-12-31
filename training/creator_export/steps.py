"""When feet stand and how far they are lifted between two steps."""

import numpy as np
from scipy.ndimage import gaussian_filter1d, label

RATE = 30
STANDING_SPEED = 0.62
DRIFTING_SPEED = 0.8
"""How fast, in metres a second, the toes of a foot move at most that stands, and of one that has just stood or is about
to: captured feet drift while the body goes on over them."""
STANDING_HEIGHT = 0.07
FLAT_SPEEDS = (0.14, 0.42)
SHORTEST_STEP = 4
LEAST_LIFT = 0.028
LIFTED_AFTER = 0.25


class Steps:
    """When a captured foot stands on the floor, and how high its sole is above the floor otherwise.

    The captured floor is not level, so the floor under a step is where the foot itself stood last and stands next."""

    def __init__(self, toes, ankle, lowest, leg, stands=None):
        """`toes` and `ankle` are places and `lowest` the height of the lowest point of the foot at every moment, `leg`
        the length of the leg. `stands` tells when the foot stands, where that is known."""
        if stands is None:
            speed = np.linalg.norm(np.gradient(toes[:, [0, 2]], axis=0), axis=1) * RATE
            slow = speed < STANDING_SPEED
            low = lowest < np.median(lowest[slow]) + STANDING_HEIGHT
            stands = self._spread(slow & low, (speed < DRIFTING_SPEED) & low)
        self.stands = self._without_short_steps(np.array(stands))
        if not self.stands.any():
            self.stands[np.argmin(lowest)] = True
        moments = np.arange(len(lowest))
        floor = np.interp(moments, moments[self.stands], lowest[self.stands])
        self.clearance = np.where(self.stands, 0.0, np.maximum(lowest - floor, 0.0)) / leg
        self.clearance = np.maximum(self.clearance, self._least_clearance(toes, moments) / leg)
        ankle_speed = np.linalg.norm(np.gradient(ankle, axis=0), axis=1) * RATE
        share = np.clip((ankle_speed - FLAT_SPEEDS[0]) / (FLAT_SPEEDS[1] - FLAT_SPEEDS[0]), 0.0, 1.0)
        self.on_toes = gaussian_filter1d(self.stands.astype(float), 0.8, mode="nearest")
        self.flat = gaussian_filter1d(self.stands * (1.0 - share), 1.2, mode="nearest")
        self.shift = self._hold_still(toes, moments)

    @staticmethod
    def _spread(certain, possible):
        """The whole stretches of `possible` that have moments of `certain` in them."""
        spans, _ = label(possible)
        return np.isin(spans, np.unique(spans[certain]))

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
