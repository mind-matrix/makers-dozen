/// \file
/// Glasses, hats, jewellery, watches and whatever else is worn besides clothes, all in one mesh: every vertex says what
/// it is made of. Knitting, weave, grain and brushing are worked out from the place on the material and fade away where
/// they are finer than the pixels.

#include "CreatorLighting.slang"
#include "Junk/Render/Skinning.slang"

/// How many metres the greatest place on a material stands for.
static const float PLACES = 2.0;

/// The values of `MakersDozen::Creator::Finish` that need more than a colour, metalness and roughness.
static const uint BRUSHED_METAL = 1;
static const uint LEATHER = 4;
static const uint KNIT = 5;
static const uint WOVEN = 6;
static const uint WOOD = 8;
static const uint GEM = 9;
static const uint PEARL = 10;
static const uint GLASS = 11;

/// The sizes of a stitch, a thread, a pore of leather, a scratch and a ring of wood, in metres.
static const float2 STITCH = float2(0.0052, 0.0040);
static const float THREAD = 0.0011;
static const float PORE = 0.0009;
static const float SCRATCH = 0.00022;
static const float RING = 0.0026;

struct AccessoryVertex {
    [[vk::location(JUNK_LOCATION_POSITION)]] float3 position;
    [[vk::location(JUNK_LOCATION_NORMAL)]] float3 normal;
    [[vk::location(JUNK_LOCATION_TEXCOORD0)]] float2 place;
    /// Encoded as sRGB, then the opacity.
    [[vk::location(JUNK_LOCATION_CUSTOM0)]] float4 colour;
    /// x: metalness. y: roughness. z: how far behind its place the point is drawn, as `creatorPositionBehind` takes it.
    [[vk::location(JUNK_LOCATION_CUSTOM1)]] float4 look;
    /// x: the finish.
    [[vk::location(JUNK_LOCATION_CUSTOM2)]] uint4 finish;
    [[vk::location(JUNK_LOCATION_JOINTS0)]] uint4 joints0;
    [[vk::location(JUNK_LOCATION_WEIGHTS0)]] float4 weights0;
};

/// What the light depends on is taken from where the triangle covers the pixel, so that the edge of a sliver is not lit
/// as if it reached the middle of the pixel. What is compared between pixels is not.
struct AccessoryVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] centroid float3 worldNormal;
    /// In metres.
    [[vk::location(2)]] float2 place;
    /// Linear, then the opacity.
    [[vk::location(3)]] centroid float4 colour;
    /// Metalness and roughness.
    [[vk::location(4)]] centroid float2 look;
    [[vk::location(5)]] nointerpolation uint finish;
};

[shader("vertex")]
AccessoryVaryings vertexMain(AccessoryVertex input) {
    AccessoryVaryings output;
    const float4x4 skin = junkSkinMatrix(input.joints0, input.weights0);
    output.worldPosition = junkSkinnedWorldPosition(input.position, skin);
    output.worldNormal = junkSkinnedWorldNormal(input.normal, skin);
    output.position = creatorPositionBehind(output.worldPosition, input.look.z);
    output.place = input.place * PLACES;
    output.colour = float4(pow(input.colour.rgb, float3(2.2)), input.colour.a);
    output.look = input.look.xy;
    output.finish = input.finish.x;
    return output;
}

/// How a material differs from an even surface at a place: how it slopes along its two directions, and how much of its
/// colour it shows.
struct Grain {
    float2 slope;
    float shade;
};

/// Ribbed knitting: columns of stitches that lean towards each other.
Grain knitted(float2 place, float shown) {
    const float2 at = place / STITCH;
    const float across = frac(at.x) - 0.5;
    const float leaning = at.y + abs(across) * 1.6;
    Grain grain;
    grain.slope = float2(-sin(across * 2.0 * JUNK_PI), cos(leaning * 2.0 * JUNK_PI)) * float2(0.75, 0.45) * shown;
    grain.shade = 1.0 - (0.42 * smoothstep(0.26, 0.5, abs(across)) + 0.16 * (0.5 - 0.5 * sin(leaning * 2.0 * JUNK_PI))) *
                            shown;
    return grain;
}

/// Twill: fine ridges that run diagonally.
Grain woven(float2 place, float shown) {
    const float ridge = (place.x + place.y * 1.4) / THREAD * 2.0 * JUNK_PI;
    Grain grain;
    grain.slope = float2(cos(ridge) * 0.22 * shown);
    grain.shade = 1.0 - 0.14 * (0.5 - 0.5 * sin(ridge)) * shown;
    return grain;
}

Grain leathery(float2 place, float shown) {
    const float2 at = place / PORE;
    const float here = creatorNoise(at, 4096.0);
    const float right = creatorNoise(at + float2(0.35, 0.0), 4096.0);
    const float up = creatorNoise(at + float2(0.0, 0.35), 4096.0);
    Grain grain;
    grain.slope = float2(here - right, here - up) * (1.1 * shown);
    grain.shade = 1.0 - 0.22 * smoothstep(0.55, 0.15, here) * shown;
    return grain;
}

Grain wooden(float2 place) {
    const float wave = creatorNoise(place * float2(40.0, 9.0), 4096.0) * 3.0;
    const float ring = 0.5 + 0.5 * sin((place.y / RING + wave) * 2.0 * JUNK_PI);
    Grain grain;
    grain.slope = float2(0.0);
    grain.shade = 0.62 + 0.38 * ring * ring;
    return grain;
}

Grain brushed(float2 place, float shown) {
    Grain grain;
    grain.slope = float2(0.0, (creatorHash(float2(floor(place.y / SCRATCH), 7.0)) - 0.5) * 0.34 * shown);
    grain.shade = 1.0;
    return grain;
}

/// How much of a pattern that repeats every `size` metres shows where a pixel covers `pixel` metres.
float shownOf(float size, float pixel) {
    return saturate(1.6 - 3.2 * pixel / size);
}

Grain grainOf(uint finish, float2 place, float pixel) {
    if (finish == KNIT) {
        return knitted(place, shownOf(STITCH.y, pixel));
    }
    if (finish == WOVEN) {
        return woven(place, shownOf(THREAD, pixel));
    }
#if !defined(CREATOR_LEAN)
    if (finish == LEATHER) {
        return leathery(place, shownOf(PORE * 2.0, pixel));
    }
    if (finish == BRUSHED_METAL) {
        return brushed(place, shownOf(SCRATCH * 2.0, pixel));
    }
#endif
    if (finish == WOOD) {
        return wooden(place);
    }
    Grain grain;
    grain.slope = float2(0.0);
    grain.shade = 1.0;
    return grain;
}

/// `normal` tilted by `slope` along the directions in which `place` grows on the surface through `position`. After
/// Mikkelsen, "Bump Mapping Unparametrized Surfaces on the GPU".
float3 sloped(float3 normal, float2 slope, float3 positionAcross, float3 positionDown, float2 across, float2 down) {
    const float3 perpendicularDown = cross(positionDown, normal);
    const float3 perpendicularAcross = cross(normal, positionAcross);
    const float3 along = perpendicularDown * across.x + perpendicularAcross * down.x;
    const float3 up = perpendicularDown * across.y + perpendicularAcross * down.y;
    const float size = max(max(dot(along, along), dot(up, up)), 1.0e-20);
    return normalize(normal + (along * slope.x + up * slope.y) / sqrt(size));
}

[shader("fragment")]
float4 fragmentMain(AccessoryVaryings input, bool front : SV_IsFrontFace) : SV_Target0 {
    const float3 positionAcross = ddx(input.worldPosition);
    const float3 positionDown = ddy(input.worldPosition);
    const float2 across = ddx(input.place);
    const float2 down = ddy(input.place);
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - input.worldPosition);
    const bool isGlass = input.finish == GLASS;
    const float3 outward = normalize(input.worldNormal);
    const bool isSeen = isGlass ? dot(outward, toView) > 0.0 : front;
    const float3 smoothNormal = isSeen ? outward : -outward;
    const float evenRoughness = creatorEvenRoughness(input.look.y, smoothNormal);

    const Grain grain = grainOf(input.finish, input.place, max(length(across), length(down)));
    const float3 normal = sloped(smoothNormal, grain.slope, positionAcross, positionDown, across, down);
    const float normalDotView = max(dot(normal, toView), 1.0e-3);
    const float metalness = input.look.x;
    const float3 colour = input.colour.rgb * grain.shade;
    const bool isGem = input.finish == GEM;
    const float3 reflectance = isGem ? float3(0.12) : lerp(float3(0.04), colour, metalness);
    const float3 albedo = isGem || isGlass ? float3(0.0) : colour * (1.0 - metalness);

    float3 diffuse = float3(0.0);
    float3 highlights = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight light = junkFrame.lights[index];
        float3 toLight;
        const float3 incident =
            junkIncidentLight(light, input.worldPosition, toLight) * creatorShadow(light, input.worldPosition, smoothNormal);
        const float normalDotLight = dot(normal, toLight);
        if (normalDotLight > 0.0) {
            const float3 halfway = normalize(toLight + toView);
            const float shine =
                min(creatorHighlight(evenRoughness, normalDotLight, normalDotView, saturate(dot(normal, halfway))), 60.0);
            diffuse += incident * normalDotLight;
            highlights += incident * (shine * normalDotLight) *
                          (reflectance + (1.0 - reflectance) * creatorFresnel(0.0, dot(toView, halfway)));
        }
    }
    const float3 mirrored = junkReflectedRadiance(reflect(-toView, normal), evenRoughness) *
                            junkEnvironmentBrdf(reflectance, evenRoughness, normalDotView);
    const float3 shining = highlights + mirrored;
    if (isGlass) {
        const float3 tinted = colour * (diffuse / JUNK_PI + junkAmbientLight(smoothNormal));
        const float hidden = saturate(input.colour.a + max(shining.r, max(shining.g, shining.b)));
        return junkOutputColor((tinted * input.colour.a + shining) / max(hidden, 1.0e-3), hidden);
    }
    float3 seen = albedo * (diffuse / JUNK_PI + junkAmbientLight(normal)) + shining;
    if (isGem) {
        /// Light that enters the stone comes back from its far side, brighter in some facets than in others.
        const float3 inside = refract(-toView, normal, 0.55);
        const float3 back = reflect(inside, -smoothNormal);
        const float glitter = 0.55 + 1.7 * creatorHash(floor(back.xy * 5.0 + back.zz * 3.0));
        seen += colour * (junkReflectedRadiance(back, 0.1) * glitter + junkAmbientLight(back) * 0.35);
    } else if (input.finish == PEARL) {
        const float edge = 1.0 - normalDotView;
        seen += colour * lerp(float3(0.10, 0.05, 0.07), float3(0.04, 0.09, 0.08), edge) * (diffuse + 0.6) * edge;
    }
    return junkOutputColor(seen, 1.0);
}
