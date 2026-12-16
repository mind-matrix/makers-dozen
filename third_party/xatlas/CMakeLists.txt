if(TARGET ThirdParty::Xatlas)
    return()
endif()
FetchContent_Declare(
    xatlas
    URL https://github.com/jpcy/xatlas/archive/f700c7790aaa030e794b52ba7791a05c085faf0c.tar.gz
    URL_HASH SHA256=57b56dbedab3bf0a487e4c0ed3cc3fe79210d4a008d59a8326af59196a3487eb
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-project)
FetchContent_MakeAvailable(xatlas)

add_library(MakersDozenXatlas STATIC "${xatlas_SOURCE_DIR}/source/xatlas/xatlas.cpp")
add_library(ThirdParty::Xatlas ALIAS MakersDozenXatlas)
target_include_directories(MakersDozenXatlas SYSTEM PUBLIC "${xatlas_SOURCE_DIR}/source/xatlas")
target_compile_options(MakersDozenXatlas PRIVATE -w)
