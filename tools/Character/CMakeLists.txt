md_add_module(
    ToolsCharacter
    SOURCES
        src/AnnyEvaluator.cpp
        src/AnnyModel.cpp
        src/CharacterMesh.cpp
        src/CharacterSpec.cpp
        src/RigReduction.cpp
    DEPENDS MakersDozen::ToolsCommon)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsCharacterTest
        SOURCES
            test/AnnyEvaluatorTest.cpp
            test/CharacterMeshTest.cpp
            test/CharacterSpecTest.cpp
            test/RigReductionTest.cpp
        DEPENDS MakersDozen::ToolsCharacter)
    target_compile_definitions(
        MakersDozenToolsCharacterTest
        PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_ANNY_GOLDEN="${CMAKE_CURRENT_SOURCE_DIR}/test/data/anny_golden.mdanny")
endif()
