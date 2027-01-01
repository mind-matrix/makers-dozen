"""Strides that go on for ever, and how a character goes from one to another or to standing still."""

import dataclasses

import numpy as np

from motion_bricks.flaws import Watched, unlike
from motion_bricks.network import POSES, Gap, Poses, closed, headings, length_of
from steps import RATE

ROUNDS = 16
"""How often a stride is made again out of itself."""
SETTLES = 4
"""After how many of these it is good enough to be looked at."""
TAKES_OFF = 0.12
"""How fast a foot that stands may slide, in metres a second, before it counts."""
PACE_HALVES_IN = ((0.0, 0.2), (1.5, 0.26), (3.0, 0.32))
"""In how many seconds half of a change of speed, in metres a second, is done when a player asks for it."""
TURN_HALVES_IN = 0.18
LEADS, TRAILS = 10, 26
"""How many frames of what comes before and after a change belong to it."""
KNEE_ROOM, JOLT_ROOM = 0.03, 8.0
"""How much higher a knee may get, in metres, and how much harder a joint may jolt in a change than in the strides."""


@dataclasses.dataclass(frozen=True)
class Stride:
    """One stride: after it everything begins again turned to the left by `turn`, in radians, and moved by `gone`.
    Somebody who stands has none."""

    poses: Poses
    turn: float = 0.0
    gone: np.ndarray | None = None

    @property
    def speed(self):
        return 0.0 if self.gone is None else float(np.hypot(self.gone[0], self.gone[2])) * RATE / len(self.poses)

    def repeated(self, times):
        rounds = [self.poses]
        for _ in range(times - 1):
            rounds.append(rounds[-1].turned(self.turn, to=self.gone))
        return Poses.joined(rounds)


def over_origin(poses, frame):
    return poses.moved(-poses.hips[frame] * [1.0, 0.0, 1.0])


def sliding(skeleton, places, contacts):
    """How far feet slide, in metres, while the network has them stand."""
    found = 0.0
    for column, name in enumerate(("LeftFoot", "LeftToeBase", "RightFoot", "RightToeBase")):
        speed = np.linalg.norm(np.diff(places[:, skeleton.at(name)][:, [0, 2]], axis=0), axis=1) * RATE
        stands = np.clip(2.0 * np.minimum(contacts[1:, column], contacts[:-1, column]) - 1.0, 0.0, 1.0)
        found += (stands * np.clip(speed - TAKES_OFF, 0.0, None)).sum() / RATE
    return found


def settled(network, poses, tokens, metres, turn=0.0):
    """The stride of `metres` along a bend to the left by `turn` radians that the network goes on with from four
    `poses` of somebody else's until it has become its own, and its cost."""
    skeleton, count = network.skeleton, length_of(tokens) + 2
    chord = metres * (np.sin(0.5 * turn) / (0.5 * turn) if abs(turn) > 1e-6 else 1.0)
    gone = np.array([np.sin(0.5 * turn), 0.0, np.cos(0.5 * turn)]) * chord
    best = None
    for index in range(ROUNDS):
        poses = over_origin(poses, -1)
        gap = Gap(poses, poses.turned(turn, to=gone), (tokens,))
        (made,) = network.fill([gap])
        stride = Stride(Poses.joined([poses, closed(gap, made)[1:]])[:count], turn, gone)
        twice = stride.repeated(2)
        seen = Watched(skeleton, twice)
        contacts = np.concatenate([np.repeat(made.contacts[:1], POSES - 1, axis=0), made.contacts])[:count]
        unlikely = unlike(skeleton, made.poses.turns[-1], gap.after.turns[0])
        unlikely += unlike(skeleton, made.poses.turns[0], gap.before.turns[-1])
        cost = unlikely / 8 + seen.jolts().max(axis=0).mean() / 25
        cost += 6.0 * sliding(skeleton, seen.places[:count], contacts) + seen.crossing().sum()
        if index >= SETTLES and (best is None or cost < best[1]):
            best = stride, cost
        begins = count // 2 + index % 3 * 2
        facing = np.angle(np.exp(1j * headings(skeleton, seen.places[begins : begins + count])).mean())
        poses = over_origin(twice[begins : begins + POSES], -1).turned(0.5 * turn - facing)
    return best


def best_stride(network, stride, tokens, metres, turn=0.0):
    """The best of those that `settled` finds from three moments of `stride`."""
    whole, count = stride.repeated(3), len(stride.poses)
    starts = [count + third * count // 3 for third in range(3)]
    return min((settled(network, whole[at : at + POSES], tokens, metres, turn) for at in starts), key=lambda e: e[1])[0]


def asked_way(slow, fast, turn, frames):
    """Where somebody is, frame by frame, whose player asks for the speed `fast` after a `turn` while the character goes
    ahead at the speed `slow`, and which way the character faces."""

    def nears(from_goal, half_life):
        rate = 2.0 * np.log(2.0) / half_life
        return from_goal * (1.0 + rate * times) * np.exp(-rate * times)

    times = np.arange(frames) / RATE
    half_life = np.interp(abs(fast - slow), *zip(*PACE_HALVES_IN))
    wanted = np.array([np.sin(turn), np.cos(turn)]) * fast
    speeds = wanted + np.stack([nears(off, half_life) for off in np.array([0.0, slow]) - wanted], axis=1)
    places = np.concatenate([[[0.0, 0.0]], np.cumsum(0.5 * (speeds[1:] + speeds[:-1]) / RATE, axis=0)])
    return places, turn + nears(-turn, TURN_HALVES_IN)


class Changes:
    """Makes changes from one of the strides to another one, by what each is called."""

    def __init__(self, network, strides):
        self.network, self.skeleton, self.strides = network, network.skeleton, strides
        self.seen = {}
        for name, stride in strides.items():
            watched = Watched(self.skeleton, stride.repeated(6) if stride.gone is not None else stride.poses)
            knee = watched.both("Shin")[..., 1].max()
            self.seen[name] = watched.poses, watched.jolts().max(axis=0), knee

    def best(self, before, after, turn, begins, lengths, stretches):
        """The best way from the frame `begins` of a stride on into another, after a turn to the left by `turn` radians:
        gaps of several `lengths`, in tokens, and as long as the player's wish has them or longer by `stretches`."""
        other = self.strides[after]
        moments = range(0, len(other.poses), 3) if other.gone is not None else [0]
        tried = [
            self.change(before, after, turn, begins, moment, tokens, stretch)
            for tokens in lengths
            for moment in moments
            for stretch in stretches
        ]
        return min(tried, key=lambda each: each[1])[0]

    def change(self, before, after, turn, begins, moment, tokens, stretch):
        """A change and its cost."""
        skeleton = self.skeleton
        first, last = self.first(before, begins), self.first(after, moment)
        whole = self.seen[before][0]
        whole = over_origin(whole, first)
        frames = length_of(tokens)
        places, facing = asked_way(self.strides[before].speed, self.strides[after].speed, turn, frames)
        places = places * np.linspace(1.0, stretch, frames)[:, None]
        goal = np.array([places[-1, 0], 0.0, places[-1, 1]])
        onward = over_origin(self.seen[after][0], last).turned(turn, to=goal)
        gap = Gap(whole[first + 1 - POSES : first + 1], onward[last : last + POSES], (tokens,))
        (made,) = self.network.fill([gap])
        leads, trails = whole[first + 1 - LEADS : first + 1], onward[last + 1 : last + TRAILS]
        poses = Poses.joined([leads, closed(gap, made)[1:], trails])
        seen, span = Watched(skeleton, poses), slice(LEADS - 1, LEADS - 1 + frames)
        quiet = np.maximum(self.seen[before][1], self.seen[after][1]) + JOLT_ROOM
        knee = max(self.seen[before][2], self.seen[after][2]) + KNEE_ROOM
        jolts = seen.jolts()[LEADS - 4 : LEADS + 1 + frames].max(axis=0)
        off_way = np.linalg.norm(seen.places[span, 0][:, [0, 2]] - places, axis=1).mean()
        faces = np.angle(np.exp(1j * (headings(skeleton, seen.places)[span] - facing)))
        cost = unlike(skeleton, made.poses.turns[-1], gap.after.turns[0]) / 12
        cost += unlike(skeleton, made.poses.turns[0], gap.before.turns[-1]) / 12
        cost += 6.0 * np.linalg.norm(made.poses.hips[-1] - gap.after.hips[0])
        cost += 4.5 * sliding(skeleton, seen.places[span], made.contacts)
        cost += np.clip(jolts - quiet, 0.0, None).mean() / 9 + 5.0 * off_way + 1.5 * np.abs(faces).mean()
        cost += 30.0 * seen.crossing().sum() + 0.05 * np.clip(seen.knees() - 120.0, 0.0, None).sum()
        cost += 8.0 * np.clip(seen.both("Shin")[span][..., 1].max(axis=1) - knee, 0.0, None).sum()
        cost += 0.8 * frames / RATE + np.abs(np.diff(seen.places[:, 0, 1], n=2))[span].mean() * RATE**2 / 12
        return poses, cost

    def first(self, name, moment):
        """The frame of the repeated stride, or of somebody who stands, in which `moment` is."""
        stride = self.strides[name]
        return LEADS if stride.gone is None else len(stride.poses) + moment
