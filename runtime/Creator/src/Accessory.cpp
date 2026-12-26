#include "MakersDozen/Creator/Accessory.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Export/JointFit.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Model = AccessoryModel;

constexpr std::string_view TAG = "Creator";
constexpr std::array<std::string_view, 2> SIDE_NAMES{"left", "right"};
constexpr std::array<std::string_view, OPENING_COUNT> OPENINGS{"open", "openLeft", "openRight"};
constexpr float RADIANS = std::numbers::pi_v<float> / 180.0f;
/// How far outside of its usual place the search for what a pivot lies on starts, and how far outside of that for loose
/// clothes that hang further out, in metres.
constexpr float SEARCH = 0.030f;
static_assert(SEARCH < ClothLayers::NEAR);
constexpr int SEARCH_STEPS = 3;
/// How many layers with room between them are searched for at most.
constexpr int MOST_LAYERS = 3;
/// How deep what lies on hair sinks into it, in metres.
constexpr float SUNK = 0.003f;
/// How much of the hair to each side such a piece turns with, in metres.
constexpr float HAIR_REACH = 0.018f;
constexpr std::size_t SETTINGS = 7;
/// How often the lifts of the pivots are evened out, to and fro.
constexpr int EVENINGS = 16;
/// Lifts that differ by less than this are even, in metres.
constexpr float EVEN = 0.0002f;
/// Pivots closer together than this count as this far apart, in metres.
constexpr float CLOSEST = 0.001f;

/// The arrays of one model of a file, whose names start with `prefix`.
class ModelReader final {
public:
    ModelReader(const ArrayFile& file, std::string prefix) : m_file(file), m_prefix(std::move(prefix)) {
    }

    template <typename T>
    [[nodiscard]] std::span<const T> array(std::string_view name) const {
        return m_file.array<T>(m_prefix + std::string(name));
    }

    [[nodiscard]] bool has(std::string_view name) const {
        return m_file.has(m_prefix + std::string(name));
    }

    [[nodiscard]] float scale(std::string_view name) const {
        return m_file.scale(m_prefix + std::string(name));
    }

    /// The array `name` as vectors.
    [[nodiscard]] std::vector<Vec3> vectors(std::string_view name) const {
        const std::span<const std::int16_t> values = array<std::int16_t>(name);
        const float size = scale(name);
        std::vector<Vec3> read(values.size() / 3);
        for (std::size_t at = 0; at < read.size(); ++at) {
            read[at] =
                Vec3{
                    static_cast<float>(values[at * 3]),
                    static_cast<float>(values[at * 3 + 1]),
                    static_cast<float>(values[at * 3 + 2])} *
                size;
        }
        return read;
    }

    /// The array `name` as directions.
    [[nodiscard]] std::vector<Vec3> directions(std::string_view name) const {
        const std::span<const std::int8_t> values = array<std::int8_t>(name);
        std::vector<Vec3> read(values.size() / 3);
        for (std::size_t at = 0; at < read.size(); ++at) {
            read[at] = normalize(Vec3{
                static_cast<float>(values[at * 3]),
                static_cast<float>(values[at * 3 + 1]),
                static_cast<float>(values[at * 3 + 2])});
        }
        return read;
    }

private:
    const ArrayFile& m_file;
    std::string m_prefix;
};

bool readPivots(const ModelReader& reader, std::size_t groups, std::size_t joints, Model& model) {
    const std::vector<Vec3> places = reader.vectors("pivots");
    const std::vector<Vec3> ways = reader.directions("pivotWays");
    const std::span<const std::int16_t> heights = reader.array<std::int16_t>("pivotHeights");
    const std::span<const std::uint8_t> followed = reader.array<std::uint8_t>("pivotGroups");
    const std::span<const std::uint8_t> shares = reader.array<std::uint8_t>("pivotShares");
    const std::span<const std::uint8_t> carriers = reader.array<std::uint8_t>("pivotJoints");
    const std::span<const std::uint8_t> weights = reader.array<std::uint8_t>("pivotWeights");
    const std::span<const std::uint16_t> beside = reader.array<std::uint16_t>("pivotBeside");
    const auto fits = [&](std::span<const std::uint8_t> values) {
        return values.size() == places.size() * Model::FOLLOWED;
    };
    const auto below = [](std::size_t count) { return [count](std::uint8_t value) { return value < count; }; };
    if (places.empty() || ways.size() != places.size() || heights.size() != places.size() || !fits(followed) ||
        !fits(shares) || !fits(carriers) || !fits(weights) || !std::ranges::all_of(followed, below(groups)) ||
        !std::ranges::all_of(carriers, below(joints)) || beside.size() != places.size() * Model::BESIDE ||
        !std::ranges::all_of(beside, [&](std::uint16_t pivot) { return pivot < places.size(); })) {
        return false;
    }
    model.m_pivots.resize(places.size());
    for (std::size_t at = 0; at < places.size(); ++at) {
        Model::Pivot& pivot = model.m_pivots[at];
        pivot.m_place = places[at];
        pivot.m_way = ways[at];
        pivot.m_height = static_cast<float>(heights[at]) * reader.scale("pivotHeights");
        const auto take = [&](std::span<const std::uint8_t> from, std::array<std::uint8_t, Model::FOLLOWED>& to) {
            std::ranges::copy(from.subspan(at * Model::FOLLOWED, Model::FOLLOWED), to.begin());
        };
        take(followed, pivot.m_groups);
        take(shares, pivot.m_shares);
        take(carriers, pivot.m_joints);
        take(weights, pivot.m_weights);
        std::ranges::copy(beside.subspan(at * Model::BESIDE, Model::BESIDE), pivot.m_beside.begin());
    }
    for (const auto& [name, member] :
         {std::pair{"ups", &Model::Pivot::m_up},
          std::pair{"alongs", &Model::Pivot::m_along},
          std::pair{"grows", &Model::Pivot::m_grow}}) {
        const std::vector<Vec3> moves = reader.has(name) ? reader.vectors(name) : std::vector<Vec3>(places.size());
        if (moves.size() != places.size()) {
            return false;
        }
        for (std::size_t at = 0; at < places.size(); ++at) {
            model.m_pivots[at].*member = moves[at];
        }
    }
    return true;
}

bool readVertices(const ModelReader& reader, Model& model) {
    const std::vector<Vec3> offsets = reader.vectors("offsets");
    const std::vector<Vec3> normals = reader.directions("normals");
    const std::span<const std::uint16_t> pivots = reader.array<std::uint16_t>("pivotOf");
    const std::span<const std::int16_t> places = reader.array<std::int16_t>("places");
    const std::span<const std::uint8_t> materials = reader.array<std::uint8_t>("materials");
    if (normals.size() != offsets.size() || pivots.size() != offsets.size() || places.size() != offsets.size() * 2 ||
        materials.size() != offsets.size() ||
        !std::ranges::all_of(pivots, [&](std::uint16_t pivot) { return pivot < model.m_pivots.size(); }) ||
        !std::ranges::all_of(materials, [](std::uint8_t material) { return material < Model::MATERIALS; })) {
        return false;
    }
    const float size = reader.scale("places");
    model.m_vertices.resize(offsets.size());
    for (std::size_t at = 0; at < offsets.size(); ++at) {
        model.m_vertices[at] = {
            .m_pivot = pivots[at],
            .m_offset = offsets[at],
            .m_normal = normals[at],
            .m_place = {static_cast<float>(places[at * 2]) * size, static_cast<float>(places[at * 2 + 1]) * size},
            .m_material = materials[at]};
    }
    for (std::size_t level = 0; level < model.m_levels.size(); ++level) {
        const std::span<const std::uint16_t> corners = reader.array<std::uint16_t>(level == 0 ? "triangles" : "coarse");
        if (corners.empty() || corners.size() % 3 != 0 ||
            !std::ranges::all_of(corners, [&](std::uint16_t corner) { return corner < offsets.size(); })) {
            return false;
        }
        model.m_levels[level].assign(corners.begin(), corners.end());
    }
    return true;
}

bool readAnchors(const ModelReader& reader, std::size_t skinPoints, Model& model) {
    const std::span<const std::uint32_t> starts = reader.array<std::uint32_t>("groupStarts");
    const std::span<const std::uint16_t> anchors = reader.array<std::uint16_t>("anchors");
    model.m_anchorRests = reader.vectors("anchorRests");
    model.m_groupStarts.assign(starts.begin(), starts.end());
    model.m_anchors.assign(anchors.begin(), anchors.end());
    return starts.size() > 1 && starts.front() == 0 && starts.back() == anchors.size() &&
           std::ranges::adjacent_find(starts, std::ranges::greater_equal{}) == starts.end() &&
           model.m_anchorRests.size() == anchors.size() &&
           std::ranges::all_of(anchors, [&](std::uint16_t anchor) { return anchor < skinPoints; });
}

/// Reads what lets hands take the accessory off, if anything; returns `false` when that is incomplete.
bool readHandling(const ArrayFile& file, const std::string& prefix, Model& model) {
    const ModelReader reader(file, prefix);
    if (!reader.has("core")) {
        return true;
    }
    const std::span<const std::uint16_t> core = reader.array<std::uint16_t>("core");
    const std::span<const float> frame = reader.array<float>("coreFrame");
    std::optional<ItemHolds> holds = ItemHolds::read(file, prefix);
    if (core.size() != 1 || core.front() >= model.m_pivots.size() || frame.size() != 7 || !holds.has_value()) {
        return false;
    }
    if (reader.has("pivotFirmness")) {
        const std::span<const std::uint8_t> firmness = reader.array<std::uint8_t>("pivotFirmness");
        if (firmness.size() != model.m_pivots.size()) {
            return false;
        }
        for (std::size_t at = 0; at < firmness.size(); ++at) {
            model.m_pivots[at].m_firmness = static_cast<float>(firmness[at]) / 255.0f;
        }
    }
    AccessoryHandling& handling = model.m_handling.emplace();
    handling.m_core = core.front();
    handling.m_frame = {
        .translation = {frame[0], frame[1], frame[2]},
        .rotation = normalize(Quat{frame[3], frame[4], frame[5], frame[6]})};
    handling.m_holds = *std::move(holds);
    for (std::size_t opening = 0; opening < OPENING_COUNT; ++opening) {
        const std::string name(OPENINGS[opening]);
        if (!reader.has(name + "Points")) {
            continue;
        }
        AccessoryHandling::Opened& opened = handling.m_opened[opening];
        opened = {.m_positions = reader.vectors(name + "Points"), .m_normals = reader.directions(name + "Normals")};
        if (opened.m_positions.size() != model.m_vertices.size() ||
            opened.m_normals.size() != model.m_vertices.size()) {
            return false;
        }
    }
    return true;
}

/// Where `worn` puts `pivot` of the body it was modelled on.
Vec3 shifted(const Model::Pivot& pivot, const WornAccessory& worn) {
    return pivot.m_place + pivot.m_up * worn.m_up + pivot.m_along * worn.m_along + pivot.m_grow * worn.m_size;
}

/// The movements that `pivot` follows, blended, with `place` taken along.
Transform blended(const Model::Pivot& pivot, const Vec3& place, std::span<const Transform> groups) {
    Transform result{.rotation = {0.0f, 0.0f, 0.0f, 0.0f}, .scale = {}};
    for (std::size_t slot = 0; slot < Model::FOLLOWED; ++slot) {
        const float share = static_cast<float>(pivot.m_shares[slot]) / 255.0f;
        const Transform& group = groups[pivot.m_groups[slot]];
        const float side = dot(group.rotation, groups[pivot.m_groups[0]].rotation) < 0.0f ? -share : share;
        result.translation += transformPoint(group, place) * share;
        result.scale += group.scale * share;
        result.rotation.x += group.rotation.x * side;
        result.rotation.y += group.rotation.y * side;
        result.rotation.z += group.rotation.z * side;
        result.rotation.w += group.rotation.w * side;
    }
    result.rotation = normalize(result.rotation);
    return result;
}

/// Lays a pivot that is at `placed` and faces `way` on the hair of `ground`.
void layOnHair(Transform& placed, const Vec3& way, const AccessoryGround& ground) {
    const float over = ground.m_hair->over(placed.translation, ground.m_headMiddle) - SUNK;
    if (over > 0.0f) {
        const Vec3 outward = ground.m_hair->outward(placed.translation, way, ground.m_headMiddle, HAIR_REACH);
        placed.translation += normalize(placed.translation - ground.m_headMiddle) * over;
        placed.rotation = turnBetween(way, outward) * placed.rotation;
    }
}

}  // namespace

std::unique_ptr<Accessory> Accessory::create(const ArrayFile& file, std::size_t skinPoints, std::size_t joints) {
    std::unique_ptr<Accessory> read(new Accessory());
    const std::span<const float> settings = file.array<float>("settings");
    std::vector<std::string> names{""};
    for (const std::string_view side : SIDE_NAMES) {
        names.push_back(std::string(side) + "/");
        for (std::uint32_t finger = 1; finger <= FINGERS; ++finger) {
            names.push_back(std::string(side) + std::to_string(finger) + "/");
        }
    }
    for (const std::string& name : names) {
        if (!file.has(name + "pivots")) {
            continue;
        }
        const ModelReader reader(file, name);
        Model model;
        if (!readAnchors(reader, skinPoints, model) ||
            !readPivots(reader, model.m_groupStarts.size() - 1, joints, model) || !readVertices(reader, model) ||
            !readHandling(file, name, model)) {
            JUNK_LOG_ERROR(TAG, "createAccessoryFailed: reason=arrays, model=", name);
            return nullptr;
        }
        read->m_models.emplace(name, std::move(model));
    }
    if (read->m_models.empty() || settings.size() != SETTINGS) {
        JUNK_LOG_ERROR(TAG, "createAccessoryFailed: reason=incomplete");
        return nullptr;
    }
    if (settings[0] >= 0.0f) {
        read->m_clearance = settings[0];
    }
    read->m_lies = settings[1] > 0.0f;
    read->m_keepsSize = settings[2] > 0.0f;
    read->m_isOverHair = settings[3] > 0.0f;
    read->m_growth = settings[4];
    read->m_pressesHair = settings[5] > 0.0f;
    read->m_stiffness = std::max(settings[6], CLOSEST);
    return read;
}

std::vector<Accessory::Variant> Accessory::variantsOf(const WornAccessory& worn) const {
    std::vector<Variant> variants;
    const auto add = [&](const std::string& name, WornSide side) {
        if (const auto model = m_models.find(name); model != m_models.end()) {
            variants.push_back({.m_model = &model->second, .m_side = side});
        }
    };
    add("", worn.m_side);
    for (const WornSide side : {WornSide::LEFT, WornSide::RIGHT}) {
        if (worn.m_side == side || worn.m_side == WornSide::BOTH) {
            const std::string name(SIDE_NAMES[static_cast<std::size_t>(side)]);
            add(name + "/", side);
            add(name + std::to_string(worn.m_finger) + "/", side);
        }
    }
    return variants;
}

std::vector<Transform> Accessory::moved(const Model& model, const BodyShape& body) const {
    std::vector<Vec3> now(model.m_anchors.size());
    std::ranges::transform(
        model.m_anchors, now.begin(), [&](std::uint16_t anchor) { return body.m_surface.m_positions[anchor]; });
    std::vector<Transform> movements;
    for (std::size_t group = 0; group + 1 < model.m_groupStarts.size(); ++group) {
        const std::size_t first = model.m_groupStarts[group];
        const std::size_t count = model.m_groupStarts[group + 1] - first;
        movements.push_back(Export::fitMovement(
            std::span(model.m_anchorRests).subspan(first, count),
            std::span(now).subspan(first, count),
            Quat::identity(),
            !m_keepsSize));
    }
    return movements;
}

Accessory::Settling Accessory::settled(const Vec3& place, const Vec3& way, float height, const AccessoryGround& ground)
    const {
    const float least = m_lies ? std::max(height, *m_clearance) : *m_clearance;
    std::optional<Settling> result;
    float start = m_lies ? SEARCH : 0.0f;
    for (int layer = 0; layer < (m_lies ? MOST_LAYERS : 1); ++layer) {
        ClothLayers::Footing footing = ground.m_layers->footing(place + way * start, way);
        float lift = start;
        for (int step = 0; step < SEARCH_STEPS && footing.m_point.has_value() && (m_lies || footing.m_height < least);
             ++step) {
            lift += least - footing.m_height;
            const ClothLayers::Footing next = ground.m_layers->footing(place + way * lift, way);
            footing = next.m_point.has_value() ? next : footing;
        }
        if (!footing.m_point.has_value() || (result.has_value() && lift < result->m_lift + EVEN)) {
            break;
        }
        const bool isKnown = m_lies && *footing.m_point < ground.m_behind.size();
        result = {.m_lift = lift, .m_behind = isKnown ? ground.m_behind[*footing.m_point] : 0.0f};
        start = lift + SEARCH;
    }
    return result.value_or(Settling{});
}

void Accessory::even(const Model& model, std::span<Settling> settlings) const {
    const auto [lowest, highest] = std::ranges::minmax(settlings, {}, &Settling::m_lift);
    if (highest.m_lift - lowest.m_lift < EVEN) {
        return;
    }
    const std::size_t count = settlings.size();
    const float own = 1.0f / (m_stiffness * m_stiffness);
    std::vector<float> needed(count);
    std::ranges::transform(settlings, needed.begin(), &Settling::m_lift);
    std::vector<std::array<float, Model::BESIDE>> pulls(count);
    for (std::size_t at = 0; at < count; ++at) {
        const Model::Pivot& pivot = model.m_pivots[at];
        std::ranges::transform(pivot.m_beside, pulls[at].begin(), [&](std::uint16_t beside) {
            const Vec3 way = model.m_pivots[beside].m_place - pivot.m_place;
            return beside == at ? 0.0f : 1.0f / std::max(dot(way, way), CLOSEST * CLOSEST);
        });
    }
    for (int turn = 0; turn < EVENINGS * 2; ++turn) {
        for (std::size_t step = 0; step < count; ++step) {
            const std::size_t at = turn % 2 == 0 ? step : count - 1 - step;
            float sum = needed[at] * own;
            float all = own;
            for (std::size_t slot = 0; slot < Model::BESIDE; ++slot) {
                sum += settlings[model.m_pivots[at].m_beside[slot]].m_lift * pulls[at][slot];
                all += pulls[at][slot];
            }
            settlings[at].m_lift = std::max(needed[at], sum / all);
        }
    }
}

std::vector<FittedAccessory>
Accessory::fit(const WornAccessory& worn, const BodyShape& body, const AccessoryGround& ground) const {
    std::vector<FittedAccessory> fitted;
    for (const auto& [model, side] : variantsOf(worn)) {
        const std::vector<Transform> movements = moved(*model, body);
        std::vector<Transform> placed;
        std::vector<Settling> settlings(model->m_pivots.size());
        for (const Model::Pivot& pivot : model->m_pivots) {
            placed.push_back(blended(pivot, shifted(pivot, worn), movements));
        }
        const auto wayOf = [&](std::size_t at) { return rotate(placed[at].rotation, model->m_pivots[at].m_way); };
        if (m_isOverHair && ground.m_hair != nullptr) {
            for (std::size_t at = 0; at < placed.size(); ++at) {
                layOnHair(placed[at], wayOf(at), ground);
            }
        } else if (m_clearance.has_value() && ground.m_layers != nullptr) {
            for (std::size_t at = 0; at < placed.size(); ++at) {
                settlings[at] = settled(
                    placed[at].translation, wayOf(at), model->m_pivots[at].m_height * placed[at].scale.x, ground);
            }
            even(*model, settlings);
            const std::size_t core = model->m_handling.has_value() ? model->m_handling->m_core : 0;
            const Vec3 carried = wayOf(core) * settlings[core].m_lift;
            for (std::size_t at = 0; at < placed.size(); ++at) {
                const Vec3 own = wayOf(at) * settlings[at].m_lift;
                placed[at].translation += lerp(own, carried, model->m_pivots[at].m_firmness);
            }
        }
        for (std::size_t at = 0; at < placed.size(); ++at) {
            placed[at].scale = placed[at].scale * (1.0f + m_growth * worn.m_size);
            placed[at].rotation = placed[at].rotation * turnAbout(model->m_pivots[at].m_way, worn.m_turn * RADIANS);
        }
        FittedAccessory result{.m_worn = worn, .m_model = model};
        result.m_worn.m_side = side;
        if (model->m_handling.has_value()) {
            result.m_frame = compose(placed[model->m_handling->m_core], model->m_handling->m_frame);
        }
        for (const Model::Vertex& vertex : model->m_vertices) {
            const Transform& at = placed[vertex.m_pivot];
            result.m_positions.push_back(transformPoint(at, vertex.m_offset));
            result.m_normals.push_back(rotate(at.rotation, vertex.m_normal));
            result.m_behind.push_back(settlings[vertex.m_pivot].m_behind);
        }
        fitted.push_back(std::move(result));
    }
    return fitted;
}

}  // namespace MakersDozen::Creator
