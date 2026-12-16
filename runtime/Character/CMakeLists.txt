md_add_module(
    Character
    SOURCES src/RagdollComponents.cpp src/RagdollDescription.cpp
    DEPENDS JunkEngine::Animation JunkEngine::Components JunkEngine::Core JunkEngine::Render)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenCharacterTest
        SOURCES test/RagdollComponentsTest.cpp test/RagdollDescriptionTest.cpp
        DEPENDS MakersDozen::Character)
endif()
