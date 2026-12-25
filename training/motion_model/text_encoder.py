"""DistilBERT and its word pieces: turns a prompt into one vector per word piece.

The network and the tokenizer are written out here, so that training needs no more than PyTorch and the published
weights and word list, and so that the generator's copy has something to be compared with.
"""

import dataclasses
import pathlib
import unicodedata

import torch
from torch import nn
from torch.nn import functional

HEAD_WIDTH = 64
MOST_PIECES = 64
"""The most word pieces a prompt keeps, its first and last marks included."""
MOST_CHARACTERS = 100
UNKNOWN, FIRST, LAST, PADDING = "[UNK]", "[CLS]", "[SEP]", "[PAD]"


def _is_punctuation(character):
    code = ord(character)
    if 33 <= code <= 47 or 58 <= code <= 64 or 91 <= code <= 96 or 123 <= code <= 126:
        return True
    return unicodedata.category(character).startswith("P")


def _is_ideograph(character):
    code = ord(character)
    ranges = (
        (0x4E00, 0x9FFF), (0x3400, 0x4DBF), (0x20000, 0x2A6DF), (0x2A700, 0x2B73F),
        (0x2B740, 0x2B81F), (0x2B820, 0x2CEAF), (0xF900, 0xFAFF), (0x2F800, 0x2FA1F),
    )  # fmt: skip
    return any(first <= code <= last for first, last in ranges)


def _spaced(text):
    """`text` without control characters, with plain spaces and a space on both sides of every ideograph."""
    kept = []
    for character in text:
        category = unicodedata.category(character)
        if character in "\t\n\r" or category == "Zs":
            kept.append(" ")
        elif character in "\0\ufffd" or category.startswith("C"):
            continue
        elif _is_ideograph(character):
            kept.append(f" {character} ")
        else:
            kept.append(character)
    return "".join(kept)


def split_words(text):
    """The words of `text`, in lower case and without accents, each punctuation mark a word of its own."""
    words = []
    for token in _spaced(text).split():
        plain = unicodedata.normalize("NFD", token.lower())
        word = ""
        for character in plain:
            if unicodedata.category(character) == "Mn":
                continue
            if _is_punctuation(character):
                words.extend(filter(None, (word, character)))
                word = ""
            else:
                word += character
        if word:
            words.append(word)
    return words


class WordPieces:
    """Splits prompts into the pieces of a word list, the longest first."""

    def __init__(self, pieces):
        self.pieces = list(pieces)
        self.numbers = {piece: index for index, piece in enumerate(self.pieces)}

    @classmethod
    def read(cls, path):
        """Reads a word list with a piece on every line."""
        return cls(pathlib.Path(path).read_text(encoding="utf-8").rstrip("\n").split("\n"))

    def split(self, text):
        """The word pieces of `text`, without the marks around them."""
        found = []
        for word in split_words(text):
            found.extend(self._split_word(word))
        return found

    def _split_word(self, word):
        if len(word) > MOST_CHARACTERS:
            return [UNKNOWN]
        pieces, start = [], 0
        while start < len(word):
            end = len(word)
            while end > start and ("##" if start else "") + word[start:end] not in self.numbers:
                end -= 1
            if end == start:
                return [UNKNOWN]
            pieces.append(("##" if start else "") + word[start:end])
            start = end
        return pieces

    def encode(self, text):
        """The numbers of the pieces of `text` between its first and last marks, cut to `MOST_PIECES`."""
        pieces = self.split(text)[: MOST_PIECES - 2]
        return [self.numbers[piece] for piece in (FIRST, *pieces, LAST)]


@dataclasses.dataclass(frozen=True)
class TextSizes:
    """How large a text encoder is; DistilBERT's sizes."""

    pieces: int = 30522
    positions: int = 512
    layers: int = 6
    width: int = 768


class TextLayer(nn.Module):
    """One layer of the encoder, each half followed by its norm."""

    def __init__(self, width):
        super().__init__()
        self.attn = nn.ModuleDict({part: nn.Linear(width, width) for part in "qkvo"})
        self.norm1 = nn.LayerNorm(width, eps=1e-12)
        self.ff = nn.ModuleDict({"1": nn.Linear(width, 4 * width), "2": nn.Linear(4 * width, width)})
        self.norm2 = nn.LayerNorm(width, eps=1e-12)

    def forward(self, values, mask):
        split = lambda x: x.unflatten(-1, (-1, HEAD_WIDTH)).transpose(1, 2)
        q, k, v = (split(self.attn[part](values)) for part in "qkv")
        found = functional.scaled_dot_product_attention(
            q, k, v, attn_mask=None if mask is None else mask[:, None, None]
        )
        values = self.norm1(values + self.attn["o"](found.transpose(1, 2).flatten(-2)))
        return self.norm2(values + self.ff["2"](functional.gelu(self.ff["1"](values))))


class TextEncoder(nn.Module):
    """The encoder: one vector per word piece."""

    def __init__(self, sizes=TextSizes()):
        super().__init__()
        self.sizes = sizes
        self.word = nn.Embedding(sizes.pieces, sizes.width)
        self.position = nn.Embedding(sizes.positions, sizes.width)
        self.norm = nn.LayerNorm(sizes.width, eps=1e-12)
        self.layers = nn.ModuleList(TextLayer(sizes.width) for _ in range(sizes.layers))

    def forward(self, pieces, mask=None):
        """The vectors (batch, pieces, width) of the piece numbers `pieces`; `mask` tells them from padding."""
        places = torch.arange(pieces.shape[1], device=pieces.device)
        values = self.norm(self.word(pieces) + self.position(places))
        for layer in self.layers:
            values = layer(values, mask)
        return values

    @classmethod
    def read(cls, path):
        """Reads the published PyTorch weights of DistilBERT base uncased."""
        encoder = cls()
        encoder.load_published(torch.load(path, map_location="cpu", weights_only=True))
        return encoder.eval()

    def load_published(self, published):
        """Takes the weights `published` by name, as DistilBERT's authors name them."""
        parts = {"attention.q_lin": "attn.q", "attention.k_lin": "attn.k", "attention.v_lin": "attn.v"}
        parts |= {"attention.out_lin": "attn.o", "ffn.lin1": "ff.1", "ffn.lin2": "ff.2"}
        parts |= {"sa_layer_norm": "norm1", "output_layer_norm": "norm2"}
        names = {
            "word.weight": "embeddings.word_embeddings.weight",
            "position.weight": "embeddings.position_embeddings.weight",
        }
        kinds = ("weight", "bias")
        names |= {f"norm.{kind}": f"embeddings.LayerNorm.{kind}" for kind in kinds}
        for index in range(self.sizes.layers):
            theirs = f"transformer.layer.{index}"
            names |= {
                f"layers.{index}.{ours}.{kind}": f"{theirs}.{part}.{kind}"
                for part, ours in parts.items()
                for kind in kinds
            }
        self.load_state_dict({ours: published[f"distilbert.{name}"] for ours, name in names.items()})


def pooled(vectors):
    """The mean of the word vectors `vectors` (pieces, width) between the first mark and the last."""
    return vectors[1:-1].mean(dim=0)


def encode(encoder, pieces, text):
    """The vectors (pieces, width) of `text`."""
    with torch.no_grad():
        return encoder(torch.tensor([pieces.encode(text)]))[0]
