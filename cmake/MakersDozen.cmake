include_guard(GLOBAL)

set(MD_TOOL "" CACHE FILEPATH "Host md executable for builds that do not build the tools, such as Android builds")
set(MD_SOURCE_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.." CACHE INTERNAL "MakersDozen source the host md is built from")

# md_character_outputs(<spec> <namesOut> <clipsOut>)
# Sets <namesOut> to the names of the characters md builds from the character spec <spec>: the spec's name, or for a
# spec with a creator section one name per skin tint, outfit and hair style, <name>[-<tint>][-<outfit>][-<hair style>],
# skin tints outermost. Sets <clipsOut> to the absolute paths of the clips the spec names.
function(md_character_outputs spec namesOut clipsOut)
    file(READ "${spec}" specText)
    string(JSON name ERROR_VARIABLE nameError GET "${specText}" name)
    if(nameError)
        message(FATAL_ERROR "md_character_outputs: ${spec} has no name")
    endif()
    foreach(section IN ITEMS skinTints outfits hairStyles)
        set(${section} NONE)
        string(JSON count ERROR_VARIABLE countError LENGTH "${specText}" creator ${section})
        if(countError OR count EQUAL 0)
            continue()
        endif()
        set(${section} "")
        math(EXPR last "${count} - 1")
        foreach(index RANGE ${last})
            string(JSON choice GET "${specText}" creator ${section} ${index} name)
            list(APPEND ${section} "${choice}")
        endforeach()
    endforeach()
    set(names "")
    foreach(tint IN LISTS skinTints)
        foreach(outfit IN LISTS outfits)
            foreach(hairStyle IN LISTS hairStyles)
                set(variant "${name}")
                foreach(choice IN ITEMS "${tint}" "${outfit}" "${hairStyle}")
                    if(NOT choice STREQUAL "NONE")
                        string(APPEND variant "-${choice}")
                    endif()
                endforeach()
                list(APPEND names "${variant}")
            endforeach()
        endforeach()
    endforeach()
    set(clips "")
    cmake_path(GET spec PARENT_PATH specDirectory)
    string(JSON clipCount ERROR_VARIABLE clipError LENGTH "${specText}" clips)
    if(NOT clipError AND clipCount GREATER 0)
        math(EXPR last "${clipCount} - 1")
        foreach(index RANGE ${last})
            string(JSON clip GET "${specText}" clips ${index})
            cmake_path(ABSOLUTE_PATH clip BASE_DIRECTORY "${specDirectory}" NORMALIZE)
            list(APPEND clips "${clip}")
        endforeach()
    endif()
    set(${namesOut} "${names}" PARENT_SCOPE)
    set(${clipsOut} "${clips}" PARENT_SCOPE)
endfunction()

# md_host_tool(<toolOut> <dependencyOut>)
# Sets <toolOut> to the md that builds characters on this machine and <dependencyOut> to what a custom command running
# it depends on: the md target when this build builds the tools, otherwise MD_TOOL, otherwise the md of a separate
# Release build for this machine in ${CMAKE_BINARY_DIR}/MakersDozenHostTools (the external project
# MakersDozenHostTools). That build uses this build's JunkEngine source, its FETCHCONTENT_SOURCE_DIR_* settings and
# generator, and the host compilers JUNK_HOST_CXX_COMPILER and JUNK_HOST_C_COMPILER, or the defaults.
function(md_host_tool toolOut dependencyOut)
    if(TARGET md)
        set(${toolOut} "$<TARGET_FILE:md>" PARENT_SCOPE)
        set(${dependencyOut} md PARENT_SCOPE)
        return()
    endif()
    if(MD_TOOL)
        set(${toolOut} "${MD_TOOL}" PARENT_SCOPE)
        set(${dependencyOut} "${MD_TOOL}" PARENT_SCOPE)
        return()
    endif()
    set(binaryDirectory "${CMAKE_BINARY_DIR}/MakersDozenHostTools")
    set(tool "${binaryDirectory}/tools/Cli/md")
    if(NOT TARGET MakersDozenHostTools)
        set(configureArguments
            -G "${CMAKE_GENERATOR}"
            -DCMAKE_BUILD_TYPE=Release
            -DMD_BUILD_TOOLS=ON
            -DMD_BUILD_RUNTIME=OFF
            -DMD_BUILD_EXAMPLES=OFF
            -DMD_BUILD_TESTS=OFF
            "-DMD_ANNY_DATA=${MD_ANNY_DATA}"
            "-DMD_JUNK_ENGINE_GIT_TAG=${MD_JUNK_ENGINE_GIT_TAG}")
        if(junkengine_SOURCE_DIR)
            list(APPEND configureArguments "-DFETCHCONTENT_SOURCE_DIR_JUNKENGINE=${junkengine_SOURCE_DIR}")
        endif()
        get_cmake_property(cacheVariables CACHE_VARIABLES)
        foreach(variable IN LISTS cacheVariables)
            if(variable MATCHES "^FETCHCONTENT_SOURCE_DIR_" AND NOT variable STREQUAL "FETCHCONTENT_SOURCE_DIR_JUNKENGINE"
               AND ${variable})
                list(APPEND configureArguments "-D${variable}=${${variable}}")
            endif()
        endforeach()
        if(CMAKE_MAKE_PROGRAM)
            list(APPEND configureArguments "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}")
        endif()
        if(JUNK_HOST_CXX_COMPILER)
            list(APPEND configureArguments "-DCMAKE_CXX_COMPILER=${JUNK_HOST_CXX_COMPILER}")
        endif()
        if(JUNK_HOST_C_COMPILER)
            list(APPEND configureArguments "-DCMAKE_C_COMPILER=${JUNK_HOST_C_COMPILER}")
        endif()
        include(ExternalProject)
        ExternalProject_Add(
            MakersDozenHostTools
            SOURCE_DIR "${MD_SOURCE_DIRECTORY}"
            BINARY_DIR "${binaryDirectory}"
            CONFIGURE_COMMAND
                "${CMAKE_COMMAND}" -E env --unset=CMAKE_TOOLCHAIN_FILE --unset=CC --unset=CXX --unset=CFLAGS
                --unset=CXXFLAGS --unset=LDFLAGS "${CMAKE_COMMAND}" -S <SOURCE_DIR> -B <BINARY_DIR> ${configureArguments}
            BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --target md
            BUILD_ALWAYS TRUE
            BUILD_BYPRODUCTS "${tool}"
            INSTALL_COMMAND ""
            USES_TERMINAL_CONFIGURE TRUE
            USES_TERMINAL_BUILD TRUE)
        message(STATUS "MakersDozen: md comes from the host build in ${binaryDirectory}")
    endif()
    set(${toolOut} "${tool}" PARENT_SCOPE)
    set(${dependencyOut} MakersDozenHostTools "${tool}" PARENT_SCOPE)
endfunction()

# md_add_characters(<target> SPECS <spec.character.json...> [TARGET_PROFILE pi|android|android-high|web]
#                   [WARDROBE <dir>] [DESTINATION <dir>] [OPTIONS <junk-cook args...>])
# Builds each character spec with md (md_host_tool()) into ${CMAKE_CURRENT_BINARY_DIR}/MakersDozen/<target>/ at build
# time, one <name>.glb per name md_character_outputs() gives for the spec, then cooks each glTF with the stock
# junk-cook through junk_cook_assets() into DESTINATION. The glTF's mesh carries the spec's lod.levels and lod.ratio,
# which the cook applies to that mesh. <target> depends on the packs, which are built again when the spec, its clips,
# the Anny data or the wardrobe change.
function(md_add_characters target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "TARGET_PROFILE;WARDROBE;DESTINATION" "SPECS;OPTIONS")
    if(NOT ARG_SPECS)
        message(FATAL_ERROR "md_add_characters(${target}): no SPECS given")
    endif()
    md_host_tool(mdTool mdDependency)
    set(buildDirectory "${CMAKE_CURRENT_BINARY_DIR}/MakersDozen/${target}")
    cmake_path(GET MD_ANNY_DATA PARENT_PATH annyDirectory)
    set(skinImages "${annyDirectory}/skin_regions.png" "${annyDirectory}/face_relief.png"
                   "${annyDirectory}/skin_pores.png")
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
    if(ARG_OPTIONS)
        list(APPEND forwarded OPTIONS ${ARG_OPTIONS})
    endif()
    foreach(spec IN LISTS ARG_SPECS)
        cmake_path(ABSOLUTE_PATH spec BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${spec}")
        md_character_outputs("${spec}" names clips)
        set(glbs "")
        set(outputs "")
        foreach(name IN LISTS names)
            list(APPEND glbs "${buildDirectory}/${name}.glb")
            list(APPEND outputs "${buildDirectory}/${name}.glb" "${buildDirectory}/${name}.report.json")
        endforeach()
        add_custom_command(
            OUTPUT ${outputs}
            COMMAND "${mdTool}" build --anny "${MD_ANNY_DATA}" --output "${buildDirectory}" ${wardrobeArguments}
                    "${spec}"
            DEPENDS ${mdDependency} "${spec}" ${clips} "${MD_ANNY_DATA}" ${skinImages} ${wardrobeDependencies}
            COMMENT "Building characters ${names}"
            VERBATIM)
        junk_cook_assets(
            ${target}
            ASSETS ${glbs}
            ${forwarded})
    endforeach()
endfunction()
