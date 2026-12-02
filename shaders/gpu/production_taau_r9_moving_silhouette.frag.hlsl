// DIAGNOSTIC Round 9b (BTBH_GPU_DIAG_TAAU's moving=silhouette, with BTBH_GPU_DIAG_UPSCALE=taau_depth; branch
// diag/phone-upscale-round9; not a release shader): the moving pass's silhouette. The renderer draws the frame's moving
// draws again as moving=mask does (their own vertex shaders, depth EQUAL against the scene's depth, into the R8 mask
// cleared to 0), but picks them on the CPU (a draw whose own motion this frame is past half an output pixel) and draws
// them with temporal_controls.w at 0. This shader reads none of the vertex shader's outputs and marks every texel the
// draw covers, so a pipeline drops the vertex stage's previous pose, normals, tangents and motion (a driver removes
// what no stage reads), and the resolve reads the mask as moving=mask's.
float4 main() : SV_Target0
{
    return float4(1.0f, 0.0f, 0.0f, 0.0f);
}
