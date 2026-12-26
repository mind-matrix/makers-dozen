#include "MakersDozen/Export/DetailLevels.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

#include "MakersDozen/Export/MeshLayers.h"

namespace MakersDozen::Export {

namespace {

/// How far the surface may stray in the first try, in metres, and what it is multiplied by where the triangles are
/// nowhere near.
constexpr float FIRST_STRAY = 0.002f;
constexpr float LARGE_STEP = 4.0f;
constexpr std::size_t MOST_TRIES = 6;
/// The share of the triangles a level may have that it has at least, unless there are not enough tries.
constexpr float ENOUGH = 0.88f;
/// How far under its cover a mesh stays, as a share of how far both have strayed, and the least and the most of it in
/// metres; how far it is moved for that at most, in the same way; and how far from the cover it is looked for at least.
constexpr float GAP_OF_STRAY = 0.4f;
constexpr float LEAST_GAP = 0.002f;
constexpr float MOST_GAP = 0.008f;
constexpr float REACH_OF_STRAY = 2.0f;
constexpr float LEAST_REACH = 0.04f;
/// How many points get their joints at a time.
constexpr std::size_t POINTS_PER_STEP = 1500;
/// How far under its cover, in metres, a mesh that is left out there may be.
constexpr float HIDDEN_REACH = 0.1f;
/// How far surfaces must have strayed for one to come out of its cover, in metres.
constexpr float LEAST_TUCKED = 0.004f;
/// The shares of the work on a level that are leaving out triangles and finding joints.
constexpr float SIMPLIFYING = 0.5f;
constexpr float FITTING = 0.25f;

std::size_t trianglesOf(const std::vector<Mesh>& meshes) {
    return std::accumulate(meshes.begin(), meshes.end(), std::size_t{0}, [](std::size_t sum, const Mesh& mesh) {
        return sum + mesh.m_triangles.size() / 3;
    });
}

/// How layers lie on each other once their surfaces have strayed by `stray` metres.
Tuck tuckAfter(float stray) {
    const float gap = std::clamp(GAP_OF_STRAY * stray, LEAST_GAP, MOST_GAP);
    const float most = gap + REACH_OF_STRAY * stray;
    return {.m_gap = gap, .m_reach = std::max(most, LEAST_REACH), .m_most = most};
}

}  // namespace

DetailLevels::DetailLevels(
    std::vector<LevelPlan> plans,
    JointMoments moments,
    std::vector<Focus> foci,
    std::vector<Covering> coverings) :
        m_plans(std::move(plans)),
        m_moments(std::move(moments)),
        m_foci(std::move(foci)),
        m_coverings(std::move(coverings)) {
    for (LevelPlan& plan : m_plans) {
        if (plan.m_heirs.empty()) {
            plan.m_heirs.resize(m_moments.m_joints);
            std::iota(plan.m_heirs.begin(), plan.m_heirs.end(), std::uint16_t{0});
        }
    }
}

void DetailLevels::begin() {
    LevelPlan& plan = m_plans[m_levels.size()];
    const std::size_t ready = trianglesOf(plan.m_ready);
    m_room = plan.m_triangles - std::min(ready, plan.m_triangles);
    const std::size_t sources = trianglesOf(plan.m_sources);
    if (sources <= m_room) {
        Try whole{.m_triangles = sources};
        std::ranges::transform(
            plan.m_sources, std::back_inserter(whole.m_left), [](const Mesh& mesh) { return mesh.m_triangles; });
        m_tries.push_back(std::move(whole));
        return;
    }
    for (const Mesh& mesh : plan.m_sources) {
        m_simplifiers.emplace_back(mesh, m_moments, m_foci);
    }
    m_tries.push_back({.m_stray = FIRST_STRAY});
}

std::optional<float> DetailLevels::nextStray() const {
    const Try& last = m_tries.back();
    const auto isWithin = [&](const Try& one) { return one.m_triangles <= m_room; };
    const bool isGood = isWithin(last) && static_cast<float>(last.m_triangles) >= ENOUGH * static_cast<float>(m_room);
    if (last.m_stray == 0.0f || isGood || (m_tries.size() >= MOST_TRIES && isWithin(last))) {
        return std::nullopt;
    }
    const Try* tooMany = nullptr;
    const Try* tooFew = nullptr;
    for (const Try& one : m_tries) {
        if (!isWithin(one) && (tooMany == nullptr || one.m_stray > tooMany->m_stray)) {
            tooMany = &one;
        }
        if (isWithin(one) && (tooFew == nullptr || one.m_stray < tooFew->m_stray)) {
            tooFew = &one;
        }
    }
    if (tooMany == nullptr) {
        return last.m_stray / LARGE_STEP;
    }
    if (tooFew == nullptr) {
        return last.m_stray * LARGE_STEP;
    }
    if (m_tries.size() >= MOST_TRIES) {
        return tooFew->m_stray;
    }
    const auto depth = [](const Try& one) { return std::log(static_cast<float>(one.m_triangles + 1)); };
    const float goal = std::log(static_cast<float>(m_room) * 0.5f * (1.0f + ENOUGH) + 1.0f);
    const float share = std::clamp((depth(*tooMany) - goal) / (depth(*tooMany) - depth(*tooFew)), 0.1f, 0.9f);
    return tooMany->m_stray * std::pow(tooFew->m_stray / tooMany->m_stray, share);
}

void DetailLevels::simplify() {
    LevelPlan& plan = m_plans[m_levels.size()];
    const std::vector<std::vector<std::uint32_t>>& left = m_tries.back().m_left;
    for (std::size_t mesh = 0; mesh < plan.m_sources.size(); ++mesh) {
        if (!left[mesh].empty()) {
            m_simple.push_back(meshWith(plan.m_sources[mesh], left[mesh]));
            mendNormals(m_simple.back());
        }
    }
    m_simplifiers.clear();
    if (m_levels.size() + 1 < m_plans.size()) {
        std::vector<Mesh>& next = m_plans[m_levels.size() + 1].m_sources;
        next.insert(next.begin(), m_simple.begin(), m_simple.end());
    }
    m_stray = m_tries.back().m_stray;
    m_isSimple = true;
    if (m_stray >= LEAST_TUCKED) {
        leaveOut(plan.m_sources);
        for (const Covering& covering : m_coverings) {
            tuck(covering, plan.m_sources);
        }
    }
    plan.m_sources.clear();
    std::ranges::move(plan.m_ready, std::back_inserter(m_simple));
    plan.m_ready.clear();
}

void DetailLevels::leaveOut(std::span<const Mesh> before) {
    for (Mesh& mesh : m_simple) {
        std::vector<bool> hidden(mesh.m_points.size(), false);
        for (const Covering& covering : m_coverings) {
            const auto over = std::ranges::find(before, covering.m_over, &Mesh::m_name);
            if (covering.m_leavesOut && covering.m_under == mesh.m_name && over != before.end()) {
                const std::vector<bool> covered = coveredBy(mesh, *over, HIDDEN_REACH);
                for (std::size_t point = 0; point < hidden.size(); ++point) {
                    hidden[point] = hidden[point] || covered[point];
                }
            }
        }
        std::vector<std::uint32_t> shown;
        for (std::size_t corner = 0; corner < mesh.m_triangles.size(); corner += 3) {
            const std::span<const std::uint32_t> triangle = std::span(mesh.m_triangles).subspan(corner, 3);
            if (!std::ranges::all_of(
                    triangle, [&](std::uint32_t vertex) { return hidden[mesh.m_vertices[vertex].m_point]; })) {
                shown.insert(shown.end(), triangle.begin(), triangle.end());
            }
        }
        if (shown.size() < mesh.m_triangles.size()) {
            mesh = meshWith(mesh, shown);
        }
    }
}

void DetailLevels::tuck(const Covering& covering, std::span<const Mesh> before) {
    const auto over = std::ranges::find(m_simple, covering.m_over, &Mesh::m_name);
    const auto under = std::ranges::find(m_simple, covering.m_under, &Mesh::m_name);
    if (over == m_simple.end() || under == m_simple.end()) {
        return;
    }
    const Tuck tuck = tuckAfter(m_stray);
    const Mesh& whole = *std::ranges::find(before, covering.m_over, &Mesh::m_name);
    Layer layer{
        .m_over = static_cast<std::size_t>(over - m_simple.begin()),
        .m_under = static_cast<std::size_t>(under - m_simple.begin()),
        .m_covered = CoveredLayer(*under, coveredBy(*under, whole, tuck.m_reach), tuck)};
    layer.m_covered.tuck(*under, *over);
    m_layers.push_back(std::move(layer));
}

bool DetailLevels::fitJoints() {
    const LevelPlan& plan = m_plans[m_levels.size()];
    for (std::size_t left = POINTS_PER_STEP; left > 0 && m_mesh < m_simple.size(); --left) {
        Mesh& mesh = m_simple[m_mesh];
        if (m_point == mesh.m_points.size()) {
            ++m_mesh;
            m_point = 0;
            continue;
        }
        Influences& influences = mesh.m_influences[m_point];
        influences = simplified(influences, mesh.m_points[m_point], m_moments, plan.m_heirs, plan.m_mostJoints);
        ++m_point;
    }
    return m_mesh < m_simple.size();
}

bool DetailLevels::keepCovered() {
    const std::size_t moments = m_moments.count();
    if (m_tucks >= m_layers.size() * moments) {
        return false;
    }
    const Layer& layer = m_layers[m_tucks / moments];
    layer.m_covered.keep(m_simple[layer.m_under], m_simple[layer.m_over], m_moments, m_tucks % moments);
    ++m_tucks;
    return true;
}

bool DetailLevels::step() {
    if (m_levels.size() == m_plans.size()) {
        return false;
    }
    if (m_tries.empty()) {
        begin();
        return true;
    }
    if (m_isSimple) {
        if (fitJoints() || keepCovered()) {
            return true;
        }
        m_levels.push_back({.m_meshes = std::exchange(m_simple, {})});
        m_tries.clear();
        m_isSimple = false;
        m_mesh = 0;
        m_point = 0;
        m_layers.clear();
        m_tucks = 0;
        return m_levels.size() < m_plans.size();
    }
    Try& current = m_tries.back();
    if (current.m_left.size() < m_simplifiers.size()) {
        current.m_left.push_back(m_simplifiers[current.m_left.size()].triangles(current.m_stray));
        current.m_triangles += current.m_left.back().size() / 3;
        return true;
    }
    if (const std::optional<float> stray = nextStray(); stray.has_value()) {
        m_tries.push_back({.m_stray = *stray});
        return true;
    }
    simplify();
    return true;
}

float DetailLevels::progress() const noexcept {
    if (m_plans.empty()) {
        return 1.0f;
    }
    const auto shareOf = [](std::size_t done, std::size_t all) {
        return std::min(static_cast<float>(done) / static_cast<float>(std::max<std::size_t>(all, 1)), 1.0f);
    };
    float level = SIMPLIFYING * shareOf(m_tries.size(), MOST_TRIES + 1);
    if (m_isSimple) {
        level = SIMPLIFYING + FITTING * shareOf(m_mesh, m_simple.size()) +
                (1.0f - SIMPLIFYING - FITTING) * shareOf(m_tucks, m_layers.size() * m_moments.count());
    }
    return (static_cast<float>(m_levels.size()) + level) / static_cast<float>(m_plans.size());
}

std::vector<Level> DetailLevels::levels() {
    return std::move(m_levels);
}

}  // namespace MakersDozen::Export
