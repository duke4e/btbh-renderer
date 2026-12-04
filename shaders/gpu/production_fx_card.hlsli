#ifndef PRODUCTION_FX_CARD_HLSLI
#define PRODUCTION_FX_CARD_HLSLI

// RFC 0026 (since 0.28.0, BTBH_GPU_SCENE_SURFACE_FX_CARD): an unlit see-through card coloured along a ramp, eaten by
// noise and flipbooked, drawn by production_model_unlit_fx*.frag (production_model_unlit.frag.hlsl with BTBH_FX, and
// with BTBH_FX_LEAN for the lean cut, BTBH_GPU_SCENE_POST_LEAN_FX_CARDS). btbh_gpu_fx_card.h holds C copies of this
// arithmetic for the native test and the smoke's references.
//
// The card's texture: r the shape's intensity, g an erosion noise, a the coverage (b isn't read). Its ramp: a row a
// palette, read at (r, row). The block (btbh_gpu_scene.c's BTBHGPUSceneFxUniforms, after the dig mask's in slot 1):
// cell: xy one frame's size (uv_scale), zw the grid's corner (uv_offset).
// grid: x the columns, y the frame count (each at least 1), z the band's width in noise units, w its gain (0 sent as 1).
// noise: xy the scroll's offset (frac(scroll * surface_time), worked out on the CPU in double), z 1 with the polar
//   mapping, w 1 when every instance takes the noise tap (the batch scrolls or is polar; otherwise only an instance
//   whose custom w isn't 0).
// ramp: x (W - 1) / W, y 0.5 / W, z 1 / H, w H - 1 (W x H the ramp's size).
// blend_way: how the blend takes the colour (0 straight alpha, 1 premultiplied, 2 toward white: the soft fade's ways).

static const float btbh_fx_card_inverse_two_pi = 0.15915494309189535f;

// A float whose bits are a NaN or an infinity made 0, every other value kept, bit for bit (custom w, and z, which no
// wrap can take past an infinity). The test is on the bits: Metal compiles with fast math, which assumes no NaN and
// could fold a float comparison away (production_surface.hlsli's btbh_instance_custom does the same for custom x).
float btbh_fx_card_finite(float value)
{
    const uint bits = asuint(value);
    return asfloat((bits & 0x7fffffffu) >= 0x7f800000u ? 0u : bits);
}

// Custom x, the erosion threshold: a NaN 0 (none), +infinity 1 (nothing drawn), -infinity 0 (none), every other value
// kept. On the bits, as above. (The custom floats reach the FX files flat, so an infinity arrives as it was set.)
float btbh_fx_card_threshold(float value)
{
    const uint bits = asuint(value);
    return bits == 0x7f800000u ? 1.0f : asfloat((bits & 0x7fffffffu) >= 0x7f800000u ? 0u : bits);
}

// Custom y, the ramp's row, clamped to 0..last: a NaN row 0, +infinity the last row, -infinity row 0. On the bits.
float btbh_fx_card_row(float value, float last)
{
    const uint bits = asuint(value);
    const float row = bits == 0x7f800000u ? last : asfloat((bits & 0x7fffffffu) >= 0x7f800000u ? 0u : bits);
    return clamp(row, 0.0f, last);
}

// Frame k's cell in the grid: column k mod c, row k / c (k and c whole numbers below 4097, exact in floats).
float2 btbh_fx_card_cell(float frame, float columns)
{
    const float row = floor((frame + 0.5f) / columns);
    return float2(frame - row * columns, row);
}

#if !BTBH_FX_LEAN
// The polar mapping of the card's own coordinate l (0..1 across one frame): (angle / 2 pi, 2 |l - 0.5|), the angle 0
// along +u and growing toward +v (taken as 0 at the exact centre, where Metal's fast math gives atan2 no value), the
// radius 1 at the inscribed circle. The gradients go through the mapping by the chain rule (d = l - 0.5):
// d(angle / 2 pi) = (d.x dl.y - d.y dl.x) / (2 pi |d|^2), d(radius) = 2 (d . dl) / |d|; right across the angle's
// seam, where the value wraps from 1 to 0 and implicit derivatives would pick the coarsest mip, and toward the
// coarsest mip near the centre, where a polar noise's texels converge.
void btbh_fx_card_polar(inout float2 coordinate, inout float2 gradient_x, inout float2 gradient_y)
{
    const float2 d = coordinate - 0.5f;
    const float square = dot(d, d);
    const float safe_square = max(square, 1.0e-12f);
    const float inverse_length = rsqrt(safe_square);
    const float angle = square > 0.0f ? atan2(d.y, d.x) * btbh_fx_card_inverse_two_pi : 0.0f;
    coordinate = float2(angle, 2.0f * square * inverse_length);
    const float angle_scale = btbh_fx_card_inverse_two_pi / safe_square;
    gradient_x = float2(
        (d.x * gradient_x.y - d.y * gradient_x.x) * angle_scale,
        2.0f * dot(d, gradient_x) * inverse_length
    );
    gradient_y = float2(
        (d.x * gradient_y.y - d.y * gradient_y.x) * angle_scale,
        2.0f * dot(d, gradient_y) * inverse_length
    );
}
#endif

// One fragment of the card: its colour and alpha in the form the fast unlit shader's output takes for the blend
// (straight, premultiplied, or toward white), or a discard where it is cut (alpha_cutoff on the coverage, the dig
// mask) or eroded. frame_coordinate: frame 0's coordinate (the vertex shader's uv * uv_scale + uv_offset). colour: the
// vertex's, the instance's and the material's colours. custom: the instance's floats, flat (x the erosion threshold; y
// the ramp's row; z the frame and its blend; w the noise's offset).
float4 btbh_fx_card_colour(
    Texture2D<float4> card_texture,
    SamplerState card_sampler,
    Texture2D<float4> ramp_texture,
    SamplerState ramp_sampler,
    float2 frame_coordinate,
    float4 colour,
    float4 custom,
    float4 cell,
    float4 grid,
    float4 noise,
    float4 ramp,
    uint blend_way,
    float alpha_cutoff,
    bool dug
)
{
    // 1. The frames: z taken to the nearest 1/4096, the steps the CPU's copy takes too (a NaN or an infinity 0; beyond
    // +-2^24, where every float is whole, at that bound), its whole part the frame (wrapped to the count), its fraction
    // the share of the next one (the count's last frame blends into frame 0).
    const float columns = grid.x;
    const float count = grid.y;
    const float z = clamp(btbh_fx_card_finite(custom.z), -16777216.0f, 16777216.0f);
    const float steps = floor(z * 4096.0f + 0.5f) * (1.0f / 4096.0f);
#if BTBH_FX_LEAN
    // (The lean cut: the nearest frame, no blend.)
    const float whole = floor(steps + 0.5f);
#else
    const float whole = floor(steps);
    const float blend = steps - whole;
#endif
    const float first = clamp(whole - count * floor(whole / count), 0.0f, count - 1.0f);
    // (The frame coordinate's derivatives, before any branch or discard: the second frame's and the noise's taps take
    // them explicitly.)
    const float2 derivative_x = ddx(frame_coordinate);
    const float2 derivative_y = ddy(frame_coordinate);
    // (Each frame tap with the frame coordinate's own derivatives: the cell's offset, a constant across the instance,
    // never reaches the mip.)
    float4 sample = card_texture.SampleGrad(
        card_sampler,
        frame_coordinate + btbh_fx_card_cell(first, columns) * cell.xy,
        derivative_x,
        derivative_y
    );
#if BTBH_FX_LEAN
    // (The lean cut: the noise from that frame; no scroll, no polar mapping, no custom w.)
    const float g = sample.g;
#else
    [branch]
    if (blend > 0.0f && count > 1.0f)
    {
        const float second = first + 1.0f < count ? first + 1.0f : 0.0f;
        const float4 next = card_texture.SampleGrad(
            card_sampler,
            frame_coordinate + btbh_fx_card_cell(second, columns) * cell.xy,
            derivative_x,
            derivative_y
        );
        sample = lerp(sample, next, blend);
    }
    // 2. The noise: from the frames, unless the batch scrolls or is polar, or the instance's custom w offsets it; then
    // one more tap reads g over the whole texture at the card's own coordinate (0..1 across one frame), polar-mapped,
    // plus the scroll's offset and w's (w, frac(1.618 w)) texture widths, wrapped. The gradients are the frame
    // coordinate's over one frame's size (through the polar mapping's chain rule): the wrap never reaches them, and w's
    // offset, a constant across the instance, moves none of them.
    float g = sample.g;
    const float offset = btbh_fx_card_finite(custom.w);
    [branch]
    if (noise.w > 0.5f || offset != 0.0f)
    {
        const float2 inverse_size = 1.0f / cell.xy;
        float2 coordinate = (frame_coordinate - cell.zw) * inverse_size;
        float2 gradient_x = derivative_x * inverse_size;
        float2 gradient_y = derivative_y * inverse_size;
        if (noise.z > 0.5f)
        {
            btbh_fx_card_polar(coordinate, gradient_x, gradient_y);
        }
        coordinate += noise.xy + float2(frac(offset), frac(1.618f * offset));
        g = card_texture.SampleGrad(card_sampler, frac(coordinate), gradient_x, gradient_y).g;
    }
#endif
    // 3. The noise's change across one pixel, before any discard (after one the quad's derivatives are undefined).
    const float g_width = fwidth(g);
    // 4. The coverage cut, as the fast unlit shader's on its albedo's alpha.
    const float coverage = sample.a * colour.a;
    if (coverage < alpha_cutoff || dug)
    {
        discard;
    }
    // 5. Erosion (a threshold above 0): below it, or at a threshold of 1 or more, discarded; above it the card fades in
    // over one pixel's change of the noise (its edge), and within the band's width of it walks toward the ramp's hot
    // end with the band's gain.
    const float threshold = btbh_fx_card_threshold(custom.x);
    float edge = 1.0f;
    float band = 0.0f;
    if (threshold > 0.0f)
    {
        if (g < threshold || threshold >= 1.0f)
        {
            discard;
        }
        edge = saturate((g - threshold) / max(g_width, 1.0f / 1024.0f));
        band = grid.z > 0.0f ? saturate(1.0f - (g - threshold) / grid.z) : 0.0f;
    }
    // 6. The ramp, one tap at mip 0: u on the texel centres (0 and 1 the first and last texels exactly), v the row's
    // centre (a fractional row blends two palettes).
    const float r = lerp(sample.r, 1.0f, band);
    const float row = btbh_fx_card_row(custom.y, ramp.w);
    const float4 ramp_colour = ramp_texture.SampleLevel(
        ramp_sampler,
        float2(r * ramp.x + ramp.y, (row + 0.5f) * ramp.z),
        0.0f
    );
    // 7. The colour and the alpha.
    const float3 card = ramp_colour.rgb * (1.0f + (grid.w - 1.0f) * band) * colour.rgb;
    const float alpha = coverage * ramp_colour.a * edge;
    // 8. By the blend: straight alpha as they are, premultiplied the colour times the alpha, multiplied the colour
    // toward white by the alpha.
    if (blend_way == 1u)
    {
        return float4(card * alpha, alpha);
    }
    if (blend_way == 2u)
    {
        return float4(lerp(1.0f, card, alpha), alpha);
    }
    return float4(card, alpha);
}

#endif
