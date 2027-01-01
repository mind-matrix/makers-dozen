md_add_module(
    Roaming
    SOURCES src/Approach.cpp
            src/Bearing.cpp
            src/Clearance.cpp
            src/FeetOver.cpp
            src/FollowCamera.cpp
            src/GlidingBody.cpp
            src/ObstacleAhead.cpp
            src/PhysicsFloor.cpp
            src/Roamer.cpp
            src/RoamerInput.cpp
            src/RoamingMotion.cpp
    DEPENDS JunkEngine::Animation
            JunkEngine::Core
            JunkEngine::Input
            JunkEngine::Physics
            JunkEngine::Platform
            JunkEngine::Render
            MakersDozen::Creator)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenRoamingTest
        SOURCES test/ApproachTest.cpp
                test/BearingTest.cpp
                test/FeetOverTest.cpp
                test/FollowCameraTest.cpp
                test/GlidingBodyTest.cpp
                test/ObstacleAheadTest.cpp
                test/ObstacleCourseTest.cpp
                test/RoamerInputTest.cpp
                test/RoamerTest.cpp
                test/RoamingMotionTest.cpp
        DEPENDS MakersDozen::Roaming)
    target_include_directories(MakersDozenRoamingTest PRIVATE src "${PROJECT_SOURCE_DIR}/runtime/Creator/test")
    target_compile_definitions(MakersDozenRoamingTest PRIVATE MD_TEST_CREATOR_DATA="${PROJECT_SOURCE_DIR}/data/creator")
endif()
