#include "MakersDozen/Tools/Character/AnnyModel.h"

#include <array>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "MakersDozen/Tools/Common/ArrayContainer.h"

namespace MakersDozen::Tools::Character {

namespace {

constexpr std::string_view TAG = "Md.AnnyModel";
constexpr std::size_t AXES = 3;
constexpr std::size_t MATRIX_SIZE = 9;
constexpr std::size_t UV_SIZE = 2;
constexpr std::size_t TRIANGLE_CORNERS = 3;

using Common::ArrayContainer;
using Common::ToolErrorCode;
using Common::ToolResult;

ToolResult<std::unique_ptr<AnnyModel>> invalid(std::string message) {
    JUNK_LOG_ERROR(TAG, "createFailed: reason=", message);
    return Common::toolFailure<std::unique_ptr<AnnyModel>>(ToolErrorCode::INVALID_DATA, std::move(message));
}

template <typename T>
bool assign(ToolResult<std::vector<T>> result, std::vector<T>& target, ToolResult<void>& status) {
    if (!result) {
        status = ToolResult<void>::failure(result.error());
        return false;
    }
    target = std::move(result).value();
    return true;
}

}  // namespace

ToolResult<std::unique_ptr<AnnyModel>> AnnyModel::create(const std::filesystem::path& path) {
    ToolResult<std::unique_ptr<ArrayContainer>> opened = ArrayContainer::create(path);
    if (!opened) {
        return ToolResult<std::unique_ptr<AnnyModel>>::failure(opened.error());
    }
    const ArrayContainer& container = *opened.value();
    const nlohmann::json& header = container.header();
    std::unique_ptr<AnnyModel> model(new AnnyModel());

    const std::vector<std::size_t> templateShape = container.shape("templateVertices");
    const std::vector<std::size_t> blendshapeShape = container.shape("blendshapes");
    const std::vector<std::size_t> boneShape = container.shape("templateBoneHeads");
    const std::vector<std::size_t> maskShape = container.shape("phenotypeMask");
    const std::vector<std::size_t> weightShape = container.shape("vertexBoneWeights");
    const std::vector<std::size_t> faceShape = container.shape("faces");
    const std::vector<std::size_t> uvShape = container.shape("textureCoordinates");
    if (templateShape.size() != 2 || blendshapeShape.size() != 3 || boneShape.size() != 2 || maskShape.size() != 2 ||
        weightShape.size() != 2 || faceShape.size() != 2 || uvShape.size() != 2) {
        return invalid("the file lacks an array of the Anny model");
    }
    model->m_vertexCount = templateShape[0];
    model->m_blendshapeCount = blendshapeShape[0];
    model->m_boneCount = boneShape[0];
    model->m_phenotypeShapeCount = maskShape[0];
    model->m_influences = weightShape[1];
    const std::size_t triangles = faceShape[0];
    const std::size_t uvs = uvShape[0];
    const std::size_t vertices = model->m_vertexCount;
    const std::size_t bones = model->m_boneCount;
    const std::size_t shapes = model->m_blendshapeCount;

    ToolResult<void> status = ToolResult<void>::success();
    const bool read =
        assign(container.doubles("templateVertices", std::array{vertices, AXES}), model->m_templateVertices, status) &&
        assign(container.floats("blendshapes", std::array{shapes, vertices, AXES}), model->m_blendshapes, status) &&
        assign(container.doubles("templateBoneHeads", std::array{bones, AXES}), model->m_templateBoneHeads, status) &&
        assign(
            container.floats("boneHeadsBlendshapes", std::array{shapes, bones, AXES}),
            model->m_boneHeadBlendshapes,
            status) &&
        assign(
            container.doubles("boneTemplateOrientations", std::array{bones, AXES, AXES}),
            model->m_boneTemplateOrientations,
            status) &&
        assign(
            container.floats("boneOrientationBlendshapes", std::array{shapes, bones, AXES, AXES}),
            model->m_boneOrientationBlendshapes,
            status) &&
        assign(
            container.floats("phenotypeProjection", std::array{model->m_phenotypeShapeCount, shapes}),
            model->m_phenotypeProjection,
            status) &&
        assign(
            container.floats("vertexBoneWeights", std::array{vertices, model->m_influences}),
            model->m_vertexBoneWeights,
            status) &&
        assign(
            container.unsignedIntegers("vertexBoneIndices", std::array{vertices, model->m_influences}),
            model->m_vertexBoneIndices,
            status) &&
        assign(container.unsignedIntegers("faces", std::array{triangles, TRIANGLE_CORNERS}), model->m_faces, status) &&
        assign(container.floats("textureCoordinates", std::array{uvs, UV_SIZE}), model->m_textureCoordinates, status) &&
        assign(
            container.unsignedIntegers("faceTextureCoordinates", std::array{triangles, TRIANGLE_CORNERS}),
            model->m_faceTextureCoordinates,
            status) &&
        assign(
            container.unsignedIntegers("baseMeshVertexIndices", std::array{vertices}),
            model->m_baseMeshVertexIndices,
            status);
    if (!read) {
        return ToolResult<std::unique_ptr<AnnyModel>>::failure(status.error());
    }
    std::vector<std::uint32_t> mask;
    if (!assign(container.unsignedIntegers("phenotypeMask", maskShape), mask, status)) {
        return ToolResult<std::unique_ptr<AnnyModel>>::failure(status.error());
    }
    model->m_phenotypeMask.assign(mask.begin(), mask.end());

    try {
        model->m_annyVersion = header.at("annyVersion").get<std::string>();
        model->m_licence = header.at("licence").get<std::string>();
        model->m_boneLabels = header.at("boneLabels").get<std::vector<std::string>>();
        model->m_boneParents = header.at("boneParents").get<std::vector<std::int32_t>>();
        model->m_variationOrder = header.at("variationOrder").get<std::vector<std::string>>();
        model->m_phenotypeLabels = header.at("phenotypeLabels").get<std::vector<std::string>>();
        for (const auto& [name, values] : header.at("anchors").items()) {
            model->m_anchors.emplace(name, values.get<std::vector<double>>());
        }
        for (const auto& [name, values] : header.at("variationGroups").items()) {
            model->m_variationGroups.emplace(name, values.get<std::vector<std::string>>());
        }
        model->m_extrapolatesPhenotypes = header.at("extrapolatePhenotypes").get<bool>();
        model->m_rootIdentityOrientation = header.at("rootIdentityOrientation").get<bool>();
    } catch (const nlohmann::json::exception& error) {
        return invalid(std::string("the header is incomplete: ") + error.what());
    }

    if (model->m_boneLabels.size() != bones || model->m_boneParents.size() != bones ||
        model->m_variationOrder.size() != maskShape[1]) {
        return invalid("the bone labels, parents or variations disagree with the arrays");
    }
    for (std::size_t bone = 0; bone < bones; ++bone) {
        const std::int32_t parent = model->m_boneParents[bone];
        if ((bone == 0) != (parent < 0) || (parent >= 0 && static_cast<std::size_t>(parent) >= bone)) {
            return invalid("bone " + model->m_boneLabels[bone] + " does not follow its parent");
        }
    }
    for (const std::uint32_t bone : model->m_vertexBoneIndices) {
        if (bone >= bones) {
            return invalid("a vertex is weighted to a bone that does not exist");
        }
    }
    for (const std::uint32_t vertex : model->m_faces) {
        if (vertex >= vertices) {
            return invalid("a face refers to a vertex that does not exist");
        }
    }
    for (const std::uint32_t uv : model->m_faceTextureCoordinates) {
        if (uv >= uvs) {
            return invalid("a face refers to a texture coordinate that does not exist");
        }
    }
    for (const auto& [name, values] : model->m_anchors) {
        for (std::size_t i = 1; i < values.size(); ++i) {
            if (!(values[i] > values[i - 1])) {
                return invalid("the anchors of " + name + " do not increase");
            }
        }
    }
    return ToolResult<std::unique_ptr<AnnyModel>>::success(std::move(model));
}

std::span<const std::uint32_t> AnnyModel::baseMeshVertexIndices() const noexcept {
    return m_baseMeshVertexIndices;
}

const std::string& AnnyModel::annyVersion() const noexcept {
    return m_annyVersion;
}

const std::string& AnnyModel::licence() const noexcept {
    return m_licence;
}

std::size_t AnnyModel::vertexCount() const noexcept {
    return m_vertexCount;
}

std::size_t AnnyModel::boneCount() const noexcept {
    return m_boneCount;
}

std::size_t AnnyModel::blendshapeCount() const noexcept {
    return m_blendshapeCount;
}

std::size_t AnnyModel::phenotypeShapeCount() const noexcept {
    return m_phenotypeShapeCount;
}

std::size_t AnnyModel::triangleCount() const noexcept {
    return m_faces.size() / TRIANGLE_CORNERS;
}

std::span<const double> AnnyModel::templateVertices() const noexcept {
    return m_templateVertices;
}

std::span<const float> AnnyModel::vertexBlendshape(std::size_t b) const {
    return std::span<const float>(m_blendshapes).subspan(b * m_vertexCount * AXES, m_vertexCount * AXES);
}

std::span<const double> AnnyModel::templateBoneHeads() const noexcept {
    return m_templateBoneHeads;
}

std::span<const float> AnnyModel::boneHeadBlendshape(std::size_t b) const {
    return std::span<const float>(m_boneHeadBlendshapes).subspan(b * m_boneCount * AXES, m_boneCount * AXES);
}

std::span<const double> AnnyModel::boneTemplateOrientations() const noexcept {
    return m_boneTemplateOrientations;
}

std::span<const float> AnnyModel::boneOrientationBlendshape(std::size_t b) const {
    return std::span<const float>(m_boneOrientationBlendshapes)
        .subspan(b * m_boneCount * MATRIX_SIZE, m_boneCount * MATRIX_SIZE);
}

std::span<const std::uint8_t> AnnyModel::phenotypeMask() const noexcept {
    return m_phenotypeMask;
}

std::span<const float> AnnyModel::phenotypeProjection() const noexcept {
    return m_phenotypeProjection;
}

const std::vector<std::string>& AnnyModel::variationOrder() const noexcept {
    return m_variationOrder;
}

const std::vector<std::string>& AnnyModel::phenotypeLabels() const noexcept {
    return m_phenotypeLabels;
}

const std::map<std::string, std::vector<double>, std::less<>>& AnnyModel::anchors() const noexcept {
    return m_anchors;
}

const std::map<std::string, std::vector<std::string>, std::less<>>& AnnyModel::variationGroups() const noexcept {
    return m_variationGroups;
}

bool AnnyModel::extrapolatesPhenotypes() const noexcept {
    return m_extrapolatesPhenotypes;
}

bool AnnyModel::rootIdentityOrientation() const noexcept {
    return m_rootIdentityOrientation;
}

const std::vector<std::string>& AnnyModel::boneLabels() const noexcept {
    return m_boneLabels;
}

const std::vector<std::int32_t>& AnnyModel::boneParents() const noexcept {
    return m_boneParents;
}

std::size_t AnnyModel::influencesPerVertex() const noexcept {
    return m_influences;
}

std::span<const std::uint32_t> AnnyModel::vertexBoneIndices() const noexcept {
    return m_vertexBoneIndices;
}

std::span<const float> AnnyModel::vertexBoneWeights() const noexcept {
    return m_vertexBoneWeights;
}

std::span<const std::uint32_t> AnnyModel::faces() const noexcept {
    return m_faces;
}

std::span<const float> AnnyModel::textureCoordinates() const noexcept {
    return m_textureCoordinates;
}

std::span<const std::uint32_t> AnnyModel::faceTextureCoordinates() const noexcept {
    return m_faceTextureCoordinates;
}

}  // namespace MakersDozen::Tools::Character
