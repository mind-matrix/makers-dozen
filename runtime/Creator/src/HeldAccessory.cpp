#include "MakersDozen/Creator/HeldAccessory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "AccessoryMesh.h"
#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Mat4.h"

namespace MakersDozen::Creator {
namespace {

namespace Render = Junk::Render;
using Junk::Core::Mat4;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
/// How far any point of an accessory is from its origin at most, in metres.
constexpr float REACH = 1.0f;
constexpr float GAMMA = 2.2f;

/// `accessory` in the axes it has as an item, closed and with each of its openings open.
ItemShape shapeOf(const FittedAccessory& accessory) {
    const Transform& frame = accessory.m_frame;
    const auto inward = conjugate(frame.rotation);
    ItemSurface closed;
    for (std::size_t at = 0; at < accessory.m_positions.size(); ++at) {
        closed.m_positions.push_back(rotate(inward, accessory.m_positions[at] - frame.translation));
        closed.m_normals.push_back(rotate(inward, accessory.m_normals[at]));
    }
    std::array<ItemSurface, OPENING_COUNT> opened;
    for (std::size_t opening = 0; opening < OPENING_COUNT; ++opening) {
        const AccessoryHandling::Opened& from = accessory.m_model->m_handling->m_opened[opening];
        opened[opening].m_normals = from.m_normals;
        for (const Vec3& place : from.m_positions) {
            opened[opening].m_positions.push_back(place * frame.scale.x);
        }
    }
    return ItemShape(std::move(closed), std::move(opened));
}

std::int8_t signedShare(float value) {
    return static_cast<std::int8_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 127.0f));
}

}  // namespace

struct HeldAccessory::State {
    /// One of the surfaces of `AccessoryMesh`.
    struct Layer {
        AccessoryMesh::Surface m_surface{};
        /// The colours of the vertices without a tint.
        std::vector<std::array<std::uint8_t, 4>> m_colours{};
        std::shared_ptr<Render::Material> m_material{};
        Render::MaterialHandle m_look{};
        std::unique_ptr<GpuMesh> m_mesh{};
        Render::Entity m_entity{};
    };

    /// How a vertex follows the body.
    struct Follower {
        Vec3 m_place{};
        Vec3 m_normal{};
        float m_behind = 0.0f;
        const AccessoryModel::Pivot* m_pivot = nullptr;
    };

    State(
        Render::ForwardRenderer& renderer,
        Render::SceneGraph& scene,
        const FittedAccessory& accessory,
        std::span<const Vec3> joints) :
            m_renderer(renderer),
            m_scene(scene),
            m_shape(shapeOf(accessory)),
            m_pivots(accessory.m_model->m_pivots),
            m_rests(joints.begin(), joints.end()) {
        for (std::size_t at = 0; at < accessory.m_positions.size(); ++at) {
            m_followers.push_back(
                {.m_place = accessory.m_positions[at],
                 .m_normal = accessory.m_normals[at],
                 .m_behind = accessory.m_behind[at],
                 .m_pivot = &m_pivots[accessory.m_model->m_vertices[at].m_pivot]});
        }
    }

    ~State() {
        for (Layer& layer : m_layers) {
            if (!layer.m_entity.isNull()) {
                m_scene.destroyEntity(layer.m_entity);
            }
            layer.m_mesh.reset();
            if (!layer.m_look.isNull()) {
                m_renderer.removeMaterial(layer.m_look);
            }
        }
        if (!m_joint.isNull()) {
            m_scene.destroyEntity(m_joint);
        }
        if (!m_skin.isNull()) {
            m_renderer.removeSkin(m_skin);
        }
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    [[nodiscard]] bool
    create(const FittedAccessory& accessory, const Render::MaterialShaderLibrary& library, std::string_view family) {
        const Vec3 reach{REACH, REACH, REACH};
        const std::optional<Render::SkinHandle> skin = m_renderer.addSkin(
            {.m_inverseBindMatrices = {Mat4::identity()}, .m_jointBounds = {{reach * -1.0f, reach}}});
        const std::optional<Render::Entity> joint = m_scene.createEntity({}, {});
        m_skin = skin.value_or(Render::SkinHandle{});
        m_joint = joint.value_or(Render::Entity{});
        const Render::MaterialShaderVariant* const variant = library.find(family, library.supportedFeatures(family));
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        AccessoryMesh mesh;
        mesh.add(accessory);
        m_layers[0].m_surface = std::move(mesh.m_solid);
        m_layers[1].m_surface = std::move(mesh.m_glass);
        return skin.has_value() && joint.has_value() && shader != nullptr && createLayer(m_layers[0], shader, false) &&
               createLayer(m_layers[1], shader, true);
    }

    [[nodiscard]] bool
    createLayer(Layer& layer, const std::shared_ptr<const Render::MaterialShader>& shader, bool isGlass) {
        if (layer.m_surface.m_levels.front().empty()) {
            return true;
        }
        for (AccessoryVertex& vertex : layer.m_surface.m_vertices) {
            layer.m_colours.push_back(vertex.m_colour);
            vertex.m_joints = {};
            vertex.m_weights = {255, 0, 0, 0};
        }
        layer.m_material = Render::Material::create(m_renderer.device(), shader, {.m_label = "heldAccessory"});
        const std::optional<Render::MaterialHandle> look =
            layer.m_material == nullptr
                ? std::nullopt
                : m_renderer.addMaterial(
                      layer.m_material,
                      {.m_alphaMode = isGlass ? Junk::Assets::AlphaMode::BLEND : Junk::Assets::AlphaMode::OPAQUE,
                       .m_doubleSided = !isGlass});
        layer.m_look = look.value_or(Render::MaterialHandle{});
        const std::array parts{GpuMesh::Part{.m_material = layer.m_look}};
        layer.m_mesh = !look.has_value() ? nullptr
                                         : GpuMesh::create(
                                               m_renderer,
                                               "heldAccessory",
                                               accessoryLayout(),
                                               std::as_bytes(std::span(layer.m_surface.m_vertices)),
                                               std::span(layer.m_surface.m_levels).first(1),
                                               parts);
        const std::optional<Render::Entity> entity = m_scene.createEntity({}, {});
        layer.m_entity = entity.value_or(Render::Entity{});
        return layer.m_mesh != nullptr && entity.has_value() &&
               m_scene.setComponent(layer.m_entity, layer.m_mesh->drawing()) &&
               m_scene.setComponent(layer.m_entity, Render::Skin{m_skin, {m_joint}});
    }

    /// Brings `surface` a `share` of the way to where the skin takes it, with the joints of the body at `joints`.
    void follow(ItemSurface& surface, std::span<const Transform> joints, float share) const {
        for (std::size_t at = 0; at < m_followers.size(); ++at) {
            const Follower& follower = m_followers[at];
            Vec3 place;
            Vec3 normal;
            float whole = 0.0f;
            for (std::size_t joint = 0; joint < AccessoryModel::FOLLOWED; ++joint) {
                const auto weight = static_cast<float>(follower.m_pivot->m_weights[joint]);
                const std::size_t which = follower.m_pivot->m_joints[joint];
                if (weight > 0.0f && which < joints.size()) {
                    place += transformPoint(joints[which], follower.m_place - m_rests[which]) * weight;
                    normal += rotate(joints[which].rotation, follower.m_normal) * weight;
                    whole += weight;
                }
            }
            if (whole > 0.0f) {
                Vec3& shown = surface.m_positions[at];
                shown = shown + (place * (1.0f / whole) - shown) * share;
                surface.m_normals[at] =
                    surface.m_normals[at] + (normal * (1.0f / whole) - surface.m_normals[at]) * share;
            }
        }
    }

    void shape(const ItemMoment& moment) {
        const bool isMoving = std::ranges::any_of(moment.m_open, [](float open) { return open > 0.0f && open < 1.0f; });
        if (moment.m_worn == 0.0f && m_worn == 0.0f && moment.m_open == m_open && !isMoving) {
            return;
        }
        m_open = moment.m_open;
        m_worn = moment.m_worn;
        ItemSurface surface = m_shape.closed();
        if (m_worn > 0.0f) {
            follow(surface, moment.m_joints, m_worn);
        }
        m_shape.open(surface, m_open, moment.m_arms);
        for (Layer& layer : m_layers) {
            for (std::size_t at = 0; at < layer.m_surface.m_vertices.size(); ++at) {
                const std::uint32_t source = layer.m_surface.m_sources[at];
                AccessoryVertex& vertex = layer.m_surface.m_vertices[at];
                const Vec3 normal = normalize(surface.m_normals[source]);
                vertex.m_position = surface.m_positions[source];
                vertex.m_normal = {signedShare(normal.x), signedShare(normal.y), signedShare(normal.z), 0};
                vertex.m_look[2] = signedShare(m_followers[source].m_behind * m_worn);
            }
            write(layer);
        }
    }

    static void write(Layer& layer) {
        if (layer.m_mesh != nullptr) {
            layer.m_mesh->writeVertices(std::as_bytes(std::span(layer.m_surface.m_vertices)));
        }
    }

    Render::ForwardRenderer& m_renderer;
    Render::SceneGraph& m_scene;
    ItemShape m_shape;
    std::vector<AccessoryModel::Pivot> m_pivots;
    std::vector<Vec3> m_rests;
    std::vector<Follower> m_followers;
    Render::SkinHandle m_skin{};
    /// Moves all of the accessory.
    Render::Entity m_joint{};
    std::array<Layer, 2> m_layers{};
    OpenShares m_open{};
    /// More than it can be, so that the first moment is shown.
    float m_worn = 2.0f;
};

HeldAccessory::HeldAccessory(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

HeldAccessory::~HeldAccessory() = default;

std::unique_ptr<HeldAccessory> HeldAccessory::create(
    Render::ForwardRenderer& renderer,
    const Render::MaterialShaderLibrary& library,
    Render::SceneGraph& scene,
    const FittedAccessory& accessory,
    std::span<const Vec3> joints,
    Render::QualityTier tier) {
    if (!accessory.m_model->m_handling.has_value()) {
        JUNK_LOG_ERROR(TAG, "createHeldAccessoryFailed: reason=staysOn");
        return nullptr;
    }
    auto state = std::make_unique<State>(renderer, scene, accessory, joints);
    const bool isLean = tier == Render::QualityTier::LOW;
    if (!state->create(accessory, library, isLean ? "HumanAccessoryLean" : "HumanAccessory")) {
        JUNK_LOG_ERROR(TAG, "createHeldAccessoryFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<HeldAccessory>(new HeldAccessory(std::move(state)));
}

void HeldAccessory::show(const ItemMoment& moment) {
    m_state->m_scene.setLocalTransform(m_state->m_joint, moment.m_place);
    m_state->shape(moment);
}

void HeldAccessory::setTint(const Vec3& tint) {
    const std::array<float, 3> factors{
        std::pow(tint.x, 1.0f / GAMMA), std::pow(tint.y, 1.0f / GAMMA), std::pow(tint.z, 1.0f / GAMMA)};
    for (State::Layer& layer : m_state->m_layers) {
        for (std::size_t at = 0; at < layer.m_colours.size(); ++at) {
            for (std::size_t channel = 0; channel < factors.size(); ++channel) {
                const float value = static_cast<float>(layer.m_colours[at][channel]) * factors[channel];
                layer.m_surface.m_vertices[at].m_colour[channel] =
                    static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 255.0f)));
            }
        }
        State::write(layer);
    }
}

AttachPoint attachPointOf(const WornAccessory& worn) noexcept {
    if (!isOnWrist(worn.m_kind)) {
        return AttachPoint::BACK;
    }
    return worn.m_side == WornSide::RIGHT ? AttachPoint::RIGHT_WRIST : AttachPoint::LEFT_WRIST;
}

ItemHolds holdsOf(const FittedAccessory& accessory) {
    return accessory.m_model->m_handling->m_holds.scaled(accessory.m_frame.scale.x);
}

}  // namespace MakersDozen::Creator
