"""Writes what training left as the files the generator loads, with a model card.

    python -m motion_model.export --dataset <dir> --run <the --out of train> --text-weights pytorch_model.bin
        --word-pieces vocab.txt --version 0.1 --out <dir> [--evaluation evaluation.json] [--release]

Writes `text-<version>.gguf`, `motion-<version>.gguf` with the scorer and an index of the training captions, and
`motion-<version>.md`, which lists every source, licence and credit. `--release` refuses a model that learned from
captions nobody approved or from a source whose terms are pending; without it such a model is marked as a pilot.
"""

import argparse
import json
import pathlib
import subprocess

import torch

from motion_model.dataset import RELEASE, TRAINING, Dataset, DatasetError, Statistics
from motion_model.model_file import ModelCard, sha256, write_motion_model, write_text_model
from motion_model.network import parameter_count
from motion_model.scorer import Scorer
from motion_model.text_encoder import TextEncoder, WordPieces
from motion_model.train import new_network, read_settings

TEXT_CREDIT = "DistilBERT base uncased, Copyright The Hugging Face Team, Apache-2.0"


def check_release(data):
    """Refuses a dataset a released model must not learn from."""
    if data.has_drafts:
        raise DatasetError("a release needs captions that a person has approved")
    pending = [source["id"] for source in data.sources if source["terms"] != RELEASE]
    if pending:
        raise DatasetError(f"a release needs sources whose terms are settled; {', '.join(pending)} is not")


def caption_index(segments, scorer, words):
    """The distinct captions of `segments`, the segment each was first found on and their vectors."""
    first = {}
    for segment in segments:
        for text in segment.captions:
            first.setdefault(text, segment.name)
    texts, found = list(first), []
    with torch.no_grad():
        for text in texts:
            found.append(scorer.text(words[text].float()[None])[0])
    return texts, [first[text] for text in texts], torch.stack(found).numpy()


def card_text(card, data, weights):
    """The model card in Markdown."""
    kept = {
        split: sum(each.frames for each in data.of(split)) / 30.0 / 3600.0
        for split in ("training", "validation", "test")
    }
    lines = [
        f"# Motion model {card.version}", "",
        "A pilot, not for release: nobody has approved its captions, or a source's terms are pending." if card.is_pilot
        else "", f"{weights:,} weights. Licence of the weights: {card.licence}.", "",
        "| Set | Hours, mirror images included |", "|---|---|",
        *(f"| {split} | {hours:.2f} |" for split, hours in kept.items()), "",
        "| Source | Licence | Terms | Credit |", "|---|---|---|---|",
        *(f"| {each['id']} | {each['licence']} | {each['terms']} | {each['attribution']} |" for each in data.sources),
        "", f"Text encoder: {TEXT_CREDIT}.", "",
        f"Dataset manifest SHA-256 `{card.manifest_sha256}`, code `{card.code_commit}`.",
    ]  # fmt: skip
    if card.evaluation:
        lines += ["", "```json", json.dumps(card.evaluation, indent=1, sort_keys=True), "```"]
    return "\n".join(line for line in lines if line is not None) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("dataset", "run", "text-weights", "word-pieces", "out"):
        parser.add_argument(f"--{name}", type=pathlib.Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--evaluation", type=pathlib.Path)
    parser.add_argument("--release", action="store_true")
    given = parser.parse_args()
    data = Dataset.read(given.dataset, drafts=not given.release)
    if given.release:
        check_release(data)
    sizes, settings, kind = read_settings(
        given.run / "settings.json" if (given.run / "settings.json").exists() else None
    )
    network = new_network(
        kind, type(sizes)(**{**vars(sizes), "styles": len(data.styles)}), Statistics.read(given.run / "statistics.json")
    )
    network.load_state_dict(torch.load(given.run / "best.pt", weights_only=True))
    scorer = Scorer().eval()
    scorer.load_state_dict(torch.load(given.run / "scorer.pt", weights_only=True))
    words = torch.load(given.run / "words.pt", weights_only=True)
    given.out.mkdir(parents=True, exist_ok=True)
    text_file = given.out / f"text-{given.version}.gguf"
    write_text_model(text_file, TextEncoder.read(given.text_weights), WordPieces.read(given.word_pieces), given.version)
    captions, takes, vectors = caption_index(data.of(TRAINING), scorer, words)
    here = pathlib.Path(__file__).resolve().parent
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=here, capture_output=True, text=True).stdout.strip()
    card = ModelCard(
        version=given.version,
        skeleton=data.skeleton,
        credits=(*(source["attribution"] for source in data.sources), TEXT_CREDIT),
        sources=tuple(source["id"] for source in data.sources),
        terms=data.terms,
        styles=data.styles,
        noise_width=settings.noise_width,
        text_model_sha256=sha256(text_file),
        manifest_sha256=data.manifest_sha256,
        code_commit=commit,
        evaluation=json.loads(given.evaluation.read_text()) if given.evaluation else {},
        is_pilot=data.has_drafts or any(terms != RELEASE for terms in data.terms),
        captions=tuple(captions),
        caption_takes=tuple(takes),
    )
    model_file = given.out / f"motion-{given.version}.gguf"
    write_motion_model(model_file, network, card, scorer, vectors)
    (given.out / f"motion-{given.version}.md").write_text(card_text(card, data, parameter_count(network)))
    print(f"{model_file}: {model_file.stat().st_size / 1e6:.1f} MB, {len(captions)} captions")


if __name__ == "__main__":
    main()
