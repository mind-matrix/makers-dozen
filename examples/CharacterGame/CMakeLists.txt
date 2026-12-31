junk_add_application(CharacterGame src/GameScene.cpp src/Main.cpp src/Player.cpp src/Stage.cpp)
target_compile_definitions(CharacterGame PRIVATE "MD_CREATOR_DATA=\"${MakersDozen_SOURCE_DIR}/data/creator\"")
target_link_libraries(
    CharacterGame
    PRIVATE JunkEngine::Animation
            JunkEngine::Assets
            JunkEngine::Core
            JunkEngine::Pbr
            JunkEngine::Physics
            JunkEngine::Platform
            JunkEngine::Render
            JunkEngine::Rhi
            JunkEngine::Runtime
            MakersDozen::Creator
            MakersDozen::Roaming
            Junk::Warnings)
set_target_properties(CharacterGame PROPERTIES OUTPUT_NAME character-game)
junk_configure_application(CharacterGame)
