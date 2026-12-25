"""Draws training batches from a dataset: clips cut, turned and normalised, with their words, styles and targets."""

import dataclasses

import numpy as np
import torch

from motion_model import layout
from motion_model.dataset import source_weights
from motion_model.network import LENGTHS
from motion_model.scorer import turned
from motion_model.targets import draw_mask

LEAST_FRAMES = 30


@dataclasses.dataclass
class Batch:
    """Clips (batch, frames, numbers; normalised) of different lengths, `frames` telling each from the padding after
    it."""

    clips: torch.Tensor
    frames: torch.Tensor
    words: torch.Tensor
    word_mask: torch.Tensor
    styles: torch.Tensor | None
    mask: torch.Tensor | None = None
    lengths: torch.Tensor | None = None


@dataclasses.dataclass(frozen=True)
class Mixture:
    """How often a clip loses its words, its style label or its targets, so that the network also learns to do
    without."""

    no_words: float = 0.1
    no_style: float = 0.5
    no_targets: float = 1.0


class WordVectors:
    """The word vectors of every caption, kept at 16 bits."""

    def __init__(self, vectors):
        self.vectors = vectors

    @classmethod
    def of(cls, captions, encode):
        """The vectors `encode` gives for each of `captions`."""
        return cls({text: encode(text).numpy().astype(np.float16) for text in sorted(set(captions))})

    def padded(self, captions):
        """The vectors of `captions` (None for no words), padded to the longest, and the mask of what is there."""
        found = [self.vectors[text] if text is not None else None for text in captions]
        width = next(iter(self.vectors.values())).shape[1]
        longest = max([len(vectors) for vectors in found if vectors is not None], default=1)
        words, mask = np.zeros((len(found), longest, width), np.float32), np.zeros((len(found), longest), bool)
        for row, vectors in enumerate(found):
            if vectors is not None:
                words[row, : len(vectors)], mask[row, : len(vectors)] = vectors, True
        return torch.from_numpy(words), torch.from_numpy(mask)


def length_class(seconds):
    """The class of `LENGTHS` nearest to `seconds`."""
    return int(np.argmin(np.abs(np.array(LENGTHS) - seconds)))


class Drawer:
    """Draws batches of `segments`; `most_frames` cuts longer clips at a random place."""

    def __init__(self, segments, skeleton, statistics, words, styles=(), most_frames=300, seconds=layout.FRAME_SECONDS):
        self.segments = tuple(segments)
        self.features = [np.load(segment.features, mmap_mode="r") for segment in self.segments]
        self.weights = source_weights(self.segments)
        self.skeleton, self.words, self.styles = skeleton, words, {name: index for index, name in enumerate(styles)}
        self.mean, self.spread = (torch.from_numpy(value) for value in (statistics.mean, statistics.spread))
        self.most_frames, self.seconds = most_frames, seconds

    def draw(self, size, random, mixture):
        """A batch of `size` clips of like length, as `random` draws them."""
        first = random.choice(len(self.segments), p=self.weights)
        near = np.array([abs(len(clip) - len(self.features[first])) for clip in self.features])
        reach = max(np.sort(near)[min(8 * size, len(near)) - 1], 1)
        likely = self.weights * (near <= reach)
        rows = random.choice(len(self.segments), size=size, p=likely / likely.sum())
        return self.batch(rows, random, mixture)

    def batch(self, rows, random, mixture):
        """The batch of the segments `rows`."""
        clips, masks, captions, styles = [], [], [], []
        for row in rows:
            segment, clip = self.segments[row], torch.from_numpy(np.array(self.features[row]))
            if len(clip) > self.most_frames:
                start = random.integers(len(clip) - self.most_frames + 1)
                clip = clip[start : start + self.most_frames]
                clip[:, [0, 2]] -= clip[0, [0, 2]].clone()
            angle = torch.tensor(random.uniform(0.0, 2.0 * np.pi), dtype=torch.float32)
            clips.append((turned(clip, angle.cos(), angle.sin()) - self.mean) / self.spread)
            dropped = random.random(3) < (mixture.no_words, mixture.no_style, mixture.no_targets)
            captions.append(None if dropped[0] else segment.captions[random.integers(len(segment.captions))])
            styles.append(-1 if dropped[1] or segment.style is None else self.styles[segment.style])
            masks.append(None if dropped[2] else draw_mask(len(clip), self.skeleton, random))
        longest = max(len(clip) for clip in clips)
        padded = torch.zeros(len(clips), longest, clips[0].shape[1])
        frames = torch.zeros(len(clips), longest, dtype=torch.bool)
        mask = torch.zeros_like(padded) if any(given is not None for given in masks) else None
        for row, clip in enumerate(clips):
            padded[row, : len(clip)], frames[row, : len(clip)] = clip, True
            if masks[row] is not None:
                mask[row, : len(clip)] = torch.from_numpy(masks[row]).float()
        words, word_mask = self.words.padded(captions)
        lengths = torch.tensor([length_class(len(self.features[row]) * self.seconds) for row in rows])
        known = torch.tensor(styles) if self.styles else None
        return Batch(padded, frames, words, word_mask, known, mask, lengths)
