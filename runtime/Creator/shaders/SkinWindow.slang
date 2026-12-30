/// \file
/// Where the texture of the head shows the skin, which has a texture of its own because it is seen from close by: a
/// part of the texture of the body, spread out most where the face is.

#pragma once

/// The same as `HEAD_ROWS`, `HEAD_MIDDLE` and `HEAD_WARP` in `training/creator_export/skin_windows.py`.
static const float2 HEAD_ROWS = float2(0.6405, 0.9945);
static const float HEAD_MIDDLE = 0.5166;
static const float2 HEAD_WARP = float2(0.150, 0.186);
/// How much skin a unit of the body's texture shows on most of the body and on most of the head, in metres.
static const float BODY_METRES = 2.20;
static const float HEAD_METRES = 0.95;
/// The same as `LEAST_METRES`, `OCTAVES` and `ROOM` in `training/creator_export/skin_places.py`.
static const float LEAST_METRES = 0.4;
static const float METRE_OCTAVES = 4.0;
static const float CUT_ROOM = 0.03;

/// How much skin a unit of the body's texture shows where `places` is a texel of `skin_places.png` or
/// `face_places.png`, in metres.
float metresAt(float3 places) {
    return LEAST_METRES * exp2(places.r * METRE_OCTAVES);
}

/// The place in the head's texture of the place `uv` in the body's.
float2 headFromSkin(float2 uv) {
    const float reach = sqrt(HEAD_WARP.x / (3.0 * HEAD_WARP.y));
    const float turned = (uv.y - HEAD_MIDDLE) / (2.0 * HEAD_WARP.y * reach * reach * reach);
    const float across = 2.0 * reach * sinh(asinh(turned) / 3.0);
    return float2((uv.x - HEAD_ROWS.x) / (HEAD_ROWS.y - HEAD_ROWS.x), across * 0.5 + 0.5);
}

/// The place in the body's texture of the place `uv` in the head's.
float2 skinFromHead(float2 uv) {
    const float across = uv.y * 2.0 - 1.0;
    return float2(
        lerp(HEAD_ROWS.x, HEAD_ROWS.y, uv.x), HEAD_MIDDLE + across * (HEAD_WARP.x + across * across * HEAD_WARP.y));
}

/// How much of the body's texture a unit of the head's covers along each of its sides at the place `uv` in it.
float2 headSpan(float2 uv) {
    const float across = uv.y * 2.0 - 1.0;
    return float2(HEAD_ROWS.y - HEAD_ROWS.x, 2.0 * (HEAD_WARP.x + 3.0 * across * across * HEAD_WARP.y));
}
