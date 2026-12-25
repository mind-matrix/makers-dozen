/// \file
/// Pictures that lie on something.

#pragma once

/// As `MakersDozen::Creator::PrintPaint`.
struct PrintPaint {
    float4 colour;
    float4 lies;
    float4 turn;
};

/// Where `place`, in metres from the middle of the place `print` lies on, is as seen from the middle of the print and
/// turned with it.
float2 inPrint(PrintPaint print, float2 place) {
    const float2 from = place - print.lies.xy;
    return float2(from.x * print.turn.x + from.y * print.turn.y, from.y * print.turn.x - from.x * print.turn.y);
}

/// What `print` of `picture` shows at `place`, in metres from the middle of the place it lies on: its colour multiplied
/// by how much it covers, which is in alpha. The colours of `picture` are multiplied by its alpha already, and run over
/// `spread` metres, or over a texel of what is painted if that is more.
float4 printedAt(PrintPaint print, Texture2D picture, SamplerState smooth, float2 place, float spread = 0.0) {
    const float2 uv = inPrint(print, place) / (print.lies.z * print.turn.zw) + 0.5;
    const float2 texel = float2(length(ddx(place)), length(ddy(place)));
    const float2 runs = max(spread / max(texel, 1.0e-6), 1.0);
    const float4 printed = picture.SampleGrad(smooth, uv, ddx(uv) * runs.x, ddy(uv) * runs.y);
    const bool isOn = all(uv >= 0.0) && all(uv <= 1.0);
    return isOn ? float4(printed.rgb * print.colour.rgb, printed.a) * print.colour.a : float4(0.0);
}
