#include "MakersDozen/Export/GltfFile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "JsonText.h"

namespace MakersDozen::Export {

namespace {

using Junk::Core::Vec3;

constexpr std::uint32_t MAGIC = 0x46546C67;
constexpr std::uint32_t VERSION = 2;
constexpr std::uint32_t JSON_CHUNK = 0x4E4F534A;
constexpr std::uint32_t BINARY_CHUNK = 0x004E4942;
constexpr std::size_t ALIGNMENT = 4;

constexpr std::uint64_t UNSIGNED_BYTE = 5121;
constexpr std::uint64_t UNSIGNED_SHORT = 5123;
constexpr std::uint64_t UNSIGNED_INT = 5125;
constexpr std::uint64_t FLOAT = 5126;
constexpr std::uint64_t VERTEX_BUFFER = 34962;
constexpr std::uint64_t INDEX_BUFFER = 34963;
constexpr std::uint64_t LINEAR = 9729;
constexpr std::uint64_t LINEAR_MIPS = 9987;
constexpr std::uint64_t REPEAT = 10497;

constexpr std::size_t SET_SIZE = 4;
constexpr std::size_t SETS = MOST_INFLUENCES / SET_SIZE;
constexpr float WHOLE = 65535.0f;
constexpr double CUT_OUT_AT = 0.4;
/// How much of the screen the character has to cover for each level to be drawn. From the last on, nothing is.
constexpr std::array COVERAGE{0.5f, 0.2f, 0.06f, 0.004f};

/// Some of the numbers of the file's buffer.
struct Accessor {
    std::size_t m_view = 0;
    std::size_t m_offset = 0;
    std::uint64_t m_component = FLOAT;
    std::string_view m_type = "SCALAR";
    std::size_t m_count = 0;
    bool m_isNormalised = false;
    std::vector<float> m_least{};
    std::vector<float> m_most{};
};

struct View {
    std::size_t m_offset = 0;
    std::size_t m_size = 0;
    /// What the graphics processor uses it for, or 0.
    std::uint64_t m_target = 0;
};

class GltfWriter final {
public:
    explicit GltfWriter(const Character& character) : m_character(character) {
    }

    [[nodiscard]] std::vector<std::byte> write() {
        m_json.beginObject();
        writeAsset();
        writeMeshes();
        writeSkins();
        writeNodes();
        writeAnimations();
        writeMaterials();
        writeImages();
        writeBuffer();
        m_json.endObject();
        return packed();
    }

private:
    /// A primitive's accessors and the joints that move it.
    struct WrittenMesh {
        std::vector<std::uint16_t> m_joints{};
        /// The place in `m_joints` of each joint of the character.
        std::vector<std::size_t> m_places{};
    };

    template <typename Number>
    std::size_t append(std::span<const Number> numbers) {
        m_buffer.resize((m_buffer.size() + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT);
        const std::size_t at = m_buffer.size();
        const std::span<const std::byte> bytes = std::as_bytes(numbers);
        m_buffer.insert(m_buffer.end(), bytes.begin(), bytes.end());
        return at;
    }

    template <typename Number>
    std::size_t addView(std::span<const Number> numbers, std::uint64_t target) {
        const std::size_t offset = append(numbers);
        m_views.push_back({offset, numbers.size_bytes(), target});
        return m_views.size() - 1;
    }

    std::size_t addAccessor(Accessor accessor) {
        m_accessors.push_back(std::move(accessor));
        return m_accessors.size() - 1;
    }

    void writeAsset() {
        m_json.key("asset").beginObject();
        m_json.key("version").value("2.0");
        m_json.key("generator").value("MakersDozen");
        if (!m_character.m_credits.empty()) {
            m_json.key("copyright").value(m_character.m_credits);
        }
        if (!m_character.m_licences.empty()) {
            m_json.key("extras").beginObject();
            m_json.key("licences").value(m_character.m_licences);
            m_json.endObject();
        }
        m_json.endObject();
        m_json.key("extensionsUsed").beginArray();
        m_json.value("KHR_materials_sheen").value("KHR_materials_specular");
        if (hasLevels()) {
            m_json.value("MSFT_lod");
        }
        m_json.endArray();
    }

    [[nodiscard]] bool hasLevels() const {
        return m_character.m_levels.size() > 1;
    }

    /// `name` as it is called in the level `level`.
    [[nodiscard]] std::string namedIn(std::size_t level, const std::string& name) const {
        return hasLevels() ? levelName(name, level) : name;
    }

    void writeMeshes() {
        m_json.key("meshes").beginArray();
        for (std::size_t level = 0; level < m_character.m_levels.size(); ++level) {
            for (const Mesh& mesh : m_character.m_levels[level].m_meshes) {
                writeMesh(mesh, namedIn(level, mesh.m_name));
            }
        }
        m_json.endArray();
    }

    void writeMesh(const Mesh& mesh, const std::string& name) {
        constexpr std::uint32_t UNUSED = std::numeric_limits<std::uint32_t>::max();
        std::vector<std::uint32_t> places(mesh.m_vertices.size(), UNUSED);
        std::vector<std::uint32_t> kept;
        std::vector<std::uint32_t> indices;
        indices.reserve(mesh.m_triangles.size());
        for (const std::uint32_t corner : mesh.m_triangles) {
            if (places[corner] == UNUSED) {
                places[corner] = static_cast<std::uint32_t>(kept.size());
                kept.push_back(corner);
            }
            indices.push_back(places[corner]);
        }
        const WrittenMesh written = jointsOf(mesh, kept);
        m_json.beginObject();
        m_json.key("name").value(name);
        m_json.key("primitives").beginArray().beginObject();
        m_json.key("attributes").beginObject();
        writeShape(mesh, kept);
        writeInfluences(mesh, kept, written);
        m_json.endObject();
        m_json.key("indices").value(std::uint64_t{addIndices(indices, kept.size())});
        m_json.key("material").value(std::uint64_t{mesh.m_material});
        m_json.endObject().endArray().endObject();
        m_written.push_back(written);
        m_names.push_back(name);
    }

    [[nodiscard]] WrittenMesh jointsOf(const Mesh& mesh, std::span<const std::uint32_t> kept) const {
        std::vector<bool> isUsed(m_character.m_joints.size(), false);
        for (const std::uint32_t vertex : kept) {
            const Influences& influences = mesh.m_influences[mesh.m_vertices[vertex].m_point];
            for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
                if (influences.m_weights[slot] > 0.0f) {
                    isUsed[influences.m_joints[slot]] = true;
                }
            }
        }
        WrittenMesh written{.m_places = std::vector<std::size_t>(isUsed.size())};
        for (std::size_t joint = 0; joint < isUsed.size(); ++joint) {
            if (isUsed[joint]) {
                written.m_places[joint] = written.m_joints.size();
                written.m_joints.push_back(static_cast<std::uint16_t>(joint));
            }
        }
        return written;
    }

    void writeShape(const Mesh& mesh, std::span<const std::uint32_t> kept) {
        std::vector<float> positions;
        std::vector<float> normals;
        std::vector<float> tangents;
        std::vector<float> uvs;
        constexpr float FAR = std::numeric_limits<float>::max();
        std::vector<float> least{FAR, FAR, FAR};
        std::vector<float> most{-FAR, -FAR, -FAR};
        for (const std::uint32_t at : kept) {
            const Mesh::Vertex& vertex = mesh.m_vertices[at];
            const Vec3& point = mesh.m_points[vertex.m_point];
            const Vec3& normal = mesh.m_normals[vertex.m_point];
            const std::array place{point.x, point.y, point.z};
            for (std::size_t axis = 0; axis < place.size(); ++axis) {
                least[axis] = std::min(least[axis], place[axis]);
                most[axis] = std::max(most[axis], place[axis]);
            }
            positions.insert(positions.end(), place.begin(), place.end());
            normals.insert(normals.end(), {normal.x, normal.y, normal.z});
            tangents.insert(
                tangents.end(), {vertex.m_tangent.x, vertex.m_tangent.y, vertex.m_tangent.z, vertex.m_tangent.w});
            uvs.insert(uvs.end(), {vertex.m_uv.x, vertex.m_uv.y});
        }
        const auto add = [&](std::string_view name, const std::vector<float>& numbers, std::string_view type) {
            const std::size_t view = addView(std::span(numbers), VERTEX_BUFFER);
            m_json.key(name);
            return Accessor{.m_view = view, .m_type = type, .m_count = kept.size()};
        };
        Accessor place = add("POSITION", positions, "VEC3");
        place.m_least = least;
        place.m_most = most;
        m_json.value(std::uint64_t{addAccessor(place)});
        m_json.value(std::uint64_t{addAccessor(add("NORMAL", normals, "VEC3"))});
        if (m_character.m_materials[mesh.m_material].m_normals.has_value()) {
            m_json.value(std::uint64_t{addAccessor(add("TANGENT", tangents, "VEC4"))});
        }
        m_json.value(std::uint64_t{addAccessor(add("TEXCOORD_0", uvs, "VEC2"))});
    }

    /// The first four influences are written first, for programs that read no more.
    void writeInfluences(const Mesh& mesh, std::span<const std::uint32_t> kept, const WrittenMesh& written) {
        for (std::size_t set = 0; set < SETS; ++set) {
            std::vector<std::uint16_t> joints;
            std::vector<std::uint16_t> weights;
            bool isUsed = set == 0;
            for (const std::uint32_t at : kept) {
                const Influences& influences = mesh.m_influences[mesh.m_vertices[at].m_point];
                const std::array<std::uint16_t, MOST_INFLUENCES> shares = wholeShares(influences);
                for (std::size_t slot = set * SET_SIZE; slot < (set + 1) * SET_SIZE; ++slot) {
                    const std::size_t place = shares[slot] > 0 ? written.m_places[influences.m_joints[slot]] : 0;
                    joints.push_back(static_cast<std::uint16_t>(place));
                    weights.push_back(shares[slot]);
                    isUsed = isUsed || shares[slot] > 0;
                }
            }
            if (!isUsed) {
                return;
            }
            const std::string number = std::to_string(set);
            m_json.key("JOINTS_" + number).value(std::uint64_t{addJoints(joints, written.m_joints.size())});
            const Accessor accessor{
                .m_view = addView(std::span<const std::uint16_t>(weights), VERTEX_BUFFER),
                .m_component = UNSIGNED_SHORT,
                .m_type = "VEC4",
                .m_count = kept.size(),
                .m_isNormalised = true};
            m_json.key("WEIGHTS_" + number).value(std::uint64_t{addAccessor(accessor)});
        }
    }

    std::size_t addJoints(const std::vector<std::uint16_t>& joints, std::size_t count) {
        Accessor accessor{.m_component = UNSIGNED_SHORT, .m_type = "VEC4", .m_count = joints.size() / SET_SIZE};
        if (count <= std::numeric_limits<std::uint8_t>::max() + std::size_t{1}) {
            const std::vector<std::uint8_t> small(joints.begin(), joints.end());
            accessor.m_component = UNSIGNED_BYTE;
            accessor.m_view = addView(std::span(small), VERTEX_BUFFER);
        } else {
            accessor.m_view = addView(std::span(joints), VERTEX_BUFFER);
        }
        return addAccessor(accessor);
    }

    /// The weights as shares of `WHOLE` that add up to it.
    [[nodiscard]] static std::array<std::uint16_t, MOST_INFLUENCES> wholeShares(const Influences& influences) {
        std::array<std::uint16_t, MOST_INFLUENCES> shares{};
        std::int32_t left = static_cast<std::int32_t>(WHOLE);
        for (std::size_t slot = 1; slot < shares.size(); ++slot) {
            shares[slot] = static_cast<std::uint16_t>(std::lround(influences.m_weights[slot] * WHOLE));
            left -= shares[slot];
        }
        shares.front() = static_cast<std::uint16_t>(std::max(left, 0));
        return shares;
    }

    std::size_t addIndices(const std::vector<std::uint32_t>& indices, std::size_t vertices) {
        Accessor accessor{.m_component = UNSIGNED_INT, .m_count = indices.size()};
        if (vertices < std::numeric_limits<std::uint16_t>::max()) {
            const std::vector<std::uint16_t> small(indices.begin(), indices.end());
            accessor.m_component = UNSIGNED_SHORT;
            accessor.m_view = addView(std::span(small), INDEX_BUFFER);
        } else {
            accessor.m_view = addView(std::span(indices), INDEX_BUFFER);
        }
        return addAccessor(accessor);
    }

    void writeSkins() {
        m_json.key("skins").beginArray();
        for (std::size_t mesh = 0; mesh < m_written.size(); ++mesh) {
            const std::vector<std::uint16_t>& joints = m_written[mesh].m_joints;
            std::vector<float> matrices;
            for (const std::uint16_t joint : joints) {
                const Vec3& rest = m_character.m_joints[joint].m_rest;
                matrices.insert(
                    matrices.end(), {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f});
                matrices.insert(matrices.end(), {-rest.x, -rest.y, -rest.z, 1.0f});
            }
            const Accessor accessor{
                .m_view = addView(std::span<const float>(matrices), 0), .m_type = "MAT4", .m_count = joints.size()};
            m_json.beginObject();
            m_json.key("name").value(m_names[mesh]);
            m_json.key("inverseBindMatrices").value(std::uint64_t{addAccessor(accessor)});
            m_json.key("skeleton").value(std::uint64_t{rootNode()});
            m_json.key("joints").beginArray();
            for (const std::uint16_t joint : joints) {
                m_json.value(std::uint64_t{joint});
            }
            m_json.endArray().endObject();
        }
        m_json.endArray();
    }

    /// The joints are the first nodes, then comes the one they all hang on, then the meshes, and then one that holds
    /// the meshes of each level when there are several.
    [[nodiscard]] std::size_t rootNode() const {
        return m_character.m_joints.size();
    }

    void writeNodes() {
        const std::vector<Joint>& joints = m_character.m_joints;
        std::vector<std::vector<std::size_t>> children(joints.size() + 1);
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            children[joints[joint].m_parent.value_or(rootNode())].push_back(joint);
        }
        const auto writeChildren = [&](std::size_t node) {
            if (children[node].empty()) {
                return;
            }
            m_json.key("children").beginArray();
            for (const std::size_t child : children[node]) {
                m_json.value(std::uint64_t{child});
            }
            m_json.endArray();
        };
        m_json.key("nodes").beginArray();
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            const Vec3 offset = joints[joint].m_rest -
                                (joints[joint].m_parent.has_value() ? joints[*joints[joint].m_parent].m_rest : Vec3{});
            m_json.beginObject();
            m_json.key("name").value(joints[joint].m_name);
            m_json.key("translation").numbers({offset.x, offset.y, offset.z});
            writeChildren(joint);
            m_json.endObject();
        }
        m_json.beginObject();
        m_json.key("name").value(m_character.m_name);
        writeChildren(rootNode());
        m_json.endObject();
        for (std::size_t mesh = 0; mesh < m_names.size(); ++mesh) {
            m_json.beginObject();
            m_json.key("name").value(m_names[mesh]);
            m_json.key("mesh").value(std::uint64_t{mesh});
            m_json.key("skin").value(std::uint64_t{mesh});
            m_json.endObject();
        }
        if (hasLevels()) {
            writeLevels();
        }
        m_json.endArray();
        m_json.key("scenes").beginArray().beginObject();
        m_json.key("name").value(m_character.m_name);
        m_json.key("nodes").beginArray();
        m_json.value(std::uint64_t{rootNode()});
        if (hasLevels()) {
            m_json.value(std::uint64_t{levelNode(0)});
        }
        for (std::size_t mesh = 0; mesh < m_names.size() && !hasLevels(); ++mesh) {
            m_json.value(std::uint64_t{rootNode() + 1 + mesh});
        }
        m_json.endArray().endObject().endArray();
        m_json.key("scene").value(std::uint64_t{0});
    }

    [[nodiscard]] std::size_t levelNode(std::size_t level) const {
        return rootNode() + 1 + m_names.size() + level;
    }

    /// The first level, which is in the scene, names the others. Programs that do not know that show it alone.
    void writeLevels() {
        std::size_t mesh = rootNode() + 1;
        const std::size_t count = m_character.m_levels.size();
        for (std::size_t level = 0; level < count; ++level) {
            m_json.beginObject();
            m_json.key("name").value(levelName(m_character.m_name, level));
            m_json.key("children").beginArray();
            for (std::size_t own = 0; own < m_character.m_levels[level].m_meshes.size(); ++own) {
                m_json.value(std::uint64_t{mesh++});
            }
            m_json.endArray();
            if (level == 0) {
                m_json.key("extensions").beginObject().key("MSFT_lod").beginObject().key("ids").beginArray();
                for (std::size_t other = 1; other < count; ++other) {
                    m_json.value(std::uint64_t{levelNode(other)});
                }
                m_json.endArray().endObject().endObject();
                std::vector<float> coverage(COVERAGE.begin(), COVERAGE.end());
                coverage.resize(count, COVERAGE.back());
                m_json.key("extras").beginObject().key("MSFT_screencoverage").numbers(coverage).endObject();
            }
            m_json.endObject();
        }
    }

    /// A channel of an animation: what of which node changes, by which sampler.
    struct Channel {
        std::size_t m_node = 0;
        std::string_view m_path{};
        std::size_t m_times = 0;
        std::size_t m_values = 0;
        bool m_isCubic = false;
    };

    void writeAnimations() {
        if (m_character.m_clips.empty()) {
            return;
        }
        m_json.key("animations").beginArray();
        for (const Clip& clip : m_character.m_clips) {
            writeAnimation(clip);
        }
        m_json.endArray();
    }

    void writeAnimation(const Clip& clip) {
        std::vector<Channel> channels;
        std::vector<float> times;
        std::vector<float> values;
        const std::size_t firstAccessor = m_accessors.size();
        const auto add = [&](std::size_t node, std::string_view path, const Curve& curve, std::string_view type) {
            if (curve.keys() == 0) {
                return;
            }
            Channel channel{.m_node = node, .m_path = path, .m_isCubic = curve.keys() > 1};
            channel.m_times = addAccessor(
                {.m_offset = times.size() * sizeof(float),
                 .m_count = curve.keys(),
                 .m_least = {curve.m_seconds.front()},
                 .m_most = {curve.m_seconds.back()}});
            times.insert(times.end(), curve.m_seconds.begin(), curve.m_seconds.end());
            channel.m_values = addAccessor(
                {.m_view = 1,
                 .m_offset = values.size() * sizeof(float),
                 .m_type = type,
                 .m_count = curve.keys() * (channel.m_isCubic ? 3 : 1)});
            appendKeys(curve, path == "scale" ? 3 : 1, values);
            channels.push_back(channel);
        };
        for (const Track& track : clip.m_tracks) {
            add(track.m_joint, "translation", track.m_place, "VEC3");
            add(track.m_joint, "rotation", track.m_turn, "VEC4");
            add(track.m_joint, "scale", track.m_size, "VEC3");
        }
        if (channels.empty()) {
            m_accessors.resize(firstAccessor);
            return;
        }
        const std::size_t firstView = addView(std::span<const float>(times), 0);
        addView(std::span<const float>(values), 0);
        for (std::size_t accessor = firstAccessor; accessor < m_accessors.size(); ++accessor) {
            m_accessors[accessor].m_view += firstView;
        }
        m_json.beginObject();
        m_json.key("name").value(clip.m_name);
        m_json.key("channels").beginArray();
        for (std::size_t channel = 0; channel < channels.size(); ++channel) {
            m_json.beginObject();
            m_json.key("sampler").value(std::uint64_t{channel});
            m_json.key("target").beginObject();
            m_json.key("node").value(std::uint64_t{channels[channel].m_node});
            m_json.key("path").value(channels[channel].m_path);
            m_json.endObject().endObject();
        }
        m_json.endArray();
        m_json.key("samplers").beginArray();
        for (const Channel& channel : channels) {
            m_json.beginObject();
            m_json.key("input").value(std::uint64_t{channel.m_times});
            m_json.key("interpolation").value(channel.m_isCubic ? "CUBICSPLINE" : "STEP");
            m_json.key("output").value(std::uint64_t{channel.m_values});
            m_json.endObject();
        }
        m_json.endArray();
        m_json.key("extras").beginObject();
        m_json.key("loops").value(clip.m_loops);
        m_json.key("metresPerSecond").value(static_cast<double>(clip.m_speed));
        m_json.endObject().endObject();
    }

    /// Appends the slope before each key, its value and the slope after it, or the value alone when there is one key.
    /// Each number is written `times` times.
    static void appendKeys(const Curve& curve, std::size_t times, std::vector<float>& out) {
        const auto put = [&](const std::vector<float>& numbers, std::size_t key) {
            for (std::size_t axis = 0; axis < curve.m_dimensions; ++axis) {
                out.insert(out.end(), times, numbers[key * curve.m_dimensions + axis]);
            }
        };
        for (std::size_t key = 0; key < curve.keys(); ++key) {
            if (curve.keys() > 1) {
                put(curve.m_slopes, key);
            }
            put(curve.m_values, key);
            if (curve.keys() > 1) {
                put(curve.m_slopes, key);
            }
        }
    }

    void writeMaterials() {
        m_json.key("materials").beginArray();
        for (const Material& material : m_character.m_materials) {
            const auto image = [&](std::string_view name, const std::optional<std::size_t>& place) {
                if (place.has_value()) {
                    m_json.key(name).beginObject().key("index").value(std::uint64_t{*place}).endObject();
                }
            };
            const Vec3& colour = material.m_colour;
            m_json.beginObject();
            m_json.key("name").value(material.m_name);
            m_json.key("pbrMetallicRoughness").beginObject();
            m_json.key("baseColorFactor").numbers({colour.x, colour.y, colour.z, 1.0f});
            m_json.key("metallicFactor").value(static_cast<double>(material.m_metalness));
            m_json.key("roughnessFactor").value(static_cast<double>(material.m_roughness));
            image("baseColorTexture", material.m_colours);
            image("metallicRoughnessTexture", material.m_finish);
            m_json.endObject();
            image("normalTexture", material.m_normals);
            image("occlusionTexture", material.m_finish);
            if (material.m_isCutOut) {
                m_json.key("alphaMode").value("MASK");
                m_json.key("alphaCutoff").value(CUT_OUT_AT);
            } else if (material.m_isSeeThrough) {
                m_json.key("alphaMode").value("BLEND");
            }
            if (material.m_isTwoSided) {
                m_json.key("doubleSided").value(true);
            }
            writeExtensions(material);
            m_json.endObject();
        }
        m_json.endArray();
    }

    void writeExtensions(const Material& material) {
        const bool isDull = material.m_shine < 1.0f;
        const bool isFuzzy = material.m_fuzz > 0.0f;
        if (!isDull && !isFuzzy) {
            return;
        }
        m_json.key("extensions").beginObject();
        if (isDull) {
            m_json.key("KHR_materials_specular").beginObject();
            m_json.key("specularFactor").value(static_cast<double>(material.m_shine)).endObject();
        }
        if (isFuzzy) {
            m_json.key("KHR_materials_sheen").beginObject();
            m_json.key("sheenColorFactor").numbers({material.m_fuzz, material.m_fuzz, material.m_fuzz});
            m_json.key("sheenRoughnessFactor").value(0.5).endObject();
        }
        m_json.endObject();
    }

    void writeImages() {
        if (m_character.m_images.empty()) {
            return;
        }
        m_json.key("textures").beginArray();
        for (std::size_t image = 0; image < m_character.m_images.size(); ++image) {
            m_json.beginObject();
            m_json.key("sampler").value(std::uint64_t{0});
            m_json.key("source").value(std::uint64_t{image}).endObject();
        }
        m_json.endArray();
        m_json.key("samplers").beginArray().beginObject();
        m_json.key("magFilter").value(LINEAR);
        m_json.key("minFilter").value(LINEAR_MIPS);
        m_json.key("wrapS").value(REPEAT);
        m_json.key("wrapT").value(REPEAT);
        m_json.endObject().endArray();
        m_json.key("images").beginArray();
        for (const Image& image : m_character.m_images) {
            m_json.beginObject();
            m_json.key("name").value(image.m_name);
            m_json.key("mimeType").value(image.m_kind == Image::Kind::PNG ? "image/png" : "image/jpeg");
            m_json.key("bufferView").value(std::uint64_t{addView(std::span<const std::byte>(image.m_file), 0)});
            m_json.endObject();
        }
        m_json.endArray();
    }

    void writeBuffer() {
        m_json.key("accessors").beginArray();
        for (const Accessor& accessor : m_accessors) {
            m_json.beginObject();
            m_json.key("bufferView").value(std::uint64_t{accessor.m_view});
            if (accessor.m_offset > 0) {
                m_json.key("byteOffset").value(std::uint64_t{accessor.m_offset});
            }
            m_json.key("componentType").value(accessor.m_component);
            m_json.key("count").value(std::uint64_t{accessor.m_count});
            m_json.key("type").value(accessor.m_type);
            if (accessor.m_isNormalised) {
                m_json.key("normalized").value(true);
            }
            if (!accessor.m_least.empty()) {
                m_json.key("min").numbers(accessor.m_least);
                m_json.key("max").numbers(accessor.m_most);
            }
            m_json.endObject();
        }
        m_json.endArray();
        m_json.key("bufferViews").beginArray();
        for (const View& view : m_views) {
            m_json.beginObject();
            m_json.key("buffer").value(std::uint64_t{0});
            m_json.key("byteOffset").value(std::uint64_t{view.m_offset});
            m_json.key("byteLength").value(std::uint64_t{view.m_size});
            if (view.m_target != 0) {
                m_json.key("target").value(view.m_target);
            }
            m_json.endObject();
        }
        m_json.endArray();
        m_json.key("buffers").beginArray().beginObject();
        m_json.key("byteLength").value(std::uint64_t{m_buffer.size()});
        m_json.endObject().endArray();
    }

    /// The JSON and the buffer in one file.
    [[nodiscard]] std::vector<std::byte> packed() {
        std::string json = m_json.text();
        json.resize((json.size() + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT, ' ');
        m_buffer.resize((m_buffer.size() + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT);
        std::vector<std::byte> file;
        const std::size_t size = 5 * sizeof(std::uint32_t) + json.size() + 2 * sizeof(std::uint32_t) + m_buffer.size();
        file.reserve(size);
        const auto put = [&](std::span<const std::byte> bytes) { file.insert(file.end(), bytes.begin(), bytes.end()); };
        const std::array<std::uint32_t, 5> header{
            MAGIC, VERSION, static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(json.size()), JSON_CHUNK};
        const std::array<std::uint32_t, 2> second{static_cast<std::uint32_t>(m_buffer.size()), BINARY_CHUNK};
        put(std::as_bytes(std::span(header)));
        put(std::as_bytes(std::span(json)));
        put(std::as_bytes(std::span(second)));
        put(m_buffer);
        return file;
    }

    const Character& m_character;
    JsonText m_json;
    std::vector<std::byte> m_buffer;
    std::vector<View> m_views;
    std::vector<Accessor> m_accessors;
    std::vector<WrittenMesh> m_written;
    /// What each mesh is called.
    std::vector<std::string> m_names;
};

}  // namespace

std::vector<std::byte> gltfFile(const Character& character) {
    return isComplete(character) ? GltfWriter(character).write() : std::vector<std::byte>{};
}

}  // namespace MakersDozen::Export
