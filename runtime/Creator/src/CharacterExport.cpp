#include "MakersDozen/Creator/CharacterExport.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "EyeMesh.h"
#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/AccessoryParts.h"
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
constexpr std::size_t LOCK_TRIANGLES = 80000;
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
/// The share of the rest that is recording how the character moves, against laying its surfaces out.
constexpr float RECORDING = 0.85f;
constexpr std::string_view TEETH = "teeth";
/// Which of the garments of `SoftMotion` are the top and the bottom.
constexpr std::size_t TOP_SLOT = 0;
constexpr std::size_t BOTTOM_SLOT = 1;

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
    for (Export::Mesh::Vertex vertex : other.m_vertices) {
        vertex.m_point += points;
        mesh.m_vertices.push_back(vertex);
    }
    for (const std::uint32_t corner : other.m_triangles) {
        mesh.m_triangles.push_back(corner + vertices);
    }
}

/// Lets the top stay outside of the bottom.
void layInOrder(std::vector<MovingPart>& moving, const CharacterParts& parts) {
    const auto wornAs = [&](std::size_t slot) {
        const auto cloth = std::ranges::find(parts.m_clothes, slot, &CharacterParts::Cloth::m_slot);
        return cloth == parts.m_clothes.end() ? moving.end()
                                              : std::ranges::find_if(moving, [&](const MovingPart& part) {
                                                    return part.m_mesh.m_name == cloth->m_name;
                                                });
    };
    const auto top = wornAs(TOP_SLOT);
    const auto bottom = wornAs(BOTTOM_SLOT);
    if (top != moving.end() && bottom != moving.end()) {
        layOver(*top, *bottom);
        top->m_wornOver = static_cast<std::size_t>(bottom - moving.begin());
    }
}

std::optional<std::size_t> placeOf(std::string_view name, const Export::Character& character) {
    const auto found = std::ranges::find(character.m_meshes, name, &Export::Mesh::m_name);
    return found == character.m_meshes.end()
               ? std::nullopt
               : std::optional(static_cast<std::size_t>(found - character.m_meshes.begin()));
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
            .m_body = &m_body, .m_soles = parts.m_soles, .m_clothes = m_worn, .m_expression = m_order.m_expression};
    }

    [[nodiscard]] std::size_t addMaterial(Export::Material material) {
        m_character.m_materials.push_back(std::move(material));
        return m_character.m_materials.size() - 1;
    }

    void add(MovingPart part, std::string name, std::size_t material) {
        if (!part.m_mesh.m_triangles.empty()) {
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
        const std::size_t shorts = m_parts.m_shortHair.size();
        switch (piece - clothes) {
            case 1:
                addEyes();
                layInOrder(m_moving, m_parts);
                return true;
            case 2:
                m_painted = hairPicture(m_parts.m_inks, HAIR_TEXELS);
                return true;
            case 3:
                keepHairPicture();
                return true;
            case 4:
                addLocks();
                return true;
            case 5:
                addAccessories();
                return true;
            default:
                break;
        }
        if (piece - clothes - 6 < shorts) {
            addShortHair(m_parts.m_shortHair[piece - clothes - 6]);
            return true;
        }
        add(std::move(m_shorts), "short_hair", m_hairMaterial);
        m_recorder = MotionRecorder::create(m_space, m_library, m_recorded, *m_parts.m_soft, std::move(m_moving));
        m_isPrepared = true;
        return m_recorder != nullptr;
    }

    /// How many pieces `prepare` has.
    [[nodiscard]] std::size_t pieces() const noexcept {
        return m_parts.m_clothes.size() + m_parts.m_shortHair.size() + 7;
    }

    bool addSkin() {
        const CharacterParts& parts = m_parts;
        const RefinedSurface& surface = m_space.surface();
        std::vector<Vec3> complexion;
        for (std::size_t point = 0; point < parts.m_complexion.size(); ++point) {
            const float height = parts.m_body->m_surface.m_positions[point].y / HIGHEST_PLACE;
            complexion.push_back({parts.m_complexion[point][0], parts.m_complexion[point][1], height});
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
        std::vector<Rhi::TextureViewHandle> maps(parts.m_skinMaps.begin(), parts.m_skinMaps.end());
        maps.push_back(m_complexion->view());
        const auto unwrap = [&](const char* name, SurfaceUnwrap::Sheet sheet) {
            return m_unwrap.addSkin(name, sheet, look, maps, parts.m_skinTexels);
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
        add(skinPart(shown, muscled, m_space.flesh().first()), "skin", material);
        return true;
    }

    void addEyes() {
        const std::size_t material = addMaterial(
            {.m_name = "eyes",
             .m_kind = Export::Material::Kind::EYE,
             .m_colours = m_unwrap.addEye("eye_colours", SurfaceUnwrap::Sheet::COLOURS, m_parts.m_eyeLook, EYE_TEXELS),
             .m_finish = m_unwrap.addEye("eye_finish", SurfaceUnwrap::Sheet::FINISH, m_parts.m_eyeLook, EYE_TEXELS)});
        add(eyesOf(m_parts), "eyes", material);
    }

    void addCloth(const CharacterParts::Cloth& cloth) {
        const std::string name(cloth.m_name);
        const bool isTeeth = name == TEETH;
        const auto unwrap = [&](const char* ending, SurfaceUnwrap::Sheet sheet) {
            return m_unwrap.addCloth(name + ending, sheet, cloth.m_look, cloth.m_maps, cloth.m_texels);
        };
        const std::size_t material = addMaterial(
            {.m_name = name,
             .m_kind = isTeeth ? Export::Material::Kind::TEETH : Export::Material::Kind::CLOTH,
             .m_roughness = cloth.m_look.m_weave.x,
             .m_shine = cloth.m_look.m_finish.x / USUAL_REFLECTANCE,
             .m_fuzz = cloth.m_look.m_weave.y,
             .m_colours = unwrap("_colours", SurfaceUnwrap::Sheet::COLOURS),
             .m_normals = unwrap("_normals", SurfaceUnwrap::Sheet::NORMALS),
             .m_isTwoSided = !isTeeth});
        const std::vector<float> inwards = inwardsOf(cloth.m_fitted->m_behind);
        const ShownSurface shown{
            .m_surface = &cloth.m_garment->surface(),
            .m_shape = &cloth.m_fitted->m_shape,
            .m_isLeftOut = &cloth.m_fitted->m_isLeftOut,
            .m_inwards = inwards};
        add(clothPart(
                shown, *cloth.m_garment, cloth.m_slot, cloth.m_fitted->m_gaps, m_space.flesh().first(), CLOTH_JOINTS),
            name,
            material);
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

    void addLocks() {
        const CharacterParts& parts = m_parts;
        HairMesh locks =
            hairLocks(parts.m_hair.m_strands, parts.m_headMiddle, parts.m_headScale, parts.m_coils, LOCK_TRIANGLES);
        add(hairPart(
                std::move(locks.m_mesh),
                locks.m_places,
                parts.m_hair.m_holds,
                parts.m_soft->joints().m_head,
                HAIR_JOINTS),
            "hair",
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

    void addShortHair(const CharacterParts::ShortHair& hair) {
        const ShortKind kind = kindOf(hair.m_group);
        const HairMesh ribbons = singleHairs(hair.m_strands, hair.m_roots, kind.m_ink, kind.m_most);
        append(m_shorts.m_mesh, ribbons.m_mesh);
        for (const StrandPlace& place : ribbons.m_places) {
            const std::uint32_t vertex = hair.m_roots[hair.m_strands.m_roots[place.m_strand]].m_vertex;
            m_shortRoots.push_back(vertex);
            m_shorts.m_mesh.m_influences.push_back(exported(m_space.surface().influences()[vertex]));
        }
    }

    /// Lets short hair move just as the skin it grows from.
    void rootShortHair() {
        const std::optional<std::size_t> skin = placeOf("skin", m_character);
        const std::optional<std::size_t> hair = placeOf("short_hair", m_character);
        if (!skin.has_value() || !hair.has_value()) {
            return;
        }
        for (std::size_t point = 0; point < m_shortRoots.size(); ++point) {
            if (const std::optional<std::uint32_t>& place = m_skinPlaces[m_shortRoots[point]]; place.has_value()) {
                m_character.m_meshes[*hair].m_influences[point] = m_character.m_meshes[*skin].m_influences[*place];
            }
        }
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
        m_recorder->finish(m_character);
        rootShortHair();
        m_file = m_order.m_format == ExportFormat::BLEND ? Export::blendFile(m_character, m_order.m_blank)
                                                         : Export::gltfFile(m_character);
    }

    Rhi::RenderDeviceInterface& m_device;
    const BodySpace& m_space;
    const MotionLibrary& m_library;
    CharacterParts m_parts;
    ExportOrder m_order;
    SurfaceUnwrap m_unwrap;
    std::unique_ptr<GpuTexture> m_complexion;
    /// What has been prepared so far, and how many pieces that is.
    std::vector<MovingPart> m_moving;
    MovingPart m_shorts;
    std::size_t m_prepared = 0;
    bool m_isPrepared = false;
    BodyShape m_body;
    std::vector<WornCloth> m_worn;
    RecordedCharacter m_recorded{};
    std::unique_ptr<MotionRecorder> m_recorder;
    Export::Character m_character;
    ColourImage m_painted;
    Export::Image m_hairPicture;
    std::size_t m_hairMaterial = 0;
    /// The colours and the finish of the accessories, and the materials that show them.
    std::array<Export::Image, 2> m_accessoryPictures;
    std::optional<std::size_t> m_accessoryMaterial;
    std::optional<std::size_t> m_glassMaterial;
    /// Where each point of the skin is in its mesh, if anywhere.
    std::vector<std::optional<std::uint32_t>> m_skinPlaces;
    /// The point of the skin that each point of the short hair grows from.
    std::vector<std::uint32_t> m_shortRoots;
    bool m_isRecorded = false;
    bool m_isUnwrapped = false;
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
    if (state.m_isRecorded && state.m_isUnwrapped) {
        return false;
    }
    if (!state.m_isPrepared) {
        const bool works = state.prepare();
        state.m_isRecorded = !works;
        state.m_isUnwrapped = !works;
        return works;
    }
    state.m_isUnwrapped = state.m_isUnwrapped || !state.m_unwrap.step();
    state.m_isRecorded = state.m_isRecorded || !state.m_recorder->step();
    if (!state.m_isRecorded || !state.m_isUnwrapped) {
        return true;
    }
    state.write();
    return false;
}

float CharacterExport::progress() const noexcept {
    const float prepared = static_cast<float>(m_state->m_prepared) / static_cast<float>(m_state->pieces());
    if (!m_state->m_isPrepared) {
        return PREPARING * prepared;
    }
    const float recorded = m_state->m_isRecorded ? 1.0f : m_state->m_recorder->progress();
    return PREPARING + (1.0f - PREPARING) * (RECORDING * recorded + (1.0f - RECORDING) * m_state->m_unwrap.progress());
}

std::vector<std::byte> CharacterExport::file() {
    return std::move(m_state->m_file);
}

}  // namespace MakersDozen::Creator
