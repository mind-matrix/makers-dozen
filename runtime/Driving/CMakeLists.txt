md_add_module(
    Driving
    SOURCES src/Afloat.cpp
            src/AircraftSections.cpp
            src/Between.cpp
            src/BoatDriving.cpp
            src/BoatOnWater.cpp
            src/BoatsInWater.cpp
            src/ChaseCamera.cpp
            src/Course.cpp
            src/CycleSections.cpp
            src/DrivenVehicle.cpp
            src/DriverInput.cpp
            src/DrivingSetup.cpp
            src/Engine.cpp
            src/FlightDriving.cpp
            src/FlightGear.cpp
            src/HeightKeeper.cpp
            src/HullGear.cpp
            src/HullSections.cpp
            src/ObstacleShape.cpp
            src/Rudders.cpp
            src/SailTrim.cpp
            src/SideMirrors.cpp
            src/Strokes.cpp
            src/StyleDriving.cpp
            src/TrackPlace.cpp
            src/Traction.cpp
            src/Undercarriage.cpp
            src/WheelGear.cpp
            src/Wings.cpp
    DEPENDS JunkEngine::Core
            JunkEngine::Input
            JunkEngine::Physics
            JunkEngine::Platform
            JunkEngine::Render
            MakersDozen::Vehicles
            MakersDozen::Water
    PRIVATE_DEPENDS JunkEngine::Rhi)

junk_add_material_shaders(
    MakersDozenDriving
    FAMILY Obstacle
    SHADER shaders/Obstacle.slang
    VARIANTS REFLECTION_PROBES)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenDrivingTest
        SOURCES test/BoatOnWaterTest.cpp
                test/ChaseCameraTest.cpp
                test/DriverInputTest.cpp
                test/DrivingSetupTest.cpp
                test/EngineTest.cpp
                test/HeightKeeperTest.cpp
                test/ObstacleShapeTest.cpp
                test/SailTrimTest.cpp
                test/StrokesTest.cpp
                test/TrackPlaceTest.cpp
                test/TractionTest.cpp
        DEPENDS MakersDozen::Driving)
    target_include_directories(
        MakersDozenDrivingTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
                                       "${PROJECT_SOURCE_DIR}/runtime/Vehicles/test")
    if(TARGET JunkEngine::RhiVulkan)
        md_add_test(
            MakersDozenDrivingIntegrationTest
            SOURCES test/BoatDrivingIntegrationTest.cpp test/DrivenVehicleIntegrationTest.cpp
                    test/FlightIntegrationTest.cpp
            DEPENDS JunkEngine::RhiVulkan MakersDozen::Driving)
        target_include_directories(
            MakersDozenDrivingIntegrationTest PRIVATE "${PROJECT_SOURCE_DIR}/runtime/Vehicles/test")
    endif()
endif()
