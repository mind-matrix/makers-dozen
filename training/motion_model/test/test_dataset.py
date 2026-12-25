import json

import numpy as np
import pytest

from motion_model import layout
from motion_model.dataset import Dataset, DatasetError, Statistics, faces_a_way, source_weights

BONES = [
    {"name": "root", "parent": -1, "restRotation": [0.0, 0.0, 0.0, 1.0], "restTranslation": [0.0, 0.9, 0.0]},
    {"name": "head", "parent": 0, "restRotation": [0.0, 0.0, 0.0, 1.0], "restTranslation": [0.0, 0.6, 0.0]},
]


def caption(text="a person waves", reviewed=True, **more):
    return {"text": text, "author": "template", "by": "x", "reviewed": reviewed} | more


def segment(name, take, split="training", source="s", captions=None, **more):
    return {
        "segment": name, "source": source, "take": take, "split": split, "frames": 60, "clip": f"{name}.clip.json",
        "features": f"{name}.npy", "captions": [caption()] if captions is None else captions,
    } | more  # fmt: skip


def write(directory, segments, terms="release", **changes):
    manifest = {
        "formatVersion": 2, "featureLayout": 2, "bones": ["root", "head"], "segments": segments,
        "sources": [{"id": "s", "licence": "MIT", "attribution": "someone", "terms": terms}],
    } | changes  # fmt: skip
    (directory / "manifest.json").write_text(json.dumps(manifest))
    for each in segments:
        (directory / each["clip"]).write_text(json.dumps({"bones": BONES}))
    return directory


def test_reads_segments_with_their_sources_and_sets(tmp_path):
    write(
        tmp_path,
        [segment("a_0", "a"), segment("b_0", "b", split="test", style="old"), segment("c_0", "c", captions=[])],
    )
    data = Dataset.read(tmp_path)
    assert [each.name for each in data.of("training")] == ["a_0"]
    assert [each.name for each in data.of("test")] == ["b_0"]
    assert data.styles == ("old",)
    assert not data.has_drafts


@pytest.mark.parametrize(
    ("segments", "changes", "problem"),
    [
        ([segment("a_0", "a")], {"terms": "demo"}, "demonstrations only"),
        ([segment("a_0", "a"), segment("a_1", "a", split="test")], {}, "take s/a is in two sets"),
        (
            [segment("a_0", "a", performer="kim"), segment("b_0", "b", split="test", performer="kim")],
            {},
            "performer s/kim",
        ),
        ([segment("a_0", "a", captions=[caption(reviewed=False)])], {}, "approved"),
        ([segment("a_0", "a", source="other")], {}, "does not list"),
        ([segment("a_0", "a")], {"formatVersion": 1}, "version 2"),
        ([segment("a_0", "a")], {"featureLayout": 1}, "layout 1"),
    ],
    ids=["demo", "take", "performer", "draft", "source", "version", "layout"],
)
def test_refuses_what_must_not_be_trained_on(tmp_path, segments, changes, problem):
    write(tmp_path, segments, **changes)
    with pytest.raises(DatasetError, match=problem):
        Dataset.read(tmp_path)


def test_a_rewrite_is_as_approved_as_what_it_says_again(tmp_path):
    captions = [caption("a person waves"), caption("wave", reviewed=False, rewrites="a person waves")]
    write(tmp_path, [segment("a_0", "a", captions=captions)])
    assert Dataset.read(tmp_path).segments[0].captions == ("a person waves", "wave")


def test_a_pilot_may_learn_from_drafts_and_pending_sources_and_says_so(tmp_path):
    write(tmp_path, [segment("a_0", "a", captions=[caption(reviewed=False)])], terms="pending")
    data = Dataset.read(tmp_path, drafts=True)
    assert data.has_drafts
    assert data.terms == ("pending",)


def of_source(source, count):
    from types import SimpleNamespace

    return [SimpleNamespace(source=source) for _ in range(count)]


def test_no_source_takes_more_than_its_part():
    segments = of_source("100style", 80) + of_source("sam", 15) + of_source("cmu", 5)
    weights = source_weights(segments)
    assert np.isclose(weights.sum(), 1.0)
    assert np.isclose(weights[:80].sum(), 0.5)
    assert np.isclose(weights[80:95].sum(), 0.25)
    few = source_weights(of_source("100style", 10) + of_source("cmu", 90))
    assert np.allclose(few, 0.01)


def test_statistics_are_those_of_clips_that_face_every_way(tmp_path):
    random = np.random.default_rng(0)
    width = layout.width(2)
    clip = random.normal(0.3, 1.0, (400, width)).astype(np.float32)
    found = Statistics.of([clip], lambda each: each[:, :4])
    turned = []
    for angle in np.linspace(0.0, 2.0 * np.pi, 16, endpoint=False):
        cos, sin = np.cos(angle), np.sin(angle)
        other = clip.copy()
        other[:, 0], other[:, 2] = cos * clip[:, 0] + sin * clip[:, 2], cos * clip[:, 2] - sin * clip[:, 0]
        other[:, 3], other[:, 4] = cos * clip[:, 3] - sin * clip[:, 4], sin * clip[:, 3] + cos * clip[:, 4]
        for x in range(5, width - 4, 3):
            other[:, x], other[:, x + 2] = (
                cos * clip[:, x] + sin * clip[:, x + 2],
                cos * clip[:, x + 2] - sin * clip[:, x],
            )
        turned.append(other)
    turned = np.concatenate(turned)
    assert np.allclose(found.mean, turned.mean(0), atol=1e-5)
    assert np.allclose(found.spread, turned.std(0), atol=1e-5)
    assert np.allclose(found.local_scale, 1.0 / clip[:, :4].std(0), rtol=1e-5)
    assert faces_a_way(2).sum() == 4 + 2 * 6
    found.write(tmp_path / "statistics.json")
    assert np.array_equal(Statistics.read(tmp_path / "statistics.json").spread, found.spread)
