"""Ways over an obstacle and onto one: a run-up, one or two key postures at the obstacle, and how the character goes on.

The network fills the gaps between them. What a way does wrong is summed up with weights, and a search changes the
numbers of its postures until it does as little wrong as it can. The obstacle is `height` high and, if the character
goes over it, `half` deep to both sides of z = 0; one it goes onto begins at z = 0.
"""

import dataclasses
import functools
import time
from collections.abc import Callable

import cma
import numpy as np

from export_motion import SIDES
from motion_bricks.flaws import Watched, unlike
from generated import WORDS
from motion_bricks.network import Gap, Poses, closed
from motion_bricks.postures import Key, postures
from steps import RATE

OVER, ONTO = "over", "onto"
KNEE_HIGH, OVERHEAD = (0.3, 0.45, 0.6, 0.75), (1.05, 1.35, 1.62, 1.9)
"""Heights, in metres, for which it is known where the hips and the feet are at first."""


@dataclasses.dataclass(frozen=True)
class Style:
    """A way to get `OVER` or `ONTO` something by `keys` that depend on its height and half its depth. `ahead` is how
    far from the first posture the hips are when it begins, `behind` how far from the last one when it ends, each with
    by how much it may differ. `lengths` are how many tokens each gap may have and `slowest` how fast the character is
    to go at least."""

    goes: str
    keys: Callable
    ahead: tuple
    behind: tuple
    lengths: tuple
    slowest: float


def trunk(**numbers):
    usual = {
        "hx": (-0.1, 0.07),
        "hy": (0.27, 0.05),
        "hz": (-0.05, 0.08),
        "yaw": (0.0, 10.0),
        "pitch": (25.0, 10.0),
        "roll": (0.0, 10.0),
        "sp": (10.0, 8.0),
        "sr": (0.0, 8.0),
        "sy": (0.0, 8.0),
        "look": (8.0, 6.0),
    }
    return usual | numbers


def leg(side, ahead, aside, turn, knee, foot):
    """A free leg."""
    usual = {"f": (ahead, 20.0), "a": (aside, 12.0), "t": (turn, 10.0), "k": (knee, 18.0), "p": (foot, 12.0)}
    return {side + letter: number for letter, number in usual.items()}


def planted(side, across, beyond, swivel=20.0, yaw=35.0):
    """An arm whose palm is on the obstacle."""
    sign = SIDES[side]
    return {
        f"armx{side}": (sign * across, 0.05),
        f"armz{side}": (beyond, 0.05),
        f"sw{side}": (sign * swivel, 20.0),
        f"hand{side}": (sign * yaw, 18.0),
    }


def swung(side, ahead, aside, bent):
    """A free arm."""
    return {f"af{side}": (ahead, 25.0), f"aa{side}": (aside, 15.0), f"ab{side}": (bent, 20.0)}


def foot(across, up, ahead, pitch, knee):
    """A foot that is planted: where its ankle is and how far its knee points out."""
    return {
        "footx": (across, 0.05),
        "footy": up,
        "footz": ahead,
        "footp": (pitch, 8.0),
        "knee": (knee, 0.2),
    }


def moving(up, ahead, swings=100.0):
    return {"vy": (up, 0.4), "vz": (ahead, 0.35), "swingL": (0.0, swings), "swingR": (0.0, swings)}


def one_hand(height, half):
    """A vault with the left hand on the obstacle and the legs swung past it on the other side."""
    numbers = trunk(hx=(-0.22, 0.08), hy=(0.22, 0.05), yaw=(-8.0, 10.0), pitch=(18.0, 10.0), roll=(-38.0, 10.0))
    numbers |= {"sr": (8.0, 8.0)} | planted("L", 0.24, 0.0, 10.0) | swung("R", 25.0, 10.0, 70.0) | moving(0.3, 3.0)
    numbers |= leg("R", 100.0, 35.0, 0.0, 35.0, 20.0) | leg("L", 70.0, 10.0, 0.0, 80.0, 25.0)
    return (Key(numbers, hands="L", falls=1.0),)


def two_hands(height, half):
    """A vault with both hands on the obstacle and the knees tucked through between them."""
    numbers = trunk(hx=(0.0, 0.03), hy=(0.33, 0.05), hz=(-0.15, 0.08), pitch=(48.0, 10.0), sp=(18.0, 8.0))
    numbers |= planted("L", 0.27, 0.04, 35.0, 20.0) | planted("R", 0.27, 0.04, 35.0, 20.0) | moving(0.3, 2.6)
    numbers |= leg("L", 115.0, 4.0, 0.0, 130.0, 20.0) | leg("R", 110.0, 4.0, 0.0, 125.0, 20.0)
    return (Key(numbers, hands="LR", falls=1.0),)


def leap(height, half):
    """A long stride through the air."""
    rises = max(1.13, height + 0.56) - height
    numbers = trunk(hx=(0.0, 0.03), hy=(rises, 0.06), hz=(-0.02, 0.08), pitch=(20.0, 8.0), sp=(8.0, 6.0))
    numbers |= swung("L", -25.0, 15.0, 80.0) | swung("R", 45.0, 15.0, 85.0) | moving(0.2, 3.1)
    numbers |= leg("L", 85.0, 4.0, 0.0, 30.0, 10.0) | leg("R", -5.0, 25.0, 0.0, 85.0, 30.0)
    return (Key(numbers, falls=1.0),)


def step_over(height, half, lead="L"):
    """The foot on the `lead` side over the obstacle while the other one stands, and then the other way round."""
    follow, sign = "R" if lead == "L" else "L", SIDES[lead]
    usual = {"pitch": (9.0, 6.0), "sp": (6.0, 6.0), "look": (14.0, 8.0)}
    stood = (0.10 - height, 0.008)
    before = trunk(hx=(-0.07 * sign, 0.03), hy=(0.97 - height, 0.04), hz=(-0.20 - half, 0.06), **usual)
    before |= swung(lead, -20.0, 12.0, 25.0) | swung(follow, 25.0, 12.0, 35.0) | moving(0.05, 0.8)
    before |= leg(lead, 98.0, 8.0, 0.0, 70.0, 25.0) | foot(-0.10 * sign, stood, (-0.33 - half, 0.05), 8.0, 0.05)
    behind = trunk(hx=(0.06 * sign, 0.03), hy=(0.98 - height, 0.04), hz=(0.14 + half, 0.06), **usual)
    behind |= swung(lead, 20.0, 12.0, 25.0) | swung(follow, -15.0, 12.0, 35.0) | moving(0.0, 0.9)
    behind |= leg(follow, 50.0, 22.0, 0.0, 100.0, 20.0) | foot(0.10 * sign, stood, (0.34 + half, 0.05), 0.0, 0.05)
    return Key(before, foot=follow), Key(behind, foot=lead)


def climb(height, half):
    """Both hands on the edge with the right foot against the wall, and then the left foot on top between them."""
    hangs, steps = (np.interp(height, OVERHEAD, found) for found in ((1.0, 1.10, 1.24, 1.45), (0.42, 0.6, 0.78, 0.97)))
    usual = {"hx": (0.0, 0.05), "sy": (0.0, 8.0), "yaw": (0.0, 8.0), "roll": (0.0, 8.0), "sr": (0.0, 7.0)}
    caught = trunk(hy=(hangs - height, 0.08), hz=(-0.42, 0.07), pitch=(8.0, 10.0), sp=(12.0, 8.0), **usual)
    caught |= {"look": (-15.0, 10.0)} | moving(1.7, 0.6, 90.0) | leg("L", 35.0, 4.0, 0.0, 60.0, 30.0)
    caught |= planted("L", 0.27, 0.06, 30.0, 20.0) | planted("R", 0.27, 0.06, 30.0, 20.0)
    caught |= foot(-0.13, (steps - height, 0.10), (-0.13, 0.02), -50.0, 0.25)
    pressed = trunk(hy=(0.50, 0.07), hz=(-0.06, 0.09), pitch=(34.0, 10.0), sp=(44.0, 12.0), **usual)
    pressed |= {"look": (0.0, 10.0)} | moving(0.7, 0.9, 90.0) | leg("R", 20.0, 4.0, 0.0, 70.0, 25.0)
    pressed |= planted("L", 0.28, 0.10, 20.0, 20.0) | planted("R", 0.28, 0.10, 20.0, 20.0)
    pressed |= foot(0.16, (0.10, 0.005), (0.20, 0.06), 4.0, 0.35)
    return Key(caught, hands="LR", foot="R"), Key(pressed, hands="LR", foot="L")


def step_up(height, half):
    """The left foot up on the obstacle and the body over it."""
    rises = np.interp(height, KNEE_HIGH, (0.62, 0.53, 0.45, 0.38))
    numbers = trunk(hx=(0.03, 0.03), hy=(rises, 0.05), hz=(-0.12, 0.07))
    numbers |= {"pitch": (22.0, 7.0), "sp": (14.0, 7.0), "look": (8.0, 8.0)} | moving(1.0, 0.9, 90.0)
    numbers |= swung("L", -15.0, 12.0, 30.0) | swung("R", 30.0, 12.0, 40.0) | leg("R", -8.0, 4.0, 0.0, 18.0, 12.0)
    numbers |= foot(0.10, (0.10, 0.005), (0.20, 0.05), 3.0, 0.10)
    return (Key(numbers, foot="L"),)


FLIGHT = (range(6, 10), range(6, 9))
STRIDES = (range(6, 10), range(6, 8), range(6, 10))
STYLES = {
    "one hand": Style(OVER, one_hand, (2.0, 0.35), (1.9, 0.3), FLIGHT, 2.5),
    "two hands": Style(OVER, two_hands, (2.0, 0.35), (1.9, 0.3), FLIGHT, 2.0),
    "leap": Style(OVER, leap, (2.0, 0.35), (1.9, 0.3), FLIGHT, 2.9),
    "step over": Style(OVER, step_over, (1.25, 0.3), (0.95, 0.25), STRIDES, 0.6),
    "step over, right first": Style(
        OVER, functools.partial(step_over, lead="R"), (1.25, 0.3), (0.95, 0.25), STRIDES, 0.6
    ),
    "climb": Style(ONTO, climb, (2.0, 0.35), (1.1, 0.25), (range(6, 11), range(6, 9), range(6, 10)), 0.0),
    "step up": Style(ONTO, step_up, (1.0, 0.35), (0.95, 0.3), (range(6, 11), range(6, 10)), 0.0),
}
WEIGHTS = {
    "unlikely": 0.2,
    "leaps to": 6.0,
    "in the obstacle": 3.0,
    "deepest": 25.0,
    "planted slides": 3.0,
    "in the ground": 20.0,
    "legs cross": 30.0,
    "knees fold": 0.05,
    "thighs fold": 0.03,
    "foot kicks up": 2.5,
    "jolts": 0.08,
    "shakes": 0.05,
    "slow": 3.0,
    "uneven": 3.0,
    "goes back": 10.0,
    "misses": 50.0,
    "takes long": 4.0,
    "unusual": 0.012,
}
"""How much each flaw counts."""
MOST_JOLT = 40.0
FOLDED_KNEE, FOLDED_THIGH = 125.0, 110.0
SLIDES_FREE = 0.03
"""How far a planted hand or foot may move, in metres, before it counts."""
LONGEST = 1.5
"""How many seconds the character may take from the first posture to the end."""
KICKS_UNDER_HIPS = 0.22
HANGS_AT = 0.4
"""How high the ground is to the network, as a share of the obstacle, while the hands carry the character up."""


class Way:
    """A way of a `style` at an obstacle, from the four poses `begins` to the four `ends` of somebody who goes on."""

    def __init__(self, network, style, height, half, begins, ends):
        self.network, self.skeleton = network, network.skeleton
        self.style, self.height, self.half = STYLES[style], height, half
        self.keys = self.style.keys(height, half)
        last, first = begins.hips[-1], ends.hips[0]
        self.begins = begins.moved(-last * [1.0, 0.0, 1.0])
        self.ends = ends.moved(-first * [1.0, 0.0, 1.0])
        usual = [number for key in self.keys for number in key.numbers.values()]
        usual += [self.style.ahead, self.style.behind]
        self.usual, self.spreads = (np.array(column, dtype=float) for column in zip(*usual))

    def split(self, numbers):
        """The numbers of each posture by name, and the last two."""
        found, first = [], 0
        for key in self.keys:
            found.append(dict(zip(key.numbers, numbers[first:])))
            first += len(key.numbers)
        return found, *numbers[first:]

    def gaps(self, numbers):
        """The gaps that the network has to fill, and by how much planted hands and feet miss their places."""
        found, ahead, behind = self.split(numbers)
        poses, misses = zip(*(postures(self.skeleton, *each, self.height) for each in zip(self.keys, found)))
        rises = self.height if self.style.goes == ONTO else 0.0
        begins = self.begins.moved([0.0, 0.0, -ahead])
        ends = self.ends.moved([0.0, rises, poses[-1].hips[-1, 2] + behind])
        row = [begins, *poses, ends]
        gaps = [Gap(*pair, tuple(lengths)) for *pair, lengths in zip(row, row[1:], self.style.lengths)]
        return gaps, max(misses)

    def fill(self, gaps):
        """What the network makes of the gaps. Its ground rises with a character that goes onto something."""
        filled = []
        for index, gap in enumerate(gaps):
            share = 0.0 if self.style.goes == OVER or index == 0 else 1.0 if index == len(gaps) - 1 else HANGS_AT
            down = np.array([0.0, share * self.height, 0.0])
            (made,) = self.network.fill([Gap(gap.before.moved(-down), gap.after.moved(-down), gap.tokens)])
            filled.append(dataclasses.replace(made, poses=made.poses.moved(down)))
        return filled

    def joined(self, gaps, filled):
        """The whole way, and the frames in which the postures begin."""
        parts, helds, count = [], [], 0
        for index, (gap, made) in enumerate(zip(gaps, filled)):
            parts.append(closed(gap, made))
            count += len(parts[-1])
            if index < len(gaps) - 1:
                helds.append(count - 1)
                parts.append(gap.after[1:3])
                count += 2
        return Poses.joined(parts), helds

    def made(self, numbers):
        """The whole way, the frames in which its postures begin, and its flaws."""
        gaps, misses = self.gaps(numbers)
        filled = self.fill(gaps)
        poses, helds = self.joined(gaps, filled)
        flaws = self.flaws(Watched(self.skeleton, poses), helds) | {"misses": misses}
        flaws["unlikely"] = sum(
            unlike(self.skeleton, made.poses.turns[0], gap.before.turns[-1])
            + unlike(self.skeleton, made.poses.turns[-1], gap.after.turns[0])
            for gap, made in zip(gaps, filled)
        )
        flaws["leaps to"] = sum(
            np.linalg.norm(made.poses.hips[0] - gap.before.hips[-1])
            + np.linalg.norm(made.poses.hips[-1] - gap.after.hips[0])
            for gap, made in zip(gaps, filled)
        )
        flaws["unusual"] = (((numbers - self.usual) / self.spreads) ** 2).sum()
        return poses, helds, flaws

    def flaws(self, seen, helds):
        """What `seen` does wrong, by name."""
        onto, hips = self.style.goes == ONTO, seen.places[:, 0]
        front, back = (0.0, np.inf) if onto else (-self.half, self.half)
        depths, deepest = seen.inside(self.height, front, back)
        jolts = seen.jolts()
        speeds = np.diff(hips, axis=0) * RATE
        after = slice(helds[0], None)
        kicks = seen.both("Foot")[after, :, 1] - hips[after, None, 1] + KICKS_UNDER_HIPS
        return {
            "in the obstacle": depths.sum(),
            "deepest": deepest,
            "planted slides": self.slides(seen, helds),
            "in the ground": np.clip(-seen.both("ToeBase")[..., 1].min(axis=1), 0.0, None).sum(),
            "legs cross": seen.crossing().sum(),
            "knees fold": np.clip(seen.knees() - FOLDED_KNEE, 0.0, None).sum(),
            "thighs fold": np.clip(seen.thighs() - FOLDED_THIGH, 0.0, None).sum(),
            "foot kicks up": np.clip(kicks, 0.0, None).sum() if onto else 0.0,
            "jolts": np.clip(jolts.max(axis=0) - MOST_JOLT, 0.0, None).mean(),
            "shakes": jolts.mean(),
            "slow": np.clip(self.style.slowest - speeds[:, 2], 0.0, None).mean(),
            "uneven": np.abs(np.diff(speeds[:, 2])).mean(),
            "goes back": np.clip(-speeds[:, 2], 0.0, None).mean(),
            "takes long": max((len(hips) - helds[0]) / RATE - LONGEST, 0.0),
        }

    def slides(self, seen, helds):
        """How far planted hands and feet are from where they come down, summed up over the time they stay."""
        found, stays = 0.0, 7 if len(self.keys) == 1 else 5
        for key, held in zip(self.keys, helds):
            joints = [f"{WORDS[side]}Hand" for side in key.hands]
            joints += [f"{WORDS[key.foot]}ToeBase"] if key.foot else []
            for name in joints:
                place = seen.places[:, self.skeleton.at(name)]
                off = np.linalg.norm(place[max(held - 2, 0) : held + stays] - place[held], axis=1)
                found += np.clip(off - SLIDES_FREE, 0.0, None).sum()
        return found

    def cost(self, numbers):
        *_, flaws = self.made(numbers)
        return sum(WEIGHTS[name] * flaw for name, flaw in flaws.items())

    def search(self, numbers, seconds, spread=0.25, seed=1):
        """Numbers near `numbers` with the fewest flaws that are found in that many `seconds`."""
        ends = time.monotonic() + seconds
        options = {"popsize": 12, "verbose": -9, "seed": seed}
        search = cma.CMAEvolutionStrategy((numbers - self.usual) / self.spreads, spread, options)
        while time.monotonic() < ends:
            tried = search.ask()
            search.tell(tried, [self.cost(self.usual + self.spreads * each) for each in tried])
        best = self.usual + self.spreads * search.result.xbest
        return min(best, numbers, key=self.cost)
