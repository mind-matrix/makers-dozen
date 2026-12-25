# Motion model

This package trains the network that `md motion generate` runs (`docs/design/text-to-motion.md`), on datasets that
`md motion prepare` makes (`docs/design/motion-data.md`). Applications never run it.

Requirements: Python 3.10 or later with `numpy`, `scipy`, `torch` and `gguf`; `pytest` for the tests. DistilBERT's
published weights (`pytorch_model.bin`, read without unpickling code) and vocabulary (`vocab.txt`) of
`distilbert-base-uncased`, Apache-2.0, encode the words.

Run every step from `training/`:

| Step | Command | What it does |
|---|---|---|
| 1 | `python motion_takes/export_cmu.py` | Writes the CMU captures `dm_control` fitted as BVH takes |
| 2 | `md motion prepare`, `md motion digest` | Makes the dataset and the facts of every segment |
| 3 | `python -m motion_model.captions --dataset <dir> --phrases <file>...` | Drafts captions from the facts and from what a file of phrases says of a source's takes; `--drop` leaves out those the motion contradicts. Then `md motion captions` puts them into the manifest |
| 4 | `python -m motion_model.train --dataset <dir> --text-weights <file> --word-pieces <file> --out <run>` | Trains the network; goes on from `last.pt` when run again |
| 5 | `python -m motion_model.train_scorer --dataset <dir> --run <run>` | Trains the scorer that puts clips and words into one space |
| 6 | `python -m motion_model.export --dataset <dir> --run <run> ... --version <v> --out <dir>` | Writes the two model files and the model card |
| 7 | `python -m motion_model.evaluate --model <file> --text <file> --dataset <dir> --prompts ../data/motion/captions/evaluation.prompts.json --md <md> --out <dir>` | Measures the model against test captures and a search among the training captions |

A person has to approve the captions, or the phrases they are drafted from, before a model may be released. Steps 4, 5
and 7 refuse others unless `--drafts` is given, and step 6 marks a model that learned from them as a pilot. With
`--release` step 6 refuses them, and sources whose terms are `pending`. Sources whose terms are `demo` are always
refused.

## Training

The network finds the finished clip in a noisy one. Phase one gives it words alone, phase two also parts of the clip to
keep: poses, a path on the ground, places for hands and feet, contacts. A settings file for step 4 changes the sizes and
the settings; without one they are those of the full model, which needs a graphics card. Training on a processor works
for small networks: `half_precision` makes a step about 2.5 times as fast on one with AMX.

Steps between noise and clip near the noise teach what the words mean, those near the clip teach smooth motion. A
phase's `moment_middle` (-0.8, say) makes the first kind more frequent.

## Measures

| Measure | Meaning |
|---|---|
| `r1`, `r3` | How often the clip's own caption is the nearest, or among the three nearest, of 32 with other meanings |
| `fid` | How far the clips as a set are from the test captures in the scorer's space |
| `judged`, `obeyed` | How many prompts `md motion digest` can judge, and the part of those clips that do what is said |
| `skateMetresPerSecond` | How fast feet slide while their contact is set, before any clean-up |
| `jerk` | The mean size of the joints' jerk, in m/s³ |
| `copy` | The distance of the joints from the nearest stretch of a training clip |
| `targets` | The worst miss of poses, paths and places that were asked for, before any clean-up |

The search answers a prompt with the training clip whose caption is nearest to it. A model is worth releasing when it
does at least as well on `r1`, `r3` and `obeyed` for prompts in other words than the captions'.
