md_add_module(
    ToolsBuild
    SOURCES src/CharacterBuilder.cpp
    DEPENDS MakersDozen::ToolsGltf MakersDozen::ToolsPhysics MakersDozen::ToolsSurface)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsBuildTest
        SOURCES test/CharacterBuilderTest.cpp
        DEPENDS MakersDozen::ToolsBuild ThirdParty::Cgltf)
    target_compile_definitions(MakersDozenToolsBuildTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_WARDROBE="${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()
