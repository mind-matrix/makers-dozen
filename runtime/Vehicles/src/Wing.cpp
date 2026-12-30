#include "Wing.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float STEP = 0.01f;
/// How thick a trailing edge is, against the chord.
constexpr float EDGE = 0.0016f;

}  // namespace

Wing::Wing(std::vector<WingCut> cuts, float camber) : m_cuts(std::move(cuts)), m_camber(camber) {
    m_shares.push_back(0.0f);
    for (std::size_t index = 1; index < m_cuts.size(); ++index) {
        Vec3 way = m_cuts[index].m_front - m_cuts[index - 1].m_front;
        way.z = 0.0f;
        m_shares.push_back(m_shares.back() + std::max(length(way), 1.0e-4f));
    }
    const float whole = m_shares.back();
    for (float& share : m_shares) {
        share /= whole;
    }
    const auto upBetween = [&](std::size_t from, std::size_t to) {
        Vec3 way = m_cuts[to].m_front - m_cuts[from].m_front;
        way.z = 0.0f;
        return normalize(cross(AHEAD, way));
    };
    for (std::size_t index = 0; index < m_cuts.size(); ++index) {
        const Vec3 before = upBetween(index == 0 ? 0 : index - 1, index == 0 ? 1 : index);
        const Vec3 after = index + 1 < m_cuts.size() ? upBetween(index, index + 1) : before;
        m_ups.push_back(normalize(before + after));
    }
}

float Wing::halfThick(float chord, float thick) {
    const float x = std::clamp(chord, 0.0f, 1.0f);
    const float shape = 0.2969f * std::sqrt(x) + x * (-0.1260f + x * (-0.3516f + x * (0.2843f - 0.1036f * x)));
    return std::max(5.0f * thick * shape, 0.0f) + EDGE * x;
}

Wing::Station Wing::stationAt(float along) const {
    const float clamped = std::clamp(along, 0.0f, 1.0f);
    std::size_t index = 0;
    while (index + 2 < m_cuts.size() && m_shares[index + 1] < clamped) {
        ++index;
    }
    const float share =
        std::clamp((clamped - m_shares[index]) / std::max(m_shares[index + 1] - m_shares[index], 1.0e-6f), 0.0f, 1.0f);
    const WingCut& from = m_cuts[index];
    const WingCut& to = m_cuts[index + 1];
    const auto mixed = [&](float first, float second) { return first + (second - first) * share; };
    Station station;
    station.m_cut = {
        .m_front = from.m_front + (to.m_front - from.m_front) * share,
        .m_chord = mixed(from.m_chord, to.m_chord),
        .m_thick = mixed(from.m_thick, to.m_thick),
        .m_twist = mixed(from.m_twist, to.m_twist)};
    const Vec3 up = normalize(m_ups[index] + (m_ups[index + 1] - m_ups[index]) * share);
    const float cosine = std::cos(station.m_cut.m_twist);
    const float sine = std::sin(station.m_cut.m_twist);
    station.m_ahead = AHEAD * cosine + up * sine;
    station.m_up = up * cosine - AHEAD * sine;
    return station;
}

Vec3 Wing::middleAt(float along, float chord) const {
    const Station station = stationAt(along);
    const float rise = 4.0f * m_camber * chord * (1.0f - chord);
    return station.m_cut.m_front - station.m_ahead * (chord * station.m_cut.m_chord) +
           station.m_up * (rise * station.m_cut.m_chord);
}

Vec3 Wing::at(float along, float chord, bool isUpper) const {
    const Station station = stationAt(along);
    const float thick = halfThick(chord, station.m_cut.m_thick) * station.m_cut.m_chord;
    return middleAt(along, chord) + station.m_up * (isUpper ? thick : -thick);
}

float Wing::shareAside(float aside) const {
    for (std::size_t index = 0; index + 1 < m_cuts.size(); ++index) {
        const float from = m_cuts[index].m_front.x;
        const float to = m_cuts[index + 1].m_front.x;
        if (aside <= to || index + 2 == m_cuts.size()) {
            const float share = std::clamp((aside - from) / std::max(to - from, 1.0e-5f), 0.0f, 1.0f);
            return m_shares[index] + (m_shares[index + 1] - m_shares[index]) * share;
        }
    }
    return 1.0f;
}

float Wing::shareOf(std::size_t cut) const {
    return m_shares[std::min(cut, m_shares.size() - 1)];
}

float Wing::chordAt(float along) const {
    return stationAt(along).m_cut.m_chord;
}

Vec3 Wing::upAt(float along) const {
    return stationAt(along).m_up;
}

float Wing::area() const {
    float area = 0.0f;
    for (std::size_t index = 0; index + 1 < m_cuts.size(); ++index) {
        Vec3 way = m_cuts[index + 1].m_front - m_cuts[index].m_front;
        way.z = 0.0f;
        area += 0.5f * (m_cuts[index].m_chord + m_cuts[index + 1].m_chord) * length(way);
    }
    return area;
}

void Wing::addTo(MeshDraft& draft, const WingPiece& piece) const {
    std::vector<float> spans = evenly(piece.m_first, piece.m_last, piece.m_along);
    for (const float share : m_shares) {
        if (share > piece.m_first + 1.0e-3f && share < piece.m_last - 1.0e-3f) {
            const auto near = std::ranges::min_element(spans, {}, [&](float span) { return std::abs(span - share); });
            if (near != spans.begin() && near + 1 != spans.end() &&
                std::abs(*near - share) < 0.35f * (spans[1] - spans[0])) {
                *near = share;
            } else {
                spans.insert(std::ranges::upper_bound(spans, share), share);
            }
        }
    }
    const bool isWhole = piece.m_front <= 0.0f;
    std::vector<float> chords;
    for (const float share : evenly(0.0f, 1.0f, piece.m_around)) {
        const float eased = isWhole ? 1.0f - std::cos(0.5f * std::numbers::pi_v<float> * share) : share;
        chords.push_back(piece.m_front + (piece.m_rear - piece.m_front) * eased);
    }
    const auto faceAt = [&](float along, float chord, bool isUpper) {
        const float before = std::max(along - STEP, 0.0f);
        const float beyond = std::min(along + STEP, 1.0f);
        const float fore = std::max(chord - 0.5f * STEP * (chord < 0.05f ? 0.2f : 1.0f), 0.0f);
        const float aft = std::min(chord + 0.5f * STEP * (chord < 0.05f ? 0.2f : 1.0f), 1.0f);
        const Vec3 span = at(beyond, chord, isUpper) - at(before, chord, isUpper);
        const Vec3 ahead = at(along, fore, isUpper) - at(along, aft, isUpper);
        const Vec3 facing = cross(ahead, span) * (isUpper ? 1.0f : -1.0f);
        const float size = length(facing);
        SheetPoint point{at(along, chord, isUpper), size > 1.0e-12f ? facing / size : upAt(along)};
        if (isWhole && chord <= 0.0f) {
            const Station station = stationAt(along);
            const Vec3 edge = normalize(span);
            point.m_normal = normalize(station.m_ahead - edge * dot(station.m_ahead, edge));
        }
        point.m_position += point.m_normal * piece.m_proud;
        point.m_place = {chord * chordAt(along), point.m_position.x + point.m_position.y};
        return point;
    };
    for (const bool isUpper : {true, false}) {
        draft.add(
            Sheet{spans, chords, [&](float along, float chord) { return faceAt(along, chord, isUpper); }},
            isUpper ? piece.m_upper : piece.m_lower);
    }
    if (!isWhole) {
        const auto nose = [&](float along, float share) {
            const Station station = stationAt(along);
            const Vec3 upper = at(along, piece.m_front, true);
            const Vec3 lower = at(along, piece.m_front, false);
            const float half = 0.5f * length(upper - lower);
            const float angle = std::numbers::pi_v<float> * (0.5f - share);
            const Vec3 way = station.m_ahead * std::cos(angle) + station.m_up * std::sin(angle);
            SheetPoint point{(upper + lower) * 0.5f + way * half, way};
            point.m_place = {piece.m_front * chordAt(along), point.m_position.x + point.m_position.y};
            return point;
        };
        draft.add(Sheet{spans, evenly(0.0f, 1.0f, std::max<std::size_t>(piece.m_around / 2, 2)), nose}, piece.m_upper);
    }
    if (piece.m_rear < 1.0f) {
        std::vector<Vec3> upper;
        std::vector<Vec3> lower;
        for (const float along : spans) {
            upper.push_back(at(along, piece.m_rear, true));
            lower.push_back(at(along, piece.m_rear, false));
        }
        draft.addStrip(upper, lower, -AHEAD, piece.m_upper, 0.45f);
    }
    for (const bool isLast : {false, true}) {
        if (!(isLast ? piece.m_closesLast : piece.m_closesFirst)) {
            continue;
        }
        const float along = isLast ? piece.m_last : piece.m_first;
        std::vector<Vec3> upper;
        std::vector<Vec3> lower;
        for (const float chord : chords) {
            upper.push_back(at(along, chord, true));
            lower.push_back(at(along, chord, false));
        }
        const Vec3 out = middleAt(std::min(along + STEP, 1.0f), 0.5f) - middleAt(std::max(along - STEP, 0.0f), 0.5f);
        draft.addStrip(upper, lower, normalize(out) * (isLast ? 1.0f : -1.0f), piece.m_upper);
    }
}

}  // namespace MakersDozen::Vehicles
