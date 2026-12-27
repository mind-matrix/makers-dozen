junk_add_application(VehicleGame src/GameScene.cpp src/LaneDriver.cpp src/Main.cpp src/Traffic.cpp)
target_link_libraries(
    VehicleGame
    PRIVATE JunkEngine::Core
            JunkEngine::Physics
            JunkEngine::Platform
            JunkEngine::Render
            JunkEngine::Rhi
            JunkEngine::Runtime
            MakersDozen::Driving
            MakersDozen::Vehicles
            Junk::Warnings)
set_target_properties(VehicleGame PROPERTIES OUTPUT_NAME vehicle-game)
junk_configure_application(VehicleGame)

if(MD_BUILD_TESTS)
    md_add_test(
        VehicleGameTest
        SOURCES src/LaneDriver.cpp test/LaneDriverTest.cpp
        DEPENDS JunkEngine::Core MakersDozen::Driving)
    target_include_directories(VehicleGameTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
endif()
