#include "MakersDozen/Creator/HandGrasps.h"

#include <algorithm>
#include <cstdint>
#include <span>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr std::size_t TURNS = LimbGuard::FINGERS * FINGER_JOINTS;
constexpr std::size_t HANDS = 2;
/// In how many steps a finger closes.
constexpr int STEPS = 48;
/// At how many places along each of its bones a finger is looked at.
constexpr int PLACES = 4;
/// How deep the skin of a finger gives way to what it holds, in metres.
constexpr float GIVES_WAY = 0.0012f;
/// How much thicker a finger is at its first and second bone than at its tip.
constexpr std::array<float, FINGER_JOINTS> THICKER{1.16f, 1.06f, 1.0f};

}  // namespace

std::unique_ptr<HandGrasps> HandGrasps::create(const ArrayFile& holds, const BodySpace& space) {
    const std::vector<std::string> names = holds.lines("grasps");
    const auto joints = holds.array<std::uint16_t>("fingerJoints");
    const auto open = holds.array<std::int16_t>("graspsOpen");
    const auto closed = holds.array<std::int16_t>("graspsClosed");
    const std::size_t size = names.size() * HANDS * TURNS * 4;
    const std::optional<std::size_t> left = space.findJoint("wrist.L");
    const std::optional<std::size_t> right = space.findJoint("wrist.R");
    if (names.empty() || joints.size() != HANDS * TURNS || open.size() != size || closed.size() != size ||
        !std::ranges::all_of(joints, [&](std::uint16_t joint) { return joint < space.jointCount(); }) ||
        !left.has_value() || !right.has_value()) {
        JUNK_LOG_ERROR(TAG, "createHandGraspsFailed: reason=incomplete");
        return nullptr;
    }
    std::unique_ptr<HandGrasps> grasps(new HandGrasps());
    grasps->m_wrists = {*left, *right};
    for (std::size_t hand = 0; hand < HANDS; ++hand) {
        std::ranges::copy(joints.subspan(hand * TURNS, TURNS), grasps->m_joints[hand].begin());
    }
    for (std::size_t grasp = 0; grasp < names.size(); ++grasp) {
        Grasp& made = grasps->m_grasps.emplace_back(Grasp{.m_name = names[grasp]});
        for (std::size_t turn = 0; turn < HANDS * TURNS; ++turn) {
            const std::size_t at = (grasp * HANDS * TURNS + turn) * 4;
            const auto read = [&](std::span<const std::int16_t> turns) {
                return normalize(Quat{
                    static_cast<float>(turns[at]),
                    static_cast<float>(turns[at + 1]),
                    static_cast<float>(turns[at + 2]),
                    static_cast<float>(turns[at + 3])});
            };
            made.m_open[turn / TURNS][turn % TURNS] = read(open);
            made.m_closed[turn / TURNS][turn % TURNS] = read(closed);
        }
    }
    return grasps;
}

std::optional<std::size_t> HandGrasps::find(std::string_view name) const {
    const auto found = std::ranges::find(m_grasps, name, &Grasp::m_name);
    return found == m_grasps.end() ? std::nullopt
                                   : std::optional(static_cast<std::size_t>(std::distance(m_grasps.begin(), found)));
}

const std::array<std::size_t, TURNS>& HandGrasps::joints(Hand hand) const noexcept {
    return m_joints[static_cast<std::size_t>(hand)];
}

FingerTurns HandGrasps::held(std::size_t grasp, Hand hand, float share) const {
    const auto side = static_cast<std::size_t>(hand);
    FingerTurns turns{};
    for (std::size_t joint = 0; joint < TURNS; ++joint) {
        turns[joint] = slerp(m_grasps[grasp].m_open[side][joint], m_grasps[grasp].m_closed[side][joint], share);
    }
    return turns;
}

FingerTurns HandGrasps::around(
    const Grip& grip,
    const Transform& palm,
    std::span<const Vec3> joints,
    std::span<const FingerEnd> ends) const {
    const auto side = static_cast<std::size_t>(grip.m_hand);
    const Grasp& grasp = m_grasps[find(grip.m_grasp).value_or(0)];
    const Vec3 wrist = joints[m_wrists[side]];
    const float mirrored = grip.m_hand == Hand::LEFT ? 1.0f : -1.0f;
    FingerTurns turns = grasp.m_open[side];
    for (std::size_t finger = 0; finger < LimbGuard::FINGERS; ++finger) {
        const std::size_t first = finger * FINGER_JOINTS;
        const Vec3 tip{ends[finger].m_tip.x * mirrored, ends[finger].m_tip.y, ends[finger].m_tip.z};
        std::array<Vec3, FINGER_JOINTS> bones{};
        for (std::size_t joint = 0; joint < FINGER_JOINTS; ++joint) {
            const std::size_t at = m_joints[side][first + joint];
            bones[joint] = joint + 1 < FINGER_JOINTS ? joints[m_joints[side][first + joint + 1]] - joints[at] : tip;
        }
        const Vec3 base = joints[m_joints[side][first]] - wrist;
        const auto lastTouching = [&]() {
            std::size_t touches = FINGER_JOINTS;
            Transform bone{.translation = base};
            for (std::size_t joint = 0; joint < FINGER_JOINTS; ++joint) {
                bone.rotation = bone.rotation * turns[first + joint];
                const Vec3 along = rotate(bone.rotation, bones[joint]);
                const float radius = ends[finger].m_radius * THICKER[joint] - GIVES_WAY;
                for (int place = 1; place <= PLACES; ++place) {
                    const Vec3 point = bone.translation + along * (static_cast<float>(place) / PLACES);
                    const Vec3 onPalm = rotate(conjugate(palm.rotation), point - palm.translation);
                    if (grip.m_around.at(onPalm).m_distance < radius) {
                        touches = joint;
                    }
                }
                bone.translation = bone.translation + along;
            }
            return touches;
        };
        std::size_t free = 0;
        for (int step = 1; step <= STEPS && free < FINGER_JOINTS; ++step) {
            const FingerTurns before = turns;
            for (std::size_t joint = free; joint < FINGER_JOINTS; ++joint) {
                const std::size_t at = first + joint;
                turns[at] = slerp(
                    grasp.m_open[side][at],
                    grasp.m_closed[side][at],
                    static_cast<float>(step) / static_cast<float>(STEPS));
            }
            if (const std::size_t touches = lastTouching(); touches < FINGER_JOINTS && step > 1) {
                turns = before;
                free = std::max(free, touches) + 1;
            }
        }
    }
    return turns;
}

}  // namespace MakersDozen::Creator
