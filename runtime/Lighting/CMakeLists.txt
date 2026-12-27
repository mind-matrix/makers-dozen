md_add_module(
    Lighting
    SOURCES src/BakedLight.cpp
    DEPENDS JunkEngine::Core JunkEngine::Render JunkEngine::Rhi
    PRIVATE_DEPENDS JunkEngine::Assets)

if(MD_BUILD_TESTS AND TARGET JunkEngine::RhiVulkan)
    md_add_test(
        MakersDozenLightingIntegrationTest
        SOURCES test/BakedLightIntegrationTest.cpp
        DEPENDS JunkEngine::RhiVulkan MakersDozen::Lighting)
endif()
