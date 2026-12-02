// DIAGNOSTIC Round 9 (BTBH_GPU_DIAG_TAAU with BTBH_GPU_DIAG_UPSCALE=taau_depth; branch diag/phone-upscale-round9; not
// release shaders): Round 8's resolve (production_taau_resolve.comp.hlsl, kept as it was) with the knob's cheaper
// options, one file a combination (production_taau_r9_resolve_*.comp.hlsl and *.frag.hlsl define these and include
// this):
// - TAAU_FRAGMENT 1: a fullscreen fragment pass (the tile path on Adreno) in place of the compute pass, with the same
//   maths: no group-shared cache, so a pixel fetches its own render texels (the depth's 2 x 2 by one gather);
// - TAAU_RGBA8 1 (compute): the history is written as RGBA8 (a fragment pass writes its target's format, which the
//   renderer picks);
// - TAAU_TAPS 1: the history by one bilinear tap in place of Catmull-Rom's 5;
// - TAAU_NEIGHBOURS 5: the cross of 5 render texels round the nearest jittered sample in place of the 3 x 3, for this
//   frame's kernel and the clamp's box;
// - TAAU_MOVING 1 (velocity): the moving pass's velocity (FSR 3's convention: UV, previous minus current) reprojects
//   the pixel where it was written at the nearest depth's texel, the depth elsewhere; 2 (mask): where the moving pass
//   marked any of the 2 x 2 texels round the pixel, the history is dropped and this frame alone shows, through the
//   kernel at render pixels (as on a history's first frame).
// The weight the history keeps in alpha is stored times history_controls.x (1/32 for an RGBA8 history: at most 16 + 9
// fits in 8 bits, a step of 1/8) and read back times history_controls.y. An RGBA8 history is dithered by
// history_controls.z (one level, with the frame's seed in history_controls.w) before it is rounded: its 8 bits would
// otherwise stall the blend's small steps (at 1/17 of the way a frame, a gap under 8 levels never closes).
// For size=render the renderer runs the same files with the output at the render size (scale 1, the kernel in render
// pixels).
// DIAGNOSTIC Round 9b (same branch):
// - TAAU_MOVING 3 (box): no moving pass; the uniform block carries up to TAAU_BOXES screen rectangles (UV) and depth
//   ranges of the moving draws' bounds (the CPU projects them), and the history is dropped where the pixel lies in a
//   rectangle and its nearest depth in that box's range (as the mask drops it);
// - TAAU_DIRECT 1 (fragment, output=direct with sharpen=none): the pass writes the history (target 0) and the frame's
//   composite (target 1, the frame's format, alpha 1) at once, so no output pass copies the one into the other.
#ifndef TAAU_FRAGMENT
#define TAAU_FRAGMENT 0
#endif
#ifndef TAAU_RGBA8
#define TAAU_RGBA8 0
#endif
#ifndef TAAU_TAPS
#define TAAU_TAPS 5
#endif
#ifndef TAAU_NEIGHBOURS
#define TAAU_NEIGHBOURS 9
#endif
#ifndef TAAU_MOVING
#define TAAU_MOVING 0
#endif
#ifndef TAAU_DIRECT
#define TAAU_DIRECT 0
#endif
// (Round 9b: the boxes the block holds at most; BTBH_GPU_TAAU_R9_BOXES in btbh_gpu_fsr3.h. The screen's tiles for
// them, TAAU_TILES_X x TAAU_TILES_Y: each tile's 16 bits say which boxes touch it, two tiles a uint.)
#define TAAU_BOXES 16
#define TAAU_TILES_X 16
#define TAAU_TILES_Y 8

#if TAAU_FRAGMENT
Texture2D<float4> color_texture : register(t0, space2);
SamplerState color_sampler : register(s0, space2);
Texture2D<float> depth_texture : register(t1, space2);
SamplerState depth_sampler : register(s1, space2);
Texture2D<float4> history_texture : register(t2, space2);
SamplerState history_sampler : register(s2, space2);
#if TAAU_MOVING == 1 || TAAU_MOVING == 2
Texture2D<float4> moving_texture : register(t3, space2);
SamplerState moving_sampler : register(s3, space2);
#endif
cbuffer TaauUniforms : register(b0, space3)
#else
Texture2D<float4> color_texture : register(t0, space0);
SamplerState color_sampler : register(s0, space0);
Texture2D<float> depth_texture : register(t1, space0);
SamplerState depth_sampler : register(s1, space0);
Texture2D<float4> history_texture : register(t2, space0);
SamplerState history_sampler : register(s2, space0);
#if TAAU_MOVING == 1 || TAAU_MOVING == 2
Texture2D<float4> moving_texture : register(t3, space0);
SamplerState moving_sampler : register(s3, space0);
#endif
#if TAAU_RGBA8
[[vk::image_format("rgba8")]] RWTexture2D<float4> output_texture : register(u0, space1);
#else
[[vk::image_format("rgba16f")]] RWTexture2D<float4> output_texture : register(u0, space1);
#endif
cbuffer TaauUniforms : register(b0, space2)
#endif
{
    // The previous frame's view-projection times the inverse of this frame's, both without the jitter.
    float4x4 reprojection;
    // 1 / width, 1 / height, width, height of the render size, then of the output (the render size for size=render).
    float4 render_metrics;
    float4 output_metrics;
    // x, y: this frame's jitter in render pixels (AMD's convention); z: 1 while the history holds; w unused.
    float4 jitter_history;
    // x: the stored alpha per unit of weight; y: its inverse; z: the dither (1/255 for RGBA8, else 0); w: the seed.
    float4 history_controls;
#if TAAU_MOVING == 3
    // (Round 9b, moving=box) x: the boxes this frame; yzw unused. Box i: [2 i] its rectangle in UV (min x, min y, max
    // x, max y), [2 i + 1].xy its depth range (nearest, farthest; standard depth).
    float4 box_count;
    float4 boxes[TAAU_BOXES * 2];
    // The tiles' masks: tile t (row-major, TAAU_TILES_X a row over the UV square) in bits 16 (t & 1) of uint t / 2.
    uint4 box_tiles[TAAU_TILES_X * TAAU_TILES_Y / 8];
#endif
};

#define TAAU_TILE 8
#define TAAU_CACHE 12
#define TAAU_HISTORY_MAX 16.0f
#define TAAU_HISTORY_MOVING 2.0f
#define TAAU_MOVING_PIXELS 8.0f
#define TAAU_GAMMA 2.0f
#define TAAU_REJECT 8.0f
// The moving pass clears its velocity target to 64 (production_taau_r9_moving_velocity.frag): no real motion is that far.
#define TAAU_VELOCITY_UNSET 32.0f

#if TAAU_NEIGHBOURS == 5
#define TAAU_COUNT 5
static const int2 taau_offsets[5] = {
    int2(0, 0), int2(0, -1), int2(-1, 0), int2(1, 0), int2(0, 1)
};
#else
#define TAAU_COUNT 9
static const int2 taau_offsets[9] = {
    int2(-1, -1), int2(0, -1), int2(1, -1), int2(-1, 0), int2(0, 0), int2(1, 0), int2(-1, 1), int2(0, 1), int2(1, 1)
};
#endif

float3 rgb_to_ycocg(float3 rgb)
{
    return float3(
        0.25f * rgb.r + 0.5f * rgb.g + 0.25f * rgb.b,
        0.5f * rgb.r - 0.5f * rgb.b,
        -0.25f * rgb.r + 0.5f * rgb.g - 0.25f * rgb.b
    );
}

float3 ycocg_to_rgb(float3 ycocg)
{
    return float3(ycocg.x + ycocg.y - ycocg.z, ycocg.x + ycocg.z, ycocg.x - ycocg.y - ycocg.z);
}

#if TAAU_TAPS == 1
// One bilinear tap.
float4 sample_history(float2 uv)
{
    return history_texture.SampleLevel(history_sampler, uv, 0.0f);
}
#else
// Catmull-Rom at uv from 5 bilinear taps (the 4 x 4 kernel's corners dropped), as Round 8's.
float4 sample_history(float2 uv)
{
    const float2 size = output_metrics.zw;
    const float2 position = uv * size;
    const float2 centre = floor(position - 0.5f) + 0.5f;
    const float2 f = position - centre;
    const float2 f2 = f * f;
    const float2 f3 = f2 * f;
    const float2 w0 = f2 - 0.5f * (f3 + f);
    const float2 w1 = 1.5f * f3 - 2.5f * f2 + 1.0f;
    const float2 w3 = 0.5f * (f3 - f2);
    const float2 w2 = 1.0f - w0 - w1 - w3;
    const float2 w12 = w1 + w2;
    const float2 t0 = (centre - 1.0f) * output_metrics.xy;
    const float2 t12 = (centre + w2 / w12) * output_metrics.xy;
    const float2 t3 = (centre + 2.0f) * output_metrics.xy;
    const float top = w12.x * w0.y;
    const float left = w0.x * w12.y;
    const float middle = w12.x * w12.y;
    const float right = w3.x * w12.y;
    const float bottom = w12.x * w3.y;
    const float4 sum =
        history_texture.SampleLevel(history_sampler, float2(t12.x, t0.y), 0.0f) * top +
        history_texture.SampleLevel(history_sampler, float2(t0.x, t12.y), 0.0f) * left +
        history_texture.SampleLevel(history_sampler, t12, 0.0f) * middle +
        history_texture.SampleLevel(history_sampler, float2(t3.x, t12.y), 0.0f) * right +
        history_texture.SampleLevel(history_sampler, float2(t12.x, t3.y), 0.0f) * bottom;
    return sum / (top + left + middle + right + bottom);
}
#endif

int2 clamp_texel(int2 texel)
{
    return clamp(texel, int2(0, 0), int2(render_metrics.zw) - 1);
}

float2 texel_uv(int2 texel)
{
    return (float2(clamp_texel(texel)) + 0.5f) * render_metrics.xy;
}

#if TAAU_FRAGMENT
// This frame's render texel in YCoCg.
float3 neighbour(int2 texel)
{
    return rgb_to_ycocg(max(color_texture.SampleLevel(color_sampler, texel_uv(texel), 0.0f).rgb, 0.0f));
}
#else
groupshared float3 cached_color[TAAU_CACHE * TAAU_CACHE];
groupshared float cached_depth[TAAU_CACHE * TAAU_CACHE];
#if TAAU_MOVING == 1
groupshared float2 cached_moving[TAAU_CACHE * TAAU_CACHE];
#elif TAAU_MOVING == 2
groupshared float cached_moving[TAAU_CACHE * TAAU_CACHE];
#endif
// The first render texel of this group's cache.
static int2 cache_base;

uint cache_index(int2 texel)
{
    const int2 local = texel - cache_base;
    return (uint)(local.y * TAAU_CACHE + local.x);
}

float3 neighbour(int2 texel)
{
    return cached_color[cache_index(texel)];
}
#endif

// The nearest depth (standard depth: 1 is far) of the 2 x 2 render texels whose samples surround the pixel, from
// `corner`, its texel, and (mask) whether the moving pass marked any of the four.
void nearest_depth(int2 corner, out float depth, out int2 depth_texel, out bool moving)
{
#if TAAU_FRAGMENT
    // Gather's order: x (0, 1), y (1, 1), z (1, 0), w (0, 0) from the corner.
    const float2 quad_uv = (float2(corner) + 1.0f) * render_metrics.xy;
    const float4 quad = depth_texture.GatherRed(depth_sampler, quad_uv);
    depth = quad.w;
    depth_texel = corner;
    if (quad.z < depth)
    {
        depth = quad.z;
        depth_texel = corner + int2(1, 0);
    }
    if (quad.x < depth)
    {
        depth = quad.x;
        depth_texel = corner + int2(0, 1);
    }
    if (quad.y < depth)
    {
        depth = quad.y;
        depth_texel = corner + int2(1, 1);
    }
#if TAAU_MOVING == 2
    moving = any(moving_texture.GatherRed(moving_sampler, quad_uv) > 0.5f);
#else
    moving = false;
#endif
#else
    depth = 2.0f;
    depth_texel = corner;
    moving = false;
    [unroll]
    for (int dy = 0; dy < 2; ++dy)
    {
        [unroll]
        for (int dx = 0; dx < 2; ++dx)
        {
            const int2 texel = corner + int2(dx, dy);
            const float texel_depth = cached_depth[cache_index(texel)];
            if (texel_depth < depth)
            {
                depth = texel_depth;
                depth_texel = texel;
            }
#if TAAU_MOVING == 2
            moving = moving || cached_moving[cache_index(texel)] > 0.5f;
#endif
        }
    }
#endif
}

#if TAAU_MOVING == 1
// The moving pass's velocity at the texel (x at TAAU_VELOCITY_UNSET or more: not written).
float2 moving_velocity(int2 texel)
{
#if TAAU_FRAGMENT
    return moving_texture.SampleLevel(moving_sampler, texel_uv(texel), 0.0f).xy;
#else
    return cached_moving[cache_index(texel)];
#endif
}
#endif

#if TAAU_MOVING == 3
// (Round 9b) Whether the pixel (its UV) at `depth` lies in one of the moving draws' boxes: inside its rectangle and its
// depth range. Only the boxes its tile's mask names are tested.
bool in_moving_box(float2 uv, float depth)
{
    const uint2 tile = min(uint2(saturate(uv) * float2(TAAU_TILES_X, TAAU_TILES_Y)),
        uint2(TAAU_TILES_X - 1, TAAU_TILES_Y - 1));
    const uint index = tile.y * TAAU_TILES_X + tile.x;
    uint bits = (box_tiles[index >> 3u][(index >> 1u) & 3u] >> ((index & 1u) * 16u)) & 0xffffu;
    bool inside = false;
    while (bits != 0u && !inside)
    {
        const uint box = firstbitlow(bits);
        bits &= bits - 1u;
        const float4 rect = boxes[box * 2u];
        const float2 range = boxes[box * 2u + 1u].xy;
        inside = all(uv >= rect.xy) && all(uv <= rect.zw) && depth >= range.x && depth <= range.y;
    }
    return inside;
}
#endif

// A dither in [-0.5, 0.5) for the pixel and the frame.
float dither(int2 pixel)
{
    uint h = (uint)pixel.x * 1973u + (uint)pixel.y * 9277u + (uint)history_controls.w * 26699u;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    h ^= h >> 15;
    return (float)(h & 0xffffu) * (1.0f / 65536.0f) - 0.5f;
}

float4 resolve(int2 pixel)
{
    const float2 scale = render_metrics.zw * output_metrics.xy;
    const float2 jitter = jitter_history.xy;
    const float2 uv = (float2(pixel) + 0.5f) * output_metrics.xy;
    // This pixel's centre in render pixels, without the jitter.
    const float2 position = (float2(pixel) + 0.5f) * scale;

    float depth;
    int2 depth_texel;
    bool moving;
    nearest_depth(int2(floor(position + jitter - 0.5f)), depth, depth_texel, moving);
    const float4 previous_clip = mul(reprojection, float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f));
    float2 previous_uv = previous_clip.w > 1e-6f
        ? previous_clip.xy / previous_clip.w * float2(0.5f, -0.5f) + 0.5f
        : float2(-1.0f, -1.0f);
#if TAAU_MOVING == 1
    const float2 velocity = moving_velocity(depth_texel);
    if (velocity.x < TAAU_VELOCITY_UNSET)
    {
        previous_uv = uv + velocity;
    }
#endif
#if TAAU_MOVING == 3
    moving = in_moving_box(uv, depth);
#endif
    bool history_holds = jitter_history.z > 0.5f &&
        all(previous_uv >= 0.0f) && all(previous_uv <= 1.0f);
#if TAAU_MOVING >= 2
    history_holds = history_holds && !moving;
#endif
    float4 history = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (history_holds)
    {
        history = sample_history(previous_uv);
    }
    const float speed = length((previous_uv - uv) * output_metrics.zw);
    float accumulated = history_holds
        ? min(max(history.a * history_controls.y, 0.0f),
            lerp(TAAU_HISTORY_MAX, TAAU_HISTORY_MOVING, saturate(speed / TAAU_MOVING_PIXELS)))
        : 0.0f;
    const float3 history_ycocg = rgb_to_ycocg(max(history.rgb, 0.0f));

    // This frame round the nearest jittered sample; the kernel in render pixels while the history is empty.
    const float2 kernel = lerp(float2(1.0f, 1.0f), 1.0f / scale, saturate(accumulated * 0.5f));
    const int2 nearest = int2(floor(position + jitter));
    float3 sum = float3(0.0f, 0.0f, 0.0f);
    float weight = 0.0f;
    float3 moment1 = float3(0.0f, 0.0f, 0.0f);
    float3 moment2 = float3(0.0f, 0.0f, 0.0f);
    float3 lowest = float3(1e9f, 1e9f, 1e9f);
    float3 highest = float3(-1e9f, -1e9f, -1e9f);
    [unroll]
    for (int index = 0; index < TAAU_COUNT; ++index)
    {
        const int2 texel = nearest + taau_offsets[index];
        const float3 colour = neighbour(texel);
        const float2 offset = (float2(texel) + 0.5f - jitter - position) * kernel;
        // exp(-2.29 d^2), a Blackman-Harris's shape.
        const float texel_weight = exp2(-3.3037f * dot(offset, offset));
        sum += colour * texel_weight;
        weight += texel_weight;
        moment1 += colour;
        moment2 += colour * colour;
        lowest = min(lowest, colour);
        highest = max(highest, colour);
    }
    const float3 current = sum / weight;
    const float3 mean = moment1 * (1.0f / (float)TAAU_COUNT);
    const float3 deviation = sqrt(max(moment2 * (1.0f / (float)TAAU_COUNT) - mean * mean, 0.0f));
    const float3 box_low = max(lowest, mean - TAAU_GAMMA * deviation);
    const float3 box_high = min(highest, mean + TAAU_GAMMA * deviation);
    const float3 clamped = clamp(history_ycocg, box_low, box_high);
    accumulated *= saturate(1.0f - TAAU_REJECT * length(history_ycocg - clamp(history_ycocg, lowest, highest)));
    const float total = accumulated + weight;
    const float alpha = history_holds ? weight / max(total, 1e-6f) : 1.0f;
    const float3 result = max(ycocg_to_rgb(lerp(clamped, current, alpha)), 0.0f) + dither(pixel) * history_controls.z;
    return float4(result, total * history_controls.x);
}

#if TAAU_FRAGMENT && TAAU_DIRECT
// (Round 9b, output=direct) The history, and the frame's composite: the same colour (as the output pass would copy it)
// with alpha 1.
struct ResolveOutput
{
    float4 history : SV_Target0;
    float4 composite : SV_Target1;
};

ResolveOutput main(float4 position : SV_Position)
{
    const float4 history = resolve(int2(position.xy));
    ResolveOutput output;
    output.history = history;
    output.composite = float4(history.rgb, 1.0f);
    return output;
}
#elif TAAU_FRAGMENT
float4 main(float4 position : SV_Position) : SV_Target0
{
    return resolve(int2(position.xy));
}
#else
[numthreads(TAAU_TILE, TAAU_TILE, 1)]
void main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID, uint thread_index : SV_GroupIndex)
{
    const float2 scale = render_metrics.zw * output_metrics.xy;
    const int2 render_size = int2(render_metrics.zw);
    const int2 origin = int2(group.xy) * TAAU_TILE;
    // The render texels this group's pixels read: the 3 x 3 round each nearest sample, whatever the jitter.
    cache_base = int2(floor((float2(origin) + 0.5f) * scale - 0.5f)) - 1;
    const int2 last = int2(floor((float2(origin) + (TAAU_TILE - 0.5f)) * scale + 0.5f)) + 1;
    const int2 extent = min(last - cache_base + 1, int2(TAAU_CACHE, TAAU_CACHE));
    const uint count = (uint)(extent.x * extent.y);
    for (uint index = thread_index; index < count; index += TAAU_TILE * TAAU_TILE)
    {
        const int2 local = int2((int)(index % (uint)extent.x), (int)(index / (uint)extent.x));
        const uint slot = (uint)(local.y * TAAU_CACHE + local.x);
        const int2 texel = clamp(cache_base + local, int2(0, 0), render_size - 1);
        const float2 uv = (float2(texel) + 0.5f) * render_metrics.xy;
        cached_color[slot] = rgb_to_ycocg(max(color_texture.SampleLevel(color_sampler, uv, 0.0f).rgb, 0.0f));
        cached_depth[slot] = depth_texture.SampleLevel(depth_sampler, uv, 0.0f);
#if TAAU_MOVING == 1
        cached_moving[slot] = moving_texture.SampleLevel(moving_sampler, uv, 0.0f).xy;
#elif TAAU_MOVING == 2
        cached_moving[slot] = moving_texture.SampleLevel(moving_sampler, uv, 0.0f).x;
#endif
    }
    GroupMemoryBarrierWithGroupSync();

    const int2 pixel = origin + int2(thread.xy);
    if (pixel.x >= (int)output_metrics.z || pixel.y >= (int)output_metrics.w)
    {
        return;
    }
    output_texture[pixel] = resolve(pixel);
}
#endif
