set(handPoses "${PROJECT_SOURCE_DIR}/data/motion/hand_poses.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${handPoses}")
file(READ "${handPoses}" MD_HAND_POSES)
configure_file(src/HandPosesTable.cpp.in "${CMAKE_CURRENT_BINARY_DIR}/HandPosesTable.cpp" @ONLY)

md_add_module(
    ToolsMotion
    SOURCES
        "${CMAKE_CURRENT_BINARY_DIR}/HandPosesTable.cpp"
        src/AsfAmcReader.cpp
        src/Cleanup.cpp
        src/ClipExport.cpp
        src/ClipFitting.cpp
        src/ClipLimits.cpp
        src/ClipLoop.cpp
        src/ClipTargets.cpp
        src/HandPoses.cpp
        src/KeyReduction.cpp
        src/LimbReach.cpp
        src/KeyedClip.cpp
        src/MotionClip.cpp
        src/MotionDataset.cpp
        src/MotionDigest.cpp
        src/MotionFeatures.cpp
        src/BvhReader.cpp
        src/FbxReader.cpp
        src/FootPins.cpp
        src/MotionRequest.cpp
        src/MotionSource.cpp
        src/MotionTake.cpp
        src/Retarget.cpp
        src/TakePreparation.cpp
        src/TakeRepair.cpp
    DEPENDS MakersDozen::ToolsCharacter MakersDozen::ToolsCommon MakersDozen::ToolsGltf
    PRIVATE_DEPENDS ThirdParty::Ufbx)
target_include_directories(MakersDozenToolsMotion PRIVATE src)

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
            test/MotionRequestTest.cpp
            test/MotionSourceTest.cpp
            test/RetargetTest.cpp
            test/TakePreparationTest.cpp
            test/TakeRepairTest.cpp
        DEPENDS MakersDozen::ToolsMotion)
    target_compile_definitions(
        MakersDozenToolsMotionTest PRIVATE MD_TEST_ANNY_MODEL="${MD_ANNY_DATA}"
                                           MD_TEST_MOTION_SOURCES="${PROJECT_SOURCE_DIR}/data/motion/sources")
endif()
