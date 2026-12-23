/// \file
/// Strands of hair drawn as ribbons that turn to the viewer. A ribbon is never thinner than a pixel; where the strand
/// would be, fewer strands are drawn instead, always the same ones. Light is scattered as Marschner et al. describe, with Karis's fits: a highlight off
/// the surface, light through the strand, and a tinted highlight off its far side, over what the mass of hair scatters.
///
/// Compiled with `CREATOR_HAIR_CASTER`, the strands are drawn into shadow maps only.

#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"

struct HairMaterial {
    /// rgb: the colour at the root. a: roughness.
    float4 root;
    /// rgb: the colour at the tip. a: how bright the highlights are.
    float4 tip;
    /// rgb: the colour of grey strands. a: the share of strands that are grey.
    float4 grey;
    /// x: a strand's greatest width in metres. y: how many pixels one metre covers one metre away. z: how much the
    /// colour varies between strands. w: how many hairs a strand stands for from afar, or how many times wider it casts
    /// its shadow.
    float4 shape;
    /// xyz: the middle of the head, which keeps light from behind it off the hair in front. w: how much it does.
    float4 head;
};

[[vk::binding(0, 2)]]
ConstantBuffer<HairMaterial> material;

struct HairVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    /// xyz: the strand's direction. w: which edge of the ribbon.
    [[vk::location(JUNK_LOCATION_TANGENT)]] float4 tangent;
    /// r: how far along the strand. g: its width as a share of the greatest. b: a number that differs between strands.
    /// a: how much of the surroundings it sees.
    [[vk::location(JUNK_LOCATION_COLOR0)]] float4 color0;
    [[vk::location(JUNK_LOCATION_JOINTS0)]] uint4 joints0;
    [[vk::location(JUNK_LOCATION_WEIGHTS0)]] float4 weights0;
};

struct HairVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldTangent;
    [[vk::location(2)]] float4 color0;
    [[vk::location(3)]] float cover;
};

[shader("vertex")]
HairVaryings vertexMain(HairVertex input) {
    HairVaryings output;
    const float4x4 skin = junkSkinMatrix(input.joints0, input.weights0);
    const float3 centre = junkSkinnedWorldPosition(input.position, skin);
    const float3 along = normalize(junkSkinnedWorldTangent(input.tangent.xyz, skin));
    const float3 offset = junkFrame.cameraPosition.xyz - centre;
    const float width = max(material.shape.x * input.color0.g, 1.0e-6);
    output.worldTangent = along;
    output.color0 = input.color0;
#if CREATOR_HAIR_CASTER
    const float3 across = normalize(cross(along, junkFrame.lights[0].directionType.xyz) + float3(1.0e-5));
    output.worldPosition = centre + across * (input.tangent.w * 0.5 * width * material.shape.w);
    output.position =
        creatorCastsShadow() ? junkClipPosition(output.worldPosition) : float4(0.0, 0.0, -2.0, 1.0);
    output.cover = 1.0;
#else
    const float distance = max(length(offset), 1.0e-3);
    const float pixel = distance / material.shape.y;
    const float drawn = max(width, pixel * 1.15);
    const float3 across = normalize(cross(along, offset) + float3(1.0e-6));
    output.worldPosition = centre + across * (input.tangent.w * 0.5 * drawn);
    output.position = junkClipPosition(output.worldPosition);
    output.cover = saturate((saturate(width * material.shape.w / drawn) - frac(input.color0.b * 37.17)) * 2.5 + 0.5);
#endif
    return output;
}

float bell(float width, float at) {
    return exp(-0.5 * at * at / (width * width)) / (2.50662827 * width);
}

/// The light a strand of `colour` scatters from `toLight` to `toView`, times the cosine it arrives at.
float3 strandScatter(float3 colour, float roughness, float shine, float3 along, float3 toView, float3 toLight, float through) {
    const float viewDotLight = dot(toView, toLight);
    const float sinLight = clamp(dot(along, toLight), -1.0, 1.0);
    const float sinView = clamp(dot(along, toView), -1.0, 1.0);
    const float cosApart = max(cos(0.5 * abs(asin(sinView) - asin(sinLight))), 0.05);
    const float3 lightAcross = toLight - along * sinLight;
    const float3 viewAcross = toView - along * sinView;
    const float cosTurn =
        dot(lightAcross, viewAcross) * rsqrt(dot(lightAcross, lightAcross) * dot(viewAcross, viewAcross) + 1.0e-4);
    const float cosHalfTurn = sqrt(saturate(0.5 + 0.5 * cosTurn));
    const float bending = 1.0 / (1.19 / cosApart + 0.36 * cosApart);
    const float tilt = 0.035;
    const float wide = roughness * roughness;
    const float sum = sinLight + sinView;

    const float sinTilt = sin(-2.0 * tilt);
    const float shift =
        2.0 * sinTilt * (cos(2.0 * tilt) * cosHalfTurn * sqrt(1.0 - sinView * sinView) + sinTilt * sinView);
    float3 light = float3(
        shine * 2.0 * bell(max(wide * 1.4142 * cosHalfTurn, 0.02), sum - shift) * 0.25 * cosHalfTurn *
        creatorFresnel(0.0465, sqrt(saturate(0.5 + 0.5 * viewDotLight))) * lerp(1.0, through, saturate(-viewDotLight)));

    const float h = cosHalfTurn * (1.0 + bending * (0.6 - 0.8 * cosTurn));
    const float enter = 1.0 - creatorFresnel(0.0465, cosApart * sqrt(saturate(1.0 - h * h)));
    const float3 crossed = pow(colour, float3(0.5 * sqrt(saturate(1.0 - h * h * bending * bending)) / cosApart));
    light += crossed * (bell(wide * 0.5 + 0.02, sum - tilt) * enter * enter * exp(-3.65 * cosTurn - 3.98) * through);

    const float bounce = creatorFresnel(0.0465, cosApart * 0.5);
    const float3 twice = pow(colour, float3(0.8 / cosApart));
    light += twice * (shine * bell(wide * 2.0, sum - 4.0 * tilt) * (1.0 - bounce) * (1.0 - bounce) * bounce *
                      exp(17.0 * cosTurn - 16.78));
    return light;
}

[shader("fragment")]
float4 fragmentMain(HairVaryings input) : SV_Target0 {
#if CREATOR_HAIR_CASTER
    return float4(0.0, 0.0, 0.0, 1.0);
#else
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const float3 along = normalize(input.worldTangent);
    const float random = input.color0.b;
    const float other = frac(random * 57.31);
    const float place = input.color0.r;
    float3 colour = lerp(material.root.rgb, material.tip.rgb, place);
    colour *= 1.0 + (other - 0.5) * material.shape.z;
    colour = lerp(colour, material.grey.rgb * (0.7 + 0.5 * other), random < material.grey.a ? 1.0 : 0.0);
    colour = clamp(colour, float3(0.003), float3(0.9));
    const float roughness = clamp(material.root.a + (other - 0.5) * 0.10, 0.12, 0.9);
    const float shine = material.tip.a;

    const float sees = input.color0.a;
    const float3 outward = normalize(toView - along * dot(toView, along) + float3(0.0, 0.12, 0.0));
    const float3 fromHead = input.worldPosition - material.head.xyz;
    const float3 around = normalize(float3(fromHead.x, max(fromHead.y, 0.0), fromHead.z) + float3(0.0, 1.0e-4, 0.0));
    const float luma = max(dot(colour, float3(0.3, 0.6, 0.1)), 1.0e-3);
    float3 light = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight source = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(source, input.worldPosition, toLight);
        const float past = lerp(1.0, saturate(dot(around, toLight) * 1.6 + 0.55), material.head.w * smoothstep(-0.24, -0.08, fromHead.y));
        const float cast = source.color.w < 0.5 ? past : creatorShadow(source, input.worldPosition, toLight) * past;
        const float shade = cast * lerp(sees, 1.0, 0.25);
        const float3 single = strandScatter(colour, roughness, shine, along, toView, toLight, sees * sees);
        const float wrapped = saturate((dot(outward, toLight) + 1.0) * 0.25);
        const float spread = lerp(wrapped, 1.0 - abs(dot(along, toLight)), 0.33) / JUNK_PI;
        const float3 many = sqrt(colour) * pow(colour / luma, float3(1.0 - shade)) * colour * (spread * 1.35);
        light += incident * shade * (single + many);
    }
    const float3 mirror = reflect(-toView, outward);
    const float3 surroundings = junkAmbientLight(outward);
    light += surroundings * colour * (sees * sees * 0.85);
    const float gleam = sqrt(saturate(1.0 - dot(along, toView) * dot(along, toView)));
    light += junkReflectedRadiance(normalize(mirror + float3(0.0, 0.3, 0.0)), 0.55) *
             (0.055 * shine * sees * sees * gleam) * (0.35 + 0.65 * sqrt(colour));
    return junkOutputColor(light, input.cover);
#endif
}
