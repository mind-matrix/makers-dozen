/// \file
/// Paints a garment into its texture: lays the design's pattern out over the garment's panels in metres, so that it has
/// one size everywhere, then adds trims, pictures, and the light and dark the cloth has of itself.

static const uint MOST_PANELS = 64;
static const uint PICTURES = 3;

/// As `MakersDozen::Creator::ClothPaint`.
struct ClothPaint {
    float4 colour;
    float4 pattern;
    float4 trim;
    float4 under;
    float4 pictures[PICTURES];
    float4 turns[PICTURES];
    float4 panels[MOST_PANELS];
};

[[vk::binding(0, 0)]]
ConstantBuffer<ClothPaint> paint;
/// r: how much of its shape is trim. g: worn under the garment. b: buttons and ties. a: how light the cloth is.
[[vk::binding(1, 0)]]
Texture2D cutTexture;
/// The number of the panel at each place, over 255.
[[vk::binding(2, 0)]]
Texture2D panelTexture;
[[vk::binding(3, 0)]]
Texture2D firstPicture;
[[vk::binding(4, 0)]]
Texture2D secondPicture;
[[vk::binding(5, 0)]]
Texture2D thirdPicture;
[[vk::binding(6, 0)]]
SamplerState linearSampler;

/// As `ClothPattern`.
static const int STRIPES = 1;
static const int HOOPS = 2;
static const int GINGHAM = 3;
static const int TARTAN = 4;
static const int DOTS = 5;
static const int HERRINGBONE = 6;
static const int CAMOUFLAGE = 7;
static const int FADE = 8;

/// How light plain cloth is in `cutTexture`, and the power that makes light of it.
static const float PLAIN = 178.0 / 255.0;
static const float LIGHT = 2.2;
/// The undyed threads that show where denim is worn, and the most that shows of them.
static const float3 WORN_OFF = float3(0.42, 0.47, 0.52);
static const float MOST_WORN = 0.42;
/// Where the cloth fades from one colour to the other, in metres below the chest, over how the pattern repeats.
static const float2 FADE_REACH = float2(-0.4, 2.6);
/// How much of the weave shows through a picture and on the cloth of a shirt under a jacket, and on buttons.
static const float WEAVE_IN_PRINT = 0.45;
static const float WEAVE_ON_BUTTONS = 0.15;

struct CanvasVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
};

[shader("vertex")]
CanvasVaryings vertexMain([[vk::location(0)]] float2 corner) {
    CanvasVaryings output;
    output.position = float4(corner, 0.0, 1.0);
    output.uv = float2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);
    return output;
}

/// How much of a point is covered by a band `width` wide around the middle of every repeat of `along`; both are shares
/// of a repeat, as is `soft`, the size of a texel.
float band(float along, float middle, float width, float soft) {
    const float away = abs(frac(along - middle + 0.5) - 0.5);
    return saturate((width * 0.5 - away) / soft + 0.5);
}

float scattered(float2 cell) {
    const float2 mixed = frac(cell * float2(0.1031, 0.1030));
    const float folded = dot(mixed, mixed.yx + 33.33);
    return frac((mixed.x + mixed.y + 2.0 * folded) * (folded + 1.7));
}

float smoothNoise(float2 place) {
    const float2 cell = floor(place);
    const float2 share = smoothstep(0.0, 1.0, place - cell);
    return lerp(
        lerp(scattered(cell), scattered(cell + float2(1.0, 0.0)), share.x),
        lerp(scattered(cell + float2(0.0, 1.0)), scattered(cell + float2(1.0, 1.0)), share.x),
        share.y);
}

/// Blots with ragged edges, from 0 to 1.
float blots(float2 place) {
    return 0.62 * smoothNoise(place) + 0.25 * smoothNoise(place * 2.3 + 17.0) + 0.13 * smoothNoise(place * 5.1 + 5.0);
}

/// The dyed cloth at `place`, in metres.
float3 patterned(float2 place) {
    const float3 main = paint.colour.rgb;
    const float3 other = paint.pattern.rgb;
    const float repeat = paint.trim.a;
    const float2 at = place / repeat;
    uint width;
    uint height;
    cutTexture.GetDimensions(width, height);
    const float soft = max(length(fwidth(at)) * 0.7071, 1.0e-4);
    switch (int(paint.pattern.a + 0.5)) {
        case STRIPES:
            return lerp(main, other, band(at.x, 0.25, 0.36, soft));
        case HOOPS:
            return lerp(main, other, band(at.y, 0.25, 0.40, soft));
        case GINGHAM:
            return lerp(main, other, 0.5 * (band(at.x, 0.25, 0.5, soft) + band(at.y, 0.25, 0.5, soft)));
        case TARTAN: {
            const float2 wide = float2(band(at.x, 0.5, 0.42, soft), band(at.y, 0.5, 0.42, soft));
            const float2 inner = float2(
                band(at.x, 0.5, 0.09, soft) + band(at.x, 0.0, 0.05, soft),
                band(at.y, 0.5, 0.09, soft) + band(at.y, 0.0, 0.05, soft));
            const float3 warp = lerp(lerp(main, other, wide.x), paint.trim.rgb, inner.x);
            const float3 weft = lerp(lerp(main, other, wide.y), paint.trim.rgb, inner.y);
            return 0.5 * (warp + weft);
        }
        case DOTS: {
            const float2 cell = at + float2(0.5 * fmod(abs(floor(at.y)), 2.0), 0.0);
            const float2 away = frac(cell) - 0.5;
            return lerp(main, other, saturate((0.27 - length(away)) / soft + 0.5));
        }
        case HERRINGBONE: {
            const float slanted = at.y + abs(frac(at.x * 0.5) - 0.5) * 2.0;
            return lerp(main, other, band(slanted * 2.0, 0.25, 0.5, soft * 2.8) * 0.85);
        }
        case CAMOUFLAGE: {
            const float2 cell = at * float2(1.3, 1.9);
            const float3 dark = main * 0.45;
            float3 colour = lerp(main, other, smoothstep(0.50, 0.53, blots(cell)));
            colour = lerp(colour, paint.trim.rgb, smoothstep(0.60, 0.63, blots(cell + 41.0)));
            return lerp(colour, dark, smoothstep(0.62, 0.65, blots(cell * 1.4 + 83.0)));
        }
        case FADE:
            return lerp(main, other, smoothstep(FADE_REACH.x, FADE_REACH.y, at.y));
        default:
            return main;
    }
}

/// `under` with the picture `index`, whose colours are already multiplied by how much they cover, laid on it at
/// `place` of the panels that lie on `on`.
float4 withPicture(float4 under, Texture2D picture, uint index, float2 place, float on) {
    const float4 lies = paint.pictures[index];
    const float4 turn = paint.turns[index];
    const float2 from = place - lies.xy;
    const float2 turned = float2(from.x * turn.x + from.y * turn.y, from.y * turn.x - from.x * turn.y);
    const float2 uv = turned / (lies.z * turn.zw) + 0.5;
    const float4 printed = picture.SampleGrad(linearSampler, uv, ddx(uv), ddy(uv));
    const bool isOn = abs(lies.w - on) < 0.5 && all(uv >= 0.0) && all(uv <= 1.0);
    const float cover = isOn ? printed.a : 0.0;
    return float4(
        under.rgb * (1.0 - cover) + (isOn ? printed.rgb : float3(0.0)), lerp(under.a, WEAVE_IN_PRINT, cover));
}

/// Up to which share a texel lies outside of a zone and from which on it is all inside: the maps of the zones are neither
/// quite empty nor quite full.
static const float ZONE_FROM = 0.15;
static const float ZONE_TO = 0.70;

/// The colour of the cloth and, in alpha, how much of its weave shows.
[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const float4 stored = cutTexture.Sample(linearSampler, input.uv);
    const float4 cut = float4(saturate((stored.rgb - ZONE_FROM) / (ZONE_TO - ZONE_FROM)), stored.a);
    uint width;
    uint height;
    panelTexture.GetDimensions(width, height);
    const int3 texel = int3(int2(input.uv * float2(width, height)), 0);
    const float4 panel = paint.panels[min(uint(panelTexture.Load(texel).r * 255.0 + 0.5), MOST_PANELS - 1)];
    const float2 place = input.uv * paint.colour.a + panel.xy;

    float4 cloth = float4(patterned(place), 1.0);
    cloth.rgb = lerp(cloth.rgb, paint.trim.rgb, cut.r);
    cloth = withPicture(cloth, firstPicture, 0, place, panel.z);
    cloth = withPicture(cloth, secondPicture, 1, place, panel.z);
    cloth = withPicture(cloth, thirdPicture, 2, place, panel.z);
    cloth = lerp(cloth, float4(paint.under.rgb, WEAVE_IN_PRINT), cut.g);
    cloth = lerp(cloth, float4(paint.trim.rgb, WEAVE_ON_BUTTONS), cut.b);
    const float light = pow(cut.a / PLAIN, LIGHT);
    const float fading = paint.under.a * (1.0 - cut.g) * (1.0 - cut.b);
    const float3 lit = cloth.rgb * lerp(light, min(light, 1.0), fading);
    const float worn = MOST_WORN * (1.0 - exp(-max(light - 1.0, 0.0) * fading / MOST_WORN));
    return float4(lerp(lit, WORN_OFF, worn), cloth.a);
}
