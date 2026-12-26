import io
import pathlib

import numpy as np
import pytest
from glb import GlbWriter
from PIL import Image

from container import ArrayWriter, read_arrays
from gltf import Gltf, KitError
from kit_body import PARTS, KitBody
from kit_model import read_model
from own_garment import LAYERS, Options, write_garment

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "creator"
SMALL = 256


@pytest.fixture(scope="module")
def body():
    return KitBody(DATA)


def shell(body, parts, off, low=0.0, high=2.0):
    """The points and triangles of cloth that stands `off` metres off the cage over `parts`, between two heights."""
    of_part = np.isin(body.part_of[: len(body.cage)], [list(PARTS).index(part) for part in parts])
    height = body.cage[:, 1] - body.floor
    used = of_part & (height > low) & (height < high)
    triangles = body.triangles[used[body.triangles].all(axis=1)]
    chosen, faces = np.unique(triangles, return_inverse=True)
    points = body.skin_points[: len(body.cage)] + body.cage_normals * off
    return points[chosen] - [0.0, body.floor, 0.0], faces.reshape(-1, 3)


def tube(low, high, radius, middle=(0.0, 0.0), around=48, along=24):
    """An open tube that stands on end, whose outside faces out."""
    angles = np.arange(around) / around * 2.0 * np.pi
    heights = np.linspace(low, high, along)
    ring = np.stack([middle[0] + radius * np.cos(angles), angles * 0.0, middle[1] + radius * np.sin(angles)], axis=1)
    points = np.concatenate([ring + [0.0, height, 0.0] for height in heights])
    faces = []
    for row in range(along - 1):
        for column in range(around):
            a, b = row * around + column, row * around + (column + 1) % around
            faces += [(a, a + around, b), (b, a + around, b + around)]
    return points, np.array(faces)


def box(middle, half):
    """A closed box around `middle`."""
    corners = np.array([[x, y, z] for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]) * half + middle
    squares = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    return corners, np.array([face for a, b, c, d in squares for face in ((a, b, c), (a, c, d))])


def picture(colour, size=8):
    target = io.BytesIO()
    Image.new("RGB", (size, size), colour).save(target, "PNG")
    return target.getvalue()


class Model:
    """A glTF file of meshes for the command to read."""

    def __init__(self):
        self.writer = GlbWriter()
        self.writer.json |= {"meshes": [], "materials": [], "images": [], "textures": []}

    def material(self, image=None, **finish):
        entry = {"name": "cloth", "pbrMetallicRoughness": finish}
        if image is not None:
            self.writer.json["images"].append({"bufferView": self.writer.view(image), "mimeType": "image/png"})
            self.writer.json["textures"].append({"source": len(self.writer.json["images"]) - 1})
            finish["baseColorTexture"] = {"index": len(self.writer.json["textures"]) - 1}
        self.writer.json["materials"].append(entry)
        return len(self.writer.json["materials"]) - 1

    def mesh(self, points, faces, name="Cloth", uvs=None, material=None, mode=4, **placed):
        attributes = {"POSITION": self.writer.points(points)}
        if uvs is not None:
            attributes["TEXCOORD_0"] = self.writer.accessor(np.asarray(uvs, dtype=np.float32), "VEC2")
        primitive = {"attributes": attributes, "mode": mode}
        primitive["indices"] = self.writer.accessor(np.asarray(faces, dtype=np.uint32).ravel())
        if material is not None:
            primitive["material"] = material
        self.writer.json["meshes"].append({"primitives": [primitive]})
        self.writer.node(name, mesh=len(self.writer.json["meshes"]) - 1, **placed)
        return self


def converted(model, body, folder, **options):
    """What the command writes for `model`, as arrays, and what it says."""
    read = read_model(Gltf(model.writer.write(folder / "model.glb")))
    read.spots[:, 1] += body.floor
    writer = ArrayWriter()
    _, lines = write_garment(read, body, writer, Options(pictures=SMALL, **options))
    writer.write(folder / "garment.mdca")
    return read_arrays(folder / "garment.mdca"), "\n".join(lines)


def parts_of(arrays):
    return {part for index, part in enumerate(PARTS) if arrays["parts"].ravel()[0] >> index & 1}


def hidden(arrays, body):
    return np.unpackbits(arrays["covered"].ravel(), bitorder="little")[: len(body.skin_points)].astype(bool)


def refused(model, body, folder, **options):
    with pytest.raises(KitError) as failure:
        converted(model, body, folder, **options)
    return str(failure.value)


@pytest.mark.parametrize(
    ("parts", "layer"),
    [
        (("hands",), "skin"),
        (("chest", "waist", "upper-arms"), "top"),
        (("hips", "thighs"), "bottom"),
        (("neck",), "outer"),
    ],
)
def test_finds_where_a_garment_is_worn(body, tmp_path, parts, layer):
    arrays, _ = converted(Model().mesh(*shell(body, parts, 0.004)), body, tmp_path)

    assert parts_of(arrays) == set(parts)
    assert arrays["layer"].ravel()[0] == LAYERS[layer]


def test_takes_the_layer_and_the_parts_that_are_asked_for(body, tmp_path):
    model = Model().mesh(*shell(body, ("forearms", "hands"), 0.004))

    arrays, _ = converted(model, body, tmp_path, layer=LAYERS["over"], covers=["hands"], tucks_in=True)

    assert parts_of(arrays) == {"hands"}
    assert arrays["layer"].ravel()[0] == LAYERS["over"]
    assert arrays["tucksIn"].ravel()[0] == 1


def test_keeps_the_shape_of_the_model(body, tmp_path):
    points, faces = shell(body, ("chest", "waist"), 0.006)

    arrays, _ = converted(Model().mesh(points, faces), body, tmp_path)

    skin = np.einsum("vk,vkc->vc", arrays["weights"], body.cage[arrays["references"].astype(int)])
    drawn = (skin + arrays["offsets"])[arrays["stencilVertices"].ravel()] - [0.0, body.floor, 0.0]
    away = np.linalg.norm(drawn[:, None] - points[None], axis=2).min(axis=1)
    assert away.max() < 0.0005
    assert len(arrays["triangles"].ravel()) == faces.size


def test_moves_with_the_finger_it_is_on(body, tmp_path):
    arrays, _ = converted(Model().mesh(*shell(body, ("hands",), 0.0015)), body, tmp_path)

    joints, weights = arrays["surfaceJoints"].astype(int), arrays["surfaceWeights"] / 255.0
    finger = np.array([int(name[6]) if name.startswith("finger") else 0 for name in body.names])
    skin = np.einsum("vk,vkc->vc", arrays["weights"], body.cage[arrays["references"].astype(int)])
    _, near = body.bare[0].query(skin[arrays["stencilVertices"].ravel()])
    of_skin = np.stack([body.influence[near][:, finger == number].sum(axis=1) for number in range(1, 6)], axis=1)
    of_glove = np.stack([(weights * (finger[joints] == number)).sum(axis=1) for number in range(1, 6)], axis=1)
    on_finger = of_skin.max(axis=1) > 0.95
    assert (of_glove[on_finger].argmax(axis=1) == of_skin[on_finger].argmax(axis=1)).all()


def test_hides_the_skin_under_it_and_no_other(body, tmp_path):
    arrays, _ = converted(Model().mesh(*shell(body, ("forearms",), 0.003)), body, tmp_path)

    own = hidden(arrays, body)
    forearms = body.part_of == list(PARTS).index("forearms")
    assert own[forearms].mean() > 0.85
    assert not own[np.abs(body.skin_points[:, 0]) < 0.2].any()


def test_lets_one_look_into_a_wide_opening(body, tmp_path):
    crotch = body.rest[body.joint("upperleg01.L"), 1] - body.floor
    skirt = tube(crotch - 0.35, crotch + 0.05, 0.30)

    arrays, _ = converted(Model().mesh(*skirt), body, tmp_path)

    below = body.part_of == list(PARTS).index("thighs")
    below &= body.skin_points[:, 1] - body.floor < crotch - 0.25
    assert not hidden(arrays, body)[below].any()
    assert arrays["hangsOverLegs"].ravel()[0] == 1
    assert arrays["nodeSwing"].max() > 0.05


def test_does_not_swing_what_lies_on_the_skin(body, tmp_path):
    arrays, _ = converted(Model().mesh(*shell(body, ("chest", "waist"), 0.002)), body, tmp_path)

    assert "nodeSwing" not in arrays


def test_moves_cloth_out_of_the_skin(body, tmp_path):
    points, faces = shell(body, ("chest", "waist"), -0.002)

    arrays, says = converted(Model().mesh(points, faces), body, tmp_path)

    skin = np.einsum("vk,vkc->vc", arrays["weights"], body.cage[arrays["references"].astype(int)])
    height, _ = body.height_over(skin + arrays["offsets"])
    assert height.min() > 0.0
    assert "inside of the skin" in says


def test_keeps_stiff_parts_in_one_piece(body, tmp_path):
    belly = body.rest[body.joint("spine04")] - [0.0, body.floor, 0.0] + [0.0, 0.0, 0.16]
    model = Model().mesh(*shell(body, ("waist", "hips"), 0.004)).mesh(*box(belly, [0.03, 0.02, 0.004]), name="Buckle")

    arrays, _ = converted(model, body, tmp_path, stiff=("Buckle",))

    is_stiff = arrays["holds"].ravel() == 1
    assert is_stiff.sum() == 8
    assert (arrays["references"][is_stiff] == arrays["references"][is_stiff][0]).all()
    drawn = is_stiff[arrays["stencilVertices"].ravel()]
    assert (arrays["surfaceWeights"][drawn] == arrays["surfaceWeights"][drawn][0]).all()


def test_leaves_out_a_lining_that_nobody_sees(body, tmp_path):
    points, faces = shell(body, ("chest", "waist"), 0.010)
    lining, inner = shell(body, ("chest", "waist"), 0.004)

    arrays, says = converted(Model().mesh(points, faces).mesh(lining, inner[:, ::-1], name="Lining"), body, tmp_path)

    assert "lining" in says
    assert len(arrays["triangles"].ravel()) < faces.size * 1.6


def test_puts_all_materials_into_one_picture(body, tmp_path):
    model = Model()
    red = model.material(picture((200, 0, 0)), roughnessFactor=0.25, metallicFactor=0.0)
    blue = model.material(baseColorFactor=[0.0, 0.0, 1.0, 1.0], roughnessFactor=0.75, metallicFactor=1.0)
    left, right = shell(body, ("chest",), 0.004), shell(body, ("waist",), 0.004)
    model.mesh(*left, uvs=left[0][:, :2], material=red).mesh(*right, material=blue)

    arrays, _ = converted(model, body, tmp_path)

    seen = {}
    for name in ("colours", "finish"):
        sheet = np.asarray(Image.open(io.BytesIO(arrays[name].ravel().astype(np.uint8).tobytes())), dtype=float)
        at = np.clip((arrays["renderUvs"] / 65535.0 * SMALL).astype(int), 0, SMALL - 1)
        seen[name] = sheet[at[:, 1], at[:, 0]]
    is_red = seen["colours"][:, 0] > 100
    assert 0 < is_red.sum() < len(is_red)
    np.testing.assert_allclose(seen["colours"][is_red], np.tile([200, 0, 0], (is_red.sum(), 1)), atol=6)
    np.testing.assert_allclose(seen["colours"][~is_red], np.tile([0, 0, 255], ((~is_red).sum(), 1)), atol=6)
    np.testing.assert_allclose(seen["finish"][is_red][:, 1:], np.tile([64, 0], (is_red.sum(), 1)), atol=6)
    np.testing.assert_allclose(seen["finish"][~is_red][:, 1:], np.tile([191, 255], ((~is_red).sum(), 1)), atol=6)


def test_says_what_is_wrong_with_a_model(body, tmp_path):
    points, faces = shell(body, ("chest", "waist"), 0.004)
    lying = points @ np.array([[1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.0, -1.0, 0.0]])

    assert "Apply its scale" in refused(Model().mesh(points * 100.0, faces), body, tmp_path)
    assert "Model it in metres" in refused(Model().mesh(points * 0.01, faces), body, tmp_path)
    assert "+Y up" in refused(Model().mesh(lying, faces), body, tmp_path)
    assert "not around the mannequin" in refused(Model().mesh(points + [1.5, 0.0, 0.0], faces), body, tmp_path)
    assert "inside out" in refused(Model().mesh(points, faces[:, ::-1]), body, tmp_path)
    assert "no mesh with faces" in refused(Model().mesh(points, faces, mode=1), body, tmp_path)
    assert "The parts are: Cloth" in refused(Model().mesh(points, faces), body, tmp_path, stiff=("Buckle",))


def test_asks_for_a_uv_map_and_for_few_repeats(body, tmp_path):
    points, faces = shell(body, ("chest",), 0.004)
    without, often = Model(), Model()
    without.mesh(points, faces, material=without.material(picture((9, 9, 9))))
    often.mesh(points, faces, uvs=points[:, :2] * 200.0, material=often.material(picture((9, 9, 9))))

    assert "no UV map" in refused(without, body, tmp_path)
    assert "repeats its picture" in refused(often, body, tmp_path)


def test_sends_things_that_cover_nothing_elsewhere(body, tmp_path):
    heel = body.rest[body.joint("foot.L")] * [1.0, 0.0, 1.0]

    stone = Model().mesh(*box(heel + [0.0, 0.04, -0.25], [0.04, 0.03, 0.03]))

    assert "as an item" in refused(stone, body, tmp_path)
