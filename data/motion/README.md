# Motion data

## Sources

Each `sources/<id>.source.json` describes one motion capture source for `md motion prepare`: where its takes come
from, the licence they are under and the attribution it asks for, how to read them, and its bone map onto the
canonical Anny skeleton. `docs/design/motion-data.md` describes the format and the pipeline.

Prepared datasets, features and models made from them are never kept in this repository, and neither are the recorded
takes.
Download each source from its own site and point `md motion prepare` at the files. CMU's terms let anyone use its data,
commercially too, and inside products, but forbid reselling it even in converted form. A few clips made from CMU
captures do ship with the character creator (`data/creator/motion.mdca` and `data/creator/roaming.mdca`).

| Source | File | Licence, terms | Checked on real takes |
|---|---|---|---|
| Microsoft Rocketbox | `sources/rocketbox.source.json` | MIT, release | Yes: all 471 FBX animations of the repository read; 2.04 h, of which takes with a chair, a phone or another prop are left out |
| CMU, as `dm_control` fitted it to one body | `sources/cmu-dm-control.source.json` | CMU's terms, release | Yes: all 836 captures (3.33 h) written as BVH by `training/motion_takes/export_cmu.py` |
| CMU Graphics Lab Motion Capture Database | `sources/cmu.source.json` | CMU's terms, release | No: the bone map is written from the joint names CMU publishes for its ASF files |
| 100STYLE | `sources/100style.source.json` | CC BY 4.0, release | Yes: the takes that `training/creator_export/export_roaming.py` names |
| ACCAD | not yet written | CC BY 3.0 | Its bone map needs a file taken from ACCAD itself, not AMASS's non-commercial copies |
| SAM | not yet written | its authors have to confirm that the raw files are CC BY 4.0 | Its bone map needs one of its files |

To write a source file for one of the last two, run `md motion bones` on a take and map its joints. SAM repeats each
movement many times, so its performers have to be kept apart with `performerEnds`; its `terms` stay `pending` until its
authors have answered.

`MD_MOTION_TAKES` names a directory with real takes, those of each source in a directory named after it, for the tests
that check a source file against them: takes in which people stand or walk. Without it those tests are skipped.

## Generated takes

`generated.mdca` holds takes that a neural network made, NVIDIA's MotionBricks: strides and bends, starts, stops and
turns, and ways over and onto obstacles of several heights, each from several run-ups. `training/motion_bricks` makes
them and adds more. `training/creator_export/generated.py` describes the file and `generated_parts.py` what is told of
each take; `export_roaming.py` there makes the takes into a part of `data/creator/roaming.mdca`. The network is not in
this repository. Its licence, the NVIDIA Open Model Agreement, claims no ownership of what it makes, so the takes are
under the licence of this repository. `NOTICE` says what they were started from.

## Joint ranges

`joint_ranges.json` says how far each joint of a person turns, in degrees: `bend` about the axis across the joint,
`twist` about the bone it carries and `side`, a lean to the side, each as the least and the most. The numbers are for a
body that stands with its arms hanging and its limbs straight; readers take off what the rest pose of their skeleton is
already bent. Names are Anny's, without `.L` and `.R`; the numbers are those of a left joint, and a right one mirrors
them. `spreadsTwistOf` marks a bone that only spreads the twist of the one above it along the limb.

It is the one table of joint ranges: `Character::JointRanges` reads it for the ragdoll fit (the build embeds it), and
`training/creator_export/limits.py` for the creator's clips and hands.

## Hand poses

`hand_poses.json` says how each finger joint of a left hand turns from rest, in degrees, in the poses a clip or a
request names under `hands`: `bend`, `twist` and `side` as in the table of joint ranges, a right hand mirrored. Clips on
the canonical skeleton have no finger bones, so `fitClip` poses the fingers of the characters that have them from it.

## Motion models

`models.json` lists the published text-to-motion models, oldest first. Each entry has a `name` and, under `motion` and
`text`, the `url` and `sha256` of its two files. `md motion fetch-model <name>` downloads them and keeps them only when
their hashes are these. The list is empty until a model is published.
