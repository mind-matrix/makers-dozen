md_add_module(
    ToolsCommon
    SOURCES
        src/ArrayContainer.cpp
        src/FileIo.cpp
        src/Math.cpp
        src/ToolError.cpp
    DEPENDS
        JunkEngine::Core
        nlohmann_json::nlohmann_json)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsCommonTest
        SOURCES
            test/ArrayContainerTest.cpp
            test/MathTest.cpp
        DEPENDS MakersDozen::ToolsCommon)
endif()
