md_add_module(
    ToolsPhysics
    SOURCES src/RagdollFit.cpp
    DEPENDS MakersDozen::ToolsCharacter)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsPhysicsTest
        SOURCES test/RagdollFitTest.cpp
        DEPENDS MakersDozen::ToolsPhysics)
    target_compile_definitions(MakersDozenToolsPhysicsTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}")
endif()
