md_add_module(
    ToolsMotion
    SOURCES
        src/AsfAmcReader.cpp
        src/Cleanup.cpp
        src/ClipExport.cpp
        src/ClipFitting.cpp
        src/ClipLimits.cpp
        src/ClipLoop.cpp
        src/ClipTargets.cpp
        src/KeyReduction.cpp
        src/LimbReach.cpp
        src/KeyedClip.cpp
        src/MotionClip.cpp
        src/MotionDataset.cpp
        src/MotionDigest.cpp
        src/MotionFeatures.cpp
        src/BvhReader.cpp
        src/FbxReader.cpp
        src/MotionSource.cpp
        src/MotionTake.cpp
        src/Retarget.cpp
        src/TakePreparation.cpp
    DEPENDS MakersDozen::ToolsCharacter MakersDozen::ToolsCommon MakersDozen::ToolsGltf
    PRIVATE_DEPENDS ThirdParty::Ufbx)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenToolsMotionTest
        SOURCES
            test/MotionReaderTest.cpp
            test/CleanupTest.cpp
            test/ClipExportTest.cpp
            test/ClipFittingTest.cpp
            test/ClipLimitsTest.cpp
            test/ClipLoopTest.cpp
            test/ClipTargetsTest.cpp
            test/KeyReductionTest.cpp
            test/FbxReaderTest.cpp
            test/KeyedClipTest.cpp
            test/MotionClipTest.cpp
            test/MotionDatasetTest.cpp
            test/MotionDigestTest.cpp
            test/MotionFeaturesTest.cpp
            test/MotionSourceTest.cpp
            test/RetargetTest.cpp
            test/TakePreparationTest.cpp
        DEPENDS MakersDozen::ToolsMotion)
    target_compile_definitions(
        MakersDozenToolsMotionTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                                           MD_TEST_MOTION_SOURCES="${PROJECT_SOURCE_DIR}/data/motion/sources")
endif()
