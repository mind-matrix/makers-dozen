#include "MakersDozen/Export/BlendFile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "BlendDocument.h"
#include "Junk/Core/Quat.h"

namespace MakersDozen::Export {

namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

/// What Blender calls the reflectance 0.04.
constexpr float USUAL_SPECULAR = 0.5f;
constexpr float FRAMES_PER_SECOND = 30.0f;
/// Bones shorter than this vanish when Blender edits the rig.
constexpr float SHORTEST_BONE = 0.005f;
/// How Blender marks curves whose handles stay where they are put.
constexpr std::int8_t FREE_CUBIC = 2;
/// How Blender numbers the kinds of a mesh's layers.
constexpr std::int32_t GROUPS_LAYER = 2;
constexpr std::array<std::string_view, 7> MATERIAL_NAMES{"SKIN", "EYE", "CLOTH", "HAIR", "TEETH", "ACCESSORY", "GLASS"};

/// `vector` with Z up and the character looking along -Y, as Blender has it.
Vec3 turned(const Vec3& vector) {
    return {vector.x, -vector.z, vector.y};
}

std::array<float, 3> numbersOf(const Vec3& vector) {
    return {vector.x, vector.y, vector.z};
}

/// A joint as Blender has it: a bone from its head to its tail, whose Y axis runs along it.
struct BonePlace {
    Vec3 m_head{};
    Vec3 m_tail{};
    float m_length = 0.0f;
    /// The turn of its axes in the rig: the shortest that takes Y along the bone.
    Quat m_turn{};
};

/// The shortest turn that takes the Y axis to `along`, which has the length 1.
Quat turnOfBone(const Vec3& along) {
    if (along.y < -0.999999f) {
        return {0.0f, 0.0f, 1.0f, 0.0f};
    }
    return normalize(Quat{along.z, 0.0f, -along.x, 1.0f + along.y});
}

BonePlace placeOf(const Joint& joint) {
    BonePlace place{.m_head = turned(joint.m_rest), .m_tail = turned(joint.m_end)};
    const Vec3 way = place.m_tail - place.m_head;
    place.m_length = length(way);
    if (place.m_length < SHORTEST_BONE) {
        place.m_length = SHORTEST_BONE;
        place.m_tail = place.m_head + Vec3{0.0f, 0.0f, SHORTEST_BONE};
    }
    place.m_turn = turnOfBone((place.m_tail - place.m_head) * (1.0f / place.m_length));
    return place;
}

/// The columns of the matrix of `turn`.
std::array<Vec3, 3> axesOf(const Quat& turn) {
    return {
        rotate(turn, Vec3{1.0f, 0.0f, 0.0f}),
        rotate(turn, Vec3{0.0f, 1.0f, 0.0f}),
        rotate(turn, Vec3{0.0f, 0.0f, 1.0f})};
}

/// The angle by which `turn` twists around its own Y axis more than the shortest turn to there.
float rollOf(const Quat& turn) {
    const Quat plain = turnOfBone(rotate(turn, Vec3{0.0f, 1.0f, 0.0f}));
    const Vec3 side = rotate(conjugate(plain), rotate(turn, Vec3{0.0f, 0.0f, 1.0f}));
    return std::atan2(side.x, side.z);
}

class BlendWriter final {
public:
    BlendWriter(const Character& character, BlendDocument document) :
            m_character(character), m_document(std::move(document)) {
    }

    [[nodiscard]] std::vector<std::byte> write() {
        writeImages();
        writeMaterials();
        writeRig();
        writeMeshes();
        writeActions();
        writeRigObject();
        writeCollections();
        writeCredits();
        return m_document.write();
    }

private:
    /// A mesh in the file: what its object is called, and where it is.
    struct WrittenMesh {
        std::string m_name{};
        BlendAddress m_data = 0;
    };

    [[nodiscard]] static std::string named(std::string_view kind, std::string_view name) {
        return std::string(kind).append(name);
    }

    /// Adds `block` to `unit` and returns its address.
    static BlendAddress put(BlendUnit& unit, BlendBlock block) {
        unit.m_blocks.push_back(std::move(block));
        return unit.m_blocks.back().m_address;
    }

    /// The address of the data-block `name`, or 0.
    [[nodiscard]] BlendAddress addressOf(std::string_view name) {
        const BlendUnit* const unit = m_document.find(name);
        return unit == nullptr ? 0 : unit->head().m_address;
    }

    [[nodiscard]] static BlendBlock* blockAt(BlendUnit& unit, BlendAddress address) {
        const auto found = std::ranges::find(unit.m_blocks, address, &BlendBlock::m_address);
        return found == unit.m_blocks.end() ? nullptr : &*found;
    }

    [[nodiscard]] std::vector<BlendBlock*> blocksOf(BlendUnit& unit, std::string_view type) const {
        std::vector<BlendBlock*> blocks;
        for (BlendBlock& block : unit.m_blocks) {
            if (m_document.isA(block, type)) {
                blocks.push_back(&block);
            }
        }
        return blocks;
    }

    void writeImages() {
        const BlendUnit colours = m_document.take("IMColours");
        const BlendUnit data = m_document.take("IMData");
        for (std::size_t image = 0; image < m_character.m_images.size(); ++image) {
            const Image& source = m_character.m_images[image];
            const bool isColour = std::ranges::any_of(
                m_character.m_materials, [&](const Material& material) { return material.m_colours == image; });
            BlendUnit unit = m_document.copy(isColour ? colours : data, named("IM", source.m_name));
            const std::string file = "//" + source.m_name + (source.m_kind == Image::Kind::PNG ? ".png" : ".jpg");
            m_document.setText(unit.head(), "name", file);
            m_document.set(unit.head(), "gen_x", static_cast<std::int32_t>(source.m_width));
            m_document.set(unit.head(), "gen_y", static_cast<std::int32_t>(source.m_height));
            for (BlendBlock* const packed : blocksOf(unit, "ImagePackedFile")) {
                m_document.setText(*packed, "filepath", file);
            }
            for (BlendBlock* const packed : blocksOf(unit, "PackedFile")) {
                m_document.set(*packed, "size", static_cast<std::int32_t>(source.m_file.size()));
                if (BlendBlock* const bytes = blockAt(unit, m_document.get<BlendAddress>(*packed, "data"))) {
                    BlendBlock written = m_document.makeRaw(source.m_file);
                    written.m_address = bytes->m_address;
                    *bytes = std::move(written);
                }
            }
            m_images.push_back(unit.head().m_address);
            m_document.add(std::move(unit));
        }
    }

    void writeMaterials() {
        std::array<BlendUnit, MATERIAL_NAMES.size()> kinds;
        for (std::size_t kind = 0; kind < kinds.size(); ++kind) {
            kinds[kind] = m_document.take(named("MA", MATERIAL_NAMES[kind]));
        }
        for (const Material& material : m_character.m_materials) {
            BlendUnit unit =
                m_document.copy(kinds[static_cast<std::size_t>(material.m_kind)], named("MA", material.m_name));
            const Vec3& colour = material.m_colour;
            usePicture(unit, "Colours", material.m_colours);
            usePicture(unit, "Finish", material.m_finish);
            usePicture(unit, "Normals", material.m_normals);
            if (!material.m_colours.has_value()) {
                setInput(unit, "Base Color", {colour.x, colour.y, colour.z, 1.0f});
            }
            if (!material.m_finish.has_value()) {
                setInput(unit, "Roughness", {material.m_roughness});
                setInput(unit, "Metallic", {material.m_metalness});
            }
            setInput(unit, "Specular IOR Level", {USUAL_SPECULAR * material.m_shine});
            if (!material.m_normals.has_value()) {
                dropLinksTo(unit, "Normal");
            }
            if (material.m_fuzz > 0.0f) {
                setInput(unit, "Sheen Weight", {material.m_fuzz});
            }
            m_materials.push_back(unit.head().m_address);
            m_document.add(std::move(unit));
        }
    }

    void usePicture(BlendUnit& unit, std::string_view node, const std::optional<std::size_t>& image) {
        if (BlendBlock* const found = m_document.findIn(unit, "bNode", "name", node)) {
            m_document.set(*found, "id", image.has_value() ? m_images[*image] : BlendAddress{0});
        }
    }

    /// Sets the input `name` of the surface's shader to `numbers`, and takes off what it was linked to.
    void setInput(BlendUnit& unit, std::string_view name, std::initializer_list<float> numbers) {
        dropLinksTo(unit, name);
        BlendBlock* const socket = m_document.findIn(unit, "bNodeSocket", "identifier", name);
        BlendBlock* const value =
            socket == nullptr ? nullptr : blockAt(unit, m_document.get<BlendAddress>(*socket, "default_value"));
        for (std::size_t at = 0; value != nullptr && at < numbers.size(); ++at) {
            m_document.set(*value, "value", numbers.begin()[at], 0, at);
        }
    }

    void dropLinksTo(BlendUnit& unit, std::string_view input) {
        std::vector<BlendAddress> dropped;
        for (BlendBlock* const link : blocksOf(unit, "bNodeLink")) {
            BlendBlock* const node = blockAt(unit, m_document.get<BlendAddress>(*link, "tonode"));
            BlendBlock* const socket = blockAt(unit, m_document.get<BlendAddress>(*link, "tosock"));
            const bool isDropped = node != nullptr && socket != nullptr &&
                                   m_document.text(*node, "name") == "Surface" &&
                                   m_document.text(*socket, "identifier") == input;
            if (isDropped) {
                dropped.push_back(link->m_address);
            }
        }
        std::erase_if(unit.m_blocks, [&](const BlendBlock& block) {
            return std::ranges::find(dropped, block.m_address) != dropped.end();
        });
        for (BlendBlock* const tree : blocksOf(unit, "bNodeTree")) {
            m_document.setList(*tree, "links", blocksOf(unit, "bNodeLink"));
        }
    }

    void writeRig() {
        const std::vector<Joint>& joints = m_character.m_joints;
        BlendUnit unit = m_document.take("ARRig");
        m_document.setText(unit.head(), "id.name", named("AR", m_character.m_name));
        const std::vector<BlendBlock*> samples = blocksOf(unit, "Bone");
        std::vector<BlendBlock> bones;
        for (const Joint& joint : joints) {
            m_bones.push_back(placeOf(joint));
            BlendBlock bone = m_document.make("Bone");
            if (!samples.empty()) {
                bone.m_bytes = samples.front()->m_bytes;
            }
            bones.push_back(std::move(bone));
        }
        std::vector<std::vector<BlendBlock*>> children(joints.size() + 1);
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            children[joints[joint].m_parent.value_or(joints.size())].push_back(&bones[joint]);
            writeBone(bones[joint], joint, joints[joint].m_parent);
            m_document.set(
                bones[joint],
                "parent",
                joints[joint].m_parent.has_value() ? bones[*joints[joint].m_parent].m_address : BlendAddress{0});
        }
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            m_document.setList(bones[joint], "childbase", children[joint]);
        }
        m_document.setList(unit.head(), "bonebase", children.back());
        std::vector<BlendBlock> memberships;
        sortIntoCollections(unit, bones, memberships);
        std::erase_if(unit.m_blocks, [&](const BlendBlock& block) {
            return m_document.isA(block, "Bone") || m_document.isA(block, "BoneCollectionMember");
        });
        std::ranges::move(bones, std::back_inserter(unit.m_blocks));
        std::ranges::move(memberships, std::back_inserter(unit.m_blocks));
        m_rig = unit.head().m_address;
        m_document.add(std::move(unit));
    }

    void writeBone(BlendBlock& bone, std::size_t joint, const std::optional<std::size_t>& parent) {
        const BonePlace& place = m_bones[joint];
        const BonePlace base = parent.has_value() ? m_bones[*parent] : BonePlace{};
        const Quat inside = conjugate(base.m_turn);
        const Quat turn = inside * place.m_turn;
        const Vec3 start = parent.has_value() ? base.m_tail : Vec3{};
        m_document.setText(bone, "name", m_character.m_joints[joint].m_name);
        setPlace(bone, "head", rotate(inside, place.m_head - start));
        setPlace(bone, "tail", rotate(inside, place.m_tail - start));
        setPlace(bone, "arm_head", place.m_head);
        setPlace(bone, "arm_tail", place.m_tail);
        m_document.set(bone, "roll", rollOf(turn));
        m_document.set(bone, "arm_roll", 0.0f);
        m_document.set(bone, "length", place.m_length);
        const std::array<Vec3, 3> own = axesOf(turn);
        const std::array<Vec3, 3> whole = axesOf(place.m_turn);
        for (std::size_t column = 0; column < 3; ++column) {
            const std::array<float, 3> ownNumbers = numbersOf(own[column]);
            const std::array<float, 3> wholeNumbers = numbersOf(whole[column]);
            for (std::size_t row = 0; row < 3; ++row) {
                m_document.set(bone, "bone_mat", ownNumbers[row], 0, column * 3 + row);
                m_document.set(bone, "arm_mat", wholeNumbers[row], 0, column * 4 + row);
            }
        }
        const std::array<float, 3> head = numbersOf(place.m_head);
        for (std::size_t row = 0; row < 3; ++row) {
            m_document.set(bone, "arm_mat", head[row], 0, 12 + row);
        }
    }

    void setPlace(BlendBlock& block, std::string_view path, const Vec3& place) {
        const std::array<float, 3> numbers = numbersOf(place);
        for (std::size_t axis = 0; axis < numbers.size(); ++axis) {
            m_document.set(block, path, numbers[axis], 0, axis);
        }
    }

    /// Lists each bone in the collection it is shown or hidden with.
    void sortIntoCollections(BlendUnit& unit, std::vector<BlendBlock>& bones, std::vector<BlendBlock>& memberships) {
        for (const bool areMoved : {true, false}) {
            std::vector<BlendBlock> members;
            for (std::size_t joint = 0; joint < bones.size(); ++joint) {
                if ((m_character.m_joints[joint].m_kind == JointKind::BONE) == areMoved) {
                    BlendBlock member = m_document.make("BoneCollectionMember");
                    m_document.set(member, "bone", bones[joint].m_address);
                    members.push_back(std::move(member));
                }
            }
            std::vector<BlendBlock*> items;
            for (BlendBlock& member : members) {
                items.push_back(&member);
            }
            const std::string_view name = areMoved ? "Bones" : "Soft parts";
            if (BlendBlock* const collection = m_document.findIn(unit, "BoneCollection", "name", name)) {
                m_document.setList(*collection, "bones", items);
            }
            std::ranges::move(members, std::back_inserter(memberships));
        }
    }

    void writeMeshes() {
        const BlendUnit blank = m_document.take("MESurface");
        for (std::size_t level = 0; level < m_character.m_levels.size(); ++level) {
            for (const Mesh& mesh : m_character.m_levels[level].m_meshes) {
                const std::string name = hasLevels() ? levelName(mesh.m_name, level) : mesh.m_name;
                m_meshes.push_back({.m_name = name, .m_data = writeMesh(blank, mesh, name)});
            }
        }
    }

    [[nodiscard]] bool hasLevels() const {
        return m_character.m_levels.size() > 1;
    }

    /// The places of `points`, three numbers each.
    [[nodiscard]] static std::vector<float> placesOf(std::span<const Vec3> points) {
        std::vector<float> places;
        places.reserve(points.size() * 3);
        for (const Vec3& point : points) {
            const std::array<float, 3> place = numbersOf(turned(point));
            places.insert(places.end(), place.begin(), place.end());
        }
        return places;
    }

    BlendAddress writeMesh(const BlendUnit& blank, const Mesh& mesh, const std::string& name) {
        BlendUnit unit = m_document.copy(blank, named("ME", name));
        BlendBlock head = std::move(unit.head());
        unit.m_blocks.clear();

        const std::size_t corners = mesh.m_triangles.size();
        std::vector<std::int32_t> points(corners);
        std::vector<float> uvs;
        std::vector<std::int32_t> faces;
        uvs.reserve(corners * 2);
        for (std::size_t corner = 0; corner < corners; ++corner) {
            const Mesh::Vertex& vertex = mesh.m_vertices[mesh.m_triangles[corner]];
            points[corner] = static_cast<std::int32_t>(vertex.m_point);
            uvs.insert(uvs.end(), {vertex.m_uv.x, 1.0f - vertex.m_uv.y});
        }
        for (std::size_t corner = 0; corner <= corners; corner += 3) {
            faces.push_back(static_cast<std::int32_t>(corner));
        }
        const std::vector<float> places = placesOf(mesh.m_points);
        std::vector<std::int32_t> edges;
        const std::vector<std::int32_t> cornerEdges = edgesOf(points, edges);

        m_document.set(head, "totvert", static_cast<std::int32_t>(mesh.m_points.size()));
        m_document.set(head, "totedge", static_cast<std::int32_t>(edges.size() / 2));
        m_document.set(head, "totpoly", static_cast<std::int32_t>(corners / 3));
        m_document.set(head, "totloop", static_cast<std::int32_t>(corners));
        m_document.set(
            head, "poly_offset_indices", put(unit, m_document.makeNumbers(std::span<const std::int32_t>(faces))));
        const std::array materials{m_materials[mesh.m_material]};
        m_document.set(head, "mat", put(unit, m_document.makeNumbers(std::span<const BlendAddress>(materials))));
        m_document.set(head, "totcol", std::int16_t{1});

        const BlendAddress groups = writeGroups(unit, head, mesh.m_influences);
        setLayers(
            unit,
            head,
            "vdata",
            blank,
            {{"position", put(unit, m_document.makeNumbers(std::span<const float>(places)))}, {"", groups}});
        setLayers(
            unit,
            head,
            "edata",
            blank,
            {{".edge_verts", put(unit, m_document.makeNumbers(std::span<const std::int32_t>(edges)))}});
        setLayers(unit, head, "pdata", blank, {});
        setLayers(
            unit,
            head,
            "ldata",
            blank,
            {{".corner_vert", put(unit, m_document.makeNumbers(std::span<const std::int32_t>(points)))},
             {".corner_edge", put(unit, m_document.makeNumbers(std::span<const std::int32_t>(cornerEdges)))},
             {"UVMap", put(unit, m_document.makeNumbers(std::span<const float>(uvs)))}});
        unit.m_blocks.insert(unit.m_blocks.begin(), std::move(head));
        const BlendAddress address = unit.head().m_address;
        m_document.add(std::move(unit));
        return address;
    }

    /// Writes the lines that the hair follows, a mesh of edges alone.
    BlendAddress writeLines(const Strands& strands) {
        BlendUnit unit = m_document.take("MEHair lines");
        const BlendUnit blank = unit;
        BlendBlock head = std::move(unit.head());
        unit.m_blocks.clear();
        std::vector<std::int32_t> edges;
        for (std::size_t strand = 0; strand + 1 < strands.m_starts.size(); ++strand) {
            const auto end = static_cast<std::int32_t>(strands.m_starts[strand + 1]);
            for (auto point = static_cast<std::int32_t>(strands.m_starts[strand]) + 1; point < end; ++point) {
                edges.insert(edges.end(), {point - 1, point});
            }
        }
        m_document.setText(head, "id.name", named("ME", m_character.m_name + " hair lines"));
        m_document.set(head, "totvert", static_cast<std::int32_t>(strands.m_points.size()));
        m_document.set(head, "totedge", static_cast<std::int32_t>(edges.size() / 2));
        const BlendAddress groups = writeGroups(unit, head, strands.m_influences);
        const std::vector<float> places = placesOf(strands.m_points);
        setLayers(
            unit,
            head,
            "vdata",
            blank,
            {{"position", put(unit, m_document.makeNumbers(std::span<const float>(places)))},
             {"", groups},
             {"radius", put(unit, m_document.makeNumbers(std::span<const float>(strands.m_radii)))},
             {"colour", put(unit, m_document.makeRaw(std::as_bytes(std::span(strands.m_colours))))}});
        setLayers(
            unit,
            head,
            "edata",
            blank,
            {{".edge_verts", put(unit, m_document.makeNumbers(std::span<const std::int32_t>(edges)))}});
        unit.m_blocks.insert(unit.m_blocks.begin(), std::move(head));
        const BlendAddress address = unit.head().m_address;
        m_document.add(std::move(unit));
        return address;
    }

    /// Lists the edges of the triangles whose corners are `points` in `edges`, two points each. Returns the edge that
    /// starts at each corner.
    static std::vector<std::int32_t> edgesOf(std::span<const std::int32_t> points, std::vector<std::int32_t>& edges) {
        struct Side {
            std::int32_t m_low = 0;
            std::int32_t m_high = 0;
            std::uint32_t m_corner = 0;
        };
        std::vector<Side> sides;
        sides.reserve(points.size());
        for (std::size_t corner = 0; corner < points.size(); ++corner) {
            const auto [low, high] = std::minmax(points[corner], points[corner % 3 == 2 ? corner - 2 : corner + 1]);
            sides.push_back({low, high, static_cast<std::uint32_t>(corner)});
        }
        std::ranges::sort(sides, [](const Side& a, const Side& b) {
            return a.m_low != b.m_low ? a.m_low < b.m_low : a.m_high < b.m_high;
        });
        std::vector<std::int32_t> cornerEdges(points.size());
        for (const Side& side : sides) {
            const std::size_t count = edges.size();
            if (count == 0 || edges[count - 2] != side.m_low || edges[count - 1] != side.m_high) {
                edges.insert(edges.end(), {side.m_low, side.m_high});
            }
            cornerEdges[side.m_corner] = static_cast<std::int32_t>(edges.size() / 2 - 1);
        }
        return cornerEdges;
    }

    /// A layer of a mesh's data by its name, and the block that holds it.
    struct Layer {
        std::string_view m_name{};
        BlendAddress m_data = 0;
    };

    /// Makes `path` of the mesh `head` hold `layers`, each like the one of `blank` that has its name.
    void setLayers(
        BlendUnit& unit,
        BlendBlock& head,
        const std::string& path,
        const BlendUnit& blank,
        std::initializer_list<Layer> layers) {
        BlendBlock block = m_document.make("CustomDataLayer", layers.size());
        const std::size_t size = layers.size() == 0 ? 0 : block.m_bytes.size() / layers.size();
        for (std::size_t at = 0; at < layers.size(); ++at) {
            const Layer& layer = layers.begin()[at];
            for (BlendBlock source : blank.m_blocks) {
                for (std::size_t place = 0; m_document.isA(source, "CustomDataLayer") && place < source.m_count;
                     ++place) {
                    const bool isGroups = m_document.get<std::int32_t>(source, "type", place) == GROUPS_LAYER;
                    const bool isWanted =
                        layer.m_name.empty() ? isGroups : m_document.text(source, "name", place) == layer.m_name;
                    if (isWanted) {
                        std::copy_n(
                            source.m_bytes.begin() + static_cast<std::ptrdiff_t>(size * place),
                            size,
                            block.m_bytes.begin() + static_cast<std::ptrdiff_t>(size * at));
                    }
                }
            }
            m_document.set(block, "data", layer.m_data, at);
        }
        const auto count = static_cast<std::int32_t>(layers.size());
        m_document.set(head, path + ".totlayer", count);
        m_document.set(head, path + ".maxlayer", count);
        m_document.set(head, path + ".layers", layers.size() == 0 ? BlendAddress{0} : put(unit, std::move(block)));
    }

    /// Writes a vertex group for each joint that moves some of the points of `all`, and how much of which each has.
    BlendAddress writeGroups(BlendUnit& unit, BlendBlock& head, std::span<const Influences> all) {
        std::vector<std::int32_t> groups(m_character.m_joints.size(), -1);
        std::vector<BlendBlock> names;
        std::vector<BlendBlock> shares;
        BlendBlock points = m_document.make("MDeformVert", all.size());
        for (std::size_t point = 0; point < all.size(); ++point) {
            const Influences& influences = all[point];
            const auto used = static_cast<std::size_t>(
                std::ranges::count_if(influences.m_weights, [](float weight) { return weight > 0.0f; }));
            BlendBlock weights = m_document.make("MDeformWeight", used);
            std::size_t at = 0;
            for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
                if (influences.m_weights[slot] <= 0.0f) {
                    continue;
                }
                std::int32_t& group = groups[influences.m_joints[slot]];
                if (group < 0) {
                    group = static_cast<std::int32_t>(names.size());
                    names.push_back(m_document.make("bDeformGroup"));
                    m_document.setText(names.back(), "name", m_character.m_joints[influences.m_joints[slot]].m_name);
                }
                m_document.set(weights, "def_nr", static_cast<std::int32_t>(group), at);
                m_document.set(weights, "weight", influences.m_weights[slot], at);
                ++at;
            }
            m_document.set(points, "dw", weights.m_address, point);
            m_document.set(points, "totweight", static_cast<std::int32_t>(used), point);
            shares.push_back(std::move(weights));
        }
        std::vector<BlendBlock*> items;
        for (BlendBlock& name : names) {
            items.push_back(&name);
        }
        m_document.setList(head, "vertex_group_names", items);
        std::ranges::move(names, std::back_inserter(unit.m_blocks));
        const BlendAddress address = put(unit, std::move(points));
        std::ranges::move(shares, std::back_inserter(unit.m_blocks));
        return address;
    }

    /// What a curve of Blender animates: a member of a bone's pose, by its numbers.
    struct Channel {
        std::string_view m_property{};
        const Curve* m_curve = nullptr;
        /// Per number of the property, the values and slopes that make it up: a key's numbers are multiplied by these.
        std::vector<std::vector<float>> m_shares{};
        /// Added to the values.
        std::vector<float> m_offsets{};
    };

    void writeActions() {
        const BlendUnit blank = m_document.take("ACClip");
        const BlendUnit looping = m_document.take("ACLoop");
        for (const Clip& clip : m_character.m_clips) {
            BlendUnit unit = m_document.copy(clip.m_loops ? looping : blank, named("AC", clip.m_name));
            BlendBlock head = std::move(unit.head());
            const std::vector<BlendBlock*> samples = blocksOf(unit, "FCurve");
            const BlendBlock curve = samples.empty() ? m_document.make("FCurve") : *samples.front();
            unit.m_blocks.clear();
            std::vector<BlendBlock> groups;
            std::vector<BlendBlock> curves;
            for (const Track& track : clip.m_tracks) {
                writeTrack(unit, track, curve, groups, curves);
            }
            m_document.set(head, "frame_start", 0.0f);
            m_document.set(head, "frame_end", clip.m_seconds * FRAMES_PER_SECOND);
            std::vector<BlendBlock*> items;
            for (BlendBlock& block : groups) {
                items.push_back(&block);
            }
            m_document.setList(head, "groups", items);
            items.clear();
            for (BlendBlock& block : curves) {
                items.push_back(&block);
            }
            m_document.setList(head, "curves", items);
            std::ranges::move(groups, std::back_inserter(unit.m_blocks));
            std::ranges::move(curves, std::back_inserter(unit.m_blocks));
            unit.m_blocks.insert(unit.m_blocks.begin(), std::move(head));
            m_actions.push_back(unit.head().m_address);
            m_document.add(std::move(unit));
        }
    }

    void writeTrack(
        BlendUnit& unit,
        const Track& track,
        const BlendBlock& sample,
        std::vector<BlendBlock>& groups,
        std::vector<BlendBlock>& curves) {
        const Joint& joint = m_character.m_joints[track.m_joint];
        const std::size_t first = curves.size();
        BlendBlock group = m_document.make("bActionGroup");
        m_document.setText(group, "name", joint.m_name);
        for (const Channel& channel : channelsOf(track)) {
            const std::string path = "pose.bones[\"" + joint.m_name + "\"]." + std::string(channel.m_property);
            for (std::size_t number = 0; number < channel.m_shares.size(); ++number) {
                BlendBlock curve = m_document.make("FCurve");
                curve.m_bytes = sample.m_bytes;
                m_document.set(curve, "grp", group.m_address);
                m_document.set(curve, "array_index", static_cast<std::int32_t>(number));
                m_document.set(curve, "totvert", static_cast<std::int32_t>(channel.m_curve->keys()));
                m_document.set(
                    curve,
                    "rna_path",
                    put(unit, m_document.makeRaw(std::as_bytes(std::span(path.c_str(), path.size() + 1)))));
                m_document.set(curve, "bezt", put(unit, keysOf(channel, number)));
                curves.push_back(std::move(curve));
            }
        }
        if (curves.size() > first) {
            m_document.set(group, "channels.first", curves[first].m_address);
            m_document.set(group, "channels.last", curves.back().m_address);
            groups.push_back(std::move(group));
        }
    }

    [[nodiscard]] std::vector<Channel> channelsOf(const Track& track) const {
        const std::vector<Joint>& joints = m_character.m_joints;
        const Quat inside = conjugate(m_bones[track.m_joint].m_turn);
        const std::array<Vec3, 3> columns{
            rotate(inside, turned({1.0f, 0.0f, 0.0f})),
            rotate(inside, turned({0.0f, 1.0f, 0.0f})),
            rotate(inside, turned({0.0f, 0.0f, 1.0f}))};
        const auto row = [&](std::size_t axis) {
            return std::array{numbersOf(columns[0])[axis], numbersOf(columns[1])[axis], numbersOf(columns[2])[axis]};
        };
        std::vector<Channel> channels;
        if (track.m_place.keys() > 0) {
            const std::optional<std::size_t>& parent = joints[track.m_joint].m_parent;
            const Vec3 rest = joints[track.m_joint].m_rest - (parent.has_value() ? joints[*parent].m_rest : Vec3{});
            const std::array<float, 3> away = numbersOf(rotate(inside, turned(rest)));
            Channel channel{.m_property = "location", .m_curve = &track.m_place};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const std::array<float, 3> shares = row(axis);
                channel.m_shares.emplace_back(shares.begin(), shares.end());
                channel.m_offsets.push_back(-away[axis]);
            }
            channels.push_back(std::move(channel));
        }
        if (track.m_turn.keys() > 0) {
            Channel channel{
                .m_property = "rotation_quaternion",
                .m_curve = &track.m_turn,
                .m_shares = {{0.0f, 0.0f, 0.0f, 1.0f}},
                .m_offsets = std::vector<float>(4)};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const std::array<float, 3> shares = row(axis);
                channel.m_shares.push_back({shares[0], shares[1], shares[2], 0.0f});
            }
            channels.push_back(std::move(channel));
        }
        if (track.m_size.keys() > 0) {
            channels.push_back(
                {.m_property = "scale",
                 .m_curve = &track.m_size,
                 .m_shares = {{1.0f}, {1.0f}, {1.0f}},
                 .m_offsets = std::vector<float>(3)});
        }
        return channels;
    }

    /// The keys of the number `number` of `channel`, whose handles make Blender's curve the same cubic.
    [[nodiscard]] BlendBlock keysOf(const Channel& channel, std::size_t number) {
        const Curve& curve = *channel.m_curve;
        BlendBlock keys = m_document.make("BezTriple", curve.keys());
        const auto sum = [&](const std::vector<float>& numbers, std::size_t key) {
            float total = 0.0f;
            for (std::size_t axis = 0; axis < curve.m_dimensions; ++axis) {
                total += numbers[key * curve.m_dimensions + axis] * channel.m_shares[number][axis];
            }
            return total;
        };
        for (std::size_t key = 0; key < curve.keys(); ++key) {
            const float value = sum(curve.m_values, key) + channel.m_offsets[number];
            const float slope = sum(curve.m_slopes, key);
            const float seconds = curve.m_seconds[key];
            const float before = key > 0 ? (seconds - curve.m_seconds[key - 1]) / 3.0f : 1.0f / FRAMES_PER_SECOND;
            const float after =
                key + 1 < curve.keys() ? (curve.m_seconds[key + 1] - seconds) / 3.0f : 1.0f / FRAMES_PER_SECOND;
            const std::array<float, 3> times{seconds - before, seconds, seconds + after};
            for (std::size_t handle = 0; handle < times.size(); ++handle) {
                m_document.set(keys, "vec", times[handle] * FRAMES_PER_SECOND, key, handle * 3);
                m_document.set(keys, "vec", value + slope * (times[handle] - seconds), key, handle * 3 + 1);
            }
            m_document.set(keys, "ipo", FREE_CUBIC, key);
        }
        return keys;
    }

    void writeRigObject() {
        BlendUnit rig = m_document.take("OBRig");
        m_document.setText(rig.head(), "id.name", named("OB", m_character.m_name));
        m_document.set(rig.head(), "data", m_rig);
        m_document.set(rig.head(), "pose", BlendAddress{0});
        for (BlendBlock* const animation : blocksOf(rig, "AnimData")) {
            m_document.set(*animation, "action", m_actions.empty() ? BlendAddress{0} : m_actions.front());
        }
        std::erase_if(rig.m_blocks, [&](const BlendBlock& block) {
            return m_document.isA(block, "bPose") || m_document.isA(block, "bPoseChannel");
        });
        m_rigObject = rig.head().m_address;
        m_document.add(std::move(rig));
        if (BlendUnit* const scene = m_document.find("SCScene"); scene != nullptr && !m_character.m_clips.empty()) {
            m_document.set(
                scene->head(),
                "r.efra",
                static_cast<std::int32_t>(std::lround(m_character.m_clips.front().m_seconds * FRAMES_PER_SECOND)));
        }
    }

    /// Hangs the object `unit` on the rig, and its Armature modifiers too. Returns its address.
    BlendAddress hang(BlendUnit unit) {
        m_document.set(unit.head(), "parent", m_rigObject);
        for (BlendBlock* const modifier : blocksOf(unit, "ArmatureModifierData")) {
            m_document.set(*modifier, "object", m_rigObject);
        }
        const BlendAddress address = unit.head().m_address;
        m_document.add(std::move(unit));
        return address;
    }

    BlendAddress writeObject(const BlendUnit& blank, const WrittenMesh& mesh) {
        BlendUnit unit = m_document.copy(blank, named("OB", mesh.m_name));
        const std::array materials{BlendAddress{0}};
        const std::array<std::int32_t, 1> bits{0};
        m_document.set(unit.head(), "data", mesh.m_data);
        m_document.set(unit.head(), "totcol", std::int32_t{1});
        m_document.set(unit.head(), "actcol", std::int32_t{1});
        m_document.set(unit.head(), "mat", put(unit, m_document.makeNumbers(std::span<const BlendAddress>(materials))));
        m_document.set(unit.head(), "matbits", put(unit, m_document.makeNumbers(std::span<const std::int32_t>(bits))));
        return hang(std::move(unit));
    }

    /// Writes the hair and the lines it follows, or leaves out all that belongs to them when there is none.
    std::vector<BlendAddress> writeHair() {
        if (m_character.m_strands.m_points.empty()) {
            for (const std::string_view name :
                 {"OBHair", "OBHair lines", "MEHair lines", "CVHair", "NTHair along lines", "MASTRANDS"}) {
                (void)m_document.take(name);
            }
            return {};
        }
        const BlendAddress data = writeLines(m_character.m_strands);
        BlendUnit lines = m_document.take("OBHair lines");
        m_document.set(lines.head(), "data", data);
        BlendUnit hair = m_document.take("OBHair");
        const std::string name = m_character.m_name + " hair";
        m_document.setText(lines.head(), "id.name", named("OB", name + " lines"));
        m_document.setText(hair.head(), "id.name", named("OB", name));
        for (const auto& [old, now] : {std::pair{"CVHair", "CV"}, std::pair{"MASTRANDS", "MA"}}) {
            if (BlendUnit* const unit = m_document.find(old)) {
                m_document.setText(unit->head(), "id.name", named(now, name));
            }
        }
        const BlendAddress shown = hang(std::move(hair));
        return {shown, hang(std::move(lines))};
    }

    /// Shows everything in the collection of the character. When there are several levels of detail, each has a
    /// collection of its own in there, and only the first is part of the view.
    void writeCollections() {
        const std::vector<BlendAddress> hair = writeHair();
        const BlendUnit surface = m_document.take("OBSurface");
        BlendUnit character = m_document.take("GRCharacter");
        BlendUnit scene = m_document.take("SCScene");
        m_document.setText(character.head(), "id.name", named("GR", m_character.m_name));
        std::vector<BlendAddress> all{m_rigObject};
        const std::array blanks{m_document.take("GRShown level"), m_document.take("GROther level")};
        const std::array views{takeView(scene, blanks[0]), takeView(scene, blanks[1])};
        std::vector<BlendBlock> children;
        std::vector<BlendBlock> levelViews;
        std::size_t mesh = 0;
        for (std::size_t level = 0; level < m_character.m_levels.size(); ++level) {
            std::vector<BlendAddress> objects = level == 0 ? hair : std::vector<BlendAddress>{};
            for (std::size_t own = 0; own < m_character.m_levels[level].m_meshes.size(); ++own) {
                objects.push_back(writeObject(surface, m_meshes[mesh++]));
            }
            if (!hasLevels()) {
                all.insert(all.end(), objects.begin(), objects.end());
                continue;
            }
            const std::size_t kind = level == 0 ? 0 : 1;
            BlendUnit collection = m_document.copy(blanks[kind], named("GR", levelName(m_character.m_name, level)));
            setObjects(collection, objects);
            children.push_back(m_document.make("CollectionChild"));
            m_document.set(children.back(), "collection", collection.head().m_address);
            levelViews.push_back(m_document.make("LayerCollection"));
            levelViews.back().m_bytes = views[kind].m_bytes;
            m_document.set(levelViews.back(), "collection", collection.head().m_address);
            m_document.add(std::move(collection));
        }
        setObjects(character, all);
        std::erase_if(
            character.m_blocks, [&](const BlendBlock& block) { return m_document.isA(block, "CollectionChild"); });
        setItems(character, character.head(), "children", std::move(children));
        if (BlendBlock* const view = viewOf(scene, character.head().m_address)) {
            setItems(scene, *view, "layer_collections", std::move(levelViews));
        }
        m_document.add(std::move(character));
        m_document.add(std::move(scene));
    }

    /// How the view of `scene` shows the collection at `collection`, or `nullptr`.
    [[nodiscard]] BlendBlock* viewOf(BlendUnit& scene, BlendAddress collection) {
        const std::vector<BlendBlock*> views = blocksOf(scene, "LayerCollection");
        const auto found = std::ranges::find_if(
            views, [&](BlendBlock* view) { return m_document.get<BlendAddress>(*view, "collection") == collection; });
        return found == views.end() ? nullptr : *found;
    }

    /// Takes how the view of `scene` shows `collection` out of it.
    [[nodiscard]] BlendBlock takeView(BlendUnit& scene, const BlendUnit& collection) {
        const BlendBlock* const view = viewOf(scene, collection.head().m_address);
        if (view == nullptr) {
            return {};
        }
        BlendBlock taken = *view;
        std::erase_if(scene.m_blocks, [&](const BlendBlock& block) { return block.m_address == taken.m_address; });
        return taken;
    }

    /// Makes the list `path` of `owner`, a block of `unit`, hold `blocks`.
    void setItems(BlendUnit& unit, BlendBlock& owner, std::string_view path, std::vector<BlendBlock> blocks) {
        std::vector<BlendBlock*> items;
        for (BlendBlock& block : blocks) {
            items.push_back(&block);
        }
        m_document.setList(owner, path, items);
        std::ranges::move(blocks, std::back_inserter(unit.m_blocks));
    }

    /// Makes `objects` those of `collection`.
    void setObjects(BlendUnit& collection, std::span<const BlendAddress> objects) {
        std::erase_if(
            collection.m_blocks, [&](const BlendBlock& block) { return m_document.isA(block, "CollectionObject"); });
        std::vector<BlendBlock> places;
        for (const BlendAddress object : objects) {
            places.push_back(m_document.make("CollectionObject"));
            m_document.set(places.back(), "ob", object);
        }
        setItems(collection, collection.head(), "gobject", std::move(places));
    }

    /// Writes who made what the character is made of, and its licences, into a text.
    void writeCredits() {
        BlendUnit unit = m_document.take("TXCredits");
        BlendBlock head = std::move(unit.head());
        unit.m_blocks.clear();
        std::vector<BlendBlock> lines;
        const std::string text = m_character.m_credits + "\n\n" + m_character.m_licences;
        for (std::string_view left = text;;) {
            const std::size_t end = left.find('\n');
            const std::string line(left.substr(0, end));
            lines.push_back(m_document.make("TextLine"));
            m_document.set(
                lines.back(),
                "line",
                put(unit, m_document.makeRaw(std::as_bytes(std::span(line.c_str(), line.size() + 1)))));
            m_document.set(lines.back(), "len", static_cast<std::int32_t>(line.size()));
            if (end == std::string_view::npos) {
                break;
            }
            left.remove_prefix(end + 1);
        }
        std::vector<BlendBlock*> items;
        for (BlendBlock& line : lines) {
            items.push_back(&line);
        }
        m_document.setList(head, "lines", items);
        m_document.set(head, "curl", lines.front().m_address);
        m_document.set(head, "sell", lines.front().m_address);
        m_document.set(head, "curc", std::int32_t{0});
        m_document.set(head, "selc", std::int32_t{0});
        std::ranges::move(lines, std::back_inserter(unit.m_blocks));
        unit.m_blocks.insert(unit.m_blocks.begin(), std::move(head));
        m_document.add(std::move(unit));
    }

    const Character& m_character;
    BlendDocument m_document;
    std::vector<BlendAddress> m_images{};
    std::vector<BlendAddress> m_materials{};
    std::vector<WrittenMesh> m_meshes{};
    std::vector<BlendAddress> m_actions{};
    std::vector<BonePlace> m_bones{};
    BlendAddress m_rig = 0;
    BlendAddress m_rigObject = 0;
};

}  // namespace

std::vector<std::byte> blendFile(const Character& character, std::span<const std::byte> blank) {
    std::optional<BlendDocument> document =
        isComplete(character) ? BlendDocument::read(blank) : std::optional<BlendDocument>{};
    return document.has_value() ? BlendWriter(character, std::move(*document)).write() : std::vector<std::byte>{};
}

}  // namespace MakersDozen::Export
