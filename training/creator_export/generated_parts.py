"""The parts of the motion of a character that a player steers that a network made.

What a take is, its `about` tells:

    name    what developers find it by
    kind    one of `KINDS`
    pace    "walk" or "run", for a stride and for what goes from one pace, or from standing, to another
    turn, gone
            how far the character turned to the left when a stride begins again, in radians, and where it is then
    height, front
            how high the obstacle is that it was made at, and where along z its front, in metres
    held, hands
            the last frame in which a hand comes down on the obstacle, and which hands do, of "LR"
"""

import dataclasses

import numpy as np

from footfalls import step_over
from generated import WORDS, MadeTake, soles_of
from moves import facing
from roaming import looped, roam
from roaming_file import Hold, Landmarks, Part
from steps import RATE

KINDS = ("stride", "change", "leap", "vault", "step over", "climb", "step up")
ON_TOP = ([0.0, -1.0, 0.0], [0.0, 0.0, 1.0])
"""Which way a palm looks and its fingers point on top of an obstacle."""
PALM_OVER_TOP = 0.012
PALM_FROM_WRIST = 0.07
STAYS_WITHIN = 0.07
"""How far a hand moves at most while it is on an obstacle, in metres."""
LEAST_BEYOND = 0.05
"""How far behind the front of something it climbs onto a character puts its palms at least, in metres."""
LANDS_FOR = 0.25
STEPS_ON_FOR = 0.3
"""For how many seconds the character goes on by itself after a flight and after a step over something."""
ROUNDS = 3
"""How often a stride is repeated, for its middle to have a past and a future."""


@dataclasses.dataclass(frozen=True)
class Treads:
    """A foot stands whose sole is lower than `low`, in metres, and whose toes or heel are slower than `slow`, in metres
    a second."""

    low: float
    slow: float


WALKS, RUNS = Treads(0.035, 0.9), Treads(0.035, 1.6)
FLIES = Treads(0.045, 1.7)
STEPS_OVER = Treads(0.035, 1.1)


def speeds(places, axes):
    return np.linalg.norm(np.gradient(places[..., axes], axis=0), axis=-1) * RATE


class PartMaker:
    """Makes takes into parts with the `poser` of the template body, for bodies with `muscles`."""

    def __init__(self, rig_map, poser, muscles):
        self.map, self.poser, self.muscles = rig_map, poser, muscles
        self.skeleton = rig_map.skeleton
        self.scale = poser.leg / self.skeleton.leg

    def part(self, made):
        """The part that the take `made` is."""
        kind, name = made.about["kind"], made.about["name"]
        if kind == "stride":
            return Part(name, self.stride(made), tag="go", loops=True)
        if kind == "change":
            stands = self.stands(made, RUNS if made.about["pace"] == "run" else WALKS)
            return Part(name, self.roamed(MadeTake(self.map, made.turns, made.hips, stands)), tag="go")
        makes = {"step over": self.stepped_over, "climb": self.climbed, "step up": self.stepped_up}
        motion, marks = makes.get(kind, self.flown)(made)
        return Part(name, motion, action="climb" if kind == "step up" else kind, marks=marks)

    def roamed(self, take):
        return roam(self.poser.retargeter, take, self.muscles)

    def joints(self, places, name):
        """Where the joint `name` of both sides is, by frame."""
        return np.stack([places[:, self.skeleton.at(word + name)] for word in WORDS.values()], axis=1)

    def stands(self, made, treads):
        """Frame by frame whether the left foot stands on the ground and whether the right one does."""
        places = self.skeleton.places(made.turns, made.hips)
        level = [0, 2]
        slowest = np.minimum(*(speeds(self.joints(places, name), level) for name in ("ToeBase", "Foot")))
        return (soles_of(self.skeleton, made.turns, places) < treads.low) & (slowest < treads.slow)

    def stride(self, made):
        turn, gone = made.about["turn"], np.array(made.about["gone"])
        turned = np.array([[np.cos(turn), 0.0, np.sin(turn)], [0.0, 1.0, 0.0], [-np.sin(turn), 0.0, np.cos(turn)]])
        turns, hips = [made.turns], [made.hips]
        for _ in range(ROUNDS - 1):
            turns.append(turned @ turns[-1])
            hips.append(hips[-1] @ turned.T + gone)
        whole = dataclasses.replace(made, turns=np.concatenate(turns), hips=np.concatenate(hips))
        stands = self.stands(whole, RUNS if made.about["pace"] == "run" else WALKS)
        seconds = len(made.hips) / RATE
        motion = self.roamed(MadeTake(self.map, whole.turns, whole.hips, stands))
        return looped(motion, seconds - 1 / RATE, seconds + 1 / RATE)

    def flown(self, made):
        """A leap or a vault: a stride without a foot on the ground."""
        about, stands = made.about, self.stands(made, FLIES)
        take = MadeTake(self.map, made.turns, made.hips, stands)
        motion, flies = self.roamed(take), ~stands.any(axis=1)
        leaves = lands = about["held"]
        while leaves > 0 and flies[leaves - 1]:
            leaves -= 1
        while lands < len(flies) - 1 and flies[lands]:
            lands += 1
        last = min(lands + int(LANDS_FOR * RATE), len(motion) - 2)
        soles = float(motion.ankles[leaves:lands, [1, 4]].min(axis=1).max())
        marks = Landmarks((leaves, lands, lands, last), soles, height=about["height"] / take.leg)
        if about["kind"] == "leap":
            return motion, marks
        hips = self.middle(take)
        front = (about["front"] - hips[leaves, 2]) / take.leg
        holds = self.holds(about, take, hips[about["held"], 0])
        return motion, dataclasses.replace(marks, front=front, holds=holds)

    def stepped_over(self, made):
        stands = self.stands(made, STEPS_OVER)
        motion = self.roamed(MadeTake(self.map, made.turns, made.hips, stands))
        step = step_over(motion, stands)
        last = min(step.stands + int(STEPS_ON_FOR * RATE), len(motion) - 2)
        frames = step.leaves, step.touches, step.stands, last
        height = made.about["height"] / self.skeleton.leg
        return motion, Landmarks(frames, step.height, step.front, room=step.room, height=height)

    def climbed(self, made):
        """Onto an edge that the hands hold."""
        top, places = made.about["height"], self.skeleton.places(made.turns, made.hips)
        soles, toes = soles_of(self.skeleton, made.turns, places), self.joints(places, "ToeBase")
        speed = speeds(toes, [0, 1, 2])
        on_top = (np.abs(soles - top) < 0.045) & (toes[..., 2] > -0.03) & (speed < 0.9)
        stands = ((soles < 0.04) & (speed < 1.9)) | on_top
        above = soles > 0.5 * top
        take, motion = self.risen(made, stands, above, top)
        leaves = int(np.flatnonzero((stands & ~above).any(axis=1))[-1]) + 1
        ups = [np.flatnonzero((stands & above)[:, foot]) for foot in range(2)]
        lands = min(int(up[0]) for up in ups if len(up))
        last = len(motion) - 3
        up = min(max(int(up[0]) if len(up) else last - 1 for up in ups), last - 1)
        marks = self.onto(take, (leaves, lands, up, last), top)
        holds = self.holds(made.about, take, 0.0)
        return self.sunk(motion, leaves, lands, top), dataclasses.replace(marks, holds=holds)

    def stepped_up(self, made):
        """Onto something knee-high, one foot after the other."""
        top, places = made.about["height"], self.skeleton.places(made.turns, made.hips)
        soles, toes = soles_of(self.skeleton, made.turns, places), self.joints(places, "ToeBase")
        slowest = np.minimum(*(speeds(each, [0, 1, 2]) for each in (toes, self.joints(places, "Foot"))))
        stands = (slowest < 1.0) & ((soles < 0.035) | ((np.abs(soles - top) < 0.045) & (toes[..., 2] > 0.0)))
        above = soles > 0.7 * top
        take, motion = self.risen(made, stands, above, top)
        up, down, count = stands & above, stands & ~above, len(motion)
        first = [int(np.argmax(up[:, foot])) if up[:, foot].any() else count for foot in range(2)]
        lead = int(np.argmin(first))
        leaves = int(np.flatnonzero(down[: first[lead], lead])[-1]) + 1
        other = first[1 - lead] if first[1 - lead] < count else count - 5
        last = min(other + 2, count - 3)
        other = min(other, last - 1)
        lands = min(int(np.flatnonzero(down[:, 1 - lead])[-1]) + 5, other)
        return self.sunk(motion, leaves, lands, top), self.onto(take, (leaves, lands, other, last), top)

    def risen(self, made, stands, above, top):
        """The take and its motion, in which feet that are `above` stand on something as high as `top`."""
        take = MadeTake(self.map, made.turns, made.hips, stands, np.where(above, top, 0.0))
        return take, self.roamed(take)

    def onto(self, take, frames, top):
        height = top / take.leg
        return Landmarks(frames, height, -self.middle(take)[frames[0], 2] / take.leg, height=height)

    def sunk(self, motion, leaves, lands, top):
        """`motion` without the height that the character gains between `leaves` and `lands`."""
        share = np.clip((np.arange(len(motion)) - leaves) / (lands - leaves), 0.0, 1.0)
        gains = top / self.skeleton.leg * share * share * (3.0 - 2.0 * share)
        pelvis, ankles = motion.pelvis.copy(), motion.ankles.copy()
        pelvis[:, 1] -= gains
        ankles[:, [1, 4]] -= gains[:, None]
        return dataclasses.replace(motion, pelvis=pelvis, ankles=ankles)

    @staticmethod
    def middle(take):
        return 0.5 * (take.place("lfemur") + take.place("rfemur"))

    def holds(self, about, take, across):
        """The holds of both hands on the obstacle, or None for one that touches nothing, for a character whose middle
        is at `across`."""
        held = about["held"] + 1
        return tuple(self.hold(about, take, side, held, across) if side in about["hands"] else None for side in WORDS)

    def hold(self, about, take, side, held, across):
        joint = self.skeleton.at(f"{WORDS[side]}Hand")
        stays = np.linalg.norm(take.places[:, joint] - take.places[held, joint], axis=1) < STAYS_WITHIN
        first = last = held
        while first > 0 and stays[first - 1]:
            first -= 1
        while last < len(stays) - 1 and stays[last + 1]:
            last += 1
        out = np.array([PALM_FROM_WRIST if side == "L" else -PALM_FROM_WRIST, 0.0, 0.0])
        palm = take.places[held, joint] + take.poses[held, joint] @ out
        beyond = palm[2] - about["front"]
        if about["kind"] == "climb":
            beyond = max(beyond * self.scale, LEAST_BEYOND) / self.scale
        place = np.array([palm[0] - across, 0.0, beyond]) * self.scale
        word = WORDS[side].lower()
        wrist = facing(place + [0.0, PALM_OVER_TOP, 0.0], *ON_TOP) @ self.poser.points[f"{word}-palm"][1].undone()
        lies = (wrist.place - place) / self.poser.leg
        return Hold(first, last, place[0] / self.poser.leg, place[2] / self.poser.leg, lies, wrist.turn.as_quat())
