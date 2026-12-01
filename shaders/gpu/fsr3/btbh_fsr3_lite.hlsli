// DIAGNOSTIC Round 8 (BTBH_GPU_DIAG_UPSCALE=fsr3_lite, branch diag/phone-upscale-round8; not a release shader): the
// accumulate pass's two reconstruction kernels made cheaper, in place of ffx_fsr3upscaler_upsample.h and
// ffx_fsr3upscaler_reproject.h (which stay as AMD wrote them). Everything else in the pass is FSR 3.1.5's own: the
// reactive, disocclusion and accumulation masks, the locks, the luma instability, the rectification and the blend.
// - The history: Catmull-Rom from 5 bilinear taps (the 4 x 4 kernel's corners dropped) instead of the reference
//   Lanczos 2 over 16 loads with its sine weights and deringing. No deringing: the rectification box bounds it.
// - This frame: a tent (bilinear) kernel over the cross of 5 render texels round the nearest one, scaled by FSR 3's own
//   kernel bias, instead of the approximate Lanczos 2 over the 3 x 3; the rectification box from the same 5 texels
//   (FSR 3's exp(-2.3 d^2) weights).
// - The tent's weights add up to a quarter where Lanczos's average 0.74 (at the full kernel bias, 1.99), so the
//   upsampled weight is scaled to keep FSR 3's blend between this frame and the history (BTBH_FSR3_LITE_WEIGHT_SCALE).
#ifndef BTBH_FSR3_LITE_HLSLI
#define BTBH_FSR3_LITE_HLSLI

#if FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT || FFX_HALF
#error "the lite kernels are written for FSR 3's LDR, 32-bit permutation (btbh_fsr3_options.hlsli)"
#endif

// 0.74 / E[(1 - 1.99 |dx|) (1 - 1.99 |dy|)] over the nearest texel's offsets (uniform in -0.5..0.5): 0.74 / 0.2525.
#define BTBH_FSR3_LITE_WEIGHT_SCALE 2.93f

void Deringing(RectificationBox clippingBox, FFX_PARAMETER_INOUT FfxFloat32x3 fColor)
{
    fColor = clamp(fColor, clippingBox.aabbMin, clippingBox.aabbMax);
}

// (ffx_fsr3upscaler_reproject.h's, unchanged.)
FfxFloat32x2 GetMotionVector(FfxInt32x2 iPxHrPos, FfxFloat32x2 fHrUv)
{
#if FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS
    const FfxFloat32x2 fDilatedMotionVector = LoadDilatedMotionVector(FFX_MIN16_I2(fHrUv * RenderSize()));
#else
    const FfxFloat32x2 fDilatedMotionVector = LoadInputMotionVector(iPxHrPos);
#endif

    return fDilatedMotionVector;
}

void ComputeReprojectedUVs(FFX_PARAMETER_INOUT AccumulationPassCommonParams params)
{
    params.fReprojectedHrUv = params.fHrUv + params.fMotionVector;

    params.bIsExistingSample = IsUvInside(params.fReprojectedHrUv);
}

// Catmull-Rom at fUv over a texture of fSize texels, from 5 bilinear taps (SampleHistory: the linear sampler).
FfxFloat32x4 BtbhLiteHistorySample(FfxFloat32x2 fUv, FfxFloat32x2 fSize)
{
    const FfxFloat32x2 fPosition = fUv * fSize;
    const FfxFloat32x2 fCenter = floor(fPosition - 0.5f) + 0.5f;
    const FfxFloat32x2 f = fPosition - fCenter;
    const FfxFloat32x2 f2 = f * f;
    const FfxFloat32x2 f3 = f2 * f;
    const FfxFloat32x2 w0 = f2 - 0.5f * (f3 + f);
    const FfxFloat32x2 w1 = 1.5f * f3 - 2.5f * f2 + 1.0f;
    const FfxFloat32x2 w3 = 0.5f * (f3 - f2);
    const FfxFloat32x2 w2 = 1.0f - w0 - w1 - w3;
    const FfxFloat32x2 w12 = w1 + w2;
    const FfxFloat32x2 fInvSize = 1.0f / fSize;
    const FfxFloat32x2 t0 = (fCenter - 1.0f) * fInvSize;
    const FfxFloat32x2 t12 = (fCenter + w2 / w12) * fInvSize;
    const FfxFloat32x2 t3 = (fCenter + 2.0f) * fInvSize;
    const FfxFloat32 fTop = w12.x * w0.y;
    const FfxFloat32 fLeft = w0.x * w12.y;
    const FfxFloat32 fMiddle = w12.x * w12.y;
    const FfxFloat32 fRight = w3.x * w12.y;
    const FfxFloat32 fBottom = w12.x * w3.y;
    const FfxFloat32x4 fSum =
        SampleHistory(FfxFloat32x2(t12.x, t0.y)) * fTop +
        SampleHistory(FfxFloat32x2(t0.x, t12.y)) * fLeft +
        SampleHistory(t12) * fMiddle +
        SampleHistory(FfxFloat32x2(t3.x, t12.y)) * fRight +
        SampleHistory(FfxFloat32x2(t12.x, t3.y)) * fBottom;
    return fSum / (fTop + fLeft + fMiddle + fRight + fBottom);
}

void ReprojectHistoryColor(const AccumulationPassCommonParams params, FFX_PARAMETER_INOUT AccumulationPassData data)
{
    const FfxFloat32x4 fReprojectedHistory =
        BtbhLiteHistorySample(params.fReprojectedHrUv, FfxFloat32x2(PreviousFrameUpscaleSize()));

    data.fHistoryColor = ffxMax(fReprojectedHistory.rgb, FfxFloat32x3(0.0f, 0.0f, 0.0f));
    data.fHistoryColor *= DeltaPreExposure();
    data.fHistoryColor *= Exposure();

    data.fHistoryColor = RGBToYCoCg(data.fHistoryColor);

    data.fLock = ffxMax(fReprojectedHistory.w, 0.0f);
}

FfxFloat32 ComputeMaxKernelWeight(const AccumulationPassCommonParams params, FFX_PARAMETER_INOUT AccumulationPassData data)
{
    const FfxFloat32 fKernelSizeBias = 1.0f + (1.0f / FfxFloat32x2(DownscaleFactor()) - 1.0f).x;

    return ffxMin(FfxFloat32(1.99f), fKernelSizeBias);
}

FfxFloat32x3 LoadPreparedColor(FfxInt32x2 iSamplePos)
{
    const FfxFloat32x3 fRgb = ffxMax(FfxFloat32x3(0, 0, 0), LoadInputColor(iSamplePos)) * Exposure();
    return RGBToYCoCg(fRgb);
}

void ComputeUpsampledColorAndWeight(const AccumulationPassCommonParams params, FFX_PARAMETER_INOUT AccumulationPassData data)
{
    const FfxFloat32x2 fDstOutputPos = FfxFloat32x2(params.iPxHrPos) + FFX_BROADCAST_FLOAT32X2(0.5f);
    const FfxFloat32x2 fSrcOutputPos = fDstOutputPos * DownscaleFactor();
    // The render texel whose jittered sample lies nearest the output pixel (its sample sits at t + 0.5 - jitter).
    const FfxInt32x2 iNearest = FfxInt32x2(floor(fSrcOutputPos + Jitter()));
    const FfxBoolean bIsInitialSample = (params.fAccumulation == 0.0f);

    const FfxFloat32 fKernelBiasMax = ComputeMaxKernelWeight(params, data);
    const FfxFloat32 fKernelBiasMin = ffxMax(1.0f, ((1.0f + fKernelBiasMax) * 0.3f));
    const FfxFloat32 fKernelBiasWeight =
        ffxMin(1.0f - params.fDisocclusion * 0.5f,
        ffxMin(1.0f - params.fShadingChange,
        ffxSaturate(data.fHistoryWeight * 5.0f)
        ));
    const FfxFloat32 fKernelBias = ffxLerp(fKernelBiasMin, fKernelBiasMax, fKernelBiasWeight);

    const FfxInt32x2 iOffsets[5] = {
        FfxInt32x2(0, 0), FfxInt32x2(0, -1), FfxInt32x2(-1, 0), FfxInt32x2(1, 0), FfxInt32x2(0, 1)
    };
    FFX_UNROLL
    for (FfxInt32 iSample = 0; iSample < 5; ++iSample)
    {
        const FfxInt32x2 iSrcSamplePos = iNearest + iOffsets[iSample];
        const FfxInt32x2 iSampleCoord = ClampLoad(iSrcSamplePos, FfxInt32x2(0, 0), FfxInt32x2(RenderSize()));
        const FfxFloat32x3 fSample = LoadPreparedColor(iSampleCoord);
        const FfxFloat32x2 fSrcSampleOffset = (FfxFloat32x2(iSrcSamplePos) + 0.5f - Jitter()) - fSrcOutputPos;
        const FfxFloat32 fOnScreenFactor = FfxFloat32(IsOnScreen(iSrcSamplePos, FfxInt32x2(RenderSize())));

        if (!bIsInitialSample)
        {
            const FfxFloat32x2 fTent = ffxSaturate(1.0f - abs(fSrcSampleOffset) * fKernelBias);
            const FfxFloat32 fSampleWeight = fOnScreenFactor * fTent.x * fTent.y;
            data.fUpsampledColor += fSample * fSampleWeight;
            data.fUpsampledWeight += fSampleWeight;
        }

        const FfxFloat32 fRectificationCurveBias = -2.3f;
        const FfxFloat32 fBoxSampleWeight =
            exp(fRectificationCurveBias * dot(fSrcSampleOffset, fSrcSampleOffset)) * fOnScreenFactor;
        RectificationBoxAddSample(iSample == 0, data.clippingBox, fSample, fBoxSampleWeight);
    }

    RectificationBoxComputeVarianceBoxData(data.clippingBox);

    data.fUpsampledWeight *= FfxFloat32(data.fUpsampledWeight > FSR3UPSCALER_EPSILON);

    if (data.fUpsampledWeight > FSR3UPSCALER_EPSILON) {
        // Normalize for deringing (we need to compare colors)
        data.fUpsampledColor = data.fUpsampledColor / data.fUpsampledWeight;
        data.fUpsampledWeight *= fAverageLanczosWeightPerFrame * BTBH_FSR3_LITE_WEIGHT_SCALE;

        Deringing(data.clippingBox, data.fUpsampledColor);
    }

    // Initial samples using tonemapped upsampling
    if (bIsInitialSample) {
        data.fUpsampledColor  = data.clippingBox.boxCenter;
        data.fUpsampledWeight = 1.0f;
        data.fHistoryWeight   = 0.0f;
    }
}

#endif
