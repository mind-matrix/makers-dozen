from types import SimpleNamespace

import numpy as np
import pytest
import torch

from motion_model.dataset import DatasetError
from motion_model.export import caption_index, check_release


def data(terms=("release",), has_drafts=False):
    sources = tuple({"id": f"source {index}", "terms": each} for index, each in enumerate(terms))
    return SimpleNamespace(sources=sources, has_drafts=has_drafts)


def test_a_release_needs_approved_captions_and_settled_terms():
    check_release(data())
    with pytest.raises(DatasetError, match="approved"):
        check_release(data(has_drafts=True))
    with pytest.raises(DatasetError, match="source 1 is not"):
        check_release(data(terms=("release", "pending")))


def test_the_index_has_each_caption_once_with_the_clip_it_was_first_found_on():
    clips = [
        SimpleNamespace(name="a", captions=("walks", "runs")),
        SimpleNamespace(name="b", captions=("runs", "sits")),
    ]
    words = {text: torch.full((2, 4), float(index)) for index, text in enumerate(("walks", "runs", "sits"))}
    scorer = SimpleNamespace(text=lambda vectors: vectors.mean(1))
    texts, takes, found = caption_index(clips, scorer, words)
    assert texts == ["walks", "runs", "sits"]
    assert takes == ["a", "a", "b"]
    assert np.array_equal(found[:, 0], [0.0, 1.0, 2.0])
