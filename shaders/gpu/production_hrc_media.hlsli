// The HRC trial's partly opaque media (btbh_gpu_window_scene_set_radiance_cascades_media): how much of the light a ray
// keeps over `step_cells` field texels round `uv`. media.x is the extinction a world unit, media.y the medium's top: a
// ray piece that starts higher passes over it, as over a source with a top.
float hrc_media_transmittance(
    Texture2D<float2> media_texture,
    SamplerState media_sampler,
    float2 uv,
    float step_cells,
    float cell_size,
    float receiver_height
)
{
    const float2 media = media_texture.SampleLevel(media_sampler, uv, 0.0f);
    return receiver_height > media.y + cell_size * 0.05f
        ? 1.0f
        : exp(-max(media.x, 0.0f) * step_cells * cell_size);
}
