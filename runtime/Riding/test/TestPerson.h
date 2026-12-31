#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/Soles.h"
#include "MakersDozen/Riding/RiderFigure.h"

namespace MakersDozen::Riding::TestSupport {

/// Someone who rides in a test, with what moves the body.
class TestPerson final {
public:
    explicit TestPerson(const Creator::CharacterRecipe& recipe) : m_body(space().shape(recipe)) {
        const Creator::Soles soles =
            Creator::solesOf(m_body.m_surface.m_positions, {restOf("foot.L"), restOf("foot.R")});
        m_animator->setBody(m_body, soles, {});
        m_figure->setBody(m_body, {}, m_animator->fingerEnds(), soles.ground(), m_animator->legLength());
    }

    [[nodiscard]] static const Creator::BodySpace& space() {
        return Creator::Testing::bodySpace();
    }

    [[nodiscard]] Creator::Animator& animator() const {
        return *m_animator;
    }
    [[nodiscard]] const RiderFigure& figure() const {
        return *m_figure;
    }
    [[nodiscard]] const Creator::MotionLibrary& library() const {
        return *m_library;
    }

    /// Where `joint` is in the space of the character.
    [[nodiscard]] Junk::Core::Transform posed(const std::string& joint) const {
        const auto& global = m_animator->globals()[space().findJoint(joint).value()];
        return {.translation = global.translation, .rotation = global.rotation};
    }

    /// Where the places under the balls of the feet are.
    [[nodiscard]] std::array<Junk::Core::Transform, 2> balls() const {
        return {m_figure->ballOf(0, posed("foot.L")), m_figure->ballOf(1, posed("foot.R"))};
    }

private:
    [[nodiscard]] Junk::Core::Vec3 restOf(const std::string& joint) const {
        return m_body.m_joints[space().findJoint(joint).value()];
    }

    Creator::BodyShape m_body;
    std::unique_ptr<Creator::ArrayFile> m_file = Creator::ArrayFile::create(Creator::Testing::readData("motion.mdca"));
    std::unique_ptr<Creator::ArrayFile> m_holds = Creator::ArrayFile::create(Creator::Testing::readData("holds.mdca"));
    std::unique_ptr<Creator::MotionLibrary> m_library = Creator::MotionLibrary::create(*m_file, space());
    std::unique_ptr<Creator::Animator> m_animator = Creator::Animator::create(space(), *m_library);
    std::unique_ptr<RiderFigure> m_figure = RiderFigure::create(space(), *m_library, *m_holds);
};

}  // namespace MakersDozen::Riding::TestSupport
