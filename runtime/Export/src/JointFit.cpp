#include "MakersDozen/Export/JointFit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>

namespace MakersDozen::Export {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr int GROUPING_ROUNDS = 6;
constexpr int EIGEN_SWEEPS = 12;
/// How much the usual turn counts, as a share of what the points' own spread does.
constexpr double USUAL_SHARE = 0.02;
constexpr double NOTHING = 1.0e-18;
/// Shares smaller than this are left out.
constexpr float SMALLEST_SHARE = 0.002f;
/// How closely simplified influences are held to the greatest of those they replace, in metres.
constexpr float SIMPLIFIED_STIFFNESS = 0.002f;

using Matrix4 = std::array<std::array<double, 4>, 4>;

float squaredDistance(const Vec3& a, const Vec3& b) {
    const Vec3 way = a - b;
    return dot(way, way);
}

std::size_t closestTo(const Vec3& point, std::span<const Vec3> centres) {
    std::size_t closest = 0;
    for (std::size_t centre = 1; centre < centres.size(); ++centre) {
        if (squaredDistance(point, centres[centre]) < squaredDistance(point, centres[closest])) {
            closest = centre;
        }
    }
    return closest;
}

/// Places far from each other, each as far as can be from those before it.
std::vector<Vec3> spreadOut(std::span<const Vec3> points, std::size_t count) {
    std::vector<Vec3> chosen{points.front()};
    std::vector<float> away(points.size(), std::numeric_limits<float>::max());
    while (chosen.size() < std::min(count, points.size())) {
        for (std::size_t point = 0; point < points.size(); ++point) {
            away[point] = std::min(away[point], squaredDistance(points[point], chosen.back()));
        }
        const auto furthest = std::ranges::max_element(away);
        if (*furthest <= 0.0f) {
            break;
        }
        chosen.push_back(points[static_cast<std::size_t>(furthest - away.begin())]);
    }
    return chosen;
}

/// The eigenvector of the largest eigenvalue of the symmetric `matrix`, by Jacobi's rotations.
std::array<double, 4> mainDirection(Matrix4 matrix) {
    Matrix4 vectors{{{1.0, 0.0, 0.0, 0.0}, {0.0, 1.0, 0.0, 0.0}, {0.0, 0.0, 1.0, 0.0}, {0.0, 0.0, 0.0, 1.0}}};
    for (int sweep = 0; sweep < EIGEN_SWEEPS; ++sweep) {
        for (std::size_t p = 0; p < 3; ++p) {
            for (std::size_t q = p + 1; q < 4; ++q) {
                if (std::abs(matrix[p][q]) < NOTHING) {
                    continue;
                }
                const double theta = (matrix[q][q] - matrix[p][p]) / (2.0 * matrix[p][q]);
                const double tangent = (theta >= 0.0 ? 1.0 : -1.0) / (std::abs(theta) + std::sqrt(theta * theta + 1.0));
                const double cosine = 1.0 / std::sqrt(tangent * tangent + 1.0);
                const double sine = tangent * cosine;
                for (std::size_t k = 0; k < 4; ++k) {
                    const double first = matrix[k][p];
                    const double second = matrix[k][q];
                    matrix[k][p] = cosine * first - sine * second;
                    matrix[k][q] = sine * first + cosine * second;
                }
                for (std::size_t k = 0; k < 4; ++k) {
                    const double first = matrix[p][k];
                    const double second = matrix[q][k];
                    matrix[p][k] = cosine * first - sine * second;
                    matrix[q][k] = sine * first + cosine * second;
                    const double left = vectors[k][p];
                    const double right = vectors[k][q];
                    vectors[k][p] = cosine * left - sine * right;
                    vectors[k][q] = sine * left + cosine * right;
                }
            }
        }
    }
    std::size_t largest = 0;
    for (std::size_t at = 1; at < 4; ++at) {
        largest = matrix[at][at] > matrix[largest][largest] ? at : largest;
    }
    return {vectors[0][largest], vectors[1][largest], vectors[2][largest], vectors[3][largest]};
}

/// The turn that takes one side of the products `sums` (rows: at rest, columns: moved) closest to the other, after
/// Horn, "Closed-form solution of absolute orientation using unit quaternions".
Quat turnOf(const std::array<std::array<double, 3>, 3>& sums) {
    const double trace = sums[0][0] + sums[1][1] + sums[2][2];
    const std::array<double, 3> twist{sums[1][2] - sums[2][1], sums[2][0] - sums[0][2], sums[0][1] - sums[1][0]};
    Matrix4 matrix{};
    matrix[0][0] = trace;
    for (std::size_t row = 0; row < 3; ++row) {
        matrix[0][row + 1] = twist[row];
        matrix[row + 1][0] = twist[row];
        for (std::size_t column = 0; column < 3; ++column) {
            matrix[row + 1][column + 1] = sums[row][column] + sums[column][row] - (row == column ? trace : 0.0);
        }
    }
    const std::array<double, 4> found = mainDirection(matrix);
    return normalize(Quat{
        static_cast<float>(found[1]),
        static_cast<float>(found[2]),
        static_cast<float>(found[3]),
        static_cast<float>(found[0])});
}

Vec3 middleOf(std::span<const Vec3> points) {
    const Vec3 sum = std::accumulate(points.begin(), points.end(), Vec3{});
    return sum * (1.0f / static_cast<float>(points.size()));
}

std::array<double, 3> numbersOf(const Vec3& vector) {
    return {vector.x, vector.y, vector.z};
}

/// Shares of joints that are added up.
class Shares {
public:
    void add(std::uint16_t joint, float weight) {
        const auto known = std::ranges::find(m_shares, joint, &Share::m_joint);
        if (known != m_shares.end()) {
            known->m_weight += weight;
        } else if (weight > 0.0f) {
            m_shares.push_back({joint, weight});
        }
    }

    /// The greatest of them.
    [[nodiscard]] Influences greatest() {
        std::ranges::stable_sort(m_shares, std::ranges::greater{}, &Share::m_weight);
        Influences influences;
        for (std::size_t slot = 0; slot < std::min(m_shares.size(), MOST_INFLUENCES); ++slot) {
            influences.m_joints[slot] = m_shares[slot].m_joint;
            influences.m_weights[slot] = m_shares[slot].m_weight;
        }
        return ordered(influences);
    }

private:
    struct Share {
        std::uint16_t m_joint = 0;
        float m_weight = 0.0f;
    };

    std::vector<Share> m_shares;
};

/// Shares that solve a fit, and how much worse it gets without each of them.
struct FittedShares {
    std::vector<double> m_shares{};
    std::vector<double> m_worth{};
};

/// The least of w'Gw + s|w - u|² over the shares w that add up to 1, any of which may come out below 0. `goal` is G
/// with s on its diagonal, by rows of `width`, `pull` is su, and `used` are the rows that count.
FittedShares leastShares(
    std::span<const double> goal,
    std::size_t width,
    std::span<const double> pull,
    std::span<const std::size_t> used) {
    const std::size_t size = used.size() + 1;
    const std::size_t across = 2 * size + 1;
    std::vector<double> rows(size * across);
    const auto cell = [&](std::size_t row, std::size_t column) -> double& { return rows[row * across + column]; };
    for (std::size_t row = 0; row < used.size(); ++row) {
        for (std::size_t column = 0; column < used.size(); ++column) {
            cell(row, column) = goal[used[row] * width + used[column]];
        }
        cell(row, size - 1) = 1.0;
        cell(size - 1, row) = 1.0;
        cell(row, size) = pull[used[row]];
    }
    cell(size - 1, size) = 1.0;
    for (std::size_t row = 0; row < size; ++row) {
        cell(row, size + 1 + row) = 1.0;
    }
    for (std::size_t step = 0; step < size; ++step) {
        std::size_t pivot = step;
        for (std::size_t row = step + 1; row < size; ++row) {
            pivot = std::abs(cell(row, step)) > std::abs(cell(pivot, step)) ? row : pivot;
        }
        for (std::size_t column = step; column < across && pivot != step; ++column) {
            std::swap(cell(step, column), cell(pivot, column));
        }
        const double whole = cell(step, step);
        for (std::size_t column = step; column < across; ++column) {
            cell(step, column) /= whole;
        }
        for (std::size_t row = 0; row < size; ++row) {
            const double share = row == step ? 0.0 : cell(row, step);
            for (std::size_t column = step; column < across && share != 0.0; ++column) {
                cell(row, column) -= share * cell(step, column);
            }
        }
    }
    FittedShares found;
    for (std::size_t row = 0; row < used.size(); ++row) {
        const double share = cell(row, size);
        found.m_shares.push_back(share);
        found.m_worth.push_back(share * share / std::max(cell(row, size + 1 + row), NOTHING));
    }
    return found;
}

}  // namespace

std::vector<std::vector<std::uint32_t>> groupPoints(std::span<const Vec3> points, std::size_t count) {
    if (points.empty() || count == 0) {
        return {};
    }
    std::vector<Vec3> centres = spreadOut(points, count);
    std::vector<std::vector<std::uint32_t>> groups;
    for (int round = 0; round < GROUPING_ROUNDS; ++round) {
        groups.assign(centres.size(), {});
        for (std::size_t point = 0; point < points.size(); ++point) {
            groups[closestTo(points[point], centres)].push_back(static_cast<std::uint32_t>(point));
        }
        std::erase_if(groups, [](const std::vector<std::uint32_t>& group) { return group.empty(); });
        centres.clear();
        for (const std::vector<std::uint32_t>& group : groups) {
            Vec3 sum;
            for (const std::uint32_t point : group) {
                sum = sum + points[point];
            }
            centres.push_back(sum * (1.0f / static_cast<float>(group.size())));
        }
    }
    return groups;
}

Transform fitMovement(std::span<const Vec3> rest, std::span<const Vec3> moved, const Quat& usual, bool resizes) {
    const Vec3 restMiddle = middleOf(rest);
    const Vec3 movedMiddle = middleOf(moved);
    std::array<std::array<double, 3>, 3> sums{};
    double spread = 0.0;
    for (std::size_t point = 0; point < rest.size(); ++point) {
        const std::array<double, 3> from = numbersOf(rest[point] - restMiddle);
        const std::array<double, 3> to = numbersOf(moved[point] - movedMiddle);
        for (std::size_t row = 0; row < 3; ++row) {
            for (std::size_t column = 0; column < 3; ++column) {
                sums[row][column] += from[row] * to[column];
            }
            spread += from[row] * from[row];
        }
    }
    const double hold = std::max(spread * USUAL_SHARE, NOTHING);
    constexpr std::array<Vec3, 3> AXES{Vec3{1.0f, 0.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}, Vec3{0.0f, 0.0f, 1.0f}};
    for (std::size_t row = 0; row < 3; ++row) {
        const std::array<double, 3> to = numbersOf(rotate(usual, AXES[row]));
        for (std::size_t column = 0; column < 3; ++column) {
            sums[row][column] += hold * to[column];
        }
    }
    const Quat turn = turnOf(sums);
    float size = 1.0f;
    if (resizes && spread > NOTHING) {
        double along = 0.0;
        for (std::size_t point = 0; point < rest.size(); ++point) {
            along += dot(rotate(turn, rest[point] - restMiddle), moved[point] - movedMiddle);
        }
        size = static_cast<float>(along / spread);
    }
    return {
        .translation = movedMiddle - rotate(turn, restMiddle * size), .rotation = turn, .scale = {size, size, size}};
}

Influences ordered(const Influences& influences) {
    std::array<std::size_t, MOST_INFLUENCES> places{};
    std::iota(places.begin(), places.end(), std::size_t{0});
    std::ranges::stable_sort(
        places, [&](std::size_t a, std::size_t b) { return influences.m_weights[a] > influences.m_weights[b]; });
    const float greatest = influences.m_weights[places.front()];
    Influences sorted;
    if (greatest <= 0.0f) {
        sorted.m_joints.front() = influences.m_joints.front();
        sorted.m_weights.front() = 1.0f;
        return sorted;
    }
    float sum = 0.0f;
    for (std::size_t slot = 0; slot < places.size(); ++slot) {
        const float weight = influences.m_weights[places[slot]];
        if (weight >= SMALLEST_SHARE * greatest) {
            sorted.m_joints[slot] = influences.m_joints[places[slot]];
            sorted.m_weights[slot] = weight;
            sum += weight;
        }
    }
    for (float& weight : sorted.m_weights) {
        weight /= sum;
    }
    return sorted;
}

Influences mixed(const Influences& first, const Influences& second, float share) {
    Shares shares;
    for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
        shares.add(first.m_joints[slot], first.m_weights[slot] * (1.0f - share));
        shares.add(second.m_joints[slot], second.m_weights[slot] * share);
    }
    return shares.greatest();
}

Influences simplified(
    const Influences& influences,
    const Vec3& rest,
    const JointMoments& moments,
    std::span<const std::uint16_t> heirs,
    std::size_t most) {
    const Influences usual = handedOver(influences, heirs);
    const auto used =
        static_cast<std::size_t>(std::ranges::count_if(usual.m_weights, [](float weight) { return weight > 0.0f; }));
    bool isSame = used <= most;
    for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
        const std::uint16_t joint = influences.m_joints[slot];
        isSame = isSame && (influences.m_weights[slot] <= 0.0f || heirs[joint] == joint);
    }
    if (isSame) {
        return influences;
    }
    std::vector<Vec3> goals;
    for (std::size_t moment = 0; moment < moments.count(); ++moment) {
        goals.push_back(carried(influences, rest, moments, moment));
    }
    const std::span candidates = std::span(usual.m_joints).first(used);
    return solveInfluences(rest, goals, candidates, moments, usual, SIMPLIFIED_STIFFNESS, most);
}

Influences handedOver(const Influences& influences, std::span<const std::uint16_t> heirs) {
    Shares shares;
    for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
        shares.add(heirs[influences.m_joints[slot]], influences.m_weights[slot]);
    }
    return shares.greatest();
}

Vec3 carried(const Influences& influences, const Vec3& rest, const JointMoments& moments, std::size_t moment) {
    Vec3 place;
    for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
        if (influences.m_weights[slot] > 0.0f) {
            place = place +
                    transformPoint(moments.at(moment, influences.m_joints[slot]), rest) * influences.m_weights[slot];
        }
    }
    return place;
}

Influences solveInfluences(
    const Vec3& rest,
    std::span<const Vec3> goals,
    std::span<const std::uint16_t> candidates,
    const JointMoments& moments,
    const Influences& usual,
    float stiffness,
    std::size_t most) {
    const std::size_t width = candidates.size();
    std::vector<double> goal(width * width);
    std::vector<Vec3> missed(width);
    for (std::size_t moment = 0; moment < goals.size(); ++moment) {
        for (std::size_t at = 0; at < width; ++at) {
            missed[at] = transformPoint(moments.at(moment, candidates[at]), rest) - goals[moment];
        }
        for (std::size_t row = 0; row < width; ++row) {
            for (std::size_t column = row; column < width; ++column) {
                goal[row * width + column] += dot(missed[row], missed[column]);
            }
        }
    }
    const double hold = std::max(
        static_cast<double>(stiffness) * stiffness * static_cast<double>(std::max(goals.size(), std::size_t{1})),
        NOTHING);
    std::vector<double> pull(width);
    for (std::size_t row = 0; row < width; ++row) {
        for (std::size_t column = 0; column < row; ++column) {
            goal[row * width + column] = goal[column * width + row];
        }
        goal[row * width + row] += hold;
        for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
            pull[row] += usual.m_joints[slot] == candidates[row] ? hold * usual.m_weights[slot] : 0.0;
        }
    }
    std::vector<std::size_t> used(width);
    std::iota(used.begin(), used.end(), std::size_t{0});
    FittedShares fit;
    while (true) {
        fit = leastShares(goal, width, pull, used);
        const auto least = std::ranges::min_element(fit.m_shares);
        if (used.size() == 1 || (*least >= 0.0 && used.size() <= most)) {
            break;
        }
        const std::ptrdiff_t next =
            *least < 0.0 ? least - fit.m_shares.begin() : std::ranges::min_element(fit.m_worth) - fit.m_worth.begin();
        used.erase(used.begin() + next);
    }
    Influences found;
    for (std::size_t slot = 0; slot < used.size(); ++slot) {
        found.m_joints[slot] = candidates[used[slot]];
        found.m_weights[slot] = static_cast<float>(fit.m_shares[slot]);
    }
    return ordered(found);
}

}  // namespace MakersDozen::Export
