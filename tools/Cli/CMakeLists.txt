# The md of an app's build has no runtime libraries; its check-physics says so.
if(MD_BUILD_RUNTIME)
    set(physicsSource src/PhysicsCommands.cpp)
    set(physicsLibrary MakersDozen::ToolsTracking)
    set(physicsTest test/PhysicsCommandsTest.cpp)
else()
    set(physicsSource src/PhysicsCommandsMissing.cpp)
    set(physicsLibrary "")
    set(physicsTest "")
endif()
md_add_module(
    ToolsCli
    SOURCES
        src/CommandLine.cpp
        src/Commands.cpp
        src/MotionCommands.cpp
        ${physicsSource}
    DEPENDS MakersDozen::ToolsBuild MakersDozen::ToolsMotion
    PRIVATE_DEPENDS ${physicsLibrary})

add_executable(md src/Main.cpp)
target_link_libraries(md PRIVATE MakersDozen::ToolsCli Junk::Warnings)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsCliTest
        SOURCES
            test/CommandLineTest.cpp
            test/CommandsTest.cpp
            test/MotionCommandsTest.cpp
            ${physicsTest}
            test/RealTakesTest.cpp
        DEPENDS MakersDozen::ToolsCli)
    target_compile_definitions(
        MakersDozenToolsCliTest
        PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_MOTION_SOURCES="${PROJECT_SOURCE_DIR}/data/motion/sources"
                MD_TEST_MOTION_TAKES="${MD_MOTION_TAKES}"
                MD_TEST_SPEC_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data"
                MD_TEST_WARDROBE="${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()
