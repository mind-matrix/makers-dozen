md_add_module(
    Export
    SOURCES src/BlendDocument.cpp
            src/BlendFile.cpp
            src/CurveFit.cpp
            src/ExportScene.cpp
            src/GltfFile.cpp
            src/ImageFile.cpp
            src/JointFit.cpp
            src/JsonText.cpp
    DEPENDS JunkEngine::Core
    PRIVATE_DEPENDS ThirdParty::StbImageWrite)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenExportTest
        SOURCES test/BlendFileTest.cpp
                test/CurveFitTest.cpp
                test/ExportSceneTest.cpp
                test/GltfFileTest.cpp
                test/ImageFileTest.cpp
                test/JointFitTest.cpp
        DEPENDS MakersDozen::Export ThirdParty::StbImage nlohmann_json::nlohmann_json)
    target_include_directories(MakersDozenExportTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(
        MakersDozenExportTest PRIVATE MD_TEST_BLEND_TEMPLATE="${PROJECT_SOURCE_DIR}/data/creator/export/template.blend")
endif()
