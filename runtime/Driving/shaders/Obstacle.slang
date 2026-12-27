/// \file
/// Obstacles on a course: plain surfaces in the colours of their corners.

#include "Junk/Render/Material.slang"
#include "Junk/Render/DynamicOcclusion.slang"
#include "Junk/Render/ReflectionProbes.slang"
#include "Junk/Render/Shadows.slang"

struct ObstacleVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 normal;
    /// rgb: the colour. a: the roughness.
    [[vk::location(2)]] float4 surface;
};

struct ObstacleVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_COLOR0)]] float4 surface;
};

[shader("vertex")]
ObstacleVaryings vertexMain(
    ObstacleVertex input,
    [[vk::location(JUNK_LOCATION_INSTANCE_MODEL0)]] JunkInstance instance) {
    ObstacleVaryings output;
    output.worldPosition = junkInstanceWorldPosition(instance, input.position);
    output.normal = junkInstanceWorldNormal(instance, input.normal);
    output.surface = input.surface;
    output.position = junkClipPosition(output.worldPosition);
    return output;
}

/// How much more light a rough surface mirrors into the eye than on average (GGX, with Hammon's shadowing).
float obstacleHighlight(float roughness, float normalDotLight, float normalDotView, float normalDotHalf) {
    const float alpha = roughness * roughness;
    const float width = normalDotHalf * normalDotHalf * (alpha * alpha - 1.0) + 1.0;
    const float hidden = lerp(2.0 * normalDotLight * normalDotView, normalDotLight + normalDotView, alpha);
    return alpha * alpha / (JUNK_PI * width * width) * 0.5 / max(hidden, 1.0e-4);
}

[shader("fragment")]
float4 fragmentMain(ObstacleVaryings input) : SV_Target0 {
    const float3 normal = normalize(input.normal);
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float roughness = input.surface.a;
    float3 diffuse = float3(0.0);
    float3 highlights = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight lamp = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(lamp, input.worldPosition, toLight);
        const float normalDotLight = saturate(dot(normal, toLight));
        if (normalDotLight > 0.0) {
            const float3 arriving = incident * (normalDotLight * junkLightShadow(lamp, input.worldPosition, normal));
            const float normalDotHalf = saturate(dot(normal, normalize(toLight + toView)));
            const float shine = obstacleHighlight(roughness, normalDotLight, normalDotView, normalDotHalf);
            diffuse += arriving;
            highlights += arriving * (0.04 * shine);
        }
    }
    const float open = junkDynamicOcclusion(input.worldPosition, normal);
    const float3 mirrored = junkReflectedRadiance(reflect(-toView, normal), roughness) *
                            junkEnvironmentBrdf(float3(0.04), roughness, normalDotView) * open;
    const float3 light = diffuse / JUNK_PI + junkAmbientLight(normal) * open;
    return junkOutputColor(input.surface.rgb * light + highlights + mirrored, 1.0);
}
