#include <gtest/gtest.h>

#include <utility>

#include "MakersDozen/Creator/CharacterModel.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Render::QualityTier;

TEST(ModelQualityTest, GivesHigherTiersNoLess) {
    const ModelQuality low = modelQuality(QualityTier::LOW);
    const ModelQuality medium = modelQuality(QualityTier::MEDIUM);
    const ModelQuality high = modelQuality(QualityTier::HIGH);
    EXPECT_TRUE(low.m_isLean);
    EXPECT_FALSE(medium.m_isLean || high.m_isLean);
    for (const auto& [less, more] : {std::pair{low, medium}, std::pair{medium, high}}) {
        EXPECT_LE(less.m_skinTexels, more.m_skinTexels);
        EXPECT_LE(less.m_headTexels, more.m_headTexels);
        EXPECT_LE(less.m_reliefTexels, more.m_reliefTexels);
        EXPECT_LE(less.m_clothTexels, more.m_clothTexels);
        EXPECT_LE(less.m_pictureTexels, more.m_pictureTexels);
        EXPECT_LT(less.m_garments, more.m_garments);
        EXPECT_LT(less.m_anisotropy, more.m_anisotropy);
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
