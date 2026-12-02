// The phone TAAU's silhouette pass (since 0.27.0, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE without
// BTBH_GPU_SCENE_TAAU_MOVING_BOXES). After the opaque pass the renderer draws the draws the CPU finds moving of their own
// (or the largest moving body's alone) again, each with its own vertex shader, vertex input and resources as the
// opaque pass binds them, depth EQUAL against the scene's depth without writes, into an R8 mask cleared to 0, with
// temporal_controls.w and .z at 0 (no previous pose, no motions). This shader reads none of the vertex shader's outputs
// and marks every texel the draw covers, so a driver may strip the vertex stage to its position (it drops what no stage
// reads: the previous pose, normals, tangents, colours, UVs); the resolve (production_taau_resolve_mask.frag) drops the
// history where it is marked.
float4 main() : SV_Target0
{
    return float4(1.0f, 0.0f, 0.0f, 0.0f);
}
