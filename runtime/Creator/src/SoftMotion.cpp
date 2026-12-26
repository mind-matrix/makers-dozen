#include "MakersDozen/Creator/SoftMotion.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float SKULL_HALF_WIDTH = 0.0735f;
/// How the air moves by itself, in metres a second.
constexpr Vec3 DRAUGHT{0.25f, 0.0f, -0.35f};

/// For how many frames hair that was just combed falls faster than time passes, and how far it falls in each, in
/// seconds.
constexpr int FALLS_FOR = 6;
constexpr float FALL_STEP = 0.1f;

/// The joint that carries the hips.
constexpr std::size_t PELVIS = 0;
/// How far a thigh is raised from rest when it begins to take cloth along, and when it does so fully, in radians.
constexpr float RAISED_HIGH = 0.95f;
constexpr float RAISED_FULLY = 1.6f;

}  // namespace

SoftMotion::SoftMotion(const Joints& joints, MuscleMotion muscles, ShoulderMap shoulders) :
        m_joints(joints), m_muscles(std::move(muscles)), m_shoulders(std::move(shoulders)) {
}

std::unique_ptr<SoftMotion> SoftMotion::create(const ArrayFile& body, const BodySpace& space) {
    Joints joints;
    const std::array<std::pair<std::string_view, std::size_t*>, 6> named{{
        {"head", &joints.m_head},
        {"spine01", &joints.m_chest},
        {"upperleg01.L", &joints.m_hips[0]},
        {"upperleg01.R", &joints.m_hips[1]},
        {"lowerleg01.L", &joints.m_knees[0]},
        {"lowerleg01.R", &joints.m_knees[1]},
    }};
    for (const auto& [name, place] : named) {
        const std::optional<std::size_t> joint = space.findJoint(name);
        if (!joint.has_value()) {
            JUNK_LOG_ERROR(TAG, "createSoftMotionFailed: lacks=", name);
            return nullptr;
        }
        *place = *joint;
    }
    const std::unique_ptr<MuscleMotion> muscles = MuscleMotion::create(body, space);
    const std::unique_ptr<ShoulderMap> shoulders = ShoulderMap::create(space);
    if (muscles == nullptr || shoulders == nullptr) {
        return nullptr;
    }
    return std::unique_ptr<SoftMotion>(new SoftMotion(joints, *muscles, *shoulders));
}

void SoftMotion::shape(const BodyShape& body, float strength) {
    m_rest = body.m_joints;
    m_muscles.shape(body, strength);
}

void SoftMotion::dress(const BodyShape& body, const std::vector<bool>& covered, std::span<const WornCloth> clothes) {
    m_shoulders.dress(body, covered, clothes);
}

void SoftMotion::wear(std::size_t garment, Cloth cloth) {
    m_clothes[garment] = std::move(cloth);
}

void SoftMotion::hang(std::optional<Hair> hair) {
    m_hair = std::move(hair);
    m_settles = true;
}

void SoftMotion::carryHair(const Vec3& by, float scale) {
    if (m_hair.has_value()) {
        m_hair->m_motion.carry(by);
        m_hair->m_scale = scale;
    }
}

void SoftMotion::advance(const Animator& animator, float seconds, const CharacterPlace& place) {
    const std::span<const Transform> posed = animator.globals();
    const Quat turn = turnOf(place);
    m_moved.resize(posed.size());
    for (std::size_t joint = 0; joint < posed.size(); ++joint) {
        const Quat turned = turn * posed[joint].rotation;
        m_moved[joint] = {
            .translation = rotate(turn, posed[joint].translation) - rotate(turned, m_rest[joint]), .rotation = turned};
    }
    m_flow.advance(place, animator.speed(), seconds);
    if (m_flow.isSnapped()) {
        m_settles = true;
        std::ranges::for_each(m_clothes, [](Cloth& cloth) { cloth.m_motion.settle(); });
    }
    m_muscles.advance(seconds, m_moved, animator.efforts());
    const Air drawn{.m_wind = DRAUGHT + m_flow.air().m_wind, .m_push = m_flow.air().m_push};
    for (std::size_t garment = 0; garment < GARMENTS; ++garment) {
        if (m_clothes[garment].m_motion.size() > 0) {
            m_clothes[garment].m_motion.advance(seconds, m_moved, drawn, thighs(garment));
        }
    }
    m_shoulders.pose(m_moved);
    if (m_hair.has_value()) {
        swingHair(seconds);
    }
}

void SoftMotion::swingHair(float seconds) {
    const Transform& head = m_moved[m_joints.m_head];
    const Vec3 chest = m_shoulders.centre();
    const Quat trunk = m_moved[m_joints.m_chest].rotation;
    if (std::exchange(m_settles, false)) {
        m_hair->m_motion.settle(head, trunk);
        m_swungHead = head;
        m_swungChest = chest;
        m_falling = FALLS_FOR;
    }
    if (m_falling > 0) {
        --m_falling;
        seconds = std::max(seconds, FALL_STEP);
    }
    const std::array obstacles{
        HairObstacle{
            .m_skin = m_hair->m_head.get(),
            .m_moved = head,
            .m_movedBefore = m_swungHead,
            .m_widest = SKULL_HALF_WIDTH * m_hair->m_scale},
        HairObstacle{
            .m_skin = &m_shoulders,
            .m_movedBefore = {.translation = m_swungChest - chest},
            .m_padding = OFF_THE_SHOULDERS}};
    if (m_hair->m_motion.advance(seconds, head, m_flow.air(), obstacles, trunk)) {
        m_swungHead = head;
        m_swungChest = chest;
    }
}

std::span<const Transform> SoftMotion::moved() const noexcept {
    return m_moved;
}

const MuscleMotion& SoftMotion::muscles() const noexcept {
    return m_muscles;
}

const ShoulderMap& SoftMotion::shoulders() const noexcept {
    return m_shoulders;
}

const SoftMotion::Cloth& SoftMotion::cloth(std::size_t garment) const {
    return m_clothes[garment];
}

std::vector<ClothLimb> SoftMotion::thighs(std::size_t garment) const {
    std::vector<ClothLimb> thighs = m_clothes[garment].m_thighs;
    const std::array<float, THIGHS> taken = takesAlong(garment);
    for (std::size_t side = 0; side < thighs.size(); ++side) {
        thighs[side].m_from = transformPoint(m_moved[m_joints.m_hips[side]], thighs[side].m_from);
        thighs[side].m_to = transformPoint(m_moved[m_joints.m_knees[side]], thighs[side].m_to);
        thighs[side].m_pushes = 1.0f - taken[side];
    }
    return thighs;
}

std::array<float, SoftMotion::THIGHS> SoftMotion::takesAlong(std::size_t garment) const {
    std::array<float, THIGHS> taken{};
    const Cloth& cloth = m_clothes[garment];
    const Quat trunk = m_moved[PELVIS].rotation;
    for (std::size_t side = 0; side < cloth.m_thighs.size(); ++side) {
        const Vec3 rest = normalize(cloth.m_thighs[side].m_to - cloth.m_thighs[side].m_from);
        const Vec3 now = rotate(conjugate(trunk) * m_moved[m_joints.m_hips[side]].rotation, rest);
        const float raised = std::acos(std::clamp(dot(rest, now), -1.0f, 1.0f));
        taken[side] = now.z > rest.z ? smoothstep(RAISED_HIGH, RAISED_FULLY, raised) : 0.0f;
    }
    if (!cloth.m_endsAtHips) {
        taken.fill(std::ranges::min(taken));
    }
    return taken;
}

const HairMotion* SoftMotion::hair() const noexcept {
    return m_hair.has_value() ? &m_hair->m_motion : nullptr;
}

const SoftMotion::Joints& SoftMotion::joints() const noexcept {
    return m_joints;
}

}  // namespace MakersDozen::Creator
