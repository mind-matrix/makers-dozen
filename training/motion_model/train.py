"""Trains a motion network on a prepared dataset and writes it as a model file.

    python -m motion_model.train --dataset <dir> --text-weights pytorch_model.bin --word-pieces vocab.txt --out <dir>
        [--settings settings.json] [--drafts] [--minutes 60]

`--out` receives `statistics.json`, the checkpoints `best.pt` and `last.pt`, and `log.jsonl` with a line for each check.
Run it again with the same `--out` to go on where it stopped. A settings file gives other sizes and settings than those
of a full model: {"sizes": {"root_layers": 2, ...}, "settings": {"batch": 32, ...}, "phases": [{"steps": 10000,
"rate": 2e-4, "last_rate": 2e-4, "dropout": 0.1, "no_targets": 1.0}, ...], "predicts": "clip"}. `--drafts` allows
captions nobody has approved; the model then counts as a pilot. Sources for demonstrations only are always refused.
"""

import argparse
import dataclasses
import json
import pathlib

import numpy as np
import torch

from motion_model.batches import Drawer, Mixture, WordVectors
from motion_model.dataset import TRAINING, VALIDATION, Dataset, Statistics
from motion_model.layout import FRAME_SECONDS, ROOT
from motion_model.network import DirectionNetwork, MotionNetwork, Sizes, local_path, parameter_count
from motion_model.text_encoder import TextEncoder, WordPieces, encode
from motion_model.training import Phase, Settings, Trainer, keeper

PREDICTS = {"clip": MotionNetwork, "direction": DirectionNetwork}
MIXTURE = {field.name for field in dataclasses.fields(Mixture)}


def read_settings(path):
    """The sizes, the settings and the kind of network in the settings file `path`, or those of a full model."""
    given = json.loads(pathlib.Path(path).read_text()) if path else {}
    unknown = set(given) - {"sizes", "settings", "phases", "predicts"}
    if unknown:
        raise ValueError(f"{path}: unknown {', '.join(sorted(unknown))}")
    settings = Settings(**given.get("settings", {}))
    if "phases" in given:
        phases = []
        for phase in given["phases"]:
            mixture = Mixture(**{name: value for name, value in phase.items() if name in MIXTURE})
            phases.append(
                Phase(**{name: value for name, value in phase.items() if name not in MIXTURE}, mixture=mixture)
            )
        settings = dataclasses.replace(settings, phases=tuple(phases))
    return Sizes(**given.get("sizes", {})), settings, PREDICTS[given.get("predicts", "clip")]


def new_network(kind, sizes, statistics):
    """A network of `kind` that normalises by `statistics`."""
    network = kind(sizes)
    for name, values in dataclasses.asdict(statistics).items():
        getattr(network, name).copy_(torch.from_numpy(values))
    return network


def word_vectors(captions, weights, pieces, cache):
    """The vectors of `captions`, from the file `cache` when it has them all."""
    captions = set(captions)
    if cache.exists():
        known = torch.load(cache, weights_only=True)
        if captions <= known.keys():
            return WordVectors({text: known[text].numpy() for text in captions})
    encoder, pieces = TextEncoder.read(weights), WordPieces.read(pieces)
    found = WordVectors.of(captions, lambda text: encode(encoder, pieces, text))
    torch.save({text: torch.from_numpy(vectors) for text, vectors in found.vectors.items()}, cache)
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dataset", type=pathlib.Path, required=True)
    parser.add_argument("--text-weights", type=pathlib.Path, required=True)
    parser.add_argument("--word-pieces", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("--settings", type=pathlib.Path)
    parser.add_argument("--drafts", action="store_true")
    parser.add_argument("--minutes", type=float)
    given = parser.parse_args()
    torch.set_flush_denormal(True)
    sizes, settings, kind = read_settings(given.settings)
    data = Dataset.read(given.dataset, given.drafts)
    given.out.mkdir(parents=True, exist_ok=True)
    captions = [text for segment in data.segments for text in segment.captions]
    words = word_vectors(captions, given.text_weights, given.word_pieces, given.out / "words.pt")
    path = given.out / "statistics.json"
    if not path.exists():
        clips = [np.load(segment.features, mmap_mode="r") for segment in data.of(TRAINING)]
        Statistics.of(clips, lambda clip: local_path(torch.from_numpy(clip[:, :ROOT]), FRAME_SECONDS).numpy()).write(
            path
        )
    statistics = Statistics.read(path)
    torch.manual_seed(settings.seed)
    network = new_network(kind, dataclasses.replace(sizes, styles=len(data.styles)), statistics)
    drawers = [
        Drawer(data.of(split), data.skeleton, statistics, words, data.styles, settings.most_frames)
        for split in (TRAINING, VALIDATION)
    ]

    def log(entry):
        with (given.out / "log.jsonl").open("a") as stream:
            stream.write(json.dumps(entry) + "\n")
        print(
            json.dumps({name: round(value, 5) if isinstance(value, float) else value for name, value in entry.items()}),
            flush=True,
        )

    trainer = Trainer(network, data.skeleton, *drawers, settings, keeper(given.out), log)
    if (given.out / "last.pt").exists():
        trainer.restore(torch.load(given.out / "last.pt", weights_only=False))
    print(
        f"{parameter_count(network)} weights, {len(drawers[0].segments)} clips to learn from, step {trainer.step}",
        flush=True,
    )
    print(trainer.run(None if given.minutes is None else 60.0 * given.minutes) or "out of time", flush=True)


if __name__ == "__main__":
    main()
