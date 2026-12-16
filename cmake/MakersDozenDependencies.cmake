include_guard(GLOBAL)

include(FetchContent)

set(MD_JUNK_ENGINE_GIT_TAG
    5dbd513bd33bf518954ee3312d0f82143772de1d
    CACHE STRING "JunkEngine tag or commit MakersDozen builds against")

if(MD_BUILD_TOOLS)
    set(JUNK_BUILD_TOOLS ON CACHE BOOL "MakersDozen tools need the JunkEngine host tools")
    set(JUNK_BUILD_COOK ON CACHE BOOL "MakersDozen tools need junk-cook and its libraries")
endif()
set(JUNK_PHYSICS ON CACHE BOOL "MakersDozen ragdolls need the Physics module")
set(JUNK_COMPONENTS ON CACHE BOOL "MakersDozen characters carry their ragdoll parts as components")

if(MD_JUNK_ENGINE_GIT_TAG MATCHES "^[0-9a-fA-F]+$")
    set(mdJunkEngineShallow FALSE)
else()
    set(mdJunkEngineShallow TRUE)
endif()
FetchContent_Declare(
    JunkEngine
    GIT_REPOSITORY https://github.com/mind-matrix/junk-engine.git
    GIT_TAG ${MD_JUNK_ENGINE_GIT_TAG}
    GIT_SHALLOW ${mdJunkEngineShallow}
    SYSTEM)
FetchContent_MakeAvailable(JunkEngine)
