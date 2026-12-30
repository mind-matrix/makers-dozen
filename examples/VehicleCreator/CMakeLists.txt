junk_add_application(
    VehicleCreator
    src/BoatsInWater.cpp
    src/CreatorCommand.cpp
    src/CreatorScene.cpp
    src/FramePace.cpp
    src/Main.cpp
    src/PictureKeeper.cpp
    src/ShowCamera.cpp
    src/TestTrack.cpp
    src/TrackPlace.cpp)
target_include_directories(VehicleCreator PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(EMSCRIPTEN)
    target_sources(VehicleCreator PRIVATE src/Web/CreatorPort.cpp)
else()
    target_sources(VehicleCreator PRIVATE src/Native/CreatorPort.cpp)
endif()
target_link_libraries(
    VehicleCreator
    PRIVATE
        JunkEngine::Core
        JunkEngine::Physics
        JunkEngine::Platform
        JunkEngine::Render
        JunkEngine::Rhi
        JunkEngine::Runtime
        JunkEngine::Upscale
        MakersDozen::Driving
        MakersDozen::Vehicles
        MakersDozen::Water
        Junk::Warnings)
set_target_properties(VehicleCreator PROPERTIES OUTPUT_NAME vehicle-creator)
junk_configure_application(VehicleCreator)
if(EMSCRIPTEN)
    set(VEHICLE_SHELL_FILE "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html")
    set_target_properties(VehicleCreator PROPERTIES SUFFIX ".html" LINK_DEPENDS "${VEHICLE_SHELL_FILE}")
    target_link_options(
        VehicleCreator PRIVATE "--shell-file=${VEHICLE_SHELL_FILE}" "-sALLOW_MEMORY_GROWTH=1" "-sMINIFY_HTML=0")
    configure_file(web/licences.txt licences.txt COPYONLY)
endif()

if(MD_BUILD_TESTS)
    md_add_test(
        VehicleCreatorTest
        SOURCES src/CreatorCommand.cpp
                src/FramePace.cpp
                src/PictureKeeper.cpp
                src/ShowCamera.cpp
                src/TrackPlace.cpp
                test/CreatorCommandTest.cpp
                test/FramePaceTest.cpp
                test/PageTest.cpp
                test/PictureKeeperTest.cpp
                test/ShowCameraTest.cpp
                test/TrackPlaceTest.cpp
        DEPENDS JunkEngine::Core
                JunkEngine::Physics
                JunkEngine::Render
                JunkEngine::Runtime
                MakersDozen::Driving
                MakersDozen::Vehicles
                MakersDozen::Water)
    target_include_directories(VehicleCreatorTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(
        VehicleCreatorTest PRIVATE "MD_CREATOR_PAGE=\"${CMAKE_CURRENT_SOURCE_DIR}/web/index.html\"")
endif()
