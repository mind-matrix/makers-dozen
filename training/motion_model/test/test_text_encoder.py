import numpy as np
import pytest
import torch

from motion_model.text_encoder import MOST_PIECES, TextEncoder, TextSizes, WordPieces, split_words

LIST = ["[PAD]", "[UNK]", "[CLS]", "[SEP]", "a", "walk", "##s", "##ing", "wal", "person", ",", "-", "s"]


def test_words_are_lowered_stripped_of_accents_and_cut_at_punctuation():
    assert split_words("A Pérson\twalks,then-stops 走る") == [
        "a",
        "person",
        "walks",
        ",",
        "then",
        "-",
        "stops",
        "走",
        "る",
    ]


def test_the_longest_piece_wins_and_an_unknown_word_is_one_mark():
    pieces = WordPieces(LIST)
    assert pieces.split("Walking persons, walked") == ["walk", "##ing", "person", "##s", ",", "[UNK]"]
    assert pieces.encode("a walk") == [2, 4, 5, 3]


def test_a_long_prompt_is_cut_and_keeps_its_last_mark():
    numbers = WordPieces(LIST).encode("walk " * 100)
    assert len(numbers) == MOST_PIECES and numbers[-1] == 3 and set(numbers[1:-1]) == {5}


def test_the_encoder_matches_the_published_implementation():
    transformers = pytest.importorskip("transformers")
    config = transformers.DistilBertConfig(
        vocab_size=40, max_position_embeddings=32, n_layers=2, n_heads=2, dim=128, hidden_dim=512
    )
    torch.manual_seed(0)
    theirs = transformers.DistilBertModel(config).eval()
    published = {f"distilbert.{name}": value for name, value in theirs.state_dict().items()}
    ours = TextEncoder(TextSizes(pieces=40, positions=32, layers=2, width=128))
    ours.load_published(published)
    numbers = torch.tensor([[2, 7, 30, 12, 3], [2, 9, 3, 0, 0]])
    mask = numbers != 0
    with torch.no_grad():
        expected = theirs(input_ids=numbers, attention_mask=mask.long()).last_hidden_state
        found = ours(numbers, mask)
    np.testing.assert_allclose(found[mask].numpy(), expected[mask].numpy(), atol=1e-5)
