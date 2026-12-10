/* The cel look on the CPU (RFC 0036 phase 1, since 0.44.0): src/gpu/btbh_gpu_cel.h, the reference the shaders follow,
 * and the public struct's layout. No GPU.
 * - BTBHGPUSceneCelLook: 192 bytes with the documented offsets (0.45.0's two fields in what was reserved[0] and [1]);
 *   the BTBH_GPU_SCENE_CEL_* bits; BTBH_GPU_SCENE_BATCH_NO_CEL flags bit 7, its own, and FLAGS3_CEL_FACE_NORMAL flags3
 *   bit 0 (unlit_enabled bit 12); slot 3's block (the cover's 128 bytes, then the look's 112).
 * - The setter's checks (btbh_cel_check), each with its message naming the field: phase 2's bits and unknown ones, a
 *   float that isn't finite (any item), a field outside its range only while its item's bit is set, band_count, the
 *   thresholds' order (three bands only), ao_steps, posterize_levels, reserved; NULL and a zeroed look taken. The
 *   public setter refuses a NULL window.
 * - The starting set (btbh_gpu_scene_cel_look_defaults, RFC 0036's decision 8): its values, taken by the checks.
 * - What a frame takes: no shading bit packs zero words (the files then draw as with the look off); the band words
 *   (two bands repeat the threshold and the last shade), the zero values' meanings, the rim's colour times its
 *   strength and (decision 26) the sun's share, the highlight's knee (decision 24); the grading float4 (zero without
 *   GRADE); PBR Neutral's start and the AO steps only with their bits; the tone fields packed as 0 off PBR Neutral
 *   (decision 21: ignored, not refused), so they alone don't take the twins.
* - The arithmetic: a band's shades and positions, two bands; thresholds at 0 and 1 (an edge kept inside 0..1: x = 0 *
 *   wholly in the darkest band, x = 1 in the lit one, the highlight's and the rim's edges too); the AO steps (1 none, *
 *   the nearest of n levels 1/n .. 1, the darkest floored at 1/n, only 0 black); the posterize (n values 1/n .. 1, *
 *   black only for black, the *   hue kept, levels 0 and a value from 1 up untouched); the vibrance (grey stays grey, a
 *   saturated colour stays, a *   dull one moves away from its luma); the highlight's roughness scale (decision 24:
 *   full up to the knee, then the GGX peak's fall, (knee / roughness)^4; knee 1 every roughness at full).
 * - The HDR knee follows the shoulder: btbh_hdr_resolve_tone_start with PBR Neutral's start moved, 0 as before. */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_cel.h"
#include "btbh_gpu_hdr.h"

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(BTBHGPUSceneCelLook) == 192u, "the look is 192 bytes");
_Static_assert(offsetof(BTBHGPUSceneCelLook, flags) == 0u, "flags");
_Static_assert(offsetof(BTBHGPUSceneCelLook, band_count) == 4u, "band_count");
_Static_assert(offsetof(BTBHGPUSceneCelLook, band_thresholds) == 8u, "band_thresholds");
_Static_assert(offsetof(BTBHGPUSceneCelLook, band_shades) == 16u, "band_shades");
_Static_assert(offsetof(BTBHGPUSceneCelLook, band_softness) == 28u, "band_softness");
_Static_assert(offsetof(BTBHGPUSceneCelLook, normal_detail) == 32u, "normal_detail");
_Static_assert(offsetof(BTBHGPUSceneCelLook, specular_threshold) == 36u, "specular_threshold");
_Static_assert(offsetof(BTBHGPUSceneCelLook, specular_strength) == 40u, "specular_strength");
_Static_assert(offsetof(BTBHGPUSceneCelLook, shadow_tint) == 44u, "shadow_tint");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ambient_gradient) == 56u, "ambient_gradient");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ambient_reflection) == 60u, "ambient_reflection");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ao_steps) == 64u, "ao_steps");
_Static_assert(offsetof(BTBHGPUSceneCelLook, rim_color) == 68u, "rim_color");
_Static_assert(offsetof(BTBHGPUSceneCelLook, rim_strength) == 80u, "rim_strength");
_Static_assert(offsetof(BTBHGPUSceneCelLook, rim_width) == 84u, "rim_width");
_Static_assert(offsetof(BTBHGPUSceneCelLook, rim_softness) == 88u, "rim_softness");
_Static_assert(offsetof(BTBHGPUSceneCelLook, vibrance) == 92u, "vibrance");
_Static_assert(offsetof(BTBHGPUSceneCelLook, tone_keep_saturation) == 96u, "tone_keep_saturation");
_Static_assert(offsetof(BTBHGPUSceneCelLook, tone_shoulder_start) == 100u, "tone_shoulder_start");
_Static_assert(offsetof(BTBHGPUSceneCelLook, posterize_levels) == 104u, "posterize_levels");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_color) == 108u, "ink_color");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_opacity) == 120u, "ink_opacity");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_thickness) == 124u, "ink_thickness");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_depth_threshold) == 128u, "ink_depth_threshold");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_crease_degrees) == 132u, "ink_crease_degrees");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_fade_start) == 136u, "ink_fade_start");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_fade_end) == 140u, "ink_fade_end");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_group_stencil) == 144u, "ink_group_stencil");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_group_color) == 148u, "ink_group_color");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_group_opacity) == 160u, "ink_group_opacity");
_Static_assert(offsetof(BTBHGPUSceneCelLook, ink_group_thickness) == 164u, "ink_group_thickness");
/* 0.45.0 (decisions 24 and 26): two fields in what was reserved[0] and [1]; the look keeps its 192 bytes. */
_Static_assert(offsetof(BTBHGPUSceneCelLook, specular_roughness) == 168u, "specular_roughness");
_Static_assert(offsetof(BTBHGPUSceneCelLook, rim_sun_energy) == 172u, "rim_sun_energy");
_Static_assert(offsetof(BTBHGPUSceneCelLook, reserved) == 176u, "reserved");
_Static_assert(sizeof(((BTBHGPUSceneCelLook *)0)->reserved) == 16u, "four reserved words left");
_Static_assert(BTBH_GPU_SCENE_CEL_BANDS == 1u && BTBH_GPU_SCENE_CEL_HARD_SHADOWS == 2u &&
    BTBH_GPU_SCENE_CEL_SHADOW_TINT == 4u && BTBH_GPU_SCENE_CEL_SPECULAR == 8u && BTBH_GPU_SCENE_CEL_AMBIENT == 16u &&
    BTBH_GPU_SCENE_CEL_AO_STEPS == 32u && BTBH_GPU_SCENE_CEL_RIM == 64u && BTBH_GPU_SCENE_CEL_GRADE == 128u &&
    BTBH_GPU_SCENE_CEL_INK == 256u && BTBH_GPU_SCENE_CEL_INK_GROUP == 512u, "the look's bits");
/* RFC 0036's decision 15: NO_CEL is flags bit 7, the flags byte's last. */
_Static_assert(BTBH_GPU_SCENE_BATCH_NO_CEL == 128u, "NO_CEL is flags bit 7");
_Static_assert((BTBH_GPU_SCENE_BATCH_NO_CEL & (BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW | BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE |
    BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR)) == 0u, "the bit is its own");
_Static_assert(BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR == 64u, "bit 6 below it");
#if !defined(BTBH_GPU_SCENE_HAS_CEL_LOOK)
#error "BTBH_GPU_SCENE_HAS_CEL_LOOK is defined with the look"
#endif
#if !defined(BTBH_GPU_SCENE_HAS_CEL_SHADING_OPTIONS)
#error "BTBH_GPU_SCENE_HAS_CEL_SHADING_OPTIONS is defined with 0.45.0's options"
#endif
/* Decision 25: the face normal is flags3 bit 0, the third flags byte's first, sent as unlit_enabled bit 12. */
_Static_assert(BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL == 1u, "FACE_NORMAL is flags3 bit 0");
_Static_assert(BTBH_CEL_FACE_NORMAL_BIT == 4096u && (BTBH_CEL_FACE_NORMAL_BIT & BTBH_CEL_DRAW_BIT) == 0u,
    "unlit_enabled bit 12");
/* Slot 3: the cover's block, then the look's words (production_model.frag.hlsl's SurfaceCover). */
_Static_assert(sizeof(BTBHGPUCelUniforms) == 112u, "the look's words are 112 bytes (0.44.0: 96)");
_Static_assert(sizeof(BTBHGPUCoverCelUniforms) == 240u, "slot 3 is 240 bytes (0.44.0: 224)");
_Static_assert(offsetof(BTBHGPUCoverCelUniforms, cel) == 128u, "the look's words after the cover's 128 bytes");
_Static_assert(offsetof(BTBHGPUCelUniforms, bands) == 16u && offsetof(BTBHGPUCelUniforms, shades) == 32u &&
    offsetof(BTBHGPUCelUniforms, tint) == 48u && offsetof(BTBHGPUCelUniforms, ambient) == 64u &&
    offsetof(BTBHGPUCelUniforms, rim) == 80u && offsetof(BTBHGPUCelUniforms, options) == 96u, "the words' order");
_Static_assert(BTBH_CEL_DRAW_BIT == 2048u, "unlit_enabled bit 11");

static void expect_refused(const BTBHGPUSceneCelLook *look, const char *needle) {
    char message[256];
    message[0] = '\0';
    const bool taken = btbh_cel_check(look, message, sizeof(message));
    if (taken || strstr(message, needle) == NULL || strncmp(message, "Cel look: ", 10u) != 0) {
        fprintf(stderr, "expected a refusal naming \"%s\", got %s \"%s\"\n", needle, taken ? "taken" : "refused",
            message);
    }
    assert(!taken && strstr(message, needle) != NULL && strncmp(message, "Cel look: ", 10u) == 0);
}

static void expect_taken(const BTBHGPUSceneCelLook *look) {
    char message[256];
    message[0] = '\0';
    const bool taken = btbh_cel_check(look, message, sizeof(message));
    if (!taken) {
        fprintf(stderr, "expected the look taken, got \"%s\"\n", message);
    }
    assert(taken);
}

static void check_refusals(void) {
    char message[256];
    assert(btbh_cel_check(NULL, message, sizeof(message)));
    BTBHGPUSceneCelLook look;
    memset(&look, 0, sizeof(look));
    expect_taken(&look);
    btbh_gpu_scene_cel_look_defaults(&look);
    expect_taken(&look);
    const BTBHGPUSceneCelLook defaults = look;

    look.flags |= BTBH_GPU_SCENE_CEL_INK;
    expect_refused(&look, "INK is RFC 0036 phase 2's");
    look = defaults;
    look.flags |= BTBH_GPU_SCENE_CEL_INK_GROUP;
    expect_refused(&look, "INK_GROUP is RFC 0036 phase 2's");
    look = defaults;
    look.flags |= 1u << 10;
    expect_refused(&look, "unknown bit (0x400)");

    /* Each float: not finite whatever the bits, then outside its range with its item's bit, taken without it. */
    const struct {
        size_t offset;
        const char *name;
        float bad;
        uint32_t bit;
    } cases[] = {
        {offsetof(BTBHGPUSceneCelLook, band_thresholds[0]), "band_thresholds[0]", 1.5f, BTBH_GPU_SCENE_CEL_BANDS},
        {offsetof(BTBHGPUSceneCelLook, band_thresholds[1]), "band_thresholds[1]", -0.1f, BTBH_GPU_SCENE_CEL_BANDS},
        {offsetof(BTBHGPUSceneCelLook, band_shades[0]), "band_shades[0]", -0.5f, BTBH_GPU_SCENE_CEL_BANDS},
        {offsetof(BTBHGPUSceneCelLook, band_shades[1]), "band_shades[1]", 4.5f, BTBH_GPU_SCENE_CEL_BANDS},
        {offsetof(BTBHGPUSceneCelLook, band_shades[2]), "band_shades[2]", 5.0f, BTBH_GPU_SCENE_CEL_BANDS},
        {offsetof(BTBHGPUSceneCelLook, band_softness), "band_softness", 0.6f, BTBH_GPU_SCENE_CEL_HARD_SHADOWS},
        {offsetof(BTBHGPUSceneCelLook, normal_detail), "normal_detail", 1.5f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, specular_threshold), "specular_threshold", 1.1f, BTBH_GPU_SCENE_CEL_SPECULAR},
        {offsetof(BTBHGPUSceneCelLook, specular_strength), "specular_strength", 17.0f, BTBH_GPU_SCENE_CEL_SPECULAR},
        {offsetof(BTBHGPUSceneCelLook, specular_roughness), "specular_roughness", 1.5f, BTBH_GPU_SCENE_CEL_SPECULAR},
        {offsetof(BTBHGPUSceneCelLook, shadow_tint[0]), "shadow_tint[0]", 2.5f, BTBH_GPU_SCENE_CEL_SHADOW_TINT},
        {offsetof(BTBHGPUSceneCelLook, shadow_tint[1]), "shadow_tint[1]", -0.1f, BTBH_GPU_SCENE_CEL_SHADOW_TINT},
        {offsetof(BTBHGPUSceneCelLook, shadow_tint[2]), "shadow_tint[2]", 3.0f, BTBH_GPU_SCENE_CEL_SHADOW_TINT},
        {offsetof(BTBHGPUSceneCelLook, ambient_gradient), "ambient_gradient", 1.2f, BTBH_GPU_SCENE_CEL_AMBIENT},
        {offsetof(BTBHGPUSceneCelLook, ambient_reflection), "ambient_reflection", -0.2f, BTBH_GPU_SCENE_CEL_AMBIENT},
        {offsetof(BTBHGPUSceneCelLook, rim_color[0]), "rim_color[0]", 1.5f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, rim_color[1]), "rim_color[1]", -1.0f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, rim_color[2]), "rim_color[2]", 2.0f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, rim_strength), "rim_strength", 20.0f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, rim_width), "rim_width", 1.5f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, rim_softness), "rim_softness", 0.75f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, rim_sun_energy), "rim_sun_energy", -1.0f, BTBH_GPU_SCENE_CEL_RIM},
        {offsetof(BTBHGPUSceneCelLook, vibrance), "vibrance", -1.5f, BTBH_GPU_SCENE_CEL_GRADE},
        {offsetof(BTBHGPUSceneCelLook, tone_keep_saturation), "tone_keep_saturation", 1.5f, BTBH_GPU_SCENE_CEL_GRADE},
        {offsetof(BTBHGPUSceneCelLook, tone_shoulder_start), "tone_shoulder_start", 0.96f, BTBH_GPU_SCENE_CEL_GRADE},
    };
    for (size_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        look = defaults;
        float *field = (float *)((unsigned char *)&look + cases[index].offset);
        *field = NAN;
        expect_refused(&look, cases[index].name);
        look.flags = 0u;
        expect_refused(&look, "is not finite");
        *field = INFINITY;
        expect_refused(&look, cases[index].name);
        look = defaults;
        field = (float *)((unsigned char *)&look + cases[index].offset);
        *field = cases[index].bad;
        look.flags = cases[index].bit;
        if (cases[index].bit == BTBH_GPU_SCENE_CEL_HARD_SHADOWS) {
            /* (band_softness: BANDS and SPECULAR check it too.) */
            expect_refused(&look, "band_softness is outside 0..0.5");
            look.flags = BTBH_GPU_SCENE_CEL_BANDS;
            expect_refused(&look, "band_softness is outside 0..0.5");
            look.flags = BTBH_GPU_SCENE_CEL_SPECULAR;
        }
        if (cases[index].offset == offsetof(BTBHGPUSceneCelLook, normal_detail)) {
            expect_refused(&look, "normal_detail is outside 0..1");
            look.flags = BTBH_GPU_SCENE_CEL_AMBIENT;
            expect_refused(&look, "normal_detail is outside 0..1");
            look.flags = BTBH_GPU_SCENE_CEL_BANDS;
        }
        expect_refused(&look, cases[index].name);
        expect_refused(&look, "is outside");
        /* The same value with every other item's bit: ignored. */
        look.flags = BTBH_CEL_PHASE1_BITS & ~cases[index].bit;
        if (cases[index].bit == BTBH_GPU_SCENE_CEL_HARD_SHADOWS) {
            look.flags &= ~(uint32_t)(BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_SPECULAR);
        }
        if (cases[index].offset == offsetof(BTBHGPUSceneCelLook, normal_detail)) {
            look.flags &= ~(uint32_t)(BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_AMBIENT);
        }
        expect_taken(&look);
    }
    /* The ink's fields: finite only (phase 2's ranges come with it). */
    look = defaults;
    look.ink_thickness = -3.0f;
    look.ink_fade_end = 1.0e30f;
    expect_taken(&look);
    look.ink_group_opacity = NAN;
    expect_refused(&look, "ink_group_opacity is not finite");

    /* band_count 0, 2 or 3; the thresholds ascending with three bands only. */
    look = defaults;
    look.band_count = 1u;
    expect_refused(&look, "band_count 1 is not 0, 2 or 3");
    look.band_count = 4u;
    expect_refused(&look, "band_count 4");
    look.flags = BTBH_GPU_SCENE_CEL_RIM;
    expect_taken(&look);
    look = defaults;
    look.band_thresholds[0] = 0.6f;
    look.band_thresholds[1] = 0.4f;
    expect_refused(&look, "band_thresholds[1] is below band_thresholds[0]");
    look.band_count = 0u;
    expect_refused(&look, "band_thresholds[1] is below band_thresholds[0]");
    look.band_count = 2u;
    expect_taken(&look);

    /* ao_steps 1..8 with AO_STEPS; posterize_levels 0 or 2..32 with GRADE. */
    look = defaults;
    look.ao_steps = 0u;
    expect_refused(&look, "ao_steps 0 is outside 1..8");
    look.ao_steps = 9u;
    expect_refused(&look, "ao_steps 9");
    look.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_AO_STEPS;
    expect_taken(&look);
    look = defaults;
    look.posterize_levels = 1u;
    expect_refused(&look, "posterize_levels 1 is not 0 or 2..32");
    look.posterize_levels = 33u;
    expect_refused(&look, "posterize_levels 33");
    look.posterize_levels = 32u;
    expect_taken(&look);
    look.posterize_levels = 33u;
    look.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_GRADE;
    expect_taken(&look);

    /* reserved 0, whatever the bits (four words since 0.45.0). */
    for (int index = 0; index < 4; ++index) {
        look = defaults;
        look.flags = 0u;
        look.reserved[index] = 1u;
        char needle[32];
        (void)snprintf(needle, sizeof(needle), "reserved[%d] is not 0", index);
        expect_refused(&look, needle);
    }

    /* The public setter: a NULL window refused, its report naming it. */
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    assert(btbh_gpu_window_scene_set_cel_look(NULL, &defaults, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(report.result == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "window is NULL") != NULL);
    assert(btbh_gpu_window_scene_set_cel_look(NULL, NULL, NULL) == BTBH_GPU_INVALID_ARGUMENT);
    printf("refusals: phase 2's and unknown bits, each field (finite always, its range with its item's bit), "
           "band_count, the thresholds' order, ao_steps, posterize_levels, reserved, a NULL window\n");
}

static void check_defaults(void) {
    BTBHGPUSceneCelLook look;
    memset(&look, 0xab, sizeof(look));
    btbh_gpu_scene_cel_look_defaults(&look);
    btbh_gpu_scene_cel_look_defaults(NULL);
    assert(look.flags == (uint32_t)(BTBH_GPU_SCENE_CEL_BANDS | BTBH_GPU_SCENE_CEL_SPECULAR |
        BTBH_GPU_SCENE_CEL_AMBIENT | BTBH_GPU_SCENE_CEL_AO_STEPS | BTBH_GPU_SCENE_CEL_RIM | BTBH_GPU_SCENE_CEL_GRADE));
    assert(look.band_count == 3u);
    assert(look.band_thresholds[0] == 0.2f && look.band_thresholds[1] == 0.55f);
    assert(look.band_shades[0] == 0.35f && look.band_shades[1] == 0.7f && look.band_shades[2] == 1.0f);
    assert(look.band_softness == 1.0f / 32.0f && look.normal_detail == 0.3f);
    assert(look.specular_threshold == 0.5f && look.specular_strength == 0.6f);
    assert(look.shadow_tint[0] == 1.0f && look.shadow_tint[1] == 1.0f && look.shadow_tint[2] == 1.0f);
    assert(look.ambient_gradient == 0.25f && look.ambient_reflection == 0.2f && look.ao_steps == 3u);
    assert(look.rim_color[0] == 1.0f && look.rim_color[1] == 1.0f && look.rim_color[2] == 1.0f);
    assert(look.rim_strength == 0.4f && look.rim_width == 0.6f && look.rim_softness == 0.05f);
    assert(look.vibrance == 0.2f && look.tone_keep_saturation == 1.0f && look.tone_shoulder_start == 0.85f);
    assert(look.posterize_levels == 0u);
    assert(look.ink_color[0] == 0.0f && look.ink_color[1] == 0.0f && look.ink_color[2] == 0.0f);
    assert(look.ink_opacity == 0.9f && look.ink_thickness == 1.5f && look.ink_depth_threshold == 0.03f);
    assert(look.ink_crease_degrees == 45.0f && look.ink_fade_start == 120.0f && look.ink_fade_end == 220.0f);
    assert(look.ink_group_stencil == 0u && look.ink_group_opacity == 0.0f && look.ink_group_thickness == 0.0f);
    /* 0.45.0: the highlight full up to roughness 0.5 (decision 24), the rim whatever the sun (decision 26). */
    assert(look.specular_roughness == 0.5f && look.rim_sun_energy == 0.0f);
    for (int index = 0; index < 4; ++index) {
        assert(look.reserved[index] == 0u);
    }
    expect_taken(&look);
    printf("defaults: RFC 0036's starting set (decision 8), taken\n");
}

static bool all_zero(const void *data, size_t size) {
    const unsigned char *bytes = (const unsigned char *)data;
    for (size_t index = 0u; index < size; ++index) {
        if (bytes[index] != 0u) {
            return false;
        }
    }
    return true;
}

static void check_frame_words(void) {
    BTBHGPUCelUniforms words;
    float grade[4];
    /* No look, a zeroed one, or one without a shading bit: zero words, no draw bit (btbh_cel_shading 0). */
    memset(&words, 0xcd, sizeof(words));
    btbh_cel_pack(NULL, 1.8f, &words);
    assert(all_zero(&words, sizeof(words)));
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    look.flags = BTBH_GPU_SCENE_CEL_GRADE;
    assert(btbh_cel_shading(&look) == 0u && btbh_cel_shading(NULL) == 0u);
    memset(&words, 0xcd, sizeof(words));
    btbh_cel_pack(&look, 1.8f, &words);
    assert(all_zero(&words, sizeof(words)));
    assert(btbh_cel_ao_steps(&look) == 0u);

    /* The starting set's words. */
    btbh_gpu_scene_cel_look_defaults(&look);
    btbh_cel_pack(&look, 1.8f, &words);
    assert(words.flags[0] == (look.flags & ~(uint32_t)BTBH_GPU_SCENE_CEL_GRADE));
    assert(words.flags[1] == 0u && words.flags[2] == 0u && words.flags[3] == 0u);
    assert(words.bands[0] == 0.2f && words.bands[1] == 0.55f && words.bands[2] == 1.0f / 32.0f &&
        words.bands[3] == 0.3f);
    assert(words.shades[0] == 0.35f && words.shades[1] == 0.7f && words.shades[2] == 1.0f && words.shades[3] == 0.5f);
    assert(words.tint[0] == 1.0f && words.tint[1] == 1.0f && words.tint[2] == 1.0f && words.tint[3] == 0.6f);
    assert(words.ambient[0] == 0.25f && words.ambient[1] == 0.2f && words.ambient[2] == 3.0f &&
        words.ambient[3] == 0.05f);
    assert(words.rim[0] == 0.4f && words.rim[1] == 0.4f && words.rim[2] == 0.4f && words.rim[3] == 0.6f);
    assert(words.options[0] == 0.0625f && words.options[1] == 0.0f && words.options[2] == 0.0f &&
        words.options[3] == 0.0f);
    assert(btbh_cel_ao_steps(&look) == 3u);

    /* The highlight's knee (decision 24): specular_roughness^4, 0 meaning 0.5. */
    look.specular_roughness = 0.0f;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(words.options[0] == 0.0625f);
    look.specular_roughness = 1.0f;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(words.options[0] == 1.0f);
    look.specular_roughness = 0.8f;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(fabsf(words.options[0] - 0.4096f) < 1.0e-6f);
    /* Clamped to 1 (without SPECULAR the field is unchecked: FLT_MAX packed +inf before the fix round). */
    look.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_SPECULAR;
    look.specular_roughness = FLT_MAX;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(words.options[0] == 1.0f);
    look.specular_roughness = 3.0f;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(words.options[0] == 1.0f);

    /* The rim with the sun (decision 26): rim_sun_energy 0 whatever the sun; else the strength times
       min(1, sun / rim_sun_energy), exactly the same words from that sun up. */
    btbh_gpu_scene_cel_look_defaults(&look);
    btbh_cel_pack(&look, 0.0f, &words);
    assert(words.rim[0] == 0.4f && words.rim[1] == 0.4f && words.rim[2] == 0.4f);
    BTBHGPUCelUniforms unscaled;
    look.rim_sun_energy = 0.0f;
    btbh_cel_pack(&look, 21.0f, &unscaled);
    look.rim_sun_energy = 20.0f;
    btbh_cel_pack(&look, 20.0f, &words);
    assert(memcmp(&words, &unscaled, sizeof(words)) == 0);
    btbh_cel_pack(&look, 21.0f, &words);
    assert(memcmp(&words, &unscaled, sizeof(words)) == 0);
    btbh_cel_pack(&look, 7.0f, &words);
    assert(fabsf(words.rim[0] - 0.4f * 0.35f) < 1.0e-6f && words.rim[0] == words.rim[2] && words.rim[3] == 0.6f);
    btbh_cel_pack(&look, 0.0f, &words);
    assert(words.rim[0] == 0.0f && words.rim[1] == 0.0f && words.rim[2] == 0.0f && words.rim[3] == 0.6f);
    assert(btbh_cel_rim_sun(&look, 10.0f) == 0.5f && btbh_cel_rim_sun(NULL, 0.0f) == 1.0f);
    btbh_gpu_scene_cel_look_defaults(&look);

    /* Two bands: the first threshold twice, the first and last shades (the last twice). The zero values. */
    look.band_count = 2u;
    look.band_thresholds[1] = 0.1f;
    look.band_softness = 0.0f;
    look.rim_width = 0.0f;
    look.rim_softness = 0.0f;
    look.rim_color[0] = 0.5f;
    look.rim_strength = 2.0f;
    look.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_AO_STEPS;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(words.bands[0] == 0.2f && words.bands[1] == 0.2f && words.bands[2] == 1.0f / 32.0f);
    assert(words.shades[0] == 0.35f && words.shades[1] == 1.0f && words.shades[2] == 1.0f);
    assert(words.rim[0] == 1.0f && words.rim[1] == 2.0f && words.rim[3] == 0.6f && words.ambient[3] == 0.05f);
    assert(words.ambient[2] == 0.0f && btbh_cel_ao_steps(&look) == 0u);

    /* The grading: zero without GRADE; vibrance, keep, shoulder, levels with it (PBR Neutral); keep and shoulder 0
       under Reinhard and ACES (decision 21). */
    const uint32_t neutral = (uint32_t)BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    btbh_gpu_scene_cel_look_defaults(&look);
    look.posterize_levels = 6u;
    btbh_cel_grade_pack(&look, neutral, grade);
    assert(grade[0] == 0.2f && grade[1] == 1.0f && grade[2] == 0.85f && grade[3] == 6.0f);
    btbh_cel_grade_pack(&look, (uint32_t)BTBH_GPU_SCENE_TONEMAP_REINHARD, grade);
    assert(grade[0] == 0.2f && grade[1] == 0.0f && grade[2] == 0.0f && grade[3] == 6.0f);
    btbh_cel_grade_pack(&look, (uint32_t)BTBH_GPU_SCENE_TONEMAP_ACES, grade);
    assert(grade[0] == 0.2f && grade[1] == 0.0f && grade[2] == 0.0f && grade[3] == 6.0f);
    /* The tone fields alone grade under PBR Neutral only: the others draw the plain files. */
    look.vibrance = 0.0f;
    look.posterize_levels = 0u;
    assert(btbh_cel_grades(&look, neutral));
    assert(!btbh_cel_grades(&look, (uint32_t)BTBH_GPU_SCENE_TONEMAP_REINHARD));
    assert(!btbh_cel_grades(&look, (uint32_t)BTBH_GPU_SCENE_TONEMAP_ACES));
    look.vibrance = 0.2f;
    assert(btbh_cel_grades(&look, (uint32_t)BTBH_GPU_SCENE_TONEMAP_ACES));
    look.flags &= ~(uint32_t)BTBH_GPU_SCENE_CEL_GRADE;
    memset(grade, 0xcd, sizeof(grade));
    btbh_cel_grade_pack(&look, neutral, grade);
    assert(all_zero(grade, sizeof(grade)) && !btbh_cel_grades(&look, neutral));
    btbh_cel_grade_pack(NULL, neutral, grade);
    assert(all_zero(grade, sizeof(grade)) && !btbh_cel_grades(NULL, neutral));

    /* PBR Neutral's start: the shoulder with GRADE and PBR Neutral only. */
    btbh_gpu_scene_cel_look_defaults(&look);
    assert(btbh_cel_tone_start(&look, BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL) == 0.85f);
    assert(btbh_cel_tone_start(&look, BTBH_GPU_SCENE_TONEMAP_REINHARD) == 0.0f);
    assert(btbh_cel_tone_start(&look, BTBH_GPU_SCENE_TONEMAP_ACES) == 0.0f);
    assert(btbh_cel_tone_start(NULL, BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL) == 0.0f);

    printf("frame words: zero without a shading bit, the band words, two bands, the zero values, the highlight's "
           "knee, the rim with the sun, the grading, the start and the steps with their bits, the tone fields PBR "
           "Neutral's (0 under Reinhard and ACES)\n");
}

static void check_arithmetic(void) {
    BTBHGPUSceneCelLook look;
    btbh_gpu_scene_cel_look_defaults(&look);
    BTBHGPUCelUniforms words;
    btbh_cel_pack(&look, 1.8f, &words);
    float position = -1.0f;
    /* Three bands: each shade inside its band, the positions 0, 0.5 and 1; the edges between. */
    assert(btbh_cel_band(&words, 0.0f, &position) == 0.35f && position == 0.0f);
    assert(btbh_cel_band(&words, 0.1f, &position) == 0.35f && position == 0.0f);
    assert(fabsf(btbh_cel_band(&words, 0.4f, &position) - 0.7f) < 1.0e-6f && position == 0.5f);
    assert(fabsf(btbh_cel_band(&words, 0.9f, &position) - 1.0f) < 1.0e-6f && position == 1.0f);
    assert(fabsf(btbh_cel_band(&words, 1.0f, &position) - 1.0f) < 1.0e-6f && position == 1.0f);
    const float edge = btbh_cel_band(&words, 0.2f, &position);
    assert(edge > 0.35f && edge < 0.7f && position > 0.0f && position < 0.5f);
    /* The band is monotonic in x. */
    float previous = 0.0f;
    for (int step = 0; step <= 1000; ++step) {
        const float value = btbh_cel_band(&words, (float)step / 1000.0f, NULL);
        assert(value >= previous - 1.0e-6f);
        previous = value;
    }
    /* Two bands. */
    look.band_count = 2u;
    look.band_thresholds[0] = 0.5f;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(btbh_cel_band(&words, 0.3f, &position) == 0.35f && position == 0.0f);
    assert(fabsf(btbh_cel_band(&words, 0.7f, &position) - 1.0f) < 1.0e-6f && position == 1.0f);
    /* Thresholds at the ends (R1): the edges stay inside 0..1, so x = 0 is wholly in the darkest band and x = 1 in the
       lit one, at the widest softness too. */
    btbh_gpu_scene_cel_look_defaults(&look);
    look.band_thresholds[0] = 0.0f;
    look.band_thresholds[1] = 1.0f;
    look.band_softness = 0.5f;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(btbh_cel_band(&words, 0.0f, &position) == 0.35f && position == 0.0f);
    assert(fabsf(btbh_cel_band(&words, 1.0f, &position) - 1.0f) < 1.0e-6f && position == 1.0f);
    look.band_thresholds[0] = 0.02f;
    look.band_thresholds[1] = 0.98f;
    look.band_softness = 0.0f;
    btbh_cel_pack(&look, 1.8f, &words);
    assert(btbh_cel_band(&words, 0.0f, &position) == 0.35f && position == 0.0f);
    assert(fabsf(btbh_cel_band(&words, 1.0f, &position) - 1.0f) < 1.0e-6f && position == 1.0f);
    assert(btbh_cel_edge(0.0f, 0.25f, 0.0f) == 0.0f && btbh_cel_edge(0.0f, 0.25f, 0.25f) == 1.0f);
    assert(btbh_cel_edge(1.0f, 0.25f, 1.0f) == 1.0f && btbh_cel_edge(1.0f, 0.25f, 0.75f) == 0.0f);
    assert(fabsf(btbh_cel_edge(0.5f, 0.1f, 0.5f) - 0.5f) < 1.0e-6f);

    /* The highlight's roughness scale (decision 24): full up to the knee (0.5 by default), then (0.5 / roughness)^4,
       a sixteenth at 1; knee 1 every roughness at full (0.44.0's highlight); the roughness clamped to 0.02. */
    btbh_gpu_scene_cel_look_defaults(&look);
    btbh_cel_pack(&look, 1.8f, &words);
    assert(btbh_cel_specular_scale(&words, 0.0f) == 1.0f && btbh_cel_specular_scale(&words, 0.3f) == 1.0f);
    assert(btbh_cel_specular_scale(&words, 0.5f) == 1.0f);
    assert(fabsf(btbh_cel_specular_scale(&words, 0.8f) - 0.0625f / 0.4096f) < 1.0e-6f);
    assert(fabsf(btbh_cel_specular_scale(&words, 1.0f) - 0.0625f) < 1.0e-7f);
    previous = 2.0f;
    for (int step = 0; step <= 100; ++step) {
        const float value = btbh_cel_specular_scale(&words, (float)step / 100.0f);
        assert(value <= previous && value > 0.0f);
        previous = value;
    }
    look.specular_roughness = 1.0f;
    btbh_cel_pack(&look, 1.8f, &words);
    for (int step = 0; step <= 100; ++step) {
        assert(btbh_cel_specular_scale(&words, (float)step / 100.0f) == 1.0f);
    }
    /* Exactly 1 at a knee's own roughness (the word squared twice, as alpha is) and under it; below 1 just past it. */
    for (int step = 2; step <= 100; ++step) {
        look.specular_roughness = (float)step / 100.0f;
        btbh_cel_pack(&look, 1.8f, &words);
        assert(btbh_cel_specular_scale(&words, look.specular_roughness) == 1.0f);
        assert(btbh_cel_specular_scale(&words, look.specular_roughness * 0.99f) == 1.0f);
        assert(btbh_cel_specular_scale(&words, look.specular_roughness * 1.01f) < 1.0f);
    }

    /* The AO steps. */
    assert(btbh_cel_steps(0.37f, 0.0f) == 0.37f);
    assert(btbh_cel_steps(0.0f, 1.0f) == 1.0f && btbh_cel_steps(0.6f, 1.0f) == 1.0f);
    /* The nearest of n levels 1/n .. 1 (N4): the darkest bin floored at 1/n, only 0 reads 0. */
    assert(btbh_cel_steps(0.0f, 3.0f) == 0.0f && btbh_cel_steps(0.01f, 3.0f) == 1.0f / 3.0f);
    assert(btbh_cel_steps(0.2f, 3.0f) == 1.0f / 3.0f && btbh_cel_steps(0.45f, 3.0f) == 1.0f / 3.0f);
    assert(btbh_cel_steps(0.55f, 3.0f) == 2.0f / 3.0f && btbh_cel_steps(0.8f, 3.0f) == 2.0f / 3.0f);
    assert(btbh_cel_steps(0.9f, 3.0f) == 1.0f && btbh_cel_steps(1.0f, 3.0f) == 1.0f);
    assert(btbh_cel_steps(0.3f, 2.0f) == 0.5f && btbh_cel_steps(0.7f, 2.0f) == 0.5f);
    assert(btbh_cel_steps(0.8f, 2.0f) == 1.0f);
    /* The nearest level keeps the mean: over 0..1 the levels' average stays within a hundredth of a half. */
    for (int steps = 2; steps <= 8; ++steps) {
        double sum = 0.0;
        for (int step = 0; step <= 10000; ++step) {
            sum += (double)btbh_cel_steps((float)step / 10000.0f, (float)steps);
        }
        assert(fabs(sum / 10001.0 - 0.5) < 0.5 / (double)(steps * steps) + 0.01);
    }
    for (int steps = 2; steps <= 8; ++steps) {
        float seen[64];
        int count = 0;
        for (int step = 0; step <= 1000; ++step) {
            const float value = btbh_cel_steps((float)step / 1000.0f, (float)steps);
            bool known = false;
            for (int index = 0; index < count; ++index) {
                known = known || seen[index] == value;
            }
            if (!known) {
                seen[count++] = value;
            }
        }
        /* The levels and black at 0 alone. */
        assert(count == steps + 1);
    }

    /* The posterize: at most n values of the colour's value, the hue kept; levels 0 and a value from 1 up as they
       are. */
    for (int levels = 2; levels <= 32; levels += 3) {
        float seen[64];
        int count = 0;
        for (int step = 0; step <= 2000; ++step) {
            const float value = (float)step / 2000.0f;
            float color[3] = {value, value * 0.5f, value * 0.25f};
            btbh_cel_posterize(color, (float)levels);
            const float largest = fmaxf(color[0], fmaxf(color[1], color[2]));
            if (largest > 0.0f) {
                assert(fabsf(color[1] / color[0] - 0.5f) < 1.0e-5f && fabsf(color[2] / color[0] - 0.25f) < 1.0e-5f);
            }
            /* Black only for black; else one of 1/n .. 1 (within a float's rounding). */
            assert((value == 0.0f) == (largest == 0.0f));
            if (value > 0.0f) {
                const float scaled = largest * (float)levels;
                assert(scaled > 0.5f && fabsf(scaled - roundf(scaled)) < 1.0e-4f);
            }
            bool known = false;
            for (int index = 0; index < count; ++index) {
                known = known || fabsf(seen[index] - largest) < 1.0e-6f;
            }
            if (!known) {
                assert(count < 64);
                seen[count++] = largest;
            }
        }
        assert(count <= levels + 1);
    }
    float bright[3] = {1.5f, 0.75f, 0.1f};
    btbh_cel_posterize(bright, 4.0f);
    assert(bright[0] == 1.5f && bright[1] == 0.75f && bright[2] == 0.1f);
    float untouched[3] = {0.3f, 0.2f, 0.1f};
    btbh_cel_posterize(untouched, 0.0f);
    assert(untouched[0] == 0.3f && untouched[1] == 0.2f && untouched[2] == 0.1f);

    /* The vibrance: grey stays grey, a fully saturated colour stays, a dull one moves away from its luma. */
    for (int step = 0; step <= 10; ++step) {
        const float value = (float)step / 10.0f;
        float grey[3] = {value, value, value};
        btbh_cel_vibrance(grey, 0.7f);
        assert(fabsf(grey[0] - value) < 1.0e-6f && fabsf(grey[1] - value) < 1.0e-6f &&
            fabsf(grey[2] - value) < 1.0e-6f);
    }
    float red[3] = {0.8f, 0.0f, 0.0f};
    btbh_cel_vibrance(red, 0.7f);
    assert(red[0] == 0.8f && red[1] == 0.0f && red[2] == 0.0f);
    float dull[3] = {0.5f, 0.4f, 0.4f};
    const float luma = 0.2126f * dull[0] + 0.7152f * dull[1] + 0.0722f * dull[2];
    btbh_cel_vibrance(dull, 0.5f);
    assert(dull[0] - luma > 0.5f - luma && luma - dull[1] > luma - 0.4f);
    printf("arithmetic: the bands, two bands, thresholds at 0 and 1, the highlight's roughness scale, the AO steps "
           "(1/n .. 1), the posterize (1/n .. 1, black only for black, the hue kept), the vibrance (grey kept)\n");
}

static void check_hdr_knee(void) {
    float knee = 0.0f;
    float shoulder = 0.0f;
    float knee_start = 0.0f;
    float shoulder_start = 0.0f;
    /* Start 0: the tone mapper's own knee, as before. */
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, &knee, &shoulder);
    btbh_hdr_resolve_tone_start(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &knee_start,
        &shoulder_start);
    assert(knee == knee_start && shoulder == shoulder_start);
    /* The shoulder moved to 0.85: the knee's output follows it, so its input is further up the curve, where the moved
       curve reaches 0.85. */
    btbh_hdr_resolve_tone_start(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 4.0f, 0.85f, 0.0f, 0.0f, 0.0f, 0.0f, &knee_start,
        &shoulder_start);
    assert(knee_start > knee && shoulder_start > shoulder);
    assert(btbh_hdr_knee_output_start(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 0.0f, 0.85f) == 0.85f);
    assert(fabsf(btbh_hdr_tone_curve_start(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 4.0f, knee_start, 0.85f) - 0.85f) < 1.0e-4f);
    /* Below the start the moved curve is the curve. */
    assert(btbh_hdr_tone_curve_start(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 4.0f, 0.5f, 0.85f) ==
        btbh_hdr_tone_curve(BTBH_HDR_TONEMAP_PBR_NEUTRAL, 4.0f, 0.5f));
    /* The other tone mappers ignore it. */
    btbh_hdr_resolve_tone(BTBH_HDR_TONEMAP_ACES, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, &knee, &shoulder);
    btbh_hdr_resolve_tone_start(BTBH_HDR_TONEMAP_ACES, 4.0f, 0.85f, 0.0f, 0.0f, 0.0f, 0.0f, &knee_start,
        &shoulder_start);
    assert(knee == knee_start && shoulder == shoulder_start);
    printf("hdr knee: PBR Neutral's follows the shoulder, 0 as before, the others unmoved\n");
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    check_refusals();
    check_defaults();
    check_frame_words();
    check_arithmetic();
    check_hdr_knee();
    printf("btbh_gpu_cel_test: ok\n");
    return 0;
}
