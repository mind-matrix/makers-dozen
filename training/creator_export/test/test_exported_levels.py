"""Tests that the levels of detail in a file of the character creator look alike in Blender.

They need the `bpy` module of Blender 4.2 or newer and the path of the built program in `CHARACTER_CREATOR`:
    CHARACTER_CREATOR=build/examples/CharacterCreator/character-creator python -m pytest test_exported_levels.py
"""

import math
import os
import subprocess

import numpy as np
import pytest

bpy = pytest.importorskip("bpy")
PROGRAM = os.environ.get("CHARACTER_CREATOR")
pytestmark = pytest.mark.skipif(PROGRAM is None, reason="CHARACTER_CREATOR is not set")

# How the people who are looked at differ from the one the program starts with, and dress in three layers.
PEOPLE = {
    "jacket": ("set age 71", "set muscle 0.35", "set outer 3", "set top 7", "set bottom 8", "set footwear 1"),
    "coat": ("set gender 1", "set height 168", "set outer 2", "set top 6", "set bottom 4"),
}
MOMENTS = (("walk", 0), ("run", 6), ("run", 14))
TRIANGLES = {1: 80_000, 2: 25_000, 3: 8_000}
# The share of the outline that a level may add or lose, and the most its colours may differ, from 0 to 1. Hair is left
# out, as it is strands at the highest level and locks at the others.
OUTLINES = {1: 0.005, 2: 0.015, 3: 0.05}
COLOURS = {1: 0.015, 2: 0.03, 3: 0.06}
WIDTH, HEIGHT = 160, 280
MIDDLE = 0.95


def open_character(path):
    """Opens the file, and gives its rig and the collection of each level."""
    bpy.ops.wm.open_mainfile(filepath=str(path))
    rig = next(thing for thing in bpy.data.objects if thing.type == "ARMATURE")
    levels = [group for group in bpy.data.collections if group.name[:-1].endswith("LOD")]
    return rig, sorted(levels, key=lambda group: group.name)


def prepare_picture(scene):
    """Puts a camera before the character, and makes pictures small, plain and quick."""
    camera = bpy.data.objects.new("Check", bpy.data.cameras.new("Check"))
    camera.data.type, camera.data.ortho_scale = "ORTHO", 2.0
    scene.collection.objects.link(camera)
    scene.camera = camera
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 6, False
    scene.render.resolution_x, scene.render.resolution_y, scene.render.resolution_percentage = WIDTH, HEIGHT, 100
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "Standard"
    return camera


def picture(scene, camera, angle, path):
    """The character from `angle` degrees around, as rows of red, green, blue and how much it covers."""
    turn = math.radians(angle)
    camera.location = (5 * math.sin(turn), -5 * math.cos(turn), MIDDLE)
    camera.rotation_euler = (math.pi / 2, 0, turn)
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(str(path))
    pixels = np.array(image.pixels[:]).reshape(HEIGHT, WIDTH, 4)
    bpy.data.images.remove(image)
    return pixels


@pytest.fixture(scope="module", params=PEOPLE)
def exported(request, tmp_path_factory):
    """A file with all levels of one of the people."""
    folder = tmp_path_factory.mktemp(request.param)
    commands = [*PEOPLE[request.param], "export blend 4 512 8 6"]
    arguments = [word for command in commands for word in ("--do", command)]
    with subprocess.Popen(
        [PROGRAM, *arguments], cwd=folder, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True
    ) as program:
        end = next(line for line in program.stdout if line.startswith(("exported", "exportFailed", "failed")))
        program.kill()
    assert end.startswith("exported"), end
    return folder / "character.blend"


@pytest.fixture(scope="module")
def pictures(exported, tmp_path_factory):
    """Each level at every moment, from the front and from behind, without its hair."""
    rig, levels = open_character(exported)
    scene = bpy.context.scene
    camera = prepare_picture(scene)
    folder = tmp_path_factory.mktemp("pictures")
    top = bpy.context.view_layer.layer_collection.children["Character"]
    for thing in bpy.data.objects:
        thing.hide_render = thing.hide_render or "hair" in thing.name.lower()
    taken = []
    for level in levels:
        for layer in top.children:
            layer.exclude = layer.name != level.name
        for clip, frame in MOMENTS:
            rig.animation_data.action = bpy.data.actions[clip]
            scene.frame_set(frame)
            for angle in (20, 200):
                taken.append(picture(scene, camera, angle, folder / "shot.png"))
    return np.array(taken).reshape(len(levels), -1, HEIGHT, WIDTH, 4)


@pytest.mark.parametrize("level", TRIANGLES)
def test_levels_keep_to_their_triangles(exported, level):
    _, levels = open_character(exported)
    count = sum(len(thing.data.loops) // 3 for thing in levels[level].objects if thing.type == "MESH")
    assert 0.6 * TRIANGLES[level] < count < 1.1 * TRIANGLES[level]


@pytest.mark.parametrize("level", OUTLINES)
def test_levels_keep_the_outline(pictures, level):
    covered = pictures[..., 3]
    changed = np.abs(covered[level] - covered[0]).sum((1, 2)) / covered[0].sum((1, 2))
    assert changed.max() < OUTLINES[level]


@pytest.mark.parametrize("level", COLOURS)
def test_levels_keep_the_colours(pictures, level):
    both = np.minimum(pictures[level][..., 3], pictures[0][..., 3])
    away = np.abs(pictures[level][..., :3] - pictures[0][..., :3]).mean(-1)
    assert ((away * both).sum((1, 2)) / both.sum((1, 2))).max() < COLOURS[level]
