import json

import pytest

from motion_model.captions import Phrases, digest_clauses, drop_disagreeing, write_drafts
from motion_model.wording import gerund, said, tags, third_person


def facts(**changes):
    still = {"first": 0, "last": 90, "gait": "still", "direction": "forward", "turn": 0.0}
    return {
        "seconds": 3.0, "speed": 0.0, "travelled": {"forward": 0.0, "backward": 0.0, "left": 0.0, "right": 0.0},
        "longestFlight": 0.0, "highestHand": [0.8, 0.8], "handTravel": [0.1, 0.1], "startPosture": "standing",
        "endPosture": "standing", "phases": [still], "disagreements": {},
    } | changes  # fmt: skip


def going(gait, direction, turn, metres, speed):
    phase = {"first": 0, "last": 90, "gait": gait, "direction": direction, "turn": turn}
    ways = {"forward": 0.0, "backward": 0.0, "left": 0.0, "right": 0.0} | {direction: metres}
    return facts(phases=[phase], travelled=ways, speed=speed, firstFoot="left")


@pytest.mark.parametrize(
    ("verb", "third", "doing"),
    [("walk", "walks", "walking"), ("crouch", "crouches", "crouching"), ("carry", "carries", "carrying"),
     ("dance", "dances", "dancing"), ("nod", "nods", "nodding"), ("lie", "lies", "lying"), ("sway", "sways",
     "swaying")],
)  # fmt: skip
def test_verbs_are_inflected(verb, third, doing):
    assert third_person(verb) == third
    assert gerund(verb) == doing


def test_clauses_are_joined_as_things_done_after_or_beside_each_other():
    clauses = ["walk forward", "and wave", "turn left"]
    assert said(clauses, third_person) == "walks forward and waves, then turns left"
    assert tags(clauses) == "walk, forward, wave, turn, left"


@pytest.mark.parametrize(
    ("digest", "clauses"),
    [
        (facts(), ["stand still"]),
        (going("walk", "forward", 0.0, 3.0, 1.0), ["walk forward"]),
        (going("walk", "forward", 90.0, 1.5, 0.5), ["walk forward slowly, turning left"]),
        (going("walk", "forward", -200.0, 3.0, 1.0), ["walk in a circle to the right"]),
        (going("run", "forward", 0.0, 10.0, 3.5), ["run forward"]),
        (going("walk", "left", 0.0, 2.0, 0.8), ["step sideways to the left"]),
        (facts(longestFlight=0.4), ["jump"]),
        (facts(endPosture="crouching"), ["crouch down"]),
        (facts(startPosture="lying face up"), ["get up from the floor"]),
        (facts(handTravel=[0.1, 3.0]), ["stand", "and move the right hand"]),
        (facts(highestHand=[1.7, 0.8]), ["stand", "and raise the left hand above the head"]),
    ],
)
def test_a_digest_says_what_is_done(digest, clauses):
    assert digest_clauses(digest, 1.0 / 30.0) == clauses


def write(tmp_path, name, content):
    (tmp_path / name).write_text(json.dumps(content))


def dataset(tmp_path, digest, take="drunk_walk"):
    segment = {"segment": "s/a_0", "source": "s", "take": take}
    write(tmp_path, "manifest.json", {"frameSeconds": 1.0 / 30.0, "segments": [segment]})
    write(tmp_path, "digest.json", {"segments": {"s/a_0": digest}})
    write(tmp_path, "captions.json", {"formatVersion": 2, "segments": {"s/a_0": []}})


def phrases(tmp_path, approved):
    movements = [{"takes": "wave_*", "does": [["wave"]]}]
    manners = [{"takes": "drunk_*", "how": "as if drunk"}]
    write(
        tmp_path,
        "s.phrases.json",
        {"formatVersion": 1, "source": "s", "approved": approved, "movements": movements, "manners": manners},
    )
    return Phrases.read(tmp_path / "s.phrases.json")


def drafts(tmp_path):
    return json.loads((tmp_path / "captions.json").read_text())["segments"]["s/a_0"]


def test_drafts_say_one_movement_in_several_ways(tmp_path):
    dataset(tmp_path, going("walk", "forward", 0.0, 3.0, 1.0))
    assert write_drafts(tmp_path, [phrases(tmp_path, approved=True)]) == 1
    first, *others = drafts(tmp_path)
    assert first["text"] == "a person walks forward as if drunk"
    assert "walk forward as if drunk" in [caption["text"] for caption in others]
    assert len(others) >= 2
    assert all(caption["rewrites"] == first["text"] and caption["author"] == "template" for caption in others)
    # What the digest says no person has read, however good the phrase beside it.
    assert not first["reviewed"]


@pytest.mark.parametrize("approved", [True, False])
def test_drafts_of_phrases_alone_are_as_approved_as_the_phrases(tmp_path, approved):
    dataset(tmp_path, facts(), take="wave_1")
    write_drafts(tmp_path, [phrases(tmp_path, approved)])
    assert drafts(tmp_path)[0] == {
        "text": "a person waves", "author": "template", "by": "s.phrases", "reviewed": approved
    }  # fmt: skip


def test_drafts_the_body_contradicts_are_dropped(tmp_path):
    base = {"text": "a person walks", "author": "template", "by": "x", "reviewed": False}
    other = {"text": "walk left", "author": "template", "by": "x", "reviewed": False, "rewrites": "a person walks"}
    dataset(tmp_path, facts(disagreements={"walk left": ["it goes to the left, but the body does not"]}))
    write(tmp_path, "captions.json", {"formatVersion": 2, "segments": {"s/a_0": [base, other]}})
    assert drop_disagreeing(tmp_path) == 0
    assert drafts(tmp_path) == [base]
    write(tmp_path, "digest.json", {"segments": {"s/a_0": facts(disagreements={"a person walks": ["no"]})}})
    assert drop_disagreeing(tmp_path) == 1
    assert drafts(tmp_path) == []
