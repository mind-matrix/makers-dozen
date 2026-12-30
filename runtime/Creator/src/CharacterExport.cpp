#include "MakersDozen/Creator/CharacterExport.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "EyeMesh.h"
#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/AccessoryParts.h"
#include "MakersDozen/Creator/CharacterLevels.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/HairCards.h"
#include "MakersDozen/Creator/MotionRecorder.h"
#include "MakersDozen/Creator/MovingPart.h"
#include "MakersDozen/Creator/SurfaceMap.h"
#include "MakersDozen/Export/BlendFile.h"
#include "MakersDozen/Export/GltfFile.h"
#include "MakersDozen/Export/ImageFile.h"
#include "SurfaceUnwrap.h"

namespace MakersDozen::Creator {

namespace {

namespace Rhi = Junk::Rhi;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr std::string_view CREDITS =
    "Made with the Character Creator of MakersDozen.\n"
    "Body: Anny, Copyright (C) 2025 NAVER Corporation, Apache License 2.0 (https://github.com/naver/anny).\n"
    "Hair, shoes, teeth, muscles and veins: made by MakersDozen on that body, Apache License 2.0.\n"
    "Skins and clothes: derived from MakeHuman assets, CC0 1.0.\n"
    "Skin relief: derived from HSRD-100 by Digital Reality Lab, CC BY 4.0 "
    "(https://huggingface.co/datasets/digitalrealitylab/HSRD-100).\n"
    "Motion: the data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding "
    "from NSF EIA-0196217. It may be used in products, but the motion data itself must not be sold, even converted.";
/// How far something is moved inwards that the shaders draw as far behind its place as they can, in metres.
constexpr float BEHIND = 0.008f;
constexpr std::size_t CLOTH_JOINTS = 24;
constexpr std::size_t HAIR_JOINTS = 24;
/// The most strands of the head's hair.
constexpr std::size_t HEAD_STRANDS = 24000;
/// The most hairs of each kind that stays close to the skin.
constexpr std::size_t FRINGE_HAIRS = 2500;
constexpr std::size_t FACE_HAIRS = 1500;
constexpr std::size_t BEARD_HAIRS = 5000;
constexpr std::size_t BODY_HAIRS = 2500;
/// The sides of the pictures, in texels.
constexpr std::uint32_t COMPLEXION_TEXELS = 512;
constexpr std::uint32_t EYE_TEXELS = 1024;
constexpr std::uint32_t HAIR_TEXELS = 1024;
constexpr float HAIR_ROUGHNESS = 0.6f;
constexpr float HAIR_SHINE = 0.35f;
constexpr float SKIN_SHINE = 0.7f;
constexpr float GLASS_ROUGHNESS = 0.05f;
constexpr float USUAL_REFLECTANCE = 0.04f;
/// The same as `HIGHEST_PLACE` in `SkinUnwrap.slang`, in metres.
constexpr float HIGHEST_PLACE = 2.5f;
/// The share of the work that comes before everything else.
constexpr float PREPARING = 0.1f;
/// The shares of the rest that are recording how the character moves and making its levels of detail; what is left is
/// laying its surfaces out.
constexpr float RECORDING = 0.7f;
constexpr float LEVELLING = 0.15f;
/// How far the face reaches from the middle of the head, and an eye and the mouth from theirs, in metres on the
/// template; and how many times larger than it is each counts for what is left out, an eye and the mouth on top of the
/// face.
constexpr float FACE_RADIUS = 0.14f;
constexpr float FACE_GROWTH = 2.0f;
constexpr float EYE_RADIUS = 0.022f;
constexpr float EYE_GROWTH = 2.0f;
constexpr float MOUTH_RADIUS = 0.036f;
constexpr float MOUTH_GROWTH = 3.0f;
/// How far in front of its corners the middle of the mouth is, in metres on the template.
constexpr float MOUTH_AHEAD = 0.01f;
constexpr std::string_view HAIR = "hair";
constexpr std::string_view SHORT_HAIR = "short_hair";
constexpr std::string_view SKIN = "skin";

std::vector<float> inwardsOf(std::span<const float> behind) {
    std::vector<float> inwards(behind.size());
    std::ranges::transform(behind, inwards.begin(), [](float depth) { return depth * BEHIND; });
    return inwards;
}

Export::Image pictureOf(std::string name, const ColourImage& image) {
    return Export::pngOf(
        std::move(name),
        {.m_width = image.m_width,
         .m_height = image.m_height,
         .m_bytesPerRow = std::size_t{image.m_width} * 4,
         .m_bytes = std::as_bytes(std::span(image.m_texels))});
}

MovingPart eyesOf(const CharacterParts& parts) {
    const std::array joints{
        static_cast<std::uint8_t>(parts.m_eyeJoints[0]), static_cast<std::uint8_t>(parts.m_eyeJoints[1])};
    const EyeMesh eyes = buildEyes(parts.m_body->m_eyes, joints, joints[0]);
    MovingPart part;
    for (const EyeVertex& vertex : eyes.m_vertices) {
        Export::Influences influences;
        influences.m_joints[0] = vertex.m_joints[0];
        influences.m_weights[0] = 1.0f;
        part.m_mesh.m_vertices.push_back(
            {.m_point = static_cast<std::uint32_t>(part.m_mesh.m_points.size()),
             .m_uv = {0.5f + 0.5f * vertex.m_local[0], 0.5f - 0.5f * vertex.m_local[1]},
             .m_tangent = {1.0f, 0.0f, 0.0f, 1.0f}});
        part.m_mesh.m_points.push_back(vertex.m_position);
        part.m_mesh.m_normals.push_back(vertex.m_normal);
        part.m_mesh.m_influences.push_back(influences);
    }
    part.m_mesh.m_triangles = eyes.m_indices;
    return part;
}

/// How one kind of short hair is made.
struct ShortKind {
    HairInk m_ink = HairInk::BODY;
    std::size_t m_most = 0;
};

ShortKind kindOf(HairGroup group) {
    switch (group) {
        case HairGroup::BROW:
            return {.m_ink = HairInk::BROW, .m_most = FACE_HAIRS};
        case HairGroup::LASH:
            return {.m_ink = HairInk::LASH, .m_most = FACE_HAIRS};
        case HairGroup::BEARD:
            return {.m_ink = HairInk::BEARD, .m_most = BEARD_HAIRS};
        case HairGroup::SCALP:
            return {.m_ink = HairInk::BODY, .m_most = FRINGE_HAIRS};
        case HairGroup::BODY:
        case HairGroup::COUNT:
            break;
    }
    return {.m_ink = HairInk::BODY, .m_most = BODY_HAIRS};
}

void append(Export::Mesh& mesh, const Export::Mesh& other) {
    const auto points = static_cast<std::uint32_t>(mesh.m_points.size());
    const auto vertices = static_cast<std::uint32_t>(mesh.m_vertices.size());
    mesh.m_points.insert(mesh.m_points.end(), other.m_points.begin(), other.m_points.end());
    mesh.m_normals.insert(mesh.m_normals.end(), other.m_normals.begin(), other.m_normals.end());
    mesh.m_influences.insert(mesh.m_influences.end(), other.m_influences.begin(), other.m_influences.end());
    for (Export::Mesh::Vertex vertex : other.m_vertices) {
        vertex.m_point += points;
        mesh.m_vertices.push_back(vertex);
    }
    for (const std::uint32_t corner : other.m_triangles) {
        mesh.m_triangles.push_back(corner + vertices);
    }
}

/// Which of the garments among `parts` cover others and the skin, the outermost first.
std::vector<Export::Covering> coveringsOf(std::span<const MovingPart> parts) {
    std::vector<Export::Covering> coverings;
    for (const MovingPart& part : parts) {
        for (const std::size_t under : part.m_wornOver) {
            coverings.push_back({.m_over = part.m_mesh.m_name, .m_under = parts[under].m_mesh.m_name});
        }
    }
    for (const MovingPart& part : parts) {
        if (part.m_layer > 0) {
            coverings.push_back({.m_over = part.m_mesh.m_name, .m_under = std::string(SKIN), .m_leavesOut = true});
        }
    }
    return coverings;
}

/// Adds `other` to `strands`.
void append(Export::Strands& strands, Export::Strands other) {
    const auto points = static_cast<std::uint32_t>(strands.m_points.size());
    const auto join = [](auto& all, auto& more) {
        all.insert(all.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    };
    join(strands.m_points, other.m_points);
    join(strands.m_radii, other.m_radii);
    join(strands.m_colours, other.m_colours);
    join(strands.m_influences, other.m_influences);
    for (std::size_t strand = 1; strand < other.m_starts.size(); ++strand) {
        strands.m_starts.push_back(points + other.m_starts[strand]);
    }
}

}  // namespace

struct CharacterExport::State {
    State(
        Rhi::RenderDeviceInterface& device,
        const CharacterParts& parts,
        const BodySpace& space,
        const MotionLibrary& library,
        ExportOrder order) :
            m_device(device),
            m_space(space),
            m_library(library),
            m_parts(parts),
            m_order(std::move(order)),
            m_unwrap(device) {
        m_character.m_name = m_order.m_name;
        m_character.m_credits = CREDITS;
        m_character.m_licences = m_order.m_licences;
        m_body = *parts.m_body;
        m_worn.assign(parts.m_worn.begin(), parts.m_worn.end());
        m_recorded = {
            .m_body = &m_body,
            .m_soles = parts.m_soles,
            .m_clothes = m_worn,
            .m_expression = m_order.m_expression,
            .m_clips = m_order.m_clips};
    }

    /// Whether the hair is written as strands in the first level.
    [[nodiscard]] bool hasStrands() const {
        return m_order.m_format == ExportFormat::BLEND && m_order.m_details.front() == ExportDetail::HIGHEST;
    }

    [[nodiscard]] std::size_t addMaterial(Export::Material material) {
        m_character.m_materials.push_back(std::move(material));
        return m_character.m_materials.size() - 1;
    }

    void add(MovingPart part, std::string name, std::size_t material) {
        if (!part.m_mesh.m_points.empty()) {
            part.m_mesh.m_name = std::move(name);
            part.m_mesh.m_material = material;
            m_moving.push_back(std::move(part));
        }
    }

    /// Does the next piece of what comes before recording. Returns whether that worked.
    bool prepare() {
        const std::size_t clothes = m_parts.m_clothes.size();
        const std::size_t piece = m_prepared++;
        if (piece == 0) {
            return addSkin();
        }
        if (piece <= clothes) {
            addCloth(m_parts.m_clothes[piece - 1]);
            return true;
        }
        switch (piece - clothes) {
            case 1:
                addEyes();
                layInOrder(m_moving);
                m_coverings = coveringsOf(m_moving);
                return true;
            case 2:
                m_painted = hairPicture(m_parts.m_inks, HAIR_TEXELS);
                return true;
            case 3:
                keepHairPicture();
                return true;
            case 4:
                addAccessories();
                return true;
            case 5:
                addHeadHair();
                return true;
            default:
                break;
        }
        m_recorder = MotionRecorder::create(m_space, m_library, m_recorded, *m_parts.m_soft, std::move(m_moving));
        return m_recorder != nullptr;
    }

    /// How many pieces `prepare` has.
    [[nodiscard]] std::size_t pieces() const noexcept {
        return m_parts.m_clothes.size() + 7;
    }

    bool addSkin() {
        const CharacterParts& parts = m_parts;
        const RefinedSurface& surface = m_space.surface();
        std::vector<Vec3> complexion;
        for (std::size_t vertex = 0; vertex < parts.m_complexion.size(); ++vertex) {
            const float height = parts.m_body->m_surface.m_positions[surface.sources()[vertex]].y / HIGHEST_PLACE;
            complexion.push_back({parts.m_complexion[vertex][0], parts.m_complexion[vertex][1], height});
        }
        m_complexion = GpuTexture::create(
            m_device,
            "complexion",
            surfaceMap(surface, surface.uvs(parts.m_skin.m_shape), complexion, COMPLEXION_TEXELS),
            GpuTexture::Kind::VALUES,
            GpuTexture::Levels::FIRST);
        if (m_complexion == nullptr) {
            return false;
        }
        SkinLook look = parts.m_skinLook;
        look.m_veins.z = parts.m_body->m_joints[parts.m_soft->joints().m_chest].y;
        const std::shared_ptr<SurfaceMapsInterface> maps = std::exchange(m_parts.m_skinMaps, nullptr);
        const auto unwrap = [&](const char* name, SurfaceUnwrap::Sheet sheet) {
            return m_unwrap.addSkin(name, sheet, look, maps, m_complexion->view(), m_order.m_texels);
        };
        const std::size_t material = addMaterial(
            {.m_name = "skin",
             .m_kind = Export::Material::Kind::SKIN,
             .m_shine = SKIN_SHINE,
             .m_colours = unwrap("skin_colours", SurfaceUnwrap::Sheet::COLOURS),
             .m_normals = unwrap("skin_normals", SurfaceUnwrap::Sheet::NORMALS),
             .m_finish = unwrap("skin_finish", SurfaceUnwrap::Sheet::FINISH)});
        const std::vector<float> inwards = inwardsOf(parts.m_skin.m_behind);
        const ShownSurface shown{
            .m_surface = &surface,
            .m_shape = &parts.m_skin.m_shape,
            .m_isLeftOut = &parts.m_skin.m_isLeftOut,
            .m_inwards = inwards};
        m_skinPlaces.assign(surface.surfaceSize(), std::nullopt);
        const std::vector<std::uint32_t> kept = keptPoints(shown);
        for (std::uint32_t place = 0; place < kept.size(); ++place) {
            m_skinPlaces[kept[place]] = place;
        }
        const MuscledSkin muscled{
            .m_names = parts.m_muscleNames, .m_muscles = parts.m_muscles, .m_follows = parts.m_follows};
        add(skinPart(shown, muscled, m_space.flesh().first()), std::string(SKIN), material);
        return true;
    }

    void addEyes() {
        const std::uint32_t eyes = std::min(EYE_TEXELS, m_order.m_texels);
        const std::size_t material = addMaterial(
            {.m_name = "eyes",
             .m_kind = Export::Material::Kind::EYE,
             .m_colours = m_unwrap.addEye("eye_colours", SurfaceUnwrap::Sheet::COLOURS, m_parts.m_eyeLook, eyes),
             .m_finish = m_unwrap.addEye("eye_finish", SurfaceUnwrap::Sheet::FINISH, m_parts.m_eyeLook, eyes)});
        add(eyesOf(m_parts), "eyes", material);
    }

    void addCloth(CharacterParts::Cloth& cloth) {
        const std::string name(cloth.m_name);
        const bool isTeeth = cloth.m_layer == 0;
        const std::shared_ptr<SurfaceMapsInterface> maps = std::exchange(cloth.m_maps, nullptr);
        const auto unwrap = [&](const char* ending, SurfaceUnwrap::Sheet sheet) {
            return m_unwrap.addCloth(name + ending, sheet, cloth.m_look, maps, m_order.m_texels);
        };
        const std::size_t material = addMaterial(
            {.m_name = name,
             .m_kind = isTeeth ? Export::Material::Kind::TEETH : Export::Material::Kind::CLOTH,
             .m_roughness = cloth.m_hasFinish ? 1.0f : cloth.m_look.m_weave.x,
             .m_shine = cloth.m_look.m_finish.x / USUAL_REFLECTANCE,
             .m_metalness = cloth.m_hasFinish ? 1.0f : 0.0f,
             .m_fuzz = cloth.m_look.m_weave.y,
             .m_colours = unwrap("_colours", SurfaceUnwrap::Sheet::COLOURS),
             .m_normals = unwrap("_normals", SurfaceUnwrap::Sheet::NORMALS),
             .m_finish =
                 cloth.m_hasFinish ? std::optional(unwrap("_finish", SurfaceUnwrap::Sheet::FINISH)) : std::nullopt,
             .m_isTwoSided = !isTeeth});
        const std::vector<float> inwards = inwardsOf(cloth.m_fitted->m_behind);
        const ShownSurface shown{
            .m_surface = &cloth.m_garment->surface(),
            .m_shape = &cloth.m_fitted->m_shape,
            .m_isLeftOut = &cloth.m_fitted->m_isLeftOut,
            .m_inwards = inwards};
        MovingPart part =
            clothPart(shown, *cloth.m_garment, cloth.m_place, *cloth.m_fitted, m_space.flesh().first(), CLOTH_JOINTS);
        part.m_layer = cloth.m_layer;
        add(std::move(part), name, material);
    }

    void keepHairPicture() {
        const ColourImage picture = std::move(m_painted);
        m_hairPicture = pictureOf("hair", picture);
        m_hairMaterial = addMaterial(
            {.m_name = "hair",
             .m_kind = Export::Material::Kind::HAIR,
             .m_roughness = HAIR_ROUGHNESS,
             .m_shine = HAIR_SHINE,
             .m_isCutOut = true,
             .m_isTwoSided = true});
    }

    [[nodiscard]] HeadHair headHair(std::span<const std::uint32_t> among) const {
        return {
            .m_strands = m_parts.m_hair.m_strands,
            .m_middle = m_parts.m_headMiddle,
            .m_scale = m_parts.m_headScale,
            .m_coils = m_parts.m_coils,
            .m_among = among};
    }

    /// Adds the head's hair of the first level, whose motion that of the other levels is taken from.
    void addHeadHair() {
        Export::Mesh mesh;
        if (hasStrands()) {
            HairStrands strands = headStrands(headHair({}), m_parts.m_inks, HEAD_STRANDS);
            mesh.m_points = strands.m_strands.m_points;
            mesh.m_normals.resize(mesh.m_points.size());
            m_strands = std::move(strands.m_strands);
            m_hairPlaces = std::move(strands.m_places);
        } else {
            HairMesh locks = hairLocks(headHair({}), levelDetail(m_order.m_details.front()).m_locks);
            mesh = std::move(locks.m_mesh);
            m_hairPlaces = std::move(locks.m_places);
        }
        const std::size_t head = m_parts.m_soft->joints().m_head;
        add(hairPart(std::move(mesh), m_hairPlaces, m_parts.m_hair.m_holds, head, HAIR_JOINTS),
            std::string(HAIR),
            m_hairMaterial);
    }

    void addAccessories() {
        AccessoryParts parts = accessoryParts(m_parts.m_accessories, BEHIND);
        if (!parts.m_solids.empty()) {
            m_accessoryMaterial = addMaterial(
                {.m_name = "accessories", .m_kind = Export::Material::Kind::ACCESSORY, .m_metalness = 1.0f});
        }
        if (!parts.m_glasses.empty()) {
            m_glassMaterial = addMaterial(
                {.m_name = "accessory_glass",
                 .m_kind = Export::Material::Kind::GLASS,
                 .m_roughness = GLASS_ROUGHNESS,
                 .m_isSeeThrough = true});
        }
        m_accessoryPictures = {
            pictureOf("accessory_colours", parts.m_colours), pictureOf("accessory_finish", parts.m_finish)};
        const auto addAll = [&](std::vector<MovingPart>& moving, const std::optional<std::size_t>& material) {
            for (MovingPart& part : moving) {
                std::string name = part.m_mesh.m_name;
                add(std::move(part), std::move(name), *material);
            }
        };
        addAll(parts.m_solids, m_accessoryMaterial);
        addAll(parts.m_glasses, m_glassMaterial);
    }

    /// Adds `picture` and returns its place.
    std::size_t addImage(Export::Image picture) {
        m_character.m_images.push_back(std::move(picture));
        return m_character.m_images.size() - 1;
    }

    /// Lets each of `places` on the strands of `hair` move like the skin that `skin` has where the strand grows.
    [[nodiscard]] std::vector<Export::Influences>
    rooted(const CharacterParts::ShortHair& hair, std::span<const StrandPlace> places, const Export::Mesh& skin) const {
        std::vector<Export::Influences> influences;
        for (const StrandPlace& place : places) {
            const std::uint32_t vertex = hair.m_roots[hair.m_strands.m_roots[place.m_strand]].m_vertex;
            const std::optional<std::uint32_t>& known = m_skinPlaces[vertex];
            influences.push_back(
                known.has_value() ? skin.m_influences[*known] : exported(m_space.surface().influences()[vertex]));
        }
        return influences;
    }

    /// The short hair of the level `detail`.
    [[nodiscard]] Export::Mesh shortHair(ExportDetail detail, const Export::Mesh& skin) const {
        Export::Mesh mesh{.m_name = std::string(SHORT_HAIR), .m_material = m_hairMaterial};
        for (const CharacterParts::ShortHair& hair : m_parts.m_shortHair) {
            const LevelDetail& level = levelDetail(detail);
            if (hair.m_group == HairGroup::BODY && !level.m_hasBodyHair) {
                continue;
            }
            const ShortKind kind = kindOf(hair.m_group);
            HairMesh ribbons = singleHairs(
                hair.m_strands,
                hair.m_roots,
                kind.m_ink,
                {.m_most = static_cast<std::size_t>(static_cast<float>(kind.m_most) * level.m_shortHairs),
                 .m_points = level.m_shortPoints,
                 .m_stout = level.m_shortStout});
            ribbons.m_mesh.m_influences = rooted(hair, ribbons.m_places, skin);
            append(mesh, ribbons.m_mesh);
        }
        return mesh;
    }

    /// Adds all short hair to the strands.
    void addShortStrands(const Export::Mesh& skin) {
        for (const CharacterParts::ShortHair& hair : m_parts.m_shortHair) {
            const ShortKind kind = kindOf(hair.m_group);
            HairStrands strands = shortStrands(hair.m_strands, kind.m_ink, m_parts.m_inks, 2 * kind.m_most);
            strands.m_strands.m_influences = rooted(hair, strands.m_places, skin);
            append(m_strands, std::move(strands.m_strands));
        }
    }

    /// The locks of a level after the first, whose hair `known` is.
    [[nodiscard]] Export::Mesh
    locks(ExportDetail detail, std::span<const std::uint32_t> among, const StrandInfluences& known) const {
        HairMesh locks = hairLocks(headHair(among), levelDetail(detail).m_locks);
        Export::Mesh mesh = std::move(locks.m_mesh);
        mesh.m_name = HAIR;
        mesh.m_material = m_hairMaterial;
        std::ranges::transform(locks.m_places, std::back_inserter(mesh.m_influences), [&](const StrandPlace& place) {
            return known.at(place);
        });
        return mesh;
    }

    /// The parts of the head that are looked at most, when the character stands `up` from where its body is.
    [[nodiscard]] std::vector<Export::Focus> fociOf(const Vec3& up) const {
        const float scale = m_parts.m_headScale;
        const auto at = [&](std::string_view joint) {
            const std::optional<std::size_t> found = m_space.findJoint(joint);
            return found.has_value() ? m_body.m_joints[*found] : m_parts.m_headMiddle;
        };
        const Vec3 mouth = (at("mouthCorner.L") + at("mouthCorner.R")) * 0.5f + Vec3{0.0f, 0.0f, MOUTH_AHEAD * scale};
        return {
            {.m_middle = mouth + up, .m_radius = MOUTH_RADIUS * scale, .m_growth = MOUTH_GROWTH},
            {.m_middle = at("eye.L") + up, .m_radius = EYE_RADIUS * scale, .m_growth = EYE_GROWTH},
            {.m_middle = at("eye.R") + up, .m_radius = EYE_RADIUS * scale, .m_growth = EYE_GROWTH},
            {.m_middle = m_parts.m_headMiddle + up, .m_radius = FACE_RADIUS * scale, .m_growth = FACE_GROWTH}};
    }

    /// Takes over what was recorded and starts to make the levels of detail of it.
    void beginLevels() {
        RecordedMotion motion = m_recorder->finish();
        m_recorder.reset();
        const auto taken = [&](std::string_view name) {
            Export::Mesh mesh;
            const auto found = std::ranges::find(motion.m_meshes, name, &Export::Mesh::m_name);
            if (found != motion.m_meshes.end()) {
                mesh = std::move(*found);
                motion.m_meshes.erase(found);
            }
            return mesh;
        };
        Export::Mesh hair = taken(HAIR);
        const Vec3 up{0.0f, -m_parts.m_soles.ground(), 0.0f};
        const auto lift = [&](std::vector<Vec3>& points) {
            std::ranges::transform(points, points.begin(), [&](const Vec3& point) { return point + up; });
        };
        const Export::Mesh& skin = *std::ranges::find(motion.m_meshes, SKIN, &Export::Mesh::m_name);
        const StrandInfluences known(m_hairPlaces, hair.m_influences);
        const std::vector<std::uint32_t> among = strandsOf(m_hairPlaces);
        std::vector<std::vector<Export::Mesh>> levels(m_order.m_details.size());
        for (std::size_t level = 0; level < levels.size(); ++level) {
            const ExportDetail detail = m_order.m_details[level];
            if (level > 0 && !among.empty()) {
                levels[level].push_back(locks(detail, among, known));
                lift(levels[level].back().m_points);
            }
            if (level > 0 || !hasStrands()) {
                levels[level].push_back(shortHair(detail, skin));
                lift(levels[level].back().m_points);
            }
        }
        if (hasStrands()) {
            m_strands.m_influences = std::move(hair.m_influences);
            addShortStrands(skin);
            lift(m_strands.m_points);
            m_character.m_strands = std::move(m_strands);
        } else {
            levels.front().push_back(std::move(hair));
        }
        for (std::vector<Export::Mesh>& own : levels) {
            std::erase_if(own, [](const Export::Mesh& mesh) { return mesh.m_triangles.empty(); });
        }
        m_character.m_joints = std::move(motion.m_joints);
        m_character.m_clips = std::move(motion.m_clips);
        m_levels.emplace(characterLevels(
            m_order.m_details,
            std::move(motion.m_meshes),
            std::move(levels),
            m_character.m_joints,
            std::move(motion.m_moments),
            fociOf(up),
            std::move(m_coverings),
            m_order.m_mostJoints));
    }

    void write() {
        m_character.m_images = m_unwrap.pictures();
        if (m_character.m_images.empty()) {
            JUNK_LOG_ERROR(TAG, "exportFailed: reason=pictures");
            return;
        }
        m_character.m_materials[m_hairMaterial].m_colours = addImage(std::move(m_hairPicture));
        if (m_accessoryMaterial.has_value() || m_glassMaterial.has_value()) {
            const std::size_t colours = addImage(std::move(m_accessoryPictures[0]));
            for (const std::optional<std::size_t>& material : {m_accessoryMaterial, m_glassMaterial}) {
                if (material.has_value()) {
                    m_character.m_materials[*material].m_colours = colours;
                }
            }
        }
        if (m_accessoryMaterial.has_value()) {
            m_character.m_materials[*m_accessoryMaterial].m_finish = addImage(std::move(m_accessoryPictures[1]));
        }
        m_character.m_levels = m_levels->levels();
        dropIdleJoints(m_character);
        m_file = m_order.m_format == ExportFormat::BLEND ? Export::blendFile(m_character, m_order.m_blank)
                                                         : Export::gltfFile(m_character);
    }

    /// The step of the work that is being done.
    enum class Phase : std::uint8_t {
        PREPARING,
        RECORDING,
        LEVELLING,
        DONE,
    };

    /// Does a piece of what is not laying surfaces out.
    void proceed() {
        switch (m_phase) {
            case Phase::PREPARING:
                if (!prepare()) {
                    m_phase = Phase::DONE;
                    m_isUnwrapped = true;
                    m_hasFailed = true;
                } else if (m_recorder != nullptr) {
                    m_phase = Phase::RECORDING;
                }
                break;
            case Phase::RECORDING:
                if (!m_recorder->step()) {
                    beginLevels();
                    m_phase = Phase::LEVELLING;
                }
                break;
            case Phase::LEVELLING:
                m_phase = m_levels->step() ? Phase::LEVELLING : Phase::DONE;
                break;
            case Phase::DONE:
                break;
        }
    }

    [[nodiscard]] float progress() const noexcept {
        switch (m_phase) {
            case Phase::PREPARING:
                return PREPARING * static_cast<float>(m_prepared) / static_cast<float>(pieces());
            case Phase::RECORDING:
                return progressAfter(RECORDING * m_recorder->progress());
            case Phase::LEVELLING:
                return progressAfter(RECORDING + LEVELLING * m_levels->progress());
            case Phase::DONE:
                break;
        }
        return progressAfter(RECORDING + LEVELLING);
    }

    /// The progress when `done` is the share of what comes after preparing that is done besides laying surfaces out.
    [[nodiscard]] float progressAfter(float done) const noexcept {
        const float unwrapped = m_isUnwrapped ? 1.0f : m_unwrap.progress();
        return PREPARING + (1.0f - PREPARING) * (done + (1.0f - RECORDING - LEVELLING) * unwrapped);
    }

    Rhi::RenderDeviceInterface& m_device;
    const BodySpace& m_space;
    const MotionLibrary& m_library;
    CharacterParts m_parts;
    ExportOrder m_order;
    SurfaceUnwrap m_unwrap;
    std::unique_ptr<GpuTexture> m_complexion;
    Phase m_phase = Phase::PREPARING;
    /// What has been prepared so far, and how many pieces that is.
    std::vector<MovingPart> m_moving;
    std::vector<Export::Covering> m_coverings;
    std::size_t m_prepared = 0;
    BodyShape m_body;
    std::vector<WornCloth> m_worn;
    RecordedCharacter m_recorded{};
    std::unique_ptr<MotionRecorder> m_recorder;
    std::optional<Export::DetailLevels> m_levels;
    Export::Character m_character;
    /// Where the points of the head's hair lie, and the hair itself when it is strands.
    std::vector<StrandPlace> m_hairPlaces;
    Export::Strands m_strands;
    ColourImage m_painted;
    Export::Image m_hairPicture;
    std::size_t m_hairMaterial = 0;
    /// The colours and the finish of the accessories, and the materials that show them.
    std::array<Export::Image, 2> m_accessoryPictures;
    std::optional<std::size_t> m_accessoryMaterial;
    std::optional<std::size_t> m_glassMaterial;
    /// Where each point of the skin is in its mesh, if anywhere.
    std::vector<std::optional<std::uint32_t>> m_skinPlaces;
    bool m_isUnwrapped = false;
    bool m_hasFailed = false;
    std::vector<std::byte> m_file;
};

CharacterExport::CharacterExport(
    Rhi::RenderDeviceInterface& device,
    const CharacterParts& parts,
    const BodySpace& space,
    const MotionLibrary& library,
    ExportOrder order) :
        m_state(std::make_unique<State>(device, parts, space, library, std::move(order))) {
}

CharacterExport::~CharacterExport() = default;

bool CharacterExport::step() {
    State& state = *m_state;
    if (state.m_phase == State::Phase::DONE && state.m_isUnwrapped) {
        return false;
    }
    if (state.m_phase != State::Phase::PREPARING) {
        state.m_isUnwrapped = state.m_isUnwrapped || !state.m_unwrap.step();
    }
    state.proceed();
    if (state.m_phase != State::Phase::DONE || !state.m_isUnwrapped) {
        return true;
    }
    if (!state.m_hasFailed) {
        state.write();
    }
    return false;
}

float CharacterExport::progress() const noexcept {
    return m_state->progress();
}

std::vector<std::byte> CharacterExport::file() {
    return std::move(m_state->m_file);
}

}  // namespace MakersDozen::Creator
