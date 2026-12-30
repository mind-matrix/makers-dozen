md_add_module(
    Driving
    SOURCES src/Between.cpp
            src/ChaseCamera.cpp
            src/Course.cpp
            src/CycleSections.cpp
            src/DrivenVehicle.cpp
            src/DriverInput.cpp
            src/DrivingSetup.cpp
            src/Engine.cpp
            src/ObstacleShape.cpp
            src/SideMirrors.cpp
            src/StyleDriving.cpp
            src/Traction.cpp
    DEPENDS JunkEngine::Core
            JunkEngine::Input
            JunkEngine::Physics
            JunkEngine::Platform
            JunkEngine::Render
            MakersDozen::Vehicles
    PRIVATE_DEPENDS JunkEngine::Rhi)

junk_add_material_shaders(
    MakersDozenDriving
    FAMILY Obstacle
    SHADER shaders/Obstacle.slang
    VARIANTS REFLECTION_PROBES)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenDrivingTest
        SOURCES test/ChaseCameraTest.cpp test/DriverInputTest.cpp test/DrivingSetupTest.cpp test/EngineTest.cpp test/ObstacleShapeTest.cpp
                test/TractionTest.cpp
        DEPENDS MakersDozen::Driving)
    target_include_directories(
        MakersDozenDrivingTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
                                       "${PROJECT_SOURCE_DIR}/runtime/Vehicles/test")
    if(TARGET JunkEngine::RhiVulkan)
        md_add_test(
            MakersDozenDrivingIntegrationTest
            SOURCES test/DrivenVehicleIntegrationTest.cpp
            DEPENDS JunkEngine::RhiVulkan MakersDozen::Driving)
        target_include_directories(
            MakersDozenDrivingIntegrationTest PRIVATE "${PROJECT_SOURCE_DIR}/runtime/Vehicles/test")
    endif()
endif()
