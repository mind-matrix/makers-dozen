#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Junk/Rhi/RenderDeviceInterface.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterLevels.h"
#include "MakersDozen/Creator/CharacterParts.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Creator {

/// The programs' files a character can be written into.
enum class ExportFormat : std::uint8_t {
    /// One binary glTF 2.0 file, `.glb`. With several levels of detail, the first names the others as the extension
    /// `MSFT_lod` has it.
    GLTF,
    /// A Blender file, `.blend`. Each of several levels of detail has a collection of its own. The highest one has its
    /// hair as strands.
    BLEND,
};

/// What to write.
struct ExportOrder {
    ExportFormat m_format = ExportFormat::GLTF;
    std::string m_name{"Character"};
    Expression m_expression{};
    /// The levels of detail, the most detailed first. At least one.
    std::vector<ExportDetail> m_details{ExportDetail::HIGHEST};
    /// The clips of the library, or none for all of them.
    std::vector<std::size_t> m_clips{};
    /// The most texels a picture of skin or clothes is wide and high.
    std::uint32_t m_texels = 2048;
    /// How many joints move a point at most.
    std::size_t m_mostJoints = Export::MOST_INFLUENCES;
    /// `data/creator/export/licences.txt`, which goes into the file.
    std::string m_licences{};
    /// `data/creator/export/template.blend`, for a Blender file.
    std::vector<std::byte> m_blank{};
};

/// Turns a character with its clothes, hair, rig and clips into a file for other programs. Works in short steps, so
/// that the character can be drawn meanwhile.
class CharacterExport final {
public:
    /// Starts to write `parts` of a body of `space`, moved by the clips of `library`, as `order` asks. The character's
    /// model must not show another recipe until the export is done; `device`, `space` and `library` must outlive it.
    CharacterExport(
        Junk::Rhi::RenderDeviceInterface& device,
        const CharacterParts& parts,
        const BodySpace& space,
        const MotionLibrary& library,
        ExportOrder order);

    ~CharacterExport();
    CharacterExport(const CharacterExport&) = delete;
    CharacterExport& operator=(const CharacterExport&) = delete;

    /// Goes on for a moment. Returns whether something is left to do.
    bool step();

    /// The share of the work that is done, from 0 to 1.
    [[nodiscard]] float progress() const noexcept;

    /// The file; empty, after the reason was logged, when the character could not be written. Precondition: `step` has
    /// returned `false`.
    [[nodiscard]] std::vector<std::byte> file();

private:
    struct State;

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Creator
