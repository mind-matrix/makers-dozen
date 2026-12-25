"""Trains the scorer, which puts clips near the captions that describe them, on the training set of a dataset.

    python -m motion_model.train_scorer --dataset <dir> --run <the --out of train> [--steps 4000] [--batch 64]
    [--drafts]

Reads the statistics and word vectors that training left in `--run` and writes `scorer.pt` there.
"""

import argparse
import pathlib

import numpy as np
import torch
from torch.nn import functional

from motion_model.batches import Drawer, Mixture, WordVectors
from motion_model.dataset import TRAINING, VALIDATION, Dataset, Statistics
from motion_model.measures import retrieval
from motion_model.scorer import Scorer, faced_forward

HEAT = 0.1
"""What the nearness of a pair is divided by before the softmax."""
WORDS_ALONE = Mixture(no_words=0.0, no_style=1.0, no_targets=1.0)


def pair_loss(motions, texts, groups):
    """How well each clip finds its caption and each caption its clip in a batch of unit vectors. Pairs of the same
    group say the same, so they are left out of each other's choices."""
    near = motions @ texts.T / HEAT
    same = groups[:, None] == groups[None, :]
    near = near.masked_fill(same & ~torch.eye(len(near), dtype=torch.bool), float("-inf"))
    right = torch.arange(len(near))
    return 0.5 * (functional.cross_entropy(near, right) + functional.cross_entropy(near.T, right))


class PairDrawer:
    """Draws clips turned to face forward, their words, and the group of their first caption, which counts as what they
    show."""

    def __init__(self, drawer):
        self.drawer = drawer
        self.numbers = {}
        self.groups = np.array(
            [self.numbers.setdefault(each.captions[0], len(self.numbers)) for each in drawer.segments]
        )

    def pairs(self, rows, random):
        batch = self.drawer.batch(rows, random, WORDS_ALONE)
        clips = faced_forward(batch.clips * self.drawer.spread + self.drawer.mean)
        clips = (clips - self.drawer.mean) / self.drawer.spread * batch.frames[..., None]
        return clips, batch.frames, batch.words, batch.word_mask, torch.from_numpy(self.groups[rows])


def vectors(scorer, pairs, size=64):
    """The vectors of all clips and captions of the drawer `pairs`, and their groups."""
    random = np.random.default_rng(0)
    order = np.argsort([len(each) for each in pairs.drawer.features])
    motions, texts = [], []
    with torch.no_grad():
        for rows in np.array_split(order, max(len(order) // size, 1)):
            clips, frames, words, word_mask, _ = pairs.pairs(rows, random)
            motions.append(scorer.motion(clips, frames))
            texts.append(scorer.text(words, word_mask))
    back = np.argsort(order)
    return torch.cat(motions).numpy()[back], torch.cat(texts).numpy()[back], pairs.groups


def train(scorer, learn, check, steps, batch, rate=3e-4, check_every=250, log=print):
    """Trains `scorer` on the drawer `learn` and leaves it with the weights that did best on `check`."""
    optimizer = torch.optim.AdamW(scorer.parameters(), lr=rate, weight_decay=0.01)
    random, best, kept = np.random.default_rng(0), -1.0, None
    for step in range(1, steps + 1):
        rows = random.choice(len(learn.groups), size=batch, p=learn.drawer.weights)
        clips, frames, words, word_mask, groups = learn.pairs(rows, random)
        for group in optimizer.param_groups:
            group["lr"] = rate * min(step / 100.0, 1.0) * (1.0 - 0.9 * step / steps)
        with torch.autocast("cpu", torch.bfloat16):
            motions, texts = scorer.motion(clips, frames, 0.1), scorer.text(words, word_mask, 0.1)
        loss = pair_loss(motions.float(), texts.float(), groups)
        optimizer.zero_grad(set_to_none=True)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(scorer.parameters(), 1.0)
        optimizer.step()
        if step % check_every == 0 or step == steps:
            first, third = retrieval(*vectors(scorer.eval(), check))
            log(f"step {step} loss {float(loss.detach()):.3f} R@1 {first:.3f} R@3 {third:.3f}")
            if third + first > best:
                best, kept = third + first, {name: value.clone() for name, value in scorer.state_dict().items()}
    scorer.load_state_dict(kept)
    return scorer.eval()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dataset", type=pathlib.Path, required=True)
    parser.add_argument("--run", type=pathlib.Path, required=True)
    parser.add_argument("--steps", type=int, default=4000)
    parser.add_argument("--batch", type=int, default=64)
    parser.add_argument("--drafts", action="store_true")
    given = parser.parse_args()
    torch.set_flush_denormal(True)
    data, statistics = Dataset.read(given.dataset, given.drafts), Statistics.read(given.run / "statistics.json")
    words = WordVectors(
        {text: found.numpy() for text, found in torch.load(given.run / "words.pt", weights_only=True).items()}
    )
    drawers = [PairDrawer(Drawer(data.of(split), data.skeleton, statistics, words)) for split in (TRAINING, VALIDATION)]
    torch.manual_seed(0)
    scorer = train(Scorer(), *drawers, given.steps, given.batch, log=lambda line: print(line, flush=True))
    torch.save(scorer.state_dict(), given.run / "scorer.pt")


if __name__ == "__main__":
    main()
