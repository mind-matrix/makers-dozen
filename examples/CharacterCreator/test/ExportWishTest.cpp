#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "CreatorCommand.h"
#include "ExportWish.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Creator::ExportDetail;

CreatorCommand asked(const char* format, std::vector<double> numbers) {
    return {.m_verb = CommandVerb::EXPORT, .m_name = format, .m_numbers = std::move(numbers)};
}

TEST(ExportWishTest, readsOneLevelForAFormat) {
    const std::optional<ExportWish> wish = exportWish(asked("gltf", {2.0, 1024.0, 4.0, 0.0}), 9);
    ASSERT_TRUE(wish.has_value());
    EXPECT_EQ(wish->m_file, "character.glb");
    EXPECT_EQ(wish->m_format, Creator::ExportFormat::GLTF);
    EXPECT_EQ(wish->m_details, std::vector<ExportDetail>{ExportDetail::MEDIUM});
    EXPECT_EQ(wish->m_texels, 1024u);
    EXPECT_EQ(wish->m_joints, 4u);
}

TEST(ExportWishTest, namesEveryClipWhenAllAreWanted) {
    const std::optional<ExportWish> wish = exportWish(asked("gltf", {0.0, 2048.0, 4.0, 0.0}), 3);
    ASSERT_TRUE(wish.has_value());
    EXPECT_EQ(wish->m_clips, (std::vector<std::size_t>{0, 1, 2}));
}

TEST(ExportWishTest, readsAllLevelsTheMostDetailedFirst) {
    const std::optional<ExportWish> wish = exportWish(asked("blend", {4.0, 2048.0, 8.0, 0.0}), 9);
    ASSERT_TRUE(wish.has_value());
    EXPECT_EQ(wish->m_file, "character.blend");
    EXPECT_EQ(
        wish->m_details,
        (std::vector<ExportDetail>{
            ExportDetail::HIGHEST, ExportDetail::HIGH, ExportDetail::MEDIUM, ExportDetail::LOW}));
}

TEST(ExportWishTest, readsTheClipsFromTheSumOfTheirPowers) {
    const std::optional<ExportWish> wish = exportWish(asked("gltf", {0.0, 2048.0, 4.0, 37.0}), 9);
    ASSERT_TRUE(wish.has_value());
    EXPECT_EQ(wish->m_clips, (std::vector<std::size_t>{0, 2, 5}));
}

TEST(ExportWishTest, keepsTexelsAndJointsWithinWhatThereIs) {
    const std::optional<ExportWish> wish = exportWish(asked("gltf", {0.0, 90000.0, 1.0, 0.0}), 9);
    ASSERT_TRUE(wish.has_value());
    EXPECT_EQ(wish->m_texels, 2048u);
    EXPECT_EQ(wish->m_joints, 4u);
}

TEST(ExportWishTest, rejectsWhatThereIsNot) {
    EXPECT_FALSE(exportWish(asked("fbx", {0.0, 2048.0, 4.0, 0.0}), 9).has_value());
    EXPECT_FALSE(exportWish(asked("gltf", {5.0, 2048.0, 4.0, 0.0}), 9).has_value());
    EXPECT_FALSE(exportWish(asked("gltf", {0.0, 2048.0, 4.0, 512.0}), 9).has_value());
}

}  // namespace

}  // namespace MakersDozen::CharacterCreator
