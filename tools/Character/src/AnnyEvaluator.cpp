#include "MakersDozen/Tools/Character/AnnyEvaluator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace MakersDozen::Tools::Character {

namespace {

constexpr std::size_t AXES = 3;
constexpr std::size_t MATRIX_SIZE = 9;
constexpr std::string_view RACE_GROUP = "race";
constexpr double EQUAL_THIRD = 1.0 / 3.0;
constexpr double DEFAULT_PHENOTYPE_VALUE = 0.5;
constexpr std::array<std::pair<std::string_view, double Phenotype::*>, 11> PHENOTYPE_FIELDS{{
    {"gender", &Phenotype::m_gender},
    {"age", &Phenotype::m_age},
    {"muscle", &Phenotype::m_muscle},
    {"weight", &Phenotype::m_weight},
    {"height", &Phenotype::m_height},
    {"proportions", &Phenotype::m_proportions},
    {"cupsize", &Phenotype::m_cupsize},
    {"firmness", &Phenotype::m_firmness},
    {"african", &Phenotype::m_african},
    {"asian", &Phenotype::m_asian},
    {"caucasian", &Phenotype::m_caucasian},
}};

using Common::Mat3d;
using Common::RigidTransform;
using Common::Vec3d;

/// Anny's linear interpolation coefficients of `value` over `anchors`: the two anchors around the value share it,
/// the value first clamped to the anchors' range unless `extrapolate` is set.
std::vector<double> interpolationCoefficients(double value, const std::vector<double>& anchors, bool extrapolate) {
    std::vector<double> weights(anchors.size(), 0.0);
    if (anchors.size() < 2) {
        return weights;
    }
    if (!extrapolate) {
        value = std::clamp(value, anchors.front(), anchors.back());
    }
    const auto lower = std::lower_bound(anchors.begin(), anchors.end(), value);
    const std::size_t index =
        std::clamp<std::size_t>(static_cast<std::size_t>(std::distance(anchors.begin(), lower)), 1, anchors.size() - 1);
    const double alpha = (value - anchors[index - 1]) / (anchors[index] - anchors[index - 1]);
    weights[index - 1] = 1.0 - alpha;
    weights[index] = alpha;
    return weights;
}

bool isSettable(const AnnyModel& model, std::string_view name) {
    return std::ranges::find(model.phenotypeLabels(), name) != model.phenotypeLabels().end();
}

double phenotypeValue(const AnnyModel& model, const Phenotype& phenotype, std::string_view name) {
    if (!isSettable(model, name)) {
        return DEFAULT_PHENOTYPE_VALUE;
    }
    for (const auto& [field, member] : PHENOTYPE_FIELDS) {
        if (field == name) {
            return phenotype.*member;
        }
    }
    return DEFAULT_PHENOTYPE_VALUE;
}

/// The weight of every variation, keyed by its name.
std::map<std::string, double, std::less<>> variationWeights(const AnnyModel& model, const Phenotype& phenotype) {
    std::map<std::string, double, std::less<>> weights;
    for (const auto& [group, variations] : model.variationGroups()) {
        if (group == RACE_GROUP) {
            double sum = 0.0;
            for (const std::string& race : variations) {
                sum += phenotypeValue(model, phenotype, race);
            }
            for (const std::string& race : variations) {
                const double weight = phenotypeValue(model, phenotype, race) / sum;
                weights[race] = std::isfinite(weight) ? weight : EQUAL_THIRD;
            }
            continue;
        }
        const auto anchors = model.anchors().find(group);
        if (anchors == model.anchors().end() || anchors->second.size() != variations.size()) {
            continue;
        }
        const std::vector<double> coefficients = interpolationCoefficients(
            phenotypeValue(model, phenotype, group), anchors->second, model.extrapolatesPhenotypes());
        for (std::size_t i = 0; i < variations.size(); ++i) {
            weights[variations[i]] = coefficients[i];
        }
    }
    return weights;
}

}  // namespace

std::vector<std::string> ignoredPhenotypes(const AnnyModel& model, const Phenotype& phenotype) {
    std::vector<std::string> ignored;
    for (const auto& [field, member] : PHENOTYPE_FIELDS) {
        if (phenotype.*member != DEFAULT_PHENOTYPE_VALUE && !isSettable(model, field)) {
            ignored.emplace_back(field);
        }
    }
    return ignored;
}

std::vector<double> phenotypeCoefficients(const AnnyModel& model, const Phenotype& phenotype) {
    const std::map<std::string, double, std::less<>> weights = variationWeights(model, phenotype);
    const std::vector<std::string>& order = model.variationOrder();
    std::vector<double> ordered(order.size(), 0.0);
    for (std::size_t i = 0; i < order.size(); ++i) {
        const auto found = weights.find(order[i]);
        ordered[i] = found == weights.end() ? 0.0 : found->second;
    }
    const std::size_t shapes = model.phenotypeShapeCount();
    const std::size_t basis = model.blendshapeCount();
    const std::span<const std::uint8_t> mask = model.phenotypeMask();
    const std::span<const float> projection = model.phenotypeProjection();
    std::vector<double> coefficients(basis, 0.0);
    for (std::size_t shape = 0; shape < shapes; ++shape) {
        double product = 1.0;
        for (std::size_t variation = 0; variation < order.size(); ++variation) {
            if (mask[shape * order.size() + variation] != 0) {
                product *= ordered[variation];
            }
        }
        if (product == 0.0) {
            continue;
        }
        for (std::size_t b = 0; b < basis; ++b) {
            coefficients[b] += product * static_cast<double>(projection[shape * basis + b]);
        }
    }
    return coefficients;
}

RestBody evaluateRestBody(const AnnyModel& model, const Phenotype& phenotype) {
    const std::vector<double> coefficients = phenotypeCoefficients(model, phenotype);
    const std::size_t vertices = model.vertexCount();
    const std::size_t bones = model.boneCount();

    std::vector<double> positions(model.templateVertices().begin(), model.templateVertices().end());
    std::vector<double> heads(model.templateBoneHeads().begin(), model.templateBoneHeads().end());
    std::vector<double> orientations(model.boneTemplateOrientations().begin(), model.boneTemplateOrientations().end());
    for (std::size_t b = 0; b < coefficients.size(); ++b) {
        const double c = coefficients[b];
        if (c == 0.0) {
            continue;
        }
        const std::span<const float> vertexOffsets = model.vertexBlendshape(b);
        for (std::size_t i = 0; i < vertices * AXES; ++i) {
            positions[i] += c * static_cast<double>(vertexOffsets[i]);
        }
        const std::span<const float> headOffsets = model.boneHeadBlendshape(b);
        for (std::size_t i = 0; i < bones * AXES; ++i) {
            heads[i] += c * static_cast<double>(headOffsets[i]);
        }
        const std::span<const float> orientationOffsets = model.boneOrientationBlendshape(b);
        for (std::size_t i = 0; i < bones * MATRIX_SIZE; ++i) {
            orientations[i] += c * static_cast<double>(orientationOffsets[i]);
        }
    }

    RestBody body;
    body.m_vertices.resize(vertices);
    for (std::size_t v = 0; v < vertices; ++v) {
        body.m_vertices[v] = Vec3d{positions[v * AXES], positions[v * AXES + 1], positions[v * AXES + 2]};
    }
    body.m_bonePoses.resize(bones);
    for (std::size_t bone = 0; bone < bones; ++bone) {
        Mat3d blended;
        for (std::size_t row = 0; row < AXES; ++row) {
            for (std::size_t column = 0; column < AXES; ++column) {
                blended.m[row][column] = orientations[bone * MATRIX_SIZE + row * AXES + column];
            }
        }
        const bool identity = bone == 0 && model.rootIdentityOrientation();
        body.m_bonePoses[bone] = RigidTransform{
            identity ? Mat3d{} : Common::nearestRotation(blended),
            Vec3d{heads[bone * AXES], heads[bone * AXES + 1], heads[bone * AXES + 2]}};
    }
    return body;
}

}  // namespace MakersDozen::Tools::Character
