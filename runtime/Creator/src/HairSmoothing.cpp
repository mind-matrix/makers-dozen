#include "MakersDozen/Creator/HairSmoothing.h"

#include "Junk/Core/Log.h"
#include "Junk/Shaders/HairSmoothingPostProcess.h"

namespace MakersDozen::Creator {

namespace {

namespace Render = Junk::Render;

constexpr std::string_view TAG = "Creator";
constexpr float LONGEST_REACH = 16.0f;
constexpr float GREATEST_SOFTNESS = 4.0f;

void store(Render::ParameterBlock& parameters, std::string_view name, float value) {
    if (!parameters.set(name, value)) {
        JUNK_LOG_ERROR(TAG, "writeParametersFailed: parameter=", name);
    }
}

}  // namespace

std::unique_ptr<HairSmoothing> HairSmoothing::create(const HairSmoothingSettings& settings) {
    const bool isReach = settings.m_reach >= 0.0f && settings.m_reach <= LONGEST_REACH;
    const bool isSoftness = settings.m_softness >= 0.0f && settings.m_softness <= GREATEST_SOFTNESS;
    if (!isReach || !isSoftness) {
        JUNK_LOG_ERROR(
            TAG,
            "createHairSmoothingFailed: reason=settings, reach=",
            settings.m_reach,
            ", softness=",
            settings.m_softness);
        return nullptr;
    }
    return std::unique_ptr<HairSmoothing>(new HairSmoothing(settings));
}

HairSmoothing::HairSmoothing(const HairSmoothingSettings& settings) : m_settings(settings) {
}

std::string_view HairSmoothing::name() const {
    return "hairSmoothing";
}

Render::PostProcessShaderSource HairSmoothing::shader() const {
    return Junk::Shaders::HairSmoothingPostProcess::source();
}

void HairSmoothing::writeParameters(Render::ParameterBlock& parameters) const {
    store(parameters, "reach", m_settings.m_reach);
    store(parameters, "softness", m_settings.m_softness);
}

}  // namespace MakersDozen::Creator
