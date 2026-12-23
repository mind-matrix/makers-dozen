#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "ArrayFileWriter.h"
#include "HairComb.h"
#include "Hairline.h"
#include "HeadMeasure.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HairStyling.h"
#include "SkinMarks.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "CreatorBake";
/// How far a loose shirt stands off the shoulders, in metres.
constexpr float CLOTHING = 0.018f;

std::vector<std::byte> read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        JUNK_LOG_ERROR(TAG, "readFailed: reason=missing, path=", path.string());
        return {};
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

bool bake(const std::filesystem::path& folder) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(read(folder / "body.mdca"));
    const std::unique_ptr<BodySpace> space = file == nullptr ? nullptr : BodySpace::create(*file);
    const std::unique_ptr<Follicles> follicles =
        space == nullptr ? nullptr : Follicles::create(*file, space->surface().surfaceSize());
    if (follicles == nullptr) {
        return false;
    }
    const BodyShape body = space->shape({});
    const float scale = headScale(body);
    std::vector<HairRoot> roots = follicles->roots(HairGroup::SCALP, body);
    const std::vector<float> hairline = hairlineDepths(roots, body.m_surface.m_positions);
    for (HairRoot& root : roots) {
        root.m_position = (root.m_position - eyeMiddle(body)) * (1.0f / scale);
    }
    const DistanceField skin = measureSkin(*space, body);
    ArrayFileWriter head;
    writeHeadSpace(*space, body, skin, CLOTHING, head);
    bool written = head.write(folder / "hair" / "head.mdca");
    for (std::uint32_t index = 0; index < static_cast<std::uint32_t>(HairStyle::COUNT); ++index) {
        const auto style = static_cast<HairStyle>(index);
        if (stylingOf(style).m_share <= 0.0f) {
            continue;
        }
        ArrayFileWriter out;
        combStyle(style, roots, hairline, skin, CLOTHING, out);
        written = out.write(folder / "hair" / (std::string(hairFile(style)) + ".mdca")) && written;
    }
    return writeSkinMarks(*file, *space, body, *follicles, hairline, folder / "skins") && written;
}

}  // namespace

}  // namespace MakersDozen::Creator

int main(int count, char** arguments) {
    if (count != 2) {
        std::fprintf(stderr, "usage: creator-bake <data/creator>\n");
        return 2;
    }
    return MakersDozen::Creator::bake(arguments[1]) ? 0 : 1;
}
