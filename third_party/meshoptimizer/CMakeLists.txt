if(TARGET ThirdParty::Meshoptimizer)
    return()
endif()
FetchContent_Declare(
    meshoptimizer
    URL https://github.com/zeux/meshoptimizer/archive/refs/tags/v1.3.tar.gz
    URL_HASH SHA256=ca4f47d451201593904b9e3067fa54b65db94bc34ab5173864950862b748a145
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-project)
FetchContent_MakeAvailable(meshoptimizer)

add_library(MakersDozenMeshoptimizer STATIC "${meshoptimizer_SOURCE_DIR}/src/allocator.cpp"
                                            "${meshoptimizer_SOURCE_DIR}/src/simplifier.cpp")
add_library(ThirdParty::Meshoptimizer ALIAS MakersDozenMeshoptimizer)
target_include_directories(MakersDozenMeshoptimizer SYSTEM PUBLIC "${meshoptimizer_SOURCE_DIR}/src")
target_compile_options(MakersDozenMeshoptimizer PRIVATE -w)
