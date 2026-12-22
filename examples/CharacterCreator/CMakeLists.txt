junk_add_application(
    CharacterCreator
    src/CreatorCharacter.cpp
    src/CreatorChoices.cpp
    src/CreatorOptions.cpp
    src/CreatorScene.cpp
    src/Main.cpp
    src/TurntableCamera.cpp)
if(ANDROID)
    target_sources(CharacterCreator PRIVATE src/Android/PackSource.cpp)
else()
    target_sources(CharacterCreator PRIVATE src/Native/PackSource.cpp)
endif()
target_include_directories(CharacterCreator PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(
    CharacterCreator
    PRIVATE MakersDozen::Character
            MakersDozen::Ragdoll
            JunkEngine::Animation
            JunkEngine::Assets
            JunkEngine::Components
            JunkEngine::Core
            JunkEngine::Pbr
            JunkEngine::Platform
            JunkEngine::Render
            JunkEngine::Rhi
            JunkEngine::Runtime
            JunkEngine::SceneAnimation
            JunkEngine::Skin
            JunkEngine::SpringChains
            JunkEngine::Strand
            JunkEngine::Ui2d
            JunkEngine::Wind
            Junk::Warnings)
set_target_properties(CharacterCreator PROPERTIES OUTPUT_NAME charactercreator)
junk_configure_application(CharacterCreator)

set(creatorSpec "${CMAKE_CURRENT_SOURCE_DIR}/../characters/creator.character.json")
md_character_outputs("${creatorSpec}" creatorNames creatorClips)
list(GET creatorNames 0 creatorFirstName)
target_compile_definitions(CharacterCreator PRIVATE "MD_CREATOR_FIRST_PACK=\"${creatorFirstName}.junk\"")

set(creatorCookOptions "")
if(NOT JUNK_RHI_VULKAN)
    list(APPEND creatorCookOptions --set textures.mode=rgba8)
endif()
set(creatorDestination "${CMAKE_CURRENT_BINARY_DIR}")
if(ANDROID)
    set(creatorDestination "${CMAKE_CURRENT_BINARY_DIR}/JunkAssets/CharacterCreator")
endif()
md_add_characters(
    CharacterCreator
    SPECS "${creatorSpec}"
    WARDROBE "${PROJECT_SOURCE_DIR}/data/wardrobe"
    DESTINATION "${creatorDestination}"
    OPTIONS ${creatorCookOptions})

set(creatorFontCommit 1179807583d55291a13604e30b6affd988d08bb4)
set(creatorFontDirectory "${CMAKE_CURRENT_BINARY_DIR}/CreatorFont")
set(creatorFontFiles
    FiraSans-Regular.ttf c29556a2719bf613ef3d5e070e40d903a8965d9c081beca1375dc1e6e0f93c23
    OFL.txt 8f24842e9174beda18a556c2ae7d54f5dc444340c19a3a9ef77e23bca366adbd)
while(creatorFontFiles)
    list(POP_FRONT creatorFontFiles name hash)
    set(file "${creatorFontDirectory}/${name}")
    if(EXISTS "${file}")
        file(SHA256 "${file}" existing)
        if(existing STREQUAL hash)
            continue()
        endif()
    endif()
    message(STATUS "Downloading the character creator's font file ${name}")
    file(
        DOWNLOAD "https://raw.githubusercontent.com/google/fonts/${creatorFontCommit}/ofl/firasans/${name}"
                 "${file}.part"
        EXPECTED_HASH SHA256=${hash}
        STATUS status
        TLS_VERIFY ON)
    list(GET status 0 code)
    if(NOT code EQUAL 0)
        file(REMOVE "${file}.part")
        message(FATAL_ERROR "Cannot download the character creator's font file ${name}: ${status}")
    endif()
    file(RENAME "${file}.part" "${file}")
endwhile()
junk_cook_assets(
    CharacterCreator
    ASSETS "${PROJECT_SOURCE_DIR}/data/studio/studio.hdr"
    DESTINATION "${creatorDestination}")
junk_cook_assets(
    CharacterCreator
    ASSETS "${creatorFontDirectory}/FiraSans-Regular.ttf"
    DESTINATION "${creatorDestination}"
    OPTIONS --set font.characters=latin1)
set(creatorFontLicence "${creatorDestination}/OFL.txt")
if(ANDROID)
    junk_android_staging_directory(CharacterCreator creatorStaging)
    set(creatorFontLicence "${creatorStaging}/assets/OFL.txt")
endif()
configure_file("${creatorFontDirectory}/OFL.txt" "${creatorFontLicence}" COPYONLY)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenCharacterCreatorTest
        SOURCES test/CreatorChoicesTest.cpp
                test/CreatorOptionsTest.cpp
                test/TurntableCameraTest.cpp
                src/CreatorChoices.cpp
                src/CreatorOptions.cpp
                src/TurntableCamera.cpp
        DEPENDS MakersDozen::Character JunkEngine::Core JunkEngine::Ui2d)
    target_include_directories(MakersDozenCharacterCreatorTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
endif()
