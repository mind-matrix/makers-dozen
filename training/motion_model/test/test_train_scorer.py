from types import SimpleNamespace

import numpy as np
import torch

from motion_model import layout
from motion_model.batches import Drawer, WordVectors
from motion_model.dataset import Statistics
from motion_model.measures import retrieval
from motion_model.scorer import Scorer, ScorerSizes
from motion_model.train_scorer import PairDrawer, pair_loss, train, vectors

SKELETON = layout.Skeleton(("root",), (-1,), np.array([[0.0, 0.0, 0.0, 1.0]]), np.zeros((1, 3)))
WIDTH = layout.width(1)
KINDS = 6


def segments(directory, count, seed):
    """Clips of `KINDS` captions, each caption a height the body is held at."""
    random, made = np.random.default_rng(seed), []
    for index in range(count):
        rows = random.normal(0.0, 0.01, (20, WIDTH)).astype(np.float32)
        rows[:, 1] += index % KINDS
        rows[:, 3] += 1.0
        path = directory / f"{seed}-{index}.npy"
        np.save(path, rows)
        made.append(SimpleNamespace(features=path, captions=(f"kind {index % KINDS}",), style=None, source="s"))
    return made


def test_pairs_that_say_the_same_do_not_compete():
    motions = texts = torch.eye(4)[[0, 0, 1, 2]]
    same, apart = torch.tensor([0, 0, 1, 2]), torch.arange(4)
    assert pair_loss(motions, texts, same) < 0.01
    # Two clips with the same vector and other groups: each has two equal choices, so the loss is log 2 for them.
    assert np.isclose(float(pair_loss(motions, texts, apart)), 0.5 * np.log(2.0), atol=0.01)


def test_finds_the_captions_of_clips_it_has_not_seen(tmp_path):
    torch.manual_seed(0)
    random = np.random.default_rng(3)
    words = WordVectors({f"kind {kind}": random.normal(size=(3, 16)).astype(np.float16) for kind in range(KINDS)})
    learn, check = segments(tmp_path, 48, 1), segments(tmp_path, 18, 2)
    statistics = Statistics.of([np.load(each.features) for each in learn], lambda clip: clip[:, :4])
    learn, check = (PairDrawer(Drawer(each, SKELETON, statistics, words)) for each in (learn, check))
    scorer = Scorer(ScorerSizes(1, 1, 64, WIDTH, 16))
    trained = train(scorer, learn, check, steps=400, batch=16, rate=1e-3, check_every=50, log=lambda line: None)
    assert retrieval(*vectors(trained, check), size=KINDS)[0] > 0.9
