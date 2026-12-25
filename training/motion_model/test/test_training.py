from types import SimpleNamespace

import numpy as np
import pytest
import torch

from motion_model import layout
from motion_model.batches import Drawer, Mixture, WordVectors
from motion_model.dataset import Statistics
from motion_model.network import MotionNetwork, Sizes, local_path
from motion_model.sampling import Condition, Guidance, sample
from motion_model.training import DIVERGED, FINISHED, Phase, Settings, Trainer

NAMES = ("root", "foot.L", "toe2-1.L", "foot.R", "toe2-1.R", "wrist.L")
OFFSETS = np.array([[0, 0, 0], [0.1, -0.9, 0], [0, 0, 0.15], [-0.1, -0.9, 0], [0, 0, 0.15], [0.2, 0.5, 0]], dtype=float)
SKELETON = layout.Skeleton(NAMES, (-1, 0, 1, 0, 3, 0), np.tile([0.0, 0.0, 0.0, 1.0], (6, 1)), OFFSETS)
WIDTH = layout.width(6)
FRAMES = 24
COUNT = 8


def clip(index):
    """A stiff body: every clip is at its own height, and turns and goes its own way."""
    rows = np.zeros((FRAMES, WIDTH), dtype=np.float32)
    height, speed, rate = 0.6 + 0.1 * index, (index % 4) * 0.5, (1.0 if index < 4 else -1.0)
    reach = OFFSETS + np.where(np.array(SKELETON.parents)[:, None] > 0, OFFSETS[list(SKELETON.parents)], 0.0)
    for frame in range(FRAMES):
        angle = rate * frame / 30.0
        cos, sin = np.cos(angle), np.sin(angle)
        turn = np.array([[cos, 0, sin], [0, 1, 0], [-sin, 0, cos]])
        rows[frame, :5] = 0.0, height, speed * frame / 30.0, cos, sin
        rows[frame, layout.positions(6)] = (reach @ turn.T + [0.0, height, 0.0]).ravel()
        rows[frame, layout.rotations(6)] = np.tile(turn[:, :2].T.ravel(), 6)
    return rows


@pytest.fixture
def drawer(tmp_path):
    clips = [clip(index) for index in range(COUNT)]
    segments = []
    for index, each in enumerate(clips):
        np.save(tmp_path / f"{index}.npy", each)
        features = tmp_path / f"{index}.npy"
        segments.append(SimpleNamespace(features=features, captions=(f"clip {index}",), style=None, source="s"))
    path = lambda each: local_path(torch.from_numpy(each[:, :5]), 1.0 / 30.0).numpy()
    random = np.random.default_rng(0)
    vectors = WordVectors({f"clip {index}": random.normal(size=(4, 16)).astype(np.float16) for index in range(COUNT)})
    return Drawer(segments, SKELETON, Statistics.of(clips, path), vectors)


def network(drawer):
    torch.manual_seed(0)
    found = MotionNetwork(Sizes(2, 128, 1, 64, features=WIDTH, text_width=16))
    path = lambda each: local_path(torch.from_numpy(each[:, :5].copy()), 1.0 / 30.0).numpy()
    statistics = Statistics.of([np.array(each) for each in drawer.features], path)
    for name in ("mean", "spread", "local_scale", "local_offset"):
        getattr(found, name).copy_(torch.from_numpy(getattr(statistics, name)))
    return found


def settings(steps, rate, **changes):
    phase = Phase(steps, rate, rate * 0.1, 0.0, Mixture(no_words=0.1, no_targets=1.0), moment_middle=-0.8)
    values = dict(phases=(phase,), batch=16, warm_up=20, decay=0.99, check_every=50, patience=100)
    return Settings(**values | changes)


def test_learns_eight_clips_by_heart(drawer):
    kept = {}
    trainer = Trainer(
        network(drawer),
        SKELETON,
        drawer,
        drawer,
        settings(700, 2e-3, noise_width=2.0),
        kept.__setitem__,
        lambda entry: None,
    )
    assert trainer.run() == FINISHED
    learned = trainer.average
    learned.load_state_dict(kept["best"])
    heights = np.array([each[:, 1].mean() for each in drawer.features])
    for index in range(COUNT):
        noise = torch.randn(FRAMES, WIDTH, generator=torch.Generator().manual_seed(index))
        words = torch.from_numpy(drawer.words.vectors[f"clip {index}"].astype(np.float32))
        made = (
            sample(learned, noise, Condition(words=words), Guidance(text=1.0), noise_width=2.0) * learned.spread
            + learned.mean
        )
        assert np.abs(heights - float(made[:, 1].mean())).argmin() == index


def test_a_diverging_run_stops_and_keeps_the_weights_from_before(drawer):
    kept, log = {}, []
    trainer = Trainer(network(drawer), SKELETON, drawer, drawer, settings(100, 1e-3), kept.__setitem__, log.append)
    trainer.run()
    good = {name: value.clone() for name, value in kept["last"]["network"].items()}
    wild = settings(1000, 50.0, warm_up=0, clip_gradient=1e9, most_rising=30, check_every=10)
    trainer = Trainer(network(drawer), SKELETON, drawer, drawer, wild, kept.__setitem__, log.append)
    trainer.restore(kept["last"])
    assert trainer.run() == DIVERGED
    assert trainer.step < 1000
    assert log[-1]["end"] == DIVERGED
    assert all(torch.equal(value, kept["last"]["network"][name]) for name, value in good.items())


def test_goes_on_from_a_stored_state_as_if_never_stopped(drawer):
    kept = {}
    whole = Trainer(
        network(drawer), SKELETON, drawer, drawer, settings(20, 1e-3), lambda name, state: None, lambda entry: None
    )
    whole.run()
    first = Trainer(network(drawer), SKELETON, drawer, drawer, settings(20, 1e-3), kept.__setitem__, lambda entry: None)
    while first.step < 10:
        first.run(seconds=0.0)
    second = Trainer(
        network(drawer), SKELETON, drawer, drawer, settings(20, 1e-3), kept.__setitem__, lambda entry: None
    )
    second.restore(kept["last"])
    second.run()
    for name, value in whole.network.state_dict().items():
        assert torch.equal(value, second.network.state_dict()[name]), name


def test_the_rate_warms_up_and_falls():
    both = Settings(phases=(Phase(100, 2.0, 2.0, 0.0, Mixture()), Phase(100, 1.0, 0.0, 0.0, Mixture())), warm_up=10)
    assert np.isclose(both.phase_at(4)[1], 1.0)
    assert np.isclose(both.phase_at(50)[1], 2.0)
    assert both.phase_at(150)[0] is both.phases[1]
    assert np.isclose(both.phase_at(150)[1], 0.5)


def test_batches_hold_whole_clips_without_the_padding(drawer):
    batch = drawer.draw(6, np.random.default_rng(0), Mixture(no_words=0.0, no_targets=0.0))
    assert batch.clips.shape == (6, FRAMES, WIDTH)
    assert batch.frames.all() and batch.mask.any()
    assert batch.word_mask.all()
    assert drawer.draw(6, np.random.default_rng(0), Mixture(no_words=1.0)).word_mask.sum() == 0
    assert drawer.draw(6, np.random.default_rng(0), Mixture(no_targets=1.0)).mask is None


def test_going_on_keeps_the_best_score_found_before(drawer):
    kept, log = {}, []
    first = Trainer(
        network(drawer), SKELETON, drawer, drawer, settings(20, 1e-3, check_every=10), kept.__setitem__, log.append
    )
    while first.step < 10:
        first.run(seconds=0.0)
    second = Trainer(
        network(drawer), SKELETON, drawer, drawer, settings(20, 1e-3, check_every=10), kept.__setitem__, log.append
    )
    second.restore(kept["last"] | {"best": 0.0, "best_step": 10})
    kept.pop("best")
    second.run()
    assert "best" not in kept
