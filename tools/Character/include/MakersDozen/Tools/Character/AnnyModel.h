#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Character {

/// The Anny body model as the export script writes it (`training/anny_export/export_anny.py`): the template mesh, the
/// phenotype blendshapes in Anny's compact basis, bone heads and rest orientations with their blendshapes, the 104-bone
/// rig, skinning weights, per-corner texture coordinates and the MakeHuman base mesh index of each vertex. Coordinates
/// are Anny's: metres, Z up, -Y forward.
class AnnyModel final {
public:
    /// Reads the exported model at `path`. Fails with `IO_FAILED` when it cannot be read and `INVALID_DATA` when it
    /// is not an exported Anny model or its arrays disagree in size.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<AnnyModel>> create(const std::filesystem::path& path);

    /// The Anny release the data was exported from.
    [[nodiscard]] const std::string& annyVersion() const noexcept;
    /// Whose work the data is and its licences.
    [[nodiscard]] const std::string& licence() const noexcept;
    [[nodiscard]] std::size_t vertexCount() const noexcept;
    [[nodiscard]] std::size_t boneCount() const noexcept;
    /// Blendshapes of the compact basis, each a vertex and bone offset field.
    [[nodiscard]] std::size_t blendshapeCount() const noexcept;
    /// Products of phenotype variations, each projected onto the compact basis.
    [[nodiscard]] std::size_t phenotypeShapeCount() const noexcept;
    [[nodiscard]] std::size_t triangleCount() const noexcept;

    /// The template vertices, three per vertex.
    [[nodiscard]] std::span<const double> templateVertices() const noexcept;
    /// Blendshape `b`'s vertex offsets, three per vertex.
    [[nodiscard]] std::span<const float> vertexBlendshape(std::size_t b) const;
    /// The template bone heads, three per bone.
    [[nodiscard]] std::span<const double> templateBoneHeads() const noexcept;
    /// Blendshape `b`'s bone head offsets, three per bone.
    [[nodiscard]] std::span<const float> boneHeadBlendshape(std::size_t b) const;
    /// The template bone orientation matrices, nine per bone, row-major.
    [[nodiscard]] std::span<const double> boneTemplateOrientations() const noexcept;
    /// Blendshape `b`'s orientation matrix offsets, nine per bone, row-major.
    [[nodiscard]] std::span<const float> boneOrientationBlendshape(std::size_t b) const;

    /// Each phenotype shape's mask over `variationOrder()`, one row per shape.
    [[nodiscard]] std::span<const std::uint8_t> phenotypeMask() const noexcept;
    /// The projection of phenotype shape weights onto the compact basis, `phenotypeShapeCount()` rows of
    /// `blendshapeCount()` values.
    [[nodiscard]] std::span<const float> phenotypeProjection() const noexcept;
    /// The phenotype variations in the order the mask columns follow, such as `african` or `minmuscle`.
    [[nodiscard]] const std::vector<std::string>& variationOrder() const noexcept;
    /// The phenotypes this model lets callers set; every other phenotype is held at its default, 0.5.
    [[nodiscard]] const std::vector<std::string>& phenotypeLabels() const noexcept;
    /// Each interpolated phenotype (all but the race ones) and its increasing anchor values.
    [[nodiscard]] const std::map<std::string, std::vector<double>, std::less<>>& anchors() const noexcept;
    /// The variations each phenotype interpolates between, in anchor order; `race` lists the three race weights.
    [[nodiscard]] const std::map<std::string, std::vector<std::string>, std::less<>>& variationGroups() const noexcept;
    /// Whether phenotype values outside the anchors extrapolate linearly rather than clamp.
    [[nodiscard]] bool extrapolatesPhenotypes() const noexcept;
    /// Whether the root bone's rest orientation is forced to the identity.
    [[nodiscard]] bool rootIdentityOrientation() const noexcept;

    [[nodiscard]] const std::vector<std::string>& boneLabels() const noexcept;
    /// Each bone's parent index, -1 for the root. Parents precede their children.
    [[nodiscard]] const std::vector<std::int32_t>& boneParents() const noexcept;

    /// Influences per vertex in `vertexBoneIndices()` and `vertexBoneWeights()`.
    [[nodiscard]] std::size_t influencesPerVertex() const noexcept;
    [[nodiscard]] std::span<const std::uint32_t> vertexBoneIndices() const noexcept;
    [[nodiscard]] std::span<const float> vertexBoneWeights() const noexcept;

    /// The triangles, three vertex indices each.
    [[nodiscard]] std::span<const std::uint32_t> faces() const noexcept;
    /// The texture coordinates, two each, that `faceTextureCoordinates()` indexes.
    [[nodiscard]] std::span<const float> textureCoordinates() const noexcept;
    /// Each triangle corner's texture coordinate index, three per triangle.
    [[nodiscard]] std::span<const std::uint32_t> faceTextureCoordinates() const noexcept;
    /// Each vertex's index in MakeHuman's base mesh, which MakeHuman proxy files (`.mhclo`) refer to. Anny's frame
    /// is MakeHuman's scaled by 0.1 and turned a quarter turn about X.
    [[nodiscard]] std::span<const std::uint32_t> baseMeshVertexIndices() const noexcept;

private:
    AnnyModel() = default;

    std::string m_annyVersion;
    std::string m_licence;
    std::size_t m_vertexCount = 0;
    std::size_t m_boneCount = 0;
    std::size_t m_blendshapeCount = 0;
    std::size_t m_phenotypeShapeCount = 0;
    std::size_t m_influences = 0;
    std::vector<double> m_templateVertices;
    std::vector<float> m_blendshapes;
    std::vector<double> m_templateBoneHeads;
    std::vector<float> m_boneHeadBlendshapes;
    std::vector<double> m_boneTemplateOrientations;
    std::vector<float> m_boneOrientationBlendshapes;
    std::vector<std::uint8_t> m_phenotypeMask;
    std::vector<float> m_phenotypeProjection;
    std::vector<std::string> m_variationOrder;
    std::vector<std::string> m_phenotypeLabels;
    std::map<std::string, std::vector<double>, std::less<>> m_anchors;
    std::map<std::string, std::vector<std::string>, std::less<>> m_variationGroups;
    bool m_extrapolatesPhenotypes = false;
    bool m_rootIdentityOrientation = false;
    std::vector<std::string> m_boneLabels;
    std::vector<std::int32_t> m_boneParents;
    std::vector<std::uint32_t> m_vertexBoneIndices;
    std::vector<float> m_vertexBoneWeights;
    std::vector<std::uint32_t> m_faces;
    std::vector<float> m_textureCoordinates;
    std::vector<std::uint32_t> m_faceTextureCoordinates;
    std::vector<std::uint32_t> m_baseMeshVertexIndices;
};

}  // namespace MakersDozen::Tools::Character
