md_add_module(
    ToolsMotionModel
    SOURCES
        src/Engine.cpp
        src/GgmlMotionNetwork.cpp
        src/GgmlTextEncoder.cpp
        src/Memory.cpp
        src/ModelFile.cpp
        src/MotionGenerator.cpp
        src/Sampling.cpp
        src/TakeMaker.cpp
        src/TargetMask.cpp
        src/WordPieces.cpp
    DEPENDS MakersDozen::ToolsMotion
    PRIVATE_DEPENDS ThirdParty::Ggml)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsMotionModelTest
        SOURCES
            test/GgmlNetworksTest.cpp
            test/MotionGeneratorTest.cpp
            test/SamplingTest.cpp
            test/TestData.cpp
            test/WordPiecesTest.cpp
        DEPENDS MakersDozen::ToolsMotionModel nlohmann_json::nlohmann_json)
    target_compile_definitions(
        MakersDozenToolsMotionModelTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                                                MD_TEST_MOTION_MODEL_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data")
endif()
