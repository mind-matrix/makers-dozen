#pragma once

#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Soles.h"
#include "RoamingFixture.h"

namespace MakersDozen::Tumbling {

/// Someone who falls in a test, with what moves the body.
class TestFaller final {
public:
    explicit TestFaller(const Creator::CharacterRecipe& recipe) : m_body(space().shape(recipe)) {
        const Creator::Soles soles =
            Creator::solesOf(m_body.m_surface.m_positions, {restOf("foot.L"), restOf("foot.R")});
        m_ground = soles.ground();
        m_animator->setBody(m_body, soles, {});
    }

    [[nodiscard]] static const Creator::BodySpace& space() {
        return Creator::Testing::bodySpace();
    }
    [[nodiscard]] static std::size_t jointOf(const std::string& name) {
        return space().findJoint(name).value();
    }

    [[nodiscard]] const Creator::BodyShape& body() const {
        return m_body;
    }
    [[nodiscard]] Creator::Animator& animator() const {
        return *m_animator;
    }
    /// How high its soles are at rest.
    [[nodiscard]] float ground() const {
        return m_ground;
    }

    [[nodiscard]] Junk::Core::Vec3 restOf(const std::string& joint) const {
        return m_body.m_joints[jointOf(joint)];
    }

    /// Where in the world the animator has each joint.
    [[nodiscard]] std::vector<Junk::Core::Transform> joints() const {
        const Creator::CharacterPlace& place = m_animator->place();
        const Junk::Core::Quat heading = Junk::Core::Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, place.m_heading);
        const Junk::Core::Vec3 stands = place.m_position - Junk::Core::Vec3{0.0f, m_ground, 0.0f};
        std::vector<Junk::Core::Transform> joints;
        for (const auto& global : m_animator->globals()) {
            joints.push_back(
                {.translation = stands + rotate(heading, global.translation),
                 .rotation = normalize(heading * global.rotation)});
        }
        return joints;
    }

    /// How high the lowest of every few places on the skin is in the world.
    [[nodiscard]] float lowestSkin() const {
        constexpr std::size_t EVERY = 7;
        const std::vector<Junk::Core::Transform> joints = this->joints();
        const auto influences = space().surface().influences();
        float lowest = std::numeric_limits<float>::max();
        for (std::size_t vertex = 0; vertex < influences.size(); vertex += EVERY) {
            const Creator::JointInfluences& own = influences[vertex];
            float height = 0.0f;
            float weights = 0.0f;
            for (std::size_t index = 0; index < own.m_joints.size(); ++index) {
                const auto weight = static_cast<float>(own.m_weights[index]);
                const std::size_t joint = own.m_joints[index];
                const Junk::Core::Vec3 from = m_body.m_surface.m_positions[vertex] - m_body.m_joints[joint];
                height += weight * transformPoint(joints[joint], from).y;
                weights += weight;
            }
            lowest = std::min(lowest, height / weights);
        }
        return lowest;
    }

private:
    Creator::BodyShape m_body;
    std::unique_ptr<Creator::Animator> m_animator = Creator::Animator::create(space(), Roaming::motionLibrary());
    float m_ground = 0.0f;
};

}  // namespace MakersDozen::Tumbling
