cmake_minimum_required(VERSION 3.25)

project(
    MakersDozen
    VERSION 0.1.0
    DESCRIPTION "Realistic, customisable characters for JunkEngine applications"
    LANGUAGES C CXX)

option(MD_BUILD_TOOLS "Build the md authoring tools and their libraries" ON)
option(MD_BUILD_MOTION_MODEL "Build what md needs to make clips from words: fetches ggml" ${PROJECT_IS_TOP_LEVEL})
option(MD_MOTION_VULKAN "Let the motion model compute on the graphics card, with Vulkan" OFF)
set(MD_MOTION_CACHE
    ""
    CACHE PATH "Directory md keeps motion models in; empty for one in the user's cache folder")
option(MD_BUILD_CREATOR_BAKE "Build the program that bakes the character creator's data" OFF)
option(MD_BUILD_RUNTIME "Build the runtime libraries apps link: Character and Ragdoll" ON)
option(MD_BUILD_EXAMPLES "Build the example apps" ${PROJECT_IS_TOP_LEVEL})
option(MD_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})
set(MD_ANNY_DATA
    "${PROJECT_SOURCE_DIR}/data/anny/anny.mdanny"
    CACHE FILEPATH "Exported Anny model data the md tools read")
set(MD_MOTION_TAKES
    ""
    CACHE PATH "Directory of real takes the tests prepare, those of each motion source in one named after it")

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(MakersDozenDependencies)
include(MakersDozenTargets)

if(MD_BUILD_TESTS)
    enable_testing()
endif()
add_subdirectory(third_party)
if(MD_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
include(MakersDozen)
if(MD_BUILD_RUNTIME)
    add_subdirectory(runtime)
endif()
if(MD_BUILD_CREATOR_BAKE AND MD_BUILD_RUNTIME)
    add_subdirectory(tools/CreatorBake)
endif()
if(MD_BUILD_EXAMPLES AND MD_BUILD_RUNTIME)
    add_subdirectory(examples)
endif()
