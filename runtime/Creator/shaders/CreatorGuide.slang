/// \file
/// Marks that show where things are carried and held: one colour each, seen through what is close in front of them.

#include "Junk/Render/Material.slang"

struct GuideMaterial {
    float4 colour;
};

/// How far a mark comes towards the camera, in metres, and at most which share of the way there.
static const float COMES_FORWARD = 0.35;
static const float MOST_OF_THE_WAY = 0.5;

[[vk::binding(0, 2)]]
ConstantBuffer<GuideMaterial> material;

struct GuideVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
};

struct GuideVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldNormal;
};

[shader("vertex")]
GuideVaryings vertexMain(GuideVertex input, [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    GuideVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, input.position);
    output.worldNormal = junkInstanceWorldNormal(instance, input.normal);
    const float3 toCamera = junkFrame.cameraPosition.xyz - output.worldPosition;
    const float distance = max(length(toCamera), 1.0e-4);
    const float forward = min(COMES_FORWARD / distance, MOST_OF_THE_WAY);
    output.position = junkClipPosition(output.worldPosition + toCamera * forward);
    return output;
}

[shader("fragment")]
float4 fragmentMain(GuideVaryings input) : SV_Target0 {
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float facing = saturate(dot(normalize(input.worldNormal), toView));
    return junkOutputColor(material.colour.rgb * (0.35 + 0.65 * facing), 1.0);
}
