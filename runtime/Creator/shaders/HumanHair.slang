/// \file
/// Strands of hair drawn as ribbons that turn to the viewer. One short mesh of a few ribbons is drawn many times over;
/// each ribbon looks up its strand in a table (`src/StrandSheet.h`). A ribbon is never thinner than a pixel; where the
/// strand would be, fewer strands are drawn instead, always the same ones. Light is scattered as Marschner et al.
/// describe, with Karis's fits: a highlight off the surface, light through the strand, and a tinted highlight off its
/// far side, over what the mass of hair scatters.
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
    /// x: how many strands are in a row of the table. y: how many points a strand has. z: how many texels come before
    /// its points. w: the joint every strand moves with, or less than 0 when each names its own.
    float4 table;
    /// xyz: what the points are measured from when a strand does not say. w: a strand's width at its root, as a share
    /// of its greatest.
    float4 centre;
    /// x: how many guides the hair swings with. y: how many nodes each has. z: a strand's width at its tip, as a share
    /// of its greatest.
    float4 swing;
};

[[vk::binding(0, 2)]]
ConstantBuffer<HairMaterial> material;
[[vk::binding(1, 2)]]
Texture2D strandTexture;
[[vk::binding(2, 2)]]
Texture2D swingTexture;
[[vk::binding(3, 2)]]
SamplerState swingSampler;

static const uint STRANDS_PER_REPEAT = 16;
/// How far from the scalp hair shows fully, in metres, so that it starts softly.
static const float ROOT_FADE = 0.007;

/// How far the hair has swung from where the head holds it, `along` of the way down the guide `guide`.
float3 swung(float guide, float along) {
    const float2 at =
        float2((along * (material.swing.y - 1.0) + 0.5) / material.swing.y, (guide + 0.5) / material.swing.x);
    return swingTexture.SampleLevel(swingSampler, at, 0.0).xyz;
}

struct HairVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 worldPosition;
    [[vk::location(1)]] float3 worldTangent;
    [[vk::location(2)]] float4 color0;
    [[vk::location(3)]] float cover;
};

/// `corner`: x is the place along the strand, counted in points, y the edge of the ribbon, -1 or 1, and z which strand of the repeat.
[shader("vertex")]
HairVaryings vertexMain([[vk::location(JUNK_LOCATION_POSITION)]] float3 corner, uint repeat : SV_VulkanInstanceID) {
    HairVaryings output;
    const uint strand = repeat * STRANDS_PER_REPEAT + uint(corner.z + 0.5);
    const uint columns = uint(material.table.x + 0.5);
    const uint header = uint(material.table.z + 0.5);
    const float last = material.table.y - 1.0;
    const int2 first =
        int2(int((strand % columns) * (header + uint(material.table.y + 0.5))), int(strand / columns));
    const float place = corner.x / last;
    const float before = min(floor(corner.x), last - 1.0);
    const float past = corner.x - before;
    const int4 knots = int4(clamp(before + float4(-1.0, 0.0, 1.0, 2.0), 0.0, last)) + int(header);
    const float4 a = strandTexture.Load(int3(first + int2(knots.x, 0), 0));
    const float4 b = strandTexture.Load(int3(first + int2(knots.y, 0), 0));
    const float4 c = strandTexture.Load(int3(first + int2(knots.z, 0), 0));
    const float4 d = strandTexture.Load(int3(first + int2(knots.w, 0), 0));
    const float4 bend = 2.0 * a - 5.0 * b + 4.0 * c - d;
    const float4 twist = 3.0 * (b - c) + d - a;
    const float4 own = b + 0.5 * past * (c - a + past * (bend + past * twist));
    const float3 way = (c - a + past * (2.0 * bend + 3.0 * past * twist)).xyz;
    const float4 first4 = strandTexture.Load(int3(first, 0));
    const float4 second4 = strandTexture.Load(int3(first + int2(1, 0), 0));

    float4x4 skin;
    float3 rest = own.xyz;
    float3 swing = float3(0.0);
    float3 turn = float3(0.0);
    float random = first4.w;
    float stout = second4.w;
    float grown = 1.0;
    if (material.table.w >= 0.0) {
        skin = junkJoints[JUNK_FIRST_JOINT + uint(material.table.w + 0.5)].transform;
        rest += material.centre.xyz;
        grown = saturate(0.2 + distance(own.xyz, strandTexture.Load(int3(first + int2(int(header), 0), 0)).xyz) / ROOT_FADE);
        if (material.swing.x > 0.0) {
            const float next = 1.0 / last;
            const float down = place - second4.x;
            swing = lerp(
                swung(first4.y, saturate(down * second4.z)), swung(first4.x, saturate(down * second4.y)), first4.z);
            turn = swung(first4.x, saturate((down + next) * second4.y)) -
                   swung(first4.x, saturate((down - next) * second4.y));
        }
    } else {
        const float4 third4 = strandTexture.Load(int3(first + int2(2, 0), 0));
        const float4 fourth4 = strandTexture.Load(int3(first + int2(3, 0), 0));
        skin = junkSkinMatrix(uint4(first4 + 0.5), second4);
        rest += third4.xyz + fourth4.xyz;
        random = third4.w;
        stout = fourth4.w;
    }
    const float swell = lerp(material.centre.w, 1.0, saturate(place * 5.0));
    const float thin = saturate((place - 0.35) / 0.65);
    const float share = swell * lerp(1.0, material.swing.z, thin * thin) * stout;

    const float3 centre = junkSkinnedWorldPoint(rest, skin) + swing;
    const float3 along = normalize(junkSkinnedWorldTangent(way, skin) + turn + float3(0.0, -1.0e-7, 0.0));
    const float3 offset = junkFrame.cameraPosition.xyz - centre;
    const float width = max(material.shape.x * share, 1.0e-6);
    output.worldTangent = along;
    output.color0 = float4(place, share, random, saturate(own.w));
#if CREATOR_HAIR_CASTER
    const float3 across = normalize(cross(along, junkFrame.lights[0].directionType.xyz) + float3(1.0e-5));
    output.worldPosition = centre + across * (corner.y * 0.5 * width * material.shape.w * step(1.0e-5, stout));
    output.position =
        creatorCastsShadow() ? junkClipPosition(output.worldPosition) : float4(0.0, 0.0, -2.0, 1.0);
    output.cover = 1.0;
#else
    const float away = max(length(offset), 1.0e-3);
    const float pixel = away / material.shape.y;
    const float drawn = max(width, pixel * 1.15);
    const float3 across = normalize(cross(along, offset) + float3(1.0e-6));
    output.worldPosition = centre + across * (corner.y * 0.5 * drawn * step(1.0e-5, stout));
    output.position = junkClipPosition(output.worldPosition);
    const float filled = saturate(width * material.shape.w / drawn);
    const float among = frac(random * 37.17) - 0.5;
    output.cover = material.table.w >= 0.0 ? saturate((filled - among) * 2.5 - 0.75) * grown
                                           : saturate(filled - among * 0.5);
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
    const float passes = smoothstep(0.05, 0.45, luma);
    const float reaches = pow(sees, 2.0 - 1.4 * passes);
    float3 light = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight source = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(source, input.worldPosition, toLight);
        const float past = lerp(1.0, saturate(dot(around, toLight) * 1.6 + 0.55), material.head.w * smoothstep(-0.24, -0.08, fromHead.y));
        const float cast = source.color.w < 0.5 ? past : creatorShadow(source, input.worldPosition, toLight) * past;
        const float shade = cast * lerp(sees, 1.0, 0.25 + 0.45 * passes);
        const float3 single = strandScatter(colour, roughness, shine, along, toView, toLight, sees * sees);
        const float wrapped = saturate((dot(outward, toLight) + 1.0) * 0.25);
        const float spread = lerp(wrapped, 1.0 - abs(dot(along, toLight)), 0.33) / JUNK_PI;
        const float3 many = sqrt(colour) * pow(colour / luma, float3(1.0 - shade)) * colour * (spread * 1.35);
        light += incident * shade * (single + many);
    }
    const float3 mirror = reflect(-toView, outward);
    const float3 surroundings = junkAmbientLight(outward);
    light += surroundings * colour * (reaches * 0.85);
    const float gleam = sqrt(saturate(1.0 - dot(along, toView) * dot(along, toView)));
    light += junkReflectedRadiance(normalize(mirror + float3(0.0, 0.3, 0.0)), 0.55) *
             (0.055 * shine * sees * sees * gleam) * (0.35 + 0.65 * sqrt(colour));
    return junkOutputColor(light, input.cover);
#endif
}
