import json
import pathlib

import numpy as np
import pytest
from scipy.spatial.transform import Rotation

from clip_takes import ClipTake, TakeError, read_list
from container import read_arrays
from export_motion import Clip, Retargeter, retarget, skin_of
from grasp import Hand, hand_poses
from limits import JointLimits

BODY = pathlib.Path(__file__).resolve().parents[3] / "data/creator/body.mdca"
BONES = {
    "root": None, "pelvis.L": "root", "upperleg01.L": "pelvis.L", "lowerleg01.L": "upperleg01.L",
    "foot.L": "lowerleg01.L", "toe2-1.L": "foot.L", "pelvis.R": "root", "upperleg01.R": "pelvis.R",
    "lowerleg01.R": "upperleg01.R", "foot.R": "lowerleg01.R", "toe2-1.R": "foot.R", "spine05": "root",
    "spine04": "spine05", "spine03": "spine04", "spine02": "spine03", "spine01": "spine02", "clavicle.L": "spine01",
    "upperarm01.L": "clavicle.L", "lowerarm01.L": "upperarm01.L", "wrist.L": "lowerarm01.L", "clavicle.R": "spine01",
    "upperarm01.R": "clavicle.R", "lowerarm01.R": "upperarm01.R", "wrist.R": "lowerarm01.R", "neck01": "spine01",
    "neck02": "neck01", "head": "neck02",
}  # fmt: skip
NAMES = list(BONES)
CREDIT = {"source": "made", "take": "t", "licence": "MIT", "attribution": "someone", "terms": "pending"}
STANDING = ({side: Rotation.identity() for side in "LR"}, np.zeros((2, 2)))
FRAMES = 61
AXES = Rotation.from_euler("x", -90.0, degrees=True)
"""How the bones of the takes are turned at rest."""
SWUNG = Rotation.from_euler("x", 8.0, degrees=True)
"""How the forearms of the takes point otherwise than the rig's at rest."""
SOLE = 0.055


@pytest.fixture(scope="module")
def rig():
    body = read_arrays(BODY)
    names = bytes(body["joints"][:, 0]).decode().split("\n")
    places = body["jointTemplate"].astype(float)
    limits = JointLimits(names, places)
    hands = hand_poses(Hand(limits, names, *skin_of(body)))
    return Retargeter(names, body["jointParents"][:, 0].astype(int), places, limits, hands)


def bone_of(rig, name, parent):
    """The way from the joint `parent` of a take's skeleton to `name` at rest."""
    way = rig.at(name) - rig.at(parent)
    return SWUNG.apply(way) if name.startswith("wrist") else way


def write(path, rig, turned=None, contacts=lambda time: [True] * 4, heading=0.0):
    """Someone nearly of the rig's shape who stands and turns joints by `turned(time)`, name to degrees about x, y, z."""
    hips = [0.0, rig.at("root")[1] - rig.at("foot.L")[1] + SOLE, 0.0]
    bones = []
    for name, parent in BONES.items():
        offset = AXES.inv().apply(bone_of(rig, name, parent)) if parent else hips
        rest = Rotation.identity() if parent else AXES
        index = NAMES.index(parent) if parent else -1
        bones.append({"name": name, "parent": index, "restRotation": rest.as_quat().tolist()})
        bones[-1]["restTranslation"] = list(map(float, offset))
    rotations = np.zeros((FRAMES, len(NAMES), 4))
    for frame in range(FRAMES):
        turns = turned(frame / 30.0) if turned else {}
        turns["root"] = [0.0, heading, 0.0]
        for index, name in enumerate(NAMES):
            turn = Rotation.from_euler("xyz", turns.get(name, [0.0, 0.0, 0.0]), degrees=True) * AXES
            rotations[frame, index] = (AXES.inv() * turn if index else turn).as_quat()
    clip = {
        "formatVersion": 1,
        "name": "t",
        "frameSeconds": 1.0 / 30.0,
        "provenance": CREDIT,
        "bones": bones,
        "rootPositions": [hips] * FRAMES,
        "rotations": rotations.reshape(FRAMES, -1).tolist(),
        "contacts": [contacts(frame / 30.0) for frame in range(FRAMES)],
    }
    path.write_text(json.dumps(clip))
    return path


def world(rig, rotations):
    """Every joint's turn from rest in world space, from the turns relative to its parent."""
    turns = []
    for joint, parent in enumerate(rig.parents):
        own = Rotation.from_quat(rotations[joint])
        turns.append(own if parent < 0 else turns[parent] * own)
    return dict(zip(rig.names, turns))


def raised_arms(time):
    share = min(time, 1.0)
    return {
        "upperarm01.L": [0.0, 0.0, 60.0 * share],
        "upperarm01.R": [-70.0 * share, 0.0, 0.0],
        "spine03": [10.0 * share, 0.0, 0.0],
    }


def test_the_rig_does_what_the_take_does(rig, tmp_path):
    take = ClipTake(write(tmp_path / "t.clip.json", rig, raised_arms, heading=40.0)).face_forwards(whole=False)
    (rotations, _, _), _, _ = retarget(rig, take, Clip("t", "once", "relaxed", ()), STANDING)
    found = world(rig, rotations[50])
    leant = Rotation.from_euler("x", 10.0, degrees=True)
    raised = {"L": Rotation.from_euler("z", 60.0, degrees=True), "R": Rotation.from_euler("x", -70.0, degrees=True)}
    limbs = (
        ("upperarm01", "upperarm02", "lowerarm01"),
        ("lowerarm01", "lowerarm02", "wrist"),
        ("upperleg01", "upperleg02", "lowerleg01"),
        ("lowerleg01", "lowerleg01", "foot"),
    )
    for name, last, end in limbs:
        for side in "LR":
            expected = bone_of(rig, f"{end}.{side}", f"{name}.{side}")
            if "arm" in name:
                expected = (leant * raised[side]).apply(expected)
            reached = found[f"{last}.{side}"].apply(rig.at(f"{end}.{side}") - rig.at(f"{name}.{side}"))
            cosine = expected @ reached / np.linalg.norm(expected) / np.linalg.norm(reached)
            assert np.degrees(np.arccos(min(cosine, 1.0))) < 3.0, (name, side)


def test_every_joint_stays_within_its_limits(rig, tmp_path):
    beyond = lambda time: {
        "lowerarm01.L": [0.0, 80.0 * time, 0.0], "lowerleg01.R": [-60.0 * time, 0.0, 0.0],
        "head": [70.0 * time, 0.0, 0.0], "wrist.R": [90.0 * time, 40.0 * time, 60.0 * time],
    }  # fmt: skip
    take = ClipTake(write(tmp_path / "t.clip.json", rig, beyond)).face_forwards(whole=False)
    (rotations, _, _), _, _ = retarget(rig, take, Clip("t", "once", "relaxed", ()), STANDING)
    for index, joint in enumerate(rig.limits.joints):
        ways = rig.limits.ways(index, Rotation.from_quat(rotations[:, joint]))
        over = np.maximum(ways - rig.limits.most[index], rig.limits.least[index] - ways).max()
        assert np.degrees(over) < 1.0, rig.names[joint]


def test_feet_stand_when_the_take_says_so(rig, tmp_path):
    lifted = lambda time: [0.5 <= time <= 1.5, 0.5 <= time <= 1.5, False, False]
    contacts = lambda time: [not lifted(time)[0], not lifted(time)[1], True, True]
    bent = lambda time: {"upperleg01.L": [-40.0 * np.sin(np.pi * np.clip(time - 0.5, 0.0, 1.0)), 0.0, 0.0]}
    take = ClipTake(write(tmp_path / "t.clip.json", rig, bent, contacts)).face_forwards(whole=False)
    assert take.steps["L"].stands[:14].all() and not take.steps["L"].stands[16:44].any()
    assert take.steps["R"].stands.all()
    # The thigh swings the foot, 0.80 m below the hip, up by 40 degrees.
    leg = rig.at("upperleg01.L")[1] - rig.at("foot.L")[1]
    assert np.isclose(take.steps["L"].clearance.max() * take.leg, leg * (1.0 - np.cos(np.radians(40.0))), atol=0.06)
    assert np.allclose(take.steps["R"].clearance, 0.0)


def test_a_take_faces_forwards_and_keeps_its_credit(rig, tmp_path):
    take = ClipTake(write(tmp_path / "t.clip.json", rig, heading=130.0), start=0.5, end=1.5).face_forwards(whole=True)
    assert np.allclose(take.turns[0].apply([0.0, 0.0, 1.0]), [0.0, 0.0, 1.0], atol=1e-6)
    assert len(take.places) == 31
    assert take.credit == CREDIT


def test_a_head_that_was_recorded_bowed_looks_ahead(rig, tmp_path):
    nods = lambda time: {"head": [30.0 + 8.0 * np.sin(np.pi * time), 0.0, 0.0]}
    take = ClipTake(write(tmp_path / "t.clip.json", rig, nods, heading=130.0))
    clip = Clip("t", "once", "relaxed", ())
    down = lambda moment: -np.degrees(np.arcsin(take.pose(rig, moment, clip)["head"].apply([0.0, 0.0, 1.0])[1]))
    assert np.isclose(down(15) - down(45), 16.0, atol=0.5)
    take.look_ahead()
    assert np.isclose(np.mean([down(moment) for moment in range(FRAMES)]), 2.5, atol=1.0)
    assert np.isclose(down(15) - down(45), 16.0, atol=0.5)


def test_someone_who_leans_is_straightened_from_the_hips_up(rig, tmp_path):
    leans = lambda time: {"spine05": [18.0, 0.0, 0.0]}
    take = ClipTake(write(tmp_path / "t.clip.json", rig, leans, heading=130.0))
    ahead = take.turns[0][0].apply([0.0, 0.0, 1.0])
    lean = lambda name: np.degrees(np.arcsin(take.turns[NAMES.index(name)][0].apply([0.0, 1.0, 0.0]) @ ahead))
    assert np.isclose(lean("spine01"), 18.0, atol=0.1)

    take.straighten(10.0)

    assert np.isclose(lean("spine01"), 8.0, atol=0.1)
    assert np.isclose(lean("spine03"), 12.0, atol=0.1)
    assert np.isclose(lean("upperarm01.L"), 8.0, atol=0.1)
    assert np.isclose(lean("upperleg01.L"), 0.0, atol=0.1)


def test_a_list_names_its_takes(tmp_path):
    entries = [
        {"name": "walk", "take": "a.clip.json", "kind": "cycle"},
        {"name": "wave", "take": "b.clip.json", "hands": "open"},
    ]
    path = tmp_path / "list.json"
    path.write_text(json.dumps({"clips": entries}))
    first, second = read_list(path)
    assert (first.path, first.kind, first.hands) == (tmp_path / "a.clip.json", "cycle", "relaxed")
    assert (second.kind, second.hands) == ("once", "open")
    for wrong in ({"kind": "round"}, {"name": "a name that is much too long for an array"}):
        path.write_text(json.dumps({"clips": [entries[0] | wrong]}))
        with pytest.raises(TakeError):
            read_list(path)
