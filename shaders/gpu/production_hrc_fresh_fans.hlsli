// The HRC trial (BTBH_GPU_HRC_FRESH): with a valid temporal history a frame reads two of the four fans only, the
// finish's rotations {0, 2} or {1, 3}. A fan's rows (its two segments) never read another fan's, so the trace and the
// merges can work on those two alone: the dispatch is half as high, and its rows are moved onto the fresh fans'.
// `fresh_fans`: 0 every row; 1 rotations 0 and 2; 2 rotations 1 and 3.
uint2 hrc_fresh_texel(uint2 texel, uint fresh_fans, uint segment_height)
{
    if (fresh_fans == 0u)
    {
        return texel;
    }
    const uint fan_height = segment_height * 2u;
    const uint rotation = (texel.y / fan_height) * 2u + fresh_fans - 1u;
    return uint2(texel.x, rotation * fan_height + texel.y % fan_height);
}
