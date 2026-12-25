md_add_module(
    ToolsPhysics
    SOURCES src/RagdollFit.cpp
    DEPENDS MakersDozen::ToolsCharacter)

# Playing clips through a ragdoll needs the runtime's ragdoll and the engine's physics, which a build of md alone leaves
# out.
if(MD_BUILD_RUNTIME)
    md_add_module(
        ToolsTracking
        SOURCES src/ClipTracking.cpp
        DEPENDS MakersDozen::ToolsMotion MakersDozen::ToolsPhysics
        PRIVATE_DEPENDS MakersDozen::Ragdoll)
endif()

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsPhysicsTest
        SOURCES test/RagdollFitTest.cpp
        DEPENDS MakersDozen::ToolsPhysics)
    target_compile_definitions(MakersDozenToolsPhysicsTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}")
endif()

if(MD_BUILD_TESTS AND MD_BUILD_RUNTIME)
    md_add_test(
        MakersDozenToolsTrackingTest
        SOURCES test/ClipTrackingTest.cpp
        DEPENDS MakersDozen::ToolsTracking)
    target_compile_definitions(MakersDozenToolsTrackingTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}")
endif()
