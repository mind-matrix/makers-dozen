"""Writes two tiny models with made-up weights and what PyTorch makes of a few inputs with them.

The generator's tests run the same files and inputs through its own network and compare. The weights are whole multiples
of 1/32, which 16 bits hold exactly. Every array is a `.npy` file of 32 bit numbers beside `cases.json`, which says what
each is for.
"""

import argparse
import json
import pathlib

import numpy as np
import torch

from motion_model import layout
from motion_model.model_file import ModelCard, read_motion_model, read_text_model, write_motion_model, write_text_model
from motion_model.network import LENGTHS, MotionNetwork, Sizes
from motion_model.sampling import Condition, Guidance, sample
from motion_model.scorer import Scorer, ScorerSizes, faced_forward
from motion_model.text_encoder import TextEncoder, TextSizes, WordPieces, encode, pooled

STEP = 1.0 / 32.0
TEXT_WIDTH = 64
FRAMES = 14
LETTERS = "abcdefghijklmnopqrstuvwxyz"
WORDS = (
    "a the person walks walk runs run turns left right forward backwards slowly then stops and sits down up jumps hand"
)
PIECES = (
    "[PAD]",
    "[UNK]",
    "[CLS]",
    "[SEP]",
    *".,!?'-",
    *LETTERS,
    *(f"##{letter}" for letter in LETTERS),
    "##ing",
    "##s",
)
PROMPTS = ("a person walks forward, then turns left", "Run!", "the pérson zigzags slowly and stops")
CAPTIONS = ("a person walks forward", "a person turns right and stops", "a person sits down")


def _made_up(module, random):
    """Fills `module` with random multiples of `STEP`, as wide as a layer of that size starts out."""
    weights = {}
    for name, tensor in module.state_dict().items():
        fan = tensor.shape[-1] if tensor.dim() > 1 and tensor.shape[0] != 12 else 16
        values = random.normal(0.0, fan**-0.5, tuple(tensor.shape))
        weights[name] = torch.from_numpy((np.round(values / STEP) * STEP).astype(np.float32))
    return weights


def _rest_features(clip):
    """The world features of the first frame of `clip`, whose body has to face along +Z, with made-up spreads."""
    skeleton = layout.Skeleton.of_clip(clip)
    bones = len(skeleton.names)
    mean = np.zeros(layout.width(bones), dtype=np.float32)
    turns, places = [], []
    for bone, parent in enumerate(skeleton.parents):
        turn = layout.matrices(np.array(clip["rotations"][0][4 * bone : 4 * bone + 4]))
        place = (
            np.array(clip["rootPositions"][0])
            if parent < 0
            else places[parent] + turns[parent] @ skeleton.rest_offsets[bone]
        )
        turns.append(turn if parent < 0 else turns[parent] @ turn)
        places.append(place)
    mean[1], mean[3] = places[0][1], 1.0
    mean[layout.positions(bones)] = (np.array(places) - [places[0][0], 0.0, places[0][2]]).ravel()
    mean[layout.rotations(bones)] = np.concatenate([turn[:, :2].T.ravel() for turn in turns])
    mean[layout.contacts(bones)] = 0.5
    spread = np.full_like(mean, 0.0625)
    spread[[0, 2]] = 0.5
    spread[layout.contacts(bones)] = 0.5
    return skeleton, mean, spread


def _tiny_text_model(path, random):
    words = [word for word in WORDS.split() if len(word) > 1]
    pieces = WordPieces([*PIECES, *words])
    encoder = TextEncoder(TextSizes(pieces=len(pieces.pieces), positions=64, layers=2, width=TEXT_WIDTH))
    weights = _made_up(encoder, random)
    for name in weights:
        if "norm" in name:
            weights[name] = weights[name] * 0.25 + (1.0 if name.endswith("weight") else 0.0)
    encoder.load_state_dict(weights)
    write_text_model(path, encoder, pieces, "tiny")
    return read_text_model(path)


def _tiny_motion_model(path, clip, text_model, random):
    skeleton, mean, spread = _rest_features(clip)
    sizes = Sizes(2, 64, 1, 128, len(mean), 3, TEXT_WIDTH)
    network = MotionNetwork(sizes, layout.FRAME_SECONDS)
    fixed = {
        "mean": torch.from_numpy(mean),
        "spread": torch.from_numpy(spread),
        "local_scale": torch.tensor([0.5, 2.0, 1.0, 4.0]),
        "local_offset": torch.tensor([0.0, 0.0, 0.5, 0.75]),
    }
    network.load_state_dict(_made_up(network, random) | fixed)
    scorer = Scorer(ScorerSizes(1, 1, 64, len(mean), TEXT_WIDTH))
    scorer.load_state_dict(_made_up(scorer, random))
    encoder, pieces = text_model
    with torch.no_grad():
        vectors = [scorer.text(encode(encoder, pieces, caption)[None])[0].numpy() for caption in CAPTIONS]
    card = ModelCard(
        version="tiny",
        skeleton=skeleton,
        licence="MIT",
        credits=("made-up weights, no data",),
        sources=("none",),
        terms=("release",),
        styles=("happy", "old", "robot"),
        captions=CAPTIONS,
        caption_takes=("none/0", "none/1", "none/2"),
        is_pilot=True,
    )
    write_motion_model(path, network, card, scorer, np.array(vectors))
    return read_motion_model(path)


def _targets(network, random):
    """Targets for the first two frames, the last frame and the path on the ground, and their mask."""
    width = network.sizes.features
    mask = np.zeros((FRAMES, width), dtype=np.float32)
    mask[[0, 1, FRAMES - 1]] = 1.0
    mask[:, [0, 2]] = 1.0
    return (random.normal(0.0, 0.5, mask.shape) * mask).astype(np.float32), mask


def write(clip, out, seed=5):
    """Writes the models and cases to the folder `out`, on the skeleton of `clip` (the JSON of a clip at rest)."""
    out = pathlib.Path(out)
    out.mkdir(parents=True, exist_ok=True)
    random = np.random.Generator(np.random.PCG64(seed))
    encoder, pieces = _tiny_text_model(out / "tiny-text.gguf", random)
    network, scorer, _ = _tiny_motion_model(out / "tiny-motion.gguf", clip, (encoder, pieces), random)

    def saved(name, values):
        np.save(out / f"{name}.npy", np.ascontiguousarray(values, dtype=np.float32))
        return f"{name}.npy"

    cases = {"formatVersion": 1, "frames": FRAMES, "text": [], "length": [], "network": [], "score": {}}
    vectors = [encode(encoder, pieces, prompt) for prompt in PROMPTS]
    for index, (prompt, found) in enumerate(zip(PROMPTS, vectors)):
        cases["text"].append(
            {"prompt": prompt, "pieces": pieces.encode(prompt), "vectors": saved(f"words_{index}", found)}
        )
        with torch.no_grad():
            scores = network.length(pooled(found))
        length = {"words": f"words_{index}.npy", "scores": [float(score) for score in scores]}
        cases["length"].append(length | {"seconds": LENGTHS[int(scores.argmax())]})

    noise = random.normal(0.0, 1.0, (FRAMES, network.sizes.features)).astype(np.float32)
    targets, mask = _targets(network, random)
    noise_file, targets_file, mask_file = saved("noise", noise), saved("targets", targets), saved("mask", mask)
    asked = {
        "nothing": (0.0, None, None, False),
        "text": (0.3125, 0, None, False),
        "text and style": (0.9375, 2, 1, False),
        "targets": (0.625, None, None, True),
    }
    for index, (name, (time, prompt, style, held)) in enumerate(asked.items()):
        sequence, _ = network.words(
            None if prompt is None else vectors[prompt][None], None, None if style is None else torch.tensor([style])
        )
        given = (torch.from_numpy(targets)[None], torch.from_numpy(mask)[None]) if held else (None, None)
        with torch.no_grad():
            found = network(torch.from_numpy(noise)[None], torch.tensor([time]), sequence, *given)[0]
        case = {"name": name, "noisy": noise_file, "time": time, "finished": saved(f"finished_{index}", found)}
        case |= {} if prompt is None else {"words": f"words_{prompt}.npy"}
        case |= {} if style is None else {"style": style}
        cases["network"].append(case | ({"targets": targets_file, "mask": mask_file} if held else {}))

    condition = Condition(vectors[0], 2, torch.from_numpy(targets), torch.from_numpy(mask))
    clip_found = sample(network, torch.from_numpy(noise), condition, Guidance(2.0, 2.0), steps=16, noise_width=5.0)
    cases["sample"] = {
        "noise": noise_file,
        "words": "words_0.npy",
        "style": 2,
        "targets": targets_file,
        "mask": mask_file,
        "steps": 16,
        "noiseWidth": 5.0,
        "textGuidance": 2.0,
        "targetGuidance": 2.0,
        "finished": saved("sampled", clip_found),
    }
    in_metres = clip_found * network.spread + network.mean
    faced = (faced_forward(in_metres[None]) - network.mean) / network.spread
    with torch.no_grad():
        cases["score"] = {
            "motion": saved("scored_motion", clip_found),
            "facedForward": saved("scored_faced", faced[0]),
            "motionVector": saved("score_motion", scorer.motion(faced)[0]),
            "words": "words_0.npy",
            "wordsVector": saved("score_words", scorer.text(vectors[0][None])[0]),
        }
    (out / "cases.json").write_text(json.dumps(cases, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--clip", type=pathlib.Path, required=True, help="a .clip.json whose first frame stands at rest"
    )
    parser.add_argument("--out", type=pathlib.Path, required=True)
    arguments = parser.parse_args()
    write(json.loads(arguments.clip.read_text()), arguments.out)


if __name__ == "__main__":
    main()
