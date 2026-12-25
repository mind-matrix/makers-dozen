# The md of an app's build has neither runtime libraries nor the motion model; the commands that need them say so.
if(MD_BUILD_RUNTIME)
    set(physicsSource src/PhysicsCommands.cpp)
    set(physicsLibrary MakersDozen::ToolsTracking)
    set(physicsTest test/PhysicsCommandsTest.cpp)
else()
    set(physicsSource src/PhysicsCommandsMissing.cpp)
    set(physicsLibrary "")
    set(physicsTest "")
endif()
if(MD_BUILD_MOTION_MODEL)
    set(modelSource src/GenerateCommands.cpp)
    set(modelLibrary MakersDozen::ToolsMotionModel)
    set(modelTest test/GenerateCommandsTest.cpp)
else()
    set(modelSource src/GenerateCommandsMissing.cpp)
    set(modelLibrary "")
    set(modelTest "")
endif()
md_add_module(
    ToolsCli
    SOURCES
        src/CommandLine.cpp
        src/Commands.cpp
        src/MotionCommands.cpp
        ${modelSource}
        ${physicsSource}
    DEPENDS MakersDozen::ToolsBuild MakersDozen::ToolsMotion
    PRIVATE_DEPENDS ${modelLibrary} ${physicsLibrary})

add_executable(md src/Main.cpp)
target_link_libraries(md PRIVATE MakersDozen::ToolsCli Junk::Warnings)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsCliTest
        SOURCES
            test/CommandLineTest.cpp
            test/CommandsTest.cpp
            ${modelTest}
            test/MotionCommandsTest.cpp
            ${physicsTest}
            test/RealTakesTest.cpp
        DEPENDS MakersDozen::ToolsCli)
    target_compile_definitions(
        MakersDozenToolsCliTest
        PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_MOTION_MODEL_DIR="${PROJECT_SOURCE_DIR}/tools/MotionModel/test/data"
                MD_TEST_MOTION_SOURCES="${PROJECT_SOURCE_DIR}/data/motion/sources"
                MD_TEST_MOTION_TAKES="${MD_MOTION_TAKES}"
                MD_TEST_SPEC_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/data"
                MD_TEST_WARDROBE="${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()

if(MD_BUILD_TESTS AND MD_BUILD_MOTION_MODEL AND TARGET JunkEngine::Cook)
    md_add_test(
        MakersDozenGeneratedClipTest
        SOURCES test/GeneratedClipTest.cpp
        DEPENDS MakersDozen::ToolsCli JunkEngine::Animation JunkEngine::Assets JunkEngine::Cook)
    target_compile_definitions(
        MakersDozenGeneratedClipTest
        PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_MOTION_MODEL_DIR="${PROJECT_SOURCE_DIR}/tools/MotionModel/test/data")
endif()
