/// \file
/// Pictures that lie on something.

#pragma once

/// As `MakersDozen::Creator::PrintPaint`.
struct PrintPaint {
    float4 colour;
    float4 lies;
    float4 turn;
};

/// What `print` of `picture` shows at `place`, in metres from the middle of the place it lies on: its colour multiplied
/// by how much it covers, which is in alpha. The colours of `picture` are multiplied by its alpha already.
float4 printedAt(PrintPaint print, Texture2D picture, SamplerState smooth, float2 place) {
    const float2 from = place - print.lies.xy;
    const float2 turned =
        float2(from.x * print.turn.x + from.y * print.turn.y, from.y * print.turn.x - from.x * print.turn.y);
    const float2 uv = turned / (print.lies.z * print.turn.zw) + 0.5;
    const float4 printed = picture.SampleGrad(smooth, uv, ddx(uv), ddy(uv));
    const bool isOn = all(uv >= 0.0) && all(uv <= 1.0);
    return isOn ? float4(printed.rgb * print.colour.rgb, printed.a) * print.colour.a : float4(0.0);
}
