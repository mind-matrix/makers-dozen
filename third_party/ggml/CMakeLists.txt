if(TARGET ThirdParty::Ggml)
    return()
endif()
# Version 1.0.0.
FetchContent_Declare(
    ggml
    URL https://github.com/ggml-org/ggml/archive/417a024b4fb6bc3116d41af7c067166a039bdf12.tar.gz
    URL_HASH SHA256=eb2fb2d60331e78de996f4fd3f9cee955cfcab2546b7ad64100444730f39ede7
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
block()
    set(BUILD_SHARED_LIBS OFF)
    set(GGML_ALL_WARNINGS OFF)
    set(GGML_BUILD_EXAMPLES OFF)
    set(GGML_BUILD_TESTS OFF)
    set(GGML_CCACHE OFF)
    set(GGML_LLAMAFILE ON)
    set(GGML_OPENMP OFF)
    set(GGML_VULKAN ${MD_MOTION_VULKAN})
    FetchContent_MakeAvailable(ggml)
endblock()

add_library(ThirdParty::Ggml ALIAS ggml)
