/// \file
/// Strands of hair drawn as ribbons that turn to the viewer. One short mesh of a few ribbons is drawn many times over;
/// each ribbon looks up its strand in a table (`src/StrandSheet.h`). A ribbon is never thinner than a pixel; where the
/// strand would be, fewer strands are drawn instead, always the same ones. Light is scattered as Marschner et al.
/// describe, with Karis's fits: a highlight off the surface, light through the strand, and a tinted highlight off its
/// far side, over what the mass of hair scatters.
///
/// A pixel is covered by many strands, of which most are hidden in the end, so light is worked out at the points of the
/// strands and blended along them; a pixel only tells apart the hairs that lie side by side in a strand.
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
    /// xyz: what the points are measured from, on top of what a strand says itself. w: a strand's width at its root, as
    /// a share of its greatest.
    float4 centre;
    /// xyz: the middle of the chest, which `shoulderTexture` is measured from. w: how far hair stays off the shoulders,
    /// in metres, or 0 when it is not kept out of them.
    float4 chest;
    /// x: how many guides the hair swings with. y: at how many places the swing of each is known. z: a strand's width at
    /// its tip, as a share of its greatest. w: how many hairs lie side by side in a strand.
    float4 swing;
    /// x: 1 when strands are blended over what lies behind them, 0 when they take a share of a pixel's samples.
    float4 blending;
};

[[vk::binding(0, 2)]]
ConstantBuffer<HairMaterial> material;
[[vk::binding(1, 2)]]
Texture2D strandTexture;
[[vk::binding(2, 2)]]
Texture2D swingTexture;
[[vk::binding(3, 2)]]
SamplerState swingSampler;

[[vk::binding(4, 2)]]
Texture2D shoulderTexture;

static const uint STRANDS_PER_REPEAT = 16;
/// The sine of how far below level the lowest direction of `shoulderTexture` is; the same as in `ShoulderMap`.
static const float LOWEST_RISE = -0.92;
/// Hair is led out from up to `DEEP` metres inside of the shoulders and arms, and less and less from further in, down
/// to `DEEPEST`; the same as in `ShoulderMap`.
static const float DEEP = 0.07;
static const float DEEPEST = 0.16;
/// How deep the hair that lies on the shoulders is, in metres.
static const float LYING_DEPTH = 0.014;
/// How much of the way to it hair is pressed that stands higher than it may.
static const float PRESSED = 0.85;
/// The least share of the surroundings that hair deep inside sees, and the share of light that comes through hair where
/// it casts a shadow on hair.
static const float LEAST_SEEN = 0.14;
static const float THROUGH_HAIR = 0.22;
/// How strongly bright glints are held back, so that single hairs against the light do not flare.
static const float GLINT_TAMED = 3.0;
/// How far a hair leans to the side of its strand at most, as a share of its length.
static const float LEAN = 0.08;
/// How far the scales of a hair tilt its highlights, in radians, and the sine and cosine of twice as much, backwards.
static const float TILT = 0.035;
static const float SIN_TILT = -0.0699428;
static const float COS_TILT = 0.9975510;
/// How far past the edge of the picture light is still worked out, as a share of the picture.
static const float OUT_OF_SIGHT = 1.15;
/// The radii of balls that lie well inside of every skull and every chest, in metres.
static const float SURE_SKULL = 0.055;
static const float SURE_CHEST = 0.07;
/// How far from the scalp hair shows fully, in metres, so that it starts softly.
static const float ROOT_FADE = 0.007;

/// xyz: how far the hair has swung from where the head holds it, `along` of the way down the guide `guide`. w: how far
/// off the shoulders the hair around may stand there.
float4 swung(float guide, float along) {
    const float2 at =
        float2((along * (material.swing.y - 1.0) + 0.5) / material.swing.y, (guide + 0.5) / material.swing.x);
    return swingTexture.SampleLevel(swingSampler, at, 0.0);
}

/// Moves `place` out of the shoulders and arms when it is in them, and turns `along`, the way the strand goes on, to
/// run over them. `layer`, from 0 to 1, is how high the strand lies among the others. Where it is further off them than
/// `height`, it is pressed down.
void keepOffShoulders(inout float3 place, inout float3 along, float layer, float height) {
    const float3 from = place - material.chest.xyz;
    const float away = max(length(from), 1.0e-4);
    const float3 way = from / away;
    if (material.chest.w <= 0.0 || way.y < LOWEST_RISE) {
        return;
    }
    uint columns;
    uint rows;
    shoulderTexture.GetDimensions(columns, rows);
    const float around = frac(atan2(way.x, way.z) / (2.0 * JUNK_PI) + 1.0);
    const float rise = saturate((way.y - LOWEST_RISE) / (1.0 - LOWEST_RISE));
    const float2 at = float2(
        (around * float(columns - 1) + 0.5) / float(columns), (rise * float(rows - 1) + 0.5) / float(rows));
    const float reach = shoulderTexture.SampleLevel(swingSampler, at, 0.0).x;
    const float under = reach + material.chest.w + LYING_DEPTH * layer - away;
    const float inside = under * (1.0 - smoothstep(DEEP, DEEPEST, under));
    const float over = max(away - reach - height - LYING_DEPTH * layer, 0.0) * PRESSED;
    place += way * (max(inside, 0.0) - over);
    along -= way * (dot(along, way) * saturate(max(inside, over) / LYING_DEPTH));
}

struct HairVaryings {
    float4 position : SV_Position;
#if !CREATOR_HAIR_CASTER
    /// rgb: the light the mass of hair scatters. a: how far along the strand, from 0 to 1.
    [[vk::location(0)]] float4 spread;
    /// rgb: the light the hairs glint with that lean the most to either side of the strand. a: the strand's random
    /// number, and how much of a pixel the strand covers.
    [[vk::location(1)]] float4 leftGlint;
    [[vk::location(2)]] float4 rightGlint;
    /// x: where across the ribbon, from -1 to 1. y: how many pixels wide the ribbon is. z: how far the hairs have
    /// wandered to the side there, in widths of a hair.
    [[vk::location(3)]] float3 across;
#endif
};

float scattered(float2 seed) {
    const float3 p = frac(float3(seed.xyx) * float3(443.897, 441.423, 437.195));
    const float3 q = p + dot(p, p.yzx + 19.19);
    return frac((q.x + q.y) * q.z);
}

/// The share of the samples of the pixel at `position` that hair covering `cover` of it takes, varied from pixel to
/// pixel. `layer` tells strands apart, so that several of them do not hide behind each other's samples.
float samplesOf(float cover, float2 position, float layer) {
    const float noise = frac(52.9829189 * frac(dot(position, float2(0.06711056, 0.00583715))) + layer);
    return saturate(cover + (noise - 0.5) * 0.9 * min(cover, 1.0 - cover));
}

/// One of the hairs side by side in a strand.
struct Fibre {
    /// Tells the hairs of a strand apart, from 0 to 1.
    float random;
    /// How much of the pixel the hair covers.
    float cover;
    /// How far the hair's surface turns to the side of the strand, from -1 to 1.
    float side;
};

/// The hair of a strand at `across` its ribbon, which is `pixels` wide, `place` of the way along, where the hairs have
/// wandered to the side by `wander`. The hairs end one after the other; where they are thinner than a pixel, only their
/// average is left.
Fibre fibreAt(float across, float pixels, float wander, float place, float random) {
    const float count = max(material.swing.w, 1.0);
    const float seen = smoothstep(0.6, 1.8, pixels / count);
    const float at = (across * 0.5 + 0.5) * count + wander * (1.0 - across * across);
    const float which = clamp(floor(at), 0.0, count - 1.0);
    const float side = clamp((at - which) * 2.0 - 1.0, -1.0, 1.0);
    const float own = scattered(float2(random, which));
    const float ends = count > 1.0 ? 1.0 - 0.45 * own * own : 1.0;
    const float left = saturate((ends - place) * 14.0 + 0.15);
    Fibre fibre;
    fibre.random = lerp(0.5, own, seen);
    fibre.cover = lerp(1.0 - 0.45 * smoothstep(0.55, 1.0, place) * step(1.5, count), left, seen) *
                  lerp(1.0, 1.0 - smoothstep(0.55, 1.05, abs(side)), seen * step(1.5, count));
    fibre.side = side * seen;
    return fibre;
}

/// The normal distribution of the given `width` at each of `at`.
float2 bells(float width, float2 at) {
    return exp2(at * at * (-0.72134752 / (width * width))) * (0.39894228 / width);
}

/// What is the same for every lamp that lights the hairs of a strand at one point.
struct StrandPoint {
    float3 along;
    float3 toView;
    /// Across the strand and the view, as long as the hairs lean the most.
    float3 lean;
    /// The logarithm to base 2 of the colour.
    float3 depth;
    float sinView;
    float cosView;
    /// The part of `toView` that is across the strand, of length 1.
    float3 viewAcross;
    float roughness;
    float shine;
    /// How much light comes through the hair in front.
    float through;
};

/// The light from `toLight` that the hairs send to the viewer that lean the most to either side of the strand, times
/// the cosine it arrives at.
struct StrandGlints {
    float3 left;
    float3 right;
};

/// `light` with bright glints held back.
float3 tamed(float3 light) {
    return light / (1.0 + dot(light, float3(0.3, 0.6, 0.1)) * GLINT_TAMED);
}

StrandGlints strandGlints(StrandPoint point, float3 toLight) {
    const float viewDotLight = dot(point.toView, toLight);
    const float sinLight = clamp(dot(point.along, toLight), -1.0, 1.0);
    const float cosLight = sqrt(1.0 - sinLight * sinLight);
    const float cosApart = max(sqrt(0.5 + 0.5 * (cosLight * point.cosView + sinLight * point.sinView)), 0.05);
    const float inverseApart = 1.0 / cosApart;
    const float cosTurn = dot(toLight, point.viewAcross) / max(cosLight, 0.01);
    const float cosHalfTurn = sqrt(saturate(0.5 + 0.5 * cosTurn));
    const float bending = 1.0 / (1.19 * inverseApart + 0.36 * cosApart);
    const float wide = point.roughness * point.roughness;
    const float2 sums = sinLight + point.sinView + float2(-1.0, 1.0) * dot(point.lean, toLight);

    const float shift = 2.0 * SIN_TILT * (COS_TILT * cosHalfTurn * point.cosView + SIN_TILT * point.sinView);
    const float2 mirrored = bells(max(wide * 1.4142 * cosHalfTurn, 0.02), sums - shift) *
                            (point.shine * 0.5 * cosHalfTurn *
                             creatorFresnel(0.0465, sqrt(saturate(0.5 + 0.5 * viewDotLight))) *
                             lerp(1.0, point.through, saturate(-viewDotLight)));

    const float h = cosHalfTurn * (1.0 + bending * (0.6 - 0.8 * cosTurn));
    const float enter = 1.0 - creatorFresnel(0.0465, cosApart * sqrt(saturate(1.0 - h * h)));
    const float3 crossed =
        exp2(point.depth * (0.5 * sqrt(saturate(1.0 - h * h * bending * bending)) * inverseApart) -
             (5.2658 * cosTurn + 5.7419)) *
        (enter * enter * point.through);
    const float2 passing = bells(wide * 0.5 + 0.02, sums - TILT);

    const float bounce = creatorFresnel(0.0465, cosApart * 0.5);
    const float3 twice = exp2(point.depth * (0.8 * inverseApart) + (24.5258 * cosTurn - 24.2084)) *
                         (point.shine * (1.0 - bounce) * (1.0 - bounce) * bounce);
    const float2 returned = bells(wide * 2.0, sums - 4.0 * TILT);

    StrandGlints glints;
    glints.left = tamed(mirrored.x + crossed * passing.x + twice * returned.x);
    glints.right = tamed(mirrored.y + crossed * passing.y + twice * returned.y);
    return glints;
}

#if !CREATOR_HAIR_CASTER
/// The light a point of a strand sends to the viewer.
struct StrandLight {
    float3 spread;
    float3 leftGlint;
    float3 rightGlint;
};

/// The light that the hairs of a strand at `position` send to the viewer. `along` is the way the strand goes, `place`
/// how far along it the point is, `random` tells strands apart, and `seen` is how much of the surroundings the point sees.
StrandLight strandLight(float3 position, float3 along, float place, float random, float seen) {
    const float3 toView = normalize(junkFrame.cameraPosition.xyz - position);
    const float other = frac(random * 57.31);
    float3 colour = lerp(material.root.rgb, material.tip.rgb, place);
    colour *= 1.0 + (other - 0.5) * material.shape.z * (material.swing.w > 1.5 ? 0.42 : 1.4);
    colour = lerp(colour, material.grey.rgb * (0.7 + 0.5 * other), random < material.grey.a ? 1.0 : 0.0);
    colour = clamp(colour, float3(0.003), float3(0.9));
    const float sees = lerp(LEAST_SEEN, 1.0, seen);

    StrandPoint point;
    point.along = along;
    point.toView = toView;
    point.lean = normalize(cross(along, toView) + float3(1.0e-6)) * LEAN;
    point.depth = log2(colour);
    point.sinView = clamp(dot(along, toView), -1.0, 1.0);
    point.cosView = sqrt(1.0 - point.sinView * point.sinView);
    point.viewAcross = (toView - along * point.sinView) / max(point.cosView, 0.01);
    point.roughness = clamp(material.root.a + (other - 0.5) * 0.10, 0.12, 0.9);
    point.shine = material.tip.a;
    point.through = sees * sees;

    const float3 outward = normalize(point.viewAcross * point.cosView + float3(0.0, 0.12, 0.0));
    const float3 fromHead = position - material.head.xyz;
    const float3 around = normalize(float3(fromHead.x, max(fromHead.y, 0.0), fromHead.z) + float3(0.0, 1.0e-4, 0.0));
    const float underHead = material.head.w * smoothstep(-0.24, -0.08, fromHead.y);
    const float luma = max(dot(colour, float3(0.3, 0.6, 0.1)), 1.0e-3);
    const float3 tint = point.depth - log2(luma);
    const float3 body = colour * sqrt(colour) * 1.35;
    const float passes = smoothstep(0.05, 0.45, luma);
    const float reaches = pow(sees, 2.0 - 1.4 * passes);
    StrandLight light;
    light.spread = float3(0.0);
    light.leftGlint = float3(0.0);
    light.rightGlint = float3(0.0);
    for (uint index = 0; index < junkFrame.lightCount; ++index) {
        const JunkLight source = junkFrame.lights[index];
        float3 toLight;
        const float3 incident = junkIncidentLight(source, position, toLight);
        const float past = lerp(1.0, saturate(dot(around, toLight) * 1.6 + 0.55), underHead);
        const float cast = lerp(THROUGH_HAIR, 1.0, creatorShadowOfFew(source, position)) * past;
        const float shade = cast * lerp(sees, 1.0, 0.25 + 0.45 * passes);
        const float3 arriving = incident * shade;
        const StrandGlints glints = strandGlints(point, toLight);
        light.leftGlint += arriving * glints.left;
        light.rightGlint += arriving * glints.right;
        const float wrapped = saturate((dot(outward, toLight) + 1.0) * 0.25);
        const float spread = lerp(wrapped, 1.0 - abs(dot(along, toLight)), 0.33) / JUNK_PI;
        light.spread += arriving * exp2(tint * (1.0 - shade)) * body * spread;
    }
    light.spread += junkAmbientLight(outward) * colour * (reaches * 0.85);
    const float3 mirror = reflect(-toView, outward);
    light.spread += junkReflectedRadiance(normalize(mirror + float3(0.0, 0.3, 0.0)), 0.55) *
                    (0.055 * point.shine * point.through * point.cosView) * (0.35 + 0.65 * sqrt(colour));
    return light;
}

/// Whether a ball of `radius` around `middle` hides `position` from the camera.
bool isBehind(float3 position, float3 middle, float radius) {
    const float3 camera = junkFrame.cameraPosition.xyz;
    const float3 sight = normalize(position - camera);
    const float3 toMiddle = middle - camera;
    const float nearest = dot(toMiddle, sight);
    return distance(position, camera) > nearest &&
           dot(toMiddle, toMiddle) - nearest * nearest < radius * radius && distance(position, middle) > radius;
}

/// Whether the head or the chest surely hides `position` from the camera.
bool isBehindBody(float3 position) {
    return material.table.w >= 0.0 &&
           (isBehind(position, material.head.xyz, SURE_SKULL) || isBehind(position, material.chest.xyz, SURE_CHEST));
}
#endif

/// `corner`: x is the place along the strand, counted in points, y the edge of the ribbon, -1 or 1, and z which strand
/// of the repeat.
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
    float4 swing = float4(0.0, 0.0, 0.0, 10.0);
    float3 turn = float3(0.0);
    float random = first4.w;
    float stout = second4.w;
    float grown = 1.0;
    if (material.table.w >= 0.0) {
        skin = junkJoints[JUNK_FIRST_JOINT + uint(material.table.w + 0.5)].transform;
        rest += material.centre.xyz;
        const float3 root = strandTexture.Load(int3(first + int2(int(header), 0), 0)).xyz;
        grown = saturate(0.2 + distance(own.xyz, root) / ROOT_FADE);
        if (material.swing.x > 0.0) {
            const float next = 1.0 / last;
            const float down = place - second4.x;
            swing = lerp(
                swung(first4.y, saturate(down * second4.z)), swung(first4.x, saturate(down * second4.y)), first4.z);
            turn = swung(first4.x, saturate((down + next) * second4.y)).xyz -
                   swung(first4.x, saturate((down - next) * second4.y)).xyz;
        }
    } else {
        const float4 third4 = strandTexture.Load(int3(first + int2(2, 0), 0));
        const float4 fourth4 = strandTexture.Load(int3(first + int2(3, 0), 0));
        const float4 fifth4 = strandTexture.Load(int3(first + int2(4, 0), 0));
        const float4 sixth4 = strandTexture.Load(int3(first + int2(5, 0), 0));
        skin = junkSkinMatrix(uint4(first4 + 0.5), second4) + junkSkinMatrix(uint4(third4 + 0.5), fourth4);
        rest += fifth4.xyz + sixth4.xyz + material.centre.xyz;
        random = fifth4.w;
        stout = sixth4.w;
    }
    const float swell = lerp(material.centre.w, 1.0, saturate(place * 5.0));
    const float thin = saturate((place - 0.35) / 0.65);
    const float share = swell * lerp(1.0, material.swing.z, thin * thin) * stout;

    float3 centre = junkSkinnedWorldPoint(rest, skin) + swing.xyz;
    float3 along = normalize(junkSkinnedWorldTangent(way, skin) + turn + float3(0.0, -1.0e-7, 0.0));
    keepOffShoulders(centre, along, frac(random * 91.7), swing.w);
    along = normalize(along + float3(0.0, -1.0e-7, 0.0));
    const float3 offset = junkFrame.cameraPosition.xyz - centre;
    const float width = max(material.shape.x * share, 1.0e-6);
#if CREATOR_HAIR_CASTER
    const float3 across = normalize(cross(along, junkFrame.lights[0].directionType.xyz) + float3(1.0e-5));
    const float3 edge = centre + across * (corner.y * 0.5 * width * material.shape.w * step(1.0e-5, stout));
    output.position = junkClipPosition(edge);
#else
    const float away = max(length(offset), 1.0e-3);
    const float pixel = away / material.shape.y;
    const bool blends = material.blending.x > 0.5;
    const float drawn = blends ? width + pixel : max(width, pixel * 1.15);
    const float3 across = normalize(cross(along, offset) + float3(1.0e-6));
    output.position = junkClipPosition(centre + across * (corner.y * 0.5 * drawn * step(1.0e-5, stout)));
    const float thinness = min(width / pixel, 1.0);
    const float filled = saturate(
        blends ? thinness * material.shape.w * 4.0 / ((thinness + 1.0) * (thinness + 1.0))
               : width * material.shape.w / drawn);
    const float among = frac(random * 37.17) - 0.5;
    const float cover = material.table.w >= 0.0 ? saturate((filled - among) * 2.5 - 0.75) * grown
                                                : saturate(filled - among * 0.5);
    const float wander = sin(place * (5.0 + 9.0 * random) + random * 40.0) + 0.5 * sin(place * 23.0 + random * 90.0);
    output.across = float3(corner.y, drawn / pixel, wander * 0.45);
    output.spread = float4(float3(0.0), place);
    output.leftGlint = float4(float3(0.0), random);
    output.rightGlint = float4(float3(0.0), cover);
    if (stout > 1.0e-5 && !isBehindBody(centre) && all(abs(output.position.xy) < output.position.w * OUT_OF_SIGHT)) {
        const StrandLight light = strandLight(centre, along, place, random, saturate(own.w));
        output.spread.rgb = light.spread;
        output.leftGlint.rgb = light.leftGlint;
        output.rightGlint.rgb = light.rightGlint;
    }
#endif
    return output;
}

#if CREATOR_HAIR_CASTER
[shader("fragment")]
float4 fragmentMain(HairVaryings input) : SV_Target0 {
    return float4(0.0, 0.0, 0.0, 1.0);
}
#else
/// The colour of the hair, and how much of the pixel it covers, by which `HairSmoothing.slang` finds it too.
[shader("fragment")]
float4 fragmentMain(HairVaryings input) : SV_Target0 {
    const float place = input.spread.a;
    const float random = input.leftGlint.a;
    const float cover = input.rightGlint.a;
    const Fibre fibre = fibreAt(input.across.x, input.across.y, input.across.z, place, random);
    const float edge = saturate((1.0 - abs(input.across.x)) * input.across.y * 0.5);
    const float covers = material.blending.x > 0.5
                             ? cover * fibre.cover * edge
                             : samplesOf(cover * fibre.cover, input.position.xy, frac(random * 13.7 + fibre.random));
    const float own = (1.0 + (fibre.random - 0.5) * material.shape.z * step(1.5, material.swing.w)) *
                      (1.0 - 0.35 * fibre.side * fibre.side);
    const float3 light =
        input.spread.rgb * (own * sqrt(own)) + lerp(input.leftGlint.rgb, input.rightGlint.rgb, fibre.random);
    return junkOutputColor(light, covers);
}
#endif
