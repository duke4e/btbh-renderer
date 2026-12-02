// The phone TAAU's resolve (since 0.27.0, BTBHGPUScenePost.upscale_mode BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE): a
// fullscreen fragment pass (production_post.vert) that blends this frame into a history at the render size and writes
// the frame's composite beside it, which the window's present then scales LINEAR to its size. Its two files define
// TAAU_MOVING and include this:
// - TAAU_MOVING 2 (production_taau_resolve_mask.frag): where the silhouette pass (production_taau_silhouette.frag)
//   marked any of the 2 x 2 render texels round the pixel's jittered sample, the history is dropped and this frame alone
//   shows, through the kernel at render pixels (as on a history's first frame);
// - TAAU_MOVING 3 (production_taau_resolve_boxes.frag): no silhouette pass; the block carries up to TAAU_BOXES screen
//   rectangles (UV) and depth ranges of the moving draws' bounds (the CPU projects them), and the history is dropped
//   where the pixel lies in a rectangle and its nearest depth in that box's range.
// The maths is Round 9b's (diag/phone-upscale-round9, production_taau_r9.hlsli), measured on Be The Bullet Hell v2's
// phone, unchanged for the paths this mode runs: an RGBA8 history (its weight in alpha, stored times
// history_controls.x, 1/32, read back times history_controls.y, and its colour dithered by history_controls.z, one
// level, with the frame's seed in history_controls.w: 8 bits would otherwise stall the blend's small steps), the history
// by one bilinear tap, the cross of 5 render texels round the nearest jittered sample for this frame's kernel and the
// clamp's box, the camera's motion from the nearest depth of the 2 x 2 and the previous view-projection. The block
// keeps the history's size (output_metrics) apart from the render size (render_metrics), as Round 9b's did, so the
// pictures are Round 9b's to the bit; in this mode both are the render size.
#ifndef TAAU_MOVING
#define TAAU_MOVING 2
#endif
// The boxes the block holds at most (BTBH_GPU_TAAU_BOXES in btbh_gpu_fsr3.h), and the screen's tiles for them,
// TAAU_TILES_X x TAAU_TILES_Y: each tile's 16 bits say which boxes touch it, two tiles a uint.
#define TAAU_BOXES 16
#define TAAU_TILES_X 16
#define TAAU_TILES_Y 8

Texture2D<float4> color_texture : register(t0, space2);
SamplerState color_sampler : register(s0, space2);
Texture2D<float> depth_texture : register(t1, space2);
SamplerState depth_sampler : register(s1, space2);
Texture2D<float4> history_texture : register(t2, space2);
SamplerState history_sampler : register(s2, space2);
#if TAAU_MOVING == 2
Texture2D<float4> moving_texture : register(t3, space2);
SamplerState moving_sampler : register(s3, space2);
#endif
cbuffer TaauUniforms : register(b0, space3)
{
    // The previous frame's view-projection times the inverse of this frame's, both without the jitter.
    float4x4 reprojection;
    // 1 / width, 1 / height, width, height of the render size, then of the history (the render size here).
    float4 render_metrics;
    float4 output_metrics;
    // x, y: this frame's jitter in render pixels (AMD's convention); z: 1 while the history holds; w unused.
    float4 jitter_history;
    // x: the stored alpha per unit of weight; y: its inverse; z: the dither (1/255); w: the seed.
    float4 history_controls;
#if TAAU_MOVING == 3
    // x: the boxes this frame; yzw unused. Box i: [2 i] its rectangle in UV (min x, min y, max x, max y), [2 i + 1].xy
    // its depth range (nearest, farthest; standard depth).
    float4 box_count;
    float4 boxes[TAAU_BOXES * 2];
    // The tiles' masks: tile t (row-major, TAAU_TILES_X a row over the UV square) in bits 16 (t & 1) of uint t / 2.
    uint4 box_tiles[TAAU_TILES_X * TAAU_TILES_Y / 8];
#endif
};

#define TAAU_HISTORY_MAX 16.0f
#define TAAU_HISTORY_MOVING 2.0f
#define TAAU_MOVING_PIXELS 8.0f
#define TAAU_GAMMA 2.0f
#define TAAU_REJECT 8.0f

#define TAAU_COUNT 5
static const int2 taau_offsets[5] = {
    int2(0, 0), int2(0, -1), int2(-1, 0), int2(1, 0), int2(0, 1)
};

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

// The history by one bilinear tap.
float4 sample_history(float2 uv)
{
    return history_texture.SampleLevel(history_sampler, uv, 0.0f);
}

int2 clamp_texel(int2 texel)
{
    return clamp(texel, int2(0, 0), int2(render_metrics.zw) - 1);
}

float2 texel_uv(int2 texel)
{
    return (float2(clamp_texel(texel)) + 0.5f) * render_metrics.xy;
}

// This frame's render texel in YCoCg.
float3 neighbour(int2 texel)
{
    return rgb_to_ycocg(max(color_texture.SampleLevel(color_sampler, texel_uv(texel), 0.0f).rgb, 0.0f));
}

// The nearest depth (standard depth: 1 is far) of the 2 x 2 render texels whose samples surround the pixel, from
// `corner`, its texel, and (TAAU_MOVING 2) whether the silhouette pass marked any of the four.
void nearest_depth(int2 corner, out float depth, out int2 depth_texel, out bool moving)
{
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
}

#if TAAU_MOVING == 3
// Whether the pixel (its UV) at `depth` lies in one of the moving draws' boxes: inside its rectangle and its depth
// range. Only the boxes its tile's mask names are tested.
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
#if TAAU_MOVING == 3
    moving = in_moving_box(uv, depth);
#endif
    bool history_holds = jitter_history.z > 0.5f &&
        all(previous_uv >= 0.0f) && all(previous_uv <= 1.0f);
    history_holds = history_holds && !moving;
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

// The history (target 0, RGBA8), and the frame's composite (target 1, the frame's format): the same colour with alpha 1,
// so no pass copies the one into the other.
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
