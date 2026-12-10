Texture2D<float4> scene_texture : register(t0, space2);
SamplerState scene_sampler : register(s0, space2);
Texture2D<float> depth_texture : register(t1, space2);
SamplerState depth_sampler : register(s1, space2);
Texture2D<float4> ambient_texture : register(t2, space2);
SamplerState ambient_sampler : register(s2, space2);
Texture2D<float4> normal_texture : register(t3, space2);
SamplerState normal_sampler : register(s3, space2);
Texture2D<float4> ambient_specular_texture : register(t4, space2);
SamplerState ambient_specular_sampler : register(s4, space2);
// RFC 0021 (since 0.20.0): BTBH_SSR_PASS picks what this source builds. 0 (undefined) is the resolve,
// production_ssao_resolve.frag; 1, 2 and 3 are the half-resolution reflections' trace, temporal filter (since 0.22.0,
// RFC 0021 phase 2, in 0.20.0's denoise's place) and upsample (production_ssr_trace.frag, production_ssr_temporal.frag,
// production_ssr_upsample.frag, for BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION; their passes at the end). The resolve's text
// and compiled bytes are as before.
#ifndef BTBH_SSR_PASS
#define BTBH_SSR_PASS 0
#endif
#if BTBH_SSR_PASS >= 2
// The filter and the upsample read the half-size reflections in the occlusion's slot.
Texture2D<float4> reflection_texture : register(t5, space2);
SamplerState reflection_sampler : register(s5, space2);
#else
Texture2D<float> ssao_texture : register(t5, space2);
SamplerState ssao_sampler : register(s5, space2);
#endif
Texture2D<float4> emission_texture : register(t6, space2);
SamplerState emission_sampler : register(s6, space2);

cbuffer PostUniforms : register(b0, space3)
{
    float2 inverse_resolution;
    float tonemap_white;
    float cas_sharpness;
    float2 focus_point;
    float2 focus_direction;
    float focus_half_width;
    float maximum_radius_pixels;
    float blur_curve;
    float highlight_threshold;
    float highlight_gain;
    uint lut_enabled;
    uint cas_enabled;
    uint tilt_shift_enabled;
    uint ssao_enabled;
    uint tonemap_mode;
    float exposure;
    float contrast;
    float4x4 inverse_view_projection;
    float projection_scale_y;
    float saturation;
    // Screen-space reflections (screen_space_reflection): ssr_options x 1 when the specular target carries the
    // surface's F0 (the cascades' material targets), y 1 when the ambient target's alpha carries its reflectivity,
    // the F0's luminance (BTBHGPUScenePost.flags: production_model.frag.hlsl's with_surface_reflectivity and
    // rc_scene_targets); 0.04 stands in otherwise; view_projection projects the reflected rays; ssr_controls x the intensity (0 off), y the roughest surface that reflects,
    // z the farthest a ray looks and w the thickness a hit may lie behind a surface (render units)
    float2 ssr_options;
    float4x4 view_projection;
    float4 ssr_controls;
    // Ambient occlusion: xy the SSAO's radius and strength (production_ssao.frag.hlsl); with the cascades z the
    // share of the indirect light it occludes, w the share of that direct light keeps
    float4 ao_controls;
    // The reflections' hits (since 0.10.0): x 1 for BTBH_GPU_SCENE_POST_SSR_FACING_HITS (screen_space_reflection);
    // yzw (RFC 0014, since 0.16.0) the view's half of the frame as a plane in UV units (view_own_side), all zero with
    // one view
    float4 ssr_hit_options;
#if BTBH_SSR_PASS == 0 && BTBH_CEL
    // RFC 0036 (since 0.44.0, the _cel twin, decision 19), the resolve's own (BTBHGPUSSAOResolveUniforms): x the cel
    // look's AO steps (0 none), yzw 0.
    float4 ao_resolve;
#endif
#if BTBH_SSR_PASS == 2
    // RFC 0021 phase 2 (since 0.22.0), the temporal filter's own (its block alone is 352 bytes): the view-projection
    // (with FSR 3's jitter, as drawn) of the frame that wrote the history; ssr_history x 1 when the view's history is
    // valid (0: this frame's value alone), y the share of this frame (1/8), z the clamp's width in deviations (1), w
    // that frame's depth range under an orthographic view (the history's plane depths are in it).
    float4x4 previous_view_projection;
    float4 ssr_history;
#endif
};

// RFC 0014 (scene views, since 0.16.0): whether a pixel's or texel's centre (UV units) lies in the view's half of the
// frame, ssr_hit_options.yzw as a plane (all zero with one view: always), for a read of what the passes wrote there.
// They draw each view clipped to its half widened by a quarter of a render pixel (inverse_resolution), so what lies
// within a quarter pixel of the line was drawn by both views, the second last: a read takes only what lies 3/8 of a
// render pixel or more inside the view's own line, which the other view never drew (a quarter, and an eighth for the
// rasterizer's rounding). A sample elsewhere counts for nothing.
bool view_own_side(float2 uv)
{
    return dot(ssr_hit_options.yzw, float3(uv, 1.0f)) >= 0.625f * length(ssr_hit_options.yz * inverse_resolution);
}

// RFC 0014: whether a texel's centre lies where the view drew (its half widened, the band by the line too): the
// occlusion's last resort at a pixel in that band whose four texels all lie within it (depth_aware_upsample).
bool view_drawn_side(float2 uv)
{
    return dot(ssr_hit_options.yzw, float3(uv, 1.0f)) >= 0.0f;
}

// RFC 0014: the same for a filtered read at uv (a bilinear tap reaches a texel each way): on the view's half by
// `margin` texels (texel: one texel in UV units), so that none of its texels lies across the line. Always with one view.
bool view_own_side_by(float2 uv, float2 texel, float margin)
{
    return dot(ssr_hit_options.yzw, float3(uv, 1.0f)) >= margin * length(ssr_hit_options.yz * texel);
}

// RFC 0014 (since 0.16.1): how far a point in clip space lies on the view's half past `margin` render pixels inside its
// edge (view_own_side_by's test, negative before it), times clip.w: linear along a ray, for the reflections' march.
float view_side_in_clip(float4 clip, float margin)
{
    return dot(ssr_hit_options.yzw, float3(0.5f * (clip.w + clip.x), 0.5f * (clip.w - clip.y), clip.w)) -
        margin * length(ssr_hit_options.yz * inverse_resolution) * clip.w;
}

// RFC 0014 (since 0.16.1): the length of the view's plane's normal per render pixel, the divisor that turns the plane
// into render pixels; never below 1e-30, so that a clip normal small enough to flush it to zero divides by no zero.
float view_plane_scale()
{
    return max(length(ssr_hit_options.yz * inverse_resolution), 1.0e-30f);
}

// RFC 0014 (since 0.16.1): how far inside the view's edge (render pixels; the edge is its line widened a quarter pixel
// toward the other view) a bilinear read of a render-size target keeps all four texels clear of what the other view
// drew there. The band both views draw reaches 0.5 inside the edge, and a read's texel centres lie within a pixel of
// it each way: up to |nx| + |ny| nearer the line, n the line's unit normal in render pixels. So 0.5 + |nx| + |ny|:
// exactly 1.5 for an upright or level line (as 0.16.0's 1.5 texels), whatever the square root's rounding; 1.87 at 30
// degrees, 1.91 at 45. (production_ssao_denoise.frag.hlsl's line_margin, for its half-size taps, is the same.) One
// view's zero plane takes 1.5 too, which no test reads.
float line_margin()
{
    const float2 normal = abs(ssr_hit_options.yz * inverse_resolution);
    return min(normal.x, normal.y) > 0.0f ? 0.5f + (normal.x + normal.y) / view_plane_scale() : 1.5f;
}

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float sample_depth_at(int2 pixel)
{
    const float2 uv =
        (float2(pixel) + 0.5f) * inverse_resolution;
    return depth_texture.SampleLevel(depth_sampler, uv, 0.0f);
}

float4 sample_normal_at(int2 pixel)
{
    const float2 uv =
        (float2(pixel) + 0.5f) * inverse_resolution;
    return normal_texture.SampleLevel(normal_sampler, uv, 0.0f);
}

#if BTBH_SSR_PASS == 0
float sample_ssao_at(int2 pixel, float2 resolution)
{
    const float2 uv =
        (float2(pixel) + 0.5f) / resolution;
    return ssao_texture.SampleLevel(ssao_sampler, uv, 0.0f);
}
#endif

float3 world_position(int2 pixel, float depth)
{
    const float2 uv =
        (float2(pixel) + 0.5f) * inverse_resolution;
    const float4 clip_position = float4(
        uv.x * 2.0f - 1.0f,
        1.0f - uv.y * 2.0f,
        depth,
        1.0f
    );
    const float4 homogeneous_world = mul(
        inverse_view_projection,
        clip_position
    );
    return homogeneous_world.xyz / homogeneous_world.w;
}

// From `position` (at `pixel`) toward the camera: the pixel's point on the near plane is the camera to within
// a quarter of a render unit. (A point at depth 0.9999, the old far reference, lay only a hundred units out while
// the near plane was 0.01: past it the direction turned around and reflections went into the ground.)
float3 view_direction(int2 pixel, float3 position)
{
    return normalize(world_position(pixel, 0.0f) - position);
}

float view_depth(int2 pixel, float depth)
{
    const float2 uv =
        (float2(pixel) + 0.5f) * inverse_resolution;
    const float4 clip_position = float4(
        uv.x * 2.0f - 1.0f,
        1.0f - uv.y * 2.0f,
        depth,
        1.0f
    );
    const float4 homogeneous_world = mul(
        inverse_view_projection,
        clip_position
    );
    return abs(1.0f / homogeneous_world.w);
}

#if BTBH_SSR_PASS == 0
int2 representative_full_pixel(
    int2 half_pixel,
    int2 full_resolution,
    out float selected_depth
)
{
    const int2 offsets[4] = {
        int2(0, 0),
        int2(1, 0),
        int2(0, 1),
        int2(1, 1)
    };
    const int2 base_pixel = half_pixel * 2;
    int2 selected_pixel = clamp(
        base_pixel,
        int2(0, 0),
        full_resolution - 1
    );
    selected_depth = sample_depth_at(selected_pixel);
    // RFC 0014: one of the view's own half (the first such when the first pixel lies across the line).
    bool own = view_own_side((float2(selected_pixel) + 0.5f) * inverse_resolution);
    const bool use_maximum =
        ((half_pixel.x + half_pixel.y) & 1) == 0;
    [unroll]
    for (int index = 1; index < 4; ++index)
    {
        const int2 candidate_pixel = clamp(
            base_pixel + offsets[index],
            int2(0, 0),
            full_resolution - 1
        );
        if (!view_own_side((float2(candidate_pixel) + 0.5f) * inverse_resolution))
        {
            continue;
        }
        const float candidate_depth = sample_depth_at(candidate_pixel);
        if (!own ||
            (use_maximum && candidate_depth > selected_depth) ||
            (!use_maximum && candidate_depth < selected_depth))
        {
            selected_pixel = candidate_pixel;
            selected_depth = candidate_depth;
            own = true;
        }
    }
    return selected_pixel;
}

float depth_aware_upsample(float2 uv)
{
    if (ssao_enabled == 0u)
    {
        return 1.0f;
    }
    const int2 full_resolution = int2(
        1.0f / inverse_resolution
    );
    const int2 center_pixel = clamp(
        int2(uv * float2(full_resolution)),
        int2(0, 0),
        full_resolution - 1
    );
    const float center_depth = sample_depth_at(center_pixel);
    if (center_depth >= 0.99999f)
    {
        return 1.0f;
    }
    uint ssao_width;
    uint ssao_height;
    ssao_texture.GetDimensions(ssao_width, ssao_height);
    const float2 ssao_resolution =
        float2(float(ssao_width), float(ssao_height));
    const float3 center_position = world_position(
        center_pixel,
        center_depth
    );
    const float3 center_normal = normalize(
        sample_normal_at(center_pixel).xyz *
            2.0f - 1.0f
    );
    const float3 view = view_direction(center_pixel, center_position);
    const float normal_dot_view =
        max(dot(center_normal, view), 0.0f);
    const float center_view_depth =
        view_depth(center_pixel, center_depth);

    const float2 low_pixel =
        uv * ssao_resolution - 0.5f;
    const int2 base = int2(floor(low_pixel));
    const float2 fraction = frac(low_pixel);
    const int2 coordinates[4] = {
        clamp(base, int2(0, 0), int2(ssao_width, ssao_height) - 1),
        clamp(base + int2(1, 0), int2(0, 0), int2(ssao_width, ssao_height) - 1),
        clamp(base + int2(0, 1), int2(0, 0), int2(ssao_width, ssao_height) - 1),
        clamp(base + int2(1, 1), int2(0, 0), int2(ssao_width, ssao_height) - 1)
    };
    float weights[4] = {
        (1.0f - fraction.x) * (1.0f - fraction.y),
        fraction.x * (1.0f - fraction.y),
        (1.0f - fraction.x) * fraction.y,
        fraction.x * fraction.y
    };
    const float depth_edge_tolerance = 0.05f;
    const float depth_sharpness =
        max(normal_dot_view, 0.05f) / depth_edge_tolerance;
    float result = 0.0f;
    float weight_sum = 0.0f;
    // RFC 0014: a texel of the other view's half counts for nothing, nor one by the line, which both views drew (the
    // second last). A pixel in that band whose four texels all lie within it takes those its view drew: the second
    // view's are its own, and such a pixel of the first view's is the second's to draw over.
    bool own[4];
    bool any_own = false;
    [unroll]
    for (int index = 0; index < 4; ++index)
    {
        own[index] = view_own_side((float2(coordinates[index]) + 0.5f) / ssao_resolution);
        any_own = any_own || own[index];
    }
    if (!any_own)
    {
        [unroll]
        for (int index = 0; index < 4; ++index)
        {
            own[index] = view_drawn_side((float2(coordinates[index]) + 0.5f) / ssao_resolution);
            any_own = any_own || own[index];
        }
    }
    [unroll]
    for (int index = 0; index < 4; ++index)
    {
        if (!own[index])
        {
            continue;
        }
        float sample_depth;
        const int2 sample_pixel = representative_full_pixel(
            coordinates[index],
            full_resolution,
            sample_depth
        );
        const float sample_view_depth =
            view_depth(sample_pixel, sample_depth);
        weights[index] *= exp(
            -abs(sample_view_depth - center_view_depth) *
                depth_sharpness
        );
        result += sample_ssao_at(coordinates[index], ssao_resolution) *
            weights[index];
        weight_sum += weights[index];
    }
    if (!any_own)
    {
        return 1.0f;
    }
    return saturate(result / max(weight_sum, 0.00001f));
}
#endif

// The view depth (render units along the camera's axis) of the scene at `uv` and depth-buffer `depth`.
float view_depth_at(float2 uv, float depth)
{
    const float4 homogeneous_world = mul(
        inverse_view_projection,
        float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f)
    );
    return abs(1.0f / homogeneous_world.w);
}

// A surface's flat normal for its reflection: the shading normal snapped to the ground or to a wall (the city's
// surfaces), slopes kept. The wet bump's steep slopes sent reflected rays into the ground beside them. (The
// depth's derivatives were no stand-in while the near plane was 0.01: positions rebuilt from the depth jittered
// by centimetres a hundred units away, as much as the pixels lie apart; the snap is cheaper anyway.)
float3 flat_surface_normal(float3 normal)
{
    if (abs(normal.y) > 0.5f)
    {
        return float3(0.0f, normal.y > 0.0f ? 1.0f : -1.0f, 0.0f);
    }
    const float across = length(normal.xz);
    if (abs(normal.y) < 0.35f && across > 0.0001f)
    {
        return float3(normal.x / across, 0.0f, normal.z / across);
    }
    return normal;
}

// A rough reflection's blur tap: the scene at uv, or (RFC 0014) the hit's own colour where the tap would read the other
// view's half or the band by the line (within `margin`, line_margin, of the view's edge).
float3 blurred_reflection(float2 uv, float3 centre, float margin)
{
    return view_own_side_by(uv, inverse_resolution, margin)
        ? scene_texture.SampleLevel(scene_sampler, uv, 0.0f).rgb
        : centre;
}

float2 clip_to_uv(float4 clip)
{
    return float2(clip.x / clip.w * 0.5f + 0.5f, 0.5f - clip.y / clip.w * 0.5f);
}

// Screen-space reflections (ssr_controls.x > 0), added after the AO: a glossy surface (wet streets and puddles,
// water, glass; rougher than ssr_controls.y reflects nothing) marches its reflected ray through the depth buffer
// for up to ssr_controls.z render units, in steps that lengthen with the distance, and reflects the opaque
// scene where the ray first passes behind a surface by less than ssr_controls.w. Its Fresnel reflectance times
// ssr_controls.x weighs the reflection (a top-down camera sees wet ground near Fresnel's minimum), at most
// half; rougher surfaces blur and fade it, as do hits near the screen's edges and the march's end. A ray nearly
// straight back toward the camera finds nothing on screen and reflects nothing. The ray leaves along the surface's flat
// normal (`flat_normal`, flat_surface_normal) bent a quarter of the way toward its shading normal, so ripples and
// grain still waver in it. With ssr_hit_options.x (BTBH_GPU_SCENE_POST_SSR_FACING_HITS) a hit must face the ray: one on
// a surface that faces along it marches on, and the hit kept fades as its surface turns edge on and as the ray passes
// farther behind it (hit_confidence).
float3 screen_space_reflection(
    float2 uv,
    float depth,
    float3 position,
    float3 normal,
    float3 flat_normal,
    float3 view
)
{
    const float intensity = ssr_controls.x;
    const float max_roughness = ssr_controls.y;
    if (intensity <= 0.0f || depth >= 0.99999f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float4 specular = ambient_specular_texture.SampleLevel(ambient_specular_sampler, uv, 0.0f);
    const float roughness = saturate(specular.a);
    if (roughness >= max_roughness ||
        emission_texture.SampleLevel(emission_sampler, uv, 0.0f).a > 0.5f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float3 reflecting_normal = normalize(lerp(flat_normal, normal, 0.25f));
    const float3 ray = reflect(-view, reflecting_normal);
    if (dot(ray, view) > 0.9f || dot(ray, flat_normal) < 0.05f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    // Each pixel staggers its first step, so the steps do not band.
    const float dither = frac(
        52.9829189f * frac(dot(uv / inverse_resolution, float2(0.06711056f, 0.00583715f)))
    );
    const float3 origin = position + flat_normal * 0.02f;
    float step_length = 0.12f;
    float previous_t = 0.0f;
    float t = step_length * (0.5f + dither);
    bool hit = false;
    float2 hit_uv = float2(0.0f, 0.0f);
    float hit_confidence = 1.0f;
    bool last_step = false;
    const float margin = line_margin();
    [loop]
    for (uint march = 0u; march < 24u && t < ssr_controls.z && !last_step; ++march)
    {
        float4 clip = mul(view_projection, float4(origin + ray * t, 1.0f));
        if (clip.w <= 0.0001f)
        {
            break;
        }
        float2 sample_uv = clip_to_uv(clip);
        // RFC 0014: a step that would reach the line between two views ends `margin` render pixels inside the view's
        // edge (line_margin: 1.5 for an upright or level line, up to 1.91 on a diagonal; the edge lies a quarter pixel
        // past the line, so 1.25 to 1.66 from it), where its filtered reads of the depth and the normals, and the hit's
        // of the scene, take nothing the other view drew; and it is the march's last: a surface the ray passes behind
        // before the line is hit, however long the step. (0.16.0 stopped the march there as at the screen's edge,
        // losing the hits of a step's length before the line, tens of pixels at 4K.)
        if (!view_own_side_by(sample_uv, inverse_resolution, margin))
        {
            const float inside =
                view_side_in_clip(mul(view_projection, float4(origin + ray * previous_t, 1.0f)), margin);
            const float outside = view_side_in_clip(clip, margin);
            if (!(inside > 0.0f && outside <= 0.0f))
            {
                break;
            }
            t = lerp(previous_t, t, inside / (inside - outside));
            clip = mul(view_projection, float4(origin + ray * t, 1.0f));
            sample_uv = clip_to_uv(clip);
            last_step = true;
        }
        if (any(sample_uv <= 0.0f) || any(sample_uv >= 1.0f))
        {
            break;
        }
        const float scene_depth = depth_texture.SampleLevel(depth_sampler, sample_uv, 0.0f);
        if (clip.z / clip.w > scene_depth && scene_depth < 0.99999f)
        {
            // Behind a surface: halve the last step down to where the ray crossed it. Within the thickness behind
            // the surface there, the ray hit it; farther, it passed behind a nearer object (a pole, a tree) and
            // marches on. (Testing before the halving missed walls: a long step lands far behind them.)
            float low = previous_t;
            float high = t;
            [unroll]
            for (int refine = 0; refine < 5; ++refine)
            {
                const float middle = (low + high) * 0.5f;
                const float4 middle_clip = mul(view_projection, float4(origin + ray * middle, 1.0f));
                const float middle_depth =
                    depth_texture.SampleLevel(depth_sampler, clip_to_uv(middle_clip), 0.0f);
                if (middle_clip.z / middle_clip.w > middle_depth)
                {
                    high = middle;
                }
                else
                {
                    low = middle;
                }
            }
            const float4 crossing_clip = mul(view_projection, float4(origin + ray * high, 1.0f));
            const float2 crossing_uv = clip_to_uv(crossing_clip);
            const float crossing_depth = depth_texture.SampleLevel(depth_sampler, crossing_uv, 0.0f);
            if (crossing_depth < 0.99999f &&
                crossing_clip.w - view_depth_at(crossing_uv, crossing_depth) < ssr_controls.w)
            {
                if (ssr_hit_options.x > 0.5f)
                {
                    // BTBH_GPU_SCENE_POST_SSR_FACING_HITS: a surface the ray can hit faces it. One that faces along
                    // the ray (the top of a kaiju or a jet seen from above, for a ray that climbs from the street)
                    // only hides where the ray passed behind or beneath it: the ray marches on. Surfaces seen edge
                    // on, and hits the ray reached farther behind the surface, fade (hit_confidence).
                    const float3 encoded = normal_texture.SampleLevel(normal_sampler, crossing_uv, 0.0f).xyz *
                        2.0f - 1.0f;
                    const float facing = dot(encoded, encoded) > 0.00001f ? -dot(normalize(encoded), ray) : 1.0f;
                    if (facing <= 0.0f)
                    {
                        previous_t = t;
                        step_length *= 1.18f;
                        t += step_length;
                        continue;
                    }
                    hit_confidence = smoothstep(0.0f, 0.15f, facing) * (1.0f - smoothstep(
                        ssr_controls.w * 0.25f,
                        ssr_controls.w,
                        crossing_clip.w - view_depth_at(crossing_uv, crossing_depth)
                    ));
                }
                hit_uv = crossing_uv;
                t = high;
                hit = true;
                break;
            }
        }
        previous_t = t;
        step_length *= 1.18f;
        t += step_length;
    }
    if (!hit)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float2 edge = min(hit_uv, 1.0f - hit_uv);
    float fade =
        saturate(min(edge.x, edge.y) * 12.0f) *
        (1.0f - smoothstep(0.6f, 1.0f, t / ssr_controls.z)) *
        (1.0f - smoothstep(max_roughness * 0.5f, max_roughness, roughness));
    if (any(ssr_hit_options.yz != 0.0f))
    {
        // RFC 0014: a hit near the line between two views fades within 24 render pixels of the view's edge (23.75 of
        // the line), to nothing at the margin where the march stops (1.5 for an upright or level line), so the
        // reflection ends without a cut: a fixed width at any resolution, three times what Be The Bullet Hell v2's
        // divider covers each side at 4K (8 pixels). (0.16.0 faded it within 1/12 of the frame, as at the screen's
        // edge: 320 pixels at 4K.) One view's plane is zero: none of this runs.
        const float line_pixels = dot(ssr_hit_options.yzw, float3(hit_uv, 1.0f)) / view_plane_scale();
        fade *= saturate((line_pixels - margin) / (24.0f - margin));
    }
    // Rough surfaces blur what they reflect, the more the farther the hit.
    const float blur = min(roughness * t * 0.004f, 0.012f);
    float3 reflected = scene_texture.SampleLevel(scene_sampler, hit_uv, 0.0f).rgb;
    if (blur > 0.0005f)
    {
        const float3 centre_reflection = reflected;
        reflected = (
            centre_reflection * 2.0f +
            blurred_reflection(hit_uv + float2(blur, 0.0f), centre_reflection, margin) +
            blurred_reflection(hit_uv - float2(blur, 0.0f), centre_reflection, margin) +
            blurred_reflection(hit_uv + float2(0.0f, blur), centre_reflection, margin) +
            blurred_reflection(hit_uv - float2(0.0f, blur), centre_reflection, margin)
        ) / 6.0f;
    }
    float3 f0 = float3(0.04f, 0.04f, 0.04f);
    if (ssr_options.x > 0.5f)
    {
        f0 = specular.rgb;
    }
    else if (ssr_options.y > 0.5f)
    {
        f0 = ambient_texture.SampleLevel(ambient_sampler, uv, 0.0f).aaa;
    }
    const float3 fresnel = f0 + (1.0f - f0) * pow(1.0f - saturate(dot(reflecting_normal, view)), 5.0f);
    if (ssr_hit_options.x > 0.5f)
    {
        return reflected * min(fresnel * intensity, 0.5f) * (fade * hit_confidence);
    }
    return reflected * min(fresnel * intensity, 0.5f) * fade;
}

float specular_occlusion(
    float normal_dot_view,
    float occlusion,
    float roughness
)
{
    return saturate(
        pow(
            normal_dot_view + occlusion,
            exp2(-16.0f * roughness - 1.0f)
        ) -
        1.0f +
        occlusion
    );
}

#if BTBH_SSR_PASS == 0
float4 main(FragmentInput input) : SV_Target0
{
    const float2 uv = input.texture_coordinate;
    const float3 scene = scene_texture.Sample(scene_sampler, uv).rgb;
    const int2 full_resolution = int2(
        1.0f / inverse_resolution
    );
    const int2 center_pixel = clamp(
        int2(input.position.xy),
        int2(0, 0),
        full_resolution - 1
    );
    const float center_depth = sample_depth_at(center_pixel);
    const float4 encoded_normal = sample_normal_at(center_pixel);
    const float3 normal = normalize(
        encoded_normal.xyz * 2.0f - 1.0f
    );
    const float3 center_position =
        world_position(center_pixel, center_depth);
    const float3 view =
        view_direction(center_pixel, center_position);
    const float normal_dot_view =
        max(dot(normal, view), 0.0f);
    const float material_occlusion =
        saturate(encoded_normal.w);
#if BTBH_SSR_PASS == 0 && BTBH_CEL
    // RFC 0036 (the _cel twin): the cel look's AO steps, the occlusion at the nearest of n levels 1/n .. 1, the
    // darkest floored at 1/n (1: none, every occlusion reads 1; src/gpu/btbh_gpu_cel.h's btbh_cel_steps).
    float ambient_occlusion =
        depth_aware_upsample(uv);
    [branch] if (ao_resolve.x != 0.0f)
    {
        const float steps = ao_resolve.x;
        const float clamped = saturate(ambient_occlusion);
        ambient_occlusion = steps < 1.5f
            ? 1.0f
            : (clamped > 0.0f ? max(floor(clamped * steps + 0.5f), 1.0f) / steps : 0.0f);
    }
#else
    const float ambient_occlusion =
        depth_aware_upsample(uv);
#endif
    const float3 flat_normal = flat_surface_normal(normal);
    const float3 reflection =
        screen_space_reflection(uv, center_depth, center_position, normal, flat_normal, view);
    if (ssao_enabled == 0u)
    {
        // Reflections without ambient occlusion.
        return float4(scene + reflection, 1.0f);
    }
    if (ssao_enabled == 2u)
    {
        const float rc_contact_ao_strength = saturate(ao_controls.z);
        /* The contact AO is the ambient light's shadow: direct light (the sun's, the spot's) keeps only this
           share of it. The scene shader writes its light's directness to the emission target's alpha, times
           rc_directness_scale (btbh_rc_directness_scale there; unlit materials write 1). */
        const float rc_contact_ao_direct_share = saturate(ao_controls.w);
        static const float rc_directness_scale = 0.45f;
        const float4 emission_material = emission_texture.Sample(
            emission_sampler,
            uv
        );
        const float3 emission = emission_material.rgb;
        const float directness = saturate(emission_material.a / rc_directness_scale);
        const float3 preserved_emission = min(emission, scene);
        const float3 occludable_lighting = max(
            scene - emission,
            0.0f
        );
        const float contact_visibility = lerp(
            1.0f,
            ambient_occlusion,
            rc_contact_ao_strength * lerp(1.0f, rc_contact_ao_direct_share, directness)
        );
        return float4(
            preserved_emission + occludable_lighting * contact_visibility + reflection,
            1.0f
        );
    }
    const float4 ambient_diffuse_sample =
        ambient_texture.Sample(ambient_sampler, uv);
    const float4 ambient_specular_sample =
        ambient_specular_texture.Sample(
            ambient_specular_sampler,
            uv
        );
    const float3 ambient_diffuse =
        ambient_diffuse_sample.rgb;
    const float3 ambient_specular =
        ambient_specular_sample.rgb;
    const float roughness =
        saturate(ambient_specular_sample.w);
    const float original_specular_occlusion =
        specular_occlusion(
            normal_dot_view,
            material_occlusion,
            roughness
        );
    const float resolved_specular_occlusion =
        specular_occlusion(
            normal_dot_view,
            material_occlusion * ambient_occlusion,
            roughness
        );
    const float specular_ratio =
        original_specular_occlusion > 0.00001f
            ? resolved_specular_occlusion /
                original_specular_occlusion
            : 0.0f;
    const float3 resolved =
        scene -
        ambient_diffuse -
        ambient_specular +
        ambient_diffuse * ambient_occlusion +
        ambient_specular * specular_ratio;
    return float4(resolved + reflection, 1.0f);
}
#else
// ---- RFC 0021 (since 0.20.0): the reflections traced at half the render size ----
// BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION's three passes, each drawn for one view or clipped to each view's half
// (RFC 0014) with that view's block:
// - the trace (BTBH_SSR_PASS 1) into a target of ceil(W / 2) x ceil(H / 2): one ray for each 2 x 2 block of render
//   pixels, from the first of its pixels that reflects; and (since 0.22.0) every block's class into the class target
//   beside it (RGBA16F: xyz the class itself, snapped, so that its readers decode nothing);
// - the temporal filter (2, since 0.22.0, RFC 0021 phase 2, in 0.20.0's denoise's place) into one of two history
//   targets of that size, by turns: each traced texel evened out over its neighbours and blended with the history the
//   other target holds from the frame before, reprojected on the block's plane and clamped to its neighbours;
// - the upsample (3) at the render size, drawn over the opaque scene (target + rgb, its alpha kept): each pixel that
//   reflects takes what the four texels round it hold, with its own gate, Fresnel and roughness fade.
// Texel t's block is render pixels 2t and 2t + 1 each way; its centre, the block's shared corner, lies at
// (2t + 1) * inverse_resolution in UV (ssr_block_centre). A block has a class, its flat normal (ssr_block_class: the
// average of its pixels' normals, snapped), and a plane: the class's plane through the traced pixel. A texel holds in rgb
// what its ray saw, times the ray's own fades; in a, minus the linear depth (ssr_linear_depth) at which the camera's ray
// through the block's centre meets that plane, or 1 (the targets' clear) where the block traced nothing: a texel was
// traced where a is a finite negative (ssr_traced, a test of its bits, so that a NaN or an infinity reads as untraced
// whatever a backend's fast math assumes). The filter and the upsample read the targets through a point sampler
// at texel centres (no neighbour mixes in). (Which view drew a texel is a matter of the half-size target's own UV,
// (t + 0.5) / its size, which the clipped draw rasterized: view_own_side takes that.)

// The block's centre (its shared corner) in UV: texel `texel` of the half-size targets.
float2 ssr_block_centre(int2 texel)
{
    return (2.0f * float2(texel) + 1.0f) * inverse_resolution;
}

// Whether a texel's a marks a traced block: a finite negative, its bits 0x80000001 (the least negative) to 0xff7fffff
// (-FLT_MAX). An integer test, not a float compare, so that no fast math folds a NaN's or an infinity's test (Metal's
// may: !(a < 0) became a >= 0); the clear (1), 0, any positive value and every NaN or infinity read as untraced.
bool ssr_traced(float a)
{
    return asuint(a) - 0x80000001u < 0x7f7fffffu;
}

// Whether the view-projection is orthographic: its inverse's last row (0, 0, 0, 1), w the same everywhere.
bool ssr_orthographic()
{
    const float4 last = inverse_view_projection[3];
    return abs(last.x) + abs(last.y) + abs(last.z) <= 1.0e-6f * abs(last.w);
}

// Under an orthographic view, the world length of a unit of depth-buffer value (its depth range).
float ssr_depth_range()
{
    return length(float3(inverse_view_projection[0].z, inverse_view_projection[1].z, inverse_view_projection[2].z));
}

// The depth the passes weigh by: the view depth under a perspective (view_depth's, 1 / |w|); under an orthographic view,
// where w is 1 everywhere, the distance from the near plane (the depth-buffer value times the depth range).
float ssr_linear_depth(int2 pixel, float depth)
{
    return ssr_orthographic() ? depth * ssr_depth_range() : view_depth(pixel, depth);
}

// A block's class: the flat normal (flat_surface_normal) of the normal target read bilinearly at its centre, the average
// of its four pixels' normals, which evens out what a normal map, ripples, puddles' bumps or ice plates tilt pixel by
// pixel (the target's length carries the HBAO's part, so it is normalized first). The read doesn't look at the line
// between views or at a target view's rect: a block across either averages in the other view's or the cleared outside's
// normals, as one at the background's edge does the background's (Known). Keeping it to the view's half (the review's
// finding 5) cost the passes 6 % at 4K High in frames of one view too, though none of their pixels took it.
float3 ssr_block_class(int2 texel)
{
    const float3 encoded = normal_texture.SampleLevel(normal_sampler, ssr_block_centre(texel), 0.0f).xyz * 2.0f - 1.0f;
    return flat_surface_normal(dot(encoded, encoded) > 1.0e-8f ? normalize(encoded) : float3(0.0f, 0.0f, 1.0f));
}

// RFC 0021 phase 2 (since 0.22.0): a block's class in the class target, which the trace writes and the filter and the
// upsample read (one texel a block, in place of a bilinear read of the render-size normal target, its normalize and its
// snap): the snapped class itself in xyz of an RGBA16F texel (the ground's and a ceiling's exactly, a wall's heading
// within the half floats' step, 5e-4 radians), w 0. The clear, (0, 0, 1, 0), is a wall's, as a cleared normal reads. (An
// octahedral map in two half floats cost the upsample its four decodes: 0.01 ms more at 4K High, 0.06 at native 4K.)

// Whether two blocks' classes may share their rays. By how far their flat normals' heights lie apart, so that the
// ground (and anything level: roofs, sills, the ice), a wall and a ceiling keep apart where they meet, where their planes'
// depths agree (1 within 0.3, 0 from 0.6 on); and two walls by their headings, loosely, so that they part at a crease
// (where their planes meet too: a building's corner) and what a normal map turns a block's average by doesn't part two
// blocks (1 within 60 degrees, 0 from 75: 45 and 60 parted more of the frame bench's walls of random normals, leaving
// holes). A pixel's own heading against its block's can trip it on a strong normal map; and a block straddling a
// corner averages to a heading between the faces, which matches both (Known).
float ssr_class_weight(float3 a, float3 b)
{
    const float level = saturate((0.6f - abs(a.y - b.y)) / 0.3f);
    // (Walls: flat_surface_normal snapped them level, y 0 and xz a unit heading.)
    return abs(a.y) < 0.35f && abs(b.y) < 0.35f ? level * saturate((dot(a.xz, b.xz) - 0.26f) / 0.24f) : level;
}

// The plane through `position` with normal `plane_normal` as the screen sees it, so that its linear depth
// (ssr_linear_depth) at NDC (x, y) is ssr_plane_depth's of x * plane.x + y * plane.y + plane.z. False (plane 0) where the
// camera's rays run along the plane, seen edge on.
bool ssr_screen_plane(float3 position, float3 plane_normal, out float3 plane)
{
    // In clip space the plane is q . (x, y, d, 1) = 0 for the depth-buffer value d at NDC (x, y), so d is affine in x
    // and y. Under a perspective 1 / view depth is the last row of inverse_view_projection times (x, y, d, 1), affine
    // with it; under an orthographic view the linear depth is d times the depth range.
    const float4 q = mul(float4(plane_normal, -dot(plane_normal, position)), inverse_view_projection);
    plane = float3(0.0f, 0.0f, 0.0f);
    if (abs(q.z) <= 1.0e-6f * (abs(q.x) + abs(q.y) + abs(q.w)))
    {
        return false;
    }
    if (ssr_orthographic())
    {
        plane = -float3(q.x, q.y, q.w) * (ssr_depth_range() / q.z);
        return true;
    }
    const float4 last = inverse_view_projection[3];
    const float scale = last.z / q.z;
    plane = float3(last.x - q.x * scale, last.y - q.y * scale, last.w - q.w * scale);
    return true;
}

// The linear depth of `plane` (ssr_screen_plane) where the camera's ray through `uv` meets it.
float ssr_plane_depth(float3 plane, float2 uv)
{
    const float value = dot(plane, float3(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 1.0f));
    return ssr_orthographic() ? value : 1.0f / max(abs(value), 1.0e-20f);
}

#if BTBH_SSR_PASS == 1
// What the surface at `uv` (a pixel's centre) sees along `ray`: screen_space_reflection's march, hit test, facing hits,
// blur and the ray's fades (the screen's edge, the march's end, the line between two views, the facing hit's
// confidence), without the pixel's Fresnel, intensity and roughness fade, which the upsample applies at each pixel.
// (A copy of the march: sharing it with screen_space_reflection changed the resolve's compiled bytes. Since 0.22.0 the
// copy steps in clip space: the ray's clip position is linear in t, a multiply-add a step instead of a matrix product,
// the same points to rounding; the resolve's own march is as before.)
float3 ssr_trace_ray(float2 uv, float3 position, float3 flat_normal, float3 ray, float roughness)
{
    // Each pixel staggers its first step, so the steps do not band (the traced pixel's own, as at full resolution).
    const float dither = frac(
        52.9829189f * frac(dot(uv / inverse_resolution, float2(0.06711056f, 0.00583715f)))
    );
    const float3 origin = position + flat_normal * 0.02f;
    float step_length = 0.12f;
    float previous_t = 0.0f;
    float t = step_length * (0.5f + dither);
    bool hit = false;
    float2 hit_uv = float2(0.0f, 0.0f);
    float hit_confidence = 1.0f;
    bool last_step = false;
    const float margin = line_margin();
    const float4 clip_origin = mul(view_projection, float4(origin, 1.0f));
    const float4 clip_ray = mul(view_projection, float4(ray, 0.0f));
    [loop]
    for (uint march = 0u; march < 24u && t < ssr_controls.z && !last_step; ++march)
    {
        float4 clip = clip_origin + clip_ray * t;
        if (clip.w <= 0.0001f)
        {
            break;
        }
        float2 sample_uv = clip_to_uv(clip);
        // (RFC 0014: a step that would reach the line between two views ends `margin` render pixels inside the view's
        // edge and is the march's last, as at full resolution.)
        if (!view_own_side_by(sample_uv, inverse_resolution, margin))
        {
            const float inside = view_side_in_clip(clip_origin + clip_ray * previous_t, margin);
            const float outside = view_side_in_clip(clip, margin);
            if (!(inside > 0.0f && outside <= 0.0f))
            {
                break;
            }
            t = lerp(previous_t, t, inside / (inside - outside));
            clip = clip_origin + clip_ray * t;
            sample_uv = clip_to_uv(clip);
            last_step = true;
        }
        if (any(sample_uv <= 0.0f) || any(sample_uv >= 1.0f))
        {
            break;
        }
        const float scene_depth = depth_texture.SampleLevel(depth_sampler, sample_uv, 0.0f);
        if (clip.z / clip.w > scene_depth && scene_depth < 0.99999f)
        {
            float low = previous_t;
            float high = t;
            [unroll]
            for (int refine = 0; refine < 5; ++refine)
            {
                const float middle = (low + high) * 0.5f;
                const float4 middle_clip = clip_origin + clip_ray * middle;
                const float middle_depth =
                    depth_texture.SampleLevel(depth_sampler, clip_to_uv(middle_clip), 0.0f);
                if (middle_clip.z / middle_clip.w > middle_depth)
                {
                    high = middle;
                }
                else
                {
                    low = middle;
                }
            }
            const float4 crossing_clip = clip_origin + clip_ray * high;
            const float2 crossing_uv = clip_to_uv(crossing_clip);
            const float crossing_depth = depth_texture.SampleLevel(depth_sampler, crossing_uv, 0.0f);
            if (crossing_depth < 0.99999f &&
                crossing_clip.w - view_depth_at(crossing_uv, crossing_depth) < ssr_controls.w)
            {
                if (ssr_hit_options.x > 0.5f)
                {
                    const float3 encoded = normal_texture.SampleLevel(normal_sampler, crossing_uv, 0.0f).xyz *
                        2.0f - 1.0f;
                    const float facing = dot(encoded, encoded) > 0.00001f ? -dot(normalize(encoded), ray) : 1.0f;
                    if (facing <= 0.0f)
                    {
                        previous_t = t;
                        step_length *= 1.18f;
                        t += step_length;
                        continue;
                    }
                    hit_confidence = smoothstep(0.0f, 0.15f, facing) * (1.0f - smoothstep(
                        ssr_controls.w * 0.25f,
                        ssr_controls.w,
                        crossing_clip.w - view_depth_at(crossing_uv, crossing_depth)
                    ));
                }
                hit_uv = crossing_uv;
                t = high;
                hit = true;
                break;
            }
        }
        previous_t = t;
        step_length *= 1.18f;
        t += step_length;
    }
    if (!hit)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    const float2 edge = min(hit_uv, 1.0f - hit_uv);
    float fade =
        saturate(min(edge.x, edge.y) * 12.0f) *
        (1.0f - smoothstep(0.6f, 1.0f, t / ssr_controls.z));
    if (any(ssr_hit_options.yz != 0.0f))
    {
        // (RFC 0014: the fade by the line between two views, 24 render pixels of the view's edge, as at full
        // resolution.)
        const float line_pixels = dot(ssr_hit_options.yzw, float3(hit_uv, 1.0f)) / view_plane_scale();
        fade *= saturate((line_pixels - margin) / (24.0f - margin));
    }
    // Rough surfaces blur what they reflect, the more the farther the hit (at the traced pixel's roughness).
    const float blur = min(roughness * t * 0.004f, 0.012f);
    float3 reflected = scene_texture.SampleLevel(scene_sampler, hit_uv, 0.0f).rgb;
    if (blur > 0.0005f)
    {
        const float3 centre_reflection = reflected;
        reflected = (
            centre_reflection * 2.0f +
            blurred_reflection(hit_uv + float2(blur, 0.0f), centre_reflection, margin) +
            blurred_reflection(hit_uv - float2(blur, 0.0f), centre_reflection, margin) +
            blurred_reflection(hit_uv + float2(0.0f, blur), centre_reflection, margin) +
            blurred_reflection(hit_uv - float2(0.0f, blur), centre_reflection, margin)
        ) / 6.0f;
    }
    return reflected * (ssr_hit_options.x > 0.5f ? fade * hit_confidence : fade);
}

// One texel: its block's ray. The block's four depths, roughnesses and unlit marks come in three gathers at its centre;
// the first of its pixels, in the order top left, bottom right, top right, bottom left (the same every frame), that
// passes today's gate (not the background, smoother than ssr_controls.y, not unlit, on the view's own half, a ray that
// neither turns straight back to the camera nor grazes its surface) is traced from its own position, normal and dither:
// the first of the block's class (ssr_class_weight at least a half: where a block straddles a wall's foot, the ray the
// street's pixels take is the street's), else the first whose class it matches at all. A block where none passes
// traces nothing. Every block writes its class to the class target (since 0.22.0), traced or not.
struct SSRTraceOutput
{
    float4 reflection : SV_Target0;
    float4 block_class : SV_Target1;
};

SSRTraceOutput main(FragmentInput input)
{
    // (Rounded: 1 / inverse_resolution may fall a hair short of the width.)
    const int2 full_resolution = int2(1.0f / inverse_resolution + 0.5f);
    const int2 base = int2(input.position.xy) * 2;
    const float2 centre = float2(base + 1) * inverse_resolution;
    // (A gather's order: w the top-left texel, z the top-right, x the bottom-left, y the bottom-right. Past the frame's
    // last row or column the sampler clamps to it, as the pixels below are clamped.)
    const float4 gathered_depth = depth_texture.GatherRed(depth_sampler, centre);
    const float4 gathered_roughness = ambient_specular_texture.GatherAlpha(ambient_specular_sampler, centre);
    const float4 gathered_unlit = emission_texture.GatherAlpha(emission_sampler, centre);
    const int2 offsets[4] = { int2(0, 0), int2(1, 1), int2(1, 0), int2(0, 1) };
    const float depths[4] = { gathered_depth.w, gathered_depth.y, gathered_depth.z, gathered_depth.x };
    const float roughnesses[4] = {
        gathered_roughness.w, gathered_roughness.y, gathered_roughness.z, gathered_roughness.x
    };
    const float unlit[4] = { gathered_unlit.w, gathered_unlit.y, gathered_unlit.z, gathered_unlit.x };
    const float3 block_class = ssr_block_class(int2(input.position.xy));
    SSRTraceOutput output;
    output.block_class = float4(block_class, 0.0f);
    output.reflection = float4(0.0f, 0.0f, 0.0f, 1.0f);
    // 0: none yet; 1: a pixel whose class the block's half matches (ssr_class_weight between 0 and a half); 2: one of
    // its class (a half or more: the search's end). A pixel of another class (0) isn't traced: the filter and the
    // upsample take a texel as the block's class, which such a pixel can't use, and only another surface could.
    int found = 0;
    int2 traced_pixel = int2(0, 0);
    float traced_depth = 1.0f;
    float traced_roughness = 1.0f;
    float3 traced_position = float3(0.0f, 0.0f, 0.0f);
    float3 traced_flat_normal = float3(0.0f, 1.0f, 0.0f);
    float3 traced_ray = float3(0.0f, 1.0f, 0.0f);
    [unroll]
    for (int index = 0; index < 4; ++index)
    {
        const int2 pixel = min(base + offsets[index], full_resolution - 1);
        const float2 uv = (float2(pixel) + 0.5f) * inverse_resolution;
        const float roughness = saturate(roughnesses[index]);
        if (found == 2 || ssr_controls.x <= 0.0f || depths[index] >= 0.99999f || roughness >= ssr_controls.y ||
            unlit[index] > 0.5f || !view_own_side(uv))
        {
            continue;
        }
        const float3 normal = normalize(sample_normal_at(pixel).xyz * 2.0f - 1.0f);
        const float3 flat_normal = flat_surface_normal(normal);
        const float3 position = world_position(pixel, depths[index]);
        const float3 view = view_direction(pixel, position);
        const float3 reflecting_normal = normalize(lerp(flat_normal, normal, 0.25f));
        const float3 ray = reflect(-view, reflecting_normal);
        const float class_weight = ssr_class_weight(flat_normal, block_class);
        const int rank = class_weight >= 0.5f ? 2 : (class_weight > 0.0f ? 1 : 0);
        if (dot(ray, view) > 0.9f || dot(ray, flat_normal) < 0.05f || rank <= found)
        {
            continue;
        }
        found = rank;
        traced_pixel = pixel;
        traced_depth = depths[index];
        traced_roughness = roughness;
        traced_position = position;
        traced_flat_normal = flat_normal;
        traced_ray = ray;
    }
    if (found == 0)
    {
        return output;
    }
    // The block's plane at its centre (where the traced surface is seen edge on, its own linear depth stands in), kept
    // within the half floats' range (above 0, so that it marks a traced texel, and below 65504, near a plane's horizon;
    // a glossy surface farther than 6e4 render units then matches no texel and takes no reflection: Known).
    float3 plane;
    const float centre_depth = clamp(
        ssr_screen_plane(traced_position, block_class, plane)
            ? ssr_plane_depth(plane, centre)
            : ssr_linear_depth(traced_pixel, traced_depth),
        1.0e-4f,
        6.0e4f
    );
    const float3 radiance = ssr_trace_ray(
        (float2(traced_pixel) + 0.5f) * inverse_resolution,
        traced_position,
        traced_flat_normal,
        traced_ray,
        traced_roughness
    );
    output.reflection = float4(radiance, -centre_depth);
    return output;
}
#endif

#if BTBH_SSR_PASS == 2
// RFC 0021 phase 2 (since 0.22.0): the temporal filter, in 0.20.0's denoise's place. Its slots: the trace's target in 5
// (reflection_texture), the history (the other history target, the frame before's output) in 0 and the class target in
// 3, each through the point sampler (so in this pass scene_texture is the history and normal_texture the classes).
#define ssr_history_texture scene_texture
#define ssr_history_sampler scene_sampler
#define ssr_class_texture normal_texture
#define ssr_class_sampler normal_sampler

// A texel's class from the class target.
float3 ssr_texel_class(int2 texel, float2 inverse_size)
{
    return ssr_class_texture.SampleLevel(ssr_class_sampler, (float2(texel) + 0.5f) * inverse_size, 0.0f).xyz;
}

float3 ssr_to_ycocg(float3 c)
{
    return float3(
        dot(c, float3(0.25f, 0.5f, 0.25f)), dot(c, float3(0.5f, 0.0f, -0.5f)), dot(c, float3(-0.25f, 0.5f, -0.25f)));
}

float3 ssr_from_ycocg(float3 c)
{
    return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}

// Whether a colour holds no NaN or infinity, tested on its bits (no fast math folds an integer test).
bool ssr_finite(float3 c)
{
    return all((asuint(c) & 0x7f800000u) != 0x7f800000u);
}

// One traced texel. This frame's value: the 3 x 3 texels round it under a tent (1, 1/2, 1/4), each weighted by how near
// its depth lies to the texel's (saturate(1 - |difference| / (2 % of the depth + 0.02))), by their blocks' classes
// (ssr_class_weight) and by 1 / (1 + its luma), so that one ray's bright hit doesn't spread over its neighbours at full
// strength; skipping texels that traced nothing or hold a colour that isn't finite (a hit on an infinite or NaN colour
// in the scene: such a tap would spoil the sum), lie past the frame's edge, or (RFC 0014) lie on the other view's half
// or in the band by the line. The same taps' weighted mean and deviation in YCoCg (without the luma weight) bound the
// history. With a valid history (ssr_history.x), the block's centre at its plane depth is unprojected with this frame's
// inverse view-projection and projected with the previous frame's (both as drawn, FSR 3's jitter in them); the
// history's four texels round that point weigh bilinearly where they traced, lie on the view's own half and hold a
// plane depth within 3 % plus 0.05 of the point's depth then; their mean, clamped to the mean plus or minus
// ssr_history.z deviations, takes 1 - ssr_history.y of the result, less where only part of the four count (none: this
// frame's value alone). a is this frame's plane depth; a texel that traced nothing writes the clear (it keeps no
// history).
float4 main(FragmentInput input) : SV_Target0
{
    uint width;
    uint height;
    reflection_texture.GetDimensions(width, height);
    const int2 size = int2(width, height);
    const float2 inverse_size = 1.0f / float2(size);
    const int2 texel = clamp(int2(input.position.xy), int2(0, 0), size - 1);
    const float4 centre = reflection_texture.SampleLevel(reflection_sampler, (float2(texel) + 0.5f) * inverse_size, 0.0f);
    if (!ssr_traced(centre.a))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    const float centre_depth = -centre.a;
    const float tolerance = 0.02f * centre_depth + 0.02f;
    const float3 centre_class = ssr_texel_class(texel, inverse_size);
    float3 sum = float3(0.0f, 0.0f, 0.0f);
    float weight_sum = 0.0f;
    float3 first_moment = float3(0.0f, 0.0f, 0.0f);
    float3 second_moment = float3(0.0f, 0.0f, 0.0f);
    float moment_weight = 0.0f;
    [unroll]
    for (int index = 0; index < 9; ++index)
    {
        const int2 offset = int2(index % 3, index / 3) - 1;
        const int2 at = texel + offset;
        if (any(at < int2(0, 0)) || any(at >= size))
        {
            continue;
        }
        const float2 at_uv = (float2(at) + 0.5f) * inverse_size;
        if (!view_own_side(at_uv))
        {
            continue;
        }
        const float4 tap = index == 4 ? centre : reflection_texture.SampleLevel(reflection_sampler, at_uv, 0.0f);
        if (!ssr_traced(tap.a) || !ssr_finite(tap.rgb))
        {
            continue;
        }
        const float tent = (offset.x == 0 ? 1.0f : 0.5f) * (offset.y == 0 ? 1.0f : 0.5f);
        const float class_weight =
            index == 4 ? 1.0f : ssr_class_weight(ssr_texel_class(at, inverse_size), centre_class);
        const float weight = tent * saturate(1.0f - abs(-tap.a - centre_depth) / tolerance) * class_weight;
        const float luma_weight = weight / (1.0f + dot(tap.rgb, float3(0.2126f, 0.7152f, 0.0722f)));
        sum += tap.rgb * luma_weight;
        weight_sum += luma_weight;
        const float3 ycocg = ssr_to_ycocg(tap.rgb);
        first_moment += ycocg * weight;
        second_moment += ycocg * ycocg * weight;
        moment_weight += weight;
    }
    const float3 value =
        weight_sum > 0.0f ? sum / weight_sum : ssr_finite(centre.rgb) ? centre.rgb : float3(0.0f, 0.0f, 0.0f);
    float3 result = value;
    if (ssr_history.x > 0.5f && moment_weight > 0.0f)
    {
        // The block's centre on its plane, in the world, then where the previous frame drew it.
        const float2 uv = ssr_block_centre(texel);
        const float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
        float device_depth;
        if (ssr_orthographic())
        {
            device_depth = centre_depth / ssr_depth_range();
        }
        else
        {
            // (1 / the view depth is the inverse's last row times (x, y, d, 1), of one sign over the frustum.)
            const float4 last = inverse_view_projection[3];
            const float sign_w = dot(last, float4(ndc, 0.5f, 1.0f)) < 0.0f ? -1.0f : 1.0f;
            device_depth = (sign_w / centre_depth - last.x * ndc.x - last.y * ndc.y - last.w) / last.z;
        }
        const float4 world = mul(inverse_view_projection, float4(ndc, device_depth, 1.0f));
        const float4 previous_clip = mul(previous_view_projection, float4(world.xyz / world.w, 1.0f));
        if (previous_clip.w > 0.0001f)
        {
            const float2 previous_uv = clip_to_uv(previous_clip);
            // (Under an orthographic view, in the depth range the history's plane depths were taken in.)
            const float previous_depth = ssr_orthographic()
                ? previous_clip.z / previous_clip.w * ssr_history.w
                : previous_clip.w;
            // (In texels: texel t's centre lies at render pixel 2t + 1.)
            const float2 at = previous_uv / (2.0f * inverse_resolution) - 0.5f;
            const int2 base = int2(floor(at));
            const float2 f = at - float2(base);
            const float history_tolerance = 0.03f * previous_depth + 0.05f;
            float3 history = float3(0.0f, 0.0f, 0.0f);
            float history_weight = 0.0f;
            [unroll]
            for (int tap_index = 0; tap_index < 4; ++tap_index)
            {
                const int2 h = base + int2(tap_index & 1, tap_index >> 1);
                if (any(h < int2(0, 0)) || any(h >= size))
                {
                    continue;
                }
                const float2 h_uv = (float2(h) + 0.5f) * inverse_size;
                if (!view_own_side(h_uv))
                {
                    continue;
                }
                const float4 earlier = ssr_history_texture.SampleLevel(ssr_history_sampler, h_uv, 0.0f);
                // (A history texel counts only where its colour is finite too: no NaN or infinity carries over,
                // whatever a backend's fast math assumes.)
                if (!ssr_traced(earlier.a) || !ssr_finite(earlier.rgb) ||
                    abs(-earlier.a - previous_depth) > history_tolerance)
                {
                    continue;
                }
                const float bilinear =
                    ((tap_index & 1) != 0 ? f.x : 1.0f - f.x) * ((tap_index >> 1) != 0 ? f.y : 1.0f - f.y);
                history += earlier.rgb * bilinear;
                history_weight += bilinear;
            }
            if (history_weight > 0.05f)
            {
                const float3 mean = first_moment / moment_weight;
                const float3 deviation = sqrt(max(second_moment / moment_weight - mean * mean, 0.0f));
                const float3 clamped = clamp(
                    ssr_to_ycocg(history / history_weight),
                    mean - ssr_history.z * deviation,
                    mean + ssr_history.z * deviation
                );
                const float share = 1.0f - (1.0f - saturate(ssr_history.y)) * saturate(history_weight);
                result = lerp(ssr_from_ycocg(clamped), value, share);
            }
        }
    }
    return float4(max(result, 0.0f), centre.a);
}
#endif

#if BTBH_SSR_PASS == 3
// (Since 0.22.0 the class target stands in slot 0, through the point sampler: this pass doesn't read the scene, which it
// draws over.)
#define ssr_class_texture scene_texture
#define ssr_class_sampler scene_sampler

// One render pixel, drawn over the scene (target + rgb). The four texels round it first: where none traced a ray, no
// pixel near reflects and nothing else is read (one of the four holds the pixel's own block, so a pixel that reflects
// is never skipped here). Then today's gate at the pixel itself (the background, the roughness, unlit, a ray straight
// back to the camera or grazing its surface; RFC 0014: the band by the line, which both views draw, so that no pixel
// takes both views' reflections). The pixel's surface is its class's plane through the pixel (ssr_screen_plane): its
// block's class, or its own flat normal where that is of another.
// Each texel weighs bilinearly, by how near its depth lies to where that plane meets the camera's ray through the
// texel's block centre (saturate(1 - |difference| / (2 (0.4 % of the depth + 0.02))): a slanted street or wall keeps
// its neighbours, a step to another surface doesn't), and by its class against the pixel's block's (ssr_class_weight:
// where a wall meets the street, their planes agree); a texel that traced nothing, or (RFC 0014) lies on the other
// view's half or in the band by the line, counts for nothing. With no weight left the pixel takes no reflection rather
// than a neighbour's (a sixteenth, a corner texel's least bilinear share, takes it whole; less fades it). Then the
// pixel's own Fresnel (its F0 as today: the cascades', the surface's reflectivity, or 0.04; its bent normal),
// ssr_controls.x, the cap at a half and the roughness fade.
float4 main(FragmentInput input) : SV_Target0
{
    const int2 full_resolution = int2(1.0f / inverse_resolution + 0.5f);
    const int2 pixel = clamp(int2(input.position.xy), int2(0, 0), full_resolution - 1);
    const float2 uv = (float2(pixel) + 0.5f) * inverse_resolution;
    uint low_width;
    uint low_height;
    reflection_texture.GetDimensions(low_width, low_height);
    const int2 low_size = int2(low_width, low_height);
    const float2 inverse_low_size = 1.0f / float2(low_size);
    // (In texels: texel t's centre lies at render pixel 2t + 1.)
    const float2 low = (float2(pixel) + 0.5f) * 0.5f - 0.5f;
    const int2 base = int2(floor(low));
    const float2 f = low - float2(base);
    int2 texels[4];
    float4 taps[4];
    bool any_traced = false;
    [unroll]
    for (int tap_index = 0; tap_index < 4; ++tap_index)
    {
        texels[tap_index] = clamp(base + int2(tap_index & 1, tap_index >> 1), int2(0, 0), low_size - 1);
        const float2 texel_uv = (float2(texels[tap_index]) + 0.5f) * inverse_low_size;
        taps[tap_index] = reflection_texture.SampleLevel(reflection_sampler, texel_uv, 0.0f);
        if (!view_own_side(texel_uv))
        {
            taps[tap_index].a = 1.0f;
        }
        any_traced = any_traced || ssr_traced(taps[tap_index].a);
    }
    if (!any_traced)
    {
        discard;
    }
    const float intensity = ssr_controls.x;
    const float max_roughness = ssr_controls.y;
    const float depth = sample_depth_at(pixel);
    if (intensity <= 0.0f || depth >= 0.99999f || !view_own_side(uv))
    {
        discard;
    }
    const float4 specular = ambient_specular_texture.SampleLevel(ambient_specular_sampler, uv, 0.0f);
    const float roughness = saturate(specular.a);
    if (roughness >= max_roughness || emission_texture.SampleLevel(emission_sampler, uv, 0.0f).a > 0.5f)
    {
        discard;
    }
    const float3 normal = normalize(sample_normal_at(pixel).xyz * 2.0f - 1.0f);
    const float3 position = world_position(pixel, depth);
    const float3 view = view_direction(pixel, position);
    const float3 flat_normal = flat_surface_normal(normal);
    const float3 reflecting_normal = normalize(lerp(flat_normal, normal, 0.25f));
    const float3 ray = reflect(-view, reflecting_normal);
    if (dot(ray, view) > 0.9f || dot(ray, flat_normal) < 0.05f)
    {
        discard;
    }
    // The four texels' classes in three gathers of the class target at their shared corner (since 0.22.0; the sampler
    // clamps to the edge as the texels are clamped). A gather's order: w the top-left texel (tap 0), z the top-right
    // (1), x the bottom-left (2), y the bottom-right (3).
    const float2 class_corner = float2(base + 1) * inverse_low_size;
    const float4 class_x = ssr_class_texture.GatherRed(ssr_class_sampler, class_corner);
    const float4 class_y = ssr_class_texture.GatherGreen(ssr_class_sampler, class_corner);
    const float4 class_z = ssr_class_texture.GatherBlue(ssr_class_sampler, class_corner);
    float3 classes[4];
    classes[0] = float3(class_x.w, class_y.w, class_z.w);
    classes[1] = float3(class_x.z, class_y.z, class_z.z);
    classes[2] = float3(class_x.x, class_y.x, class_z.x);
    classes[3] = float3(class_x.y, class_y.y, class_z.y);
    // The pixel's class: its own block's (texel floor(pixel / 2): tap 0 or 1 across for an odd or even column, 0 or 2
    // down for an odd or even row), whose average evens out what a normal map turns pixel by pixel; but its own flat
    // normal where that is of another class (ssr_class_weight 0: a wall's foot in a block the street's pixels class).
    const float3 block_class = classes[((pixel.x & 1) != 0 ? 0 : 1) + ((pixel.y & 1) != 0 ? 0 : 2)];
    const float3 own_class = ssr_class_weight(flat_normal, block_class) > 0.0f ? block_class : flat_normal;
    // (Where the pixel's surface is seen edge on, its own view depth stands in for its plane's.)
    float3 plane;
    const bool planar = ssr_screen_plane(position, own_class, plane);
    const float pixel_depth = ssr_linear_depth(pixel, depth);
    const float bilinear[4] = {
        (1.0f - f.x) * (1.0f - f.y),
        f.x * (1.0f - f.y),
        (1.0f - f.x) * f.y,
        f.x * f.y
    };
    float3 sum = float3(0.0f, 0.0f, 0.0f);
    float weight_sum = 0.0f;
    [unroll]
    for (int index = 0; index < 4; ++index)
    {
        if (!ssr_traced(taps[index].a))
        {
            continue;
        }
        const float expected = planar ? ssr_plane_depth(plane, ssr_block_centre(texels[index])) : pixel_depth;
        const float depth_weight =
            saturate(1.0f - abs(-taps[index].a - expected) / (2.0f * (0.004f * expected + 0.02f)));
        const float weight = bilinear[index] * depth_weight * ssr_class_weight(classes[index], own_class);
        sum += taps[index].rgb * weight;
        weight_sum += weight;
    }
    if (weight_sum <= 0.0f)
    {
        discard;
    }
    float3 f0 = float3(0.04f, 0.04f, 0.04f);
    if (ssr_options.x > 0.5f)
    {
        f0 = specular.rgb;
    }
    else if (ssr_options.y > 0.5f)
    {
        f0 = ambient_texture.SampleLevel(ambient_sampler, uv, 0.0f).aaa;
    }
    const float3 fresnel = f0 + (1.0f - f0) * pow(1.0f - saturate(dot(reflecting_normal, view)), 5.0f);
    const float roughness_fade = 1.0f - smoothstep(max_roughness * 0.5f, max_roughness, roughness);
    return float4(sum / max(weight_sum, 0.0625f) * min(fresnel * intensity, 0.5f) * roughness_fade, 1.0f);
}
#endif
#endif
