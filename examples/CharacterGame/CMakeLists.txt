junk_add_application(CharacterGame src/GameScene.cpp src/Main.cpp src/Stage.cpp)
target_compile_definitions(CharacterGame PRIVATE "MD_CREATOR_DATA=\"${MakersDozen_SOURCE_DIR}/data/creator\"")
target_link_libraries(
    CharacterGame
    PRIVATE JunkEngine::Assets
            JunkEngine::Core
            JunkEngine::Pbr
            JunkEngine::Platform
            JunkEngine::Render
            JunkEngine::Rhi
            JunkEngine::Runtime
            MakersDozen::Creator
            Junk::Warnings)
set_target_properties(CharacterGame PROPERTIES OUTPUT_NAME character-game)
junk_configure_application(CharacterGame)
