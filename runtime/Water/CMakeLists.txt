md_add_module(
    Water
    SOURCES src/BodyMotion.cpp
            src/FloatingHull.cpp
            src/Foil.cpp
            src/Lake.cpp
            src/RippleTexture.cpp
            src/Spray.cpp
            src/SprayCloud.cpp
            src/WakeMap.cpp
            src/WaterSurface.cpp
            src/WaveField.cpp
    DEPENDS JunkEngine::Core JunkEngine::Physics JunkEngine::Render
    PRIVATE_DEPENDS JunkEngine::Assets JunkEngine::Rhi)

foreach(family IN ITEMS WaterSurface WaterSurfaceLean)
    junk_add_material_shaders(
        MakersDozenWater
        FAMILY ${family}
        SHADER shaders/${family}.slang
        VARIANTS REFLECTION_PROBES)
endforeach()
junk_add_material_shaders(
    MakersDozenWater
    FAMILY WaterSpray
    SHADER shaders/WaterSpray.slang
    VARIANTS NONE)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenWaterTest
        SOURCES test/FloatingHullTest.cpp
                test/FoilTest.cpp
                test/LakeTest.cpp
                test/RippleTextureTest.cpp
                test/SprayTest.cpp
                test/WakeMapTest.cpp
                test/WaveFieldTest.cpp
        DEPENDS MakersDozen::Water)
    target_include_directories(MakersDozenWaterTest PRIVATE src)
    if(TARGET JunkEngine::RhiVulkan)
        md_add_test(
            MakersDozenWaterIntegrationTest
            SOURCES test/WaterSurfaceIntegrationTest.cpp
            DEPENDS JunkEngine::RhiVulkan MakersDozen::Water)
    endif()
endif()
