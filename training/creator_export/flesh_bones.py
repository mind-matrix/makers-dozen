"""What is rigid inside the template body, and which joints carry it. Places are in metres on the template, on its left
side; the right one mirrors them."""

import dataclasses

import numpy as np
import trimesh
from scipy.spatial import cKDTree

RIGID_ENDS = ("head", "wrist", "metacarpal", "finger", "foot", "toe", "jaw", "eye", "lid", "mouth", "cheek", "brow")
"""How the names of the joints start whose skin the painted weights move well: the head, the hands and the feet."""

COLUMN = (("root", 0.05), ("spine05", 0.09), ("spine04", 0.15), ("spine03", 0.23), ("spine02", 0.35), ("spine01", 0.47),
          ("spine01", 0.56), ("neck01", 0.605), ("neck02", 0.64), ("neck03", 0.675), ("head", 0.70))
"""The joints of the back and the height at which the trunk follows each alone."""


@dataclasses.dataclass(frozen=True)
class Core:
    """The part of the trunk between two heights that follows the back alone: what is this deep, this near its middle."""

    low: float
    high: float
    depth: float
    half_width: float


CORES = (Core(-0.01, 0.13, 0.032, 0.115), Core(0.13, 0.30, 0.050, 0.2), Core(0.30, 0.55, 0.022, 0.115))
"""The pelvis, the inside of the belly and the ribs."""

BLADE = ((0.150, 0.545, -0.012), (0.075, 0.50, -0.050), (0.085, 0.375, -0.062))
"""The corners of the shoulder blade."""
BLADE_THICKNESS = 0.008
BLADE_DEPTH = 0.006
BLADE_FOLLOWS = {"clavicle": 0.8, "spine01": 0.2}


def unit(vector):
    return vector / np.linalg.norm(vector)


def from_line(points, start, end):
    """How far each point is from the line from `start` to `end`."""
    along = end - start
    length = along @ along
    share = np.clip((points - start) @ along / length, 0.0, 1.0) if length > 1e-12 else np.zeros(len(points))
    return np.linalg.norm(points - start - share[:, None] * along, axis=1)


class Bones:
    """Finds which nodes of a lattice bones hold, and the shares of the joints that carry every node."""

    def __init__(self, skeleton, surface, weights, nodes):
        self.skeleton, self.nodes = skeleton, nodes
        distance, near = cKDTree(surface).query(nodes, k=4)
        closeness = 1.0 / np.maximum(distance, 1e-4) ** 2
        closeness /= closeness.sum(axis=1, keepdims=True)
        self.depth = distance[:, 0]
        self.shares = np.einsum("nk,nkj->nj", closeness, weights[near])
        self.held = np.zeros(len(nodes), dtype=bool)
        self._hold_trunk()
        for side, sign in (("L", 1.0), ("R", -1.0)):
            self._hold_shoulder(side, np.array([sign, 1.0, 1.0]))
            self._hold_arm(side)
            self._hold_leg(side, np.array([sign, 1.0, 1.0]))
        ends = [at for at, name in enumerate(skeleton.names) if name.startswith(RIGID_ENDS)]
        self.held |= self.shares[:, ends].sum(axis=1) > 0.85

    def _hold(self, chosen, joints):
        self.shares[chosen] = 0.0
        for name, share in joints.items():
            self.shares[chosen, self.skeleton.index(name)] = share
        self.held |= chosen

    def _hold_trunk(self):
        height = self.nodes[:, 1]
        inside = np.zeros(len(self.nodes), dtype=bool)
        for core in CORES:
            inside |= ((height > core.low) & (height <= core.high) & (self.depth > core.depth)
                       & (np.abs(self.nodes[:, 0]) < core.half_width))
        low = self.skeleton.at("spine01") + np.array([0.0, 0.1, 0.0])
        inside |= (height > CORES[-1].high) & (from_line(self.nodes, low, self.skeleton.at("head")) < 0.02)
        self.shares[inside] = 0.0
        heights = [level for _, level in COLUMN]
        for at, (name, _) in enumerate(COLUMN):
            share = np.interp(height[inside], heights, np.eye(len(COLUMN))[at])
            self.shares[inside, self.skeleton.index(name)] += share
        self.held |= inside

    def _hold_shoulder(self, side, mirror):
        clavicle, shoulder = self.skeleton.at(f"clavicle.{side}"), self.skeleton.at(f"upperarm01.{side}")
        corners = np.array(BLADE) * mirror
        on_blade = trimesh.triangles.closest_point(np.tile(corners, (len(self.nodes), 1, 1)), self.nodes)
        blade = np.linalg.norm(on_blade - self.nodes, axis=1) < BLADE_THICKNESS
        self._hold(blade & (self.depth > BLADE_DEPTH), {
            f"clavicle.{side}": BLADE_FOLLOWS["clavicle"], "spine01": BLADE_FOLLOWS["spine01"]})
        over = shoulder + np.array([0.0, 0.018, 0.0])
        self._hold(from_line(self.nodes, clavicle, over) < 0.010, {f"clavicle.{side}": 1.0})
        self._hold(from_line(self.nodes, shoulder, shoulder) < 0.018, {f"upperarm01.{side}": 1.0})

    def _hold_arm(self, side):
        shoulder, elbow, wrist = (self.skeleton.at(f"{name}.{side}") for name in ("upperarm01", "lowerarm01", "wrist"))
        upper, lower = unit(elbow - shoulder), unit(wrist - elbow)
        hinge, point = unit(np.cross(upper, lower)), unit(upper - lower)
        across = hinge * 0.022
        self._hold(from_line(self.nodes, shoulder, elbow) < 0.0105, {f"upperarm02.{side}": 1.0})
        self._hold(from_line(self.nodes, elbow - across, elbow + across) < 0.0095, {f"upperarm02.{side}": 1.0})
        forearm = from_line(self.nodes, elbow + point * 0.012 + lower * 0.012, wrist) < 0.010
        tip = from_line(self.nodes, elbow + point * 0.019, elbow + point * 0.019 + lower * 0.020) < 0.0095
        self._hold(forearm | tip, {f"lowerarm01.{side}": 1.0})

    def _hold_leg(self, side, mirror):
        hip, knee, ankle = (self.skeleton.at(f"{name}.{side}") for name in ("upperleg01", "lowerleg01", "foot"))
        up = np.array([0.0, 1.0, 0.0])
        shaft = from_line(self.nodes, hip, knee + 0.03 * up) < 0.0135
        outer = from_line(self.nodes, hip + mirror * [0.045, -0.01, 0.0], hip + mirror * [0.03, -0.06, 0.0]) < 0.012
        above = np.linalg.norm(self.nodes - knee - 0.012 * up, axis=1) < 0.028
        self._hold(shaft | outer | above, {f"upperleg02.{side}": 1.0})
        below = np.linalg.norm(self.nodes - knee + 0.036 * up, axis=1) < 0.024
        shin = from_line(self.nodes, knee + np.array([0.0, -0.03, 0.012]), ankle) < 0.0125
        self._hold(below | shin, {f"lowerleg01.{side}": 1.0})
