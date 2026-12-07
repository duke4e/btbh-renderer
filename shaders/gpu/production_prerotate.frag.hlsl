// Android's swapchain pre-rotation (since 0.34.1): the window's frame (its logical size, unrotated) into a swapchain
// image rotated clockwise by `rotation` quarter turns (the Vulkan surface transform ROTATE_90, _180 or _270), whose size
// is the frame's swapped for 90 and 270 degrees. Each image pixel loads the one frame texel it shows (integer
// coordinates, no filtering): the pass is exact, a copy of the frame's bytes in another order.
Texture2D<float4> frame_texture : register(t0, space2);
SamplerState frame_sampler : register(s0, space2);

cbuffer PrerotateUniforms : register(b0, space3)
{
    // 1: 90 degrees, 2: 180, 3: 270 (clockwise).
    uint rotation;
    // The frame's (logical) size.
    uint frame_width;
    uint frame_height;
    uint rotation_unused;
};

struct FragmentInput
{
    float4 position : SV_Position;
    float2 texture_coordinate : TEXCOORD0;
};

float4 main(FragmentInput input) : SV_Target0
{
    const int2 image = int2(input.position.xy);
    const int width = int(frame_width);
    const int height = int(frame_height);
    // The frame texel the image pixel shows: the inverse of the rotation (frame (x, y) goes to (H-1-y, x) at 90,
    // (W-1-x, H-1-y) at 180 and (y, W-1-x) at 270).
    int2 texel = image;
    if (rotation == 1u)
    {
        texel = int2(image.y, height - 1 - image.x);
    }
    else if (rotation == 2u)
    {
        texel = int2(width - 1 - image.x, height - 1 - image.y);
    }
    else if (rotation == 3u)
    {
        texel = int2(width - 1 - image.y, image.x);
    }
    return frame_texture.Load(int3(texel, 0));
}
