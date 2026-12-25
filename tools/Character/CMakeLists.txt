set(jointRanges "${PROJECT_SOURCE_DIR}/data/motion/joint_ranges.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${jointRanges}")
file(READ "${jointRanges}" MD_JOINT_RANGES)
configure_file(src/JointRangesTable.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/JointRangesTable.cpp" @ONLY)

md_add_module(
    ToolsCharacter
    SOURCES
        "${CMAKE_CURRENT_BINARY_DIR}/JointRangesTable.cpp"
        src/AnnyEvaluator.cpp
        src/AnnyModel.cpp
        src/CharacterMesh.cpp
        src/CharacterSpec.cpp
        src/JointRanges.cpp
        src/RigReduction.cpp
    DEPENDS MakersDozen::ToolsCommon)
target_include_directories(MakersDozenToolsCharacter PRIVATE src)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsCharacterTest
        SOURCES
            test/AnnyEvaluatorTest.cpp
            test/CharacterMeshTest.cpp
            test/CharacterSpecTest.cpp
            test/JointRangesTest.cpp
            test/RigReductionTest.cpp
        DEPENDS MakersDozen::ToolsCharacter)
    target_compile_definitions(
        MakersDozenToolsCharacterTest
        PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_ANNY_GOLDEN="${CMAKE_CURRENT_SOURCE_DIR}/test/data/anny_golden.mdanny")
endif()
