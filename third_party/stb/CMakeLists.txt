if(TARGET ThirdParty::StbImage AND TARGET ThirdParty::StbImageWrite)
    return()
endif()

FetchContent_Declare(
    stb
    URL https://github.com/nothings/stb/archive/6b5799bae8a1fe3792691ef4b72ae26434c3e799.tar.gz
    URL_HASH SHA256=87e9ecd2d2e0cb8fa35bf5a93ea6ca3999595ea4f0a4738ed1aac0a34cbd4da9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake-project)
FetchContent_MakeAvailable(stb)

if(NOT TARGET ThirdParty::StbImage)
    add_library(MakersDozenStbImage STATIC StbImageImplementation.cpp)
    add_library(ThirdParty::StbImage ALIAS MakersDozenStbImage)
    target_include_directories(MakersDozenStbImage SYSTEM PUBLIC "${stb_SOURCE_DIR}")
    target_compile_definitions(MakersDozenStbImage PUBLIC STBI_ONLY_PNG STBI_ONLY_JPEG STBI_NO_STDIO)
    target_compile_options(MakersDozenStbImage PRIVATE -w)
endif()

if(NOT TARGET ThirdParty::StbImageWrite)
    add_library(MakersDozenStbImageWrite STATIC StbImageWriteImplementation.cpp)
    add_library(ThirdParty::StbImageWrite ALIAS MakersDozenStbImageWrite)
    target_include_directories(MakersDozenStbImageWrite SYSTEM PUBLIC "${stb_SOURCE_DIR}")
    target_compile_definitions(MakersDozenStbImageWrite PUBLIC STBI_WRITE_NO_STDIO)
    target_compile_options(MakersDozenStbImageWrite PRIVATE -w)
endif()
