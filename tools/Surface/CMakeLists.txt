md_add_module(
    ToolsSurface
    SOURCES
        src/Atlas.cpp
        src/ClothingFit.cpp
        src/Garment.cpp
        src/GarmentShader.cpp
        src/Image.cpp
        src/MeshParts.cpp
        src/SkinShader.cpp
        src/SwayChains.cpp
        src/TriangleBudget.cpp
        src/Wardrobe.cpp
    DEPENDS MakersDozen::ToolsCharacter
    PRIVATE_DEPENDS
        ThirdParty::Meshoptimizer
        ThirdParty::StbImage
        ThirdParty::StbImageWrite
        ThirdParty::Xatlas)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsSurfaceTest
        SOURCES
            test/AtlasTest.cpp
            test/ClothingFitTest.cpp
            test/GarmentShaderTest.cpp
            test/GarmentTest.cpp
            test/ImageTest.cpp
            test/MeshPartsTest.cpp
            test/SkinShaderTest.cpp
            test/SwayChainsTest.cpp
            test/TriangleBudgetTest.cpp
            test/WardrobeTest.cpp
        DEPENDS MakersDozen::ToolsSurface)
    target_compile_definitions(
        MakersDozenToolsSurfaceTest
        PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                MD_TEST_WARDROBE="${PROJECT_SOURCE_DIR}/data/wardrobe")
endif()
