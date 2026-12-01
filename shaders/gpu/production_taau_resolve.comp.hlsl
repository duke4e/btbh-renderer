// DIAGNOSTIC Round 8 (BTBH_GPU_DIAG_UPSCALE=taau_depth, and taau_mv through production_taau_resolve_mv.comp; branch
// diag/phone-upscale-round8; not a release shader): a small temporal upscale of the renderer's own. This is the first
// of its two passes; the FSR 1 RCAS pass sharpens its output as it sharpens FSR 3's. Each output pixel:
// - finds where it was in the previous frame from the nearest depth of the 2 x 2 render texels round it: taau_depth
//   through the previous view-projection (the camera's motion alone: moving bodies are left to the clamp), taau_mv
//   (BTBH_TAAU_MOTION_VECTORS) through FSR 3's motion vector at that texel;
// - samples the history there with Catmull-Rom from 5 bilinear taps;
// - upsamples this frame from the 3 x 3 render texels round the nearest jittered sample, each weighted by a Gaussian
//   of its sample's distance, exp(-2.29 d^2), d in output pixels once the history holds and in render pixels before;
// - clamps the history to the YCoCg box of those 9 texels (their minimum and maximum, narrowed to the mean +- 2
//   standard deviations);
// - blends by weight: the history keeps the weight it accumulated (alpha), capped at 16 (2 at 8 output pixels of
//   motion a frame) and cut where the history fell outside the 9 texels' range; this frame adds its kernel's weight.
// (The clamp's 2 deviations and the cap of 16 were picked on the desktop smoke's still scene: against 1.25 and 8 they
// halve the frame-to-frame shimmer, 0.92 to 0.44 levels, and bring the converged frame nearer the native 4-sample
// one, with the moving box's trail as it was.)
// The 8 x 8 output pixels of a group share their render texels through group-shared memory: at 50 % about one colour
// and one depth fetch a pixel, then the history's 5. No Load (SDL GPU's Metal bindings renumber Loaded textures).
#ifndef BTBH_TAAU_MOTION_VECTORS
#define BTBH_TAAU_MOTION_VECTORS 0
#endif

Texture2D<float4> color_texture : register(t0, space0);
SamplerState color_sampler : register(s0, space0);
Texture2D<float> depth_texture : register(t1, space0);
SamplerState depth_sampler : register(s1, space0);
Texture2D<float4> history_texture : register(t2, space0);
SamplerState history_sampler : register(s2, space0);
#if BTBH_TAAU_MOTION_VECTORS
Texture2D<float4> motion_texture : register(t3, space0);
SamplerState motion_sampler : register(s3, space0);
#endif
[[vk::image_format("rgba16f")]] RWTexture2D<float4> output_texture : register(u0, space1);

cbuffer TaauUniforms : register(b0, space2)
{
    // The previous frame's view-projection times the inverse of this frame's, both without the jitter: this frame's
    // clip space to the previous frame's (taau_depth).
    float4x4 reprojection;
    // 1 / width, 1 / height, width, height of the render size, then of the output.
    float4 render_metrics;
    float4 output_metrics;
    // x, y: this frame's jitter in render pixels (y down; AMD's convention: texel t's sample lies at t + 0.5 - jitter);
    // z: 1 while the history holds; w unused.
    float4 jitter_history;
};

#define TAAU_TILE 8
// Render texels a side of a group's cache: at most 7 s + 5 for s = render / output <= 1.
#define TAAU_CACHE 12
#define TAAU_HISTORY_MAX 16.0f
#define TAAU_HISTORY_MOVING 2.0f
#define TAAU_MOVING_PIXELS 8.0f
#define TAAU_GAMMA 2.0f
#define TAAU_REJECT 8.0f

groupshared float3 cached_color[TAAU_CACHE * TAAU_CACHE];
groupshared float cached_depth[TAAU_CACHE * TAAU_CACHE];
#if BTBH_TAAU_MOTION_VECTORS
groupshared float2 cached_motion[TAAU_CACHE * TAAU_CACHE];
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

// Catmull-Rom at uv from 5 bilinear taps (the 4 x 4 kernel's corners dropped).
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

uint cache_index(int2 local)
{
    return (uint)(local.y * TAAU_CACHE + local.x);
}

[numthreads(TAAU_TILE, TAAU_TILE, 1)]
void main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID, uint thread_index : SV_GroupIndex)
{
    const float2 scale = render_metrics.zw * output_metrics.xy;
    const float2 jitter = jitter_history.xy;
    const int2 render_size = int2(render_metrics.zw);
    const int2 origin = int2(group.xy) * TAAU_TILE;
    // The render texels this group's pixels read: the 3 x 3 round each nearest sample, whatever the jitter.
    const int2 base = int2(floor((float2(origin) + 0.5f) * scale - 0.5f)) - 1;
    const int2 last = int2(floor((float2(origin) + (TAAU_TILE - 0.5f)) * scale + 0.5f)) + 1;
    const int2 extent = min(last - base + 1, int2(TAAU_CACHE, TAAU_CACHE));
    const uint count = (uint)(extent.x * extent.y);
    for (uint index = thread_index; index < count; index += TAAU_TILE * TAAU_TILE)
    {
        const int2 local = int2((int)(index % (uint)extent.x), (int)(index / (uint)extent.x));
        const int2 texel = clamp(base + local, int2(0, 0), render_size - 1);
        const float2 texel_uv = (float2(texel) + 0.5f) * render_metrics.xy;
        cached_color[cache_index(local)] =
            rgb_to_ycocg(max(color_texture.SampleLevel(color_sampler, texel_uv, 0.0f).rgb, 0.0f));
        cached_depth[cache_index(local)] = depth_texture.SampleLevel(depth_sampler, texel_uv, 0.0f);
#if BTBH_TAAU_MOTION_VECTORS
        cached_motion[cache_index(local)] = motion_texture.SampleLevel(motion_sampler, texel_uv, 0.0f).xy;
#endif
    }
    GroupMemoryBarrierWithGroupSync();

    const int2 pixel = origin + int2(thread.xy);
    if (pixel.x >= (int)output_metrics.z || pixel.y >= (int)output_metrics.w)
    {
        return;
    }
    const float2 uv = (float2(pixel) + 0.5f) * output_metrics.xy;
    // This pixel's centre in render pixels, without the jitter.
    const float2 position = (float2(pixel) + 0.5f) * scale;

    // The nearest depth of the 2 x 2 render texels whose samples surround the pixel (standard depth: 1 is far).
    const int2 corner = int2(floor(position + jitter - 0.5f));
    float depth = 2.0f;
    int2 depth_texel = corner;
    [unroll]
    for (int dy = 0; dy < 2; ++dy)
    {
        [unroll]
        for (int dx = 0; dx < 2; ++dx)
        {
            const int2 texel = corner + int2(dx, dy);
            const float texel_depth = cached_depth[cache_index(texel - base)];
            if (texel_depth < depth)
            {
                depth = texel_depth;
                depth_texel = texel;
            }
        }
    }
#if BTBH_TAAU_MOTION_VECTORS
    // (FSR 3's convention: UV units, previous minus current.)
    const float2 previous_uv = uv + cached_motion[cache_index(depth_texel - base)];
#else
    const float4 previous_clip = mul(reprojection, float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f));
    const float2 previous_uv = previous_clip.w > 1e-6f
        ? previous_clip.xy / previous_clip.w * float2(0.5f, -0.5f) + 0.5f
        : float2(-1.0f, -1.0f);
#endif
    const bool history_holds = jitter_history.z > 0.5f &&
        all(previous_uv >= 0.0f) && all(previous_uv <= 1.0f);
    float4 history = float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (history_holds)
    {
        history = sample_history(previous_uv);
    }
    const float speed = length((previous_uv - uv) * output_metrics.zw);
    float accumulated = history_holds
        ? min(max(history.a, 0.0f), lerp(TAAU_HISTORY_MAX, TAAU_HISTORY_MOVING, saturate(speed / TAAU_MOVING_PIXELS)))
        : 0.0f;
    const float3 history_ycocg = rgb_to_ycocg(max(history.rgb, 0.0f));

    // This frame: the 3 x 3 round the nearest jittered sample. The kernel is in render pixels while the history is
    // empty (a smooth first picture) and narrows to output pixels as it fills.
    const float2 kernel = lerp(float2(1.0f, 1.0f), 1.0f / scale, saturate(accumulated * 0.5f));
    const int2 nearest = int2(floor(position + jitter));
    float3 sum = float3(0.0f, 0.0f, 0.0f);
    float weight = 0.0f;
    float3 moment1 = float3(0.0f, 0.0f, 0.0f);
    float3 moment2 = float3(0.0f, 0.0f, 0.0f);
    float3 lowest = float3(1e9f, 1e9f, 1e9f);
    float3 highest = float3(-1e9f, -1e9f, -1e9f);
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            const int2 texel = nearest + int2(x, y);
            const float3 colour = cached_color[cache_index(texel - base)];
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
    }
    const float3 current = sum / weight;
    const float3 mean = moment1 * (1.0f / 9.0f);
    const float3 deviation = sqrt(max(moment2 * (1.0f / 9.0f) - mean * mean, 0.0f));
    const float3 box_low = max(lowest, mean - TAAU_GAMMA * deviation);
    const float3 box_high = min(highest, mean + TAAU_GAMMA * deviation);
    const float3 clamped = clamp(history_ycocg, box_low, box_high);
    // The part of the history outside even the 9 texels' range: a change this frame has no trace of.
    accumulated *= saturate(1.0f - TAAU_REJECT * length(history_ycocg - clamp(history_ycocg, lowest, highest)));
    const float total = accumulated + weight;
    const float alpha = history_holds ? weight / max(total, 1e-6f) : 1.0f;
    const float3 result = lerp(clamped, current, alpha);
    output_texture[pixel] = float4(max(ycocg_to_rgb(result), 0.0f), total);
}
