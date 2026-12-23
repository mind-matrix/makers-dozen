#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Surface/Image.h"

namespace MakersDozen::Tools::Surface {

/// Where one garment vertex sits on the body: a weighted sum of three MakeHuman base mesh vertices plus an offset in
/// MakeHuman's frame (decimetres, Y up, +Z forward).
struct GarmentBinding {
    std::array<std::uint32_t, 3> m_baseVertices{};
    std::array<double, 3> m_weights{1.0, 0.0, 0.0};
    Common::Vec3d m_offset;
};

/// Two base mesh vertices whose distance along one axis, divided by `m_distance`, scales the offsets on that axis,
/// so a garment keeps its thickness relative to the body it is fitted to.
struct ScaleReference {
    std::uint32_t m_first = 0;
    std::uint32_t m_second = 0;
    double m_distance = 1.0;
};

/// A garment read from MakeHuman proxy files: the `.mhclo` binding, the `.obj` mesh and the `.mhmat` material.
struct Garment {
    /// Whether the texture's alpha cuts the garment out, as hair, eyebrows and eyelashes do: such a garment is drawn
    /// with its own texture, two-sided, where alpha is at least one half.
    bool m_cutout = false;
    /// The wardrobe id: the `.mhclo` file's stem.
    std::string m_id;
    std::string m_name;
    std::string m_author;
    std::string m_licence;
    /// One binding per garment vertex, in the `.obj` file's vertex order.
    std::vector<GarmentBinding> m_bindings;
    /// Offset scales for X, Y and Z; an absent one leaves offsets on that axis as written.
    std::array<std::optional<ScaleReference>, 3> m_scales;
    /// Base mesh vertices the garment covers; body triangles whose corners are all covered are removed.
    std::vector<std::uint32_t> m_hiddenBaseVertices;
    /// The `.obj` file's vertex positions in MakeHuman units, in its vertex order.
    std::vector<std::array<float, 3>> m_positions;
    /// Texture coordinates in glTF's convention (v = 0 at the image's top).
    std::vector<std::array<float, 2>> m_uvs;
    /// Garment vertex indices, three per triangle, counter-clockwise seen from outside.
    std::vector<std::uint32_t> m_triangles;
    /// Indices into `m_uvs`, three per triangle, matching `m_triangles`.
    std::vector<std::uint32_t> m_triangleUvs;
    /// The diffuse colour, sRGB-encoded, used where the garment has no texture.
    Colour m_colour{1.0f, 1.0f, 1.0f, 1.0f};
    std::optional<RgbaImage> m_texture;
    /// Tangent-space normals in the garment's texture space, encoded as `0.5 * n + 0.5` with +Y toward the image's
    /// top.
    std::optional<RgbaImage> m_normalMap;
    /// Ambient occlusion in the red channel, 1 for fully open.
    std::optional<RgbaImage> m_occlusionMap;
    /// Perceptual roughness in [0, 1]; the starting value suits woven cloth.
    float m_roughness = 0.85f;
    /// `sway` in the `.mhclo` header, a MakersDozen field: the stiffness in [0, 1] of the spring chains that the part
    /// of the garment hanging below the bone it follows sways on, as hair below the ears does; absent for a garment
    /// that keeps to the body.
    std::optional<float> m_swayStiffness;
    /// `damping d` in the `.mhclo` header, a MakersDozen field: how quickly the swaying chains lose speed, in [0, 1];
    /// absent for the engine's default.
    std::optional<float> m_swayDamping;
    /// `gravity g` in the `.mhclo` header, a MakersDozen field: the share in [0, 1] of gravity that pulls the swaying
    /// chains; absent for all of it.
    std::optional<float> m_swayGravity;
    /// `drag d` in the `.mhclo` header, a MakersDozen field: how quickly the wind carries the swaying chains along, per
    /// second, in [0, 30]; absent for the tools' default.
    std::optional<float> m_swayDrag;
    /// `guides n` in the `.mhclo` header, a MakersDozen field: how many guide chains a swaying garment hangs, from 1 to
    /// 32; absent for 16.
    std::optional<std::uint32_t> m_swayGuides;
    /// `messiness m` in the `.mhclo` header, a MakersDozen field: the share in [0, 1] of the outer strand cards that
    /// lift away from the hair toward their tips as stray hairs; absent for none.
    std::optional<float> m_messiness;
    /// `strands l` in the `.mhclo` header, a MakersDozen field: hair that grows strand cards up to `l` metres long over
    /// itself; absent for a garment that grows none.
    std::optional<float> m_strandLength;
    /// `rigid` in the `.mhclo` header, a MakersDozen field: the garment keeps the shape its `.obj` file gives it, as
    /// shoes do, rather than taking the shape of the body beneath.
    bool m_rigid = false;
};

/// The material fields of a `.mhmat` file that MakersDozen uses.
struct GarmentMaterial {
    /// `diffuseColor`, sRGB-encoded.
    Colour m_colour{1.0f, 1.0f, 1.0f, 1.0f};
    /// `diffuseTexture`, as written in the file.
    std::optional<std::string> m_texture;
    /// `normalmapTexture`, as written in the file.
    std::optional<std::string> m_normalMap;
    /// `aomapTexture`, as written in the file.
    std::optional<std::string> m_occlusionMap;
    /// `roughness`, a MakersDozen field: perceptual roughness in [0, 1].
    std::optional<float> m_roughness;
    /// `transparent True`: the texture's alpha cuts the garment out.
    bool m_cutout = false;
};

/// Parses a `.mhclo` proxy file and the `.obj` mesh it names into a garment without its material. Header lines the
/// tools do not use are skipped; a `license` line is required so that every garment's terms travel with it. Fails
/// with `INVALID_DATA` naming the line that is wrong, such as a `sway` line that is not one number in [0, 1], or when
/// the binding and the mesh disagree in vertex count.
[[nodiscard]] Common::ToolResult<Garment>
parseGarment(std::string_view id, std::string_view proxy, std::string_view obj);

/// Parses a `.mhmat` file. Fails with `INVALID_DATA` naming a `diffuseColor` line that is not three numbers, a
/// `roughness` line that is not one number in [0, 1] or a `transparent` line that is not `True` or `False`.
[[nodiscard]] Common::ToolResult<GarmentMaterial> parseGarmentMaterial(std::string_view text);

/// The `obj_file` and `material` names a `.mhclo` file gives, empty when absent.
struct ProxyFiles {
    std::string m_obj;
    std::string m_material;
};

/// The files `proxy` names.
[[nodiscard]] ProxyFiles proxyFiles(std::string_view proxy);

/// Reads the garment whose `.mhclo` file is `path`, with the `.obj` and `.mhmat` files it names (relative to it)
/// and the material's diffuse, normal and occlusion textures. Fails with `IO_FAILED` when a file cannot be read and
/// `INVALID_DATA` when one is malformed or no `obj_file` is named.
[[nodiscard]] Common::ToolResult<Garment> loadGarment(const std::filesystem::path& path);

}  // namespace MakersDozen::Tools::Surface
