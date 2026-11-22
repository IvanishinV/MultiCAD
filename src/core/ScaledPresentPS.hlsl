// Smooth: a Catmull-Rom cubic, like a display's own scaler. Sharp: game pixels keep
// their size and only the screen pixels on their edges mix.
// RGB565 is expanded exactly as DirectDraw's blit does, so colours match a 1:1 blit.

Texture2D<uint> picture : register(t0);

// Matches Placement in ScaledPresenter.cpp.
cbuffer Placement : register(b0)
{
    float2 origin;          // the picture's top left in the window, in screen pixels
    float2 gamePerScreen;
    int2 lastPixel;
    int smooth;
};

// Each n-bit channel value v becomes round(v * 255 / (2^n - 1)). Exact in float, as
// that is never a tie; integer division is far slower on Intel GPUs.
float3 expand(int2 at)
{
    const uint pixel = picture.Load(int3(at, 0));
    const uint3 v = uint3(pixel >> 11, (pixel >> 5) & 63, pixel & 31);
    return floor(float3(v) * float3(255.0 / 31.0, 255.0 / 63.0, 255.0 / 31.0) + 0.5);
}

float3 sharp(float2 at)
{
    // Mix across the nearest edge only, by how much of this screen pixel lies past it.
    const float2 edge = floor(at + 0.5);
    const float2 past = saturate((at - edge) / gamePerScreen + 0.5);

    const int2 after = clamp(int2(edge), int2(0, 0), lastPixel);
    const int2 before = clamp(int2(edge) - 1, int2(0, 0), lastPixel);

    const float3 top = lerp(expand(int2(before.x, before.y)), expand(int2(after.x, before.y)), past.x);
    const float3 bottom = lerp(expand(int2(before.x, after.y)), expand(int2(after.x, after.y)), past.x);
    return lerp(top, bottom, past.y);
}

float4 catmullRom(float t)
{
    const float t2 = t * t;
    const float t3 = t2 * t;

    return float4(-0.5 * t3 + t2 - 0.5 * t,
                   1.5 * t3 - 2.5 * t2 + 1.0,
                  -1.5 * t3 + 2.0 * t2 + 0.5 * t,
                   0.5 * t3 - 0.5 * t2);
}

float3 cubic(float2 at)
{
    const float2 from = at - 0.5;   // pixel centres are at i + 0.5
    const float2 second = floor(from);
    const float4 wx = catmullRom(from.x - second.x);
    const float4 wy = catmullRom(from.y - second.y);

    const int2 first = int2(second) - 1;
    float3 sum = float3(0.0, 0.0, 0.0);

    [unroll]
    for (int row = 0; row < 4; ++row)
    {
        const int y = clamp(first.y + row, 0, lastPixel.y);
        float3 across = float3(0.0, 0.0, 0.0);

        [unroll]
        for (int column = 0; column < 4; ++column)
            across += wx[column] * expand(int2(clamp(first.x + column, 0, lastPixel.x), y));

        sum += wy[row] * across;
    }

    return sum;
}

float4 main(float4 position : SV_Position) : SV_Target
{
    const float2 at = (position.xy - origin) * gamePerScreen;   // in game pixels

    // A shrunk picture stays sharp: the cubic would skip game pixels. A real branch:
    // ?: would run both filters.
    const bool enlarged = gamePerScreen.x < 1.0 && gamePerScreen.y < 1.0;
    float3 colour;

    [branch]
    if (smooth != 0 && enlarged)
        colour = cubic(at);
    else
        colour = sharp(at);

    return float4(saturate(colour / 255.0), 1.0);
}
