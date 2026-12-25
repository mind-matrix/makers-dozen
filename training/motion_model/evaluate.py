"""Measures a motion model against real captures and against a plain search among the training captions.

    python -m motion_model.evaluate --model motion.gguf --text text.gguf --dataset <dir> --prompts
    evaluation.prompts.json
        --md <path of md> --out <dir> [--most 300] [--guidance 2.0] [--steps 16] [--drafts]

For every clip of the test set, and for every prompt of the list, whose wording no training caption has, `--out`
receives what the model makes of it and what the search finds: the training clip whose caption is nearest. The words of
both are checked against what the bodies do by `md motion digest`. `evaluation.json` holds the measures.
"""

import argparse
import dataclasses
import json
import pathlib
import shutil
import subprocess

import numpy as np
import torch

from motion_model import layout, measures
from motion_model.clips import write_dataset
from motion_model.dataset import TEST, TRAINING, Dataset
from motion_model.model_file import read_caption_vectors, read_motion_model, read_text_model
from motion_model.sampling import Condition, Guidance, sample
from motion_model.scorer import faced_forward
from motion_model.targets import LIMBS, PATH, POSES, pattern_mask
from motion_model.text_encoder import encode

MOST_COMPARED = 48
"""How many clips are looked for among the training clips."""


@dataclasses.dataclass(frozen=True)
class Asked:
    """What a clip is asked for: a text, a length in frames, and the group of texts that mean the same."""

    name: str
    text: str
    frames: int
    group: str


class Maker:
    """Makes and finds clips for prompts with one model file, and puts clips and texts into the scorer's space."""

    def __init__(self, model, text, guidance, steps):
        self.network, self.scorer, self.card = read_motion_model(model)
        self.encoder, self.pieces = read_text_model(text)
        self.guidance, self.steps = guidance, steps or self.card.steps
        self.mean, self.spread = self.network.mean, self.network.spread

    def words(self, text):
        return encode(self.encoder, self.pieces, text)

    def make(self, text, frames, seed, targets=None, mask=None):
        """The features, in metres, of a clip for `text`, holding `targets` (in metres) where `mask` is set."""
        noise = torch.randn(frames, len(self.mean), generator=torch.Generator().manual_seed(seed))
        condition = Condition(words=self.words(text))
        if mask is not None:
            condition.targets = (torch.as_tensor(targets, dtype=torch.float32) - self.mean) / self.spread
            condition.mask = torch.as_tensor(mask, dtype=torch.float32)
        made = sample(self.network, noise, condition, self.guidance, self.steps, self.card.noise_width)
        return (made * self.spread + self.mean).numpy()

    def of_clips(self, clips):
        """The unit vector of each of `clips`."""
        found = []
        with torch.no_grad():
            for clip in clips:
                facing = faced_forward(torch.as_tensor(np.array(clip), dtype=torch.float32))
                found.append(self.scorer.motion(((facing - self.mean) / self.spread)[None])[0].numpy())
        return np.stack(found)

    def of_texts(self, texts):
        """The unit vector of each of `texts`."""
        with torch.no_grad():
            return np.stack([self.scorer.text(self.words(text)[None])[0].numpy() for text in texts])


def disagreements(md, directory, clips, skeleton, source):
    """What the bodies of `clips` (name, features, captions) do otherwise than their captions say, by clip and caption,
    as `md motion digest` finds it. The clips stay in `directory`."""
    shutil.rmtree(directory, ignore_errors=True)
    write_dataset(directory, clips, skeleton, source)
    subprocess.run([md, "motion", "digest", "--dataset", directory], check=True, capture_output=True)
    digest = json.loads((directory / "digest.json").read_text())["segments"]
    return {name: digest[f"{source['id']}/{name}"]["disagreements"] for name, _, _ in clips}


def judged(md, directory, texts, varied, skeleton, source):
    """Those of `texts` that the check has a view on: the ones at least one of the `varied` clips contradicts."""
    clips = [(f"clip_{row}", clip, sorted(set(texts))) for row, clip in enumerate(varied)]
    found = disagreements(md, directory, clips, skeleton, source)
    return set().union(*found.values())


def obeyed(md, directory, clips, asked, judged_texts, skeleton, source):
    """The part of `clips` that do what their text says, of those whose text can be judged, and what is wrong with the
    others."""
    named = [(each.name, clip, [each.text]) for each, clip in zip(asked, clips)]
    found = disagreements(md, directory, named, skeleton, source)
    wrong = {each.name: [each.text, *found[each.name][each.text]] for each in asked if found[each.name]}
    count = sum(each.text in judged_texts or each.name in wrong for each in asked)
    return {"judged": count, "obeyed": 1.0 - len(wrong) / count if count else None, "wrong": wrong}


def of_set(maker, clips, asked, skeleton):
    """The measures of `clips` that need nothing but the clips and their texts."""
    motions, texts = maker.of_clips(clips), maker.of_texts([each.text for each in asked])
    first, third = measures.retrieval(motions, texts, [each.group for each in asked])
    skates = [skate for clip in clips if (skate := measures.foot_skate(clip, skeleton)) is not None]
    found = {
        "clips": len(clips),
        "r1": first,
        "r3": third,
        "skateMetresPerSecond": float(np.mean(skates)) if skates else None,
        "jerk": float(np.mean([measures.jerk(clip, skeleton) for clip in clips])),
    }
    return found, motions


def copies(clips, training, names):
    """How near each clip is to the nearest stretch of a training clip."""
    found = [measures.nearest_copy(clip, training) for clip in clips]
    distances = [distance for _, distance in found]
    nearest = int(np.argmin(distances))
    return {
        "medianMetres": float(np.median(distances)), "leastMetres": distances[nearest],
        "leastIs": [nearest, names[found[nearest][0]]],
    }  # fmt: skip


def controls(maker, real, asked, skeleton):
    """The worst miss of each kind of target on clips made for the texts and targets of real ones, before any
    clean-up."""
    random, found = np.random.default_rng(5), {}
    for pattern in (POSES, PATH, LIMBS):
        places, turns = [], []
        for seed, (clip, each) in enumerate(zip(real, asked)):
            mask = pattern_mask(pattern, len(clip), skeleton, random)
            place, turn = measures.target_error(
                maker.make(each.text, len(clip), seed, clip, mask), clip, mask, skeleton
            )
            places.append(place)
            turns.append(turn)
        found[pattern] = {"medianMetres": float(np.median(places)), "worstMetres": float(np.max(places))}
        if turns[0] is not None:
            found[pattern]["medianDegrees"] = float(np.median(turns))
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("model", "text", "dataset", "prompts", "md", "out"):
        parser.add_argument(f"--{name}", type=pathlib.Path, required=True)
    parser.add_argument("--most", type=int, default=300)
    parser.add_argument("--guidance", type=float, default=2.0)
    parser.add_argument("--steps", type=int)
    parser.add_argument("--drafts", action="store_true")
    given = parser.parse_args()
    data = Dataset.read(given.dataset, given.drafts)
    maker = Maker(given.model, given.text, Guidance(text=given.guidance), given.steps)
    source = {
        "id": "made",
        "licence": maker.card.licence,
        "attribution": "; ".join(maker.card.credits),
        "terms": "pending",
    }
    found_source = source | {"id": "found"}

    training = {segment.name: segment for segment in data.of(TRAINING)}
    index = read_caption_vectors(given.model)
    search = lambda text: training[maker.card.caption_takes[int(np.argmax(index @ maker.of_texts([text])[0]))]]

    held = data.of(TEST)
    held = [held[row] for row in np.linspace(0, len(held) - 1, min(len(held), given.most)).astype(int)]
    real = [np.load(segment.features) for segment in held]
    asked = [
        Asked(f"test_{row}", segment.captions[row % len(segment.captions)], len(clip), segment.captions[0])
        for row, (segment, clip) in enumerate(zip(held, real))
    ]
    entries = json.loads(given.prompts.read_text())["prompts"]
    known = set(maker.card.captions)
    prompts = [
        Asked(f"prompt_{row}", entry["text"], round(entry["seconds"] / layout.FRAME_SECONDS), entry["text"])
        for row, entry in enumerate(entries)
        if entry["text"] not in known
    ]

    found = {
        "guidance": given.guidance,
        "steps": maker.steps,
        "realTestClips": {},
        "testCaptions": {},
        "newPrompts": {},
    }
    found["realTestClips"], real_vectors = of_set(maker, real, asked, data.skeleton)
    originals = [measures.seen_from_root(np.load(segment.features)) for segment in training.values()]
    names = list(training)
    for key, wanted in (("testCaptions", asked), ("newPrompts", prompts)):
        texts = [each.text for each in wanted]
        can_judge = judged(
            given.md, given.out / "varied", texts, real[:: max(len(real) // 40, 1)], data.skeleton, source
        )
        made = [maker.make(each.text, each.frames, seed) for seed, each in enumerate(wanted)]
        fetched = [search(each.text) for each in wanted]
        clips = {"model": (made, source), "search": ([np.load(segment.features) for segment in fetched], found_source)}
        for who, (these, origin) in clips.items():
            result, vectors = of_set(maker, these, wanted, data.skeleton)
            directory = given.out / f"{key}-{who}"
            result |= obeyed(given.md, directory, these, wanted, can_judge, data.skeleton, origin)
            if key == "testCaptions":
                result["fid"] = measures.frechet_distance(vectors, real_vectors)
            found[key][who] = result
        found[key]["model"]["copy"] = copies(made[:MOST_COMPARED], originals, names)
        found[key]["found"] = {each.text: segment.name for each, segment in zip(wanted, fetched)}
        print(
            json.dumps({who: {k: v for k, v in found[key][who].items() if k != "wrong"} for who in clips}, indent=1),
            flush=True,
        )
    found["realTestClips"]["copy"] = copies(real[:MOST_COMPARED], originals, names)
    found["targets"] = controls(maker, real[:20], asked[:20], data.skeleton)
    given.out.mkdir(parents=True, exist_ok=True)
    (given.out / "evaluation.json").write_text(json.dumps(found, indent=1) + "\n")


if __name__ == "__main__":
    main()
