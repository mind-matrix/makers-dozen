md_add_module(
    Tumbling
    SOURCES src/HumanRagdoll.cpp src/Tumbler.cpp
    DEPENDS JunkEngine::Animation
            JunkEngine::Assets
            JunkEngine::Core
            JunkEngine::Physics
            MakersDozen::Character
            MakersDozen::Creator
            MakersDozen::Ragdoll)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenTumblingTest
        SOURCES test/HumanRagdollTest.cpp test/TumblerTest.cpp
        DEPENDS MakersDozen::Roaming MakersDozen::Tumbling)
    target_include_directories(
        MakersDozenTumblingTest PRIVATE "${PROJECT_SOURCE_DIR}/runtime/Creator/test"
                                        "${PROJECT_SOURCE_DIR}/runtime/Roaming/test")
    target_compile_definitions(MakersDozenTumblingTest PRIVATE MD_TEST_CREATOR_DATA="${PROJECT_SOURCE_DIR}/data/creator")
endif()
