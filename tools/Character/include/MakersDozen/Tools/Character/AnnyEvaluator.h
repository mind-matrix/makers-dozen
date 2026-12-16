#pragma once

#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Character {

/// Anny's phenotype parameters. Each is nominally in [0, 1], with 0.5 the default; Anny clamps values outside its
/// anchors unless the model extrapolates. The three race values are weights, normalized to sum to one (equal thirds
/// when all are zero). A model holds every parameter it does not list in `AnnyModel::phenotypeLabels()` at 0.5.
struct Phenotype {
    double m_gender = 0.5;
    double m_age = 0.5;
    double m_muscle = 0.5;
    double m_weight = 0.5;
    double m_height = 0.5;
    double m_proportions = 0.5;
    double m_cupsize = 0.5;
    double m_firmness = 0.5;
    double m_african = 0.5;
    double m_asian = 0.5;
    double m_caucasian = 0.5;
};

/// A body evaluated in its rest pose, in Anny's coordinates.
struct RestBody {
    /// One position per model vertex.
    std::vector<Common::Vec3d> m_vertices;
    /// Each bone's world rest transform: its rest orientation and its head position.
    std::vector<Common::RigidTransform> m_bonePoses;
};

/// The parameters of `phenotype` that differ from 0.5 but that `model` holds at 0.5, so that callers can warn.
[[nodiscard]] std::vector<std::string> ignoredPhenotypes(const AnnyModel& model, const Phenotype& phenotype);

/// The compact-basis blendshape coefficients of `phenotype`, one per `model.blendshapeCount()`, computed as Anny does:
/// each phenotype is interpolated between its anchors, each phenotype shape weighs the product of the variations its
/// mask selects, and the shape weights are projected onto the compact basis.
[[nodiscard]] std::vector<double> phenotypeCoefficients(const AnnyModel& model, const Phenotype& phenotype);

/// The rest body of `phenotype`: the template plus the blendshapes for vertices and bone heads, and each bone's rest
/// orientation as the rotation nearest to its blended orientation matrix.
[[nodiscard]] RestBody evaluateRestBody(const AnnyModel& model, const Phenotype& phenotype);

}  // namespace MakersDozen::Tools::Character
