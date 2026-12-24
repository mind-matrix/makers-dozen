#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator::Testing {

/// The bytes of a file of `data/creator`; empty when it cannot be read.
[[nodiscard]] inline std::vector<std::byte> readData(const std::string& name) {
    std::ifstream file(std::filesystem::path(MD_TEST_CREATOR_DATA) / name, std::ios::binary | std::ios::ate);
    if (!file) {
        return {};
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

/// The arrays of the body the application ships.
[[nodiscard]] inline const ArrayFile& bodyFile() {
    static const std::unique_ptr<ArrayFile> FILE = ArrayFile::create(readData("body.mdca"));
    return *FILE;
}

/// The motions the application ships.
[[nodiscard]] inline const ArrayFile& motionFile() {
    static const std::unique_ptr<ArrayFile> FILE = ArrayFile::create(readData("motion.mdca"));
    return *FILE;
}

/// The bodies the application ships.
[[nodiscard]] inline const BodySpace& bodySpace() {
    static const std::unique_ptr<BodySpace> SPACE = BodySpace::create(bodyFile());
    return *SPACE;
}

}  // namespace MakersDozen::Creator::Testing
