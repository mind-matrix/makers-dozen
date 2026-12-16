md_add_module(
    ToolsCli
    SOURCES
        src/CommandLine.cpp
        src/Commands.cpp
        src/MotionCommands.cpp
    DEPENDS MakersDozen::ToolsBuild MakersDozen::ToolsMotion)

add_executable(md src/Main.cpp)
target_link_libraries(md PRIVATE MakersDozen::ToolsCli Junk::Warnings)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsCliTest
        SOURCES
            test/CommandLineTest.cpp
            test/CommandsTest.cpp
            test/MotionCommandsTest.cpp
        DEPENDS MakersDozen::ToolsCli)
    target_compile_definitions(
        MakersDozenToolsCliTest
        PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_SPEC_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data"
                MD_TEST_WARDROBE="${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()
