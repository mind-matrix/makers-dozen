md_add_module(
    Riding
    SOURCES src/Boarding.cpp
            src/Mount.cpp
            src/Rider.cpp
            src/RiderFigure.cpp
            src/Turning.cpp
    DEPENDS JunkEngine::Animation
            JunkEngine::Core
            MakersDozen::Creator
            MakersDozen::Vehicles)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenRidingTest
        SOURCES test/BoardingTest.cpp
                test/RiderFigureTest.cpp
                test/RiderTest.cpp
        DEPENDS MakersDozen::Riding)
    target_include_directories(
        MakersDozenRidingTest PRIVATE "${PROJECT_SOURCE_DIR}/runtime/Creator/test"
                                      "${PROJECT_SOURCE_DIR}/runtime/Vehicles/test")
    target_compile_definitions(MakersDozenRidingTest PRIVATE MD_TEST_CREATOR_DATA="${PROJECT_SOURCE_DIR}/data/creator")
endif()
