"""Writes the motion of a character that a player steers as `roaming.mdca`.

    python export_roaming.py --body ../../data/creator/body.mdca --captures cmu_2020.h5 \
        --model humanoid_CMU_V2020.xml --styles roam/clips/100style --out ../../data/creator

`--styles` has the takes of 100STYLE as `md motion prepare --longest 100000` writes them. A stretch is motion to be
searched for the moment that goes on best; an action is performed from its start to its end. `roaming.py` says how a
frame tells where the character goes. Finger poses are not part of it.
"""

import argparse
import dataclasses
import functools
import multiprocessing
import pathlib

import h5py
import mujoco
import numpy as np

from clip_takes import ClipTake
from container import ArrayWriter, read_arrays
from export_motion import Capture, Retargeter, Take, skin_of
from footfalls import calmed, footfalls, settled, stances, step_over
from grasp import Hand, hand_poses
from limits import JointLimits
from moves import Poser
from obstacle_moves import ObstaclePoser, climb
from rising import rise
from roaming import Styled, looped, roam
from roaming_file import Landmarks, Part, write_roaming
from steps import RATE
from vaulting import Vaulter

SHORTEST_FLIGHT = 4
STANDS_AT = -0.2
"""How far under where they are at rest the hips of someone who gets up are when they stand, in leg lengths."""
CMU = "CMU_"


@dataclasses.dataclass(frozen=True)
class Stretch:
    """The part from `start` to `end`, in seconds, of a take of 100STYLE or a capture of CMU, whose names begin so."""

    take: str
    tag: str = "go"
    start: float = 0.0
    end: float | None = None
    leans: float = 0.0
    """By how many degrees the person in a take of 100STYLE leans too far ahead."""
    settles: tuple = ()
    """From when to when, in seconds, the arms swing to where they come to rest, whatever else they do meanwhile."""


@dataclasses.dataclass(frozen=True)
class Loop:
    """A part of a take, from `shortest` to `longest` seconds long, to be gone on with: a stride, or how somebody
    stands."""

    take: str
    shortest: float
    longest: float
    tag: str = "go"
    start: float = 0.0
    end: float | None = None
    leans: float = 0.0
    name: str = "stride"


@dataclasses.dataclass(frozen=True)
class Action:
    """What a CMU capture shows from `start` to `end`, in seconds; it goes over to others from `after` seconds on."""

    name: str
    capture: str
    start: float
    end: float
    after: float
    calms: float = 0.0
    """How much of what the arms do gives way to what they do in `STRIDE`."""


@dataclasses.dataclass(frozen=True)
class Rise:
    """Somebody who gets up from the ground from `start` to `end`, in seconds, of a CMU capture."""

    name: str
    capture: str
    start: float
    end: float


@dataclasses.dataclass(frozen=True)
class Posed:
    """A move of `obstacle_moves.py`."""

    name: str


WALKS = (
    *(f"016_{take}" for take in (*range(11, 35), 47, 58)),
    *("143_14", "143_39", "143_40"),
)
RUNS = (
    *(f"016_{take}" for take in range(35, 58) if take != 47),
    *("035_18", "035_21", "035_24", "143_04", "143_42"),
)
"""Takes of people who carry themselves alike: whoever changes from one to another in the middle of a stride still
looks like the same person."""
FIDGETS = {"016_33": (1.45, 2.15), "016_34": (1.3, 2.0), "016_57": (1.25, 2.0)}
"""When people who have just stopped lift an arm for no reason that a character has."""
STRETCHES = (
    *(Stretch(f"CMU_{take}", settles=FIDGETS.get(take, ())) for take in (*WALKS, *RUNS)),
    Stretch("Neutral_BW", end=50.0),
    Stretch("Neutral_SW", end=50.0),
    Stretch("Neutral_SR"),
    Stretch("Neutral_BR", end=40.0),
    Stretch("Crouched_FW", "crouch", end=50.0),
    Stretch("Crouched_BW", "crouch", end=30.0),
    Stretch("Crouched_SW", "crouch", end=40.0),
    Stretch("Crouched_TR1", "crouch", end=45.0),
    Stretch("Crouched_ID", "crouch", end=10.0),
)
LOOPS = (
    *(Loop(f"CMU_{take}", 0.85, 1.5) for take in ("016_15", "016_47", "016_21")),
    *(Loop(f"CMU_{take}", 0.55, 0.95) for take in ("016_35", "035_18", "035_24", "016_45")),
    Loop("Neutral_ID", 8.0, 13.0, name="stand"),
)
STRIDE = Stretch("CMU_035_24")
"""Whoever runs over something holds the arms as somebody does here who only runs."""
POSED = (Posed("climb"),)
ACTIONS = (
    Action("leap", "CMU_049_04", 0.0, 1.95, 0.25, calms=0.7),
    Action("leap", "CMU_049_05", 0.0, 1.25, 0.25, calms=0.7),
    Action("vault", "CMU_049_05", 0.0, 1.25, 0.25, calms=0.7),
    Action("leap and stop", "CMU_127_21", 0.0, 2.9, 1.0),
    Action("leap and stop", "CMU_127_22", 0.0, 2.9, 1.0),
    Action("step over", "CMU_143_15", 0.0, 2.7, 0.3),
    Action("step over", "CMU_143_15", 2.7, 5.75, 0.3),
    Action("hop", "CMU_016_03", 0.15, 3.25, 0.8),
    Action("hop ahead", "CMU_016_09", 1.6, 4.0, 0.6),
    Action("hop ahead", "CMU_013_13", 1.0, 3.6, 0.6),
    Action("roll", "CMU_127_24", 0.0, 2.7, 1.0),
    Action("roll", "CMU_128_11", 0.0, 3.1, 1.2),
    Action("slide", "CMU_128_09", 0.0, 1.3, 0.4),
)
RISES = (
    Rise("rise from the front", "CMU_140_01", 0.9, 5.6),
    Rise("rise from the front", "CMU_139_17", 1.0, 5.9),
    Rise("rise from the back", "CMU_140_08", 0.8, 5.9),
    Rise("rise from the back", "CMU_140_09", 0.4, 4.3),
)


@dataclasses.dataclass(frozen=True)
class Sources:
    body: pathlib.Path
    captures: pathlib.Path
    model: pathlib.Path
    styles: pathlib.Path


@functools.lru_cache(maxsize=1)
def rig_of(path):
    """The retargeter onto the rig of the body at `path`, the names of its muscles and its skin."""
    body = read_arrays(path)
    names = bytes(body["joints"][:, 0]).decode().split("\n")
    parents, rest = body["jointParents"][:, 0].astype(int), body["jointTemplate"].astype(float)
    limits = JointLimits(names, rest)
    skin = skin_of(body)
    hands = hand_poses(Hand(limits, names, *skin))
    muscles = bytes(body["muscles"][:, 0]).decode().split("\n")
    return Retargeter(names, parents, rest, limits, hands), muscles, skin


def flight(take):
    """The first moment of the longest time neither foot stands, and the first after it."""
    flies = ~(take.steps["L"].stands | take.steps["R"].stands)
    edges = np.flatnonzero(np.diff(np.concatenate([[0], flies.astype(int), [0]])))
    first, last = max(zip(edges[::2], edges[1::2]), key=lambda pair: pair[1] - pair[0])
    if last - first < SHORTEST_FLIGHT:
        raise ValueError("nobody jumps in this take")
    return int(first), int(last)


def taken(sources, wanted):
    """The take that `wanted` is from, from its start to its end."""
    name = wanted.capture if isinstance(wanted, (Action, Rise)) else wanted.take
    if not name.startswith(CMU):
        take = ClipTake(sources.styles / f"{name}_0.clip.json", wanted.start, wanted.end)
        return take.straighten(wanted.leans).look_ahead()
    with h5py.File(sources.captures, "r") as file:
        model = mujoco.MjModel.from_xml_path(str(sources.model))
        shown = file[name].attrs
        end = (shown["num_steps"] - 2) * shown["dt"] if wanted.end is None else wanted.end
        return Capture(file, model, Take(name, wanted.start, end))


def standing(take):
    """Frame by frame whether the left foot stands and whether the right one does."""
    return np.stack([take.steps[side].stands for side in "LR"], axis=1)


def stride_of(sources):
    """Somebody who runs, and when their feet stand."""
    retargeter, muscles, _ = rig_of(sources.body)
    take = taken(sources, STRIDE)
    return roam(retargeter, take, muscles, Styled(arms_in=4.0)), standing(take)


def exported(job):
    """The motion of a stretch or an action, for an action its `Landmarks`, and its credit."""
    sources, wanted = job
    if isinstance(wanted, Posed):
        posed = ObstaclePoser(Poser(sources.body.parent)).play({"climb": climb}[wanted.name]())
        return posed.motion, Landmarks(posed.frames, posed.height, posed.front, posed.holds), None
    retargeter, muscles, skin = rig_of(sources.body)
    take = taken(sources, wanted)
    if isinstance(wanted, Rise):
        motion = rise(retargeter, take, muscles, skin, Styled(arms_in=4.0))
        stands = int(np.flatnonzero(motion.pelvis[:, 1] < STANDS_AT)[-1]) + 1
        return motion, Landmarks((stands, stands, stands, len(motion) - 2), 0.0), take.credit
    is_captured = isinstance(take, Capture)
    motion = roam(retargeter, take, muscles, Styled(arms_in=4.0) if is_captured else Styled())
    if isinstance(wanted, Loop):
        return looped(motion, wanted.shortest, wanted.longest), None, take.credit
    if not isinstance(wanted, Action):
        return settled(motion, retargeter.names, *wanted.settles) if wanted.settles else motion, None, take.credit
    if wanted.name == "step over":
        step = step_over(motion, standing(take))
        last = min(step.stands + int(round(wanted.after * RATE)), len(motion) - 2)
        frames = (step.leaves, step.touches, step.stands, last)
        return motion, Landmarks(frames, step.height, step.front, room=step.room), take.credit
    leaves, lands = flight(take)
    if wanted.calms:
        motion = calmed(motion, standing(take), leaves, *stride_of(sources), retargeter.names, wanted.calms)
    last = min(lands + int(round(wanted.after * RATE)), len(motion) - 2)
    if wanted.name == "vault":
        side = "LR"[footfalls(stances(standing(take)), leaves)[0]]
        return *Vaulter(Poser(sources.body.parent)).vaulted(motion, side, leaves, lands, last), take.credit
    soles = np.minimum(motion.ankles[:, 1], motion.ankles[:, 4])[leaves:lands].max()
    return motion, Landmarks((leaves, lands, lands, last), float(soles)), take.credit


def name_of(wanted):
    """What a developer finds `wanted` by."""
    if isinstance(wanted, Action):
        return f"{wanted.name} {wanted.capture}" + (f" from {wanted.start:g} s" if wanted.start else "")
    if isinstance(wanted, Rise):
        return f"{wanted.name} {wanted.capture}"
    if isinstance(wanted, Loop):
        return f"{wanted.name} {wanted.take}"
    return wanted.name if isinstance(wanted, Posed) else wanted.take


def part_of(wanted, motion, marks):
    """The part of the file that `wanted` is, with its `motion` and, for an action, its landmarks."""
    if marks is None:
        return Part(name_of(wanted), motion, tag=wanted.tag, loops=isinstance(wanted, Loop))
    return Part(name_of(wanted), motion, action=wanted.name, marks=marks)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("body", "captures", "model", "styles", "out"):
        parser.add_argument(f"--{name}", type=pathlib.Path, required=True)
    options = parser.parse_args()
    sources = Sources(options.body, options.captures, options.model, options.styles)
    wanted = STRETCHES + LOOPS + ACTIONS + RISES + POSED
    with multiprocessing.Pool() as pool:
        found = pool.map(exported, [(sources, each) for each in wanted], chunksize=1)
    parts = [part_of(each, motion, marks) for each, (motion, marks, _) in zip(wanted, found)]
    writer = ArrayWriter()
    write_roaming(parts, [credit for _, _, credit in found], rig_of(options.body)[0].names, writer)
    writer.write(options.out / "roaming.mdca")
    count = sum(len(part.motion) for part in parts)
    print(f"{count} frames, {count / RATE / 60:.1f} minutes")
    for part in parts:
        if part.loops:
            speed = np.hypot(part.motion.travel[:, 0], part.motion.travel[:, 2]).mean()
            print(f"loop ({part.name}): {len(part.motion) / RATE:.2f} s, {speed:.2f} leg lengths a second")
        if part.action:
            leaves, lands, _, last = part.marks.frames
            print(f"{part.name}: leaves {leaves}, lands {lands}, last {last}, {part.marks.height:.2f} legs high")


if __name__ == "__main__":
    main()
