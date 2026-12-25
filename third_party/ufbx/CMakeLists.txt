if(TARGET ThirdParty::Ufbx)
    return()
endif()
FetchContent_Declare(
    ufbx
    URL https://github.com/ufbx/ufbx/archive/refs/tags/v0.23.0.tar.gz
    URL_HASH SHA256=efaed6c51f9c202e35255775775e3929d0c6978ddbb5cb888299f14d36c3c365
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-project)
FetchContent_MakeAvailable(ufbx)

add_library(MakersDozenUfbx STATIC "${ufbx_SOURCE_DIR}/ufbx.c")
add_library(ThirdParty::Ufbx ALIAS MakersDozenUfbx)
target_include_directories(MakersDozenUfbx SYSTEM PUBLIC "${ufbx_SOURCE_DIR}")
target_compile_options(MakersDozenUfbx PRIVATE -w)
