add_executable(RagdollPlayground src/Main.cpp)
target_link_libraries(
    RagdollPlayground
    PRIVATE MakersDozen::Character
            MakersDozen::Ragdoll
            JunkEngine::Animation
            JunkEngine::Assets
            JunkEngine::Components
            JunkEngine::Core
            JunkEngine::Physics
            JunkEngine::Render
            JunkEngine::SceneAnimation
            Junk::Warnings)
set_target_properties(RagdollPlayground PROPERTIES OUTPUT_NAME ragdoll-playground)

if(TARGET md AND COMMAND junk_cook_assets)
    md_add_characters(
        RagdollPlayground
        SPECS ../characters/lead.character.json ../characters/elder.character.json
        WARDROBE "${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()
