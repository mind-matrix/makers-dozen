#include "MakersDozen/Character/RagdollDescription.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace MakersDozen::Character {

namespace {

using Result = Junk::Core::Result<RagdollDescription, RagdollError>;

Result refuse(RagdollErrorCode code, std::string message) {
    return Result::failure(RagdollError{.m_code = code, .m_message = std::move(message)});
}

bool positive(float value) {
    return std::isfinite(value) && value > 0.0f;
}

bool sized(const RagdollBodyComponent& body) {
    if (body.m_shape == BodyShape::BOX) {
        return positive(body.m_halfExtents.x) && positive(body.m_halfExtents.y) && positive(body.m_halfExtents.z);
    }
    return positive(body.m_radius) && std::isfinite(body.m_halfHeight) && body.m_halfHeight >= 0.0f;
}

bool isAbove(const Junk::Animation::Rig& rig, std::uint32_t ancestor, std::uint32_t node) {
    for (std::uint32_t walk = rig.m_parents[node]; walk != Junk::Assets::NO_INDEX; walk = rig.m_parents[walk]) {
        if (walk == ancestor) {
            return true;
        }
    }
    return false;
}

}  // namespace

Result readRagdoll(
    Junk::Components::ComponentRegistry& registry,
    const Junk::Animation::Rig& rig,
    std::span<const Junk::Render::Entity> nodeEntities) {
    RagdollDescription description;
    const std::size_t nodes = std::min(nodeEntities.size(), rig.m_parents.size());
    for (std::size_t node = 0; node < nodes; ++node) {
        const RagdollBodyComponent* body = registry.get<RagdollBodyComponent>(nodeEntities[node]);
        if (body == nullptr) {
            continue;
        }
        RagdollPart part;
        part.m_node = static_cast<std::uint32_t>(node);
        part.m_body = *body;
        if (const RagdollJointComponent* joint = registry.get<RagdollJointComponent>(nodeEntities[node])) {
            part.m_joint = *joint;
        }
        description.m_parts.push_back(std::move(part));
    }
    if (description.m_parts.empty()) {
        return refuse(RagdollErrorCode::NO_BODIES, "no node carries a ragdoll body");
    }

    std::size_t roots = 0;
    for (std::size_t index = 0; index < description.m_parts.size(); ++index) {
        RagdollPart& part = description.m_parts[index];
        const std::string& name = part.m_body.m_name;
        for (std::size_t other = 0; other < index; ++other) {
            if (description.m_parts[other].m_body.m_name == name) {
                return refuse(RagdollErrorCode::DUPLICATE_NAME, "two ragdoll bodies are named " + name);
            }
        }
        if (!positive(part.m_body.m_mass) || !sized(part.m_body)) {
            return refuse(RagdollErrorCode::BAD_BODY, "ragdoll body " + name + " needs a positive mass and size");
        }
        if (part.m_body.m_parent.empty()) {
            ++roots;
            part.m_joint.reset();
            continue;
        }
        const auto parent = std::ranges::find_if(description.m_parts, [&part](const RagdollPart& candidate) {
            return candidate.m_body.m_name == part.m_body.m_parent;
        });
        if (parent == description.m_parts.end() || !isAbove(rig, parent->m_node, part.m_node)) {
            return refuse(
                RagdollErrorCode::BAD_PARENT,
                "ragdoll body " + name + " names parent " + part.m_body.m_parent + ", which is not a body above it");
        }
        if (!part.m_joint) {
            return refuse(RagdollErrorCode::MISSING_JOINT, "ragdoll body " + name + " has no joint to its parent");
        }
        part.m_parent = static_cast<std::uint32_t>(parent - description.m_parts.begin());
    }
    if (roots != 1 || description.m_parts.front().m_parent) {
        return refuse(
            RagdollErrorCode::ROOT_COUNT,
            "a ragdoll needs exactly one body without a parent, above all others; it has " + std::to_string(roots));
    }
    return Result::success(std::move(description));
}

}  // namespace MakersDozen::Character
