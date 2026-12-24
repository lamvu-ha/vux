// Light waves between the back and front layers of the wallpaper.
// Coordinates are those of the 1280x800 page.
Texture2D back : register(t0); Texture2D front : register(t1); Texture2D glow : register(t2); SamplerState smp : register(s0);
cbuffer C : register(b0) { float2 size; float t; float sheen; };       // sheen: 1 without the light over the slabs, 2 with it everywhere, for finding out what moves
cbuffer Spots : register(b1) { float4 place[512]; };   // the pieces to draw, as shares of the screen

cbuffer Hues : register(b2) { float4 hue[33]; float4 how; };          // the colours chosen; how: whether there are any, where they start, how much of them the screen shows (below 0: from first to last, once), how strong

// The picture is made of one red: that share of each pixel takes the chosen colour of its place. White, grey and the window's yellow and green dots stay.
float3 dyed(float3 c, float2 p)
{
    float low = min(c.r, min(c.g, c.b)), d = max(c.r, max(c.g, c.b)) - low; if (how.x < .5 || d < .0005) return c;
    float lean = (c.g - c.b) / d, at = (p.x * .82 + p.y * .42) / 1386 + lean * .05;
    at = 32 * (how.z < 0 ? saturate(at) : frac(at * how.z - how.y + 8)); int i = min((int)at, 31); float3 to = lerp(hue[i].rgb, hue[i + 1].rgb, at - i) * how.w;
    return lerp(low + d * to, c, smoothstep(.55, .72, lean));
}

// The picture fills screens of any shape, cut at the edges as Windows' "Fill" does.
float2 page(float2 at) { float2 k = size / max(size.x / 1280, size.y / 800) / float2(1280, 800); return .5 + (at / size - .5) * k; }

float4 vs(uint i : SV_VertexID, uint n : SV_InstanceID) : SV_Position
{
    float4 r = place[n]; return float4((i & 1 ? r.z : r.x) * 2 - 1, 1 - (i >> 1 ? r.w : r.y) * 2, 0, 1);
}

float gauss(float x) { return exp(-x * x); }

// A sheet of light: many fine lines that share one swell.
float3 ribbon(float2 p, float base, float amp, float seed, float speed, int n, float3 deep, float3 hot)
{
    float reach = amp * 1.42 + 23 + 48, off = abs(p.y - base);
    if (off > reach) return 0;                        // no line comes near: most of the picture
    float3 sum = 0;
    float T = t * speed, swell = .45 + .55 * sin(p.x * .0023 + T * .21 + seed);
    float width = 46 * (.35 + .65 * sin(p.x * .0041 - T * .3 + seed));
    [loop] for (int i = 0; i < n; i++)
    {
        float u = i / (float)(n - 1);
        float a = p.x * .0052 + T * .55 + u * 1.5 + seed;
        float b = p.x * .0117 - T * .38 + u * 2.6 + seed * 2.3;
        float y = base + (u - .5) * width + amp * swell * (sin(a) + .42 * sin(b));
        float slope = amp * swell * (.0052 * cos(a) + .0049 * cos(b));
        float d = abs(p.y - y) * rsqrt(1 + slope * slope);
        if (d > 55) continue;
        float run = .5 + .5 * sin(p.x * .0095 - T * 1.7 + u * 3.4 + seed), runs = .30 + .70 * run * run * run;   // light running along the line
        float in01 = 1 - abs(u * 2 - 1), weight = .45 + .55 * in01 * in01;
        sum += lerp(deep, hot, runs * weight) * runs * weight * (.62 * gauss(d / .95) + .16 / (1 + d * d * .045) * exp(-d * .03) * saturate((55 - d) / 25));
    }
    return sum * 12.0 / n;
}

// The ribbons alone, drawn at half size: they are soft, and this is the costly part.
float4 light(float4 pos : SV_Position) : SV_Target
{
    float2 uv = page(pos.xy), p = uv * float2(1280, 800);
    if (front.Sample(smp, uv).a > .996) return 0;     // hidden behind a slab

    // Keep the clock, the headlines and the icon names easy to read.
    float text = smoothstep(228, 262, p.x) * (1 - smoothstep(640, 720, p.x)) * smoothstep(488, 520, p.y) * (1 - smoothstep(712, 740, p.y));
    float icons = 1 - smoothstep(190, 250, p.x);
    float calm = (1 - .60 * text) * (1 - .45 * icons);

    float mid = 468 - (p.x - 640) * .30, low = 622 - (p.x - 640) * .13;
    float3 c = ribbon(p, mid, 78, .6, 1.0, 15, float3(.62, .03, .08), float3(1, .46, .36)) * 1.15;
    c += ribbon(p, low, 50, 3.9, .85, 12, float3(.55, .02, .11), float3(1, .36, .40));
    c += ribbon(p, 74 + (p.x - 640) * .035, 30, 7.4, .9, 8, float3(.50, .03, .08), float3(1, .40, .34)) * .8;
    c += float3(.13, .014, .024) * gauss((p.y - mid) / 120) * (.6 + .4 * sin(p.x * .006 - t * .7));
    c += float3(.11, .010, .026) * gauss((p.y - low) / 60) * (.6 + .4 * sin(p.x * .007 - t * .9 + 2));
    return float4(c * calm, 1);
}

float4 ps(float4 pos : SV_Position) : SV_Target
{
    float2 uv = page(pos.xy), p = uv * float2(1280, 800);
    float3 col = back.Sample(smp, uv).rgb;
    float4 f = front.Sample(smp, uv);                 // premultiplied

    // Swells rolling over the floor grid, towards the viewer.
    float s = max(p.y - 560, 0), v = s / (.309 + s * .951 / 520), w = 1 - v * .951 / 520;
    float X = (p.x - 650) * w;
    float ring = length(float2(X * .55, v + 70));
    float roll = pow(.5 + .5 * sin(ring * .046 - t * 1.25 + .5 * sin(X * .008 + t * .4)), 7);
    float onFloor = smoothstep(560, 600, p.y) * gauss((p.x - 650) / 620);
    col *= 1 + 2.6 * roll * onFloor;
    col += float3(.20, .030, .040) * roll * onFloor * .55;

    col += glow.Sample(smp, pos.xy / size).rgb;

    // The slabs in front catch the light as it passes.
    float lum = dot(f.rgb, float3(.3, .5, .2));
    float at = frac(t / 9) * 2300 - 350;
    float sweep = sheen > 1.5 ? 1 : sheen > .5 ? 0 : gauss((p.x + p.y * .55 - at) / 95);
    f.rgb += f.rgb * sweep * (.22 + .62 * smoothstep(.10, .45, lum));
    f.rgb += f.a * float3(.10, .018, .022) * sweep * smoothstep(.02, .08, lum);

    col = f.rgb + (1 - f.a) * (1 - exp(-col * 1.12));
    col = dyed(col, p);
    float noise = frac(52.9829189 * frac(dot(pos.xy, float2(.06711056, .00583715))));
    return float4(col + (noise - .5) / 255, 1);
}
