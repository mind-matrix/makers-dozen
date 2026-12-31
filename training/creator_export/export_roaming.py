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
from grasp import Hand, hand_poses
from limits import JointLimits
from moves import Poser
from obstacle_moves import ObstaclePoser, climb, vault
from rising import rise
from roaming import Styled, looped, roam
from roaming_file import Landmarks, Part, write_roaming
from steps import RATE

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


@dataclasses.dataclass(frozen=True)
class Loop:
    """A stride of a CMU capture to be gone on with, from `shortest` to `longest` seconds long."""

    take: str
    shortest: float
    longest: float
    tag: str = "go"


@dataclasses.dataclass(frozen=True)
class Action:
    """What a CMU capture shows from `start` to `end`, in seconds; it goes over to others from `after` seconds on."""

    name: str
    capture: str
    start: float
    end: float
    after: float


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
    *("007_01", "007_06", "008_01", "008_03", "143_14", "143_15", "143_32"),
    *(f"016_{take}" for take in (*range(11, 35), 47, 58)),
    *(f"069_{take:02}" for take in (1, 3, 5, *range(16, 34))),
)
RUNS = (
    *(f"016_{take}" for take in range(35, 58) if take != 47),
    *(f"009_{take:02}" for take in (1, 5, 9)),
    *(f"035_{take}" for take in (18, 21, 24)),
    *(f"127_{take:02}" for take in (3, 6, *range(9, 19))),
    *("139_12", "139_13", "143_02", "143_03", "143_04", "143_42"),
)
STRETCHES = (
    *(Stretch(f"CMU_{take}") for take in (*WALKS, *RUNS)),
    Stretch("CMU_069_07", end=25.0),
    Stretch("CMU_069_12", end=25.0),
    Stretch("CMU_069_36", end=25.0),
    Stretch("CMU_069_43", end=25.0),
    Stretch("CMU_143_39"),
    Stretch("CMU_143_40"),
    Stretch("Neutral_FW", end=40.0),
    Stretch("Neutral_BW", end=50.0),
    Stretch("Neutral_SW", end=50.0),
    Stretch("Neutral_FR", end=30.0),
    Stretch("Neutral_SR"),
    Stretch("Neutral_BR", end=40.0),
    Stretch("Neutral_ID"),
    Stretch("Neutral_TR1", end=70.0),
    Stretch("StartStop_FW", end=40.0, leans=10.0),
    Stretch("StartStop_FR", end=30.0, leans=10.0),
    Stretch("StartStop_BW", end=30.0, leans=10.0),
    Stretch("StartStop_SW", end=30.0, leans=10.0),
    Stretch("Crouched_FW", "crouch", end=50.0),
    Stretch("Crouched_BW", "crouch", end=30.0),
    Stretch("Crouched_SW", "crouch", end=40.0),
    Stretch("Crouched_TR1", "crouch", end=45.0),
    Stretch("Crouched_ID", "crouch", end=10.0),
)
LOOPS = (
    *(Loop(f"CMU_{take}", 0.85, 1.5) for take in ("016_14", "016_15", "016_47", "007_01", "008_03", "016_21")),
    *(Loop(f"CMU_{take}", 0.55, 0.95) for take in ("016_37", "016_35", "035_18", "009_01", "016_45", "127_06")),
)
POSED = (Posed("vault"), Posed("climb"))
ACTIONS = (
    Action("leap", "CMU_127_25", 0.0, 1.8, 0.25),
    Action("leap", "CMU_127_26", 0.0, 2.0, 0.25),
    Action("leap", "CMU_127_27", 0.0, 2.0, 0.25),
    Action("leap", "CMU_127_28", 0.0, 1.7, 0.25),
    Action("leap and stop", "CMU_127_21", 0.0, 2.9, 1.0),
    Action("leap and stop", "CMU_127_22", 0.0, 2.9, 1.0),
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


def exported(job):
    """The motion of a stretch or an action, for an action its `Landmarks`, and its credit."""
    sources, wanted = job
    if isinstance(wanted, Posed):
        posed = ObstaclePoser(Poser(sources.body.parent)).play({"vault": vault, "climb": climb}[wanted.name]())
        return posed.motion, Landmarks(posed.frames, posed.height, posed.front, posed.holds), None
    retargeter, muscles, skin = rig_of(sources.body)
    is_action = isinstance(wanted, (Action, Rise))
    if isinstance(wanted, Stretch) and not wanted.take.startswith(CMU):
        take = ClipTake(sources.styles / f"{wanted.take}_0.clip.json", wanted.start, wanted.end)
        take = take.straighten(wanted.leans).look_ahead()
        return roam(retargeter, take, muscles), None, take.credit
    with h5py.File(sources.captures, "r") as file:
        model = mujoco.MjModel.from_xml_path(str(sources.model))
        name = wanted.capture if is_action else wanted.take
        start, end = (0.0, None) if isinstance(wanted, Loop) else (wanted.start, wanted.end)
        shown = file[name].attrs
        end = (shown["num_steps"] - 2) * shown["dt"] if end is None else end
        take = Capture(file, model, Take(name, start, end))
    if isinstance(wanted, Rise):
        motion = rise(retargeter, take, muscles, skin, Styled(arms_in=4.0))
        stands = int(np.flatnonzero(motion.pelvis[:, 1] < STANDS_AT)[-1]) + 1
        return motion, Landmarks((stands, stands, stands, len(motion) - 2), 0.0), take.credit
    motion = roam(retargeter, take, muscles, Styled(arms_in=4.0))
    if isinstance(wanted, Loop):
        return looped(motion, wanted.shortest, wanted.longest), None, take.credit
    if not is_action:
        return motion, None, take.credit
    leaves, lands = flight(take)
    last = min(lands + int(round(wanted.after * RATE)), len(motion) - 2)
    soles = np.minimum(motion.ankles[:, 1], motion.ankles[:, 4])[leaves:lands].max()
    return motion, Landmarks((leaves, lands, lands, last), float(soles)), take.credit


def name_of(wanted):
    """What a developer finds `wanted` by."""
    if isinstance(wanted, (Action, Rise)):
        return f"{wanted.name} {wanted.capture}"
    if isinstance(wanted, Loop):
        return f"stride {wanted.take}"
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
