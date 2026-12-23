add_executable(
    CreatorBake
    src/ArrayFileWriter.cpp
    src/HairComb.cpp
    src/Hairline.cpp
    src/HeadMeasure.cpp
    src/Main.cpp
    src/SkinMarks.cpp)
target_include_directories(CreatorBake PRIVATE "${PROJECT_SOURCE_DIR}/runtime/Creator/src")
target_link_libraries(CreatorBake PRIVATE MakersDozen::Creator ThirdParty::StbImageWrite Junk::Warnings)
set_target_properties(CreatorBake PROPERTIES OUTPUT_NAME creator-bake)
