md_add_module(PoseMix SOURCES src/PoseMix.cpp DEPENDS JunkEngine::Animation JunkEngine::Core)

if(MD_BUILD_TESTS)
    md_add_test(MakersDozenPoseMixTest SOURCES test/PoseMixTest.cpp DEPENDS MakersDozen::PoseMix)
endif()
