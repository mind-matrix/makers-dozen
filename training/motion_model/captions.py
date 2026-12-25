"""Drafts captions for the segments of a dataset from what their digest says they do and the phrases of their source.

    python -m motion_model.captions --dataset <dir> --phrases rocketbox.phrases.json [--phrases ...]
    python -m motion_model.captions --dataset <dir> --drop

Reads `manifest.json` and the `digest.json` of `md motion digest`, and fills the segments without captions in
`captions.json`. A phrases file says in words what the names of a source's takes stand for: `movements`, what is done,
and `manners`, how, each the first that matches a take's name. Where no movement matches, the digest says what is done.
After `md motion captions` and another `md motion digest`, `--drop` takes out the drafts that the body contradicts.
Drafts count as approved only when a person has approved the phrases they are made of; those from a digest alone never
do.
"""

import argparse
import dataclasses
import fnmatch
import hashlib
import json
import pathlib

from motion_model.wording import forms

FORMAT = 1
CAPTIONS_FORMAT = 2
SHORT_PHASE = 0.7
"""How long someone moves one way, in seconds, before a caption mentions it."""
CURVE, TURN, AROUND = 25.0, 60.0, 135.0
"""The turns, in degrees, from which a walk goes in a curve, turns and turns around."""
LEAST_WAY = 0.4
"""How far someone goes one way, in metres, before a caption mentions it."""
SLOW_WALK, QUICK_WALK, JOG = 0.7, 1.5, 3.0
JUMP_FLIGHT = 0.28
BUSY_HAND = 0.35
"""How far a hand moves in a second, in metres, when a caption mentions it."""
ONE_HAND = 1.8
"""How many times further than the other a hand moves that moves alone."""
RAISED = 1.55
"""How high a hand is above the ground, in metres, that is raised above the head's joint."""
ANGLES = {"left": "to the left", "right": "to the right"}
DOWN = {
    "crouching": "crouch down",
    "sitting": "sit down",
    "kneeling": "kneel down",
    "bent": "bend over",
    "lying face up": "lie down on the back",
    "lying face down": "lie down on the front",
}
STAY = {
    "crouching": "crouch",
    "sitting": "sit",
    "kneeling": "kneel",
    "bent": "bend over",
    "lying face up": "lie on the back",
    "lying face down": "lie on the front",
}


@dataclasses.dataclass(frozen=True)
class Phrases:
    """What a source's take names stand for: `movements` (pattern, wordings, each a list of clauses) and `manners`
    (pattern, how)."""

    source: str
    name: str
    approved: bool
    movements: tuple
    manners: tuple

    @classmethod
    def read(cls, path):
        path = pathlib.Path(path)
        data = json.loads(path.read_text(encoding="utf-8"))
        if data.get("formatVersion") != FORMAT:
            raise ValueError(f"{path}: formatVersion must be {FORMAT}")
        movements = tuple(
            (entry["takes"], tuple(tuple(wording) for wording in entry["does"])) for entry in data["movements"]
        )
        manners = tuple((entry["takes"], entry["how"]) for entry in data["manners"])
        return cls(data["source"], path.name.removesuffix(".json"), bool(data["approved"]), movements, manners)

    def movement(self, take):
        return next((does for pattern, does in self.movements if fnmatch.fnmatchcase(take, pattern)), None)

    def manner(self, take):
        return next((how for pattern, how in self.manners if fnmatch.fnmatchcase(take, pattern)), None)


def _going(phase, speed):
    """What a `phase` of a digest is, as a clause."""
    gait, way, turn = phase["gait"], phase["direction"], phase["turn"]
    side = "left" if turn > 0 else "right"
    if gait == "still":
        return f"turn {ANGLES[side]} on the spot" if abs(turn) > TURN else "stand still"
    verb = "walk"
    if gait == "run":
        verb = "jog" if speed < JOG else "run"
    if way in ANGLES:
        return f"{'side shuffle' if gait == 'run' else 'step sideways'} {ANGLES[way]}"
    pace = ""
    if gait == "walk":
        pace = " slowly" if speed < SLOW_WALK else (" quickly" if speed > QUICK_WALK else "")
    elif gait == "fast walk":
        pace = " fast"
    if abs(turn) > AROUND:
        return f"{verb}{pace} in a circle {ANGLES[side]}" if way == "forward" else f"{verb} backward{pace} in a circle"
    if abs(turn) > TURN:
        return f"{verb} {way}{pace}, turning {side}"
    if abs(turn) > CURVE:
        return f"{verb} {way}{pace} in a curve {ANGLES[side]}"
    return f"{verb} {way}{pace}"


def _pace(facts):
    """How fast someone moves while moving, in metres a second."""
    moving = sum(phase["last"] - phase["first"] for phase in facts["phases"] if phase["gait"] != "still")
    frames = max(phase["last"] for phase in facts["phases"])
    return facts["speed"] * frames / moving if moving else 0.0


def _goes(phase, facts):
    """Whether a caption has to mention `phase`: it goes somewhere, or turns."""
    if phase["gait"] == "still":
        return abs(phase["turn"]) > TURN
    return facts["travelled"][phase["direction"]] > LEAST_WAY


def digest_clauses(facts, seconds):
    """What the digest `facts` say someone does, as clauses; a frame lasts `seconds`."""
    start, end = facts["startPosture"], facts["endPosture"]
    clauses = []
    if start.startswith("lying") and not end.startswith("lying"):
        clauses.append("get up from the floor")
    elif start != "standing" and end == "standing":
        clauses.append("stand up")
    long = [phase for phase in facts["phases"] if (phase["last"] - phase["first"]) * seconds >= SHORT_PHASE]
    moving = [phase for phase in long or facts["phases"] if _goes(phase, facts)]
    jumping = facts["longestFlight"] > JUMP_FLIGHT and not any(phase["gait"] == "run" for phase in facts["phases"])
    if jumping:
        ahead = facts["travelled"]["forward"] - facts["travelled"]["backward"]
        clauses.append("jump forward" if ahead > 0.6 else "jump")
    for phase in moving:
        clause = _going(phase, _pace(facts))
        if clause not in clauses:
            clauses.append(clause)
    if start == "standing" and end in DOWN:
        clauses.append(DOWN[end])
    if clauses:
        return clauses[:3]
    clauses.append(STAY.get(start, "stand"))
    left, right = (travel / facts["seconds"] for travel in facts["handTravel"])
    high = [height > RAISED for height in facts["highestHand"]]
    if all(high):
        clauses.append("and raise both hands above the head")
    elif any(high):
        clauses.append(f"and raise the {'left' if high[0] else 'right'} hand above the head")
    elif max(left, right) < BUSY_HAND:
        if clauses == ["stand"]:
            clauses = ["stand still"]
    elif max(left, right) > ONE_HAND * min(left, right):
        clauses.append(f"and move the {'left' if left > right else 'right'} hand")
    else:
        clauses.append("and move both hands")
    return clauses


def details(facts):
    """What a detailed caption adds to what the digest says."""
    found = []
    gaits = {phase["gait"] for phase in facts["phases"]}
    going = sum(facts["travelled"].values())
    if gaits != {"still"} and going >= 1.0:
        metres = round(going)
        found.append(f"about {metres} metre{'s' if metres > 1 else ''} in {round(facts['seconds'])} seconds")
        if "firstFoot" in facts:
            found.append(f"starting with the {facts['firstFoot']} foot")
    left, right = facts["highestHand"]
    if going >= 1.0 and min(left, right) > RAISED:
        found.append("both hands above the head")
    return found


def draft(segment, facts, phrases, seconds):
    """The captions of `segment` (its manifest entry) and whether they are made of phrases alone."""
    take = segment["take"]
    own = digest_clauses(facts, seconds)
    given = phrases.movement(take) if phrases else None
    variants = [list(wording) for wording in given] if given else [own]
    how = phrases.manner(take) if phrases else None
    if how:
        variants = [[f"{wording[0]} {how}", *wording[1:]] for wording in variants]
    seed = int.from_bytes(hashlib.sha256(segment["segment"].encode()).digest()[:8], "little")

    def draw(count):
        nonlocal seed
        seed, found = divmod(seed, count)
        return found

    return forms(variants, [] if given else details(facts), draw), given is not None


def write_drafts(dataset, phrases):
    """Fills the empty entries of `captions.json` in `dataset` and returns how many segments that were."""
    dataset = pathlib.Path(dataset)
    manifest = json.loads((dataset / "manifest.json").read_text())
    digest = json.loads((dataset / "digest.json").read_text())["segments"]
    path = dataset / "captions.json"
    captions = json.loads(path.read_text())
    if captions.get("formatVersion") != CAPTIONS_FORMAT:
        raise ValueError(f"{path}: formatVersion must be {CAPTIONS_FORMAT}")
    of_source = {each.source: each for each in phrases}
    written = 0
    for segment in manifest["segments"]:
        name = segment["segment"]
        if "mirrorOf" in segment or captions["segments"].get(name):
            continue
        its = of_source.get(segment["source"])
        texts, of_phrases = draft(segment, digest[name], its, manifest["frameSeconds"])
        approved = of_phrases and its.approved
        by = its.name if its else "digest"
        drafts = [{"text": text, "author": "template", "by": by, "reviewed": approved} for text in texts]
        for caption in drafts[1:]:
            caption["rewrites"] = texts[0]
        captions["segments"][name] = drafts
        written += 1
    path.write_text(json.dumps(captions, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return written


def drop_disagreeing(dataset):
    """Takes out of `captions.json` in `dataset` the drafts that `digest.json` finds against what the body does, the
    whole segment's when it is the sentence the others say again, and returns how many segments that left without."""
    dataset = pathlib.Path(dataset)
    digest = json.loads((dataset / "digest.json").read_text())["segments"]
    path = dataset / "captions.json"
    captions = json.loads(path.read_text())
    emptied = 0
    for name, drafts in captions["segments"].items():
        wrong = set(digest[name]["disagreements"]) if drafts else set()
        kept = [caption for caption in drafts if caption["text"] not in wrong and caption.get("rewrites") not in wrong]
        emptied += bool(drafts and not kept)
        captions["segments"][name] = kept
    path.write_text(json.dumps(captions, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return emptied


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dataset", type=pathlib.Path, required=True)
    parser.add_argument("--phrases", type=pathlib.Path, action="append", default=[])
    parser.add_argument("--drop", action="store_true", help="only take out the drafts that digest.json disagrees with")
    given = parser.parse_args()
    if given.drop:
        print(f"{drop_disagreeing(given.dataset)} segments left without captions")
        return
    print(f"{write_drafts(given.dataset, [Phrases.read(path) for path in given.phrases])} segments drafted")


if __name__ == "__main__":
    main()
