include(FetchContent)

if(MD_BUILD_TESTS)
    add_subdirectory(googletest)
endif()
if(MD_BUILD_TOOLS)
    add_subdirectory(xatlas)
endif()
