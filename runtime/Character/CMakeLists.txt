md_add_module(
    Character
    SOURCES src/CharacterShape.cpp src/RagdollComponents.cpp src/RagdollDescription.cpp src/ShapeComponents.cpp
    DEPENDS JunkEngine::Animation JunkEngine::Components JunkEngine::Core JunkEngine::Render
            JunkEngine::SceneAnimation)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenCharacterTest
        SOURCES test/CharacterShapeTest.cpp test/RagdollComponentsTest.cpp test/RagdollDescriptionTest.cpp
                test/ShapeComponentsTest.cpp
        DEPENDS MakersDozen::Character)
endif()

if(MD_BUILD_TESTS AND TARGET MakersDozen::ToolsBuild AND TARGET JunkEngine::Cook)
    md_add_test(
        MakersDozenCharacterShapeFromBuildTest
        SOURCES test/CharacterShapeFromBuildTest.cpp
        DEPENDS MakersDozen::Character MakersDozen::ToolsBuild JunkEngine::Components JunkEngine::Cook)
    target_compile_definitions(
        MakersDozenCharacterShapeFromBuildTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                                                       MD_TEST_WARDROBE="${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()
