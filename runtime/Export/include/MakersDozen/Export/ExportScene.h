#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"

namespace MakersDozen::Export {

inline constexpr std::size_t MOST_INFLUENCES = 8;

/// The joints that move a point and how much each does: the greatest share first, together 1, and 0 for unused places.
struct Influences {
    std::array<std::uint16_t, MOST_INFLUENCES> m_joints{};
    std::array<float, MOST_INFLUENCES> m_weights{};
};

/// What a joint is there for.
enum class JointKind : std::uint8_t {
    /// Turns a limb, a finger or a part of the face: what an animator moves.
    BONE,
    FLESH,
    MUSCLE,
    CLOTH,
    HAIR,
};

/// A joint of a character's rig. All axes at rest are those of the character: it looks along +Z, +Y is up, and lengths
/// are in metres.
struct Joint {
    std::string m_name{};
    /// Comes before the joint in the list.
    std::optional<std::size_t> m_parent{};
    /// Where it is at rest, in the character's space.
    Junk::Core::Vec3 m_rest{};
    /// Where it points to, for programs that draw a joint as a bone.
    Junk::Core::Vec3 m_end{};
    JointKind m_kind = JointKind::BONE;
};

/// A picture, as the bytes of a file.
struct Image {
    enum class Kind : std::uint8_t {
        JPEG,
        PNG,
    };

    std::string m_name{};
    Kind m_kind = Kind::JPEG;
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    std::vector<std::byte> m_file{};
};

/// How a mesh looks. Images are places in `Character::m_images`; what they hold is multiplied by the plain values.
struct Material {
    enum class Kind : std::uint8_t {
        SKIN,
        EYE,
        CLOTH,
        HAIR,
        TEETH,
        /// Metal, plastic, fabric or the like, as its pictures say.
        ACCESSORY,
        GLASS,
    };

    std::string m_name{};
    Kind m_kind = Kind::CLOTH;
    /// Linear light.
    Junk::Core::Vec3 m_colour{1.0f, 1.0f, 1.0f};
    float m_roughness = 1.0f;
    /// How strongly it mirrors light, over what most materials do, whose reflectance is 0.04.
    float m_shine = 1.0f;
    /// Whether it mirrors light in its own colour, from 0 to 1.
    float m_metalness = 0.0f;
    /// How bright its fibres are at grazing angles.
    float m_fuzz = 0.0f;
    /// Colours encoded as sRGB, and an alpha when `m_isCutOut` or `m_isSeeThrough`.
    std::optional<std::size_t> m_colours{};
    /// Normals in tangent space, green pointing up in the picture.
    std::optional<std::size_t> m_normals{};
    /// Red: how much of the surroundings a place sees. Green: roughness. Blue: metalness.
    std::optional<std::size_t> m_finish{};
    bool m_isCutOut = false;
    /// Whether what is behind it shines through where the alpha is low.
    bool m_isSeeThrough = false;
    bool m_isTwoSided = false;
};

/// A surface moved by joints.
struct Mesh {
    /// A corner of triangles. Several share a point where the texture is cut.
    struct Vertex {
        std::uint32_t m_point = 0;
        /// From the top left of the texture.
        Junk::Core::Vec2 m_uv{};
        /// The way in which the texture goes on to the right; w is the sign of the way up, as glTF has it.
        Junk::Core::Vec4 m_tangent{};
    };

    std::string m_name{};
    /// A place in `Character::m_materials`.
    std::size_t m_material = 0;
    std::vector<Junk::Core::Vec3> m_points{};
    std::vector<Junk::Core::Vec3> m_normals{};
    std::vector<Influences> m_influences{};
    std::vector<Vertex> m_vertices{};
    /// Three places in `m_vertices` each, counterclockwise seen from outside.
    std::vector<std::uint32_t> m_triangles{};
};

/// All meshes of a character as they are drawn from about the same distance.
struct Level {
    std::vector<Mesh> m_meshes{};
};

/// Hairs that are lines from their roots to their tips.
struct Strands {
    std::vector<Junk::Core::Vec3> m_points{};
    /// How thick the hair is at each point, as a radius in metres, and its colour in sRGB.
    std::vector<float> m_radii{};
    std::vector<std::array<std::uint8_t, 4>> m_colours{};
    std::vector<Influences> m_influences{};
    /// Where the points of each strand start, and at the end the number of points.
    std::vector<std::uint32_t> m_starts{0};
};

/// Values that change over time: a cubic from each key to the next, given by the values and slopes at both.
struct Curve {
    /// How many numbers a value has.
    std::size_t m_dimensions = 0;
    std::vector<float> m_seconds{};
    /// `m_dimensions` numbers per key.
    std::vector<float> m_values{};
    /// The same, per second.
    std::vector<float> m_slopes{};

    [[nodiscard]] std::size_t keys() const noexcept {
        return m_seconds.size();
    }
};

/// How a clip moves a joint relative to its parent. What has no keys stays as it is at rest.
struct Track {
    std::size_t m_joint = 0;
    /// Four numbers: x, y, z and w of a quaternion.
    Curve m_turn{};
    /// Three numbers: the place, in metres.
    Curve m_place{};
    /// One number: how many times larger the joint makes what it moves.
    Curve m_size{};
};

struct Clip {
    std::string m_name{};
    float m_seconds = 0.0f;
    /// Whether its end goes on seamlessly at its start.
    bool m_loops = false;
    /// How fast the character walks or runs while it stays in place, in metres a second.
    float m_speed = 0.0f;
    std::vector<Track> m_tracks{};
};

/// A character with all it wears, its rig and its clips, for writing it into a file of another program.
struct Character {
    std::string m_name{};
    /// Who made what it is made of.
    std::string m_credits{};
    /// The licences it comes under, in full.
    std::string m_licences{};
    std::vector<Joint> m_joints{};
    std::vector<Image> m_images{};
    std::vector<Material> m_materials{};
    /// The whole character again and again, each time with fewer triangles. At least one.
    std::vector<Level> m_levels{};
    /// Hairs that the first level has besides its meshes. Only Blender files hold them.
    Strands m_strands{};
    std::vector<Clip> m_clips{};
};

/// Leaves out the joints that move nothing, except for bones and what such a joint hangs on, and their tracks.
void dropIdleJoints(Character& character);

/// What the mesh or character `name` is called in the level `level` where there are several.
[[nodiscard]] std::string levelName(const std::string& name, std::size_t level);

/// Whether every joint, image, material, point and vertex that `character` refers to is there, and its curves are
/// complete. Logs what is wrong.
[[nodiscard]] bool isComplete(const Character& character);

}  // namespace MakersDozen::Export
