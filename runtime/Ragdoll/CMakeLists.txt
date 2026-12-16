md_add_module(
    Ragdoll
    SOURCES src/ActiveRagdoll.cpp src/AnimatedRagdoll.cpp src/ReactionController.cpp
    DEPENDS MakersDozen::Character JunkEngine::Animation JunkEngine::Core JunkEngine::Physics JunkEngine::SceneAnimation)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenRagdollTest
        SOURCES test/ActiveRagdollTest.cpp test/AnimatedRagdollTest.cpp test/ReactionControllerTest.cpp
        DEPENDS MakersDozen::Ragdoll JunkEngine::Render)
endif()

if(MD_BUILD_TESTS AND TARGET MakersDozen::ToolsBuild AND TARGET JunkEngine::Cook)
    md_add_test(
        MakersDozenRagdollFromBuildTest
        SOURCES test/RagdollFromBuildTest.cpp
        DEPENDS MakersDozen::Ragdoll MakersDozen::ToolsBuild JunkEngine::Components JunkEngine::Cook)
    target_compile_definitions(
        MakersDozenRagdollFromBuildTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                                                MD_TEST_WARDROBE="${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()
