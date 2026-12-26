# Your own clothes and motions for characters

How to dress the characters of `MakersDozen::Creator` in clothes you made, and move them with animations of yours.
You model and animate in Blender or any other program that writes glTF. One command turns the result into a file that
the library loads by name.

You need Python 3.10 or newer with NumPy, SciPy, Pillow and trimesh, and a copy of this repository. The commands below
are run from its root.

- [Clothes](#clothes)
- [Motions](#motions)
- [In your game](#in-your-game)
- [What you may do with the result](#what-you-may-do-with-the-result)

## Clothes

### 1. Model around the mannequin

Open `training/creator_export/template/mannequin.blend` in Blender 4.2 or newer. It holds a mannequin of average build
that stands with its fingers spread, its bones, and an empty collection named *Garment*. For another program,
`python training/creator_export/creator_kit.py template --out mannequin.glb` writes the same as glTF.

Put your garment into the collection *Garment*, around the mannequin. Do not move, scale or pose the mannequin.

- **No weights are needed.** The command works out which joints move the cloth, and how it fits other builds.
- **Work in metres, and apply scale and rotation** (Ctrl+A, All Transforms).
- **Keep cloth 1 to 2 mm off the skin at least.** A Shrinkwrap modifier set to *Above Surface* on the mannequin does
  that.
- **Faces point outwards.** Edit Mode, Mesh, Normals, Recalculate Outside.
- **One picture may repeat 8 times** across a garment at most. Bake a fabric that repeats more often into one picture.
- **5,000 to 20,000 triangles** suit a garment. 60,000 are the most.
- **Gloves stay thinner than 6 mm around the fingers.** Thicker ones cut into themselves in a fist.
- **Leave out a lining** that nobody sees. The command drops those it finds.

Materials are read as glTF has them: a colour or a picture, a normal map, roughness and metalness. All materials of a
garment end up in one set of pictures.

Export the garment alone: select it, then File, Export, glTF 2.0, with *Selected Objects* on.

### 2. Turn it into a garment file

```
python training/creator_export/creator_kit.py garment gloves.glb --out <data>/clothes/gloves.mdca
```

`<data>` is the folder your game reads `data/creator` from. The command says what it found: the parts of the body the
garment covers, its layer, how much skin it hides and how far it swings. When a model cannot be used it says what is
wrong and how to put it right.

| Option | What for |
|---|---|
| `--layer NAME` | What the garment is worn over, see below. Left out, the command takes what is usual for the parts it covers. |
| `--covers PART …` | The parts of the body it is for, when the command finds others: `head`, `neck`, `chest`, `waist`, `hips`, `upper-arms`, `forearms`, `hands`, `thighs`, `shins`, `feet`. |
| `--stiff OBJECT` | An object that keeps its shape, such as a buckle or a knee pad. May be given several times; `all` stands for the whole garment. |
| `--tucks-in` | What is worn under the garment is tucked into it, as trousers into boots. |
| `--swing METRES` | How far it swings. `0` keeps it still. |
| `--picture-size` | 256, 512, 1024 (as it is when left out) or 2048 texels. |

**Layers.** Clothes lie over each other in the order of their layers, on every part of the body:

| Layer | Number | Examples |
|---|---|---|
| `skin` | 10 | Socks, tights, gloves that sleeves go over |
| `shoes` | 20 | Shoes, boots |
| `bottom` | 30 | Trousers, skirts |
| `top` | 40 | Shirts, dresses, scarves under a jacket |
| `outer` | 50 | Jackets, coats |
| `over` | 60 | A vest over a jacket, gauntlets, a belt over a coat |

A number in between works as well: `--layer 45` lies over a shirt and under a jacket. The cuff of a glove goes under a
sleeve with `skin` and over it with `over`.

A character wears up to eight garments of yours together with the built-in clothes. One of yours takes the place of a
built-in one when both are for the same part of the body in the same layer: your boots replace the shoes, your gloves
replace nothing.

### 3. See it on people

Open the [Character Creator](https://mind-matrix.github.io/makers-dozen/CharacterCreator/), then Clothes, *From a file*,
and choose the `.mdca` file. Try a slim and a heavy build, a run and a punch. The file stays on your device.

`training/creator_export/examples/gloves.py` models the leather gloves of the Character Creator from the template. It
shows every step in code.

## Motions

Animate a character that the Character Creator exported, or the skeleton of the template, and export it as glTF with
its animations.

```
python training/creator_export/creator_kit.py motion salute.glb --out <data>/salute.mdca --loop stand_guard
```

- Names of clips are those of the animations. `--clip NAME` takes only some of them.
- `--loop NAME` marks one that goes on and on. A custom property `loop` with the value `1` on the animation does the
  same.
- A custom property `events` says when something happens in it, in seconds: `0.4 hit; 0.9 land`. Your game gets the
  events from `guard->animator().player()`.
- Hands are kept out of the body. `0.3 free right; 1.1 guard right` lets the right one touch it in between; `left` and
  `both` do the same for the others.
- Joints are held to what people can do. The command says which joint went too far, and when.

## In your game

```cpp
auto kit = Creator::CharacterKit::create(renderer, scene, Creator::readerOf("data/creator"), tier);
kit->addMotions("salute.mdca");

Creator::CharacterRecipe look{.m_heightCentimetres = 186.0f};
look.m_garments[0] = {.m_name = "gloves", .m_tint = 0x4B2F1E};
auto guard = kit->character(look);
guard->playOnce("salute");
```

`addMotions` comes before the first character. `m_tint` multiplies the colours of the garment, so a garment painted in
light greys can be dyed. A garment whose file is missing or damaged makes `character` return `nullptr`; the log says
which. `examples/CharacterGame` is a small game to copy from.

## What you may do with the result

What you make is yours. The mannequin and the skeleton come from Anny (Apache-2.0); the files the commands write hold
only your work and how it is bound to the body. The built-in clothes, skins and motions have licences of their own,
which `NOTICE` lists. The built-in motions may be used in products you sell, but not sold as motion data.
