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
import json
import multiprocessing
import pathlib

import h5py
import mujoco
import numpy as np

from clip_takes import ClipTake
from container import ArrayWriter, read_arrays
from export_motion import SIDES, Capture, Retargeter, Take, skin_of
from grasp import Hand, hand_poses
from limits import JointLimits
from moves import Poser
from obstacle_moves import ObstaclePoser, climb, vault
from roaming import Roamed, Styled, looped, roam
from steps import RATE

TAGS = ("go", "crouch", "action")
"""What a stretch is, each a bit of its tags in this order."""
TOES = tuple(f"toe{toe}-1" for toe in range(1, 6))
SHORTEST_FLIGHT = 4
CMU = "CMU_"


@dataclasses.dataclass(frozen=True)
class Stretch:
    """The part from `start` to `end`, in seconds, of a take of 100STYLE or a capture of CMU, whose names begin so."""

    take: str
    tag: str = "go"
    start: float = 0.0
    end: float | None = None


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
class Posed:
    """A move of `obstacle_moves.py`."""

    name: str


@dataclasses.dataclass(frozen=True)
class Landmarks:
    """What an action needs besides its motion: the frames where it leaves the ground, lands, stands and ends, how high
    its soles get and, for one at an obstacle, how far from it that is and its holds."""

    frames: tuple
    height: float
    front: float = 0.0
    holds: tuple = (None, None)


WALKS = (
    *("006_10", "006_11", "006_13", "007_01", "007_06", "008_01", "008_03", "143_14", "143_15", "143_32"),
    *(f"016_{take}" for take in (*range(11, 35), 47, 58)),
    *(f"069_{take:02}" for take in (1, 3, 5, *range(16, 34))),
)
RUNS = (
    *(f"016_{take}" for take in range(35, 58) if take != 47),
    *(f"009_{take:02}" for take in (1, 5, 9)),
    *(f"035_{take}" for take in (18, 21, 24)),
    *(f"127_{take:02}" for take in (3, 4, 5, 6, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 37, 38)),
    *("139_10", "139_11", "139_12", "139_13", "143_02", "143_03", "143_04", "143_05", "143_07", "143_42"),
)
STRETCHES = (
    *(Stretch(f"CMU_{take}") for take in (*WALKS, *RUNS)),
    Stretch("CMU_069_07", end=25.0),
    Stretch("CMU_069_12", end=25.0),
    Stretch("CMU_069_36", end=25.0),
    Stretch("CMU_069_43", end=25.0),
    Stretch("CMU_143_39"),
    Stretch("CMU_143_40"),
    Stretch("CMU_143_41"),
    Stretch("Neutral_FW", end=40.0),
    Stretch("Neutral_BW", end=50.0),
    Stretch("Neutral_SW", end=50.0),
    Stretch("Neutral_FR", end=30.0),
    Stretch("Neutral_SR"),
    Stretch("Neutral_BR", end=40.0),
    Stretch("Neutral_ID"),
    Stretch("Neutral_TR1", end=70.0),
    Stretch("StartStop_FW", end=40.0),
    Stretch("StartStop_FR", end=30.0),
    Stretch("StartStop_BW", end=30.0),
    Stretch("StartStop_SW", end=30.0),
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


@dataclasses.dataclass(frozen=True)
class Sources:
    body: pathlib.Path
    captures: pathlib.Path
    model: pathlib.Path
    styles: pathlib.Path


@functools.lru_cache(maxsize=1)
def rig_of(path):
    """The retargeter onto the rig of the body at `path`, and the names of its muscles."""
    body = read_arrays(path)
    names = bytes(body["joints"][:, 0]).decode().split("\n")
    parents, rest = body["jointParents"][:, 0].astype(int), body["jointTemplate"].astype(float)
    limits = JointLimits(names, rest)
    hands = hand_poses(Hand(limits, names, *skin_of(body)))
    return Retargeter(names, parents, rest, limits, hands), bytes(body["muscles"][:, 0]).decode().split("\n")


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
    retargeter, muscles = rig_of(sources.body)
    is_action = isinstance(wanted, Action)
    if isinstance(wanted, Stretch) and not wanted.take.startswith(CMU):
        take = ClipTake(sources.styles / f"{wanted.take}_0.clip.json", wanted.start, wanted.end)
        return roam(retargeter, take, muscles), None, take.credit
    with h5py.File(sources.captures, "r") as file:
        model = mujoco.MjModel.from_xml_path(str(sources.model))
        name = wanted.capture if is_action else wanted.take
        start, end = (0.0, None) if isinstance(wanted, Loop) else (wanted.start, wanted.end)
        shown = file[name].attrs
        end = (shown["num_steps"] - 2) * shown["dt"] if end is None else end
        take = Capture(file, model, Take(name, start, end))
    motion = roam(retargeter, take, muscles, Styled(arms_in=4.0))
    if isinstance(wanted, Loop):
        return looped(motion, wanted.shortest, wanted.longest), None, take.credit
    if not is_action:
        return motion, None, take.credit
    leaves, lands = flight(take)
    last = min(lands + int(round(wanted.after * RATE)), len(motion) - 2)
    soles = np.minimum(motion.ankles[:, 1], motion.ankles[:, 4])[leaves:lands].max()
    return motion, Landmarks((leaves, lands, lands, last), float(soles)), take.credit


def turning_joints(names, rotations):
    """The joints that turn, in groups that turn alike: the toes of a foot do."""
    moving = np.abs(rotations[..., :3]).max(axis=(0, 2)) > 1e-3
    groups = []
    for joint in np.nonzero(moving)[0]:
        base, _, side = names[joint].partition(".")
        if base.startswith("finger") or base in TOES[1:]:
            continue
        groups.append([names.index(f"{toe}.{side}") for toe in TOES] if base == TOES[0] else [int(joint)])
    return groups


def hold_rows(marks, first):
    """The holds of the left and right hand of an action that begins at the frame `first`, all 0 for none."""
    rows = np.zeros((len(SIDES), 11), dtype=np.float32)
    for row, hold in zip(rows, marks.holds):
        if hold is not None:
            row[:] = [first + hold.first, first + hold.last, hold.across, hold.beyond, *hold.wrist, *hold.turn]
    return rows


def upright(rotations):
    """The same rotations by quaternions whose last number, which is left out of the file, is positive."""
    return rotations * np.where(rotations[..., 3:] < 0.0, -1.0, 1.0)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("body", "captures", "model", "styles", "out"):
        parser.add_argument(f"--{name}", type=pathlib.Path, required=True)
    options = parser.parse_args()
    sources = Sources(options.body, options.captures, options.model, options.styles)
    wanted = STRETCHES + LOOPS + ACTIONS + POSED
    with multiprocessing.Pool() as pool:
        found = pool.map(exported, [(sources, each) for each in wanted], chunksize=1)
    names = rig_of(options.body)[0].names
    motions = [motion for motion, _, _ in found]
    firsts = np.cumsum([0] + [len(motion) for motion in motions])
    whole = Roamed(
        *(np.concatenate([getattr(motion, field.name) for motion in motions]) for field in dataclasses.fields(Roamed))
    )
    groups = turning_joints(names, whole.rotations)
    turns = upright(whole.rotations[:, [group[0] for group in groups]])[..., :3]

    writer = ArrayWriter()
    writer.add("rate", np.array([RATE], dtype=np.float32))
    writer.add(
        "turnGroups",
        np.array([[index, joint] for index, group in enumerate(groups) for joint in group], dtype=np.uint16),
    )
    writer.add("turns", np.round(turns.reshape(len(whole), -1) * 32767).astype(np.int16), 1 / 32767)
    writer.add_quantized("pelvis", whole.pelvis)
    writer.add_quantized("ankles", whole.ankles)
    writer.add_quantized("travel", whole.travel)
    writer.add("efforts", np.round(np.clip(whole.efforts, 0.0, 1.0) * 255).astype(np.uint8), 1 / 255)
    tags = [1 << TAGS.index("action" if isinstance(each, (Action, Posed)) else each.tag) for each in wanted]
    loops = [isinstance(each, Loop) for each in wanted]
    writer.add("stretches", np.stack([firsts[:-1], np.diff(firsts), tags, loops], axis=1).astype(np.uint32))
    writer.add_text("tags", TAGS)
    actions = [(each, first, action) for each, first, (_, action, _) in zip(wanted, firsts, found) if action]
    writer.add_text("actions", [each.name for each, _, _ in actions])
    writer.add(
        "actionFrames", np.array([first + np.array([0, *marks.frames]) for _, first, marks in actions], np.uint32)
    )
    writer.add("actionHeights", np.array([(marks.height, marks.front) for _, _, marks in actions], dtype=np.float32))
    writer.add("actionHolds", np.concatenate([hold_rows(marks, first) for _, first, marks in actions]))
    writer.add_text("takes", sorted({json.dumps(credit, sort_keys=True) for _, _, credit in found if credit}))
    writer.write(options.out / "roaming.mdca")
    print(f"{len(whole)} frames, {len(whole) / RATE / 60:.1f} minutes, {len(groups)} joints that turn")
    for each, motion in zip(wanted, motions):
        if isinstance(each, Loop):
            speed = np.hypot(motion.travel[:, 0], motion.travel[:, 2]).mean()
            print(f"loop ({each.take}): {len(motion) / RATE:.2f} s, {speed:.2f} leg lengths a second")
    for each, _, marks in actions:
        leaves, lands, _, last = marks.frames
        source = each.capture if isinstance(each, Action) else "posed"
        print(f"{each.name} ({source}): leaves {leaves}, lands {lands}, last {last}, {marks.height:.2f} legs high")


if __name__ == "__main__":
    main()
