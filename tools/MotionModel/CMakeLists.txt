set(publishedModels "${PROJECT_SOURCE_DIR}/data/motion/models.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${publishedModels}")
file(READ "${publishedModels}" MD_PUBLISHED_MODELS)
configure_file(src/PublishedModelsTable.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/PublishedModelsTable.cpp" @ONLY)

md_add_module(
    ToolsMotionModel
    SOURCES
        "${CMAKE_CURRENT_BINARY_DIR}/PublishedModelsTable.cpp"
        src/Engine.cpp
        src/GgmlMotionNetwork.cpp
        src/GgmlTextEncoder.cpp
        src/Machine.cpp
        src/ModelFile.cpp
        src/ModelStore.cpp
        src/MotionGenerator.cpp
        src/Sampling.cpp
        src/TakeMaker.cpp
        src/TargetMask.cpp
        src/WordPieces.cpp
    DEPENDS MakersDozen::ToolsMotion
    PRIVATE_DEPENDS ThirdParty::Ggml)
target_include_directories(MakersDozenToolsMotionModel PRIVATE src)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsMotionModelTest
        SOURCES
            test/GgmlNetworksTest.cpp
            test/ModelStoreTest.cpp
            test/MotionGeneratorTest.cpp
            test/SamplingTest.cpp
            test/TestData.cpp
            test/WordPiecesTest.cpp
        DEPENDS MakersDozen::ToolsMotionModel nlohmann_json::nlohmann_json)
    target_compile_definitions(
        MakersDozenToolsMotionModelTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                                                MD_TEST_MOTION_MODEL_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data")
endif()
