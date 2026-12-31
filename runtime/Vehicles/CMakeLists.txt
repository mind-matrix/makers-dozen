md_add_module(
    Vehicles
    SOURCES src/AircraftCabin.cpp
            src/AircraftParts.cpp
            src/AircraftPlan.cpp
            src/AircraftShape.cpp
            src/AirlinerBody.cpp
            src/BicycleBody.cpp
            src/BoatHull.cpp
            src/BoatParts.cpp
            src/BoatPlan.cpp
            src/BoatShape.cpp
            src/BodyShell.cpp
            src/Cabin.cpp
            src/CabinFittings.cpp
            src/CargoBody.cpp
            src/CatamaranBody.cpp
            src/Cockpit.cpp
            src/Curve.cpp
            src/Cutout.cpp
            src/CycleChassis.cpp
            src/CycleFrame.cpp
            src/CycleParts.cpp
            src/CyclePlan.cpp
            src/CycleShape.cpp
            src/CycleWheels.cpp
            src/Dashboard.cpp
            src/DentField.cpp
            src/DirtBikeBody.cpp
            src/DoorCard.cpp
            src/DriverPlace.cpp
            src/EngineBay.cpp
            src/EngineBlock.cpp
            src/FighterBody.cpp
            src/FighterParts.cpp
            src/Fittings.cpp
            src/FloatplaneBody.cpp
            src/FlyingBoatBody.cpp
            src/Fuselage.cpp
            src/FuselageDress.cpp
            src/Hull.cpp
            src/InflatableBoatBody.cpp
            src/Interior.cpp
            src/InteriorPlan.cpp
            src/JetNacelle.cpp
            src/JetSkiBody.cpp
            src/KayakBody.cpp
            src/LightHelicopterBody.cpp
            src/LinearColour.cpp
            src/Loft.cpp
            src/MeshDraft.cpp
            src/MotorBoatBody.cpp
            src/Moulding.cpp
            src/PartFile.cpp
            src/Pod.cpp
            src/PropellerNose.cpp
            src/QuadBikeBody.cpp
            src/RacingBikeBody.cpp
            src/RegionalAirlinerBody.cpp
            src/RotorHead.cpp
            src/RowingBoatBody.cpp
            src/SailingDinghyBody.cpp
            src/SailingYachtBody.cpp
            src/Sails.cpp
            src/ScooterBody.cpp
            src/ScrapeAtlas.cpp
            src/ScrapeMap.cpp
            src/Seat.cpp
            src/SheetMesh.cpp
            src/Showroom.cpp
            src/Skin.cpp
            src/SmallParts.cpp
            src/Surroundings.cpp
            src/Topsides.cpp
            src/TransportHelicopterBody.cpp
            src/TwinFighterBody.cpp
            src/Vehicle.cpp
            src/VehicleDamage.cpp
            src/VehicleDesign.cpp
            src/VehicleFrame.cpp
            src/VehicleKit.cpp
            src/VehicleLook.cpp
            src/VehiclePlace.cpp
            src/VehicleRecipe.cpp
            src/VehicleShape.cpp
            src/VehicleStore.cpp
            src/VehicleTable.cpp
            src/WheelBuilder.cpp
            src/Wing.cpp
            src/WrappedPoint.cpp
    DEPENDS JunkEngine::Assets JunkEngine::Core JunkEngine::Render JunkEngine::Rhi
    PRIVATE_DEPENDS MakersDozen::Lighting)

foreach(family IN ITEMS VehicleGlass VehicleSurface VehicleSurfaceLean)
    junk_add_material_shaders(
        MakersDozenVehicles
        FAMILY ${family}
        SHADER shaders/${family}.slang
        VARIANTS REFLECTION_PROBES REFLECTION_PROBES+LOD_FADE)
endforeach()
junk_add_material_shaders(
    MakersDozenVehicles
    FAMILY VehicleShowroom
    SHADER shaders/VehicleShowroom.slang
    VARIANTS REFLECTION_PROBES)

if(MD_BUILD_TESTS)
    md_add_test(
        MakersDozenVehiclesTest
        SOURCES test/AircraftShapeTest.cpp
                test/BoatShapeTest.cpp
                test/CurveTest.cpp
                test/CutoutTest.cpp
                test/CycleShapeTest.cpp
                test/DentFieldTest.cpp
                test/DriverPlaceTest.cpp
                test/EngineBayTest.cpp
                test/LinearColourTest.cpp
                test/LoosePieces.cpp
                test/PartFileTest.cpp
                test/ScrapeMapTest.cpp
                test/ShowroomTest.cpp
                test/VehicleDamageTest.cpp
                test/VehicleFrameTest.cpp
                test/VehiclePlaceTest.cpp
                test/VehicleRecipeTest.cpp
                test/VehicleShapeTest.cpp
        DEPENDS MakersDozen::Vehicles)
    target_include_directories(MakersDozenVehiclesTest PRIVATE src)
    if(TARGET JunkEngine::RhiVulkan)
        md_add_test(
            MakersDozenVehiclesIntegrationTest
            SOURCES test/VehicleKitIntegrationTest.cpp
            DEPENDS JunkEngine::RhiVulkan MakersDozen::Vehicles)
    endif()
endif()
