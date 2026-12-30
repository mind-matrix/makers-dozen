md_add_module(
    Creator
    SOURCES src/Accessory.cpp
            src/AccessoryMesh.cpp
            src/AccessoryParts.cpp
            src/Animator.cpp
            src/ArmYield.cpp
            src/ArrayFile.cpp
            src/AttachPoints.cpp
            src/BodySpace.cpp
            src/BroadFit.cpp
            src/Canvas.cpp
            src/Carrier.cpp
            src/Character.cpp
            src/CharacterExport.cpp
            src/CharacterLevels.cpp
            src/CharacterItems.cpp
            src/CharacterModel.cpp
            src/CharacterPlace.cpp
            src/CharacterRecipe.cpp
            src/ClothLayers.cpp
            src/ClothMotion.cpp
            src/ClothPaint.cpp
            src/ColourImage.cpp
            src/Creases.cpp
            src/DirectionMap.cpp
            src/DistanceField.cpp
            src/EyeMesh.cpp
            src/FabricWeave.cpp
            src/FleshJoints.cpp
            src/Follicles.cpp
            src/Garment.cpp
            src/GarmentDesign.cpp
            src/GarmentWear.cpp
            src/GpuResources.cpp
            src/HairCards.cpp
            src/HairCover.cpp
            src/HairMotion.cpp
            src/HairPress.cpp
            src/HairShade.cpp
            src/HairSmoothing.cpp
            src/HairStyling.cpp
            src/Hairdo.cpp
            src/HandGrasps.cpp
            src/HeadSpace.cpp
            src/Hems.cpp
            src/HeldAccessory.cpp
            src/HoldGuides.cpp
            src/Item.cpp
            src/ItemHolds.cpp
            src/ItemModel.cpp
            src/ItemShape.cpp
            src/JointLimits.cpp
            src/LimbGuard.cpp
            src/MarkBrushes.cpp
            src/MuscleMotion.cpp
            src/Motion.cpp
            src/MotionRecorder.cpp
            src/MovingPart.cpp
            src/Outfit.cpp
            src/OutfitCover.cpp
            src/PatternFit.cpp
            src/Print.cpp
            src/PushedSleeve.cpp
            src/RefinedSurface.cpp
            src/RibbonJoints.cpp
            src/ScalpDistance.cpp
            src/SharedTextures.cpp
            src/ShortHair.cpp
            src/ShoulderMap.cpp
            src/SkinCharts.cpp
            src/SkinMark.cpp
            src/SkinPaint.cpp
            src/SkinSheets.cpp
            src/SoftMotion.cpp
            src/Soles.cpp
            src/StrandOrder.cpp
            src/StrandSheet.cpp
            src/SurfaceLooks.cpp
            src/SurfaceMap.cpp
            src/SurfaceRings.cpp
            src/SurfaceMaps.cpp
            src/SurfaceUnwrap.cpp
            src/TuckRoom.cpp
            src/Studio.cpp
            src/StudioLight.cpp
            src/VeinNetwork.cpp
            src/WornAccessory.cpp
    DEPENDS JunkEngine::Animation JunkEngine::Assets JunkEngine::Core JunkEngine::Render JunkEngine::Rhi
            MakersDozen::Export MakersDozen::Lighting
    PRIVATE_DEPENDS ThirdParty::StbImage)

junk_add_shaders(
    MakersDozenCreator
    SHADERS shaders/ClothCanvas.slang
            shaders/ClothPrint.slang
            shaders/ClothUnwrap.slang
            shaders/EyeUnwrap.slang
            shaders/SkinCanvas.slang
            shaders/SkinRelief.slang
            shaders/SkinScar.slang
            shaders/SkinTattoo.slang
            shaders/SkinUnwrap.slang
            shaders/TextureHalve.slang
            shaders/VeinCanvas.slang)
junk_add_post_process_shaders(MakersDozenCreator SHADERS shaders/HairSmoothing.slang)
foreach(family IN ITEMS HumanAccessory HumanAccessoryLean HumanCloth HumanClothLean HumanEye HumanHead
        HumanHeadLean HumanSkin HumanSkinLean)
    junk_add_material_shaders(
        MakersDozenCreator
        FAMILY ${family}
        SHADER shaders/${family}.slang
        VARIANTS SKINNED+REFLECTION_PROBES+CUSTOM_INPUTS)
endforeach()
foreach(family IN ITEMS HumanHair HumanHairCaster)
    junk_add_material_shaders(
        MakersDozenCreator
        FAMILY ${family}
        SHADER shaders/${family}.slang
        VARIANTS SKINNED+REFLECTION_PROBES)
endforeach()
foreach(family IN ITEMS CreatorGuide CreatorItem CreatorStudio)
    junk_add_material_shaders(
        MakersDozenCreator
        FAMILY ${family}
        SHADER shaders/${family}.slang
        VARIANTS REFLECTION_PROBES)
endforeach()

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenCreatorTest
        SOURCES test/AccessoryPartsTest.cpp
                test/AccessoryTest.cpp
                test/AnimatorTest.cpp
                test/ArrayFileTest.cpp
                test/AttachPointsTest.cpp
                test/BodySpaceTest.cpp
                test/BroadFitTest.cpp
                test/CarrierTest.cpp
                test/CharacterLevelsTest.cpp
                test/CharacterPlaceTest.cpp
                test/CharacterRecipeTest.cpp
                test/ClothLayersTest.cpp
                test/ClothMotionTest.cpp
                test/ClothPaintTest.cpp
                test/ColourImageTest.cpp
                test/CreasesTest.cpp
                test/DirectionMapTest.cpp
                test/DistanceFieldTest.cpp
                test/FabricWeaveTest.cpp
                test/FleshJointsTest.cpp
                test/FolliclesTest.cpp
                test/GarmentDesignTest.cpp
                test/GarmentTest.cpp
                test/GarmentWearTest.cpp
                test/HairCardsTest.cpp
                test/HairCoverTest.cpp
                test/HairMotionTest.cpp
                test/HairPressTest.cpp
                test/HairSmoothingTest.cpp
                test/HairdoTest.cpp
                test/HandGraspsTest.cpp
                test/HeadSpaceTest.cpp
                test/HemsTest.cpp
                test/ItemShapeTest.cpp
                test/ItemTest.cpp
                test/JointLimitsTest.cpp
                test/LimbGuardTest.cpp
                test/ModelQualityTest.cpp
                test/MotionRecorderTest.cpp
                test/MotionTest.cpp
                test/MoveClearanceTest.cpp
                test/MovingPartTest.cpp
                test/MuscleMotionTest.cpp
                test/OutfitCoverTest.cpp
                test/OutfitTest.cpp
                test/PrintTest.cpp
                test/PushedSleeveTest.cpp
                test/RibbonJointsTest.cpp
                test/ScalpDistanceTest.cpp
                test/ShortHairTest.cpp
                test/ShoulderMapTest.cpp
                test/SkinChartsTest.cpp
                test/SkinMarkTest.cpp
                test/SkinPaintTest.cpp
                test/SoftMotionTest.cpp
                test/SolesTest.cpp
                test/StrandOrderTest.cpp
                test/StudioLightTest.cpp
                test/SurfaceLooksTest.cpp
                test/SurfaceMapTest.cpp
                test/SurfaceRingsTest.cpp
                test/TuckRoomTest.cpp
                test/VeinNetworkTest.cpp
                test/WornAccessoryTest.cpp
        DEPENDS MakersDozen::Creator)
    target_compile_definitions(
        MakersDozenCreatorTest PRIVATE MD_TEST_CREATOR_DATA="${PROJECT_SOURCE_DIR}/data/creator")
endif()
