#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef BTBH_PRODUCTION_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_LIFT_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_LIFT_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_TABLE_LIFT_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_TABLE_LIFT_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_ANIMATED_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_ANIMATED_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_SHADOW_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_SHADOW_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_ANIMATED_SHADOW_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_ANIMATED_SHADOW_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_2D_SHADOW_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_2D_SHADOW_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_UNSHADOWED_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_UNSHADOWED_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#if !defined(BTBH_PRODUCTION_PARTICLE_LIT_FRAGMENT_REFLECTION_PATH) ||     !defined(BTBH_PRODUCTION_PARTICLE_LIT_2D_SHADOW_FRAGMENT_REFLECTION_PATH) ||     !defined(BTBH_PRODUCTION_PARTICLE_LIT_UNSHADOWED_FRAGMENT_REFLECTION_PATH)
#error "the lit particle's reflection paths must be defined"
#endif
#ifndef BTBH_PRODUCTION_TRANSMITTANCE_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_TRANSMITTANCE_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_TRANSMITTANCE_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_TRANSMITTANCE_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_UNLIT_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_UNLIT_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_MATERIAL_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_MATERIAL_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_2D_SHADOW_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_2D_SHADOW_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_UNSHADOWED_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_UNSHADOWED_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_COVER_FRAGMENT_REFLECTION_PATH
#error "the cover variants' reflection paths (RFC 0020) must be defined"
#endif
#ifndef BTBH_PRODUCTION_SSAO_REFLECTION_PATH
#error "BTBH_PRODUCTION_SSAO_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_SSAO_DENOISE_REFLECTION_PATH
#error "BTBH_PRODUCTION_SSAO_DENOISE_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_SSAO_RESOLVE_REFLECTION_PATH
#error "BTBH_PRODUCTION_SSAO_RESOLVE_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HBAO_REFLECTION_PATH
#error "BTBH_PRODUCTION_HBAO_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HBAO_DENOISE_REFLECTION_PATH
#error "BTBH_PRODUCTION_HBAO_DENOISE_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HBAO_RESOLVE_REFLECTION_PATH
#error "BTBH_PRODUCTION_HBAO_RESOLVE_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_SOURCE_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_SOURCE_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_SOURCE_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_SOURCE_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_DIRECT_LIGHT_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_DIRECT_LIGHT_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_DIRECT_LIGHT_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_DIRECT_LIGHT_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_ANIMATED_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_ANIMATED_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_MATERIAL_SOURCE_FRAGMENT_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_MATERIAL_SOURCE_FRAGMENT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_TRACE_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_TRACE_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_MERGE_UP_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_MERGE_UP_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_MERGE_DOWN_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_MERGE_DOWN_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_REPROJECT_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_REPROJECT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_FINISH_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_FINISH_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_BLUR_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_BLUR_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_RESOLVE_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_RESOLVE_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_HRC_RECONSTRUCT_REFLECTION_PATH
#error "BTBH_PRODUCTION_HRC_RECONSTRUCT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_RC_COMPOSE_REFLECTION_PATH
#error "BTBH_PRODUCTION_RC_COMPOSE_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_LUT_REFLECTION_PATH
#error "BTBH_PRODUCTION_LUT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_CAS_REFLECTION_PATH
#error "BTBH_PRODUCTION_CAS_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_TILT_SHIFT_REFLECTION_PATH
#error "BTBH_PRODUCTION_TILT_SHIFT_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_POST_REFLECTION_PATH
#error "BTBH_PRODUCTION_POST_REFLECTION_PATH must be defined"
#endif
#ifndef BTBH_PRODUCTION_SHADER_OUTPUT_DIR
#error "BTBH_PRODUCTION_SHADER_OUTPUT_DIR must be defined"
#endif

static int require_text(const char *path, const char *needle)
{
    FILE *file = fopen(path, "rb");
    char *text;
    long size;
    int found;

    if (file == NULL ||
        fseek(file, 0, SEEK_END) != 0 ||
        (size = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "missing Phase 2 shader artifact: %s\n", path);
        if (file != NULL) {
            fclose(file);
        }
        return 0;
    }
    text = (char *)malloc((size_t)size + 1u);
    if (text == NULL ||
        fread(text, 1u, (size_t)size, file) != (size_t)size) {
        free(text);
        fclose(file);
        return 0;
    }
    fclose(file);
    text[size] = '\0';
    found = strstr(text, needle) != NULL;
    if (!found) {
        fprintf(stderr, "%s does not contain: %s\n", path, needle);
    }
    free(text);
    return found;
}

/* 1 when the artifact exists and doesn't contain `needle`. */
static int forbid_text(const char *path, const char *needle)
{
    FILE *file = fopen(path, "rb");
    char *text;
    long size;
    int found;

    if (file == NULL ||
        fseek(file, 0, SEEK_END) != 0 ||
        (size = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "missing Phase 2 shader artifact: %s\n", path);
        if (file != NULL) {
            fclose(file);
        }
        return 0;
    }
    text = (char *)malloc((size_t)size + 1u);
    if (text == NULL ||
        fread(text, 1u, (size_t)size, file) != (size_t)size) {
        free(text);
        fclose(file);
        return 0;
    }
    fclose(file);
    text[size] = '\0';
    found = strstr(text, needle) != NULL;
    if (found) {
        fprintf(stderr, "%s contains: %s\n", path, needle);
    }
    free(text);
    return !found;
}

/* RFC 0026 (0.28.0): the FX card's eight files (production_model_unlit_fx*.frag, the full ones and the lean cut's) have
   the samplers and blocks of the fast unlit file each mirrors (3 and 2; _soft 4 and 3; _volumes 8 and 3; _soft_volumes
   9 and 4), the ramp in the emission's place (t1, s1), and their MSL gives every texture, sampler and buffer its own
   index: 0 to n - 1, none past. 1 when they do. */
static int check_fx_card_files(void)
{
    static const struct {
        const char *suffix;
        int samplers;
        int blocks;
    } variants[4] = {
        { "", 3, 2 },
        { "_soft", 4, 3 },
        { "_volumes", 8, 3 },
        { "_soft_volumes", 9, 4 },
    };
    for (int lean = 0; lean < 2; ++lean) {
        for (int variant = 0; variant < 4; ++variant) {
            char reflection[1024];
            char msl[1024];
            char needle[128];
            (void)snprintf(reflection, sizeof(reflection), "%s/production_model_unlit_fx%s%s.frag.json",
                BTBH_PRODUCTION_SHADER_OUTPUT_DIR, lean ? "_lean" : "", variants[variant].suffix);
            (void)snprintf(msl, sizeof(msl), "%s/production_model_unlit_fx%s%s.frag.msl",
                BTBH_PRODUCTION_SHADER_OUTPUT_DIR, lean ? "_lean" : "", variants[variant].suffix);
            (void)snprintf(needle, sizeof(needle), "\"samplers\": %d, \"storage_textures\": 0, \"storage_buffers\": 0, "
                "\"uniform_buffers\": %d", variants[variant].samplers, variants[variant].blocks);
            if (!require_text(reflection, needle) ||
                !require_text(msl, "fx_ramp_texture [[texture(1)]]") ||
                !require_text(msl, "fx_ramp_sampler [[sampler(1)]]") ||
                !forbid_text(msl, "emission_texture")) {
                return 0;
            }
            for (int index = 0; index <= variants[variant].samplers; ++index) {
                char texture[32];
                char sampler[32];
                (void)snprintf(texture, sizeof(texture), "[[texture(%d)]]", index);
                (void)snprintf(sampler, sizeof(sampler), "[[sampler(%d)]]", index);
                const int present = index < variants[variant].samplers;
                if (present ? !require_text(msl, texture) || !require_text(msl, sampler)
                            : !forbid_text(msl, texture) || !forbid_text(msl, sampler)) {
                    return 0;
                }
            }
            for (int index = 0; index <= variants[variant].blocks; ++index) {
                char buffer[32];
                (void)snprintf(buffer, sizeof(buffer), "[[buffer(%d)]]", index);
                if (index < variants[variant].blocks ? !require_text(msl, buffer) : !forbid_text(msl, buffer)) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

/* The whole of a text artifact (NUL-terminated, malloc'd), or NULL. */
static char *read_text(const char *path)
{
    FILE *file = fopen(path, "rb");
    long size;
    char *text;

    if (file == NULL ||
        fseek(file, 0, SEEK_END) != 0 ||
        (size = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "missing Phase 2 shader artifact: %s\n", path);
        if (file != NULL) {
            fclose(file);
        }
        return NULL;
    }
    text = (char *)malloc((size_t)size + 1u);
    if (text == NULL || fread(text, 1u, (size_t)size, file) != (size_t)size) {
        free(text);
        fclose(file);
        return NULL;
    }
    fclose(file);
    text[size] = '\0';
    return text;
}

/* RFC 0028 (0.31.0): the height fade's fifteen scene files (twenty since 0.36.0, RFC 0032's five) read nothing new:
   each one's reflection (samplers, blocks, inputs, outputs) is its sibling's to the byte, and each takes the custom
   floats flat (its MSL's user(locn5) flat;
   the sibling's interpolated, as before). The prepass's production_prepass_fade.frag has no sampler and one block,
   reads the scene vertex shaders' world position and custom floats at locations 2 and 5 (TEXCOORD2, TEXCOORD5; the
   custom floats flat), writes no colour, and its MSL takes the block at buffer 0 and those inputs at user(locn2) and
   user(locn5), no texture. 1 when they do. */
static int check_height_fade_files(void)
{
    static const char *const siblings[20] = {
        "production_model", "production_model_2d_shadows", "production_model_unshadowed", "production_model_rc",
        "production_model_rc_2d_shadows", "production_model_rc_unshadowed", "production_model_cover",
        "production_model_cover_2d_shadows", "production_model_cover_unshadowed", "production_model_cover_rc",
        "production_model_cover_rc_2d_shadows", "production_model_cover_rc_unshadowed", "production_model_lean",
        "production_model_lean_spot", "production_model_lean_unshadowed",
        "production_model_lean_spot_targets", "production_model_lean_lamps", "production_model_lean_spot_lamps",
        "production_model_lean_unshadowed_lamps", "production_model_lean_spot_targets_lamps",
    };
    for (int index = 0; index < 20; ++index) {
        char sibling_path[1024];
        char fade_path[1024];
        (void)snprintf(sibling_path, sizeof(sibling_path), "%s/%s.frag.json", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            siblings[index]);
        (void)snprintf(fade_path, sizeof(fade_path), "%s/%s_fade.frag.json", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            siblings[index]);
        char *sibling = read_text(sibling_path);
        char *fade = read_text(fade_path);
        const int same = sibling != NULL && fade != NULL && strcmp(sibling, fade) == 0;
        if (!same) {
            fprintf(stderr, "%s's reflection isn't its sibling's\n", fade_path);
        }
        free(sibling);
        free(fade);
        if (!same) {
            return 0;
        }
        char sibling_msl[1024];
        char fade_msl[1024];
        (void)snprintf(sibling_msl, sizeof(sibling_msl), "%s/%s.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            siblings[index]);
        (void)snprintf(fade_msl, sizeof(fade_msl), "%s/%s_fade.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            siblings[index]);
        if (!require_text(fade_msl, "in_var_TEXCOORD5 [[user(locn5), flat]]") ||
            !require_text(sibling_msl, "in_var_TEXCOORD5 [[user(locn5)]]")) {
            return 0;
        }
    }
    char reflection[1024];
    char msl[1024];
    (void)snprintf(reflection, sizeof(reflection), "%s/production_prepass_fade.frag.json",
        BTBH_PRODUCTION_SHADER_OUTPUT_DIR);
    (void)snprintf(msl, sizeof(msl), "%s/production_prepass_fade.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR);
    return require_text(reflection,
               "\"samplers\": 0, \"storage_textures\": 0, \"storage_buffers\": 0, \"uniform_buffers\": 1") &&
        require_text(reflection, "\"name\": \"in.var.TEXCOORD2\", \"type\": \"float3\", \"location\": 2") &&
        require_text(reflection, "\"name\": \"in.var.TEXCOORD5\", \"type\": \"float4\", \"location\": 5") &&
        require_text(reflection, "\"outputs\": []") &&
        require_text(msl, "[[user(locn2)]]") &&
        require_text(msl, "[[user(locn5), flat]]") &&
        require_text(msl, "[[buffer(0)]]") &&
        forbid_text(msl, "[[buffer(1)]]") &&
        forbid_text(msl, "[[texture(");
}

/* RFC 0036 (0.44.0, decision 19): the cel look's words in fragment slot 3 of the 24 _cel twins of the full scene files
   (the twelve and their _fade siblings: four uniform blocks, SurfaceCover with cel_flags, the cover's samplers as the
   file they twin), and in none of the files they twin (0.43.0's: three blocks, four with the cover), the _flow twins
   (three blocks) or the lean files (byte for byte 0.43.0's); the grading's in the post tail's six twins and the AO
   steps' in the resolves' two, not in the files they twin. */
static int check_cel_files(void)
{
    static const char *const full[12] = {
        "production_model", "production_model_2d_shadows", "production_model_unshadowed", "production_model_rc",
        "production_model_rc_2d_shadows", "production_model_rc_unshadowed", "production_model_cover",
        "production_model_cover_2d_shadows", "production_model_cover_unshadowed", "production_model_cover_rc",
        "production_model_cover_rc_2d_shadows", "production_model_cover_rc_unshadowed",
    };
    for (int index = 0; index < 24; ++index) {
        const char *fade = index >= 12 ? "_fade" : "";
        const char *stem = full[index % 12];
        const int cover = (index % 12) >= 6;
        char reflection[1024];
        char msl[1024];
        (void)snprintf(reflection, sizeof(reflection), "%s/%s_cel%s.frag.json", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            stem, fade);
        (void)snprintf(msl, sizeof(msl), "%s/%s_cel%s.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR, stem, fade);
        if (!require_text(reflection, "\"uniform_buffers\": 4") || !require_text(msl, "uint4 cel_flags;") ||
            !require_text(msl, "float4 cel_rim;") ||
            (cover ? !require_text(msl, "cover_color_roughness") : !forbid_text(msl, "cover_color_roughness"))) {
            return 0;
        }
        char plain_reflection[1024];
        char plain_msl[1024];
        (void)snprintf(plain_reflection, sizeof(plain_reflection), "%s/%s%s.frag.json",
            BTBH_PRODUCTION_SHADER_OUTPUT_DIR, stem, fade);
        (void)snprintf(plain_msl, sizeof(plain_msl), "%s/%s%s.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR, stem,
            fade);
        if (!require_text(plain_reflection, cover ? "\"uniform_buffers\": 4" : "\"uniform_buffers\": 3") ||
            !forbid_text(plain_msl, "cel_flags")) {
            return 0;
        }
    }
    static const char *const flow[6] = {
        "production_model_flow", "production_model_2d_shadows_flow", "production_model_unshadowed_flow",
        "production_model_rc_flow", "production_model_rc_2d_shadows_flow", "production_model_rc_unshadowed_flow",
    };
    for (int index = 0; index < 6; ++index) {
        char reflection[1024];
        char msl[1024];
        (void)snprintf(reflection, sizeof(reflection), "%s/%s.frag.json", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            flow[index]);
        (void)snprintf(msl, sizeof(msl), "%s/%s.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR, flow[index]);
        if (!require_text(reflection, "\"uniform_buffers\": 3") || !forbid_text(msl, "cel_flags")) {
            return 0;
        }
    }
    static const char *const lean[10] = {
        "production_model_lean", "production_model_lean_spot", "production_model_lean_unshadowed",
        "production_model_lean_spot_targets", "production_model_lean_lamps", "production_model_lean_spot_lamps",
        "production_model_lean_unshadowed_lamps", "production_model_lean_spot_targets_lamps",
        "production_model_lean_lamps_fade", "production_model_lean_spot_targets_lamps_fade",
    };
    for (int index = 0; index < 10; ++index) {
        char msl[1024];
        (void)snprintf(msl, sizeof(msl), "%s/%s.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR, lean[index]);
        if (!forbid_text(msl, "cel_flags")) {
            return 0;
        }
    }
    /* The grading's and the AO steps' twins: the post tail's six declare cel_grade, the SSAO resolve's ao_resolve and
       the HBAO resolve's twin reads hbao_options.z; the files they twin declare neither (0.43.0's). */
    static const char *const tail[8][2] = {
        {"production_post", "cel_grade"}, {"production_post_hdr", "cel_grade"}, {"production_lut", "cel_grade"},
        {"production_lut_hdr", "cel_grade"}, {"production_tilt_shift", "cel_grade"},
        {"production_tilt_shift_hdr", "cel_grade"}, {"production_ssao_resolve", "ao_resolve"},
        {"production_hbao_resolve", "hbao_options.z"},
    };
    for (int index = 0; index < 8; ++index) {
        char reflection[1024];
        char msl[1024];
        char plain_msl[1024];
        (void)snprintf(reflection, sizeof(reflection), "%s/%s_cel.frag.json", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            tail[index][0]);
        (void)snprintf(msl, sizeof(msl), "%s/%s_cel.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR, tail[index][0]);
        (void)snprintf(plain_msl, sizeof(plain_msl), "%s/%s.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            tail[index][0]);
        if (!require_text(reflection, "\"uniform_buffers\": 1") || !require_text(msl, tail[index][1]) ||
            !forbid_text(plain_msl, tail[index][1])) {
            return 0;
        }
    }
    return 1;
}

/* RFC 0037 (0.44.0): the soft fade's block in fragment slot 3 of the six _soft twins of the plain and cascades scene
   files (four uniform blocks, SoftFade with soft_fade_options; the samplers of the file they twin, the scene's distance
   in the world detail's albedo slot), and in none of the files they twin (three blocks, as 0.43.0's). */
static int check_soft_files(void)
{
    static const char *const stems[6] = {
        "production_model", "production_model_2d_shadows", "production_model_unshadowed", "production_model_rc",
        "production_model_rc_2d_shadows", "production_model_rc_unshadowed",
    };
    for (int index = 0; index < 6; ++index) {
        char reflection[1024];
        char msl[1024];
        char plain_reflection[1024];
        char plain_msl[1024];
        (void)snprintf(reflection, sizeof(reflection), "%s/%s_soft.frag.json", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            stems[index]);
        (void)snprintf(msl, sizeof(msl), "%s/%s_soft.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR, stems[index]);
        (void)snprintf(plain_reflection, sizeof(plain_reflection), "%s/%s.frag.json",
            BTBH_PRODUCTION_SHADER_OUTPUT_DIR, stems[index]);
        (void)snprintf(plain_msl, sizeof(plain_msl), "%s/%s.frag.msl", BTBH_PRODUCTION_SHADER_OUTPUT_DIR,
            stems[index]);
        if (!require_text(reflection, "\"uniform_buffers\": 4") || !require_text(msl, "soft_fade_options") ||
            !require_text(plain_reflection, "\"uniform_buffers\": 3") || !forbid_text(plain_msl, "soft_fade")) {
            return 0;
        }
        char *soft = read_text(reflection);
        char *plain = read_text(plain_reflection);
        const char *soft_samplers = soft != NULL ? strstr(soft, "\"samplers\": ") : NULL;
        const char *plain_samplers = plain != NULL ? strstr(plain, "\"samplers\": ") : NULL;
        const int same = soft_samplers != NULL && plain_samplers != NULL &&
            strtol(soft_samplers + 12, NULL, 10) == strtol(plain_samplers + 12, NULL, 10);
        if (!same) {
            fprintf(stderr, "%s's samplers aren't those of the file it twins\n", reflection);
        }
        free(soft);
        free(plain);
        if (!same) {
            return 0;
        }
    }
    return 1;
}

int main(void)
{
    if (!check_fx_card_files()) {
        return 1;
    }
    if (!check_height_fade_files()) {
        return 1;
    }
    if (!check_cel_files()) {
        return 1;
    }
    if (!check_soft_files()) {
        return 1;
    }
    if (!require_text(
            BTBH_PRODUCTION_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD6\", \"type\": \"float4\", \"location\": 4"
        ) ||
        /* RFC 0009: the table's static vertex shader reads the joint slot's first float after the tangent, at
           location 5 (0..4 as in 0.7.0), and passes the index in the flat animated_model (location 8).
           production_model.vert, the animated one and the scene fragment shader read and pass on what 0.7.0's
           did: no location 5, no output or input of its own for the index. */
        !require_text(
            BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD6\", \"type\": \"float4\", \"location\": 4"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD7\", \"type\": \"float\", \"location\": 5"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH,
            "\"name\": \"out.var.TEXCOORD8\", \"type\": \"float\", \"location\": 8"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH,
            "TEXCOORD11"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD7\""
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_VERTEX_REFLECTION_PATH,
            "TEXCOORD11"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_ANIMATED_VERTEX_REFLECTION_PATH,
            "TEXCOORD11"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH,
            "TEXCOORD11"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD8\", \"type\": \"float\", \"location\": 8"
        ) ||
        !require_text(
            BTBH_PRODUCTION_ANIMATED_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD6\", \"type\": \"float4\", \"location\": 6"
        ) ||
        !require_text(
            BTBH_PRODUCTION_SHADOW_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_SHADOW_VERTEX_REFLECTION_PATH,
            "\"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH,
            "\"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD1\", \"type\": \"float4\", \"location\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD2\", \"type\": \"float4\", \"location\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD3\", \"type\": \"float4\", \"location\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD4\", \"type\": \"float4\", \"location\": 4"
        ) ||
        !require_text(
            BTBH_PRODUCTION_ANIMATED_SHADOW_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_ANIMATED_SHADOW_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD4\", \"type\": \"float4\", \"location\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_ANIMATED_SHADOW_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD5\", \"type\": \"float4\", \"location\": 3"
        ) ||
        /* RFC 0013 phase 2 (0.14.0): the shadowed variants' last sampler is the particle transmittance map (the full
           variant's 16th, SDL's last). */
        !require_text(
            BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 16"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH,
            "\"location\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_2D_SHADOW_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 15"
        ) ||
        !require_text(
            BTBH_PRODUCTION_UNSHADOWED_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 10"
        ) ||
        !require_text(
            BTBH_PRODUCTION_UNLIT_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_MATERIAL_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 16"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_2D_SHADOW_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 15"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_UNSHADOWED_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 10"
        ) ||
        !require_text(
            BTBH_PRODUCTION_SSAO_REFLECTION_PATH,
            "\"samplers\": 2, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_SSAO_DENOISE_REFLECTION_PATH,
            "\"samplers\": 3, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_SSAO_RESOLVE_REFLECTION_PATH,
            "\"samplers\": 7, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HBAO_REFLECTION_PATH,
            "\"samplers\": 2, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HBAO_DENOISE_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HBAO_RESOLVE_REFLECTION_PATH,
            "\"samplers\": 6, \"storage_textures\": 0"
        ) ||
        /* RFC 0010: the emitters' records and their tops. */
        !require_text(
            BTBH_PRODUCTION_RC_SOURCE_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_SOURCE_VERTEX_REFLECTION_PATH,
            "\"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_SOURCE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 0, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_VERTEX_REFLECTION_PATH,
            "\"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 0, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_DIRECT_LIGHT_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_DIRECT_LIGHT_VERTEX_REFLECTION_PATH,
            "\"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_DIRECT_LIGHT_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_ANIMATED_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH,
            "\"storage_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_MATERIAL_SOURCE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 3, \"storage_textures\": 0"
        ) ||
        /* RFC 0007: the dig mask's placement is the fragment stage's second uniform buffer (RFC 0008: with the
           world detail's after it, in the scene shaders; the scene shaders' samplers above end with the dig mask,
           the world detail's three and RFC 0009's table array). RFC 0009: the table's entries are the scene
           shaders' third; the fast unlit and RC source shaders keep two. RFC 0020 (0.18.0): the scene shaders keep
           three; their cover variants add the cover's block as the fourth, with the same samplers. RFC 0036 (0.44.0):
           the _cel twins have the fourth, the cover's part then the cel look's words (check_cel_files). */
        !require_text(
            BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH,
            "\"uniform_buffers\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_UNLIT_FRAGMENT_REFLECTION_PATH,
            "\"uniform_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_MATERIAL_SOURCE_FRAGMENT_REFLECTION_PATH,
            "\"uniform_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_2D_SHADOW_FRAGMENT_REFLECTION_PATH,
            "\"uniform_buffers\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_UNSHADOWED_FRAGMENT_REFLECTION_PATH,
            "\"uniform_buffers\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_MATERIAL_FRAGMENT_REFLECTION_PATH,
            "\"uniform_buffers\": 3"
        ) ||
        !require_text(BTBH_PRODUCTION_COVER_FRAGMENT_REFLECTION_PATH, "\"samplers\": 16") ||
        !require_text(BTBH_PRODUCTION_COVER_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 4") ||
        !require_text(BTBH_PRODUCTION_COVER_2D_SHADOW_FRAGMENT_REFLECTION_PATH, "\"samplers\": 15") ||
        !require_text(BTBH_PRODUCTION_COVER_2D_SHADOW_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 4") ||
        !require_text(BTBH_PRODUCTION_COVER_UNSHADOWED_FRAGMENT_REFLECTION_PATH, "\"samplers\": 10") ||
        !require_text(BTBH_PRODUCTION_COVER_UNSHADOWED_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 4") ||
        !require_text(BTBH_PRODUCTION_COVER_RC_FRAGMENT_REFLECTION_PATH, "\"samplers\": 16") ||
        !require_text(BTBH_PRODUCTION_COVER_RC_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 4") ||
        !require_text(BTBH_PRODUCTION_COVER_RC_2D_SHADOW_FRAGMENT_REFLECTION_PATH, "\"samplers\": 15") ||
        !require_text(BTBH_PRODUCTION_COVER_RC_2D_SHADOW_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 4") ||
        !require_text(BTBH_PRODUCTION_COVER_RC_UNSHADOWED_FRAGMENT_REFLECTION_PATH, "\"samplers\": 10") ||
        !require_text(BTBH_PRODUCTION_COVER_RC_UNSHADOWED_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 4") ||
        /* RFC 0022 (0.24.0): the lean files' own list (btbh_gpu_scene_lean_sampler_count): the first five, the sun's
           or the spot's map through the comparison sampler, the dig mask, and (since 0.25.0) the baked surface detail;
           7 unshadowed. They read the material's block
           and the batch's (the dig mask's), not the world-detail table's. _lean_spot writes SV_Target0 alone, the
           others all six. */
        !require_text(BTBH_PRODUCTION_LEAN_FRAGMENT_REFLECTION_PATH, "\"samplers\": 8, \"storage_textures\": 0") ||
        !require_text(BTBH_PRODUCTION_LEAN_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 2") ||
        !require_text(BTBH_PRODUCTION_LEAN_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_FRAGMENT_REFLECTION_PATH, "\"samplers\": 8, \"storage_textures\": 0") ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 2") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_FRAGMENT_REFLECTION_PATH,
            "\"outputs\": [{ \"name\": \"out.var.SV_Target0\", \"type\": \"float4\", \"location\": 0 }] }"
        ) ||
        !require_text(
            BTBH_PRODUCTION_LEAN_UNSHADOWED_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 7, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_UNSHADOWED_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 2") ||
        !require_text(BTBH_PRODUCTION_LEAN_UNSHADOWED_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        /* RFC 0032 (0.36.0): the lamp twins and _lean_spot_targets read their base set's list and blocks;
           _lean_spot_targets and its twin write all six targets, _lean_spot_lamps SV_Target0 alone, as _lean_spot.
           RFC 0033 phase 3 (0.39.0): the lamp twins read a third block, their own lights (LeanLights, in the slot of
           the world-detail table, which no lean file reads); before, the lamps rode the material's block. */
        !require_text(
            BTBH_PRODUCTION_LEAN_LAMPS_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_LAMPS_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 3") ||
        !require_text(BTBH_PRODUCTION_LEAN_LAMPS_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 3") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FRAGMENT_REFLECTION_PATH,
            "\"outputs\": [{ \"name\": \"out.var.SV_Target0\", \"type\": \"float4\", \"location\": 0 }] }"
        ) ||
        !require_text(
            BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 7, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 3") ||
        !require_text(BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_TARGETS_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_TARGETS_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 2") ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_TARGETS_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 3") ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        /* (The 0.39.0 review's N5: their _fade twins the same, since the renderer makes every twin's pipeline with
           three uniform buffers.) */
        !require_text(
            BTBH_PRODUCTION_LEAN_LAMPS_FADE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_LAMPS_FADE_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 3") ||
        !require_text(BTBH_PRODUCTION_LEAN_LAMPS_FADE_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FADE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FADE_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 3") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FADE_FRAGMENT_REFLECTION_PATH,
            "\"outputs\": [{ \"name\": \"out.var.SV_Target0\", \"type\": \"float4\", \"location\": 0 }] }"
        ) ||
        !require_text(
            BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FADE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 7, \"storage_textures\": 0"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FADE_FRAGMENT_REFLECTION_PATH, "\"uniform_buffers\": 3") ||
        !require_text(BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FADE_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FADE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FADE_FRAGMENT_REFLECTION_PATH,
            "\"uniform_buffers\": 3"
        ) ||
        !require_text(BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FADE_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target5") ||
        /* RFC 0022 phase 2 (0.25.0): the lean surface detail's bake, as btbh_gpu_scene_lean_detail_bake loads it: no
           sampler, one uniform block (its 32 bytes of controls), one target. */
        !require_text(
            BTBH_PRODUCTION_DETAIL_BAKE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 0, \"storage_textures\": 0, \"storage_buffers\": 0, \"uniform_buffers\": 1"
        ) ||
        !require_text(BTBH_PRODUCTION_DETAIL_BAKE_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target0") ||
        !forbid_text(BTBH_PRODUCTION_DETAIL_BAKE_FRAGMENT_REFLECTION_PATH, "out.var.SV_Target1") ||
        /* RFC 0010: the trace's and the finish's last texture is the sources' tops. */
        !require_text(
            BTBH_PRODUCTION_HRC_TRACE_REFLECTION_PATH,
            "\"samplers\": 4"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_MERGE_UP_REFLECTION_PATH,
            "\"samplers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_MERGE_DOWN_REFLECTION_PATH,
            "\"samplers\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_REPROJECT_REFLECTION_PATH,
            "\"samplers\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_REPROJECT_REFLECTION_PATH,
            "\"readwrite_storage_textures\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_FINISH_REFLECTION_PATH,
            "\"samplers\": 5"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_BLUR_REFLECTION_PATH,
            "\"samplers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_RESOLVE_REFLECTION_PATH,
            "\"samplers\": 8"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_RESOLVE_REFLECTION_PATH,
            "\"readwrite_storage_textures\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_RECONSTRUCT_REFLECTION_PATH,
            "\"samplers\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_HRC_RECONSTRUCT_REFLECTION_PATH,
            "\"readwrite_storage_textures\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_RC_COMPOSE_REFLECTION_PATH,
            "\"samplers\": 8, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_LUT_REFLECTION_PATH,
            "\"samplers\": 2, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_CAS_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TILT_SHIFT_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_POST_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0"
        ) ||
        !require_text(
            BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD4\""
        ) ||
        /* RFC 0012: the lifted static vertex shaders take the heightfield (one sampler), the instances and their
           motions (two storage buffers) and the lift's block (a second uniform buffer); their inputs and outputs are
           their bases' (the table's index at location 5 in the table's). production_model.vert takes none of it. */
        !require_text(
            BTBH_PRODUCTION_LIFT_VERTEX_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0, \"storage_buffers\": 2, \"uniform_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TABLE_LIFT_VERTEX_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0, \"storage_buffers\": 2, \"uniform_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_VERTEX_REFLECTION_PATH,
            "\"samplers\": 0, \"storage_textures\": 0, \"storage_buffers\": 2, \"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH,
            "\"samplers\": 0, \"storage_textures\": 0, \"storage_buffers\": 2, \"uniform_buffers\": 1"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_LIFT_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD7\""
        ) ||
        !require_text(
            BTBH_PRODUCTION_TABLE_LIFT_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD7\", \"type\": \"float\", \"location\": 5"
        ) ||
        !require_text(
            BTBH_PRODUCTION_LIFT_VERTEX_REFLECTION_PATH,
            "\"name\": \"out.var.TEXCOORD10\", \"type\": \"float2\", \"location\": 10"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TABLE_LIFT_VERTEX_REFLECTION_PATH,
            "\"name\": \"out.var.TEXCOORD10\", \"type\": \"float2\", \"location\": 10"
        ) ||
        /* RFC 0013: the lit particle's three variants: the albedo, the normal, the scene's distance (sampled, so no
           storage texture), the emission and the cascades' atlas, then 4, 3 or no shadow maps; the material and the
           frame's block; the static vertex shader's outputs it reads, and the colour and the reactive mask. Phase 2
           (0.14.0): the shadowed variants' last is the particle transmittance map. */
        !require_text(
            BTBH_PRODUCTION_PARTICLE_LIT_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 10, \"storage_textures\": 0, \"storage_buffers\": 0, \"uniform_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_PARTICLE_LIT_2D_SHADOW_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 9, \"storage_textures\": 0, \"storage_buffers\": 0, \"uniform_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_PARTICLE_LIT_UNSHADOWED_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 5, \"storage_textures\": 0, \"storage_buffers\": 0, \"uniform_buffers\": 2"
        ) ||
        !require_text(
            BTBH_PRODUCTION_PARTICLE_LIT_FRAGMENT_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD6\", \"type\": \"float3\", \"location\": 6"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_PARTICLE_LIT_FRAGMENT_REFLECTION_PATH,
            "\"location\": 5"
        ) ||
        !require_text(
            BTBH_PRODUCTION_PARTICLE_LIT_FRAGMENT_REFLECTION_PATH,
            "\"name\": \"out.var.SV_Target1\", \"type\": \"float4\", \"location\": 1"
        ) ||
        /* RFC 0013 phase 2 (0.14.0): the particle transmittance map's shaders: the instances and the block in the
           vertex stage, which reads the position, the colour and the texture coordinate (locations 0 to 2) and hands
           on the colour and the texture coordinate; the albedo and the block in the fragment stage, one target. */
        !require_text(
            BTBH_PRODUCTION_TRANSMITTANCE_VERTEX_REFLECTION_PATH,
            "\"samplers\": 0, \"storage_textures\": 0, \"storage_buffers\": 1, \"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TRANSMITTANCE_VERTEX_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD2\", \"type\": \"float2\", \"location\": 2"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_TRANSMITTANCE_VERTEX_REFLECTION_PATH,
            "\"location\": 3"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TRANSMITTANCE_FRAGMENT_REFLECTION_PATH,
            "\"samplers\": 1, \"storage_textures\": 0, \"storage_buffers\": 0, \"uniform_buffers\": 1"
        ) ||
        !require_text(
            BTBH_PRODUCTION_TRANSMITTANCE_FRAGMENT_REFLECTION_PATH,
            "\"name\": \"in.var.TEXCOORD1\", \"type\": \"float2\", \"location\": 1"
        ) ||
        !forbid_text(
            BTBH_PRODUCTION_TRANSMITTANCE_FRAGMENT_REFLECTION_PATH,
            "SV_Target1"
        )) {
        return 1;
    }
    return 0;
}
