#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/Carrier.h"
#include "MakersDozen/Creator/HeldAccessory.h"
#include "MakersDozen/Creator/Item.h"
#include "MakersDozen/Creator/Motion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
/// Every how many frames is looked at.
constexpr int LOOKS_EVERY = 6;
/// The deepest that arms and items may press into a body, in metres.
constexpr float PRESSES = 0.05f;
/// How much further than in the frame before it a hand, an item or the hips may go in one frame, in metres.
constexpr float JUMPS = 0.035f;
/// How far from its shoulder an arm is looked at, in metres.
constexpr float BEYOND_SHOULDER = 0.16f;
/// How far the strap of a bag moves when it is loosened, at least, in metres.
constexpr float LOOSE = 0.01f;

[[nodiscard]] Transform undone(const Transform& of) {
    const Junk::Core::Quat back = conjugate(of.rotation);
    return {.translation = rotate(back, of.translation * -1.0f), .rotation = back};
}

/// The parts of a body that move past each other.
enum class Part : std::uint8_t { BODY, LEFT_ARM, RIGHT_ARM };

/// The skin of a body in a pose, which tells how deep a point is in one of its parts.
class PosedSkin {
public:
    explicit PosedSkin(const BodySpace& space) : m_space(space) {
        std::vector<Part> joints(space.jointCount(), Part::BODY);
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            const std::string_view name = space.jointName(joint);
            if (name.starts_with("upperarm01")) {
                joints[joint] = name.ends_with(".L") ? Part::LEFT_ARM : Part::RIGHT_ARM;
            } else if (space.jointParents()[joint] >= 0) {
                joints[joint] = joints[static_cast<std::size_t>(space.jointParents()[joint])];
            }
        }
        for (const JointInfluences& of : space.surface().influences()) {
            std::array<int, 3> shares{};
            for (std::size_t at = 0; at < JointInfluences::COUNT; ++at) {
                shares[static_cast<std::size_t>(joints[of.m_joints[at]])] += of.m_weights[at];
            }
            m_parts.push_back(static_cast<Part>(std::ranges::max_element(shares) - shares.begin()));
        }
    }

    void pose(const BodyShape& body, std::span<const Transform> joints) {
        const std::span<const JointInfluences> influences = m_space.surface().influences();
        m_places.assign(influences.size(), {});
        for (std::size_t at = 0; at < influences.size(); ++at) {
            for (std::size_t of = 0; of < JointInfluences::COUNT; ++of) {
                const float share = static_cast<float>(influences[at].m_weights[of]) / 255.0f;
                const std::size_t joint = influences[at].m_joints[of];
                if (share > 0.0f) {
                    m_places[at] +=
                        transformPoint(joints[joint], body.m_surface.m_positions[at] - body.m_joints[joint]) * share;
                }
            }
        }
        for (auto& cells : m_cells) {
            cells.assign(static_cast<std::size_t>(CELLS * CELLS), {});
        }
        const std::span<const std::uint32_t> corners = m_space.surface().corners();
        for (std::size_t at = 0; at < corners.size(); at += 3) {
            const std::array<Vec3, 3> ends{m_places[corners[at]], m_places[corners[at + 1]], m_places[corners[at + 2]]};
            const Part part = m_parts[corners[at]];
            const auto [left, right] = std::minmax({ends[0].x, ends[1].x, ends[2].x});
            const auto [low, high] = std::minmax({ends[0].y, ends[1].y, ends[2].y});
            for (int y = cell(low); y <= cell(high); ++y) {
                for (int x = cell(left); x <= cell(right); ++x) {
                    m_cells[static_cast<std::size_t>(part)][static_cast<std::size_t>(y * CELLS + x)].push_back(ends);
                }
            }
        }
    }

    /// How deep `point` is in `part`, in metres, or 0 when it is outside.
    [[nodiscard]] float depth(Part part, const Vec3& point) const {
        int before = 0;
        int behind = 0;
        for (const auto& [a, b, c] :
             m_cells[static_cast<std::size_t>(part)][static_cast<std::size_t>(cell(point.y) * CELLS + cell(point.x))]) {
            const auto side = [&](const Vec3& from, const Vec3& to) {
                return (to.x - from.x) * (point.y - from.y) - (to.y - from.y) * (point.x - from.x);
            };
            const float u = side(b, c);
            const float v = side(c, a);
            const float w = side(a, b);
            if ((u >= 0.0f && v >= 0.0f && w >= 0.0f) || (u < 0.0f && v < 0.0f && w < 0.0f)) {
                const float whole = u + v + w;
                const float z = (u * a.z + v * b.z + w * c.z) / whole;
                (z > point.z ? before : behind) += whole > 0.0f ? 1 : -1;
            }
        }
        if (before <= 0 || behind >= 0) {
            return 0.0f;
        }
        float nearest = 1.0f;
        for (std::size_t at = 0; at < m_places.size(); at += 5) {
            if (m_parts[at] == part) {
                nearest = std::min(nearest, length(m_places[at] - point));
            }
        }
        return nearest;
    }

    [[nodiscard]] std::span<const Vec3> places() const {
        return m_places;
    }
    [[nodiscard]] Part partOf(std::size_t vertex) const {
        return m_parts[vertex];
    }

private:
    static constexpr int CELLS = 128;
    static constexpr float CELL = 0.02f;

    [[nodiscard]] static int cell(float at) {
        return std::clamp(static_cast<int>(std::floor(at / CELL)) + CELLS / 2, 0, CELLS - 1);
    }

    const BodySpace& m_space;
    std::vector<Part> m_parts;
    std::vector<Vec3> m_places;
    std::array<std::vector<std::vector<std::array<Vec3, 3>>>, 3> m_cells{};
};

/// A move, the clip that follows it, and the item it is made with.
struct Tried {
    const char* m_move;
    const char* m_next;
    const char* m_item;
};

constexpr std::array<Tried, 19> MOVES{{
    {"swordDraw", "swordHold", "sword"},
    {"swordSwing", "swordHold", "sword"},
    {"swordSheathe", nullptr, "sword"},
    {"pistolDraw", "pistolCarry", "pistol"},
    {"pistolRaise", "pistolAim", "pistol"},
    {"pistolFire", "pistolAim", "pistol"},
    {"pistolLower", "pistolCarry", "pistol"},
    {"pistolHolster", nullptr, "pistol"},
    {"rifleTake", "rifleCarry", "rifle"},
    {"rifleRaise", "rifleAim", "rifle"},
    {"rifleFire", "rifleAim", "rifle"},
    {"rifleLower", "rifleCarry", "rifle"},
    {"rifleSling", nullptr, "rifle"},
    {"crateLift", "crateCarry", "crate"},
    {"crateDown", nullptr, "crate"},
    {"watchOff", nullptr, "watch"},
    {"watchOn", nullptr, "watch"},
    {"packOff", nullptr, "pack"},
    {"packOn", nullptr, "pack"},
}};

struct Person {
    const char* m_name;
    CharacterRecipe m_recipe;
};

std::ostream& operator<<(std::ostream& out, const Person& person) {
    return out << person.m_name;
}

class MoveClearanceTest : public ::testing::TestWithParam<Person> {
protected:
    void SetUp() override {
        ASSERT_TRUE(m_library->add(*ArrayFile::create(Testing::readData("items/moves.mdca"))));
        m_animator = Animator::create(m_space, *m_library);
        ASSERT_NE(m_animator, nullptr);
        ASSERT_NE(m_carrier, nullptr);
        const auto ankle = [&](const char* name) { return m_body.m_joints[joint(name)]; };
        m_animator->setBody(m_body, solesOf(m_body.m_surface.m_positions, {ankle("foot.L"), ankle("foot.R")}), {});
        m_carrier->setBody(m_body, {}, m_animator->fingerEnds());
        m_floor = std::ranges::min(m_body.m_surface.m_positions, {}, &Vec3::y).y;
        bring("sword", ItemPlace::wornAt(AttachPoint::LEFT_HIP));
        bring("pistol", ItemPlace::wornAt(AttachPoint::RIGHT_HIP));
        bring("rifle", ItemPlace::wornAt(AttachPoint::BACK));
        bring("crate", ItemPlace::standing({.translation = {0.0f, m_floor, 0.45f}}));
        wear(AccessoryKind::ROUND_WATCH, "watch");
        wear(AccessoryKind::BACKPACK, "pack");
        m_animator->play(m_library->findClip("idle").value(), true);
    }

    [[nodiscard]] std::size_t joint(const char* name) const {
        return m_space.findJoint(name).value();
    }

    struct Shape {
        std::string m_name;
        Carrier::ItemId m_id;
        std::vector<Vec3> m_places;
    };

    void bring(const char* name, const ItemPlace& place) {
        const std::unique_ptr<Item> item =
            Item::create(ArrayFile::create(Testing::readData("items/" + std::string(name) + ".mdca")));
        ASSERT_NE(item, nullptr);
        std::vector<Vec3> places;
        for (const Item::Vertex& vertex : item->vertices()) {
            places.push_back(vertex.m_position);
        }
        m_shapes.push_back({name, m_carrier->add(item->holds(), place, name), places});
        m_carrier->setOutline(m_shapes.back().m_id, places);
    }

    void wear(AccessoryKind kind, const char* name) {
        m_accessories.push_back(Accessory::create(
            *ArrayFile::create(Testing::readData("accessories/" + std::string(accessoryFile(kind)) + ".mdca")),
            m_space.surface().surfaceSize(),
            m_body.m_joints.size()));
        ASSERT_NE(m_accessories.back(), nullptr);
        const FittedAccessory fitted =
            m_accessories.back()->fit({.m_kind = kind, .m_side = WornSide::LEFT}, m_body, {}).front();
        std::vector<Transform> rest;
        for (const Vec3& place : m_body.m_joints) {
            rest.push_back({.translation = place});
        }
        const AttachPoint point = attachPointOf(fitted.m_worn);
        const Transform fromFrame =
            undone({.translation = fitted.m_frame.translation, .rotation = fitted.m_frame.rotation});
        ItemHolds holds = holdsOf(fitted);
        holds.setRest(point, compose(fromFrame, m_carrier->points().at(point, rest)));
        std::vector<Vec3> places;
        for (std::size_t vertex = 0; vertex < fitted.m_positions.size(); ++vertex) {
            const Vec3 place = transformPoint(fromFrame, fitted.m_positions[vertex]);
            const bool isStrap =
                std::ranges::any_of(fitted.m_model->m_handling->m_opened, [&](const AccessoryHandling::Opened& opened) {
                    return !opened.m_positions.empty() &&
                           length(opened.m_positions[vertex] * fitted.m_frame.scale.x - place) > LOOSE;
                });
            if (!isStrap) {
                places.push_back(place);
            }
        }
        const auto shared = std::make_shared<const ItemHolds>(std::move(holds));
        m_shapes.push_back({name, m_carrier->add(shared, ItemPlace::wornAt(point), name), places});
    }

    void step() {
        m_animator->setHands(m_carrier->advance(FRAME, {}), m_carrier->palms());
        m_animator->advance(FRAME);
        m_carrier->follow(*m_animator);
        for (const Junk::Animation::FiredEvent& fired : m_animator->player().firedEvents()) {
            m_carrier->act(fired.m_event->m_name, fired.m_event->m_payload);
        }
    }

    /// Where the move with `item` takes it up or sets it down.
    [[nodiscard]] Transform spotOf(std::string_view item) const {
        const Vec3 at = item == "crate"   ? Vec3{0.0f, 0.0f, 0.45f}
                        : item == "watch" ? Vec3{-0.340f, 0.800f, 0.300f}
                                          : Vec3{-0.200f, 0.580f, 0.430f};
        return {
            .translation = at * m_animator->legScale() + Vec3{0.0f, m_floor, 0.0f},
            .rotation = Junk::Core::Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, item == "pack" ? 3.14159f : 0.0f)};
    }

    /// How deep the arm from `shoulder` is in the body.
    [[nodiscard]] float armInBody(Part arm, const Vec3& shoulder) const {
        float deepest = 0.0f;
        for (std::size_t vertex = 0; vertex < m_skin.places().size(); vertex += 12) {
            const Vec3& place = m_skin.places()[vertex];
            if (m_skin.partOf(vertex) == arm && length(place - shoulder) > BEYOND_SHOULDER) {
                deepest = std::max(deepest, m_skin.depth(Part::BODY, place));
            }
        }
        return deepest;
    }

    [[nodiscard]] float itemIn(Part part, const Shape& item) const {
        const Transform now = m_carrier->at(item.m_id);
        float deepest = 0.0f;
        for (std::size_t vertex = 0; vertex < item.m_places.size(); vertex += 5) {
            deepest = std::max(deepest, m_skin.depth(part, transformPoint(now, item.m_places[vertex])));
        }
        return deepest;
    }

    const BodySpace& m_space = Testing::bodySpace();
    const BodyShape m_body = m_space.shape(GetParam().m_recipe);
    const std::unique_ptr<MotionLibrary> m_library = MotionLibrary::create(Testing::motionFile(), m_space);
    const std::unique_ptr<Carrier> m_carrier =
        Carrier::create(*ArrayFile::create(Testing::readData("holds.mdca")), m_space);
    std::unique_ptr<Animator> m_animator;
    std::vector<std::unique_ptr<Accessory>> m_accessories;
    std::vector<Shape> m_shapes;
    PosedSkin m_skin{m_space};
    float m_floor = 0.0f;
};

TEST_P(MoveClearanceTest, KeepsArmsAndItemsOutOfTheBody) {
    const std::array shoulders{joint("upperarm01.L"), joint("upperarm01.R")};
    for (const Tried& tried : MOVES) {
        const Shape& item = *std::ranges::find(m_shapes, tried.m_item, &Shape::m_name);
        const std::size_t clip = m_library->findClip(tried.m_move).value();
        m_carrier->setSpot(spotOf(tried.m_item));
        m_animator->playOver(clip, false, tried.m_next == nullptr ? std::nullopt : m_library->findClip(tried.m_next));
        const auto frames = static_cast<int>(m_library->duration(clip) / FRAME);
        for (int frame = 0; frame < frames; ++frame) {
            step();
            if (frame % LOOKS_EVERY != 0) {
                continue;
            }
            m_skin.pose(m_body, m_animator->globals());
            const auto told = [&] { return std::string(tried.m_move) + " at frame " + std::to_string(frame); };
            EXPECT_LT(armInBody(Part::LEFT_ARM, m_animator->globals()[shoulders[0]].translation), PRESSES) << told();
            EXPECT_LT(armInBody(Part::RIGHT_ARM, m_animator->globals()[shoulders[1]].translation), PRESSES) << told();
            if (m_carrier->placeOf(item.m_id).m_kind != ItemPlace::Kind::POINT) {
                EXPECT_LT(itemIn(Part::BODY, item), PRESSES) << told();
                EXPECT_LT(itemIn(Part::RIGHT_ARM, item), PRESSES) << told();
            }
        }
    }
}

TEST_P(MoveClearanceTest, MovesHandsHipsAndItemsWithoutJumps) {
    for (const Tried& tried : MOVES) {
        const Shape& item = *std::ranges::find(m_shapes, tried.m_item, &Shape::m_name);
        const std::size_t clip = m_library->findClip(tried.m_move).value();
        m_carrier->setSpot(spotOf(tried.m_item));
        m_animator->playOver(clip, false, tried.m_next == nullptr ? std::nullopt : m_library->findClip(tried.m_next));
        const auto places = [&] {
            const std::span<const Transform> globals = m_animator->globals();
            return std::array<Vec3, 4>{
                globals[joint("wrist.L")].translation,
                globals[joint("wrist.R")].translation,
                globals[0].translation,
                m_carrier->at(item.m_id).translation};
        };
        step();
        std::array<Vec3, 4> before = places();
        step();
        std::array<Vec3, 4> now = places();
        for (float time = 2.0f * FRAME; time < m_library->duration(clip); time += FRAME) {
            step();
            const std::array<Vec3, 4> next = places();
            for (std::size_t place = 0; place < next.size(); ++place) {
                ASSERT_LT(length(next[place] - now[place] * 2.0f + before[place]), JUMPS)
                    << tried.m_move << " at " << time << " s, place " << place;
            }
            before = now;
            now = next;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(
    People,
    MoveClearanceTest,
    ::testing::Values(
        Person{"average", {}},
        Person{"wide", {.m_gender = 1.0f, .m_heightCentimetres = 156.0f, .m_weight = 0.95f, .m_asian = 1.0f}},
        Person{"thin", {.m_ageYears = 82.0f, .m_heightCentimetres = 198.0f, .m_muscle = 0.1f, .m_weight = 0.1f}},
        Person{"muscular", {.m_heightCentimetres = 180.0f, .m_muscle = 1.0f, .m_weight = 0.8f, .m_african = 1.0f}},
        Person{"slim", {.m_gender = 1.0f, .m_heightCentimetres = 168.0f, .m_weight = 0.4f}}),
    [](const ::testing::TestParamInfo<Person>& person) { return std::string(person.param.m_name); });

}  // namespace
}  // namespace MakersDozen::Creator
