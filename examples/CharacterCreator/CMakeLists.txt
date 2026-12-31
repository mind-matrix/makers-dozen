junk_add_application(
    CharacterCreator
    src/CreatorCommand.cpp
    src/CreatorScene.cpp
    src/ExportWish.cpp
    src/FallPlay.cpp
    src/GroundPlan.cpp
    src/ItemStage.cpp
    src/Main.cpp
    src/MotionGuides.cpp
    src/PortraitCamera.cpp
    src/QualityKeeper.cpp
    src/RandomVehicle.cpp
    src/SceneCut.cpp
    src/SeatPlay.cpp
    src/StandingFeet.cpp
    src/TestCamera.cpp
    src/TestGround.cpp
    src/VehiclePlay.cpp
    src/WeaponHandling.cpp
    src/WeaponPlay.cpp)
target_include_directories(CharacterCreator PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(EMSCRIPTEN)
    target_sources(CharacterCreator PRIVATE src/Web/CreatorPort.cpp)
else()
    target_sources(CharacterCreator PRIVATE src/Native/CreatorPort.cpp)
    target_compile_definitions(CharacterCreator PRIVATE "MD_CREATOR_DATA=\"${MakersDozen_SOURCE_DIR}/data/creator\"")
endif()
target_link_libraries(
    CharacterCreator
    PRIVATE
        JunkEngine::Core
        JunkEngine::Physics
        JunkEngine::Platform
        JunkEngine::Render
        JunkEngine::Rhi
        JunkEngine::Runtime
        JunkEngine::Upscale
        MakersDozen::Creator
        MakersDozen::Driving
        MakersDozen::Riding
        MakersDozen::Roaming
        MakersDozen::Tumbling
        MakersDozen::Vehicles
        MakersDozen::Water
        Junk::Warnings)
set_target_properties(CharacterCreator PROPERTIES OUTPUT_NAME character-creator)
junk_configure_application(CharacterCreator)
if(EMSCRIPTEN)
    set(CREATOR_SHELL_FILE "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html")
    set_target_properties(CharacterCreator PROPERTIES SUFFIX ".html" LINK_DEPENDS "${CREATOR_SHELL_FILE}")
    target_link_options(
        CharacterCreator PRIVATE "--shell-file=${CREATOR_SHELL_FILE}" "-sALLOW_MEMORY_GROWTH=1" "-sMINIFY_HTML=0")
    configure_file(web/licences.txt licences.txt COPYONLY)
endif()

if(MD_BUILD_TESTS)
    md_add_test(
        CharacterCreatorTest
        SOURCES src/CreatorCommand.cpp
                src/ExportWish.cpp
                src/GroundPlan.cpp
                src/PortraitCamera.cpp
                src/QualityKeeper.cpp
                src/RandomVehicle.cpp
                src/SceneCut.cpp
                src/WeaponHandling.cpp
                test/CreatorCommandTest.cpp
                test/ExportWishTest.cpp
                test/GroundPlanTest.cpp
                test/PortraitCameraTest.cpp
                test/QualityKeeperTest.cpp
                test/RandomVehicleTest.cpp
                test/SceneCutTest.cpp
                test/WeaponHandlingTest.cpp
        DEPENDS JunkEngine::Core
                JunkEngine::Render
                MakersDozen::Creator
                MakersDozen::Driving
                MakersDozen::Vehicles)
    target_include_directories(CharacterCreatorTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    if(TARGET JunkEngine::RhiVulkan)
        md_add_test(
            CharacterCreatorIntegrationTest
            SOURCES src/FallPlay.cpp
                    src/GroundPlan.cpp
                    src/ItemStage.cpp
                    src/MotionGuides.cpp
                    src/RandomVehicle.cpp
                    src/SceneCut.cpp
                    src/SeatPlay.cpp
                    src/StandingFeet.cpp
                    src/TestCamera.cpp
                    src/TestGround.cpp
                    src/VehiclePlay.cpp
                    src/WeaponHandling.cpp
                    src/WeaponPlay.cpp
                    test/TestGroundIntegrationTest.cpp
            DEPENDS JunkEngine::RhiVulkan
                    JunkEngine::Runtime
                    MakersDozen::Creator
                    MakersDozen::Driving
                    MakersDozen::Riding
                    MakersDozen::Roaming
                    MakersDozen::Tumbling
                    MakersDozen::Vehicles
                    MakersDozen::Water)
        target_include_directories(CharacterCreatorIntegrationTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
        target_compile_definitions(
            CharacterCreatorIntegrationTest PRIVATE "MD_CREATOR_DATA=\"${MakersDozen_SOURCE_DIR}/data/creator\"")
    endif()
endif()
