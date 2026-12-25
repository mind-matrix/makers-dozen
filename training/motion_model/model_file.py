"""Writes and reads the GGUF files the generator loads: the motion model and the text encoder."""

import dataclasses
import hashlib
import json
import pathlib

import gguf
import numpy as np
import torch
from gguf import quants

from motion_model import layout
from motion_model.network import MotionNetwork, Sizes
from motion_model.scorer import Scorer, ScorerSizes
from motion_model.text_encoder import TextEncoder, TextSizes, WordPieces

FORMAT = 1
MOTION, TEXT = "md.motion", "md.text"
ATTENTION = {f"{kind}.{part}.weight": f"{kind}.{part}.weight" for kind in ("attn", "cross") for part in "qkvo"}
FEED_FORWARD = {
    f"ff.{ours}.{kind}": f"ff.{theirs}.{kind}"
    for ours, theirs in (("first", 1), ("second", 2))
    for kind in ("weight", "bias")
}


@dataclasses.dataclass
class ModelCard:
    """What a model file says about itself beside its weights."""

    version: str
    skeleton: layout.Skeleton
    licence: str = "MIT"
    credits: tuple = ()
    sources: tuple = ()
    terms: tuple = ()
    styles: tuple = ()
    steps: int = 16
    noise_width: float = 5.0
    text_guidance: float = 2.0
    target_guidance: float = 2.0
    text_model_sha256: str = ""
    manifest_sha256: str = ""
    code_commit: str = ""
    evaluation: dict = dataclasses.field(default_factory=dict)
    is_pilot: bool = False
    captions: tuple = ()
    caption_takes: tuple = ()


def sha256(path):
    """The SHA-256 of the file `path` as lower case hexadecimal."""
    with pathlib.Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def _stage_names(sizes):
    """The file's name of every tensor of the two stages, by its name in the network."""
    names = {}
    for stage, layers in (("root", sizes.root_layers), ("body", sizes.body_layers)):
        for kind in ("weight", "bias"):
            names |= {
                f"{stage}.time.first.{kind}": f"{stage}.time.1.{kind}",
                f"{stage}.time.second.{kind}": f"{stage}.time.2.{kind}",
                f"{stage}.enter.{kind}": f"{stage}.in.{kind}",
                f"{stage}.leave.{kind}": f"{stage}.out.{kind}",
            }
        for index in range(layers):
            names[f"{stage}.layers.{index}.mod"] = f"{stage}.{index}.mod"
            names |= {
                f"{stage}.layers.{index}.{ours}": f"{stage}.{index}.{theirs}"
                for ours, theirs in (ATTENTION | FEED_FORWARD).items()
            }
    return names


def motion_tensor_names(sizes):
    """The file's name of every tensor of a motion network, by its name in the network."""
    names = {"text_start": "text.start"}
    if sizes.styles:
        names["style_embedding"] = "style.embedding"
    names |= {"mean": "mean", "spread": "spread", "local_scale": "local.scale", "local_offset": "local.offset"}
    for ours, theirs in (("first", 1), ("second", 2)):
        names |= {f"length.{ours}.{kind}": f"length.{theirs}.{kind}" for kind in ("weight", "bias")}
    return names | _stage_names(sizes)


def scorer_tensor_names(sizes):
    """The file's name of every tensor of a scorer, by its name in the scorer."""
    names = {}
    for half, layers in (("motion", sizes.motion_layers), ("text", sizes.text_layers)):
        names[f"{half}.start"] = f"scorer.{half}.start"
        for kind in ("weight", "bias"):
            names |= {
                f"{half}.enter.{kind}": f"scorer.{half}.in.{kind}",
                f"{half}.leave.{kind}": f"scorer.{half}.out.{kind}",
            }
        for index in range(layers):
            names |= {
                f"{half}.layers.{index}.{ours}": f"scorer.{half}.{index}.{theirs}"
                for ours, theirs in (ATTENTION | FEED_FORWARD).items()
                if not ours.startswith("cross")
            }
    return names


def text_tensor_names(sizes):
    """The file's name of every tensor of a text encoder, by its name in the encoder."""
    names = {"word.weight": "embeddings.word.weight", "position.weight": "embeddings.position.weight"}
    names |= {f"norm.{kind}": f"embeddings.norm.{kind}" for kind in ("weight", "bias")}
    parts = [*(f"attn.{part}" for part in "qkvo"), "norm1", "ff.1", "ff.2", "norm2"]
    for index in range(sizes.layers):
        names |= {
            f"layers.{index}.{part}.{kind}": f"layer.{index}.{part}.{kind}"
            for part in parts
            for kind in ("weight", "bias")
        }
    return names


def _is_linear(name):
    return name.endswith(".weight") and "norm" not in name and "embeddings" not in name


def _put_list(writer, key, values):
    if len(values):
        writer.add_array(key, list(values))


def _finish(writer):
    writer.write_header_to_file()
    writer.write_kv_data_to_file()
    writer.write_tensors_to_file()
    writer.close()


def write_motion_model(path, network, card, scorer=None, caption_vectors=None):
    """Writes `network` with what `card` says of it, and the `scorer` with the unit vectors of the card's captions, one
    row each. Linear weights are kept at 16 bits and everything else at 32."""
    writer = gguf.GGUFWriter(path, "md-motion")
    put = lambda key: f"{MOTION}.{key}"
    sizes, skeleton = network.sizes, card.skeleton
    writer.add_uint32(put("format"), FORMAT)
    writer.add_string(put("version"), card.version)
    writer.add_uint32(put("feature_layout"), layout.VERSION)
    writer.add_float32(put("frame_seconds"), network.seconds)
    writer.add_array(put("bones"), list(skeleton.names))
    writer.add_array(put("bone_parents"), [int(parent) for parent in skeleton.parents])
    writer.add_array(put("rest_rotations"), [float(value) for value in np.ravel(skeleton.rest_rotations)])
    writer.add_array(put("rest_offsets"), [float(value) for value in np.ravel(skeleton.rest_offsets)])
    for stage, layers, width in (
        ("root", sizes.root_layers, sizes.root_width),
        ("body", sizes.body_layers, sizes.body_width),
    ):
        writer.add_uint32(put(f"{stage}.layers"), layers)
        writer.add_uint32(put(f"{stage}.width"), width)
        writer.add_uint32(put(f"{stage}.heads"), width // 64)
    writer.add_uint32(put("steps"), card.steps)
    for key in ("noise_width", "text_guidance", "target_guidance"):
        writer.add_float32(put(key), getattr(card, key))
    for key in ("text_model_sha256", "manifest_sha256", "code_commit", "licence"):
        writer.add_string(put(key), getattr(card, key))
    for key in ("credits", "sources", "terms", "styles"):
        _put_list(writer, put(key), getattr(card, key))
    writer.add_string(put("evaluation"), json.dumps(card.evaluation, sort_keys=True))
    writer.add_bool(put("is_pilot"), card.is_pilot)
    tensors = {theirs: network.state_dict()[ours] for ours, theirs in motion_tensor_names(sizes).items()}
    if scorer is not None:
        for half in ("motion", "text"):
            writer.add_uint32(put(f"scorer.{half}.layers"), getattr(scorer.sizes, f"{half}_layers"))
        writer.add_uint32(put("scorer.width"), scorer.sizes.width)
        writer.add_uint32(put("scorer.heads"), scorer.sizes.width // 64)
        tensors |= {theirs: scorer.state_dict()[ours] for ours, theirs in scorer_tensor_names(scorer.sizes).items()}
    if caption_vectors is not None and len(card.captions):
        _put_list(writer, put("captions"), card.captions)
        _put_list(writer, put("captions.takes"), card.caption_takes)
        writer.add_tensor("captions.vectors", np.ascontiguousarray(caption_vectors, dtype=np.float16))
    for name, tensor in tensors.items():
        kind = np.float16 if _is_linear(name) else np.float32
        writer.add_tensor(name, np.ascontiguousarray(tensor.detach().cpu().numpy(), dtype=kind))
    _finish(writer)


def write_text_model(path, encoder, pieces, version, licence="Apache-2.0"):
    """Writes the text `encoder` and its word `pieces`, linear weights at 8 bits and everything else at 32."""
    writer = gguf.GGUFWriter(path, "md-text")
    put = lambda key: f"{TEXT}.{key}"
    writer.add_uint32(put("format"), FORMAT)
    writer.add_string(put("version"), version)
    writer.add_string(put("licence"), licence)
    writer.add_uint32(put("layers"), encoder.sizes.layers)
    writer.add_uint32(put("width"), encoder.sizes.width)
    writer.add_uint32(put("heads"), encoder.sizes.width // 64)
    writer.add_array(put("word_pieces"), pieces.pieces)
    weights = encoder.state_dict()
    for ours, theirs in text_tensor_names(encoder.sizes).items():
        values = np.ascontiguousarray(weights[ours].cpu().numpy(), dtype=np.float32)
        if _is_linear(theirs):
            kind = gguf.GGMLQuantizationType.Q8_0
            writer.add_tensor(theirs, quants.quantize(values, kind), raw_dtype=kind)
        else:
            writer.add_tensor(theirs, values)
    _finish(writer)


class ModelReader:
    """Reads a GGUF file's values by key and its tensors by name, as 32 bit numbers."""

    def __init__(self, path):
        self._reader = gguf.GGUFReader(path)
        self._tensors = {tensor.name: tensor for tensor in self._reader.tensors}

    def value(self, key, default=None):
        """The value of `key`."""
        field = self._reader.get_field(key)
        return default if field is None else field.contents()

    def names(self):
        """The names of the tensors."""
        return list(self._tensors)

    def tensor(self, name):
        """The tensor `name`, rows first."""
        tensor = self._tensors[name]
        values = quants.dequantize(tensor.data, tensor.tensor_type)
        return torch.from_numpy(np.array(values, dtype=np.float32).reshape(tuple(int(n) for n in tensor.shape[::-1])))


def read_motion_model(path):
    """The network, the scorer (or None) and the card of the motion model `path`."""
    reader = ModelReader(path)
    value = lambda key, default=None: reader.value(f"{MOTION}.{key}", default)
    if value("format") != FORMAT or value("feature_layout") != layout.VERSION:
        raise ValueError(f"{path}: made for another format or feature layout")
    styles = tuple(value("styles", ()))
    sizes = Sizes(
        root_layers=value("root.layers"),
        root_width=value("root.width"),
        body_layers=value("body.layers"),
        body_width=value("body.width"),
        features=len(reader.tensor("mean")),
        styles=len(styles),
        text_width=len(reader.tensor("text.start")),
    )
    network = MotionNetwork(sizes, value("frame_seconds"))
    names = motion_tensor_names(sizes)
    network.load_state_dict(network.state_dict() | {ours: reader.tensor(theirs) for ours, theirs in names.items()})
    scorer = None
    if value("scorer.width") is not None:
        scorer_sizes = ScorerSizes(
            motion_layers=value("scorer.motion.layers"),
            text_layers=value("scorer.text.layers"),
            width=value("scorer.width"),
            features=sizes.features,
            text_width=sizes.text_width,
        )
        scorer = Scorer(scorer_sizes)
        scorer.load_state_dict(
            {ours: reader.tensor(theirs) for ours, theirs in scorer_tensor_names(scorer_sizes).items()}
        )
        scorer.eval()
    bones = value("bones")
    skeleton = layout.Skeleton(
        tuple(bones),
        tuple(value("bone_parents")),
        np.reshape(value("rest_rotations"), (len(bones), 4)),
        np.reshape(value("rest_offsets"), (len(bones), 3)),
    )
    plain = ("version", "licence", "steps", "noise_width", "text_guidance", "target_guidance", "text_model_sha256")
    plain += ("manifest_sha256", "code_commit", "is_pilot")
    card = ModelCard(
        skeleton=skeleton,
        styles=styles,
        evaluation=json.loads(value("evaluation")),
        captions=tuple(value("captions", ())),
        caption_takes=tuple(value("captions.takes", ())),
        **{key: value(key) for key in plain},
        **{key: tuple(value(key, ())) for key in ("credits", "sources", "terms")},
    )
    return network.eval(), scorer, card


def read_caption_vectors(path):
    """The unit vectors of the captions of the motion model `path`, in the order of its card's, or None."""
    reader = ModelReader(path)
    return reader.tensor("captions.vectors").float().numpy() if "captions.vectors" in reader.names() else None


def read_text_model(path):
    """The text encoder and the word pieces of the text model `path`."""
    reader = ModelReader(path)
    pieces = WordPieces(reader.value(f"{TEXT}.word_pieces"))
    sizes = TextSizes(
        pieces=len(pieces.pieces),
        positions=len(reader.tensor("embeddings.position.weight")),
        layers=reader.value(f"{TEXT}.layers"),
        width=reader.value(f"{TEXT}.width"),
    )
    encoder = TextEncoder(sizes)
    encoder.load_state_dict({ours: reader.tensor(theirs) for ours, theirs in text_tensor_names(sizes).items()})
    return encoder.eval(), pieces
