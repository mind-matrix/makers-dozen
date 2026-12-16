include_guard(GLOBAL)

set(MD_LOD_LEVELS_DEFAULT 2)
set(MD_LOD_RATIO_DEFAULT 0.375)

# md_add_characters(<target> SPECS <spec.character.json...> [TARGET_PROFILE pi|android|android-high|web]
#                   [WARDROBE <dir>] [DESTINATION <dir>] [OPTIONS <junk-cook args...>])
# Builds each character spec with md into ${CMAKE_CURRENT_BINARY_DIR}/MakersDozen/<target>/<name>.glb at build time,
# then cooks the glTF with the stock junk-cook through junk_cook_assets() into DESTINATION, with the spec's
# lod.levels and lod.ratio (defaults 2 and 0.375) passed as cook controls. <target> depends on the packs.
function(md_add_characters target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "TARGET_PROFILE;WARDROBE;DESTINATION" "SPECS;OPTIONS")
    if(NOT ARG_SPECS)
        message(FATAL_ERROR "md_add_characters(${target}): no SPECS given")
    endif()
    if(NOT TARGET md)
        message(FATAL_ERROR "md_add_characters(${target}): the md tool is not built; set MD_BUILD_TOOLS=ON")
    endif()
    set(buildDirectory "${CMAKE_CURRENT_BINARY_DIR}/MakersDozen/${target}")
    cmake_path(GET MD_ANNY_DATA PARENT_PATH annyDirectory)
    set(skinRegions "${annyDirectory}/skin_regions.png")
    set(wardrobeArguments "")
    set(wardrobeDependencies "")
    if(ARG_WARDROBE)
        cmake_path(ABSOLUTE_PATH ARG_WARDROBE BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
        set(wardrobeArguments --wardrobe "${ARG_WARDROBE}")
        file(GLOB_RECURSE wardrobeDependencies CONFIGURE_DEPENDS "${ARG_WARDROBE}/*")
    endif()
    set(forwarded "")
    if(ARG_TARGET_PROFILE)
        list(APPEND forwarded TARGET_PROFILE ${ARG_TARGET_PROFILE})
    endif()
    if(ARG_DESTINATION)
        list(APPEND forwarded DESTINATION ${ARG_DESTINATION})
    endif()
    foreach(spec IN LISTS ARG_SPECS)
        cmake_path(ABSOLUTE_PATH spec BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${spec}")
        file(READ "${spec}" specText)
        string(JSON name ERROR_VARIABLE nameError GET "${specText}" name)
        if(nameError)
            message(FATAL_ERROR "md_add_characters(${target}): ${spec} has no name")
        endif()
        string(JSON levels ERROR_VARIABLE levelsError GET "${specText}" lod levels)
        if(levelsError)
            set(levels ${MD_LOD_LEVELS_DEFAULT})
        endif()
        string(JSON ratio ERROR_VARIABLE ratioError GET "${specText}" lod ratio)
        if(ratioError)
            set(ratio ${MD_LOD_RATIO_DEFAULT})
        endif()
        set(glb "${buildDirectory}/${name}.glb")
        add_custom_command(
            OUTPUT "${glb}" "${buildDirectory}/${name}.report.json"
            COMMAND md build --anny "${MD_ANNY_DATA}" --output "${buildDirectory}" ${wardrobeArguments} "${spec}"
            DEPENDS md "${spec}" "${MD_ANNY_DATA}" "${skinRegions}" ${wardrobeDependencies}
            COMMENT "Building character ${name}"
            VERBATIM)
        junk_cook_assets(
            ${target}
            ASSETS "${glb}"
            ${forwarded}
            OPTIONS --set lod.levels=${levels} --set lod.ratio=${ratio} ${ARG_OPTIONS})
    endforeach()
endfunction()
