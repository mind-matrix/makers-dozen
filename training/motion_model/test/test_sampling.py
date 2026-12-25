import numpy as np
import torch

from motion_model.sampling import Condition, Guidance, guided, solve


def test_the_solver_finds_the_clip_a_perfect_network_knows():
    clip = torch.linspace(-1.0, 1.0, 12).reshape(3, 4)
    noise = torch.ones(3, 4) * 0.7
    assert torch.equal(solve(lambda x, time: clip, noise, 16, 5.0), clip)


def test_the_solver_follows_the_exact_path_of_a_spread_of_clips_to_the_second_order():
    """When clips are spread evenly with width `d`, the best guess of the finished clip is known, and so is where the
    noise ends up: the path keeps its place in the spread, so noise of width 1 ends with width `d`."""
    width, d = 1.0, 0.6

    def best(x, time):
        return x * time * d**2 / (time**2 * d**2 + (1 - time) ** 2 * width**2)

    noise = torch.tensor([[-1.3, 0.2, 0.9]], dtype=torch.float64)
    errors = [float((solve(best, noise, steps, width) - d * noise).abs().max()) for steps in (100, 200, 400)]
    assert errors[2] < 2e-5
    assert errors[0] / errors[1] > 3.5 and errors[1] / errors[2] > 3.5


class Recorder:
    """A stand-in network whose finished clip is 1 for no condition, 3 for words and 10 for targets."""

    def words(self, vectors, mask, styles):
        return (vectors, styles), None

    def __call__(self, noisy, time, sequence, targets=None, mask=None):
        value = 1.0 if sequence == (None, None) else 3.0
        return torch.full_like(noisy, 10.0 if mask is not None else value)


def test_guidance_pushes_from_nothing_towards_words_and_targets_and_keeps_the_targets():
    targets, mask = torch.full((2, 3), 7.0), torch.tensor([[1.0, 0.0, 0.0], [0.0, 0.0, 0.0]])
    condition = Condition(words=torch.zeros(1, 4), targets=targets, mask=mask)
    found = guided(Recorder(), torch.zeros(2, 3), 0.5, condition, Guidance(text=2.0, target=0.5))
    expected = 1.0 + 2.0 * (3.0 - 1.0) + 0.5 * (10.0 - 1.0)
    assert found.tolist() == [[7.0, expected, expected], [expected] * 3]
