md_add_module(
    ToolsGltf
    SOURCES src/CharacterGltf.cpp
    DEPENDS MakersDozen::ToolsCharacter)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsGltfTest
        SOURCES test/CharacterGltfTest.cpp
        DEPENDS MakersDozen::ToolsGltf ThirdParty::Cgltf)
endif()
