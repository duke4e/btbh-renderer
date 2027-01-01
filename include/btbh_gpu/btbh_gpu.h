#ifndef BTBH_GPU_H
#define BTBH_GPU_H

#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

/* The version of this API (semver, COORDINATION.md); release tags are v<major>.<minor>.<patch>. */
#define BTBH_GPU_VERSION_MAJOR 0
#define BTBH_GPU_VERSION_MINOR 52
#define BTBH_GPU_VERSION_PATCH 0

#define BTBH_GPU_DRIVER_NAME_CAPACITY 32u
/* Lamps (street lamps, car headlights) a scene draw weighs per pixel (BTBHGPUSceneLighting.lamp_*). */
#define BTBH_GPU_SCENE_MAX_LAMPS 40u

typedef enum BTBHGPUBackendRequest {
    BTBH_GPU_BACKEND_INVALID = 0,
    BTBH_GPU_BACKEND_VULKAN = 1,
    BTBH_GPU_BACKEND_METAL = 2
} BTBHGPUBackendRequest;

typedef enum BTBHGPUShaderFormat {
    BTBH_GPU_SHADER_FORMAT_INVALID = 0,
    BTBH_GPU_SHADER_FORMAT_SPIRV = 1,
    BTBH_GPU_SHADER_FORMAT_METALLIB = 2
} BTBHGPUShaderFormat;

typedef enum BTBHGPUResult {
    BTBH_GPU_OK = 0,
    BTBH_GPU_INVALID_ARGUMENT = 1,
    BTBH_GPU_BACKEND_MISMATCH = 2,
    BTBH_GPU_SOFTWARE_DEVICE = 3,
    BTBH_GPU_MISSING_CAPABILITY = 4,
    BTBH_GPU_PLATFORM_FAILURE = 5,
    BTBH_GPU_DEVICE_FAILURE = 6,
    BTBH_GPU_WINDOW_FAILURE = 7
} BTBHGPUResult;

typedef enum BTBHGPUErrorStage {
    BTBH_GPU_ERROR_STAGE_NONE = 0,
    BTBH_GPU_ERROR_STAGE_PLATFORM_INITIALIZATION = 1,
    BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES = 2,
    BTBH_GPU_ERROR_STAGE_DEVICE_CREATION = 3,
    BTBH_GPU_ERROR_STAGE_DRIVER_VALIDATION = 4,
    BTBH_GPU_ERROR_STAGE_CAPABILITY_VALIDATION = 5,
    BTBH_GPU_ERROR_STAGE_WINDOW_CREATION = 6,
    BTBH_GPU_ERROR_STAGE_WINDOW_CLAIM = 7,
    BTBH_GPU_ERROR_STAGE_SWAPCHAIN_CONFIGURATION = 8,
    BTBH_GPU_ERROR_STAGE_WINDOW_RESIZE = 9
} BTBHGPUErrorStage;

typedef uint64_t BTBHGPUFeatureFlags;

#define BTBH_GPU_FEATURE_GBUFFER_RGBA8_SRGB      (UINT64_C(1) << 0u)
#define BTBH_GPU_FEATURE_GBUFFER_RGBA8_UNORM     (UINT64_C(1) << 1u)
#define BTBH_GPU_FEATURE_GBUFFER_RGBA16_FLOAT    (UINT64_C(1) << 2u)
#define BTBH_GPU_FEATURE_SAMPLEABLE_DEPTH        (UINT64_C(1) << 3u)
#define BTBH_GPU_FEATURE_SHADOW_2D_ARRAY         (UINT64_C(1) << 4u)
#define BTBH_GPU_FEATURE_SHADOW_CUBE_ARRAY       (UINT64_C(1) << 5u)
#define BTBH_GPU_FEATURE_STORAGE_RGBA16_FLOAT    (UINT64_C(1) << 6u)
#define BTBH_GPU_FEATURE_COMPUTE                 (UINT64_C(1) << 7u)
#define BTBH_GPU_FEATURE_TEXTURE_READBACK        (UINT64_C(1) << 8u)
#define BTBH_GPU_REQUIRED_FEATURES ( \
    BTBH_GPU_FEATURE_GBUFFER_RGBA8_SRGB | \
    BTBH_GPU_FEATURE_GBUFFER_RGBA8_UNORM | \
    BTBH_GPU_FEATURE_GBUFFER_RGBA16_FLOAT | \
    BTBH_GPU_FEATURE_SAMPLEABLE_DEPTH | \
    BTBH_GPU_FEATURE_SHADOW_2D_ARRAY | \
    BTBH_GPU_FEATURE_SHADOW_CUBE_ARRAY | \
    BTBH_GPU_FEATURE_STORAGE_RGBA16_FLOAT | \
    BTBH_GPU_FEATURE_COMPUTE | \
    BTBH_GPU_FEATURE_TEXTURE_READBACK \
)
/* Deprecated: the name before the GPU spike was removed. Kept for hosts that still use it. */
#define BTBH_GPU_PHASE2_REQUIRED_FEATURES BTBH_GPU_REQUIRED_FEATURES

typedef struct BTBHGPUCapabilitySnapshot {
    char driver_name[BTBH_GPU_DRIVER_NAME_CAPACITY];
    uint8_t hardware_accelerated;
    uint8_t reserved[7];
    BTBHGPUFeatureFlags features;
} BTBHGPUCapabilitySnapshot;

typedef struct BTBHGPUValidationReport {
    BTBHGPUResult result;
    char expected_driver[BTBH_GPU_DRIVER_NAME_CAPACITY];
    char actual_driver[BTBH_GPU_DRIVER_NAME_CAPACITY];
    BTBHGPUFeatureFlags missing_features;
} BTBHGPUValidationReport;

typedef struct BTBHGPUDeviceDescriptor {
    BTBHGPUBackendRequest backend;
    BTBHGPUFeatureFlags required_features;
    uint8_t debug_mode;
    uint8_t reserved[7];
} BTBHGPUDeviceDescriptor;

typedef struct BTBHGPUDeviceReport {
    BTBHGPUResult result;
    BTBHGPUErrorStage error_stage;
    BTBHGPUCapabilitySnapshot capabilities;
    BTBHGPUValidationReport validation;
    char message[256];
} BTBHGPUDeviceReport;

typedef struct BTBHGPUDevice BTBHGPUDevice;

typedef enum BTBHGPUTextureFormat {
    BTBH_GPU_TEXTURE_FORMAT_INVALID = 0,
    BTBH_GPU_TEXTURE_FORMAT_RGBA8_UNORM = 1,
    BTBH_GPU_TEXTURE_FORMAT_RGBA8_SRGB = 2,
    BTBH_GPU_TEXTURE_FORMAT_BGRA8_UNORM = 3,
    BTBH_GPU_TEXTURE_FORMAT_BGRA8_SRGB = 4,
    BTBH_GPU_TEXTURE_FORMAT_RGB10A2_UNORM = 5,
    BTBH_GPU_TEXTURE_FORMAT_RGBA16_FLOAT = 6
} BTBHGPUTextureFormat;

typedef enum BTBHGPUPresentMode {
    BTBH_GPU_PRESENT_MODE_INVALID = 0,
    BTBH_GPU_PRESENT_MODE_VSYNC = 1,
    BTBH_GPU_PRESENT_MODE_IMMEDIATE = 2,
    BTBH_GPU_PRESENT_MODE_MAILBOX = 3
} BTBHGPUPresentMode;

typedef enum BTBHGPUSwapchainComposition {
    BTBH_GPU_SWAPCHAIN_INVALID = 0,
    BTBH_GPU_SWAPCHAIN_SDR = 1,
    /* HDR output (RFC 0017, since 0.17.0; btbh_gpu_window_set_hdr). RGB10A2_UNORM: BT.2020 primaries, PQ, absolute
       nits. */
    BTBH_GPU_SWAPCHAIN_HDR10_ST2084 = 2,
    /* RGBA16_FLOAT: BT.709 primaries, linear; 1.0 is 80 nits (Windows, gamescope) or the system's SDR white (Apple's
       EDR). */
    BTBH_GPU_SWAPCHAIN_HDR_EXTENDED_LINEAR = 3
} BTBHGPUSwapchainComposition;

typedef struct BTBHGPUWindowDescriptor {
    const char *title;
    uint32_t width;
    uint32_t height;
    uint8_t hidden;
    uint8_t high_pixel_density;
    /* Non-zero lets the user resize and maximize the window. */
    uint8_t resizable;
    /* Non-zero makes Alt+Enter switch between the window and borderless desktop
       fullscreen; that key press never reaches the key state. */
    uint8_t fullscreen_toggle;
    /* 1...100 sizes the window to that percentage of the primary display (keeping the
       width:height aspect and fitting the usable area); 0 uses width x height exactly. */
    uint8_t display_percent;
    /* The present mode the claim asks for, a BTBHGPUPresentMode (since 0.3.0).
       0 (BTBH_GPU_PRESENT_MODE_INVALID) takes the first of IMMEDIATE, MAILBOX and VSYNC that the
       window supports, as before. VSYNC, IMMEDIATE or MAILBOX asks for that mode, and takes VSYNC,
       which every window supports, where the window lacks it. Any other value fails the create.
       BTBHGPUWindowReport.present_mode says what was taken; btbh_gpu_window_set_present_mode
       switches it later. */
    uint8_t present_mode;
    uint8_t reserved[2];
} BTBHGPUWindowDescriptor;

/* Defined when BTBHGPUWindowDescriptor.present_mode and btbh_gpu_window_set_present_mode exist
   (since 0.3.0). */
#define BTBH_GPU_WINDOW_HAS_PRESENT_MODE 1

typedef struct BTBHGPUWindowReport {
    BTBHGPUResult result;
    BTBHGPUErrorStage error_stage;
    uint32_t logical_width;
    uint32_t logical_height;
    uint32_t drawable_width;
    uint32_t drawable_height;
    BTBHGPUTextureFormat swapchain_format;
    BTBHGPUPresentMode present_mode;
    BTBHGPUSwapchainComposition composition;
    uint8_t claimed;
    uint8_t minimized;
    uint8_t hidden;
    /* 1 (since 0.24.1) when btbh_gpu_window_present_clear returned OK but skipped the frame because the window's
       swapchain surface is lost (see btbh_gpu_window_present_clear), minimized or hidden or not: nothing was presented
       (on Android, since the SDL 3.4.22 bump, every present of a minimized or hidden window). 0 otherwise, the frame of
       a minimized or hidden window whose surface isn't lost included (off Android; it presents nothing either, as
       before). It takes a reserved byte: the report keeps 0.24.0's size. */
    uint8_t swapchain_skipped;
    uint8_t reserved[4];
    char message[256];
} BTBHGPUWindowReport;

/* Defined when BTBHGPUWindowReport.swapchain_skipped and btbh_gpu_window_frame_skipped exist, and a lost swapchain
   surface skips frames instead of failing them (since 0.24.1). No struct changed size. */
#define BTBH_GPU_WINDOW_HAS_SWAPCHAIN_SKIPPED 1

typedef struct BTBHGPUPlatformSnapshot {
    double elapsed_seconds;
    float delta_seconds;
    float mouse_x;
    float mouse_y;
    float mouse_delta_x;
    float mouse_delta_y;
    float mouse_wheel_x;
    float mouse_wheel_y;
    int32_t refresh_rate;
    int32_t frames_per_second;
    uint8_t should_close;
    uint8_t focused;
    uint8_t cursor_visible;
    /* 1 (since 0.17.0, RFC 0017) when, since the last btbh_gpu_window_poll_events, SDL reported an HDR change, the
       window moved to another display, the renderer switched the window's HDR or fell back to SDR, or (AUTO) its
       re-check found what SDL reports changed: read btbh_gpu_window_hdr_state (since 0.19.1 its change_cause says
       which). Raised in every mode, OFF included (an option row can show whether HDR is available). A change of nits
       alone doesn't raise it. */
    uint8_t hdr_changed;
    uint8_t reserved[4];
} BTBHGPUPlatformSnapshot;

/* Button bits follow the public GamepadButton order: south, east, west,
 * north, left/right shoulder, left/right stick, start, back, guide,
 * dpad up/down/left/right. Axis values are normalized to [-1, 1]; triggers
 * use [0, 1]. instance_id == 0 means disconnected. */
typedef struct BTBHGPUGamepadSnapshot {
    uint32_t instance_id;
    uint32_t buttons_down;
    uint32_t buttons_pressed;
    float left_x;
    float left_y;
    float right_x;
    float right_y;
    float left_trigger;
    float right_trigger;
} BTBHGPUGamepadSnapshot;

/* The window's gamepad roster (since 0.15.0), for local co-op: the window opens every gamepad that
   connects, up to BTBH_GPU_GAMEPAD_CAPACITY, each in a slot.
   - A pad takes the lowest free slot, in the order SDL reports them connected (pads already
     connected when the window is made, in SDL's order, then each new one as it arrives).
   - A slot keeps its pad while it is connected. A pad that leaves empties its slot and moves no
     other pad; the next pad to connect takes the lowest free slot, so a player whose pad drops and
     comes back alone gets the slot back. A slot is a seat, not an identity: to give a returning pad
     its own player when several pads come and go, compare BTBHGPUGamepadInfo (serial, guid, vendor
     and product).
   - btbh_gpu_window_gamepad_count is the number of slots up to the highest occupied one, so a
     loop over 0..count visits every pad; empty slots in between read as disconnected.
   - With every slot taken, a further pad waits unopened and takes the first slot that frees.
   - btbh_gpu_window_gamepad_snapshot and btbh_gpu_window_gamepad_rumble keep their meaning: the
     lowest occupied slot's pad, which falls over to the next pad when it leaves (and back to a pad
     that connects into a lower slot). Use the _at calls to hold one pad per player.
   - Each slot's buttons_pressed has its own edges: the button-down events of that pad between two
     btbh_gpu_window_poll_events calls, and the presses its sampling sees. */
#define BTBH_GPU_GAMEPAD_CAPACITY 8u

/* BTBHGPUGamepadInfo.type: the kind of pad, for button glyphs (SDL 3's SDL_GamepadType, in its
   order). STANDARD is a pad SDL knows by mapping only; UNKNOWN one it can't tell. STEAM (SDL 3.4.18 and
   later; the renderer's SDL since its 3.4.22 bump): Valve's Steam Controllers and the Steam Deck's own
   controls, which SDL reported as STANDARD before. */
typedef enum BTBHGPUGamepadType {
    BTBH_GPU_GAMEPAD_TYPE_UNKNOWN = 0,
    BTBH_GPU_GAMEPAD_TYPE_STANDARD = 1,
    BTBH_GPU_GAMEPAD_TYPE_XBOX360 = 2,
    BTBH_GPU_GAMEPAD_TYPE_XBOXONE = 3,
    BTBH_GPU_GAMEPAD_TYPE_PS3 = 4,
    BTBH_GPU_GAMEPAD_TYPE_PS4 = 5,
    BTBH_GPU_GAMEPAD_TYPE_PS5 = 6,
    BTBH_GPU_GAMEPAD_TYPE_SWITCH_PRO = 7,
    BTBH_GPU_GAMEPAD_TYPE_JOYCON_LEFT = 8,
    BTBH_GPU_GAMEPAD_TYPE_JOYCON_RIGHT = 9,
    BTBH_GPU_GAMEPAD_TYPE_JOYCON_PAIR = 10,
    BTBH_GPU_GAMEPAD_TYPE_GAMECUBE = 11,
    BTBH_GPU_GAMEPAD_TYPE_STEAM = 12
} BTBHGPUGamepadType;

/* BTBHGPUGamepadInfo.connection. */
typedef enum BTBHGPUGamepadConnection {
    BTBH_GPU_GAMEPAD_CONNECTION_UNKNOWN = 0,
    BTBH_GPU_GAMEPAD_CONNECTION_WIRED = 1,
    BTBH_GPU_GAMEPAD_CONNECTION_WIRELESS = 2
} BTBHGPUGamepadConnection;

/* BTBHGPUGamepadInfo.power: the pad's battery, as SDL reports it at the call. */
typedef enum BTBHGPUGamepadPower {
    BTBH_GPU_GAMEPAD_POWER_UNKNOWN = 0,
    BTBH_GPU_GAMEPAD_POWER_ON_BATTERY = 1,
    BTBH_GPU_GAMEPAD_POWER_NO_BATTERY = 2,
    BTBH_GPU_GAMEPAD_POWER_CHARGING = 3,
    BTBH_GPU_GAMEPAD_POWER_CHARGED = 4
} BTBHGPUGamepadPower;

/* BTBHGPUGamepadInfo.flags. */
enum {
    /* The pad has rumble motors: btbh_gpu_window_gamepad_rumble_at moves them. */
    BTBH_GPU_GAMEPAD_INFO_RUMBLE = 1u << 0
};

/* One roster slot's pad (btbh_gpu_window_gamepad_info_at). An empty slot reads as all zeros
   (instance_id 0). Strings are UTF-8, NUL-terminated and cut at a character boundary to fit; an
   empty string means SDL has none. The trailing reserved bytes are zero; a later version may fill
   them, so the struct never grows. 256 bytes. */
typedef struct BTBHGPUGamepadInfo {
    /* SDL's joystick instance id, as BTBHGPUGamepadSnapshot.instance_id: never 0 for a pad, and never
       reused for another pad while the program runs. */
    uint32_t instance_id;
    /* A BTBHGPUGamepadType. */
    uint32_t type;
    /* The USB (or Bluetooth) ids, 0 when unknown. */
    uint16_t vendor_id;
    uint16_t product_id;
    uint16_t product_version;
    uint16_t firmware_version;
    /* SDL's GUID for the pad (the bytes SDL_GUIDToString prints as 32 hex digits): the same for every
       pad of one model on one driver, so with serial it tells pads apart across reconnections. */
    uint8_t guid[16];
    /* BTBH_GPU_GAMEPAD_INFO_* bits. */
    uint32_t flags;
    /* A BTBHGPUGamepadConnection. */
    uint8_t connection;
    /* A BTBHGPUGamepadPower. */
    uint8_t power;
    /* 0 to 100, or -1 when SDL can't tell. */
    int8_t battery_percent;
    uint8_t reserved0;
    /* The pad's name as SDL gives it ("Xbox Series X Controller", "PS5 Controller"). */
    char name[128];
    /* The pad's serial number, where its driver reports one (many don't: then empty). */
    char serial[64];
    uint8_t reserved[24];
} BTBHGPUGamepadInfo;

/* Defined when BTBH_GPU_GAMEPAD_CAPACITY, BTBHGPUGamepadInfo and the roster calls
   (btbh_gpu_window_gamepad_count, _snapshot_at, _info_at, _rumble_at) exist (since 0.15.0). */
#define BTBH_GPU_WINDOW_HAS_GAMEPAD_ROSTER 1

typedef enum BTBHGPUFileDialogKind {
    BTBH_GPU_FILE_DIALOG_OPEN = 1,
    BTBH_GPU_FILE_DIALOG_SAVE = 2
} BTBHGPUFileDialogKind;

typedef struct BTBHGPUFileDialogDescriptor {
    BTBHGPUFileDialogKind kind;
    const char *title;
    const char *const *filter_names;
    const char *const *filter_patterns;
    uint32_t filter_count;
    uint8_t allows_multiple_selection;
    uint8_t reserved[3];
    const char *location;
} BTBHGPUFileDialogDescriptor;

typedef struct BTBHGPUFileDialogReport {
    BTBHGPUResult result;
    char message[256];
} BTBHGPUFileDialogReport;

typedef void (*BTBHGPUFileDialogCallback)(
    void *userdata,
    const char *const *paths,
    const char *error_message
);

typedef struct BTBHGPUWindow BTBHGPUWindow;
typedef struct BTBHGPUTexture BTBHGPUTexture;
typedef struct BTBHGPUFont BTBHGPUFont;
typedef struct BTBHGPUModel BTBHGPUModel;
typedef struct BTBHGPUInstanceBuffer BTBHGPUInstanceBuffer;
typedef struct BTBHGPUCustomMesh BTBHGPUCustomMesh;
typedef struct BTBHGPUAnimationLibrary BTBHGPUAnimationLibrary;
typedef struct BTBHGPUAnimationPose BTBHGPUAnimationPose;
/* Destructible terrain from SDF edits (btbh_gpu_sdf_terrain.h, since 0.5.0). */
typedef struct BTBHGPUSdfTerrain BTBHGPUSdfTerrain;

typedef enum BTBHGPUTextureFilter {
    BTBH_GPU_TEXTURE_FILTER_NEAREST = 0,
    BTBH_GPU_TEXTURE_FILTER_LINEAR = 1,
    BTBH_GPU_TEXTURE_FILTER_TRILINEAR = 2
} BTBHGPUTextureFilter;

typedef enum BTBHGPUTextureWrap {
    BTBH_GPU_TEXTURE_WRAP_CLAMP = 0,
    BTBH_GPU_TEXTURE_WRAP_REPEAT = 1,
    BTBH_GPU_TEXTURE_WRAP_MIRROR = 2
} BTBHGPUTextureWrap;

typedef enum BTBHGPUTextureColorSpace {
    BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR = 0,
    BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB = 1
} BTBHGPUTextureColorSpace;

typedef struct BTBHGPUTextureReport {
    BTBHGPUResult result;
    uint32_t width;
    uint32_t height;
    uint32_t mip_count;
    char message[256];
} BTBHGPUTextureReport;

typedef struct BTBHGPUFontReport {
    BTBHGPUResult result;
    uint32_t base_size;
    uint32_t glyph_count;
    uint32_t atlas_width;
    uint32_t atlas_height;
    float ascent;
    float descent;
    float line_gap;
    char message[256];
} BTBHGPUFontReport;

typedef struct BTBHGPUFontGlyph {
    uint32_t codepoint;
    float advance;
    float offset_x;
    float offset_y;
    float width;
    float height;
    float u0;
    float v0;
    float u1;
    float v1;
} BTBHGPUFontGlyph;

/* BTBHGPUFontDesc.flags (since 0.5.0). Zero is the 0.4.0 bake, byte for byte. */
enum {
    /* A one-channel atlas: R8 coverage instead of RGBA8 (white, coverage in alpha), a quarter of the
       memory at the same width and height; the glyphs, metrics and kerning are the same. The canvas
       draws a batch whose texture is a one-channel texture as white x coverage x the vertex colour,
       which is what it draws from the RGBA8 atlas (within a level of rounding, should a GPU filter the
       two formats differently). For that it loads
       production_canvas_coverage.frag (.spv or .metallib, as the other shaders) from the directory of
       btbh_gpu_window_canvas_present's textured_fragment_shader_path, the first time a batch needs it:
       ship it with the other canvas shaders, or that present fails with BTBH_GPU_INVALID_ARGUMENT and
       the path in its report. Anywhere but the canvas (a scene material, a readback) the atlas is an
       R8 texture, and btbh_gpu_texture_update_rgba8 refuses it. */
    BTBH_GPU_FONT_FLAG_R8_ATLAS = 1u << 0,
    /* Puts the x-height on a whole pixel, a cheap stand-in for vertical hinting: glyphs are rasterised
       with a vertical scale of scale x round(x) / x, x being the x-height in pixels at pixel_size, so
       the top of flat lowercase ('x', 'z', 'u', stems) sits on a pixel edge on a whole-pixel baseline
       instead of leaving a grey row. The horizontal scale, advances and kerning don't change, so
       spacing stays even. btbh_gpu_font_metrics reports the scale used: x_height is round(x) (a whole
       number, at least 1), and ascent, descent, line_gap and cap_height are scaled by round(x) / x like
       the glyphs, so ascent - descent is pixel_size x round(x) / x (the rounding moves it by up to half
       a pixel of x-height: about 10% at 10-14 px); pixel_size itself stays as asked. Only the
       x-height's top edge goes on the grid: a horizontal stroke elsewhere or of a fractional thickness
       (the bar of 'e', the cross of 't', the underside of the bar of 'z') still straddles a pixel edge,
       round tops ('o', 'n') still overshoot a little, and capitals and ascenders aren't snapped. It
       helps least with oversample_y above 1, which blurs vertically anyway. A font without an 'x'
       bakes as without the flag. */
    BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT = 1u << 1,
    /* As BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT, but the x-height is rounded down: floor(x) for round(x), so
       the face never grows taller than asked (a line that has to fit a box keeps fitting it) and loses
       up to a pixel of x-height instead (up to about 25% at 10-14 px). Where floor(x) would be 0 (an
       x-height under one pixel) the font bakes as without the flag. Set one of the two snap flags, not
       both: both fail the load with BTBH_GPU_INVALID_ARGUMENT. */
    BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT_DOWN = 1u << 2
};

/* Defined when BTBHGPUFontDesc.flags, BTBH_GPU_FONT_FLAG_R8_ATLAS (and the canvas's coverage shader),
   BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT and BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT_DOWN exist (since 0.5.0). */
#define BTBH_GPU_HAS_FONT_FLAGS 1

/* How btbh_gpu_window_font_load_ex bakes a font (RFC 0004, option A: readable small text). Bake one
   font per size it is drawn at, in output pixels (size x UI scale), and draw it at that size: text
   scaled at draw time blurs, whatever the filter. A zeroed descriptor is invalid (pixel_size 0). */
typedef struct BTBHGPUFontDesc {
    /* The size it will be drawn at, in output pixels: the line from the font's ascent to its
       descent, as btbh_gpu_window_font_load's base_size. 1 to 1024; it may be fractional. */
    float pixel_size;
    /* Horizontal oversampling: 0 or 1 is none, 2 to 8 rasterises each glyph that many times wider
       and box-filters it (stb_truetype's prefilter), so a glyph drawn at a pen position on a
       1/oversample_x pixel grid samples whole texels and stays as sharp as at a whole pixel. 3 is
       recommended for UI text. The atlas is that much wider. */
    uint8_t oversample_x;
    /* Vertical oversampling, the same way (0 or 1: none). It rarely helps: draw baselines on whole
       pixels instead. */
    uint8_t oversample_y;
    /* 1: advances (and kerning) rounded to whole pixels, so a pen that starts on a whole pixel stays
       on one (crisp, uneven spacing). 0: fractional advances and kerning (even spacing; place each
       glyph on the 1/oversample_x grid). Other values are invalid. */
    uint8_t snap_advances;
    /* BTBH_GPU_FONT_FLAG_* (0: none, as in 0.4.0); other bits are invalid. */
    uint8_t flags;
    /* Coverage contrast, applied once to the atlas while baking: coverage' = coverage^(1 /
       coverage_gamma). 0 means 1 (as rasterised); 0.25 to 4 otherwise. Values above 1 (1.2-1.4)
       thicken light-on-dark small text, which blending in gamma space thins out; below 1 thins it. */
    float coverage_gamma;
} BTBHGPUFontDesc;

/* A font's vertical metrics in pixels at its size: ascent above the baseline (positive), descent
   below it (negative), the font's line gap, and the size it was baked at. Line height is
   ascent - descent + line_gap. x_height and cap_height are the tops of 'x' and 'H' above the
   baseline, unrounded, from their outlines (0 if the font lacks the glyph): a size that puts
   x_height on a whole pixel keeps the top of lowercase sharp. */
typedef struct BTBHGPUFontMetrics {
    float ascent;
    float descent;
    float line_gap;
    float pixel_size;
    float x_height;
    float cap_height;
} BTBHGPUFontMetrics;

/* Defined when BTBHGPUFontDesc, btbh_gpu_window_font_load_ex, btbh_gpu_font_metrics and
   btbh_gpu_font_kerning exist. */
#define BTBH_GPU_HAS_FONT_LOAD_EX 1

/* One kerning pair from btbh_gpu_font_kerning_pairs: advance is btbh_gpu_font_kerning(font, left,
   right), never 0. */
typedef struct BTBHGPUFontKerningPair {
    uint32_t left;
    uint32_t right;
    float advance;
} BTBHGPUFontKerningPair;

/* Defined when BTBHGPUFontKerningPair and btbh_gpu_font_kerning_pairs exist (since 0.5.0). */
#define BTBH_GPU_HAS_FONT_KERNING_PAIRS 1

typedef enum BTBHGPUCanvasBlendMode {
    BTBH_GPU_CANVAS_BLEND_ALPHA = 0,
    BTBH_GPU_CANVAS_BLEND_ADDITIVE = 1,
    BTBH_GPU_CANVAS_BLEND_MULTIPLIED = 2,
    BTBH_GPU_CANVAS_BLEND_PREMULTIPLIED_ALPHA = 3
} BTBHGPUCanvasBlendMode;

typedef struct BTBHGPUCanvasVertex {
    float x;
    float y;
    float u;
    float v;
    float red;
    float green;
    float blue;
    float alpha;
} BTBHGPUCanvasVertex;

typedef struct BTBHGPUCanvasBatch {
    uint32_t first_vertex;
    uint32_t vertex_count;
    BTBHGPUTexture *texture;
    BTBHGPUCanvasBlendMode blend_mode;
    int32_t scissor_x;
    int32_t scissor_y;
    int32_t scissor_width;
    int32_t scissor_height;
    uint8_t scissor_enabled;
    uint8_t reserved[3];
} BTBHGPUCanvasBatch;

typedef struct BTBHGPUCanvasPass {
    uint32_t first_batch;
    uint32_t batch_count;
    BTBHGPUTexture *target;
    uint8_t clear_enabled;
    uint8_t clear_red;
    uint8_t clear_green;
    uint8_t clear_blue;
    uint8_t clear_alpha;
    uint8_t reserved[3];
} BTBHGPUCanvasPass;

typedef struct BTBHGPUCanvasReport {
    BTBHGPUResult result;
    uint32_t drawable_width;
    uint32_t drawable_height;
    uint32_t batch_count;
    uint32_t vertex_count;
    char message[256];
} BTBHGPUCanvasReport;

typedef struct BTBHGPUModelReport {
    BTBHGPUResult result;
    float minimum_x;
    float minimum_y;
    float minimum_z;
    float maximum_x;
    float maximum_y;
    float maximum_z;
    uint32_t mesh_count;
    uint32_t material_count;
    char message[256];
} BTBHGPUModelReport;

enum {
    BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES = 1u << 2,
    /* Models that load an external image (a glTF image with a uri, resolved against the model's
       directory) share one texture of it, in the window's cache, keyed by the image's normalised
       path and the texture's format: an sRGB albedo or emission texture never shares with a linear
       normal or ORM one. A composed ORM texture is shared by its pair of external images. Embedded
       (buffer-view) images stay each model's own. The key is lexical ('\' and '/' alike, "." and
       "name/.." folded); spellings that differ otherwise (letter case, links) load twice. Without
       the flag every model loads its own textures, as before. IGNORE_MATERIAL_TEXTURES wins over it.
       (since 0.4.0) */
    BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES = 1u << 3
};

/* Defined when BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES exists (since 0.4.0). */
#define BTBH_GPU_MODEL_HAS_SHARED_EXTERNAL_TEXTURES 1

/* An imported material (btbh_gpu_model_material_info). Its textures belong to the model: the
   model's destroy, or the window's, frees them, and they live as long as the model does.
   A texture shared by BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES belongs to the window's cache:
   every material that holds it keeps it alive, the last model destroyed frees it, the window's
   destroy frees what is left, and btbh_gpu_texture_destroy on it does nothing. Any other model
   texture is the model's alone, as before: the host must not destroy it (the model would free it
   again). */
typedef struct BTBHGPUModelMaterialInfo {
    BTBHGPUTexture *albedo_texture;
    uint8_t albedo_red;
    uint8_t albedo_green;
    uint8_t albedo_blue;
    uint8_t albedo_alpha;
    BTBHGPUTexture *normal_texture;
    BTBHGPUTexture *orm_texture;
    float normal_scale;
    float occlusion;
    float roughness;
    float metalness;
    BTBHGPUTexture *emission_texture;
    uint8_t emission_red;
    uint8_t emission_green;
    uint8_t emission_blue;
    uint8_t emission_alpha;
    float emission_energy;
    float alpha_cutoff;
    uint8_t unlit_enabled;
    uint8_t double_sided_enabled;
    uint8_t transparency_enabled;
    uint8_t reserved;
} BTBHGPUModelMaterialInfo;

/* A loaded primitive's counts (btbh_gpu_model_mesh_info): the vertices and indices it draws. Since 0.30.0 a glTF
 * primitive without NORMAL draws a vertex a corner (its flat normals, see btbh_gpu_window_model_load): an indexed
 * one's vertex_count is its index_count, not its file's vertex count; an index-less one's is the file's. */
typedef struct BTBHGPUModelMeshInfo {
    uint32_t vertex_count;
    uint32_t index_count;
} BTBHGPUModelMeshInfo;

typedef struct BTBHGPUInstanceBufferReport {
    BTBHGPUResult result;
    uint32_t capacity;
    uint32_t stride;
    uint32_t byte_capacity;
    char message[256];
} BTBHGPUInstanceBufferReport;

typedef struct BTBHGPUCustomMeshReport {
    BTBHGPUResult result;
    uint32_t vertex_count;
    uint32_t index_count;
    uint32_t vertex_byte_count;
    char message[256];
} BTBHGPUCustomMeshReport;

typedef struct BTBHGPUAnimationLibraryReport {
    BTBHGPUResult result;
    uint32_t animation_count;
    char message[256];
} BTBHGPUAnimationLibraryReport;

typedef enum BTBHGPUSceneGeometryKind {
    BTBH_GPU_SCENE_GEOMETRY_INVALID = 0,
    BTBH_GPU_SCENE_GEOMETRY_MODEL = 1,
    BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH = 2
} BTBHGPUSceneGeometryKind;

typedef enum BTBHGPUSceneBlendMode {
    BTBH_GPU_SCENE_BLEND_ALPHA = 0,
    BTBH_GPU_SCENE_BLEND_ADDITIVE = 1,
    BTBH_GPU_SCENE_BLEND_MULTIPLIED = 2,
    BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA = 3,
    BTBH_GPU_SCENE_BLEND_COUNT = 4
} BTBHGPUSceneBlendMode;

typedef enum BTBHGPUSceneSurfaceVariant {
    BTBH_GPU_SCENE_SURFACE_NONE = 0,
    BTBH_GPU_SCENE_SURFACE_GLITTER_STATIC = 1,
    BTBH_GPU_SCENE_SURFACE_WATER = 2,
    BTBH_GPU_SCENE_SURFACE_DISSOLVE = 3,
    BTBH_GPU_SCENE_SURFACE_SHATTER = 4,
    BTBH_GPU_SCENE_SURFACE_GLITTER = 5,
    /* A see-through billboard that fades over surface_parameters0.x render units where it meets the opaque scene
     * behind it, instead of cutting a straight edge through it (in the transparent pass; elsewhere, or when the
     * scene's distance can't be drawn, it draws as NONE). Its other parameters are unused. It draws with the full scene
     * shader; an unlit see-through batch that wants a soft edge on the fast unlit shader instead sets
     * BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE (since 0.27.1) with surface NONE. */
    BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE = 6,
    /* A self-lit rim in a tint (parameters0: rgb tint, w rim strength; parameters1.x body glow). */
    BTBH_GPU_SCENE_SURFACE_RIM = 7,
    // The primary light's highlights on moving waves where the ORM texture's blue channel says,
    // added to the surface's own colours (also unlit ones). surface_parameters0: wave scale,
    // strength, sharpness, tilt.
    BTBH_GPU_SCENE_SURFACE_GLINTS = 8,
    // Procedural water where the ORM texture's blue channel says, instead of the texture (also
    // unlit surfaces): surface_parameters0 x = wave scale, y = highlight strength, z = sharpness;
    // surface_parameters1 rgb = the water's colour (linear), w = how much of the texture's detail
    // shows in it. The mask is read by texel and wraps, whatever the texture's wrap mode. Before
    // 0.47.2, with a texture whose width or height isn't a power of two, the mask at a coordinate
    // below half a texel (or below 0) could be read from another texel (seen on NVIDIA's Vulkan
    // driver): a line of water or shore where the texture comes round. Before 0.51.2 the highlights lay
    // in a regular grid of pale blocks wherever a large stretch of water reflects the sun.
    BTBH_GPU_SCENE_SURFACE_PIXEL_WATER = 9,
    /* Screen-space refraction: drawn after every other batch, depth-tested without writing depth, it shows
     * the scene as it was before the first refracting batch, seen through a flowing displacement. Needs
     * transparency_enabled = 1 and BTBH_GPU_SCENE_BLEND_ALPHA; casts no shadow. The displacement scales with
     * the colour's alpha (vertex x instance x material: 0 shows the scene undisplaced) and the refracted
     * colour is multiplied by its rgb. surface_time animates the flow.
     * surface_parameters0: x strength (largest displacement in pixels at a 1080-pixel-high render target,
     *   scaled with the render height), y dispersion 0..1 (red and blue part along the bend), z flow scale
     *   (noise cells per world unit), w flow speed (cells per second).
     * surface_parameters1: x view coupling 0..1 (0 the pattern is fixed in the world; 1 it shifts with the
     *   view direction, so it changes as the camera moves and holds still with it), y line strength (thin
     *   chromatic lines where the bend is steepest), z normal push (the vertex normal's direction on screen
     *   times this, in pixels at 1080: a ring with outward normals makes a shockwave), w reserved (0); with
     *   BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE (since 0.45.0, RFC 0037) w is the soft fade's distance (render
     *   units over which the refraction fades out where it meets the opaque scene behind it; 0 or less none):
     *   its alpha, so the scene shows undisplaced there, and its share of FSR 3's reactive mask. With w above 0 it
     *   draws from a _soft twin, whose missing file fails the present or prewarm naming it; prewarm a copy with the
     *   bit and w (see that bit). */
    BTBH_GPU_SCENE_SURFACE_REFRACT = 10,
    /* A see-through surface lit per pixel, for smoke, dust and steam (RFC 0013, since 0.11.0). Drawn in the
     * transparent pass with production_particle_lit.frag (its _2d_shadows or _unshadowed sibling by the frame's
     * shadows), found beside the host's fragment shader: a present without it fails, naming the file. Diffuse only.
     * Its light, each at the scale a lit surface takes it: the sky's ambient (the SH irradiance at its normal with
     * IBL, else the flat ambient); the sun, its shadow through four plain comparison taps whatever
     * directional_shadow_filter says, and the clouds; the fill and its shadow; the spot (or omni) light and its
     * shadow; the street lamps and the point lights, each skipped beyond its reach; with the radiance cascades on
     * (additive or not), their light at its world x and z from four directions; its emission, as a lit batch's.
     * A light's share is albedo * (wrap + transmission) * light, where wrap = saturate((n.l + w) / (1 + w)) and
     * the transmission (light from behind, through it) = x * exp(-thickness * z) * 4 pi * HG(y, the angle the
     * light turns to reach the eye), HG being Henyey-Greenstein's phase; only the sun and the point lights give a
     * transmission, the fill, the spot, the lamps and the cascades the wrap alone. Then fog at its own depth:
     * written so that the HDR composite's fog at the opaque depth behind it leaves the puff fogged at its own depth
     * over the background fogged at its own (exact while the fog's opacity there stays below 1).
     * Its alpha: the albedo's times the vertex's, the instance's and the material's, times the fades.
     * Its normal: normal_texture, linear, on the albedo's texture coordinate: rg a tangent-space normal (OpenGL +Y,
     * z rebuilt) whose tilt normal_scale scales (0 flat), b the thickness 0..1. The frame is the vertex's: a
     * billboard's lies in the camera's plane, so a quad in local x and y with normal +z and tangent +x (w +1) takes
     * the instance's x and y axes. It is turned toward the side seen. Without normal_texture it is flat, 1 thick.
     * surface_parameters0: x the soft fade (render units over which it fades where it meets the opaque scene behind
     *   it, as SOFT_PARTICLE's; 0 none); y, z the near fade (gone nearer the camera than y render units, whole from
     *   y + z on; z 0 none); w the wrap (0 Lambert, 1 lit all the way round to the back).
     * surface_parameters1: x the transmission (0 none); y the asymmetry, clamped to -0.99..0.99 (above 0 the light
     *   goes on forward, so a puff glows looking toward the light); z the optical depth at thickness 1 (taken as 0
     *   when below); w the density it shadows with in the particle transmittance map, a scale of its optical depth
     *   there (BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW, since 0.14.0; 0 taken as 1; reserved and refused unless 0 in
     *   0.11.0 to 0.13.0).
     * With BTBHGPUSceneLighting.particle_shadow 1 or 2 and a particle transmittance map drawn this frame (since
     * 0.14.0), the sun's share is multiplied by the map's transmittance at its flat world position, read after the
     * shadow maps (t9 in production_particle_lit.frag, t8 in _2d_shadows; the unshadowed variant never reads it).
     * Needs transparency_enabled 1 with BTBH_GPU_SCENE_BLEND_ALPHA (straight alpha), unlit_enabled 0, a static
     * geometry (animation_library and animation_pose NULL), dug_by NULL, no world_detail with a texture, no
     * world_detail_table with map_layers, no height_lift with a heightfield, detail_parameters 0 and
     * surface_parameters1[3] 0 or more: otherwise the present fails with BTBH_GPU_INVALID_ARGUMENT, naming the batch.
     * It casts no shadow (but into the particle transmittance map with BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW), writes
     * no motion and is never a source of the radiance cascades' light, with an emission or without (as if it had
     * BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE). */
    BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE = 11,
    /* Still ice: frozen water (RFC 0020, since 0.18.0, asked for by Be The Bullet Hell v2 for its ice biome's rivers).
     * Plates in a Voronoi pattern over the flat world x and z (before world_curvature; it never repeats), parted by
     * bevelled cracks that catch the light, each plate tilted a little so its reflection breaks from its neighbours',
     * a finer craze of hairline cracks, and frost in patches. The colour is the surface's (its albedo texture, colour,
     * vertex and instance colours); the cracks and the frost lift it. It replaces the normal map and the ORM texture,
     * as WATER does (occlusion 1, metalness 0); the emission stays. surface_time is unused: the ice is still. Lit or
     * unlit, opaque or see-through; on anything that moves its pattern slides. Thin cracks fade out where they would
     * be under a pixel wide instead of aliasing.
     * surface_parameters0: x a plate's size (world units across; 0 means 1.2), y a crack's width (world units; 0 means
     *   0.025), z the cracks' and the frost's lift (their albedo is the surface's times 1 + z, each channel at most 1;
     *   0 means 0.5), w a plate's largest tilt (radians; 0 means 0.035).
     * surface_parameters1: x the frost, 0..1 (the share of the surface it covers; 0: none), y a frost patch's size
     *   (world units; 0 means 3), z the clear ice's roughness, 0..1 (0 means 0.06), w the cracks' and the frost's
     *   roughness, 0..1 (0 means 0.6).
     * A parameter that isn't finite or is below 0, or one of the 0..1 above outside it, fails the present with
     * BTBH_GPU_INVALID_ARGUMENT, naming the batch. It draws with the cover variant of the scene fragment shader
     * (production_model_cover*.frag, beside the host's fragment shader, of this release; see
     * btbh_gpu_window_scene_set_cover): a present that draws it where that file is missing or doesn't name the cover's
     * block (cover_color_roughness) fails, naming the file. btbh_gpu_window_scene_prewarm makes its pipelines. */
    BTBH_GPU_SCENE_SURFACE_ICE = 12,
    /* An FX card (RFC 0026, since 0.28.0, asked for by Be The Bullet Hell v2): a see-through unlit card coloured along
     * a ramp, eaten by noise and flipbooked, drawn with production_model_unlit_fx.frag (its _soft, _volumes and
     * _soft_volumes siblings; the _lean ones with BTBH_GPU_SCENE_POST_LEAN_FX_CARDS), found beside the fast unlit
     * shader the frame would pick (beside the host's fragment shader): a present or prewarm that draws one without its
     * file fails with BTBH_GPU_INVALID_ARGUMENT, naming it (no other shader can draw it). In the transparent pass, with
     * or without the radiance cascades (it never takes their scene shader).
     * - Its texture (albedo_texture): r the shape's intensity, g an erosion noise, a the coverage; b isn't read.
     * - Its ramp (orm_texture): a 2D texture of this window, a row a palette, read at (r, row) through the renderer's
     *   own clamped, linear sampler at mip 0 (the texture's own sampler and mips are unused), its value taken as linear
     *   (a linear texture is read as stored; an sRGB one is decoded). NULL: a grey ramp (r, r, r, 1).
     * - Colour = ramp.rgb times the vertex's, the instance's and the material's colours; alpha = a times ramp.a times
     *   theirs. The blend takes them as the fast unlit shader's output: straight alpha (ALPHA; ADDITIVE with
     *   transparency) as they are, premultiplied (PREMULTIPLIED_ALPHA; ADDITIVE without transparency) the colour times
     *   the alpha, MULTIPLIED the colour toward white by the alpha.
     * - The instance's custom floats (taken flat: the same at every vertex): x the erosion threshold t (0 or less:
     *   none; 1 or more: nothing drawn; a NaN as 0, +infinity as 1 or more, -infinity as 0 or less), y the ramp's row
     *   (clamped to the ramp's rows; between two whole rows it blends them; a NaN row 0, +infinity the last row,
     *   -infinity row 0), z the frame and its blend (taken to the nearest 1/4096; the whole part the frame, the
     *   fraction the share of the next one, both wrapped to the frame count; a NaN or an infinity 0; keep it below
     *   4,096 by wrapping it), w the noise's offset
     *   (0: none; otherwise the noise tap reads g moved by (w, frac(1.618 w)) texture widths, so that cards at one
     *   threshold and frame erode apart; a NaN or an infinity 0; (0, 1] gives every offset).
     * - Erosion (t above 0): a fragment whose noise is below t is discarded; above it the card fades in over one
     *   pixel's change of the noise (an anti-aliased edge); within surface_parameters0.y of t (the band) its ramp
     *   coordinate moves toward the ramp's hot end (r = 1) and its colour is multiplied by up to surface_parameters0.z.
     * - The frames: one frame is uv_scale in size, the grid's corner is uv_offset, frame k is column k mod c and row
     *   k / c of the grid (c the columns). Two taps blended by z's fraction; frame count - 1 blends into frame 0.
     * - The noise: with no scroll, no polar mapping and custom w 0, g comes from the frame taps. With any of them, one
     *   more tap reads g over the whole texture at the card's own coordinate (0..1 across one frame), turned to
     *   (angle / 2 pi, radius) with the polar mapping (centred on the frame, the radius 1 at the inscribed circle, the
     *   angle 0 along +u growing toward +v), plus the scroll times surface_time (worked out per batch in double) and
     *   w's offset, wrapped, at the mip the frame coordinate's gradients give (through the polar mapping): one tiling
     *   noise over the whole texture. On a grid of several frames without scroll or polar, give every instance a w or
     *   none: an instance with w 0 reads its frame's g, one with w not 0 the whole texture's.
     * surface_parameters0: x the soft fade's distance (with BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE, as on the fast unlit
     *   shader; otherwise unused); y the band's width in noise units, 0..1 (0: no band); z the band's gain at the edge,
     *   0 or more (0 means 1); w the frame count, a whole number 0..4096 (0: the columns times round(1 / uv_scale_y)).
     * surface_parameters1: x, y the noise's scroll in texture widths a second; z the polar mapping, 0 off or 1 on (2
     *   and up kept for later modes); w the grid's columns, a whole number 0..4096 (0: round(1 / uv_scale_x)).
     * A columns or frame count taken from uv_scale must come to 1..4096 (a uv_scale of about 2 or more gives 0).
     * Needs unlit_enabled 1 to 3 (all three draw alike), the transparent pass (transparency_enabled 1, or a blend other
     * than ALPHA), uv_scale_x and uv_scale_y above 0, no world_detail with a texture, no world_detail_table with
     * map_layers, an orm_texture that is a plain 2D texture (not an array or a heightfield), neither
     * BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT nor BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR (they read the custom
     * floats) nor BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW, and the parameters above in range: otherwise the present (and
     * the prewarm) fails with BTBH_GPU_INVALID_ARGUMENT, naming the batch and the field ("GPU scene batch N:
     * surface_variant FX_CARD: ..."; an array or a heightfield in orm_texture with the slots' own message, "GPU scene
     * batch N: orm_texture: ..."). Static, skinned and lifted cards, billboards and flat cards, dug cards, stencils
     * and every depth compare draw as on the fast unlit shader.
     * Honoured as on the fast unlit shader: BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE, _IN_VOLUMES, _BEFORE_VOLUMES,
     * reactive_mode (FSR 3's and the phone TAAU's reactive mask from the final alpha), alpha_cutoff (taken on the
     * coverage, a times the colours' alphas, before the ramp). Ignored: the emission (texture, colour, energy), the
     * normal texture, normal_scale, occlusion, roughness, metalness, detail_parameters, rc_receiver, ssao_mode, the
     * cover bits and BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK. It casts no shadow (it is transparent; with
     * ADDITIVE and transparency_enabled 0 too) and is never a source of the radiance cascades' light (as if it had
     * BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE).
     * Pipelines of their own (the full files' set, and the lean files' set with the post bit), made by a scene
     * runtime's first FX card or by a prewarm with one (btbh_gpu_window_scene_prewarm and the other prewarms make them
     * for an FX template, the lean ones with the post bit), with the grey ramp; a host that draws no FX card holds
     * none of it and opens no FX file. Cost: on the full files at most two texture reads more than the fast unlit
     * shader's two (a second frame when z has a fraction, the noise tap with scroll, polar or custom w); on the lean
     * files none more. A renderer before 0.28.0 refuses the variant (13 is past its COUNT). */
    BTBH_GPU_SCENE_SURFACE_FX_CARD = 13,
    /* RFC 0038 (since 0.47.0): an effect volume. The batch's mesh is a box spanning -0.5..0.5 on each axis (a unit
     * cube), placed by each instance's matrix. A fragment shader of the effect's own raymarches the effect inside it
     * (rustlab's SFX Lab effects, ported: BTBHGPUSceneEffectVolumeKind; MIT, THIRD_PARTY_NOTICES.md), stops each ray
     * at the scene's surface (the soft fade's distance pass, which a frame with an effect volume runs) and blends the
     * effect premultiplied over the scene in the transparent pass, in the batches' order.
     * - The batch: surface_parameters0[0] the kind, a whole number below BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT. [1] the
     *   quality, the march's step count's multiplier: 0 as 1, else 0.25..2 (the inferno's cost follows it; the others'
     *   barely move). [2] the light floor, 0..1: the effect's lit parts (stone, water, jelly) take at least this much
     *   light, as a fraction of their own colours, so they read at night (0: the scene's sun and ambient alone; 0.3
     *   reads under v2's moon). [3] and surface_parameters1 must be 0. albedo_red..alpha multiply every instance's
     *   colour (255 each for none).
     * - Each instance (the present's transient instances, 24 floats): the matrix places the box. custom x is the
     *   effect's clock in seconds, its own: start it at 0 when the effect starts (a float clock holds the effects'
     *   motion for about an hour). colour rgb is a linear tint and brightness on the effect (above 1 allowed), a its
     *   opacity (0..1). custom y, z and w are reserved (not read; write 0).
     * - The box maps linearly to the effect's stage (listed with BTBHGPUSceneEffectVolumeKind): keep its proportions
     *   to draw the effect undistorted. A world bend moves the box as a rigid body by its centre's bend.
     * - The window's budget (btbh_gpu_window_scene_set_effect_volume_budget) picks each instance's resolution every
     *   frame: full; half, drawn into a half-size target before the transparent pass and laid over the scene at the
     *   first batch in the view's order that has one (so half-resolution instances keep their order among themselves,
     *   not with the transparent batches between them); or not drawn. By default an instance covering 15% of the frame
     *   or more draws at half resolution, so a close-up costs about a third.
     * - Needs: not skinned (a custom mesh or a model), instance_buffer NULL (the budget reads each instance's matrix),
     *   unlit_enabled 1..3, blend_mode BTBH_GPU_SCENE_BLEND_PREMULTIPLIED_ALPHA, depth_compare
     *   BTBH_GPU_SCENE_DEPTH_ALWAYS and cull_mode BTBH_GPU_SCENE_CULL_FRONT (the box's back faces, so that a camera
     *   inside it still draws it), no stencil (reference 0, compare ALWAYS, fail and depth fail KEEP, pass REPLACE), no
     *   height lift, no world detail, none of the instance flags (UV_RECT, LIGHT_FACTOR, PARTICLE_SHADOW) and none of
     *   flags2's. Otherwise the present (and the prewarm) fails with BTBH_GPU_INVALID_ARGUMENT ("GPU scene batch N:
     *   surface_variant EFFECT_VOLUME: ...").
     * - What it does not do: it lights nothing (no light of its own on the scene: add a lamp or point light for a
     *   fire's glow), casts and takes no shadow (its lit parts take the sun unshadowed), takes no fog or volumes (it is
     *   not in the lit volumes, nor are they in it), writes no motion vectors (FSR 3 and the phone TAAU take it
     *   through the reactive mask, from its alpha), is no radiance cascades source, takes no cover.
     * - Files: production_effect_volume.vert beside the static vertex shader, production_effect_volume_<kind>.frag
     *   beside the fast unlit shader the frame's variant picks, and for the half resolution
     *   production_effect_volume_composite.frag and production_post_view.vert beside them. Pipelines of their own, made
     *   by a scene runtime's first effect volume of a kind or by a prewarm with one; a host that draws none opens none.
     *   Since 0.47.1 that prewarm also makes the half target at its render size and its sampler (unless the window's
     *   budget has half_max 0), which the first frame with an instance at half resolution made before; a frame at
     *   another render size makes the target again.
     * - Cost (RTX 3070 Ti, 1920x1080, per instance at v2's classic view, one instance to ten, quality 1 / 0.5):
     *   inferno 0.35-0.27 / 0.20-0.14 ms, stone-eruption 0.09-0.05 / 0.08-0.05, waterspout 0.17-0.10 / 0.12-0.07,
     *   slime-splash 0.13-0.05 / 0.11-0.05. One close up (a camera 4.2 units from it) at full resolution / at half:
     *   inferno 5.6 / 1.6 ms, stone-eruption 1.1 / 0.34, waterspout 1.6 / 0.53, slime-splash 1.0 / 0.37 (RFC 0038's
     *   table). A renderer before 0.47.0 refuses the variant (14 is past its COUNT). */
    BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME = 14,
    BTBH_GPU_SCENE_SURFACE_COUNT = 15
} BTBHGPUSceneSurfaceVariant;

/* RFC 0038 (since 0.47.0): the effects an effect volume draws (surface_parameters0[0]), each ported from rustlab's SFX Lab
 * (https://github.com/octopus7/rustlab, sfxlab/effects/<id>, MIT; THIRD_PARTY_NOTICES.md). Each one's stage is listed,
 * in the effect's own units, its ground at y 0: the box (-0.5..0.5 each way) maps linearly onto it. To stand an
 * effect `cells` wide on the ground at (x, g, z): scale k = cells / (x hi - x lo), the box's size (hi - lo) times k
 * on each axis, its centre (x + (x lo + x hi) / 2 k, g + (y lo + y hi) / 2 k, z + (z lo + z hi) / 2 k). */
typedef enum BTBHGPUSceneEffectVolumeKind {
    /* inferno: a fire column with smoke, soot and embers; x -0.5..0.5, y 0..1.05, z -0.5..0.5. */
    BTBH_GPU_SCENE_EFFECT_VOLUME_INFERNO = 0,
    /* stone-eruption: basalt columns and shards thrust from a glowing fissure, with dust; x -0.62..0.62,
       y -0.04..1, z -0.62..0.62. */
    BTBH_GPU_SCENE_EFFECT_VOLUME_STONE_ERUPTION = 1,
    /* waterspout: a twisting hollow water funnel with foam and spray; x -0.48..0.48, y -0.07..0.75, z -0.48..0.48. */
    BTBH_GPU_SCENE_EFFECT_VOLUME_WATERSPOUT = 2,
    /* slime-splash: a jelly glob falling into a puddle, its crown and column, droplets; x -0.47..0.47, y -0.03..0.8,
       z -0.47..0.47. */
    BTBH_GPU_SCENE_EFFECT_VOLUME_SLIME_SPLASH = 3,
    BTBH_GPU_SCENE_EFFECT_VOLUME_COUNT = 4
} BTBHGPUSceneEffectVolumeKind;

/* Defined when BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE exists (RFC 0013, since 0.11.0). */
#define BTBH_GPU_SCENE_HAS_LIT_PARTICLE 1
/* Defined when BTBH_GPU_SCENE_SURFACE_ICE exists (RFC 0020, since 0.18.0). */
#define BTBH_GPU_SCENE_HAS_SURFACE_ICE 1
/* Defined when BTBH_GPU_SCENE_SURFACE_FX_CARD exists (RFC 0026, since 0.28.0). */
#define BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD 1
/* Defined when BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME and its budget exist (RFC 0038, since 0.47.0). */
#define BTBH_GPU_SCENE_HAS_EFFECT_VOLUMES 1

/* How a batch takes part in the horizon-based ambient occlusion (BTBHGPUScenePost.ssao_enabled 2; the
 * occlusion of ssao_enabled 1 takes every batch fully). */
typedef enum BTBHGPUSceneSSAOMode {
    BTBH_GPU_SCENE_SSAO_FULL = 0,          /* darkened by what stands round it, and darkens what is round it */
    BTBH_GPU_SCENE_SSAO_RECEIVE_ONLY = 1,  /* darkened, but darkens nothing: flat layers drawn over other surfaces,
                                            * which would darken what lies round their edges */
    BTBH_GPU_SCENE_SSAO_CAST_ONLY = 2,     /* darkens what is round it, but isn't darkened */
    BTBH_GPU_SCENE_SSAO_NONE = 3,          /* neither: painted sprites, what lies far off */
    BTBH_GPU_SCENE_SSAO_MODE_COUNT = 4
} BTBHGPUSceneSSAOMode;

/* Defined when the renderer draws BTBH_GPU_SCENE_SURFACE_REFRACT (every device that runs the scene). */
#define BTBH_GPU_SCENE_HAS_REFRACTION 1
/* Defined when btbh_gpu_window_scene_render_to_target exists (a scene into a render target, apart
   from the window's frame and its temporal history), with BTBHGPUSceneGeometryBatch.reactive_mode
   and BTBHGPUSceneReport.upscale_mode (since 0.1.1). */
#define BTBH_GPU_SCENE_HAS_RENDER_TO_TARGET 1

/* What a transparent batch writes into FSR 3's reactive mask (BTBHGPUSceneGeometryBatch.reactive_mode),
   where the upscaler keeps less of its history. */
typedef enum BTBHGPUSceneReactiveMode {
    /* Its alpha times BTBHGPUScenePost.temporal_reactive_scale (as before). */
    BTBH_GPU_SCENE_REACTIVE_SCALED = 0,
    /* Nothing: the layer is accumulated like the opaque scene (ground detail drawn over its base). */
    BTBH_GPU_SCENE_REACTIVE_NONE = 1,
    BTBH_GPU_SCENE_REACTIVE_COUNT = 2
} BTBHGPUSceneReactiveMode;

typedef enum BTBHGPUSceneBillboardMode {
    BTBH_GPU_SCENE_BILLBOARD_DISABLED = 0,
    BTBH_GPU_SCENE_BILLBOARD_FRONT = 1,
    BTBH_GPU_SCENE_BILLBOARD_Y_AXIS = 2
} BTBHGPUSceneBillboardMode;

/* The mips' debug switches (since 0.40.0, for Be The Bullet Hell v2's roof-gear icon on an Adreno 650: a card that
 * samples icons.png, a 512x128 sRGB atlas, trilinear, near its level 2, and differs from process to process). Read
 * with SDL_getenv once a process, at the first texture made with mips or the device's creation (set them before
 * either); trailing spaces, tabs, CRs and LFs are ignored. While either is set (not empty), the device's creation says
 * on stdout, once a process, each one's value, what it does and the device's driver:
 *   BTBH_GPU_DEBUG_TEXTURE_MIP_HASH=512x128 (on: the textures of 512x128 made or updated with mips, at most 64 a
 *   process), BTBH_GPU_DEBUG_MIPS= (off: the default); the device's driver: vulkan (said once a process)
 * - BTBH_GPU_DEBUG_TEXTURE_MIP_HASH=1, or =<width>x<height> (512x128: that size only): every texture made or updated
 *   with mips (from pixels, from a file, an array; btbh_gpu_texture_update_rgba8 and _ex), at most 64 a process, is
 *   read back once the GPU has made its mips: every level of every layer, in a command buffer of its own after the
 *   upload's, and the GPU's fence waited for. Its upload in the device thread's upload batch: at the next frame's
 *   start (read=frame), after the batch's submit; in a command buffer of its own (another thread, an update without
 *   BTBH_GPU_TEXTURE_UPDATE_BATCHED, BTBH_GPU_UPLOAD_BATCH=0): in the call (read=call); still waiting at the device's
 *   shutdown: then (read=shutdown). One line a level on stdout, the level's bytes' FNV-1a 64:
 *   BTBH_GPU_DEBUG_TEXTURE_MIP_HASH n=1 made 512x128 rgba8_srgb layers=1 levels=10 mips=own layer=0 level=2 128x32
 *   fnv1a64=73b2063b0f08563d read=frame source=pixels
 *   n counts the textures read back; made or updated; mips= how its mips were made (own, sdl, cpu); source= the file's
 *   path (its last 159 characters), pixels, array or the update's region. Two processes that load the same file print
 *   the same lines, unless the GPU made different bytes. The read-back stalls for the GPU: for debugging only.
 * - BTBH_GPU_DEBUG_MIPS: how a texture's mips are made. Unset (or another value): the default. On Vulkan a texture
 *   whose sides differ gets the renderer's blits (since 0.40.0: SDL 3.4's GenerateMipmaps blits its last levels at zero
 *   height or width, which Vulkan forbids), a square one SDL's GenerateMipmaps; on Metal every texture SDL's.
 *   - own: on Vulkan every texture the renderer's blits, square ones too: each level blitted from the one above, both
 *     sides at least one texel, filtered linearly, every layer; SDL's GenerateMipmaps never called. Elsewhere the
 *     default.
 *   - sdl: every texture SDL's GenerateMipmaps, then on Vulkan its zero-extent levels blitted again from the one
 *     above, as from 0.14.1 to 0.39.0: the way back.
 *   - cpu: an RGBA8, BGRA8 or R8 texture's mips made on the CPU from the pixels given (kept while the texture lives),
 *     uploaded with level 0: each level filtered linearly from the one above at its texels' centres (the 2x2 mean
 *     where a side halves; sRGB colour in linear), rounded to the nearest byte. Another format: the default.
 *   On an RTX 3070 Ti own and sdl make the default's bytes (the texture mips smoke); cpu is within 2 of them in sRGB
 *   (13 % of the bytes 1 or 2 apart) and within 3 in linear (where the blits' rounding adds up down the chain). */
/* A batch's depth test. Two debug switches (since 0.39.0, for Be The Bullet Hell v2's x-ray icon on an Adreno 650: a
 * see-through card at LESS_EQUAL and an x-ray copy of its instances at GREATER) touch how the scene's depth is drawn,
 * not what: read with SDL_getenv by each present, render into a target and prewarm, as the other switches are; "1"
 * turns one on (trailing spaces, tabs, CRs and LFs ignored), unset or another value leaves it off. With either on, a
 * frame is the same bytes as without it on a driver that follows Vulkan's rules (an RTX 3070 Ti's).
 * - BTBH_GPU_DEBUG_DEPTH_NO_CYCLE=1: each scene depth attachment that begins with SDL's cycle (the depth prepass's, the
 *   opaque pass's, each shadow map the frame redraws) begins without it: the same depth image every frame, which the
 *   GPU writes only after the frame before it is done with it, where SDL would have taken another one.
 * - BTBH_GPU_DEBUG_DEPTH_SPLIT=1: each see-through pass (the transparent pass, BEFORE_VOLUMES's, the refraction pass;
 *   in window frames, presents of views, renders into a target and FSR 3 frames alike) ends and begins again, its
 *   targets loaded and stored, none cycled, before a batch whose depth test faces another way than the batch before it:
 *   less-like (LESS, LESS_EQUAL, EQUAL), greater-like (GREATER, GREATER_EQUAL) or neither (ALWAYS, NEVER, NOT_EQUAL).
 *   So a GREATER draw never shares a pass with a LESS_EQUAL one. The batch after a split binds and pushes all it draws
 *   with.
 * While either is set (not empty), a frame says on stdout, as the cost log's lines, each one's value, whether it is on
 * and how many times the frame's see-through passes split; again when that changes, at most 8 times a process. */
typedef enum BTBHGPUSceneDepthCompare {
    BTBH_GPU_SCENE_DEPTH_ALWAYS = 0,
    BTBH_GPU_SCENE_DEPTH_LESS_EQUAL = 1,
    BTBH_GPU_SCENE_DEPTH_GREATER = 2,
    BTBH_GPU_SCENE_DEPTH_NOT_EQUAL = 3,
    BTBH_GPU_SCENE_DEPTH_LESS = 4,
    BTBH_GPU_SCENE_DEPTH_EQUAL = 5,
    BTBH_GPU_SCENE_DEPTH_GREATER_EQUAL = 6,
    BTBH_GPU_SCENE_DEPTH_NEVER = 7,
    BTBH_GPU_SCENE_DEPTH_COUNT = 8
} BTBHGPUSceneDepthCompare;

typedef enum BTBHGPUSceneCullMode {
    BTBH_GPU_SCENE_CULL_NONE = 0,
    BTBH_GPU_SCENE_CULL_FRONT = 1,
    BTBH_GPU_SCENE_CULL_BACK = 2,
    BTBH_GPU_SCENE_CULL_COUNT = 3
} BTBHGPUSceneCullMode;

typedef enum BTBHGPUSceneStencilOperation {
    BTBH_GPU_SCENE_STENCIL_KEEP = 0,
    BTBH_GPU_SCENE_STENCIL_ZERO = 1,
    BTBH_GPU_SCENE_STENCIL_REPLACE = 2,
    BTBH_GPU_SCENE_STENCIL_INCREMENT_CLAMP = 3,
    BTBH_GPU_SCENE_STENCIL_DECREMENT_CLAMP = 4,
    BTBH_GPU_SCENE_STENCIL_OPERATION_COUNT = 5
} BTBHGPUSceneStencilOperation;

typedef enum BTBHGPUSceneUpscaleMode {
    BTBH_GPU_SCENE_UPSCALE_LINEAR = 0,
    BTBH_GPU_SCENE_UPSCALE_LANCZOS = 1,
    /* AMD FidelityFX Super Resolution 1: EASU upscale, then RCAS sharpening at the output size. */
    BTBH_GPU_SCENE_UPSCALE_FSR1 = 2,
    /* AMD FidelityFX Super Resolution 3.1 (temporal, no frame generation): the scene renders with a
     * sub-pixel jitter, motion vectors and a reactive mask, and the upscaler accumulates the frames at
     * the output size, then RCAS sharpens. It replaces the anti-aliasing. A device without its storage
     * formats falls back to FSR 1. */
    BTBH_GPU_SCENE_UPSCALE_FSR3 = 3,
    /* The phone TAAU (since 0.27.0, asked for by Be The Bullet Hell v2 for its Adreno 650 phone): a cheap temporal
     * anti-aliasing at the render size, then the window's LINEAR upscale. Its picture is soft (an anti-aliased render
     * stretched LINEAR, unsharpened), but it costs a fraction of FSR 3 and adds no colour target to the scene pass,
     * so a lean frame keeps its file (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS). What runs:
     * - The scene renders with a sub-pixel jitter (8 phases a cycle) and the texture LOD bias for a render-size output
     *   (-1; BTBH_FSR3_MIP_BIAS overrides it, as FSR 3's), with no motion vectors and no reactive mask: one colour
     *   target, as without an upscaler. It replaces the anti-aliasing (post->anti_aliasing is not run).
     * - After the post chain a fullscreen fragment pass (the cost log's taau_resolve step) blends the frame into an RGBA8
     *   history at the render size (the camera's motion reprojected from the depth, a YCoCg clamp of the cross of 5
     *   render texels, one bilinear history tap) and writes the frame's composite beside it: no sharpening and no
     *   output pass. The composite is at the render size, in the frame's format; the window's present scales it as a
     *   LINEAR frame's (captures and copies of the scene read it as they read a LINEAR frame's).
     * - Draws that move of their own would smear through a history that follows the camera alone (Round 9's kaiju), so
     *   the history is dropped where they are. The CPU finds the moving instances: a transient batch's instance whose
     *   temporal_instance_motions entry carries its centre, or whose skinned pose moves a point of its bounds, past
     *   half an output pixel under this frame's camera (one with a surface motion, w, always), and whose bounds reach
     *   the screen in front of the near plane (one wholly off the screen or behind the camera doesn't count). By
     *   default it groups them into bodies (every moving draw of one instance across batches: a posed model's pose,
     *   whatever material slots its batches draw, or an unposed model or custom mesh, at one instance transform, bit
     *   for bit) and keeps the body whose screen box (its moving draws' boxes, below, together) covers the most render
     *   pixels, every primitive of it (the first of equals; a body without bounds counts 0). So a kaiju larger on the
     *   screen than any one member of an army is the one kept, however many draws, indices or instances the army has;
     *   an army of small bodies keeps its largest member alone, and the rest smear. A part drawn as a draw of its own
     *   (a weapon or prop as another model or mesh, at its own transform) is a body of its own, and smears while the
     *   body is kept. The body kept last frame by its pose (its BTBHGPUAnimationPose, the one identity a body keeps
     *   from frame to frame) stays kept unless another covers 1.25 times its pixels; other bodies have no lasting
     *   identity (their keys hold their transforms), so two of them close in size can trade places from frame to frame,
     *   the one not kept smearing those frames. A rigid body (an instance of an unposed model or custom mesh, neither
     *   billboarded nor lifted) is bounded first, cheaply, once its motion is found not 0: a sphere round its box, its
     *   radius its box's half diagonal times the instance matrix's largest stretch (shears and scales after the
     *   rotation included), grown under a bend by the bend's most stretch over it (which grows with its distance from
     *   the bend's centre), projected; never smaller than its clipped box (Tests/btbh_gpu_taau_bound_test.c). One that
     *   can't beat the body kept so far isn't looked at further. One whose bound covers fewer than 64 render texels is
     *   looked at only when no other moving body with bounds is kept (no posed, billboarded or lifted one with bounds,
     *   no rigid one looked at whole): then the one with the largest bound that moves is kept (after 9 that don't, the
     *   first of the rest that moves, in the prepared order). A body without bounds (a custom mesh with a non-finite
     *   vertex, a skinned one whose palette is missing) counts 0: it ranks below every moving body with bounds, tiny
     *   ones included, and is kept only when nothing with bounds moves (with the boxes, then, the whole screen at every
     *   depth loses its history). The pick's CPU time grows with the transient instances of the frame's visible opaque
     *   batches: a still rigid one costs a look at its motion; a moving one its bound, a few tens of nanoseconds, on
     *   the screen or off it; one looked at whole about half a microsecond. On a desktop, 2,000 moving shots, 500
     *   moving enemies, the world bent at 1/160 round the camera's target and a kaiju-sized body walking, about 42 us a
     *   frame; with no body larger than the enemies moving, about 0.22 ms (each enemy could be the largest, and most
     *   are looked at whole). BTBH_GPU_SCENE_TAAU_MOVING_ALL keeps every moving draw (looking at a geometry's instances
     *   until one moves, with the silhouette pass; at every moving instance's box, about half a microsecond each, with
     *   the boxes). Then either a silhouette pass (the cost log's taau_moving step: those draws again, with their own
     *   vertex shaders, depth EQUAL against the scene's depth, into an R8 mask) marks their texels, or
     *   (BTBH_GPU_SCENE_TAAU_MOVING_BOXES) their boxes, at most 16, go to the resolve with no pass. A draw's box is its
     *   bounds (a skinned one's: each joint's own vertices' box under that joint's palette; a billboard's sphere; a
     *   lift's range) projected, clipped to the screen and to the near plane (of the renderer's standard depth, 0 near
     *   and 1 far: a reversed-depth projection would under-cover), grown by 1.5 render texels, with its depth range;
     *   without bounds (a custom mesh made without them), the whole screen at every depth. A skinned box is still
     *   loose: on Be The Bullet Hell v2's kaiju, framed to fill the screen, 23.5 to 37 % of it where their silhouettes'
     *   own rectangles are 16.5 to 23 %. Only the transient instances (no persistent instance buffer: their instances
     *   aren't on the CPU) of opaque batches, skinned or not, are looked at. A moving draw shows this frame alone
     *   there, solid but not anti-aliased while it moves, and softer than LINEAR; it gets its history back the frame it
     *   stops.
     * - The history follows the camera alone, reprojected from the depth as the world is drawn: with world curvature
     *   (post->world_curvature) whose centre moves between frames (a top-down camera's: the Swift layer's default
     *   centre is the camera's target, which moves with every pan) the ground's bend moves under the history, which the
     *   reprojection doesn't follow: it lands a little off, more the farther from the centre, and the clamp holds the
     *   error to a blur while the centre moves (a known limit of 0.27.0; FSR 3's motion vectors bend both frames).
     * - The history starts anew on temporal_reset, a new render size, a change of the frame's format or class, after
     *   a window frame that didn't run it (another upscaler, a frame of views), and after a frame that was dropped
     *   unsubmitted (presented, then refused or never finished: btbh_gpu_window_scene_present_instances refuses a
     *   frame while the last one waits for its canvas): that frame is the jittered frame alone, through a kernel at
     *   render pixels.
     * - It runs on a window's present of one view over the whole frame, in SDR. Elsewhere it runs as LINEAR (with
     *   post->anti_aliasing as asked), and the report says LINEAR: a present of clipped views, a render into a target
     *   or a target view (never temporal, as FSR 3), a radiance cascades debug view, an HDR frame (RFC 0017: its RGBA8
     *   history can't hold one), and a device or build without its resources (its shaders, an RGBA8 colour target).
     *   A variant whose resolve shader is missing or whose resolve pipeline can't be made runs as LINEAR (the other
     *   resolve's variants can still run); a silhouette pipeline that can't be made turns the two silhouette variants
     *   off for the window (the boxes still run); a silhouette pass that can't begin, or a resolve that fails, turns
     *   the mode off for the window. Each from that frame on: nothing is tried again (a missing file is looked for
     *   once), and one warning in SDL's log, once a window, says the first. Its shaders are
     *   production_taau_resolve_mask.frag (or _boxes.frag with
     *   BTBH_GPU_SCENE_TAAU_MOVING_BOXES) beside the present's post fragment shader and production_taau_silhouette.frag
     *   beside its post vertex shader; on Metal none is built (0.27.0 never compiled them on a Mac: the build makes no
     *   metallib of them and tools/check.sh asks for none), so it runs as LINEAR there, its history never made.
     * - Prewarm with the post the frames use (its upscale_mode and taau_flags) at their render size:
     *   btbh_gpu_window_scene_prewarm then makes the resolve's pipeline, its history, composite and mask, and the
     *   silhouette pass's pipeline for each vertex kind its batches draw with, so its frames make nothing
     *   (prewarm_created_count counts them). A frame at another render size makes its history, composite and mask
     *   again (textures, no pipeline).
     * - post->temporal_instance_motions (the count, the transient instance count) and the bone poses are its only
     *   inputs besides the frame; temporal_reset starts a new history. temporal_camera_near, _far, _vertical_fov,
     *   _frame_seconds, _meters_per_unit and _reactive_scale are not read (nor checked). The other post fields are as
     *   for any upscaler. */
    BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE = 4
} BTBHGPUSceneUpscaleMode;

/* Defined when BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE, BTBHGPUScenePost.taau_flags and its BTBH_GPU_SCENE_TAAU_* bits exist
   (since 0.27.0). A renderer before 0.27.0 refuses upscale_mode 4 with BTBH_GPU_INVALID_ARGUMENT. */
#define BTBH_GPU_SCENE_HAS_TAAU_PHONE 1

/* BTBHGPUScenePost.taau_flags (since 0.27.0): the phone TAAU's options, read only when upscale_mode is
   BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE (any other mode ignores the byte, as it ignored the reserved byte it was). 0 is the
   mode's default: the silhouette pass of the largest body moving of its own. A bit the renderer doesn't know fails,
   with BTBH_GPU_INVALID_ARGUMENT, whatever asks for the mode with it: btbh_gpu_window_scene_present_instances (and
   _present_views), btbh_gpu_window_scene_prewarm, and a render into a target and its prewarm (which run the mode as
   LINEAR, but refuse the byte as a window's frame would). */
enum {
    /* Every draw moving of its own loses its history, not only the largest body's. With the silhouette pass it draws
     * them all (its cost grows with their vertices); with the boxes, a crowd merges into large boxes (past 16, each new
     * one merges into the box it grows least), which drop the history of everything at their depths: Round 9b's phone
     * run found the boxes of v2's whole army covering most of its city, as jagged as LINEAR. */
    BTBH_GPU_SCENE_TAAU_MOVING_ALL = 1u << 0,
    /* No silhouette pass: the CPU projects the moving draws' bounds (a skinned one's: each joint's own vertices' box
     * under that joint's palette, so every vertex is inside; a billboard's sphere, a lift's range) into screen
     * rectangles, clipped to the screen and the near plane and grown by 1.5 render texels, and depth ranges, and the
     * resolve drops the history inside them at those depths. The cheapest mode (no second draw of a skinned body, no
     * mask), at the price of the ground round a moving body (in its box, at its depths) losing its anti-aliasing while
     * the body moves. The box is the bounds' corners' (bent, and lifted by the heightfield under them, along world y):
     * under a strong bend, a tilted lifted instance, or a surface's displacement (dissolve, shatter) a part can fall
     * outside it and keep its history. */
    BTBH_GPU_SCENE_TAAU_MOVING_BOXES = 1u << 1
    /* (Bits 2 and up: refused.) */
};

typedef enum BTBHGPUSceneTonemapMode {
    BTBH_GPU_SCENE_TONEMAP_REINHARD = 0,
    BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL = 1,
    BTBH_GPU_SCENE_TONEMAP_ACES = 2,
    BTBH_GPU_SCENE_TONEMAP_COUNT = 3
} BTBHGPUSceneTonemapMode;

typedef enum BTBHGPUSceneRadianceCascadesTier {
    BTBH_GPU_SCENE_RC_OFF = 0,
    BTBH_GPU_SCENE_RC_LOW = 1,
    BTBH_GPU_SCENE_RC_HIGH = 2,
    BTBH_GPU_SCENE_RC_AUTO = 3
} BTBHGPUSceneRadianceCascadesTier;

typedef enum BTBHGPUSceneRadianceCascadesBackend {
    BTBH_GPU_SCENE_RC_BACKEND_HOLOGRAPHIC = 0
} BTBHGPUSceneRadianceCascadesBackend;

/* BTBHGPUSceneRadianceCascades.debug_view: the scene shows one of the cascades' buffers instead of the frame. A debug
 * view shows the cascades alone: the frame's HBAO, SSAO, reflections, bloom, fog and vignette are off, and since 0.10.0
 * the transparent and refracting batches aren't drawn over it either (before, they were, so that Be The Bullet Hell
 * v2's additive night overlays read as the cascades' light in the views). The tone mapping and grading still apply.
 * Frames without a debug view are unchanged. */
typedef enum BTBHGPUSceneRadianceCascadesDebugView {
    BTBH_GPU_SCENE_RC_DEBUG_NONE = 0,
    BTBH_GPU_SCENE_RC_DEBUG_CASCADE_0 = 1,
    BTBH_GPU_SCENE_RC_DEBUG_CASCADE_1 = 2,
    BTBH_GPU_SCENE_RC_DEBUG_CASCADE_2 = 3,
    BTBH_GPU_SCENE_RC_DEBUG_CASCADE_3 = 4,
    BTBH_GPU_SCENE_RC_DEBUG_HIT_DISTANCE = 5,
    BTBH_GPU_SCENE_RC_DEBUG_CONFIDENCE = 6,
    BTBH_GPU_SCENE_RC_DEBUG_FINAL_INDIRECT = 7,
    BTBH_GPU_SCENE_RC_DEBUG_FALLBACK_REASON = 8,
    BTBH_GPU_SCENE_RC_DEBUG_DIRECTIONAL_SOURCE = 9,
    BTBH_GPU_SCENE_RC_DEBUG_DIRECT_LIGHT = 10
} BTBHGPUSceneRadianceCascadesDebugView;

typedef enum BTBHGPUSceneRadianceCascadesFallbackReason {
    BTBH_GPU_SCENE_RC_FALLBACK_NONE = 0,
    BTBH_GPU_SCENE_RC_FALLBACK_DISABLED = 1,
    BTBH_GPU_SCENE_RC_FALLBACK_CAPABILITY_UNAVAILABLE = 2,
    BTBH_GPU_SCENE_RC_FALLBACK_SHADER_UNAVAILABLE = 3,
    BTBH_GPU_SCENE_RC_FALLBACK_PIPELINE_CREATION_FAILED = 4,
    BTBH_GPU_SCENE_RC_FALLBACK_RESOURCE_ALLOCATION_FAILED = 5,
    BTBH_GPU_SCENE_RC_FALLBACK_DISPATCH_FAILED = 6,
    BTBH_GPU_SCENE_RC_FALLBACK_INVALID_CONFIGURATION = 7,
    /* Since 0.16.0 (RFC 0014): a frame of two scene views (btbh_gpu_window_scene_present_views), or of one clipped to a
     * part of the frame, draws without the cascades. Their history starts afresh on the next frame that runs them. */
    BTBH_GPU_SCENE_RC_FALLBACK_VIEWS = 8
} BTBHGPUSceneRadianceCascadesFallbackReason;

#define BTBH_GPU_RC_MAX_OCCLUSION_CASCADES 3u

typedef enum BTBHGPUSceneRadianceEmitterShape {
    BTBH_GPU_SCENE_RADIANCE_EMITTER_DISK = 0,
    BTBH_GPU_SCENE_RADIANCE_EMITTER_RECTANGLE = 1,
    BTBH_GPU_SCENE_RADIANCE_EMITTER_SEGMENT = 2
} BTBHGPUSceneRadianceEmitterShape;

typedef enum BTBHGPUSceneRadianceEmitterClass {
    BTBH_GPU_SCENE_RADIANCE_EMITTER_CLASS_HERO = 0,
    BTBH_GPU_SCENE_RADIANCE_EMITTER_CLASS_WORLD = 1,
    BTBH_GPU_SCENE_RADIANCE_EMITTER_CLASS_PICKUP = 2,
    BTBH_GPU_SCENE_RADIANCE_EMITTER_CLASS_TRANSIENT = 3
} BTBHGPUSceneRadianceEmitterClass;

typedef struct BTBHGPUSceneRadianceEmitter {
    uint64_t stable_id;
    /* The field is drawn from above: the source's footprint lies round position_x and position_z. position_y is the
     * direct light's height (direct_energy), and with BTBHGPUSceneRadianceCascades.source_tops 1 the base of the
     * source's top (top_above). */
    float position_x;
    float position_y;
    float position_z;
    float radius;
    /* A segment's width (shape SEGMENT; kept between 0.16 and 2 times the radius) and the direct light's range. It
     * is no vertical extent: the field's sources have none, unless source_tops gives them a top (top_above). */
    float height;
    float red;
    float green;
    float blue;
    float energy;
    float direct_energy;
    float direction_x;
    float direction_y;
    float direction_z;
    float inner_cutoff;
    float outer_cutoff;
    BTBHGPUSceneRadianceEmitterShape shape;
    BTBHGPUSceneRadianceEmitterClass light_class;
    /* With BTBHGPUSceneRadianceCascades.source_tops 1: the source's top stands this far above position_y (world
     * units; finite and at least 0; 0 puts the top at position_y). A ray piece that starts higher than the top
     * passes over the source, so a large value makes the source a column that lights every height, as without
     * tops. A spot (inner_cutoff and outer_cutoff set) has its top over its footprint, at least 1.5 field texels
     * round it. Ignored, and not checked, with source_tops 0. (RFC 0010, since 0.10.0, in the four bytes that were
     * reserved.) */
    float top_above;
} BTBHGPUSceneRadianceEmitter;

typedef struct BTBHGPUSceneRadianceCascadesOcclusionCascade {
    float origin_world_x;
    float origin_world_z;
    float cell_size;
    uint32_t width;
    uint32_t height;
    uint64_t revision;
    const float *samples;
} BTBHGPUSceneRadianceCascadesOcclusionCascade;

typedef struct BTBHGPUSceneRadianceCascades {
    BTBHGPUSceneRadianceCascadesTier tier;
    BTBHGPUSceneRadianceCascadesBackend backend;
    BTBHGPUSceneRadianceCascadesDebugView debug_view;
    float auto_frame_budget_milliseconds;
    float indirect_intensity;
    uint32_t emitter_count;
    int32_t hero_omni_emitter_index;
    uint32_t occlusion_cascade_count;
    uint8_t allow_auto_transition;
    uint8_t invalidate;
    /* Only add light: no sky or sun at the field's edges, and every surface takes the bounce light
     * of what glows on top of the scene's own lighting (rather than being lit again by the
     * cascades). */
    uint8_t additive;
    /* 0: as before: every source lights every ray that crosses it, at any height. 1: sources have tops (RFC 0010,
     * since 0.10.0, in the byte that was reserved[0]).
     * - A material source's top (a batch the cascades take light from: unlit and no rc_receiver, or with an
     *   emission) is the highest world height of its glowing fragments in each field texel. An emitter's is
     *   position_y + top_above.
     * - A ray piece passes over a source whose top lies lower than the height the piece starts from, less a
     *   twentieth of a field texel (cell_size / 20): the top of the occluder it starts in
     *   (occlusion_cascades[0].samples), or 0 outside one. It takes none of the source's light then and isn't
     *   dimmed by it. Occluders stop rays as before.
     * - The cascades share ray pieces between receivers, and each piece starts from its own height, so the test
     *   shields only what lies past the pieces that start on a roof. A band along a roof's edge still takes a street
     *   glow's light, and a glow farther out reaches further in. Measured (RFC 0010's implementation notes): a lamp
     *   head half a cell out from a two-storey facade leaves 16 % of its light in the roof's interior on Be The
     *   Bullet Hell v2's High field (0 % on its Low); one a cell out leaves 78 % (75 %).
     * - Steep faces (a normal less than 45 degrees from level) look the field up half a texel out from their wall,
     *   on the street side, so a facade keeps the street's glow up its whole height, as without tops.
     * - The cascades then read the field where its texels lie. With 0 they read it half a texel toward +x and +z, as
     *   before, which sets the two directions along each axis a texel apart; with tops that made the shield depend
     *   on which way a street runs. So 1 also moves the field's light by half a texel toward -x and -z.
     * - Needs this release's radiance-cascade shaders (production_hrc_trace.comp and its siblings): with older ones
     *   the present fails with BTBH_GPU_INVALID_ARGUMENT, naming the trace shader (SPIR-V; Metal libraries aren't
     *   checked).
     * Other values, and with 1 an emitter's top_above that isn't finite or is below 0, are an invalid
     * configuration, as the struct's other bad values are: the cascades are off for that present
     * (BTBH_GPU_SCENE_RC_FALLBACK_INVALID_CONFIGURATION in the report's status) and the frame draws without them.
     * Turning it on or off changes the field's light; the temporal history follows over a few frames, or at once
     * with invalidate. */
    uint8_t source_tops;
    const BTBHGPUSceneRadianceEmitter *emitters;
    BTBHGPUSceneRadianceCascadesOcclusionCascade
        occlusion_cascades[BTBH_GPU_RC_MAX_OCCLUSION_CASCADES];
} BTBHGPUSceneRadianceCascades;

/* Defined when BTBHGPUSceneRadianceCascades.source_tops and BTBHGPUSceneRadianceEmitter.top_above exist (since
   0.10.0, RFC 0010). */
#define BTBH_GPU_SCENE_HAS_RC_SOURCE_TOPS 1

typedef struct BTBHGPUSceneRadianceCascadesPassTelemetry {
    double cpu_prepare_milliseconds;
    double cpu_pipeline_prepare_milliseconds;
    double cpu_resource_prepare_milliseconds;
    double cpu_trace_encode_milliseconds;
    double cpu_merge_up_encode_milliseconds;
    double cpu_merge_down_encode_milliseconds;
    double cpu_reproject_encode_milliseconds;
    double cpu_finish_encode_milliseconds;
    double cpu_blur_encode_milliseconds;
    double cpu_resolve_encode_milliseconds;
    double cpu_reconstruct_encode_milliseconds;
    double cpu_compose_encode_milliseconds;
    uint32_t trace_dispatch_count;
    uint32_t merge_up_dispatch_count;
    uint32_t merge_down_dispatch_count;
    uint32_t reproject_dispatch_count;
    uint32_t finish_dispatch_count;
    uint32_t blur_dispatch_count;
    uint32_t resolve_dispatch_count;
    uint32_t reconstruct_dispatch_count;
    uint32_t compose_draw_count;
    uint32_t temporal_history_valid;
    uint32_t temporal_phase;
    uint32_t fresh_quadrant_count;
    uint32_t reserved;
} BTBHGPUSceneRadianceCascadesPassTelemetry;

typedef struct BTBHGPUSceneRadianceCascadesStatus {
    BTBHGPUSceneRadianceCascadesTier requested_tier;
    BTBHGPUSceneRadianceCascadesTier active_tier;
    BTBHGPUSceneRadianceCascadesTier pending_tier;
    BTBHGPUSceneRadianceCascadesBackend requested_backend;
    BTBHGPUSceneRadianceCascadesBackend active_backend;
    BTBHGPUSceneRadianceCascadesFallbackReason fallback_reason;
    uint32_t internal_width;
    uint32_t internal_height;
    uint32_t generation;
    uint32_t sample_count;
    double cpu_encode_milliseconds;
    BTBHGPUSceneRadianceCascadesPassTelemetry pass_telemetry;
} BTBHGPUSceneRadianceCascadesStatus;

/* A second texture set for a batch (BTBHGPUSceneGeometryBatch.world_detail, RFC 0008, since 0.6.0), projected
 * from the batch's flat world position (before world_curvature bends it) instead of read through the mesh's
 * TEXCOORD_0. It multiplies the albedo, adds its normal's tilt to the first set's, and scales the occlusion and
 * the roughness; metalness and emission are untouched. The host owns it; the renderer reads it during the present
 * call only, so one detail can serve any number of batches. A batch with world_detail NULL, or one whose three
 * textures are NULL, draws exactly as before; so does a refracting batch (BTBH_GPU_SCENE_SURFACE_REFRACT), which
 * samples no material.
 *
 * The projection, by the face's own normal N (from the position's screen derivatives, turned to the side of the
 * vertex normal; to the camera's where the vertex normal lies in the face's plane):
 * - Level faces (N within level_degrees of straight up or down): u = x / level_tile[0], v = -z / level_tile[1]
 *   (north), seen from above; a face that looks down takes v = +z (it is seen from below). The tangent is +x made
 *   orthogonal to N.
 * - Other faces: T = normalize(cross(up, N)) (to the right seen from the front), B = cross(N, T) (up the face),
 *   u = dot(P, T) / wall_tile[0], v = dot(P, B) / wall_tile[1]: the height on vertical walls, the distance up
 *   the slope on pitched faces (not stretched). Where a pitched face meets a wall, v jumps.
 * - The frame is (T, cross(N, T), N). The image's top lies toward +v (as an OpenGL normal map's +Y): upright on
 *   walls, up the slope on pitched faces, to the north on level faces. The texture coordinate is (u, -v) plus the
 *   seed's offset.
 * Load the textures with BTBH_GPU_TEXTURE_WRAP_REPEAT. Static geometry only: on anything that moves (skinned
 * units, billboards, wind, a dissolve's drift) the pattern slides. */
typedef struct BTBHGPUSceneWorldDetail {
    /* Its rgb times albedo_scale multiplies the albedo; alpha unused. NULL: no albedo change (or the albedo in
     * the ORM's blue, BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE). */
    BTBHGPUTexture *albedo_texture;
    /* Tangent space in the frame above, OpenGL +Y, linear: xy are read and z is rebuilt (two channels are
     * enough). Its tilt times normal_scale is added to the first set's (as surface gradients). NULL: no tilt. */
    BTBHGPUTexture *normal_texture;
    /* Linear. r multiplies the occlusion; g times roughness_scale multiplies the roughness; b unused, or the
     * grey albedo multiplier with BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE. NULL: neither changes. */
    BTBHGPUTexture *orm_texture;
    /* World units one repeat of the textures covers, along u and v; each must be finite and above 0. */
    float level_tile[2];
    float wall_tile[2];
    float albedo_scale;        /* 0 means 1. Be The Bullet Hell v2: 1.25 (a linear mean of 0.8 to 1) */
    float normal_scale;        /* 0 means 1 */
    float roughness_scale;     /* 0 means 1. Be The Bullet Hell v2: 1.25 (its g of 0.8 keeps the roughness) */
    float level_degrees;       /* 0 means 18; below 90 */
    /* Which of the instance's four custom floats seeds an offset of the pattern: 0 none (every instance shares
     * it, anchored at the world's origin), 1..4 x..w. The seed is rounded to a whole number (exact up to 2^24);
     * different whole numbers give unrelated offsets in [0, 1) of a repeat along u and v. Give every instance of
     * a building the same seed (its lot's index). The surface variants that read custom floats (DISSOLVE x y z,
     * SHATTER y z w, GLITTER x) leave the others free. */
    uint8_t seed_component;
    uint8_t flags;             /* BTBH_GPU_SCENE_WORLD_DETAIL_* bits; 0 */
    uint8_t reserved[2];       /* 0 */
} BTBHGPUSceneWorldDetail;

/* BTBHGPUSceneWorldDetail.flags (since 0.6.0). */
enum {
    /* The grey albedo multiplier is the ORM texture's blue channel, linear like the rest of it (times
     * albedo_scale, as albedo_texture's rgb would be): the set is two textures and two samples. albedo_texture
     * must be NULL and orm_texture set. Be The Bullet Hell v2's layout. */
    BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE = 1u << 0
};

/* The most entries a world-detail table holds (BTBHGPUSceneWorldDetailTable.entry_count, since 0.8.0). */
#define BTBH_GPU_SCENE_WORLD_DETAIL_TABLE_MAX_ENTRIES 8u
/* An entry's normal_layer or orm_layer: that map is absent. Also the vertex index that means "no detail". */
#define BTBH_GPU_SCENE_WORLD_DETAIL_NO_LAYER 255u

/* One entry of a world-detail table (RFC 0009, since 0.8.0): the eight floats of BTBHGPUSceneWorldDetail (same
 * names, order and meaning, same zero values; they are that struct's bytes 24..55, so a host can copy them across),
 * then the layers of the table's array it samples. 36 bytes. */
typedef struct BTBHGPUSceneWorldDetailTableEntry {
    float level_tile[2];       /* finite and above 0 */
    float wall_tile[2];        /* finite and above 0 */
    float albedo_scale;        /* 0 means 1 */
    float normal_scale;        /* 0 means 1 */
    float roughness_scale;     /* 0 means 1 */
    float level_degrees;       /* 0 means 18; below 90 */
    /* Layers of BTBHGPUSceneWorldDetailTable.map_layers: the normal (tangent space as BTBHGPUSceneWorldDetail's,
     * OpenGL +Y, xy read and z rebuilt) and the ORM (r occlusion, g roughness factor times roughness_scale, b the
     * grey albedo multiplier times albedo_scale, linear: BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE's layout).
     * BTBH_GPU_SCENE_WORLD_DETAIL_NO_LAYER: that map is absent. A zeroed entry samples layer 0 for both. */
    uint8_t normal_layer;
    uint8_t orm_layer;
    uint8_t flags;             /* 0 */
    uint8_t reserved;          /* 0 */
} BTBHGPUSceneWorldDetailTableEntry;

/* Several world details in one batch, chosen per vertex (BTBHGPUSceneGeometryBatch.world_detail_table, RFC 0009,
 * since 0.8.0). Each vertex's index is the first float of its joint slot (BTBH_GPU_CUSTOM_MESH_DETAIL_INDEX_FLOAT),
 * rounded to the nearest whole number and clamped to 0..255 (NaN is 255): the triangle takes entries[index],
 * projected and blended as a BTBHGPUSceneWorldDetail with BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE (packed
 * only: no coloured albedo). An index at or past entry_count (BTBH_GPU_SCENE_WORLD_DETAIL_NO_LAYER, 255, by convention)
 * leaves the triangle without a detail. All three vertices of a triangle must carry the same index (which vertex
 * gives a flat value differs between graphics APIs). Meant for custom meshes and unskinned models whose joint slot
 * the host writes: a skinned batch takes entry 0 everywhere (its joints are bones), and so does a model loaded
 * without joints. Not for an SDF terrain's chunks, whose joint slots hold layer weights. A static batch with a table
 * draws with production_model_detail_table.vert from the directory of the static vertex shader the present is
 * given (a present without that file fails, naming it); the others with production_model.vert, which doesn't read
 * the index. The host owns the table and its entries; the renderer reads them during the present call only, so
 * one table can serve any number of batches. 24 bytes on 64-bit. */
typedef struct BTBHGPUSceneWorldDetailTable {
    /* A 2D array texture (btbh_gpu_window_texture_array_*), linear, made with BTBH_GPU_TEXTURE_WRAP_REPEAT, that
     * holds every entry's maps. NULL: the batch draws as without a table. */
    BTBHGPUTexture *map_layers;
    const BTBHGPUSceneWorldDetailTableEntry *entries;
    uint32_t entry_count;      /* 1..BTBH_GPU_SCENE_WORLD_DETAIL_TABLE_MAX_ENTRIES */
    uint8_t seed_component;    /* as BTBHGPUSceneWorldDetail.seed_component, for every entry */
    uint8_t flags;             /* 0 */
    uint8_t reserved[2];       /* 0 */
} BTBHGPUSceneWorldDetailTable;

/* A static batch drawn on a heightfield (BTBHGPUSceneGeometryBatch.height_lift, RFC 0012, since 0.11.0). After its
 * instance's matrix and the wind, every vertex rises by height_scale * h(u, v) + height_offset, h read bilinearly
 * from the heightfield (btbh_gpu_window_heightfield_create) at u = x * world_to_uv[0] + world_to_uv[2] and
 * v = z * world_to_uv[1] + world_to_uv[3], x and z the vertex's flat world position. Its normal and tangent tilt with
 * the heightfield's slope there, unless BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS. The fragment shaders see the lifted
 * world position (lighting, the world detail, the procedural detail's height terms, the fog). FSR 3's previous
 * position is lifted at its own xz: a static instance on a fixed field gets no motion from the lift. The host owns
 * it; the renderer reads it during the present call only, so one lift can serve any number of batches. 40 bytes on
 * 64-bit. A lift with heightfield NULL draws as no lift (only its flags and reserved are checked then). */
typedef struct BTBHGPUSceneHeightLift {
    BTBHGPUTexture *heightfield;     /* btbh_gpu_window_heightfield_create, of the present's window */
    float world_to_uv[4];            /* u scale, v scale, u offset, v offset; finite, the scales not 0 */
    float height_scale;              /* world units per unit of h; finite; 0 means 1 */
    float height_offset;             /* world units added; finite */
    uint32_t flags;                  /* BTBH_GPU_SCENE_HEIGHT_LIFT_* bits */
    uint32_t reserved;               /* 0 */
} BTBHGPUSceneHeightLift;

/* BTBHGPUSceneHeightLift.flags (since 0.11.0). */
enum {
    /* The normals and tangents stay as the instance's matrix gives them: a lifted batch that keeps its shading (an
     * unlit overlay, a decal). Positions lift as without it. */
    BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS = 1u << 0
};

/* The widest and tallest heightfield (btbh_gpu_window_heightfield_create, since 0.11.0); the smallest is 2 x 2. */
#define BTBH_GPU_HEIGHTFIELD_MAX_SIZE 4096u

/* A batch whose surface flows (BTBHGPUSceneGeometryBatch.water_flow, RFC 0035, since 0.43.0, asked for by Be The
 * Bullet Hell v2 for its simulated river and harbour currents): the classic two-phase flow map (Vlachos, "Water Flow in
 * Portal 2", SIGGRAPH 2010). At each pixel the scene shader reads flow at u = x * world_to_uv[0] + world_to_uv[2] and
 * v = z * world_to_uv[1] + world_to_uv[3] (x and z the flat world position, after the height lift and before
 * world_curvature, as the lift's own), through the renderer's clamped, linear sampler at its first mip. Its
 * r and g give the velocity along world x and z, v = (rg * 2 - 1) * speed_scale * a world units a second (0.5 is still;
 * 128 in 8 bits is a 255th of speed_scale, not none); b is foam; a how much of the flow applies (0: the pixel draws as
 * without it, to the byte). Beyond the map (u or v outside 0..1) a counts as 0, so the batch draws there as without a
 * flow (the clamped edge would repeat the edge texels' flow out to the horizon); fade a toward 0 over a few texels
 * before the map's edge, where the moved texture would otherwise meet the unmoved one in a seam.
 * - Two phases: p0 = fract(time / period) and p1 = fract(p0 + 1/2) (computed on the CPU in double, from the float
 *   time: pass it wrapped, see time below). Each moves the batch's texture coordinate (after uv_scale and uv_offset)
 *   back along the flow by the velocity times its age, p * period seconds, in texture repeats:
 *   v * texture_per_world * uv_scale; a displacement longer than strength repeats is shortened to strength. The
 *   texture velocity takes the batch's uv_scale alone: it assumes the mesh's texture coordinate runs along world x and
 *   z at texture_per_world, so an instance's rotation or scale, INSTANCE_UV_RECT's per-instance scale and texture
 *   coordinates not aligned with x and z aren't followed. The albedo (with its alpha) and the normal map are read at
 *   both coordinates, with the unmoved coordinate's gradients (so the flow's shear doesn't blur their mips; FSR 3's mip
 *   bias still applies), and blended, phase 1 weighing w = |1 - 2 p0| and phase 0 1 - w (each weighs 0 when its
 *   displacement jumps back); the two normals (xy read, z rebuilt, as the scene shader reads a normal map) blend and
 *   are renormalized. A phase the flow doesn't move reads as without a flow. Emission and the ORM keep the unmoved
 *   coordinate.
 * - Foam: after the blend the albedo goes toward white by f = b * foam * a (clamped to 0..1), and the roughness toward
 *   1 with it (foam is matte).
 * - BTBH_GPU_SCENE_SURFACE_WATER and BTBH_GPU_SCENE_SURFACE_PIXEL_WATER: their waves are evaluated twice, at the flat
 *   world position less each phase's displacement in world units (shortened as its texture displacement is: strength
 *   limits the texture displacement, so with texture_per_world 0 the world displacement isn't limited), and blended
 *   by the same weights; f is added to the crests' foam instead of whitening the albedo.
 * - The _flow twins: a batch with a flow draws with the twin of the plain lit file its frame picks
 *   (production_model_flow.frag under the sun's and the omni shadow, _2d_shadows_flow under the sun's alone,
 *   _unshadowed_flow without, and _rc_flow, _rc_2d_shadows_flow, _rc_unshadowed_flow under the radiance cascades),
 *   its lit and unlit paths, opaque and transparent, in pipelines of their own. They are found beside the host's
 *   fragment shader (fragment_shader_path) by those names; a present or prewarm that needs one that isn't there (the
 *   shaders of a renderer before 0.43.0) fails with BTBH_GPU_INVALID_ARGUMENT naming it. Every other file keeps
 *   0.42.0's bytes. The cover and _fade files have no twin, so a batch with a flow and a cover bit (flags2 COVER_0 or
 *   COVER_1, whether or not the window has a cover), the height fade's bit or still ice (SURFACE_ICE, which draws with
 *   the cover files) is refused, and so is one with the soft fade's bit (flags2 SOFT_FADE) or IN_VOLUMES, whose looks
 *   only the _soft files (the fast unlit shader's and, since 0.45.0, the scene files') and the fast unlit shader's
 *   _volumes files draw. The shadow maps, the depth prepass and the cascades'
 *   material sources take the batch unmoved (the alpha cut-off there at the unmoved coordinate).
 * - The fast unlit shader reads no flow: an unlit see-through batch with a flow draws with the lit twin's unlit path
 *   (a flow that moves nothing draws there the fast unlit shader's pixels, within a few levels; its unlit relief
 *   reads the unmoved coordinate).
 * - A lean frame (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) ignores the flow: the batch draws as with water_flow NULL
 *   (its lean file; an unlit see-through one the fast unlit shader), and nothing of the flow is checked or refused
 *   there, as nothing of it is drawn. A lean prewarm makes no twin.
 * - Prewarm (btbh_gpu_window_scene_prewarm, _prewarm_views, _prewarm_render_to_target and its _view form): a batch
 *   with a flow, outside a lean frame, makes its twin's pipelines (the flow is checked as a present checks it, so give
 *   a valid one; its values don't change the pipeline). Prewarm each flowing template with its flow set in each
 *   setting its frames draw it with; without it the first frame with a flow makes the twin's pipeline then. A
 *   flowing batch's prewarm makes its twin's pipelines only: a template also drawn without a flow needs a prewarm
 *   without it too.
 * - Cost: on a flowing batch's pixels one read of the flow map, the albedo and the normal map read unmoved and
 *   again at each phase the flow moves (the water surfaces: their waves twice): on the RTX 3070 Ti at 1920x1080 about
 *   0.05 ms more for a screen of lit water, 0.23 ms for one of SURFACE_WATER. Batches without a flow pay
 *   nothing: their shaders and pipelines are 0.42.0's.
 * The host owns it; the renderer reads it during the present call only, so one flow can serve every water batch of a
 * frame (v2: its simulation window's texture, updated with btbh_gpu_texture_update_rgba8_ex). 64 bytes on 64-bit. */
typedef struct BTBHGPUSceneWaterFlow {
    /* RGBA8 UNORM, 2D (btbh_gpu_window_texture_create_rgba8_ex with BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR), of the
     * present's window: r, g the velocity along world x, z as 0.5 + v / (2 * speed_scale); b foam 0..1; a coverage
     * 0..1. Its own filter, wrap and mips are unused. Must not be NULL. */
    BTBHGPUTexture *flow;
    float world_to_uv[4];          /* flow u = x * [0] + [2], v = z * [1] + [3] (flat world, as the height lift's) */
    /* The batch's mesh texture coordinate per world unit along x and z, before uv_scale (v2's kit water: 0.25, 0.25);
     * the renderer multiplies by the batch's uv_scale_x and uv_scale_y. Negative where the coordinate runs against
     * the axis. */
    float texture_per_world[2];
    float speed_scale;             /* world units a second at r or g = 1 (0.5 is still) */
    float period;                  /* seconds of one phase; above 0 */
    float strength;                /* the longest displacement a phase makes, in texture repeats (0..1; clamped) */
    float foam;                    /* the gain of b on the albedo (0: none; below 0 counts as 0) */
    /* Seconds, the host's clock, wrapped: a float, which steps by 4 ms at 10 hours and 8 ms at a day, so pass
     * (float)fmod(clock, k * period) for any whole k (the phases depend only on time / period modulo 1): a clock
     * passed as it is makes the flow stutter after hours. */
    float time;
    uint32_t flags;                /* 0 */
    uint32_t reserved[2];          /* 0 */
} BTBHGPUSceneWaterFlow;

typedef struct BTBHGPUSceneGeometryBatch {
    BTBHGPUSceneGeometryKind kind;
    BTBHGPUModel *model;
    BTBHGPUCustomMesh *custom_mesh;
    BTBHGPUAnimationLibrary *animation_library;
    BTBHGPUAnimationPose *animation_pose;
    uint32_t animation_index;
    float animation_time;
    int32_t material_slot;
    BTBHGPUInstanceBuffer *instance_buffer;
    uint32_t first_instance;
    uint32_t instance_count;
    BTBHGPUTexture *albedo_texture;
    uint8_t albedo_red;
    uint8_t albedo_green;
    uint8_t albedo_blue;
    uint8_t albedo_alpha;
    float uv_scale_x;
    float uv_scale_y;
    float uv_offset_x;
    float uv_offset_y;
    BTBHGPUTexture *normal_texture;
    BTBHGPUTexture *orm_texture;
    float normal_scale;
    float occlusion;
    float roughness;
    float metalness;
    BTBHGPUTexture *emission_texture;
    uint8_t emission_red;
    uint8_t emission_green;
    uint8_t emission_blue;
    uint8_t emission_alpha;
    float emission_energy;
    BTBHGPUSceneBlendMode blend_mode;
    BTBHGPUSceneBillboardMode billboard_mode;
    BTBHGPUSceneDepthCompare depth_compare;
    float alpha_cutoff;
    BTBHGPUSceneDepthCompare stencil_compare;
    BTBHGPUSceneCullMode cull_mode;
    BTBHGPUSceneStencilOperation stencil_fail;
    BTBHGPUSceneStencilOperation stencil_depth_fail;
    BTBHGPUSceneStencilOperation stencil_pass;
    uint8_t stencil_reference;
    uint8_t stencil_mask;   // The stencil's compare and write mask: 0xff whenever the stencil is on (a stencil other
                            // than reference 0, ALWAYS, KEEP, KEEP, REPLACE); since 0.28.1 another mask is refused
                            // ("stencil_mask"), before it drew with whichever mask its pipeline was made with.
    uint8_t transparency_enabled;
    uint8_t unlit_enabled;  // 1: unlit; 2: unlit, darkened in the primary directional shadow; 3: as 2, and with
                            // the soft sun shadow filter through four plain comparison taps (no soft penumbra:
                            // see-through layers drawn many times)
    uint8_t spot_shadow_visible;
    /* An unlit surface that takes the radiance cascades' bounce light (added to its colour) and is no
     * source of it (unlit surfaces are, unless this is set). A lit batch that should be no source sets
     * BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE instead. */
    uint8_t rc_receiver;
    /* BTBHGPUSceneReactiveMode: how a transparent batch marks FSR 3's reactive mask; 0 as before. */
    uint8_t reactive_mode;
    BTBHGPUSceneSurfaceVariant surface_variant;
    float surface_time;
    float surface_parameters0[4];
    float surface_parameters1[4];
    /* Procedural surface detail: x albedo variation, y bump height (render units), z noise cells per render
     * unit, w the pattern (BTBH_GPU_SCENE_DETAIL_*). Patterns 1..6 need z above 0; pattern 7 needs x, y and z at
     * 0. A zeroed batch has none. */
    float detail_parameters[4];
    /* How it takes part in the horizon-based ambient occlusion (ssao_enabled 2): BTBHGPUSceneSSAOMode (0:
     * fully). Procedural pixel water is never darkened by it where it is water. */
    uint8_t ssao_mode;
    /* BTBH_GPU_SCENE_BATCH_* bits (since 0.5.0, in a byte that was ssao_reserved[0]). 0 draws as before; a bit the renderer doesn't know fails the present with
     * BTBH_GPU_INVALID_ARGUMENT. */
    uint8_t flags;
    /* BTBH_GPU_SCENE_BATCH_FLAGS2_* bits, the batch flags' second byte (since 0.12.0: byte 254 on 64-bit, right after
     * flags, which was ssao_reserved[0], so the struct kept its 288 bytes (296 since 0.43.0's water_flow); it was in
     * the run key already, and still is). Its bits are its own: they don't go in flags. 0 draws as before; a bit the
     * renderer doesn't know fails the present with BTBH_GPU_INVALID_ARGUMENT (0.11.0 and older ignore this byte). */
    uint8_t flags2;
    /* BTBH_GPU_SCENE_BATCH_FLAGS3_* bits, the batch flags' third byte (since 0.45.0: byte 255 on 64-bit, right after
     * flags2, which was ssao_reserved[0], the batch's last spare byte, so the struct keeps its 296 bytes; it was in the
     * run key already, and still is). 0 draws as before; a bit the renderer doesn't know fails the present with
     * BTBH_GPU_INVALID_ARGUMENT (0.44.0 and older ignore this byte: they never read it). As ssao_reserved no release
     * said it must be 0 or checked it: a host that leaves junk in it gets BTBH_GPU_INVALID_ARGUMENT, or bit 0's face
     * normal, since 0.45.0. Zero it. */
    uint8_t flags3;
    /* NULL: drawn as before. Otherwise the batch is ground that this terrain may dig through
     * (btbh_gpu_sdf_terrain.h, since 0.5.0): where the terrain's patch has taken over from the base (a crater,
     * a mound's foot, paint), its fragments that don't lie more than a tenth of a cell under the patch's top
     * surface at their flat world XZ are discarded, in the colour, depth, shadow and radiance-cascade passes.
     * Until the terrain has a dig mask (it is attached to this window and a patch exists), the batch draws
     * exactly as with NULL. */
    const BTBHGPUSdfTerrain *dug_by;
    /* NULL: drawn as before. Otherwise the batch's second texture set, projected from the world position
     * (BTBHGPUSceneWorldDetail, RFC 0008, since 0.6.0). Several batches may point at one. A detail that isn't
     * valid fails the present with BTBH_GPU_INVALID_ARGUMENT, naming the batch. A batch whose detail has a
     * texture leaves the fast unlit pipeline, and needs the scene shaders from 0.6.0: with SPIR-V shaders that
     * don't sample it, the present fails with the shader's path. */
    const BTBHGPUSceneWorldDetail *world_detail;
    /* NULL: drawn as before. Otherwise world details chosen per vertex from a table over one array texture
     * (BTBHGPUSceneWorldDetailTable, RFC 0009, since 0.8.0). Several batches may point at one. A table that isn't
     * valid fails the present with BTBH_GPU_INVALID_ARGUMENT, naming the batch; so does a batch with both a table
     * whose map_layers is set and a world_detail with a texture (a world_detail without textures may stay). A
     * refracting batch ignores it, as it does world_detail. A batch whose table has map_layers leaves the fast
     * unlit pipeline, and needs the scene shaders from 0.8.0: with SPIR-V shaders that don't sample it, the
     * present fails with the shader's path. */
    const BTBHGPUSceneWorldDetailTable *world_detail_table;
    /* NULL: drawn as before. Otherwise the batch's vertices are lifted by a heightfield (BTBHGPUSceneHeightLift,
     * RFC 0012, since 0.11.0), in every pass that draws it: opaque, transparent, unlit (the fast unlit pipeline too),
     * additive, soft particles and refraction. Several batches may point at one. A lift that isn't valid fails the
     * present with BTBH_GPU_INVALID_ARGUMENT, naming the batch; so does, with its heightfield set, a batch that is
     * animated (animation_library or animation_pose set), a billboard, one with dug_by, or one that would cast a
     * shadow: in 0.11.0 a lifted batch casts none, so it must be transparent (transparency_enabled), or set
     * BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW (or have its directional_shadow_visibility byte 0, and its byte 0 in every
     * scene view's shadow_visibility: BTBHGPUSceneView, since 0.16.0) and leave spot_shadow_visible 0. The radiance
     * cascades' material sources take it unlifted (they project straight down).
     * A lifted batch draws with production_model_lift.vert (production_model_detail_table_lift.vert with a
     * world-detail table) from the directory of the static vertex shader the present is given; a present without
     * that file fails, naming it. 288 bytes on 64-bit with it (280 in 0.8.0 to 0.10.0). */
    const BTBHGPUSceneHeightLift *height_lift;
    /* NULL: drawn as before. Otherwise the batch's texture coordinates and water surfaces flow by a flow map
     * (BTBHGPUSceneWaterFlow, RFC 0035, since 0.43.0), drawn with the _flow twin of the scene file its frame picks; a
     * lean frame ignores it (the batch draws as with NULL there, and nothing of it is checked).
     * Several batches may point at one. Outside a lean frame, a flow that isn't valid (flow NULL or not a 2D RGBA8
     * UNORM texture of the window; a field not finite; period 0 or less; flags or reserved not 0) fails the present
     * with BTBH_GPU_INVALID_ARGUMENT, naming the batch; so does a batch with a flow and a world_detail with a texture,
     * a world_detail_table with map_layers, the REFRACT, LIT_PARTICLE, FX_CARD or ICE surface, a cover bit or the
     * height fade's bit (the flow map takes the world detail's place in the shader; REFRACT, LIT_PARTICLE and FX_CARD
     * draw no material of their own there; still ice, the cover and the fade draw with files that have no twin), and a
     * present or prewarm whose twin isn't beside the host's fragment shader (shaders from before 0.43.0), naming it.
     * An unlit see-through batch with a flow leaves the fast unlit pipeline for the lit twin's outside a lean frame.
     * 296 bytes on 64-bit with it (288 in 0.11.0 to 0.42.0). */
    const BTBHGPUSceneWaterFlow *water_flow;
} BTBHGPUSceneGeometryBatch;

/* BTBHGPUSceneGeometryBatch.flags (since 0.5.0). */
enum {
    /* The batch is drawn, and shadowed, as usual, but casts into neither directional shadow map (the primary
     * one, the sun's, nor the secondary one): for decals, ground overlays and small props whose shadow isn't
     * worth the shadow pass. Every scene call takes it; with the _with_visibility calls a batch casts only
     * where its directional_shadow_visibility byte lets it too (that array did this before, through those
     * calls only). The spot (or omni) light's shadow is left to spot_shadow_visible, as before: 0 casts
     * none there, so a batch that should cast no shadow at all sets this and leaves spot_shadow_visible 0.
     * A transparent batch casts no shadow either way. Where a shadow map is kept over several frames (an
     * update period above 1), a change of the flag shows at the map's next update. */
    BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW = 1u << 0,
    /* With BTBHGPUScenePost.opaque_sort FRONT_TO_BACK (or FRONT_TO_BACK_LESS_EQUAL): the batch keeps its
     * place in the opaque pass and no other batch is moved across it, for an order that matters in a way the
     * renderer can't see (a coplanar overlay drawn over what it lies on with depth LESS, or with LESS_EQUAL
     * under FRONT_TO_BACK_LESS_EQUAL; the ground deliberately left after the units, so that the units before
     * it are sorted among themselves and it still draws last). Without the sort it changes nothing. */
    BTBH_GPU_SCENE_BATCH_KEEP_ORDER = 1u << 1,
    /* With the radiance cascades on, the batch is no source of their light (since 0.9.0, asked for by Be The
     * Bullet Hell v2): it isn't drawn into their source field, so its emission (and, unlit, its colour) lights
     * nothing round it through them. Everything else stays: it is drawn, glows on screen with its own emission,
     * is lit, takes the cascades' bounce light (lit, or unlit with rc_receiver) and casts its shadows as before.
     * For small glows that add up to an even wash (a city's lit windows and signs at night) while the game's own
     * emitters and glowing batches keep lighting the streets. The cascades' occlusion is the host's
     * (BTBHGPUSceneRadianceCascades.occlusion_cascades), which no batch draws into, so the flag leaves it alone:
     * the batch blocks the cascades' light where that occlusion says so, with or without it. Without the
     * cascades, or on a batch that doesn't glow, it changes nothing. */
    BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE = 1u << 2,
    /* The instance's four custom floats are a rectangle of its textures (RFC 0013, since 0.11.0, asked for by Be The
     * Bullet Hell v2): the texture coordinate, after uv_scale and uv_offset, is multiplied by custom x and y and
     * offset by z and w, so one batch draws every cell of an atlas, a cell per instance. Every static vertex shader
     * takes it (production_model.vert and the table's and the lift's), so it works in every pass that draws the
     * batch: opaque or transparent, lit, unlit (the fast unlit shader too), soft and lit particles, lifted, and the
     * radiance cascades' source pass. Shadows sample no texture and don't change. Static batches only, and not
     * with the surface variants that read the custom floats (DISSOLVE, SHATTER, GLITTER) nor a world detail or table
     * seeded by one (seed_component not 0), nor with BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR: the present fails
     * with BTBH_GPU_INVALID_ARGUMENT, naming the batch. It needs this release's static vertex shaders: with SPIR-V
     * ones that don't read it, the present fails with the shader's path. */
    BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT = 1u << 3,
    /* The batch shadows the sun's light in the particle transmittance map (RFC 0013 phase 2, since 0.14.0, asked for
     * by Be The Bullet Hell v2), on frames where BTBHGPUSceneLighting.particle_shadow is set and the sun's shadow is
     * on (directional_shadow_enabled); otherwise the flag does nothing. Lit particles then darken where other puffs
     * stand between them and the sun (a smoke column's lee side), and with particle_shadow 2 so does the ground.
     * - The map is drawn in sun space, with the sun map's matrix (the one the receivers read, kept over frames as the
     *   sun map is), every frame, after the shadow maps. A billboard faces the sun there (FRONT: its quad in the
     *   matrix's x and y; Y_AXIS: turned round y toward the sun), so a puff shadows with its whole disc; other
     *   batches are drawn as they stand. The camera's fades (soft and near) don't apply.
     * - A fragment's alpha (the albedo's, the vertex's, the instance's and the material's, with the UV rect when the
     *   batch has it) becomes optical depth -ln(1 - min(alpha, 0.999)), times surface_parameters1[3] for a
     *   LIT_PARTICLE (its density, 0 meaning 1); a fragment at alpha 1/255 or less, or below alpha_cutoff, adds
     *   nothing. Each texel keeps one slab: the sum of the optical depths, their mean depth along the sun and the
     *   nearest depth. A receiver before the slab takes all the light, one past it exp(-sum), one inside it the
     *   share of the sum between the front and its depth (the coverage taken as even from the front to twice the
     *   mean). Puffs stacked along a ray count as one column.
     * - The batch casts no other shadow (transparent batches cast none), and every pass draws it as before.
     * - It takes its place in the batch's directional_shadow_visibility byte with the _with_visibility calls (0: it
     *   isn't drawn into the map); BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW doesn't keep it out.
     * - Only on a static (animation_library and animation_pose NULL), unlifted (no height_lift with a heightfield),
     *   undug (dug_by NULL) batch drawn in the transparent pass (transparency_enabled, or a blend other than ALPHA) of
     *   surface variant NONE, SOFT_PARTICLE or LIT_PARTICLE: the present fails with BTBH_GPU_INVALID_ARGUMENT, naming
     *   the batch, on any other. The map's shaders are production_particle_transmittance.vert and .frag, beside the
     *   host's static vertex shader (production_model.vert); a present that draws the map without them fails, naming
     *   the file. */
    BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW = 1u << 4,
    /* The batch receives no spot (or omni) shadow (since 0.10.0, asked
     * for by Be The Bullet Hell v2: its kaiju, the only thing in its spot map, was darkened by its own map): the
     * spot light lights it unshadowed, and spot_occluder_shadow_strength takes none of its light. What it casts is
     * left to spot_shadow_visible, as before; the directional shadows are as before. Needs this release's scene
     * shaders (production_model*.frag); older ones ignore it. */
    BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW = 1u << 5,
    /* The instance's custom x is its light (since 0.11.0, asked for by Be The Bullet Hell v2 for its district
     * blackouts): clamped to 0..1 (1 powered, 0 dark; a NaN is 0), it multiplies on that instance alone
     * - the material's emission (emission_texture times the emission colour times emission_energy),
     * - the glass detail's share of panes lit at night (pattern 5's detail_parameters[1]),
     * - the lamp lens detail's glow (pattern 6),
     * in every pass that draws them (the fast unlit shader too) and in the radiance cascades' source field. Nothing
     * else changes: the albedo (an unlit batch's colour, and its share of the cascades' sources), the glass's panes,
     * tint and reflection, the shading, the surface variants' own glows. At 1 the instance draws byte for byte as
     * without the flag; at 0 as the same batch with emission_energy 0, and detail_parameters[1] 0 on glass or
     * detail_parameters[3] 0 on a lamp lens. Between them the emission and the lens's glow scale with it and the
     * glass keeps that share of its lit panes, each at its full light: as it falls they go out one by one. Read per
     * pixel and taken to the nearest 1/4096 (the value interpolated across a triangle may come a rounding off), so 0,
     * 1 and every k/4096 are exact. Skinned batches take it too. Not with INSTANCE_UV_RECT, DISSOLVE or GLITTER (they read custom x), a world detail or
     * table seeded by custom x (seed_component 1; 2 to 4 are free), a lit particle (its shader doesn't take it) nor a
     * refracting batch (it draws no material): the present fails with BTBH_GPU_INVALID_ARGUMENT, naming the batch. It
     * reaches the shaders as a bit of a uniform word and adds no pipeline. Needs this release's scene shaders
     * (production_model*.frag, production_model_unlit.frag and production_rc_material_source.frag); older ones ignore
     * it, and the instance draws powered. */
    BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR = 1u << 6,
    /* RFC 0036 (since 0.44.0, asked for by Be The Bullet Hell v2): the batch keeps today's shading under the window's
     * cel look (btbh_gpu_window_scene_set_cel_look): it draws byte for byte as with the look off. Ignored without a
     * look, and by a batch the look leaves alone anyway (transparent, unlit, water, glints, ice, particles, FX cards,
     * refraction, glass and lamp lenses). The flags byte's last bit: the next batch flag took ssao_reserved[0] as a
     * third flags byte (flags3, since 0.45.0). A renderer before 0.44.0 refuses the bit (unknown): check
     * BTBH_GPU_SCENE_HAS_CEL_LOOK. */
    BTBH_GPU_SCENE_BATCH_NO_CEL = 1u << 7
};

/* Defined when BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW exists (since 0.10.0). */
#define BTBH_GPU_SCENE_HAS_BATCH_RECEIVES_NO_SPOT_SHADOW 1
/* Defined when BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT exists (RFC 0013, since 0.11.0). */
#define BTBH_GPU_SCENE_HAS_INSTANCE_UV_RECT 1
/* Defined when BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW, BTBHGPUSceneLighting.particle_shadow and the
   BTBH_GPU_SCENE_PARTICLE_SHADOW_* values exist (RFC 0013 phase 2, since 0.14.0). */
#define BTBH_GPU_SCENE_HAS_PARTICLE_SHADOW 1
/* Defined when BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR exists (since 0.11.0). */
#define BTBH_GPU_SCENE_HAS_INSTANCE_LIGHT_FACTOR 1

/* BTBHGPUSceneGeometryBatch.flags2, the batch flags' second byte (since 0.12.0). */
enum {
    /* The batch keeps the radiance cascades' look under BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO (since 0.12.0,
     * asked for by Be The Bullet Hell v2 for its weapon beams and glow sources, while its light overlays draw as
     * without the cascades). That flag draws a transparent unlit batch under additive cascades with the fast unlit
     * shader, as without the cascades, which adds no point light; with this bit the batch draws as it does under the
     * cascades without that flag: with the cascades' scene shader (production_model_rc*.frag), which adds the point
     * lights (eased by point_light_ceiling), the dark scene's darkening, spot and glow (unlit_darkness), and unlit 2
     * and 3's sun shadow. Byte for byte as under the cascades without KEEP_HBAO, over whatever lies behind it.
     * - It matters only for a batch the fast unlit shader would draw (unlit, drawn in the transparent pass, with no
     *   surface variant, no world detail texture and no table with map_layers), under additive cascades with
     *   KEEP_HBAO, outside the cascades' debug views. Everywhere else it changes nothing: without the cascades (the
     *   fast unlit shader, as before), under cascades that aren't additive or without KEEP_HBAO (the scene shader
     *   already), and on opaque or lit batches.
     * - Without BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE the batch takes the pipeline it takes under the cascades without
     *   KEEP_HBAO: no new one, and btbh_gpu_window_scene_prewarm makes it for a batch with the bit; no new shader.
     *   With it (its surface_parameters0.x above 0; since 0.45.0, RFC 0037) it fades, from that shader's _soft twin,
     *   on a pipeline of its own: prewarm a copy with both bits, as that bit says. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK = 1u << 0,
    /* RFC 0019 (lit volumes, btbh_gpu_window_scene_set_volumes): a transparent batch takes the volumes in front of it at
     * its own depth instead of drawing over them (v2's lit smoke and flamethrower and plasma puffs; its shots,
     * telegraphs, discs and pickups stay over them). Honoured where the batch draws with the lit particle shader
     * (BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE) or the fast unlit shader (unlit, drawn in the transparent pass, no surface
     * variant, no world detail texture, no table with map_layers). Elsewhere it is silently ignored and the batch draws
     * as without it: a soft particle, a batch the full scene shader draws, and an unlit batch under the radiance
     * cascades (which take the cascades' scene shader for it) unless they draw it with the fast unlit shader
     * (BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO's transparent part) and it has no
     * BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK. By the batch's blend: straight alpha writes colour * T + S,
     * premultiplied colour * T + alpha * S, additive colour * T, multiplied lerp(1, colour, T) (a filter fades into the
     * fog in front of it), S and T the volumes' in-scatter and transmittance between the camera and the fragment, from
     * the view's grid at the fragment's depth, or at QUALITY_ANALYTIC the media in closed form. On
     * a frame without volumes (an empty frame of a setting included, since 0.19.1) the bit changes nothing (to the
     * byte); with them the batch draws with the shader's
     * _volumes variant (production_particle_lit_volumes.frag, its _2d_shadows_volumes and _unshadowed_volumes siblings,
     * production_model_unlit_volumes.frag) on pipelines of its own, which btbh_gpu_window_scene_prewarm makes for a
     * batch with the bit while volumes are set (since 0.19.1, with BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES, for every
     * batch that could take them). Refused (the present fails with BTBH_GPU_INVALID_ARGUMENT, naming the
     * batch) on a batch drawn in the opaque pass, and (since 0.21.1) with
     * BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES, which asks for the opposite. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES = 1u << 1,
    /* The batch takes the window's first (COVER_0) or second (COVER_1) cover layer where its faces turn up
     * (btbh_gpu_window_scene_set_cover, RFC 0020, since 0.18.0, asked for by Be The Bullet Hell v2 for its biomes).
     * Every pass that draws it with the scene's fragment shader takes it: opaque and transparent, lit and unlit,
     * static, skinned and lifted, with or without a world detail or a table. The cover is laid in the world: on
     * anything that moves its noise slides, and it stays on whatever faces up. Without a layer set, or with that
     * layer's amount 0, the bit changes nothing (to the byte). Refused (the present fails with
     * BTBH_GPU_INVALID_ARGUMENT, naming the batch): both bits. Ignored (since 0.19.1; 0.18.0 refused them) on a batch
     * that can't take a cover: a LIT_PARTICLE or REFRACT batch (their shaders draw no material), and a batch the fast
     * unlit shader would draw (unlit, drawn in the transparent pass, no surface variant, no world detail with a
     * texture, no table with map_layers; under the radiance cascades too). Such a batch draws, joins runs and is
     * prewarmed as without the bits, both bits included, so a template's bit may stay on every kind. While its layer is
     * on, a batch that takes it draws with the cover variant of the scene fragment shader (see
     * btbh_gpu_window_scene_set_cover); while it is off, with the shaders and pipelines it has without the bit.
     * btbh_gpu_window_scene_prewarm makes both for a batch with a bit. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 = 1u << 2,
    BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1 = 1u << 3,
    /* RFC 0016 (the depth prepass, since 0.20.0, asked for by Be The Bullet Hell v2 for its building kit): the batch's
     * depth is drawn first, in a depth-only pass before the opaque pass ("BTBH Scene Depth Prepass"), and the opaque
     * pass then draws the batch with depth LESS_EQUAL against that depth and depth writes off (the depth stays the
     * prepass's, which is the same), so that it shades a pixel only where it is in front. For the opaque occluders that
     * cover most of the frame (a city's buildings): everything else draws as before and tests against that depth.
     * - The prepass draws each flagged batch the frame lets in (the call's scene_visibility and, with views, the view's
     *   visibility) with its own static vertex shader (production_model.vert, _detail_table, _lift or
     *   _detail_table_lift), its cull mode, its instances, its height lift, billboard mode and surface variant with
     *   its time and parameters, through production_shadow_fast.frag (no new shader) into the scene's depth and
     *   stencil, which it clears. Each view in turn, with its camera, clip and visibility, in the view's opaque order
     *   when the opaque sort runs. The opaque pass then loads the depth and stencil instead of clearing them.
     * - The picture is the same (the final depth too, so every reader of it: SSAO, HBAO, SSR, the cascades, the
     *   volumes, the distance pass, the fog, FSR 3), but where two opaque surfaces lie at exactly the same depth: there
     *   a flagged surface shows over one drawn before it (without the bit the first drawn shows), so among flagged
     *   copies of one surface the last drawn shows. One drawn after it with LESS still doesn't show over it, and a
     *   coplanar LESS_EQUAL overlay drawn after it still does. A stencil writer drawn before a flagged surface that hides
     *   it no longer writes where it is hidden (it marks its visible silhouette).
     * - The opaque pass keeps every fragment of a flagged batch (a fragment the prepass drew and the opaque pass
     *   discarded would leave the prepass's depth with no colour: a hole). The scene shader's one discard that a
     *   flagged batch could reach, an albedo alpha (its texture's times the vertex's, the instance's and albedo_alpha /
     *   255) below alpha_cutoff, 0 for a flagged batch, takes only a negative alpha, and the opaque pass pushes the
     *   cut-off as -FLT_MAX for a flagged batch: a fragment whose alpha is negative and finite draws, as one with alpha
     *   0 does (without the bit it is discarded, and what lies behind shows). What is still discarded is an alpha of
     *   -inf: a host's -inf, or a negative product past -FLT_MAX (a vertex alpha times an instance alpha of about
     *   1.8e19 each). Nothing else in the scene shader discards a fragment of a batch that may be flagged (the cover's
     *   variants included).
     * - Refused by the presents (present_instances, _with_visibility, present_views, render_to_target and its _view
     *   form fail with BTBH_GPU_INVALID_ARGUMENT, naming the batch and the reason), whether BTBH_GPU_SCENE_PREPASS is
     *   set or not: a batch the transparent or refraction pass draws (transparency_enabled, a blend other than ALPHA,
     *   REFRACT); depth_compare other than BTBH_GPU_SCENE_DEPTH_LESS; a stencil (anything but reference 0, compare
     *   ALWAYS, KEEP, KEEP, REPLACE); alpha_cutoff above 0; dug_by set; the DISSOLVE or SHATTER surface (their vertices
     *   move and their fragments are cut); an animated model (animation_library or animation_pose set: skinned). The
     *   cover's bits, world details and tables, the height lift, billboards, KEEP_ORDER and every other opaque material
     *   may be flagged.
     * - The prewarms don't refuse those (since 0.21.0, asked for by Be The Bullet Hell v2, whose templates carry the
     *   bit by material across kinds; 0.20.0 refused them there too): btbh_gpu_window_scene_prewarm, _prewarm_views,
     *   _prewarm_render_to_target and its _view form drop the bit from such a batch and prewarm it as without it, with
     *   or without BTBH_GPU_SCENE_PREPASS. The asymmetry is on purpose: a present draws the batch it is given, and a
     *   flagged batch the prepass can't draw fails loudly there (RFC 0016's decision 5: refused, not ignored); a
     *   prewarm only makes pipelines, and the only present that can draw such a batch draws it without the bit, so its
     *   unflagged pipelines are the ones a frame needs. Everything else a prewarm refuses stays refused.
     * - Runs: a flagged batch and an unflagged one otherwise the same continue one run in the shadow pass and the
     *   cascades' material source; the opaque pass parts them while the prepass runs (not with
     *   BTBH_GPU_SCENE_PREPASS=0, whose runs are a frame's without the bit).
     * - Reports: the prepass's draws count in BTBHGPUSceneReport.draw_call_count, not in primitive_draw_count (which
     *   keeps counting the opaque, transparent and refraction passes' meshes), and its encode in
     *   cpu_geometry_encode_milliseconds (and each view report's). With BTBH_GPU_COST_LOG=1, only on frames that drew a
     *   prepass: a split frame gives its GPU time as prepass_ms, a frame's line prepass_tris= and prepass_draws=, a
     *   pass frame's line (BTBH_GPU_COST_PASSES=1) prepass_ms= (less the floor, as its steps; since 0.29.0 n/a, as a
     *   step's, when its piece came back under the floor instead of a number below 0), prepass_tris= and
     *   prepass_draws=, and a model's line (BTBH_GPU_COST_MODEL) prepass_ktris= at its end when the prepass drew it
     *   (its rank still counts the main, shadow and cascade-source triangles).
     * - btbh_gpu_window_scene_prewarm (and _prewarm_views, _prewarm_render_to_target and its _view form) makes, for a
     *   flagged batch, the depth-only pipeline of its vertex shader and cull mode (at most 12) and, instead of its LESS
     *   opaque pipelines, LESS_EQUAL ones without depth writes (a set of their own: at most 576, as the frames' settings
     *   ask; the lazy creation log names them "depth=le", where an ordinary LESS_EQUAL one is "depth=le+w"), so a
     *   prewarmed frame makes nothing. A frame that draws the batch's kind without the bit too needs its LESS
     *   pipelines as well: BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS in the post's prewarm_flags (since 0.21.0)
     *   makes them from the same flagged template.
     * - BTBH_GPU_SCENE_PREPASS=0 (read once a present or prewarm; for measuring, as v2's A/B without a rebuild): the bit
     *   is checked, then ignored, and every batch draws byte for byte as without it.
     * - BTBH_DEBUG_PREPASS=1 (read once a present; the hole finder for a platform's captures): a frame that draws a
     *   prepass starts its scene colour magenta (1, 0, 1) instead of its clear colour, and draws everything else as
     *   without it. A pixel the prepass covered that the opaque pass didn't shade (a hole: a platform that doesn't
     *   compute the same depth in the two passes) keeps the magenta; so does a pixel no surface at all covers (past the
     *   ground's edge, the sky). The fog and the post chain then act on it as on any pixel.
     * - BTBH_DEBUG_PREPASS=2 (read once a present or prewarm; the erosion finder): the opaque pass draws flagged
     *   batches with depth writes, from the ordinary LESS_EQUAL pipelines (made only in this mode). Where the two
     *   passes compute the same depth that writes what is already there, so the frame is the same to the byte. Where
     *   the opaque pass covers a pixel the prepass didn't (a flagged piece's edge on a platform that doesn't hold the
     *   position invariant), a farther surface drawn after it shows through the edge without the variable (erosion:
     *   never magenta) and doesn't with it. So a pixel that differs between a frame with BTBH_DEBUG_PREPASS=2 and the
     *   same frame without it is erosion, when the frame itself comes out the same run to run: compare frames with
     *   SMAA at render scale 1 (byte-exact run to run), not FSR 3's (not deterministic at 4K run to run, even without
     *   its jitter), after a control pair without the variable shows no difference, at a few camera positions (a still
     *   frame tests each edge at one sub-pixel phase); RFC 0016's "Phase 1 as built", item 12, has the procedure.
     * - A frame with no flagged batch the views let in draws no prepass, and is byte for byte as before. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS = 1u << 4,
    /* RFC 0019 (since 0.21.1, asked for by CHIMERA for the see-through layers it draws over its opaque ground: grass,
     * paths, sand, earth, ash, snow, shore foam, creep, and decals and marks such as scorch, tracks and build
     * footprints): on a frame that draws volumes (btbh_gpu_window_scene_set_volumes), the transparent batch draws after
     * the opaque pass and before the volumes are laid over the picture (the grid's apply pass, or QUALITY_ANALYTIC's
     * pass), instead of in the transparent pass after them, so that the volumes fog it together with the ground under
     * it (a fog of war that is a volumes field then reads on the layers too).
     * - Where it is right: the volumes are laid at the opaque depth (transparent batches write no depth), which for a
     *   layer lying on an opaque surface is that surface's: the layer takes the media between the camera and the ground
     *   under it, as the ground does. A batch that floats is fogged at the depth behind it, by the media between it and
     *   what lies behind it too (over the sky, by the media out to far_distance). Where that is the look wanted the bit
     *   gives it: CHIMERA's abyss veil, a soft unlit sheet floating over the abyss floor, takes the floor's fog. For
     *   something above the ground that should take only the media in front of it (smoke, effects)
     *   BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES is the bit, where its shader takes it.
     * - Every kind the transparent pass draws but a refracting one takes the bit, soft and lit particles among them: a
     *   soft particle fades against the scene's distance before the volumes as after them (the distance pass runs
     *   before both, for each view).
     * - Order: the flagged batches draw in a pass of their own ("BTBH Forward Transparent Draws (before volumes)"), in
     *   their order among themselves, after the ambient occlusion, the reflections and the distance pass, with
     *   everything the transparent pass gives a batch (the same pipelines, blocks and textures: a soft particle its
     *   distance, a lit particle its light, FSR 3's reactive mask its marks, which keep the strongest whatever the
     *   order); the batches without it then draw after the volumes, in the transparent pass, in their order. So a
     *   flagged batch lies under every unflagged one, wherever it stands in the array: flag together the see-through
     *   batches that lie on one another (foam flagged on see-through water that isn't would draw under the water). Stencil
     *   writes and tests between flagged and unflagged batches follow the new order: a flagged batch that tests what an
     *   unflagged one writes would see the old value on frames with volumes.
     * - On a frame that draws no volumes (none set, QUALITY_OFF, an empty frame, FALLBACK_EMPTY, a view that isn't
     *   perspective; renders into targets; the radiance cascades' debug views) the bit changes nothing, to the byte:
     *   the batch draws in the transparent pass in its place. With two views, a view that draws no volumes draws its
     *   flagged batches so; a frame whose views let in no flagged batch draws no extra pass.
     * - Refused (the presents fail with BTBH_GPU_INVALID_ARGUMENT, naming the batch), with volumes set or not: a batch
     *   the opaque pass draws (as BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES is: the volumes are laid over it anyway), a
     *   refracting batch (REFRACT: the refraction pass draws after the volumes, from a copy of the picture), and the
     *   bit with BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES (contradictory: that takes the volumes at the batch's own depth
     *   over the apply). The prewarms (btbh_gpu_window_scene_prewarm, _prewarm_views, _prewarm_render_to_target and its
     *   _view form) don't refuse those: they drop the bit from such a batch and prewarm it as without it, as they do
     *   BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS's.
     * - No new shader or pipeline: the pass draws with the transparent pass's targets and the batch's own pipelines, so
     *   what a prewarm makes for the batch covers it with the bit. A frame that draws flagged batches before the
     *   volumes adds one render pass (the scene colour and depth, and under FSR 3 the reactive mask, loaded and stored
     *   once more) and nothing else.
     * - Runs: the bit isn't in the run key's shared part (it changes nothing a pass binds or pushes); the transparent
     *   pass compares it on a frame that draws the flagged batches apart.
     * - The cost log: the pass is in the transparent group (transparent_ms; with two views each view's part). */
    BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES = 1u << 5,
    /* The soft fade on the fast unlit shader (since 0.27.1, asked for by Be The Bullet Hell v2 for its fire, smoke and
     * dust cards, which cut a hard line where they stand in the ground or a wall): where the batch draws with the fast
     * unlit shader (unlit, drawn in the transparent pass, surface variant NONE, no world detail with a texture, no table
     * with map_layers; without the radiance cascades, or under additive cascades with
     * BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO and without BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK) or,
     * since 0.28.0, with the FX files (BTBH_GPU_SCENE_SURFACE_FX_CARD, wherever it draws: production_model_unlit_fx_soft
     * and its siblings, after the card's colour and erosion; a missing file fails the frame, as for any FX file), it
     * fades over surface_parameters0.x render units where it meets the opaque scene behind it, the curve
     * BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE's soft fade draws: f = saturate((s - d) / x), d the fragment's distance from
     * the view's camera (from its pixel and depth, the world as drawn, bent by world_curvature) and s the opaque scene's
     * at that pixel (the distance pass's, measured the same way; over the background nothing is behind it, f 1). Before,
     * a batch that wanted a soft edge had to take SOFT_PARTICLE and with it the full scene shader.
     * - By the blend: ALPHA, and ADDITIVE with transparency_enabled (both weigh the colour by the alpha), fade the alpha;
     *   PREMULTIPLIED_ALPHA, and ADDITIVE without transparency_enabled (both add the colour as it is), the colour and
     *   the alpha; MULTIPLIED takes the colour toward white (c f + 1 - f). Where f is 1 (x or more in front of the
     *   scene, or over the background) the fragment is as without the bit, to the byte. alpha_cutoff is taken before
     *   the fade, as without the bit. The reactive mask of FSR 3 and the phone TAAU is taken from the faded alpha: it
     *   falls with the fade for every blend but MULTIPLIED, whose alpha goes toward 1 with its colour, so a multiplied
     *   card is marked more reactive (up to fully) where it fades out (its colour is right: the multiplied blend reads
     *   no source alpha).
     * - surface_parameters0.x 0 or less: no fade (the pixels as without the bit). The other surface parameters stay
     *   unused (a batch of surface NONE), and nothing refuses the bit.
     * - Views (present_views, the target views): each view's own camera and distance. FSR 3 and the phone TAAU: the
     *   scene's jitter is in the fragment's depth and the distance alike. Fog: as without the bit (the composite fogs
     *   the pixel at the opaque depth behind it). With BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES on a frame with volumes
     *   the fade comes first, then the volumes in front of it; with BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES it fades
     *   in that pass. The scene draws without multisampling, so there is one depth a pixel.
     * - Since 0.45.0 (RFC 0037, asked for by Be The Bullet Hell v2 for its keep-look cards and its refractions) also
     *   where the scene shader draws such a batch under the radiance cascades (with KEEP_CASCADES_LOOK under KEEP_HBAO,
     *   and under cascades that aren't additive or have no KEEP_HBAO), and on BTBH_GPU_SCENE_SURFACE_REFRACT, whose
     *   fade's distance is surface_parameters1.w (its surface_parameters0.x is its strength; without the bit w stays
     *   0): the same curve and blends, a refraction's ALPHA fading its alpha (the scene shows undisplaced there) and
     *   its share of FSR 3's reactive mask. They draw with the _soft twins of the plain and cascades scene files
     *   (production_model[_rc][_2d_shadows|_unshadowed]_soft.frag, the one the frame's shadows and cascades pick,
     *   beside the host's fragment shader; in a frame with the cel look's _cel twins too, whose look the transparent
     *   and refraction passes don't take), on pipelines of their own that the first such batch or a prewarm with one
     *   makes. Only a batch whose distance is above 0 takes a twin (at 0 or less it draws, and prewarms, as without
     *   the bit).
     *   - Prewarm a copy of each such batch as the frames draw it: a keep-look card with both this bit and
     *     KEEP_CASCADES_LOOK (and its distance) under the cascades it draws in, a refraction with the bit and w. A
     *     prewarm copy without them makes only the pipeline the batch had before 0.45.0, and the first frame that
     *     draws the batch makes its twin's (one pipeline and two shaders: a hitch).
     *   - A missing twin (shaders from before 0.45.0, a build or package that leaves the six out, or a folder whose
     *     path is too long to name them): a REFRACT batch fails the present or prewarm, naming the file (no renderer
     *     before 0.45.0 draws a flagged REFRACT with w set, so only a packaging error gets there). An unlit see-through
     *     batch (v2 set the bit on its keep-look cards before the twins) draws as without the bit, to the byte, with no
     *     distance pass for it; one error in SDL's log for each missing file (category RENDER at ERROR, which SDL
     *     shows by default) names it and says to build the shaders from 0.45.0, and the call's
     *     BTBHGPUSceneReport.soft_fade_fallback_count counts the batch.
     *   - Not in a lean frame (the lean files have no twin: such a batch draws there as without the bit), and a batch
     *     with a water flow still refuses the bit.
     * - Elsewhere the bit is silently ignored and the batch draws, and prewarms, as without it: a lit batch, a surface
     *   variant other than FX_CARD and REFRACT (SOFT_PARTICLE and LIT_PARTICLE have their own fade), a batch the
     *   opaque pass draws, a world detail with a texture or a table with map_layers, and, in a lean frame, a batch a
     *   scene file's _soft twin would draw (the fast unlit shader's and the FX cards' fades work in lean frames too).
     *   The run key compares it, so a flagged batch never continues an unflagged one's run.
     * - It draws with production_model_unlit_soft.frag (production_model_unlit_soft_volumes.frag with IN_VOLUMES on a
     *   frame with volumes), beside the host's fast unlit shader, on pipelines of their own, made by the first such
     *   batch or by a prewarm with one (btbh_gpu_window_scene_prewarm and the other prewarms make them for a batch with
     *   the bit, and the distance pass's pipeline only for one whose surface_parameters0.x is above 0: prewarm with the
     *   fade the frames use). A host without the files (shaders from before 0.27.1, a build that leaves them out, or a
     *   shader folder whose path is too long to name them): the batch draws as without the bit, to the byte, with no
     *   distance pass for it, and one warning in SDL's log (category RENDER at WARN, which SDL leaves out by default:
     *   SDL_LOGGING=render=warn shows it) names the file. Each scene runtime (the window's frames, its renders into
     *   targets, each kept target view) looks for both files with its first such batch, and for each again before it
     *   makes a pipeline from it (a file removed later falls back too); a file found missing stays so for that runtime.
     * - Cost: one read of the distance a fragment, and on a frame that draws a flagged batch (one the call's
     *   scene_visibility lets in, with x above 0) the distance pass, one fullscreen pass a view at the render size (a
     *   depth read and an R32F write a pixel), which soft and lit particles and refraction share: a frame that has one
     *   of them pays it once. In the cost log both are in transparent_ms. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE = 1u << 6,
    /* RFC 0028 (since 0.31.0, asked for by Be The Bullet Hell v2 for its "Behind buildings: Above kaiju" camera, so that
     * only what stands at or above the kaiju's highest point fades): a dithered height fade on an opaque batch. The
     * flags2 byte's last bit; the batch kept its 288 bytes (296 since 0.43.0's water_flow). (RFC 0036's decision 15:
     * the next batch flag after it was flags bit 7, BTBH_GPU_SCENE_BATCH_NO_CEL, since 0.44.0; the one after that took
     * ssao_reserved[0] as a third flags byte, flags3, since 0.45.0.)
     * - The rule: each instance's custom y is a height H and its custom z an amount F (clamped to 0..1). A fragment
     *   whose world y (after height_lift, before world_curvature: the lifted, unbent y) lies at or above H is cut where
     *   s = F (1 - A) r exceeds its pixel's place in a 4 x 4 ordered pattern on the render target's pixels (the SHATTER
     *   surface's coverage pattern, 1 - s its coverage), r = saturate((y - H) / B) (with B 0: 1 at or above H). So a share
     *   s of a 4 x 4 block's pixels, to the nearest 1/16 (an exact half step keeps its pixel), shows what is behind, the
     *   same pixels every frame (the jitter moves the scene, not the pattern). Below H (and wherever s is 0) the batch
     *   draws as without the bit, depth included. A NaN H or F cuts nothing; H +infinity nothing, -infinity the whole
     *   instance by F (1 - A); F +infinity is F 1. A cut fragment leaves no colour, depth, motion or G-buffer value:
     *   everything that reads the frame (SSAO, HBAO, SSR, the distance pass, the volumes, the fog, the cascades' screen
     *   passes, FSR 3, the phone TAAU) sees what is behind it there.
     * - The custom floats reach the cut flat (the same at every vertex, as an FX card's), so H and F are taken as
     *   set, an infinity as it is (interpolation would make it a NaN) and a finite H without a ULP's wobble. Side
     *   effect: the _fade files take custom x and w (the light factor, GLITTER's level, a world detail's seed)
     *   exactly too, where the other scene files interpolate them, so they match those files except where a value
     *   sits at a rounding edge. Two edges: a custom x of +infinity is 1 to the light factor (the bit clamp in
     *   production_light_factor.hlsli) and above GLITTER's threshold in a _fade file, which lights the instance,
     *   while the interpolated files see a NaN and leave it dark: the discard path is lit, the prepassed path and the
     *   unfaded twin dark. And a world detail's seed of 2^22 or more (either sign), or an infinite one, may give
     *   another detail offset (interpolated, a whole number that large may round to the next). In both the
     *   interpolated files are the ones off their own contract, which predates 0.31.0 (custom x clamped to 0..1, only
     *   a NaN 0; a seed exact up to 2^24).
     * - surface_parameters1: z the band B in world units, 0 or more (0: a hard edge at H); w the least opacity A, 0..1
     *   (F 1 keeps about A of the pixels above H + B: 3 of 16 at A 0.2). Unread without the bit, as on every opaque
     *   surface that may carry it. Keep them on a template whether the bit is on or not: every run key compares them,
     *   so a faded batch and its unfaded twin then continue one shadow run.
     * - Zero values: with the bit and H, F, B and A all 0 nothing is cut (F is 0); an F of 0 draws the same pixels as
     *   without the bit (on the faded pipelines).
     * - Where the batch has BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS and the prepass runs, the prepass cuts
     *   (production_prepass_fade.frag, beside the host's fast shadow fragment shader, in place of it) and the opaque pass
     *   draws the batch at EQUAL without depth writes, with the scene files as they are (a kept pixel's depth is the
     *   prepass's, a cut one's lies behind it, so EQUAL fails it early). Two corners differ from LESS_EQUAL's for a kept
     *   pixel: a platform whose two passes don't compute the same depth shows a hole there (BTBH_DEBUG_PREPASS=1 shows
     *   it magenta; a cut pixel isn't one, though the finder's magenta shows through it where the sky is behind); and an
     *   opaque batch drawn before it with depth writes and a compare that passes a farther depth (ALWAYS, GREATER,
     *   GREATER_EQUAL, NOT_EQUAL) covers its kept pixels where it wrote one (exact ties draw as at LESS_EQUAL).
     *   BTBH_DEBUG_PREPASS=2 leaves a faded batch at EQUAL without writes (an EQUAL draw can't erode).
     * - Otherwise (no DEPTH_PREPASS, or BTBH_GPU_SCENE_PREPASS=0) the opaque pass's scene shader cuts, in the one discard
     *   it has, from its _fade files: production_model_fade.frag and the fourteen siblings of the files a frame picks
     *   (production_model_2d_shadows_fade, _unshadowed_fade, _rc_fade, _rc_2d_shadows_fade, _rc_unshadowed_fade, the
     *   six production_model_cover*_fade, and on a lean frame production_model_lean_fade, _lean_spot_fade and
     *   _lean_unshadowed_fade), found beside the host's fragment shader, at LESS with depth writes. A lean frame's faded
     *   batch takes its lean file's _fade sibling (prepassed, the lean file itself at EQUAL), never the full shader.
     * - A present or prewarm that needs a missing fade file (shaders from before 0.31.0) fails with
     *   BTBH_GPU_INVALID_ARGUMENT, naming it: a solid building would hide, without a word, what the fade shows.
     * - Whole, as without the bit: the shadow maps (the sun's, the secondary sun's and the spot's or omni), the
     *   particle transmittance map and the radiance cascades' material sources. FSR 3 and the phone TAAU anti-alias the
     *   stable pattern's edges at the output size but don't blend it into a soft fade (a screen door of a 4-render-pixel
     *   period); its reactive mask isn't marked (the opaque pass can't). Since 0.35.0 the window's TEMPORAL pattern
     *   (btbh_gpu_window_scene_set_height_fade_pattern) draws a noise turned each frame under them instead, which
     *   their accumulation blends.
     * - Refused (the presents, present_instances, _with_visibility, present_views, render_to_target and its _view
     *   form, fail with BTBH_GPU_INVALID_ARGUMENT, naming the batch and "flags2 HEIGHT_FADE"), with the prepass or the
     *   fade switched off too: a batch the transparent or refraction pass draws (transparency_enabled, a blend other
     *   than ALPHA, REFRACT); depth_compare other than BTBH_GPU_SCENE_DEPTH_LESS; a stencil (anything but reference 0,
     *   compare ALWAYS, KEEP, KEEP, REPLACE); alpha_cutoff above 0; dug_by set; the DISSOLVE and SHATTER surfaces (they
     *   read custom y and z and cut their own fragments); the PIXEL_WATER and ICE surfaces (they read
     *   surface_parameters1.zw); an animated model (animation_library or animation_pose set); the
     *   BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT flag (it reads custom y and z); a world detail with a texture or a table
     *   with map_layers seeded by custom y or z (seed_component 2 or 3); a band below 0; a least opacity outside 0..1.
     *   The first five are the prepass's rules (a batch with both bits names "flags2 DEPTH_PREPASS" for them): a faded
     *   batch keeps them with or without the prepass, so a template valid with the prepass is valid without it. The
     *   prewarms drop the bit from such a batch and prewarm it as without it, as they do DEPTH_PREPASS's. Allowed: the
     *   cover's bits, world details and tables seeded by custom x or w, the height lift, billboards, KEEP_ORDER,
     *   BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR and GLITTER (custom x), lit and unlit, every other opaque surface.
     * - Pipelines: the batch's own (a depth-only one a vertex shader and cull mode, and in place of its LESS or
     *   LESS_EQUAL ones the same number of EQUAL or _fade ones; the lazy creation log names them "depth=eq" and by
     *   their fade file), made by its runtime's first faded batch or by a prewarm with one: btbh_gpu_window_scene_prewarm
     *   and the other prewarms make them for a template with the bit, and its unfaded ones too with
     *   BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS. A host that never sets the bit makes none and opens no fade
     *   file.
     * - Runs: a faded batch and an unfaded one otherwise the same continue one run in the shadow passes and the
     *   cascades' material sources; the opaque pass and the prepass part them.
     * - Cost: about a dozen ALU a faded fragment. Prepassed, the prepass's faded draws write their depth late and the
     *   opaque pass shades each pixel once, as before; otherwise a cut fragment runs the scene shader up to the discard
     *   and what now shows behind it is shaded too (on a lean phone frame that can reach milliseconds for a large faded
     *   area: keep F on the instances in the way, and 0 elsewhere). With BTBH_GPU_COST_LOG=1 a frame that drew a faded
     *   batch ends its line with fade_draws= (the opaque pass's faded draws, both paths).
     * - BTBH_GPU_SCENE_HEIGHT_FADE (read once a present or prewarm): "0" checks the bit, then ignores it: every batch
     *   draws byte for byte as without it. "temporal" and "stable" (since 0.35.0; "temporal" since 0.31.0 as a look
     *   test) force the window's pattern either way (btbh_gpu_window_scene_set_height_fade_pattern), for an A/B.
     * A renderer before 0.31.0 refuses the bit (unknown): check BTBH_GPU_SCENE_HAS_HEIGHT_FADE. */
    BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE = 1u << 7
};

/* Defined when BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS and BTBHGPUSceneReport.draw_call_count exist (RFC 0016, since
   0.20.0). */
#define BTBH_GPU_SCENE_HAS_DEPTH_PREPASS 1
/* Defined when the prewarms drop BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS from a batch the prepass can't draw, and
   prewarm it as without the bit, where 0.20.0 refused it (since 0.21.0; the presents still refuse it). */
#define BTBH_GPU_SCENE_HAS_PREWARM_DROPS_PREPASS 1
/* Defined when BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES exists (RFC 0019, since 0.21.1). */
#define BTBH_GPU_SCENE_HAS_BEFORE_VOLUMES 1
/* Defined when BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE exists (since 0.27.1). */
#define BTBH_GPU_SCENE_HAS_SOFT_FADE 1
/* Defined when the bit fades a REFRACT batch (its distance in surface_parameters1.w, which a renderer before refuses)
   and a batch the cascades' scene shader draws, KEEP_CASCADES_LOOK's under KEEP_HBAO among them (RFC 0037, since
   0.45.0). */
#define BTBH_GPU_SCENE_HAS_SCENE_SOFT_FADE 1
/* Defined when BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE and BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS exist
   (RFC 0028, since 0.31.0). */
#define BTBH_GPU_SCENE_HAS_HEIGHT_FADE 1

/* The batch flags' third byte, BTBHGPUSceneGeometryBatch.flags3 (since 0.45.0). Its bits are its own: they don't go in
 * flags or flags2. */
enum {
    /* RFC 0036 decision 25 (since 0.45.0, asked for by Be The Bullet Hell v2 for its ground, road tiles and terrain):
     * under the window's cel look (btbh_gpu_window_scene_set_cel_look) the batch's band normal is its face's own, the
     * triangle's flat normal (from the position's screen derivatives, on its vertex normal's side), in place of
     * normal_detail's blend of the vertex and the shading normal. Everything that reads the band normal reads it: the
     * bands of the sun, the fill, the spot and the lamps (BANDS, and so SHADOW_TINT's position), AMBIENT's sky light
     * and RIM's facing; the highlight, the reflections and the rest keep the shading normal. So flat ground takes one
     * band whatever its vertex normals and normal map (a kit's tiles whose vertex normals lean a little no longer make
     * a checker of two bands where the sun puts the ground near a threshold), and a curved surface its triangles'
     * facets. Ignored without a look, with NO_CEL, in a lean frame and by every batch the look leaves alone
     * (BTBH_GPU_SCENE_HAS_CEL_LOOK's list): those draw byte for byte as without the bit. It reaches the _cel twins as
     * a bit of a uniform word beside the look's own: no file and no pipeline more. A renderer before 0.45.0 ignores
     * the byte, and its draws band the blend as every 0.44.0 draw does: check
     * BTBH_GPU_SCENE_HAS_CEL_SHADING_OPTIONS. */
    BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL = 1u << 0,
    /* The batch's own light takes the window's emission limit (btbh_gpu_window_scene_set_emission_limit, which says what
     * it does; since 0.52.0). Without one it draws as without the bit. Ignored by unlit batches, lit particles, FX cards
     * and refracting ones. 0.45.0 to 0.51.2 refuse the bit, older renderers ignore the byte: check
     * BTBH_GPU_SCENE_HAS_EMISSION_LIMIT. */
    BTBH_GPU_SCENE_BATCH_FLAGS3_EMISSION_LIMIT = 1u << 1
};

/* Defined when BTBHGPUSceneGeometryBatch.flags2 and BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK exist (since
   0.12.0). */
#define BTBH_GPU_SCENE_HAS_BATCH_KEEP_CASCADES_LOOK 1

/* BTBHGPUSceneGeometryBatch.detail_parameters[3], the procedural surface detail's pattern (rounded to the nearest
 * whole number). Values 0..6 are as before; their names and value 7 are new in 0.7.0. */
enum {
    BTBH_GPU_SCENE_DETAIL_NONE = 0,
    BTBH_GPU_SCENE_DETAIL_GROUND = 1,      /* grain, stains, wet puddles, rain rings */
    BTBH_GPU_SCENE_DETAIL_GRASS = 2,       /* grain, stains, a warm-to-cool drift */
    BTBH_GPU_SCENE_DETAIL_FACADE = 3,      /* triplanar grain, stains, street darkening, wet walls */
    BTBH_GPU_SCENE_DETAIL_PAVING = 4,      /* slabs, joints, grain, wet puddles, rain rings */
    BTBH_GPU_SCENE_DETAIL_GLASS = 5,       /* panes; y the share lit at night, z panes per render unit */
    BTBH_GPU_SCENE_DETAIL_LAMP_LENS = 6,   /* its colour shines with BTBHGPUSceneLighting.window_glow */
    /* Pattern 3's weather without its grain (RFC 0009): every face darkens toward the street (0.8 at y = 0 to 1
     * at 0.25 render units, the flat world height) and, with BTBHGPUSceneLighting.surface_wetness, steep faces
     * turn darker and semi-gloss. No noise, no stains, no bump. x, y and z mean nothing yet and must be 0
     * (detail_parameters = { 0, 0, 0, 7 }); with any of them set the present fails with
     * BTBH_GPU_INVALID_ARGUMENT. It draws byte for byte as pattern 3 with x and y at 0 (whatever its z), without
     * the noise's cost. Be The Bullet Hell v2's facades where the world detail replaces the grain, and on its Low
     * and Deck presets. */
    BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER = 7
};

/* Defined when BTBHGPUSceneGeometryBatch.flags and BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW exist (since 0.5.0). */
#define BTBH_GPU_SCENE_HAS_BATCH_FLAGS 1

/* Defined when BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE exists (since 0.9.0). */
#define BTBH_GPU_SCENE_HAS_BATCH_NO_RC_SOURCE 1

/* Defined when BTBHGPUSceneGeometryBatch.world_detail, BTBHGPUSceneWorldDetail and
   BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE exist (since 0.6.0). */
#define BTBH_GPU_SCENE_HAS_WORLD_DETAIL 1

/* Defined when BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER (pattern 7) and the BTBH_GPU_SCENE_DETAIL_* names exist (since
   0.7.0). */
#define BTBH_GPU_SCENE_HAS_FACADE_WEATHER 1

/* Defined when BTBHGPUSceneGeometryBatch.world_detail_table, BTBHGPUSceneWorldDetailTable,
   BTBHGPUSceneWorldDetailTableEntry and the BTBH_GPU_CUSTOM_MESH_* vertex macros exist (since 0.8.0). */
#define BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE 1
/* Defined when btbh_gpu_window_heightfield_create, BTBHGPUSceneHeightLift and BTBHGPUSceneGeometryBatch.height_lift
   exist (since 0.11.0). */
#define BTBH_GPU_SCENE_HAS_HEIGHT_LIFT 1
/* Defined when BTBHGPUSceneWaterFlow and BTBHGPUSceneGeometryBatch.water_flow exist (since 0.43.0; the batch is 296
   bytes on 64-bit). */
#define BTBH_GPU_HAS_SCENE_WATER_FLOW 1

#define BTBH_GPU_SCENE_POINT_LIGHTS 32

/* How the primary directional (sun) shadow is filtered (BTBHGPUSceneLighting.directional_shadow_filter). */
typedef enum BTBHGPUSceneShadowFilter {
    /* A tent over the map's texels, one texel wider than directional_shadow_softness (up to three). */
    BTBH_GPU_SCENE_SHADOW_FILTER_TENT = 0,
    /* Percentage-closer soft shadows: a blocker search finds how far above a point its blockers stand,
     * the penumbra widens by 0.035 world units per unit of that (times directional_shadow_softness, at
     * least 0.75 texel) and is filtered with 4 to 32 comparison taps against the receiver's own plane. */
    BTBH_GPU_SCENE_SHADOW_FILTER_SOFT = 1,
    /* TENT's tent (the same radius and depth bias) through the map's comparison binding, SOFT's (since 0.23.0, asked
     * for by Be The Bullet Hell v2 for its Low preset on Android): bilinear comparison taps in place of the tent's 16
     * gathers and its weights in the shader, each tap between two texels the tent reaches, placed and weighed so that
     * every texel takes its tent weight. 4 taps for a radius up to 2 texels (softness up to 1), 9 above. The same
     * shadow to the hardware's sub-texel filtering precision (on an RTX 3070 Ti within one 8-bit level of TENT's
     * frames, in under 1 % of the texels; a device that filters with fewer than 8 sub-texel bits steps the penumbra
     * a little), at a fraction of its cost where the tent's gathers are dear: v2's main pass at Low (1608 x 724, an
     * Adreno 650, Qualcomm's driver 512.502.0) took 165 ms with it and this release's shaders, 178 ms with TENT and
     * the same shaders, 277-283 ms with 0.22.0's (TENT's gain there is the driver's compile of the new shader, not
     * guaranteed). The fill's and the spot's shadows keep their tents, and SOFT is unchanged. It needs this release's
     * scene shaders (production_model*.frag, the same files): older ones draw TENT. No other shader, texture, binding or
     * pipeline: a prewarm makes what TENT's makes. Like SOFT's taps, it takes the device's linear filtering of the
     * map's comparisons.
     * The debug switch BTBH_GPU_SCENE_SHADOW_PCF (read with SDL_getenv by each present, render into a target and
     * prewarm, to try it without changing the host; trailing spaces, CRs and LFs ignored) overrides the choice between
     * the two tents: "1" draws a lighting's TENT as TENT_PCF, "0" its TENT_PCF as TENT; SOFT stays SOFT, another value
     * is ignored. While it is set, a line on stdout says what it does to the frame (again when that changes, at most 8
     * times a process). */
    BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF = 2,
    BTBH_GPU_SCENE_SHADOW_FILTER_COUNT = 3
} BTBHGPUSceneShadowFilter;

/* Defined when BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF exists (since 0.23.0). */
#define BTBH_GPU_SCENE_HAS_SHADOW_FILTER_TENT_PCF 1

typedef struct BTBHGPUSceneLighting {
    float ambient_red;
    float ambient_green;
    float ambient_blue;
    float ambient_energy;
    float directional_x;
    float directional_y;
    float directional_z;
    float directional_energy;
    float directional_red;
    float directional_green;
    float directional_blue;
    float secondary_directional_energy;
    float secondary_directional_x;
    float secondary_directional_y;
    float secondary_directional_z;
    float reserved;
    float secondary_directional_red;
    float secondary_directional_green;
    float secondary_directional_blue;
    float secondary_reserved;
    float spot_position_x;
    float spot_position_y;
    float spot_position_z;
    float spot_range;
    float spot_direction_x;
    float spot_direction_y;
    float spot_direction_z;
    float spot_energy;
    float spot_red;
    float spot_green;
    float spot_blue;
    float spot_falloff;
    float spot_inner_cutoff;
    float spot_outer_cutoff;
    /* The share of the sun, fill and sky light the spot's shadow also takes where its occluder lies
       within spot_occluder_shadow_reach of the light (0 = the classic spot shadow). The reach is read through a
       perspective spot matrix (a near plane of 0.05, spot_range far), as the distance from the light: the darkening
       eases out from 0.4 to 1 times it. spot_occluder_flags (since 0.10.0) can take only the sun's light instead,
       and read the reach through an orthographic matrix. */
    float spot_occluder_shadow_strength;
    float spot_occluder_shadow_reach;
    float irradiance_sh[27];
    uint32_t ibl_enabled;
    float ground_bottom_red;
    float ground_bottom_green;
    float ground_bottom_blue;
    float ground_energy;
    float ground_horizon_red;
    float ground_horizon_green;
    float ground_horizon_blue;
    float ground_horizon_curve;
    float sky_top_red;
    float sky_top_green;
    float sky_top_blue;
    float sky_energy;
    float sky_horizon_red;
    float sky_horizon_green;
    float sky_horizon_blue;
    float sky_horizon_curve;
    float sun_red;
    float sun_green;
    float sun_blue;
    float sun_energy;
    float sun_direction_x;
    float sun_direction_y;
    float sun_direction_z;
    float sun_size_radians;
    float sun_curve;
    /* 0 dry ... 1 soaked: the ground and paving surface details (patterns 1 and 4) turn glossy and a
       shade darker, in puddles more than between them (the game's city at night); the facade's (patterns 3 and
       7) steep faces turn a shade darker and semi-gloss. */
    float surface_wetness;
    /* The night's lit windows (the glass surface detail, pattern 5): their light's energy, 0 by day. It also lights the
       lamp lens's glow (pattern 6); with BTBH_GPU_SCENE_POST_LEAN_LAMPS a frame lit by it alone draws its lens batches
       with the lean lamp twins (since 0.38.0). */
    float window_glow;
    /* The share of the ambient light (the sky's diffuse light and its reflection) the spot occluder's shadow takes
       with BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY, 0 to 1 (since 0.25.0, asked for by Be The Bullet Hell v2; byte 364,
       which was ibl_reserved[0], so the struct keeps its 3,340 bytes). 0, as before: SUN_ONLY's occluder
       takes the sun's light alone. Above 0 it also dims the ambient diffuse and reflection under its shadow to
       1 - spot_occluder_ambient_share x the share it takes of the sun (spot_occluder_shadow_strength where the spot map
       shadows fully), so a night or storm shadow, whose sun is weak, keeps its contrast; the fill stays out of it.
       Without SUN_ONLY the occluder takes the sun, the fill and the ambient whole, as before, and this is ignored.
       The scene shaders with the spot's shadow read it (production_model*.frag with BTBH_DIRECTIONAL_SHADOWS, and
       production_model_lean_spot.frag; production_model_lean.frag and _lean_unshadowed draw no occluder shadow), per
       view (BTBHGPUSceneView.lighting). Not finite, below 0 or above 1 fails the call that takes the lighting (a
       present, a present of views, a render into a target, a prewarm) with BTBH_GPU_INVALID_ARGUMENT; a renderer
       before 0.25.0 ignores it (it was reserved, never read): check BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE.
       A host fades it with the occluder's height above the ground: in a leap, a full share would throw a hard
       silhouette of the occluder, detached from its body, along the light. Be The Bullet Hell v2 sets about 0.5-0.6 at
       night and in storms and 0.1-0.2 by day, times 1 - the kaiju's height over its leap's peak (clamped to 0..1). The
       shaders then need no depth read and no sampler of their own. */
    float spot_occluder_ambient_share;
    float directional_shadow_view_projection[16];
    float secondary_directional_shadow_view_projection[16];
    float spot_shadow_view_projection[16];
    float omni_shadow_view_projection[6][16];
    uint32_t directional_shadow_enabled;
    float directional_shadow_softness;
    uint32_t secondary_directional_shadow_enabled;
    float secondary_directional_shadow_softness;
    uint32_t spot_shadow_enabled;
    float spot_shadow_softness;
    uint32_t spot_shadow_is_omni;
    float spot_shadow_near;
    /* Street lamps: up to BTBH_GPU_SCENE_MAX_LAMPS small point lights every lit pixel weighs through the scene's
       BRDF with its own normal, so wet, bumpy ground glints under them (the game's city at night).
       lamp_position_reach: xyz the lamp, w the distance its light ends at (render units); lamp_color_energy:
       linear rgb and the energy; within lamp_core_radius a lamp's light stays near full. */
    uint32_t lamp_count;
    float lamp_core_radius;
    float lamp_position_reach[BTBH_GPU_SCENE_MAX_LAMPS][4];
    float lamp_color_energy[BTBH_GPU_SCENE_MAX_LAMPS][4];
    /* Cloud shadows on the sun (production_model.frag.hlsl btbh_cloud_light): the share of the sun a cloud's
       shadow takes (0 none), the sky's share under clouds, their edges' width, noise cells per render unit, the
       layer's height (render units) and its drift so far (x, z render units). */
    float cloud_strength;
    float cloud_coverage;
    float cloud_softness;
    float cloud_frequency;
    float cloud_height;
    float cloud_offset[2];
    /* 0 dry ... 1 a downpour: rings where drops land on wet level ground (production_model.frag.hlsl
       btbh_rain_ripples). */
    float rain;
    // Small point lights without shadows (explosions' flashes): per light x, y, z, radius, red,
    // green, blue, energy. They light lit surfaces (diffuse) and brighten opaque unlit ones.
    // Transparent unlit batches take them only under the radiance cascades, unless they are additive
    // and BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO is set. Without the cascades, or with that
    // flag under additive ones, those batches draw with the fast unlit shader, which adds no point light
    // (but those with BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK, since 0.12.0, which take them there).
    uint32_t point_light_count;
    float point_lights[BTBH_GPU_SCENE_POINT_LIGHTS][8];
    /* A dark scene: unlit surfaces keep 1 - unlit_darkness of their colour (0: all of it, as
     * usual), the spot light lights them (with its shadow), and their pixels brighter than
     * unlit_glow_threshold (luminance 0-1) glow on regardless. */
    float unlit_darkness;
    float unlit_glow_threshold;
    /* The point lights' ceiling (luminance, finite; 0: none, as before): the light they add to a surface
     * eases out towards the room the surface has left under it (at least a fifth of it), so dark
     * ground still flashes bright while pale ground under many flashes doesn't burn white. */
    float point_light_ceiling;
    /* How the primary directional (sun) shadow is filtered: BTBHGPUSceneShadowFilter (0: the tent
     * as before; 2, the tent through comparison taps, since 0.23.0). BTBH_GPU_SCENE_SHADOW_FILTER_COUNT and above
     * fail the present with BTBH_GPU_INVALID_ARGUMENT. */
    uint8_t directional_shadow_filter;
    /* The particle transmittance map (RFC 0013 phase 2, since 0.14.0, byte 3,337 on 64-bit, which was
     * directional_shadow_reserved[0], so the struct keeps its 3,340 bytes): BTBH_GPU_SCENE_PARTICLE_SHADOW_* values.
     * Bits 0-1 who reads it: 0 nobody, as before (the map isn't drawn); 1 the lit particles (the sun's share of their
     * light, BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE); 2 those and the opaque surfaces the sun shadows (lit, and unlit
     * modes 2 and 3: the visibility of the sun's shadow, times the map's). Bit 2 (4) the map at a quarter of the sun
     * map's size each way instead of half (BTBH_GPU_SCENE_PARTICLE_SHADOW_QUARTER; nothing with bits 0-1 at 0). The
     * map is drawn only on frames whose sun shadow is on and that have a batch with
     * BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW: one RGBA16F texture, 8 MiB at half under the default 2048 sun map (2 at a
     * quarter), made with its pipeline by the first frame that draws it (or by btbh_gpu_window_scene_prewarm and the
     * render target's prewarm with the frame's settings), and made anew when its size changes. Bits 0-1 at 3, or a
     * bit above 2, fail the present with BTBH_GPU_INVALID_ARGUMENT. The readers need this
     * release's shaders: with SPIR-V ones that don't read the map (production_particle_lit*.frag, and for 2 the scene
     * fragment shader the frame draws with), a present that draws it fails with the shader's path. */
    uint8_t particle_shadow;
    /* BTBH_GPU_SCENE_SPOT_OCCLUDER_* bits (since 0.10.0, byte 3,338, which was directional_shadow_reserved[1], so
     * the struct keeps its 3,340 bytes): how spot_occluder_shadow_strength darkens. 0 as before; a bit the renderer
     * doesn't know fails the present with BTBH_GPU_INVALID_ARGUMENT. */
    uint8_t spot_occluder_flags;
    uint8_t spot_occluder_reserved[1];
} BTBHGPUSceneLighting;

/* BTBHGPUSceneLighting.spot_occluder_flags (since 0.10.0, asked for by Be The Bullet Hell v2, which draws only its
 * kaiju into the spot map, fitted along the sun round its body with an orthographic matrix, for a crisp kaiju
 * shadow). They need this release's scene shaders (production_model*.frag); older ones ignore them. */
enum {
    /* The occluder's darkening takes only the primary directional light (the sun, with its own shadow), not the
     * sun, fill (the secondary directional light) and sky (the ambient light) together: the spot map then acts as
     * a sharper sun shadow of what it holds, and that can leave the sun's map (taking the fill and sky too, a shadow
     * at dusk came out brown). Since 0.25.0, spot_occluder_ambient_share above 0 takes that part of the sky (the
     * ambient diffuse and reflection) with the sun, the fill still left out. The spot light's own shadow is as before.
     * Radiance cascades that aren't additive light the surface with their own field, which carries the sun and the sky
     * together, so their light is still darkened as before (else the field would fill the shadow in); additive ones
     * add bounce light that the occluder takes either way. */
    BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY = 1u << 0,
    /* The spot matrix (spot_shadow_view_projection) is orthographic: a directional light's map. Its depth is read
     * as linear from its near plane, so spot_occluder_shadow_reach is the occluder's distance from that plane, in
     * world units along the light (the darkening eases out from 0.4 to 1 times it; a reach of at least 2.5 times the
     * map's depth range, far less near, never eases). The spot shadow's slope bias takes the light's direction
     * (spot_direction) instead of the direction to spot_position. Without it such a matrix's depth is read as perspective, and only a very large
     * reach kept the easing off. Ignored for an omni shadow. */
    BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC = 1u << 1
};

/* Defined when BTBHGPUSceneLighting.spot_occluder_flags and its two bits exist (since 0.10.0). */
#define BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_FLAGS 1

/* Defined when BTBHGPUSceneLighting.spot_occluder_ambient_share exists (since 0.25.0). */
#define BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE 1

/* BTBHGPUSceneLighting.particle_shadow (RFC 0013 phase 2, since 0.14.0, asked for by Be The Bullet Hell v2): who reads
 * the particle transmittance map that batches with BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW draw, and its size. */
enum {
    /* Nobody: the map isn't drawn (0, as before). */
    BTBH_GPU_SCENE_PARTICLE_SHADOW_OFF = 0,
    /* The lit particles: their sun's share times the map's transmittance (a smoke column's lee side darkens). */
    BTBH_GPU_SCENE_PARTICLE_SHADOW_PARTICLES = 1,
    /* The lit particles and the opaque surfaces the sun shadows (the column's shadow on the street). It takes the scene
       fragment shader's last free texture slot (production_model.frag and its _2d_shadows and _rc siblings). */
    BTBH_GPU_SCENE_PARTICLE_SHADOW_GROUND = 2,
    /* Bits 0-1: one of the three above. */
    BTBH_GPU_SCENE_PARTICLE_SHADOW_READERS = 3,
    /* Or'd in: the map at a quarter of the sun map's size each way (a sixteenth of its texels) instead of half (a
       quarter of them). Half is the default; a quarter suits a 1024 sun map (Be The Bullet Hell v2's Deck). */
    BTBH_GPU_SCENE_PARTICLE_SHADOW_QUARTER = 4
};

/* The order the opaque pass draws its batches in (BTBHGPUScenePost.opaque_sort, since 0.5.0). */
typedef enum BTBHGPUSceneOpaqueSort {
    /* The order given (as before 0.5.0). */
    BTBH_GPU_SCENE_OPAQUE_SORT_SUBMITTED = 0,
    /* Nearest first, so the depth test throws hidden pixels away before they are shaded. The key is the
     * view depth (clip w for a perspective view-projection, clip z for an orthographic one) of the batch's
     * centre: the mean, over its instances, of the instance transform applied to the centre of its geometry's
     * bounds (a model's whole bounds, whatever its material_slot; a skinned model's in its bind pose; a custom
     * mesh's vertices). Equal depths keep the order given. One key stands for the whole batch, so it says
     * little about an instanced batch spread over the view (trees across a map, the ground as tiles): its mean
     * lands mid-scene however near its nearest instances are. Such batches gain little from the sort; split
     * them by region, or pin them with KEEP_ORDER where they should draw first or last.
     * It moves only a batch whose picture can't depend on what was drawn before it: drawn in the opaque pass
     * (transparency_enabled 0, BTBH_GPU_SCENE_BLEND_ALPHA, not REFRACT), visible, depth_compare
     * BTBH_GPU_SCENE_DEPTH_LESS, the stencil off (reference 0, compare ALWAYS, KEEP, KEEP, REPLACE), transient
     * instances (instance_buffer NULL), bounds known, without BTBH_GPU_SCENE_BATCH_KEEP_ORDER. Every other
     * opaque batch keeps its place and nothing is moved across it, so the sort runs within each run of
     * movable batches between them: other depth compares (LESS_EQUAL overlays, ALWAYS), stencil writers and
     * testers, persistent instance buffers (their positions live on the GPU), a custom mesh with a position
     * that isn't finite, KEEP_ORDER.
     * Transparent and refracting batches draw after the opaque ones in the order given, as before, and so do
     * the shadow maps and the radiance cascades' sources.
     * The picture stays the same, except where two opaque surfaces have exactly the same depth (copies of one
     * surface): with LESS the first drawn shows, and the sort may change which is first; pin such a batch
     * with KEEP_ORDER or draw it with LESS_EQUAL. The pass may bind pipelines more often (the batches are no
     * longer grouped as given). Costs the CPU one pass over the movable batches' instances and a sort of the
     * batches; memory for it is kept with the window.
     * A host that draws everything with LESS_EQUAL (as Tyrian3D's batches do) sees nothing move here: see
     * FRONT_TO_BACK_LESS_EQUAL. */
    BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK = 1,
    /* As FRONT_TO_BACK, and it also moves batches drawn with BTBH_GPU_SCENE_DEPTH_LESS_EQUAL (the same
     * conditions otherwise), LESS and LESS_EQUAL batches sorting together. With LESS_EQUAL the last drawn of
     * two surfaces at exactly the same depth shows, so an overlay drawn coplanar over what it lies on (a decal,
     * a road on the ground, a selection ring) must keep its place: give it BTBH_GPU_SCENE_BATCH_KEEP_ORDER,
     * after what it covers, or the sort may draw it first and hide it. */
    BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK_LESS_EQUAL = 2,
    BTBH_GPU_SCENE_OPAQUE_SORT_COUNT = 3
} BTBHGPUSceneOpaqueSort;

/* Defined when BTBHGPUScenePost.opaque_sort (FRONT_TO_BACK and FRONT_TO_BACK_LESS_EQUAL) and
   BTBH_GPU_SCENE_BATCH_KEEP_ORDER exist (since 0.5.0). */
#define BTBH_GPU_SCENE_HAS_OPAQUE_SORT 1

/* The scene pass's colour targets per pixel (documented since 0.20.0, for Metal's tile memory). The opaque pass writes
 * the scene colour alone, or, with auxiliary outputs, four more targets the screen passes read: the ambient term, the
 * normal, the specular ambient and the emission. They are on while any of these runs: the SSAO or the HBAO
 * (ssao_enabled 1 or 2), the reflections (ssr_intensity, ssr_max_roughness and ssr_max_distance all above 0: they ride
 * the SSAO's resolve), the radiance cascades (radiance_cascades.tier not OFF, and running), FSR 3 (upscale_mode
 * BTBH_GPU_SCENE_UPSCALE_FSR3, while it runs), which adds a sixth target, the motion (the phone TAAU,
 * BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE, adds none). A radiance cascades debug view
 * drops the SSAO and the reflections. With the scene colour in RGBA16F (wherever that format can be a render target):
 *   - none of them:                                     8 bytes (RGBA16F);
 *   - the SSAO, the HBAO, the reflections, the cascades: 36 bytes (4 x RGBA16F + RGBA8);
 *   - FSR 3, with or without the others:                40 bytes (4 x RGBA16F + RGBA8 + RG16F).
 * Where RGBA16F can't be a render target the four float targets are RGBA8: 4, 20 and 24 bytes. Scene views draw the
 * same pass. The transparent pass writes the scene colour and, with FSR 3, the reactive mask (R8): 8 or 9 bytes.
 * Since 0.36.0 (RFC 0032 phase 2) the opaque pass writes only the targets its frame's passes read, so the occlusion
 * alone takes fewer: the HBAO's contact mode (ssao_enabled 2, ssao_contact 1) the scene colour, the ambient term (which
 * then carries the emission, the one thing the contact resolve reads of it) and the normal, 20 bytes (12 in RGBA8); the
 * HBAO's mode 1 or the SSAO the scene colour, the ambient term, the normal and the specular ambient, 28 bytes (16).
 * The reflections, the cascades and FSR 3 take all of them, as before (36 and 40 bytes). The pixels are as when the
 * opaque pass writes all of them, to the byte. (By Apple's tables, 20 and 28 bytes, or 32 with the normal rounded up,
 * fit a 32-byte device; not checked on one, so the advice below stands.) The debug switch BTBH_GPU_SCENE_READ_TARGETS=0
 * (read once a present, render into a target and prewarm, as BTBH_GPU_SCENE_LEAN is; "1", unset or another value: the
 * frame's targets alone) writes all of them again, as 0.35.0, to compare.
 * - The contact mode's three need 0.36.0's scene shaders (their ambient target carries the emission). Beside older
 *   ones (no production_model_lean_spot_targets.frag beside the fragment shader, looked for once per scene runtime,
 *   the window's, a render into a target's or a target view's, for the last fragment shader path it was asked with;
 *   a runtime asked with two paths in turn looks again at each switch) such a frame writes all of them, as 0.35.0,
 *   its pixels exact, and a line on stdout says so once a process.
 * - So since 0.36.0 ssao_enabled, ssao_contact and the reflections (ssr_intensity, ssr_max_roughness and
 *   ssr_max_distance, on while all three are above 0) choose the opaque pass's pipelines: a host that changes one at
 *   run time (an AO setting, the contact mode, SSR on or off, an ssr_intensity that fades to 0) prewarms the new post
 *   too, or that frame makes its pipelines then (a hitch, not a wrong picture). Before 0.36.0 every frame with any
 *   of them drew with the same ones.
 * Metal limits the colour targets of a pass per pixel: Apple's feature set tables give 32 bytes for families Apple2
 * and Apple3 (the A8 to A10 GPUs; the iOS simulator's device reports Apple2) and 64 for Apple4 (A11) and later, Apple
 * silicon Macs among them. Apple's tile layout may also round a target up to its alignment (the RGBA8 normal lies
 * between 8-byte targets), which makes 40 and 44 bytes: over 32 either way, under 64. On a 32-byte device a host turns
 * off the SSAO, the HBAO, the reflections, the cascades and FSR 3 (FSR 1 instead). The renderer doesn't detect such a
 * device: SDL 3.4's GPU API (3.4.22 too) exposes neither the limit nor the GPU family, so it can't fall back by
 * itself. */
typedef struct BTBHGPUScenePost {
    BTBHGPUTexture *lut_texture;
    float tonemap_white;
    float exposure;
    float contrast;
    float saturation;
    float cas_sharpness;
    float focus_point_x;
    float focus_point_y;
    float focus_direction_x;
    float focus_direction_y;
    float focus_half_width;
    float maximum_radius_pixels;
    float blur_curve;
    float highlight_threshold;
    float highlight_gain;
    uint8_t lut_enabled;
    uint8_t cas_enabled;
    uint8_t tilt_shift_enabled;
    uint8_t ssao_enabled;
    uint8_t tonemap_mode;
    uint8_t anti_aliasing;
    uint8_t upscale_mode;
    /* 1 flips the final scene image left-right before it is composited. */
    uint8_t mirror_horizontal;
    BTBHGPUSceneRadianceCascades radiance_cascades;
    /* HDR composite before grading. Fog blends toward linear fog_color by
     * 1 - exp(-((view distance - start) * density)^2), capped at the maximum
     * opacity; the cleared background counts as infinitely far. */
    float fog_color[3];
    float fog_density;
    float fog_start_distance;
    float fog_maximum_opacity;
    /* Edge fade: within fog_edge_fade_distance of the world XZ rectangle
     * (min x, min z, max x, max z) the fog rises to full, so the end of the
     * world dissolves into the fog colour. Surfaces nearer than
     * fog_edge_clear_distance (view depth) keep a crisp edge; the fade ramps
     * in over the next fog_edge_fade_distance. */
    float fog_edge_bounds[4];
    float fog_edge_fade_distance;
    float fog_edge_clear_distance;
    /* Soft-threshold bloom added to the HDR image before grading; the
     * threshold is in exposed units (scene colour times exposure). */
    float bloom_intensity;
    float bloom_threshold;
    float bloom_soft_knee;
    float bloom_scatter;
    /* Round vignette that darkens the HDR image toward the corners. */
    float vignette_intensity;
    float vignette_smoothness;
    uint8_t fog_enabled;
    uint8_t bloom_enabled;
    uint8_t vignette_enabled;
    uint8_t fog_edge_enabled;
    /* Temporal upscaling (BTBH_GPU_SCENE_UPSCALE_FSR3). Per transient instance its world translation
     * since the previous frame and the seconds its vertex-animated surface (dissolve, shatter) advanced
     * since then (four floats: x, y, z, seconds; the count must equal the transient instance count),
     * or NULL when nothing moves on its own. The camera's near and far planes and vertical
     * field of view (radians), the seconds since the previous frame, metres per world unit (0 for 1),
     * and the reactive mask's scale for transparent effects. temporal_reset starts a new history
     * (a camera cut); since 0.22.0 also the half-size reflections' (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION, RFC 0021
     * phase 2), with any upscaler. */
    const float *temporal_instance_motions;
    uint32_t temporal_instance_motion_count;
    float temporal_camera_near;
    float temporal_camera_far;
    float temporal_vertical_fov;
    float temporal_frame_seconds;
    float temporal_meters_per_unit;
    float temporal_reactive_scale;
    uint8_t temporal_reset;
    /* BTBH_GPU_SCENE_PREWARM_* bits (since 0.21.0, asked for by Be The Bullet Hell v2; in the byte that was
     * temporal_reserved[0], so the struct keeps its size and every other field its place): options of the prewarm
     * calls (btbh_gpu_window_scene_prewarm, _prewarm_views, _prewarm_render_to_target and its _view form), read once a
     * call. Presents and renders into targets ignore the byte, so a host may pass one post to both. 0 prewarms as
     * before; a bit the prewarm doesn't know fails it with BTBH_GPU_INVALID_ARGUMENT, naming the field. A renderer
     * before 0.21.0 ignores the byte (it was reserved, never read): check BTBH_GPU_SCENE_HAS_PREWARM_FLAGS. A host
     * that fills the post field by field without zeroing it must now set this byte to 0 before a prewarm: 0.20.0 never
     * read it, so a leftover value passed unnoticed, where now bits 2-7 refuse the prewarm, bit 0 adds pipelines and
     * bit 1 (since 0.27.0) leaves out the canvas's. */
    uint8_t prewarm_flags;
    /* BTBH_GPU_SCENE_TAAU_* bits (since 0.27.0; in the byte that was temporal_reserved[0], so the struct keeps its size
     * and every other field its place): the phone TAAU's options, read only when upscale_mode is
     * BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE (every other mode ignores the byte, as before). 0: the silhouette pass of the
     * largest body moving of its own. */
    uint8_t taau_flags;
    uint8_t temporal_reserved[1];
    /* Render-only world curvature: x the signed curvature (1 / radius in world units; positive bends
     * the ground down around the centre like a small planet, negative compresses distance like a
     * hyperbolic plane, 0 draws the world flat), y and z the world x and z it bends around. Gameplay,
     * lighting and shadows stay flat; only where the scene's vertices are drawn moves. */
    float world_curvature[4];
    /* Screen-space reflections, added in the SSAO resolve (production_ssao_resolve.frag.hlsl, which then runs
     * without ambient occlusion too): their intensity (0 off; it multiplies the Fresnel reflectance), the
     * roughest surface that reflects, how far a reflected ray looks and the thickness a hit may lie behind a
     * surface (render units). Without the radiance cascades they reflect nothing unless flags has
     * BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY: the scene's targets there mark every surface unlit, which they
     * skip (as since they came; kept so for the hosts that run them so). With BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION
     * (since 0.20.0) they are traced at half the render size in passes of their own instead. Since 0.36.0 whether they
     * are on (all three of the first above 0) chooses the opaque pass's pipelines: prewarm a post that turns them on or
     * off, an intensity faded to 0 included (the scene pass's colour targets per pixel, above). */
    float ssr_intensity;
    float ssr_max_roughness;
    float ssr_max_distance;
    float ssr_thickness;
    /* Ambient occlusion (ssao_enabled 1): the radius occluders count within (render units), its strength,
     * and with the cascades the share of the indirect light it occludes and the share of that the direct light
     * keeps (both 0...1; not under additive cascades with BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO, since
     * 0.12.0, where it darkens the ambient light as without the cascades). A zero radius leaves all four at their
     * defaults (1, 0.4, 0.75, 0.2). */
    float ao_radius;
    float ao_intensity;
    float ao_contact_strength;
    float ao_direct_share;
    /* Horizon-based ambient occlusion (ssao_enabled 2, from Tyrian3D), worked out after the opaque surfaces are
     * drawn and laid over them before the transparent ones, at half the render resolution (horizons in 4
     * directions of 4 steps, turned by a 4x4 pattern that a depth-aware pass evens out; a depth-aware upsample).
     * ssao_radius: how far round a point it looks for what hides it (world units; 0: 1, at most a tenth of the
     * view's height on the screen); the visibility is exp(-ssao_intensity * occlusion) ^ ssao_power (0: 1 each);
     * ssao_bias: how far over a surface's plane a point must stand to hide it (world units; 0: 0.03). Each
     * batch's ssao_mode says how it takes part. */
    float ssao_radius;
    float ssao_intensity;
    float ssao_power;
    float ssao_bias;
    /* 1: it darkens all the light of the opaque surfaces but their emission, lit or unlit (contact shading);
     * 0: the ambient light of lit surfaces, or with the radiance cascades on, all their light but the emission,
     * three quarters as much (but with BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO under additive ones). Since
     * 0.36.0 it chooses the opaque pass's pipelines (as ssao_enabled does): prewarm a post that changes it (the scene
     * pass's colour targets per pixel, above). */
    uint8_t ssao_contact;
    /* 1: the scene shows the occlusion alone, in grey (for tuning). */
    uint8_t ssao_debug_view;
    /* The order the opaque pass draws its batches in: a BTBHGPUSceneOpaqueSort (since 0.5.0, in a byte that
     * was ssao_reserved[0], so the struct keeps its size). 0 draws them in the order given, as before; a value
     * past the enum fails the present with BTBH_GPU_INVALID_ARGUMENT. */
    uint8_t opaque_sort;
    /* BTBH_GPU_SCENE_POST_* bits (since 0.9.0, in the byte that was ssao_reserved[0], so the struct keeps its
     * size). 0 renders as before; a bit the renderer doesn't know fails the present with
     * BTBH_GPU_INVALID_ARGUMENT. */
    uint8_t flags;
} BTBHGPUScenePost;

/* BTBHGPUScenePost.flags (since 0.9.0). Each needs the scene shaders of the release that brought it
 * (production_model*.frag, production_ssao_resolve.frag, production_hrc_resolve.comp), and nothing detects older ones:
 * with 0.8.0's SSR_SURFACE_REFLECTIVITY changes nothing and KEEP_HBAO darkens by the albedo (don't set it with them);
 * with 0.9.0's SSR_FACING_HITS changes nothing; with 0.11.0's (production_model_rc*.frag) KEEP_HBAO with contact AO
 * keeps the ambient light instead of the emission from its darkening (don't set it with them). */
enum {
    /* The ambient occlusion under additive radiance cascades (BTBHGPUSceneRadianceCascades.additive) darkens what it
     * darkens without the cascades: the horizon-based one (ssao_enabled 2, ssao_contact 0) and, since 0.12.0, the SSAO
     * (ssao_enabled 1) the ambient light of lit surfaces (diffuse, and specular as its occlusion goes); since 0.12.0,
     * contact AO (ssao_enabled 2, ssao_contact 1) all the opaque surfaces' light but their emission. Without it,
     * cascades of any kind make the HBAO and the SSAO darken three quarters of all their light but the emission (the
     * SSAO as ao_contact_strength and ao_direct_share say), which suits cascades that replace the scene's ambient light
     * and darkens additive ones, whose surfaces keep it (Be The Bullet Hell v2, who asked for it: with nothing glowing,
     * its night stage lost 1.4 sRGB levels on average once the cascades were on); and contact AO keeps the street
     * lamps' light (the cascades' scene shader carries it in the emission target) and the colour of opaque unlit
     * surfaces (v2's lit surfaces in a street lamp's pool came out up to 94 levels brighter than without the cascades).
     * - With nothing glowing, a frame is then the frame without the cascades, to the byte (SSR off). Under the omni
     *   shadow a pixel may differ by a level now and then: the cascades' variant of the scene shader rounds that light
     *   apart from the plain one. (With no ambient occlusion a frame with nothing glowing is that frame without the
     *   flag too, but for the transparent pass: nothing darkens the scene.)
     * - The transparent pass draws as without the cascades too (since 0.10.0), whatever the ambient occlusion (since
     *   0.11.0: the HBAO, ssao_contact 1, the SSAO of ssao_enabled 1, or none; 0.10.0 needed the HBAO): a transparent
     *   unlit batch takes the fast unlit shader, which adds no point light (nor the dark scene's darkening and spot,
     *   nor unlit 2 and 3's sun shadow). Under the cascades without the flag, and in 0.9.0 with it, such a batch draws
     *   with the cascades' scene shader, which does add them: v2's additive night overlays by its neon point lights
     *   (reach 2.6, energy 2.1) came out up to 200 sRGB levels brighter than without the cascades. This changes the
     *   frames drawn with the flag wherever a point light (or the dark scene, or unlit 2 or 3) meets a transparent
     *   unlit batch. A batch with BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK (since 0.12.0: v2's weapon beams and
     *   glows) keeps the cascades' scene shader, and draws as without the flag.
     * - The bounce light the cascades add isn't darkened (it isn't the ambient light), as their emitters' isn't. With
     *   contact AO (since 0.12.0) the HBAO is laid over the opaque scene before the cascades add it; without the flag,
     *   as in 0.11.0 with it, contact AO comes after them and darkens it with the rest.
     * - How: the opaque pass writes the scene's own ambient light to the targets the cascades' resolve reads its
     *   materials from (as without the cascades), and the albedo the bounce light lands on to the emission target,
     *   which the additive resolve doesn't otherwise read; with contact AO, which reads no ambient light, the emission
     *   it keeps to the ambient target. The bounce light is the same but at the edges of metal surfaces (a level or
     *   two), where the resolve's coarser samples blend albedo times (1 - metalness) instead of each apart.
     * - Screen-space reflections then weigh each surface by its reflectivity's luminance, as with
     *   BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY (the cascades' targets kept its colour); with no ambient occlusion
     *   they read the cascades' targets, as without the flag.
     * - Ignored, rendering as without it: without the cascades or with them not additive, and in the cascades' debug
     *   views (and the HBAO's debug view, ssao_debug_view, shows its occlusion as without it). With no ambient
     *   occlusion (ssao_enabled 0) the flag changes the transparent pass alone. Everything but the transparent pass
     *   (the ambient light, the bounce light's albedo, the reflections' reflectivity) applies with the HBAO in either
     *   mode and with the SSAO since 0.12.0; 0.9.0 to 0.11.0 applied it with ssao_enabled 2 and ssao_contact 0 only. So
     *   0.12.0 changes the frames drawn with the flag under additive cascades with contact AO or the SSAO. */
    BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO = 1u << 0,
    /* Screen-space reflections without the radiance cascades weigh each surface by its own reflectivity, as with
     * the cascades: its F0 (0.04 for a dielectric, 0.12 for glass, detail pattern 5, its albedo for a metal,
     * between them as metalness goes). Without it they reflect nothing there (see ssr_intensity). Asked for by
     * Be The Bullet Hell v2.
     * - The reflectivity is the F0's luminance, one channel: a dielectric, glass or a grey metal reflects as with
     *   the cascades, to the byte; a coloured metal reflects as bright, untinted.
     * - With the cascades on it changes nothing (they carry the F0 already); nor without SSR. */
    BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY = 1u << 1,
    /* Screen-space reflections take only hits a ray can make (since 0.10.0, asked for by Be The Bullet Hell v2: under
     * a steep camera in the rain, every actor left a noisy column of itself smeared down the wet street below it).
     * The depth buffer holds only the surfaces in front, so a ray that passes behind or beneath a thin object (a jet,
     * a kaiju's arm or tail) within ssr_thickness of it was taken for a hit on its visible face.
     * - A hit on a surface that faces along the ray (its normal less than 90 degrees from the ray's direction: the
     *   top of anything seen from above, for a ray that climbs from the street) can't be one: the ray passed behind
     *   or beneath that surface, and marches on to what lies past it.
     * - The hits left fade as the surface turns edge on to the ray (its normal within about 9 degrees of square to
     *   it) and as the ray passes farther behind the surface (from a quarter of ssr_thickness to all of it).
     * - Walls and the faces of objects turned toward the camera keep their reflections: a ray reflected from level
     *   ground keeps the camera's heading, so it meets them from the front.
     * - With or without the radiance cascades, and with BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY or without; it
     *   changes nothing without SSR. Needs this release's production_ssao_resolve.frag; older ones ignore it. */
    BTBH_GPU_SCENE_POST_SSR_FACING_HITS = 1u << 2,
    /* Screen-space distortion (RFC 0018, since 0.18.0): the frame draws the distortion sources set for it
     * (btbh_gpu_window_scene_set_distortion). Without it they are dropped undrawn: a preset's or a player's switch.
     * With it, btbh_gpu_window_scene_prewarm (and _prewarm_views) also makes the distortion's pipelines and field. With
     * it and no source drawn, the frame is as without it, to the byte. Renders into targets accept it and draw no
     * distortion. */
    BTBH_GPU_SCENE_POST_DISTORTION = 1u << 3,
    /* Screen-space reflections traced at half the render size each way (RFC 0021, since 0.20.0, asked for by Be The
     * Bullet Hell v2): a quarter of the rays, for reflections half as sharp. In the frame bench's city they cost
     * about 40 % less at a 2560 x 1440 or 3840 x 2160 render (0.90 to 0.53 ms at Be The Bullet Hell v2's 4K High on
     * an RTX 3070 Ti; since 0.22.0's temporal filter, which adds 0-0.1 ms to 0.20.0's half), a fifth to a quarter
     * less on its kaiju scene in the rain, a quarter less in the city at the Steam Deck preset's 960 x 600.
     * - The trace: one ray for each 2 x 2 block of render pixels, from the first of its pixels that reflects (in the
     *   fixed order top left, bottom right, top right, bottom left, the same every frame; one of the block's class
     *   first, the ground or a wall), with today's march, hit test, BTBH_GPU_SCENE_POST_SSR_FACING_HITS, blur and fades
     *   against the full-resolution depth.
     * - A temporal filter (since 0.22.0, RFC 0021 phase 2; 0.20.0 had a blur alone) evens the half-size reflections out
     *   over their neighbours (a small depth- and class-weighted blur, each neighbour weighed down by its brightness, so
     *   that one ray's bright hit doesn't spread) and over the frames: each block's value, reprojected on its surface's
     *   plane with the frame before's view-projection (FSR 3's jitter in both), takes 1/8 of the frame and keeps the
     *   rest of the history, clamped to what its neighbours see this frame. So the reflections of bright moving lights
     *   on rippled or rainy glossy ground don't sparkle in blocks under FSR 3's jitter (Be The Bullet Hell v2's kaiju
     *   effects in the rain: on the frame bench as often as at full resolution, where 0.20.0's flickered about a fifth
     *   more often), and a moving light's reflection follows it a frame or two behind, softly. Its first frame, and
     *   every frame after the history starts anew, is the blur alone. The history starts anew on a camera cut
     *   (temporal_reset, or a view's BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET for its half: with any upscaler), a new render
     *   size, a change of the views or of their halves, after a scene frame without the flag or without SSR, and after
     *   a frame dropped before it was submitted (canvas-only frames leave it); renders into targets neither read nor
     *   write the window's, nor keep one.
     * - Every pixel that reflects takes it from the four half-size texels round it, weighted by how near each lies to
     *   the pixel's own surface (where the pixel's flat plane, the ground's or a wall's, meets the camera's ray through
     *   the texel) and by class (the ground, walls and ceilings keep apart where they meet, and two walls whose
     *   headings part by 75 degrees or more, as at a building's corner, though a 2 x 2 block straddling the corner
     *   averages between the faces and serves both: the second face may take the first's reflection in a column a pixel
     *   wide), with its own gate (roughness, unlit, the background), Fresnel, intensity and roughness fade: glass
     *   panes, puddles and ice cracks keep their full-resolution edges. A pixel that no texel matches (a thin surface
     *   amid others) takes no reflection rather than a neighbour's: nothing bleeds across a silhouette or a wall's
     *   foot. Under an orthographic view the depth weighed by is the distance from the near plane (the march's
     *   thickness test, as at full resolution, assumes a perspective).
     * - It adds nothing to FSR 3's reactive mask (as the reflections never did; RFC 0021 phase 2 measured a reactive
     *   mask on them worse). Under FSR 3's jitter a still frame's reflections change about as little as at full
     *   resolution (the frame bench's rain at 4K High: 0.2 % of the reflecting pixels by more than 8 levels frame to
     *   frame, as at full resolution; 0.20.0's 0.7-0.8 %).
     * - Without SSR (ssr_intensity, ssr_max_roughness or ssr_max_distance 0; none may be below) it changes nothing, to
     *   the byte.
     * - The SSAO's resolve (production_ssao_resolve.frag) then runs only with the SSAO (ssao_enabled 1, or the
     *   cascades' contact AO): it lays the occlusion and marches nothing, and the reflections are added over its
     *   result; otherwise it doesn't run and they are added over the opaque scene, before the transparent pass, as
     *   always. The cost log times all three passes, with that resolve, as ssr_ms: in its pass frames' ssr step and
     *   (since 0.21.0) in its split frames' ssr group, which hold the same passes (before 0.21.0 a split frame timed
     *   them in its ssao group, with the occlusion).
     * - Scene views (RFC 0014): each view traces, filters (with its own history, reprojected with its own camera) and
     *   takes up its own half; no colour, depth or history read crosses the line between them (a block's class, its
     *   averaged normal, may take in the other view's by the line), the fade by the
     *   line is 0.16.1's (24 render pixels), and the pixels within 3/8 of a render pixel of the line take none (those
     *   within 1/4 both views draw, which the blend would add up, and an 1/8 more is the rasterizer's margin; none lie
     *   there on a line along pixel edges, as a split at the frame's middle).
     * - Renders into targets (render_to_target, target views) take it too, at the target's render size.
     * - With it, btbh_gpu_window_scene_prewarm (and _prewarm_views, _prewarm_render_to_target) also makes its passes'
     *   pipelines and the half-size targets (since 0.22.0 four RGBA16F: the trace's, two for the history and the blocks'
     *   classes; 29.5 MB together at a 2560 x 1440 render, 4.6 MB at 960 x 600), when its post has SSR
     *   too. Without the flag nothing of it is made; once made, it is kept while frames run without the flag (as the
     *   HBAO's targets are), and goes with the scene.
     * - A frame (or a prewarm) with the flag and SSR but without the SSAO's resolve (ssao_enabled 1, the cascades'
     *   contact AO) doesn't make the resolve's render-size target, which nothing writes then (since 0.22.0: 29.5 MB at a
     *   2560 x 1440 render); a later frame that needs it makes it.
     * - Needs production_ssr_trace.frag, production_ssr_temporal.frag (since 0.22.0, in 0.20.0's
     *   production_ssr_denoise.frag's place) and production_ssr_upsample.frag (this release's) beside the present's
     *   post fragment shader: a frame with SSR and the flag without one fails with BTBH_GPU_INVALID_ARGUMENT naming the
     *   file; so does a prewarm with them. A renderer before 0.20.0 refuses the flag (an unknown bit). */
    BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION = 1u << 4,
    /* The lean scene shaders (RFC 0022, since 0.24.0, asked for by Be The Bullet Hell v2 for phones): every batch that
     * would draw with a lit production_model*.frag draws with a lean file instead, a compile-time cut of the same
     * shader, without the full shader's fallback:
     * - production_model_lean.frag: the frame's sun shadow on;
     * - production_model_lean_spot.frag: the sun's shadow off, the spot's on (its 2D map, not the omni cube) with an
     *   occluder share (spot_occluder_shadow_strength and spot_occluder_shadow_reach above 0 in a lighting the frame's
     *   views draw with: the call's, or a view's own in btbh_gpu_window_scene_present_views and its prewarm; a view
     *   whose own share is 0 draws none), and the frame's opaque pass into one colour target (no HBAO, SSAO, SSR or
     *   FSR 3, whose targets the opaque pass writes);
     * - production_model_lean_spot_targets.frag (since 0.36.0, RFC 0032): as _lean_spot, the sun's shadow off and the
     *   spot's share on, when the frame's opaque pass draws into more than one colour target (HBAO, SSAO, SSR or FSR
     *   3): _lean_spot's cut, writing the targets (those the frame reads: BTBHGPUScenePost's colour targets), so HBAO,
     *   SSAO, SSR and FSR 3 frames keep the kaiju's shadow. Before 0.36.0 that frame drew with _lean_unshadowed,
     *   without the spot's shadow, and said so on stdout once a process. It still does beside scene shaders older than
     *   0.36.0 (no production_model_lean_spot_targets.frag beside the fragment shader: one more line, once a process,
     *   says so) rather than fail. The debug switch BTBH_GPU_SCENE_LEAN_SPOT_TARGETS=0 (read as BTBH_GPU_SCENE_LEAN
     *   is; "1", unset or another value: the new file) draws it so again, line included, to compare;
     * - production_model_lean_unshadowed.frag: every other frame. That includes a frame whose spot has no occluder
     *   share (the lean files draw no spot light, so its map would darken nothing).
     * Each has a _lamps twin, which a frame with BTBH_GPU_SCENE_POST_LEAN_LAMPS draws with (since 0.36.0).
     * On v2's phone, an Adreno 650 (Qualcomm's driver 512.502.0), the diagnostic build of these cuts drew its Low
     * preset's main pass in 21 ms with _lean_spot, 22 with _lean_unshadowed and 35-36 with _lean, against 165 ms with
     * 0.23.0's shaders, and made a lean pipeline in 78-123 ms against 1.9-2.4 s.
     * - What they keep: the material (albedo, normal map, ORM, the alpha cut-off, emission and the instance light
     *   factor), the unlit modes (unlit 2's sun shadow included), the dig mask, the sun (diffuse and GGX; its shadow
     *   through the tent's comparison taps whatever directional_shadow_filter says: SOFT and TENT draw as TENT_PCF) and
     *   the fill (unshadowed), the BRDF lookup's multiscatter, the RIM, SHATTER, DISSOLVE and SOFT_PARTICLE surfaces,
     *   and ICE as a flat lift (its albedo times 1 plus
     *   surface_parameters0.z, clamped at 1, its roughness surface_parameters1.z, not scaled by the batch's factor;
     *   where they are 0, ICE's defaults: a 0.5 lift and 0.06; its occlusion the batch's; no plates or cracks, and a
     *   flat normal). _lean_spot draws the spot's
     *   shadow as Be The Bullet Hell v2's kaiju takes it: its share (spot_occluder_shadow_strength) of the light where
     *   the spot's own map shadows, through comparison taps, without the occluder's distance test
     *   (spot_occluder_shadow_reach only needs to be above 0), the sun's light alone with
     *   BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY (and spot_occluder_ambient_share of the ambient, since 0.25.0), every
     *   light without it; the spot light itself isn't drawn.
     * - The lean look (RFC 0022 phase 2, since 0.25.0, the look Be The Bullet Hell v2 picked on its phone; 0.24.0 drew
     *   an L1 ambient alone, dry, without the patterns), in all three files:
     *   - with image-based lighting on, the full shaders' ambient from all nine irradiance_sh coefficients (diffuse),
     *     and a reflection from the first four at the reflected view, times the specular occlusion (no procedural sky:
     *     the full shaders blend it in by the roughness); ambient_color with it off, as before;
     *   - the surface wetness (surface_wetness: the ground and paving darker and glossy in puddles, the facades' steep
     *     faces darker and semi-gloss), as the full shaders;
     *   - the surface detail patterns' albedo (ground, grass, facade, paving, glass, the facade's weather), from an
     *     array the renderer bakes from the full shaders' own pattern functions (production_detail_bake.frag), sampled
     *     trilinear: grain, stains, slabs, joints, panes and frames, fading with distance as the full shaders' do. The
     *     paving's tile (8 x 8 cells) is varied block by block, its slabs mirrored or moved by whole slabs, so it
     *     doesn't repeat as a grid; its joints are the full shaders'.
     *   The bake: 3 layers of 512 x 512 RGBA8 with their mips, 4,194,300 bytes of video memory, once a device: drawn on
     *   the GPU (30 draws, waited for) by the first lean pipeline any of the device's scene runtimes makes (a window's
     *   frame, its render into a target, a target view, or a lean prewarm of any of them), so prewarm the lean tier at
     *   load to bake there; every runtime that draws lean on the device shares it, and the last one released (its
     *   window's scene released or destroyed, btbh_gpu_window_scene_release_target_view) or the device's shutdown
     *   releases it. Measured: 1-14 ms on an RTX 3070 Ti with the driver's pipeline cache warm, 66-114 ms cold (most of
     *   it the pipeline's compile), and 254-289 ms on v2's Adreno 650 (Round 7). The first bake in a process says on
     *   stdout what it baked (layers, size, bytes, milliseconds). A host that never sets the flag bakes nothing, makes
     *   no bake pipeline and opens no bake shader. Since 0.34.0 (RFC 0031) the host may bake it at a moment it picks
     *   with btbh_gpu_device_bake_lean_detail, after which the device holds it until its shutdown; a device made with
     *   BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT bakes only there, and refuses every lean call before it.
     * - What they draw without (the batch degrades, it never falls back): world detail and its tables, the surface
     *   detail's bump, the rain's ripples, the glass's lit windows and the lamp lens's glow at night, cloud shadows,
     *   the cover (a covered batch draws uncovered), the other surfaces (WATER, PIXEL_WATER, GLINTS, GLITTER and
     *   GLITTER_STATIC as SURFACE_NONE, each with its own material), the street lamps and point lights (and the dark
     *   scene's spot term on unlit surfaces; since 0.36.0 BTBH_GPU_SCENE_POST_LEAN_LAMPS draws the lamps, the point
     *   lights and the lens's glow), the spot light, the fill's, the omni and the particles' shadows on
     *   surfaces, and the sky's sharp reflection. _lean draws no spot shadow (with the sun's shadow on, a caster casts
     *   into the sun's map). A REFRACT batch isn't drawn, and the refraction copy isn't made.
     * - Unlit transparent batches (production_model_unlit.frag), lit particles and the volumes draw as before.
     * - Every call that takes a post takes it: presents, views, renders into targets, and the prewarms, which then make
     *   the lean pipelines in place of the full ones (a prewarm without it makes the full ones, as before). A lean
     *   prewarm picks its file as the frame does, so give it the frame's shadows and the spot's real share (strength
     *   and reach), not 0 placeholders: one prewarmed without the share makes _lean_unshadowed's pipelines, and the
     *   first frame with it makes _lean_spot's then (a cold compile mid-game). The lean pipelines are made by the first
     *   frame or prewarm that draws one, so a host that never sets the flag holds none, and the lazy creation log names
     *   them by their files.
     * - With the radiance cascades on (radiance_cascades.tier not BTBH_GPU_SCENE_RC_OFF), the present, the present of
     *   views (btbh_gpu_window_scene_present_views), a render into a target and the prewarms fail with
     *   BTBH_GPU_INVALID_ARGUMENT: the lean files have no cascades variant.
     * - Needs the lean files beside the present's fragment shader (this release's production_model_lean*.frag), and,
     *   until the device has baked, production_detail_bake.frag beside them (since 0.25.0) and the call's post vertex
     *   shader, which the bake draws with: a frame with the flag without one fails with BTBH_GPU_INVALID_ARGUMENT
     *   naming the file; so does a prewarm (a device that has baked, by btbh_gpu_device_bake_lean_detail or a lean
     *   pipeline, and holds the array, needs neither). The file is looked for again by each frame until it is there. A SPIR-V
     *   lean file from before 0.25.0 (it doesn't sample the baked surface detail) fails the same way, naming it, rather
     *   than draw the old look beside a new bake shader; a metallib is taken by its name alone. SPIR-V lean files keep
     *   their debug names (OpName) for these checks: a module stripped of every name isn't refused as stale, but can't
     *   be checked either (and a dug batch's still needs the dig mask's name). No full lit scene shader is read in a
     *   lean frame.
     * - The cost log's line for a lean frame (BTBH_GPU_COST_LOG: its frame, pass frame or render into a target) ends
     *   with tier=lean; since 0.25.0 so does a frozen frame's (the lean present captured with
     *   btbh_gpu_window_capture_pending_scene_texture, then the canvas, whose line is that frame's).
     * - The debug switch BTBH_GPU_SCENE_LEAN (read with SDL_getenv by each present, render into a target and prewarm,
     *   to try it without changing the host; trailing spaces, tabs, CRs and LFs ignored): "1" draws a frame as with
     *   the flag (but one with the radiance cascades on, which it leaves to the full shaders), "0" as without it (and
     *   lifts the cascades' refusal); another value is ignored. While it is set, a line on stdout says what it does to
     *   the frame (again when that changes, at most 8 times a process).
     * A renderer before 0.24.0 refuses the flag (an unknown bit). */
    BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS = 1u << 5,
    /* The FX cards' lean cut (RFC 0026, since 0.28.0, asked for by Be The Bullet Hell v2 for its phone tier): every
     * BTBH_GPU_SCENE_SURFACE_FX_CARD batch the frame draws takes production_model_unlit_fx_lean.frag (its _soft,
     * _volumes and _soft_volumes siblings) in place of the full FX files: one frame tap at the nearest frame (z
     * rounded, no blend), erosion and its band from that frame's noise (no scroll, no polar mapping, no custom w
     * offset: no noise tap) and the ramp tap: the fast unlit shader's two texture reads. Everything else as the full
     * files. Every call that takes a post takes it (presents, views, renders into targets, the prewarms, which then
     * make the lean FX pipelines in place of the full ones). On a frame without an FX card the bit changes nothing, to
     * the byte. Independent of BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS, and allowed with the radiance cascades. The
     * cost log's line for a frame that drew an FX card with the lean files ends with fx=lean. The debug switch
     * BTBH_GPU_SCENE_LEAN_FX ("1" as with the bit, "0" as without; read with SDL_getenv by each present, render into a
     * target and prewarm; trailing spaces, tabs, CRs and LFs ignored; another value is ignored) overrides it. A
     * renderer before 0.28.0 refuses the bit (an unknown bit). */
    BTBH_GPU_SCENE_POST_LEAN_FX_CARDS = 1u << 6,
    /* The lean files' lamp twins (RFC 0032, since 0.36.0, asked for by Be The Bullet Hell v2 for its phone's Medium
     * preset): with BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS, every batch the frame draws with a lean file draws with
     * its _lamps twin (production_model_lean_lamps.frag, _lean_spot_lamps, _lean_unshadowed_lamps,
     * _lean_spot_targets_lamps and their _fade twins): the same cut plus the full shaders' street lamps (through the
     * sun's BRDF, the normal map's normal and the wetness's roughness: pools on dry ground, glints on wet) and point
     * lights (on lit and unlit surfaces, eased under point_light_ceiling), with the full shaders' BRDF and falloffs,
     * and the lamp lens's glow at night (the surface detail's pattern 6, by window_glow), all unshadowed, as in the
     * full shaders. Not the full shaders' bump, ripples, lit windows, dark scene's spot term or spot light.
     * - Capped: the first BTBH_GPU_SCENE_LEAN_MAX_LAMPS lamps and BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS point lights of
     *   the lighting (each view's, or the call's). More aren't refused: the rest aren't drawn, and a line on stdout
     *   says so, once a process, from the first lean frame with the bit that has more, lit or not (a frame whose first
     *   ones are dark and a later one lit draws the plain files, and the later one is what isn't drawn). The
     *   lighting's own limits stand (more than BTBH_GPU_SCENE_MAX_LAMPS lamps is refused).
     * - Their own light functions (RFC 0033 phases 2 and 3, since 0.39.0; before, the full shaders' own): the twins
     *   evaluate their lights before the sun's shadow taps and take each lamp's and point light's constants from a
     *   table the renderer fills for each pass step of each view (their third uniform buffer; lamps and point lights
     *   that add nothing left out, the order kept). Their lamps and point lights are within 1 level of the full
     *   shaders' at 99.9 % of the pixels and 3 levels at the most (8-bit; in this repository's checks 1 texel of 16384
     *   by 1 level). Where they light nothing they are the plain files' bytes in this repository's checks (Vulkan on
     *   Windows; on Metal two lean files may differ by 1 level), but not everywhere: in Be The Bullet Hell v2's held-day
     *   captures with BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0 (NVIDIA), 7 and 4 pixels at 1 level. By default a frame that
     *   lights nothing draws the plain files (below). The twins need their own release's library. A light's colour
     *   times its energy is taken as one float: past FLT_MAX it is infinite in the twins, where the full shaders'
     *   light may stay finite.
     * - The bit allows the twins; the frame's lighting picks them (RFC 0033 phase 1a, since 0.38.0, for Be The Bullet
     *   Hell v2's phone, where the twins cost 5-6.5 ms on a frame they light nothing in): a frame with the bit draws
     *   every batch with the twins when a lighting it draws with (each view's, or the call's) lights something they
     *   draw: a lamp among the first BTBH_GPU_SCENE_LEAN_MAX_LAMPS with an energy above 0, or a point light among the
     *   first BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS with an energy other than 0 or a value that isn't finite. When none
     *   does but the call's window_glow is above 0, only the batches whose surface detail is the lamp lens's
     *   (BTBH_GPU_SCENE_DETAIL_LAMP_LENS, pattern 6) draw with the twins, and the rest with the plain files: the lens's
     *   glow is the only term of the twins' that window_glow reaches, and the plain files read it in no pattern.
     *   Otherwise every batch draws with the plain files. The picture is the twins' either way (to the byte in this
     *   repository's checks, Vulkan on Windows; since 0.39.0 not everywhere: Be The Bullet Hell v2's held-day captures,
     *   above, differ in a few texels by 1 level): every term the twins add is exactly 0 where the plain files draw (a
     *   lamp of energy 0 and an all-finite point light of energy 0 add nothing). A present of views with one view lit
     *   draws the twins in every view. A prewarm with the bit makes both files' pipelines (the plain files' and the
     *   twins', for its set and targets), so a flip at dusk, with a flash or to the lens's glow makes none; one without
     *   it makes the plain files' alone. The twins' pipelines are made by the first lit frame or prewarm with the bit,
     *   so a host that never sets it holds none. The debug switch BTBH_GPU_SCENE_LEAN_LAMPS_WHEN_LIT=0 ("0"
     *   as 0.36.0; read with SDL_getenv by each present, render into a target and prewarm; trailing spaces, tabs, CRs
     *   and LFs ignored; "1", unset or another value: the lighting picks) draws the twins on every frame with the bit
     *   and makes a prewarm with it make the twins' pipelines alone, as 0.36.0 did. Before 0.38.0 the bit picked the
     *   twins whatever the lighting: check BTBH_GPU_SCENE_HAS_LEAN_LAMPS_WHEN_LIT.
     * - Without BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS (or with BTBH_GPU_SCENE_LEAN=0) the bit does nothing: the full
     *   shaders draw their lamps anyway; it isn't refused, so a host may keep it set while it switches tiers. With the
     *   radiance cascades it is refused only as the lean tier is.
     * - Needs the _lamps twins beside the present's fragment shader (this release's): a frame with the bit without its
     *   twin fails with BTBH_GPU_INVALID_ARGUMENT naming the file; so does a prewarm. Since 0.38.0 only a frame that
     *   draws the twins fails so (a frame that lights nothing draws its plain file; one lit by window_glow alone
     *   needs the twin when it has a lens batch, in view or not); a prewarm with the bit still does, as it makes both.
     * - The cost log's line for a frame drawn with the twins says lamps=lean right after tier=lean; since 0.38.0 one
     *   with the bit drawn with the plain files (nothing lit) says lamps=idle there instead, and one lit by
     *   window_glow alone says lamps=glow when its batches include a lens batch (the call's batches, in view or not:
     *   one its visibility hides counts, and isn't drawn; those drawn take the twins), lamps=idle when they don't. So
     *   a host's day with window_glow above 0 logs lamps=glow on every frame whose batch list holds a sign, on screen
     *   or not: split its frames by that word, not by the weather.
     * - The debug switch BTBH_GPU_SCENE_LEAN_LAMPS ("1" as with the bit, "0" as without; read with SDL_getenv by each
     *   present, render into a target and prewarm; trailing spaces, tabs, CRs and LFs ignored; another value is
     *   ignored) overrides it.
     * The last bit of flags. A renderer before 0.36.0 refuses the bit (an unknown bit). */
    BTBH_GPU_SCENE_POST_LEAN_LAMPS = 1u << 7
};

/* Defined when BTBHGPUScenePost.flags and BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO exist (since 0.9.0). */
#define BTBH_GPU_SCENE_HAS_ADDITIVE_CASCADES_KEEP_HBAO 1
/* Defined when BTBHGPUScenePost.flags and BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY exist (since 0.9.0). */
#define BTBH_GPU_SCENE_HAS_SSR_SURFACE_REFLECTIVITY 1
/* Defined when BTBH_GPU_SCENE_POST_SSR_FACING_HITS exists (since 0.10.0). */
#define BTBH_GPU_SCENE_HAS_SSR_FACING_HITS 1
/* Defined when BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION exists (RFC 0021, since 0.20.0). */
#define BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION 1
/* Defined when BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION's reflections have their temporal filter (RFC 0021 phase 2, since
   0.22.0: production_ssr_temporal.frag, and temporal_reset and BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET reset its history). */
#define BTBH_GPU_SCENE_HAS_SSR_HALF_TEMPORAL 1
/* Defined when BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS exists (RFC 0022, since 0.24.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS 1
/* Defined when BTBH_GPU_SCENE_POST_LEAN_FX_CARDS exists (RFC 0026, since 0.28.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS 1
/* Defined when BTBH_GPU_SCENE_POST_LEAN_LAMPS exists (RFC 0032, since 0.36.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_LAMPS 1
/* Defined when a frame with BTBH_GPU_SCENE_POST_LEAN_LAMPS draws the _lamps twins only when its lighting lights
   something they draw (window_glow alone: only in the lamp lens's batches), the plain lean files otherwise, and a
   prewarm with the bit makes both (RFC 0033 phase 1a, since 0.38.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_LAMPS_WHEN_LIT 1
/* The street lamps and point lights the lean files' lamp twins draw: the first of the lighting's (RFC 0032, since
   0.36.0). */
#define BTBH_GPU_SCENE_LEAN_MAX_LAMPS 16u
#define BTBH_GPU_SCENE_LEAN_MAX_POINT_LIGHTS 16u
/* Defined when a lean frame with the sun's shadow off and the spot's share on draws the spot's shadow into more than
   one colour target, production_model_lean_spot_targets.frag (RFC 0032 phase 1b, since 0.36.0). */
#define BTBH_GPU_SCENE_HAS_LEAN_SPOT_TARGETS 1

/* BTBHGPUScenePost.prewarm_flags (since 0.21.0): options of the prewarm calls, which presents ignore. */
enum {
    /* RFC 0016 (asked for by Be The Bullet Hell v2, which draws some kinds both with and without
     * BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS: by preset, or on some draws of a kind): for every batch with the bit
     * that the prepass can draw, the prewarm also makes the pipelines the batch draws with without the bit (its LESS
     * opaque pipelines, as for the same batch unflagged), beside the depth-only pipeline and the LESS_EQUAL ones
     * without depth writes that it makes for the bit anyway. So one flagged template covers its kind drawn both ways:
     * a present that draws it with the bit, without it, or both in one frame makes nothing. prewarm_created_count
     * counts the extra pipelines (0 where they exist already). Without the flag a flagged template makes the prepass's
     * pipelines alone, as in 0.20.0. A batch without the bit, and one whose bit the prewarm drops (one the prepass
     * can't draw: see BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS), is prewarmed as without the flag. With
     * BTBH_GPU_SCENE_PREPASS=0 (the bit ignored) a flagged batch's pipelines are its unflagged ones, flag or not. */
    BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS = 1u << 0,
    /* Since 0.27.0: btbh_gpu_window_scene_prewarm and _prewarm_views leave the canvas alone: they don't make the
     * canvas's pipelines (and the shaders they load for them) that they make by default when the canvas's production
     * shaders sit beside the post shader (btbh_gpu_window_scene_prewarm, below). For a host that prewarms a window it
     * finishes without btbh_gpu_window_canvas_present (by copies, renders into targets), or whose canvas runs other
     * shaders: its first prewarm then makes 8 pipelines fewer (12 with an R8 atlas held, 16 or 24 while HDR is on).
     * The window's first canvas present makes them, as before 0.27.0. The render-to-target prewarms never make the
     * canvas's, bit or not. Refused (BTBH_GPU_INVALID_ARGUMENT) by a renderer before 0.27.0: check
     * BTBH_GPU_SCENE_HAS_PREWARM_NO_CANVAS. */
    BTBH_GPU_SCENE_PREWARM_NO_CANVAS = 1u << 1,
    /* RFC 0028 (since 0.31.0, for Be The Bullet Hell v2, whose camera mode turns the fade on and off): for every
     * template with BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE that the fade takes, the prewarm also makes the pipelines
     * it draws with without the bit (its LESS ones, or with BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS its prepass's
     * depth-only one and its LESS_EQUAL ones), beside the faded ones it makes for the bit anyway, so one template covers
     * its kind with the fade on and off: the mode's toggle makes nothing. With BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS
     * a prepassed faded template also makes its _fade pipelines (the frames that draw it without the prepass), and with
     * both bits its LESS ones too. A template whose bit the prewarm drops (one the fade refuses) is prewarmed as without
     * the flag; with BTBH_GPU_SCENE_HEIGHT_FADE=0 a faded template's pipelines are its unfaded ones, flag or not. Refused
     * (BTBH_GPU_INVALID_ARGUMENT) by a renderer before 0.31.0: check BTBH_GPU_SCENE_HAS_HEIGHT_FADE. */
    BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS = 1u << 2,
    /* RFC 0036 (since 0.44.0, for Be The Bullet Hell v2, which turns the cel look on and off in its settings): the
     * prewarm also makes the other set of pipelines the cel look picks (btbh_gpu_window_scene_set_cel_look), beside the
     * set it makes anyway. When the window's look has no shading item, that is the scene files' _cel twins: since
     * 0.45.0 those of the batches whose draws take the look (RFC 0036's decision 23), in 0.44.0 one for every template
     * the full scene files draw. When it has, it is the plain files' pipelines of the batches that draw a twin (every
     * other batch draws with its plain file either way). And the _cel twins of the post tail and of the occlusion
     * resolves the frame runs. Turning the look's items on or off then makes nothing. A lean prewarm makes only the
     * post tail's and the resolves' (the lean files ignore the shading). A missing twin fails the prewarm, naming the
     * file. Refused (BTBH_GPU_INVALID_ARGUMENT) by a renderer before 0.44.0: check BTBH_GPU_SCENE_HAS_CEL_LOOK.
     * Its cost is the driver's compile of the other set's pipelines. With a cold driver cache a v2-like desktop High
     * scene on an RTX 3070 Ti prewarms with the look off in 5.3 s without the bit and in 9.2 s with it (0.44.0:
     * 12.3 s), and with the look on in 7.5 s without the bit (0.44.0: 6.8 s) and in 8.9 s with it (0.44.0: 11.7 s);
     * warm, in 33-96 ms in every case. */
    BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS = 1u << 3
    /* (Bit 4 and up: refused by the prewarms.) */
};
/* Defined when BTBH_GPU_SCENE_PREWARM_NO_CANVAS exists and the scene prewarms make the canvas's pipelines (since
   0.27.0). */
#define BTBH_GPU_SCENE_HAS_PREWARM_NO_CANVAS 1

/* Defined when BTBHGPUScenePost.prewarm_flags and BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS exist (since 0.21.0). */
#define BTBH_GPU_SCENE_HAS_PREWARM_FLAGS 1

typedef struct BTBHGPUSceneReport {
    BTBHGPUResult result;
    uint32_t drawable_width;
    uint32_t drawable_height;
    uint32_t batch_count;
    uint32_t primitive_draw_count;
    uint32_t prepared_geometry_count;
    uint32_t instance_count;
    uint32_t transient_instance_count;
    uint32_t persistent_batch_count;
    /* RFC 0016 and RFC 0011 (since 0.20.0, in what was padding: the report keeps its 560 bytes on 64-bit and every
       other field its place): the GPU draw calls of the opaque, transparent and refraction passes and of the depth
       prepass (BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS). primitive_draw_count keeps counting the meshes those three
       passes drew, so draw_call_count - primitive_draw_count is the prepass's draws; without a prepass the two are
       equal. 0 when the present failed (and from a core before 0.20.0, which zeroes the report). Not in
       BTBHGPUSceneViewReport, which has no room for it (RFC 0011 phase 2 grows that struct). */
    uint32_t draw_call_count;
    double cpu_prepare_milliseconds;
    double cpu_upload_milliseconds;
    double cpu_shadow_encode_milliseconds;
    double cpu_swapchain_acquire_milliseconds;
    double cpu_target_ensure_milliseconds;
    double cpu_geometry_encode_milliseconds;
    double cpu_post_encode_milliseconds;
    BTBHGPUSceneRadianceCascadesStatus radiance_cascades;
    char message[256];
    /* The upscaling the scene ran (BTBHGPUSceneUpscaleMode): post->upscale_mode, except
       BTBH_GPU_SCENE_UPSCALE_FSR1 where FSR 3 was asked for and is unavailable (the device lacks
       its formats or shaders, an encode failed, or the scene was rendered to a target), and
       BTBH_GPU_SCENE_UPSCALE_LINEAR for a scene rendered to a target at its size or bigger. 0 when
       the present failed. Since 0.27.0: BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE where the phone TAAU ran (in a prewarm's
       report: where its frames will run it), and BTBH_GPU_SCENE_UPSCALE_LINEAR where it was asked for and didn't run
       (a render into a target, a frame of clipped views, an HDR frame, a device or build without its resources). */
    uint8_t upscale_mode;
    /* RFC 0018 (since 0.18.0, in the byte that was upscale_reserved[0], so the report keeps its size): the distortion
       sources the frame drew in any view, after skipping and culling (btbh_gpu_window_scene_set_distortion); 0 when no
       distortion pass ran. */
    uint8_t distortion_sources_drawn;
    /* RFC 0037 (since 0.45.0, in the byte that was upscale_reserved[0], so the report keeps its size): the batches of
       the call (a present's or a prewarm's) with BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE that would draw with a scene
       file's _soft twin (an unlit see-through batch the cascades' scene shader draws, its distance above 0) and drew,
       or were prewarmed, as without the bit because that twin's file is missing; at most 255 (a call that prepares a
       batch twice, as a prewarm with both cel variants does, counts it twice). 0: every twin the call's batches take
       was there (and from a core before 0.45.0). A REFRACT batch's missing twin fails the call instead. */
    uint8_t soft_fade_fallback_count;
    uint8_t upscale_reserved[1];
    /* Since 0.19.1, in what was the report's tail padding (it keeps its 560 bytes on 64-bit), asked for by Be The Bullet
       Hell v2: in a prewarm's report (btbh_gpu_window_scene_prewarm, _prewarm_views, _prewarm_render_to_target and its
       _view form), the GPU objects the call made: graphics and compute pipelines, samplers, textures and buffers (not
       the shaders it loaded for its pipelines and released, nor upload buffers). 0 when it found everything made
       already (a second call with the same arguments): above 0, the call covered something new. A call that fails part
       way counts what it made before; a present's report has 0. With BTBH_GPU_LOG_LAZY_CREATION=1 a prewarm prints a
       line for each creation as it makes it ("BTBH_GPU_PREWARM_MADE kind=... ms=..." and the lazy creation log's name;
       no window's log keeps them) and one with the counts by kind ("BTBH_GPU_PREWARM call=... made=..."). */
    uint32_t prewarm_created_count;
} BTBHGPUSceneReport;

typedef struct BTBHGPUFrameTelemetrySample {
    uint64_t frame_serial;
    double cpu_submit_milliseconds;
    double fence_completion_milliseconds;
} BTBHGPUFrameTelemetrySample;

const char *btbh_gpu_backend_driver_name(BTBHGPUBackendRequest backend);
BTBHGPUShaderFormat btbh_gpu_backend_shader_format(BTBHGPUBackendRequest backend);
BTBHGPUResult btbh_gpu_validate_capabilities(
    BTBHGPUBackendRequest backend,
    BTBHGPUFeatureFlags required_features,
    const BTBHGPUCapabilitySnapshot *snapshot,
    BTBHGPUValidationReport *report
);
BTBHGPUDevice *btbh_gpu_device_create(
    const BTBHGPUDeviceDescriptor *descriptor,
    BTBHGPUDeviceReport *report
);
void btbh_gpu_device_shutdown(BTBHGPUDevice *device);
void btbh_gpu_device_destroy(BTBHGPUDevice *device);
/* ---- The Vulkan pipeline cache (since 0.27.0, for Be The Bullet Hell v2's start on Android) ----
   A device that names a file keeps its Vulkan driver's pipeline cache (VkPipelineCache) in it between runs: a run
   loads the file at the device's creation and the driver then makes every pipeline it holds from it instead of
   compiling it again. On a Xiaomi 12X (Adreno 650) v2's title prewarm took 4.9 s without it and 0.12 s with a warm
   file (tap-to-menu 7.7 s against 2.9 s; Round 10, a diagnostic); the file was 431,251 bytes and its save 1.4 ms.
   - It needs a Vulkan device and an SDL built with this repository's patches/sdl-vk-pipeline-cache.patch (SDL 3.4's
     Vulkan backend makes its pipelines without a cache; libsdl-org/SDL#11629 would give it one, and the patch goes
     when that lands). The renderer finds the patch at run time. With an unpatched SDL, on Metal or any other backend,
     the cache is a clean no-op: nothing is read or written, the device runs as without a file, and the status says
     BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE and why. The renderer never chooses a folder: the host names the file, an
     absolute path in its app data folder (SDL_GetPrefPath, or Android's internal files folder); the folder must
     exist. (SDL resolves a relative path against the current folder, on Android against internal storage, with the
     APK's assets as a fallback for reads only.)
   - The file: a 48-byte header ("BTBHVKPC", the format's version 2, the header's size, the renderer's version
     (BTBH_GPU_VERSION_MAJOR, _MINOR, _PATCH), the driver's data's size and a 64-bit hash of it, little-endian), then
     the driver's data (vkGetPipelineCacheData). Before anything reaches SDL or the driver the renderer checks the
     file's size (at most BTBH_GPU_PIPELINE_CACHE_MAX_BYTES), the header, the renderer's version, the size the header
     gives, the hash, and the driver's own header at the data's start (VkPipelineCacheHeaderVersionOne: its size and
     version, vendorID, deviceID and pipelineCacheUUID) against the device's (read from the device's empty cache). A
     file that fails any check is ignored, never handed over (BTBH_GPU_PIPELINE_CACHE_REJECTED and why): the cache
     starts empty, as on a first start, and the first save with pipelines in it replaces the file. So a new renderer
     version, another GPU or a driver update (its pipelineCacheUUID changes) starts the cache fresh. A game update
     that keeps the renderer's version doesn't: its pipelines are added to the file's (only a renderer version bump
     clears out old ones).
   - Saves: after a scene prewarm (btbh_gpu_window_scene_prewarm, _prewarm_views, _prewarm_render_to_target and
     _prewarm_render_to_target_view) when the driver's cache may hold what the file doesn't (a pipeline made since the
     last load or save; or, asked at most every 2 s by prewarms that made none, a driver data size other than the one
     that went with the file: SDL's own pipelines, which nothing counts), at most once every 2 s while prewarms keep
     making pipelines (a prewarm in parts saves after its first part, then every 2 s, and the first call that makes none
     saves the rest; after a failed save, 2 s in any case); at btbh_gpu_device_shutdown on the same condition (the size
     always asked); and when the host asks (btbh_gpu_device_pipeline_cache_save, e.g. when the app goes to the
     background: Android may kill it there without a shutdown). Nothing is written when the driver's data is what the
     file holds (the same size and hash; a save the host asks for also writes the file again when it has gone missing,
     the prewarms' and the shutdown's only when something is new), nor ever for an empty cache (a device that made no
     pipeline writes nothing; a rejected file stays until a save has pipelines to replace it with). A save reads the
     driver's data size, the data into a buffer of that size, then the size again: a cache that changed meanwhile
     (pipelines made on another thread) is read again at its new size and written if it held still that time; if it
     moved again, nothing is written (a failed save: "the driver's cache changed while it was read") and a later save
     tries again; nothing cut short or past the buffer is ever written. A write goes to "<file>.<process id>.tmp"
     beside the file, is closed, then renamed over the file (MoveFileExW on Windows, rename on POSIX): a process killed
     at any moment leaves the old file or the new one, never part of one (one cut by a power loss is rejected by its
     size or hash). A temporary is only ever written, renamed or removed by its own process (another process's, left
     by a kill inside a save, stays). A failed save leaves the file as it was and says why (the status, one SDL_Log
     line).
   - The log (SDL_Log, logcat on Android): one line a device at its creation, only when a file is named, starting
     "BTBH_GPU_PIPELINE_CACHE" (the file, its state and why, the sizes and the load's time), a line for each file
     written, one for the first save a device finds with nothing to write, and one for each failed save.
   - One live device per file: a second device made with a file another live device holds runs without the cache
     (BTBH_GPU_PIPELINE_CACHE_FILE_IN_USE). Files are compared by their path as given.
   - The environment variable BTBH_GPU_PIPELINE_CACHE (for tests and benches; read at each device's creation): a path
     names the file for every device and wins over the host's; "0" turns the cache off even when the host names a
     file (the status then says BTBH_GPU_PIPELINE_CACHE_TURNED_OFF); unset, empty or only spaces, the host's path is
     used. A switch's value ("1", "on", "true", "yes", "off", "false", "no", any case) is refused, never taken as a
     file's name: one error line, the cache off (BTBH_GPU_PIPELINE_CACHE_ENVIRONMENT_INVALID). Spaces, tabs and line ends
     around the value are left out to tell those apart ("0 " is off, " 1 " refused); a path is taken as given. */
#define BTBH_GPU_HAS_PIPELINE_CACHE 1
/* The largest pipeline cache file the renderer reads or writes, its header included (64 MiB; v2's title cache on the
   Adreno was 0.4 MB). A larger file is rejected unread (BTBH_GPU_PIPELINE_CACHE_TOO_LARGE); driver data that would
   make one isn't saved. */
#define BTBH_GPU_PIPELINE_CACHE_MAX_BYTES (64u * 1024u * 1024u)
/* The longest file path the cache takes, in bytes, its terminator included (a longer one: _PATH_TOO_LONG). */
#define BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY 1024u

/* BTBHGPUDeviceOptions.flags (since 0.34.0). */
typedef enum BTBHGPUDeviceFlags {
    /* The lean surface detail (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) is baked only by btbh_gpu_device_bake_lean_detail
       (RFC 0031, asked for by Be The Bullet Hell v2). Until a call succeeds, each lean call of the device's windows
       fails with BTBH_GPU_INVALID_ARGUMENT and makes, draws and presents nothing: a present
       (btbh_gpu_window_scene_present_instances and _with_visibility), a present of views, a render into a target or a
       target view, and the four prewarms (btbh_gpu_window_scene_prewarm, _prewarm_views, _prewarm_render_to_target and
       _prewarm_render_to_target_view), with the post bit or with BTBH_GPU_SCENE_LEAN=1 (a call the frame would draw
       lean: not one with the radiance cascades on, which fails as before). The refusal is the call's first step: the
       report's message names the call ("BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: the lean surface detail isn't baked:
       the device is BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT; call btbh_gpu_device_bake_lean_detail before any lean
       call (refused: btbh_gpu_window_scene_prewarm)"), the device logs it once (SDL_Log, at its first refusal) and
       counts every one (BTBHGPULeanDetailStatus.refused_calls). Full calls are unaffected. A refused call leaves
       nothing behind (no scene runtime, target, pipeline or shader made, no swapchain texture acquired, no command
       buffer or frame begun, no HDR or frame start, nothing of the prewarm's counts or the pipeline cache's saves, no
       frame counter moved; a present of views zeroes its view_reports, as the views' checks do; the refusal is the
       call's first step), so a host may answer a refusal by calling btbh_gpu_device_bake_lean_detail and making the
       same call again: the retry draws what the call would have drawn on a device without the flag that had baked
       (Be The Bullet Hell v2's release builds do so, once, after a warning; its debug runs end on the refusal). */
    BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT = 1u << 0
} BTBHGPUDeviceFlags;

/* btbh_gpu_device_create_ex's options (since 0.27.0). Zero it, then set what you need. */
typedef struct BTBHGPUDeviceOptions {
    /* The pipeline cache's file (UTF-8, as SDL's file calls take it): NULL or "" for none. Read at the call; the
       renderer keeps its own copy. */
    const char *pipeline_cache_path;
    /* BTBHGPUDeviceFlags (since 0.34.0, the place of 0.27.0's reserved[0]): 0 as before. An unknown bit is refused
       (BTBH_GPU_INVALID_ARGUMENT, BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES). */
    uint64_t flags;
    /* Zero (a non-zero word is refused: BTBH_GPU_INVALID_ARGUMENT), for options to come. */
    uint64_t reserved[6];
} BTBHGPUDeviceOptions;

typedef enum BTBHGPUPipelineCacheState {
    /* No file named, BTBH_GPU_PIPELINE_CACHE=0, or a switch's value there refused: the device runs as before 0.27.0. */
    BTBH_GPU_PIPELINE_CACHE_OFF = 0,
    /* A file was named, but this device has no cache: not Vulkan, an SDL without the patch, the file in use, ...
       (the reason). Nothing is read or written. */
    BTBH_GPU_PIPELINE_CACHE_UNAVAILABLE = 1,
    /* The cache started empty: no file yet (a first start). The first save with pipelines in it writes it. */
    BTBH_GPU_PIPELINE_CACHE_EMPTY = 2,
    /* The file's data was handed to the driver. */
    BTBH_GPU_PIPELINE_CACHE_LOADED = 3,
    /* The file was refused (the reason) and nothing of it reached SDL or the driver: the cache started empty and the
       first save with pipelines in it replaces the file. */
    BTBH_GPU_PIPELINE_CACHE_REJECTED = 4
} BTBHGPUPipelineCacheState;

typedef enum BTBHGPUPipelineCacheReason {
    BTBH_GPU_PIPELINE_CACHE_REASON_NONE = 0,
    /* (OFF) BTBH_GPU_PIPELINE_CACHE=0 over a file the host named. */
    BTBH_GPU_PIPELINE_CACHE_TURNED_OFF = 1,
    /* (UNAVAILABLE) The device isn't Vulkan's (Metal, ...). */
    BTBH_GPU_PIPELINE_CACHE_NOT_VULKAN = 2,
    /* (UNAVAILABLE) SDL has no pipeline cache: built without patches/sdl-vk-pipeline-cache.patch. */
    BTBH_GPU_PIPELINE_CACHE_SDL_UNPATCHED = 3,
    /* (UNAVAILABLE) SDL's patch is another version than this renderer's (Round 10's diagnostic patch: rebuild SDL
       with this repository's). */
    BTBH_GPU_PIPELINE_CACHE_SDL_PATCH_VERSION = 4,
    /* (UNAVAILABLE) The patched SDL made no VkPipelineCache, or its data has no header the renderer knows. */
    BTBH_GPU_PIPELINE_CACHE_DRIVER_NO_CACHE = 5,
    /* (UNAVAILABLE) Another live device holds this file. */
    BTBH_GPU_PIPELINE_CACHE_FILE_IN_USE = 6,
    /* (UNAVAILABLE) The path doesn't fit BTBH_GPU_PIPELINE_CACHE_PATH_CAPACITY. */
    BTBH_GPU_PIPELINE_CACHE_PATH_TOO_LONG = 7,
    /* (UNAVAILABLE) No memory for the cache's state. */
    BTBH_GPU_PIPELINE_CACHE_NO_MEMORY = 8,
    /* (EMPTY) No file yet. */
    BTBH_GPU_PIPELINE_CACHE_NO_FILE = 9,
    /* (REJECTED) The file is there but couldn't be read (or isn't a file). */
    BTBH_GPU_PIPELINE_CACHE_READ_FAILED = 10,
    /* (REJECTED) Larger than BTBH_GPU_PIPELINE_CACHE_MAX_BYTES (not read). */
    BTBH_GPU_PIPELINE_CACHE_TOO_LARGE = 11,
    /* (REJECTED) Shorter than its 48-byte header, or than the data size its header gives (cut short). */
    BTBH_GPU_PIPELINE_CACHE_TRUNCATED = 12,
    /* (REJECTED) Longer than its header gives (appended to). */
    BTBH_GPU_PIPELINE_CACHE_SIZE_MISMATCH = 13,
    /* (REJECTED) Not a pipeline cache file of this renderer's ("BTBHVKPC"). */
    BTBH_GPU_PIPELINE_CACHE_BAD_MAGIC = 14,
    /* (REJECTED) Another format version or header size (Round 10's diagnostic files are version 1). */
    BTBH_GPU_PIPELINE_CACHE_FORMAT_VERSION = 15,
    /* (REJECTED) Written by another version of the renderer. */
    BTBH_GPU_PIPELINE_CACHE_RENDERER_VERSION = 16,
    /* (REJECTED) The driver's data doesn't match its hash (corrupt). */
    BTBH_GPU_PIPELINE_CACHE_HASH_MISMATCH = 17,
    /* (REJECTED) The driver's header in the data: its size or version is wrong, or not the device's. */
    BTBH_GPU_PIPELINE_CACHE_VULKAN_HEADER = 18,
    /* (REJECTED) Another GPU vendor's (vendorID). */
    BTBH_GPU_PIPELINE_CACHE_OTHER_VENDOR = 19,
    /* (REJECTED) Another GPU's (deviceID). */
    BTBH_GPU_PIPELINE_CACHE_OTHER_DEVICE = 20,
    /* (REJECTED) Another driver's (pipelineCacheUUID: a driver update). */
    BTBH_GPU_PIPELINE_CACHE_OTHER_DRIVER = 21,
    /* (REJECTED) Every check passed, but SDL's patch or vkCreatePipelineCache refused the data (the message says). */
    BTBH_GPU_PIPELINE_CACHE_DRIVER_REFUSED = 22,
    /* (OFF) BTBH_GPU_PIPELINE_CACHE holds a switch's value ("1", "on", ...), not a file. */
    BTBH_GPU_PIPELINE_CACHE_ENVIRONMENT_INVALID = 23
} BTBHGPUPipelineCacheReason;

/* A device's pipeline cache (btbh_gpu_device_pipeline_cache_status). Sizes in bytes. */
typedef struct BTBHGPUPipelineCacheStatus {
    BTBHGPUPipelineCacheState state;
    BTBHGPUPipelineCacheReason reason;
    /* The file's size as found at the device's creation (0: no file, or not looked at). */
    uint64_t file_bytes;
    /* The driver's data handed over (LOADED: file_bytes less the 48-byte header; else 0). */
    uint64_t loaded_bytes;
    /* The driver's cache's data size just after the load (vkGetPipelineCacheData): about loaded_bytes when the driver
       kept the data, the bare header's few tens of bytes when it started empty. 0 when UNAVAILABLE or OFF. */
    uint64_t driver_bytes_at_load;
    /* The driver's data size at this device's last save (written or unchanged); 0 before the first. */
    uint64_t driver_bytes;
    /* The file's size after this device's last write; 0 before the first. */
    uint64_t saved_bytes;
    /* Files this device wrote; saves that wrote nothing as the data was what the file holds (or no pipeline was made
       since the last load or save, or the driver's cache was empty); saves that failed (a write that failed, or a
       driver cache that changed while it was read). */
    uint32_t saves;
    uint32_t unchanged_saves;
    uint32_t failed_saves;
    uint32_t reserved0;
    /* The load's wall time (the file's read and checks, the handover), and the last write's (the driver's data, its
       hash, the write and the rename). */
    double load_milliseconds;
    double save_milliseconds;
    /* The load's verdict as its log line gives it after the file's path: its state and why, the sizes, the time
       ("loaded: 431251 bytes (...) in 120.3 ms; the driver's cache holds ...", "rejected (another driver's: ...): ...");
       "" when OFF without a file named. */
    char message[256];
    /* The last save's outcome ("saved ...", "unchanged ...", "error: ..."); "" before the first. */
    char save_message[160];
    uint64_t reserved[4];
} BTBHGPUPipelineCacheStatus;

/* btbh_gpu_device_create with options (since 0.27.0): `options` NULL is btbh_gpu_device_create. A non-zero reserved
   word, or a flags bit this renderer doesn't know (since 0.34.0), is refused (BTBH_GPU_INVALID_ARGUMENT,
   BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES). The pipeline cache never fails
   the device's creation: its outcome is in btbh_gpu_device_pipeline_cache_status. */
BTBHGPUDevice *btbh_gpu_device_create_ex(
    const BTBHGPUDeviceDescriptor *descriptor,
    const BTBHGPUDeviceOptions *options,
    BTBHGPUDeviceReport *report
);
/* The device's pipeline cache now (since 0.27.0): BTBH_GPU_OK and `*status` filled (state OFF, every size 0, for a
   device without a file named); BTBH_GPU_INVALID_ARGUMENT for a NULL device or status, or a device shut down. Any
   thread, while the device lives. */
BTBHGPUResult btbh_gpu_device_pipeline_cache_status(
    const BTBHGPUDevice *device,
    BTBHGPUPipelineCacheStatus *status
);
/* Saves the device's pipeline cache now (since 0.27.0), e.g. when the app goes to the background: the driver's data,
   when it isn't what the file holds and the cache isn't empty, atomically (above); no 2-second wait. BTBH_GPU_OK when
   the file holds the driver's data afterwards (written, or unchanged), when the driver's cache is empty (nothing
   written), and when the device has no cache (OFF or UNAVAILABLE: nothing is done); BTBH_GPU_DEVICE_FAILURE when the
   save failed (the file as it was; the status's save_message says why); BTBH_GPU_INVALID_ARGUMENT for a NULL or
   shut-down device. Threads: any thread while the device lives (saves and the status are serialised; not during
   btbh_gpu_device_shutdown). The renderer holds no lock around its own pipeline creation (a device's windows are
   presented from one thread), so a save from another thread (an Android lifecycle callback) may overlap that
   thread's prewarm or frame: the driver allows it; a cache that changed while it was read is read again at its new
   size, and one that changed again then is not written (BTBH_GPU_DEVICE_FAILURE, "changed while it was read"; a later
   save tries again). From the rendering thread no save ever meets that. */
BTBHGPUResult btbh_gpu_device_pipeline_cache_save(BTBHGPUDevice *device);
/* ---- The lean surface detail, baked when the host says (since 0.34.0, RFC 0031, for Be The Bullet Hell v2) ----
   The lean files' baked surface detail (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: 3 layers of 512 x 512 RGBA8 with their
   mips, 4,194,300 bytes) is baked by the first lean pipeline any of the device's scene runtimes makes, unless the host
   bakes it first with btbh_gpu_device_bake_lean_detail: at a moment it picks (Be The Bullet Hell v2: the title's first
   frame, its fade held at black), the same bake to the byte (the same shaders, draws, command buffer and wait; the
   frames after it are the same to the byte too). After a call that succeeds the device holds the array until its
   shutdown (it counts as one of its users, so releasing every window and target view releases nothing), and no lean
   frame, render or prewarm bakes again: a tier switch mid-session costs nothing. A device made with
   BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT bakes only there: until the call, its lean calls are refused (see the flag: a
   refusal, then this call, then the same lean call again is supported). Without the flag and without the call nothing
   changes (CHIMERA, Tyrian3D and Be The Bullet Hell v1 draw no lean frame and bake nothing). A host may call it
   without the flag: it bakes there, and a lean frame before it bakes as before. */
#define BTBH_GPU_HAS_LEAN_DETAIL_BAKE 1

/* btbh_gpu_device_bake_lean_detail's input. Zero it, then set what you need. */
typedef struct BTBHGPULeanDetailBake {
    /* production_detail_bake.frag (.spv or .metallib, as shader_format), built and shipped with the lean files (since
       0.25.0): its file must have that name, in any folder. UTF-8, as SDL's file calls take it; 1023 bytes at most. */
    const char *bake_fragment_shader_path;
    /* The post vertex shader the frames take, production_post.vert (.spv or .metallib, as shader_format; its file's
       name is the host's, as the frames' post_vertex_shader_path): the bake draws its full-screen triangle. */
    const char *post_vertex_shader_path;
    /* BTBH_GPU_SHADER_FORMAT_SPIRV on Vulkan, _METALLIB on Metal (the device's backend's). */
    BTBHGPUShaderFormat shader_format;
    /* Zero (a non-zero word is refused). */
    uint32_t reserved0;
    /* RFC 0031's phase 2 (a cache file the bake is read from on a later start): NULL or "". This renderer has no
       phase 2: a non-empty path is refused (BTBH_GPU_INVALID_ARGUMENT). */
    const char *cache_path;
    /* Zero (a non-zero word is refused). */
    uint64_t reserved[4];
} BTBHGPULeanDetailBake;

typedef enum BTBHGPULeanDetailSource {
    /* The device holds no array (nothing baked yet, or released with its last lean runtime). */
    BTBH_GPU_LEAN_DETAIL_NONE = 0,
    /* Baked: by the call, or (without it) by the first lean pipeline. */
    BTBH_GPU_LEAN_DETAIL_BAKED = 1,
    /* (The call's outcome only.) The call found the device holding the array already: nothing done, at no cost; the
       device holds it from then on. */
    BTBH_GPU_LEAN_DETAIL_HELD = 2,
    /* RFC 0031's phase 2: uploaded from the cache file (never in this renderer). */
    BTBH_GPU_LEAN_DETAIL_LOADED = 3
} BTBHGPULeanDetailSource;

/* The device's lean surface detail (btbh_gpu_device_bake_lean_detail's outcome, btbh_gpu_device_lean_detail_status). */
typedef struct BTBHGPULeanDetailStatus {
    /* The call's: BAKED, HELD (or NONE when it failed). The status's: how the array the device holds was made (BAKED),
       NONE when it holds none. */
    BTBHGPULeanDetailSource source;
    /* 1 while the device holds the array; 1 once a call has made the device hold it until its shutdown. */
    uint32_t held;
    uint32_t held_by_device;
    /* 1 with BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT; the lean calls it refused (all of them, not only the logged one). */
    uint32_t explicit_mode;
    uint32_t refused_calls;
    /* 0 (in place of padding). */
    uint32_t reserved0;
    /* 4,194,300 while the device holds the array, else 0. */
    uint64_t bytes;
    /* The last bake's wall time, and its parts: the shaders, pipeline, array and sampler made; the 30 draws recorded,
       submitted and waited for (with what the GPU had queued before them). Whoever baked: the call or a lean pipeline.
       The call's HELD outcome: 0 (nothing done); the status keeps the bake's. */
    double milliseconds;
    double made_milliseconds;
    double draw_milliseconds;
    /* RFC 0031's phase 2 (always 0 in this renderer). */
    uint32_t cache_state;
    uint32_t cache_reason;
    double cache_read_milliseconds;
    double cache_upload_milliseconds;
    double cache_save_milliseconds;
    /* The call's outcome ("baked ... in 4.02 ms (...)", "held already: ...", or its error); the status's: the device's
       last outcome (a bake, a call, a refusal's message); "" before any. */
    char message[256];
    uint64_t reserved[4];
} BTBHGPULeanDetailStatus;

/* Bakes the lean surface detail now and makes the device hold it until btbh_gpu_device_shutdown. On the thread that
   presents the device's windows, between their calls (it needs no window: the bake records on a command buffer of its
   own and waits for it). The stdout line of the first bake in a process is said as before.
   - BTBH_GPU_OK when the device holds the array after the call: BAKED, or HELD (it held it already, baked by an earlier
     call or a lean pipeline: nothing done, 0 ms).
   - BTBH_GPU_INVALID_ARGUMENT, nothing made, for: a NULL or shut-down device; a NULL bake; a non-zero reserved word; a
     format other than SPIR-V or metallib, or one the device's backend doesn't take (metallib on Vulkan, SPIR-V on
     Metal); a cache_path (above); a path NULL, empty or too long; a bake_fragment_shader_path whose file isn't
     production_detail_bake.frag.spv or .metallib, in that format (the folder is the host's, as the post vertex shader's
     name), named; a shader file missing or empty (named first, then its path). The checks come in that order; all of
     them before HELD but the files' (a HELD call reads nothing).
   - BTBH_GPU_DEVICE_FAILURE when SDL fails to make a shader, the pipeline, the array or the sampler, or the draws
     (SDL's error).
   On a failure the device holds nothing it didn't hold, an explicit device keeps refusing, and the call may be made
   again. `status` may be NULL; it gets the outcome, its message the report's. */
BTBHGPUResult btbh_gpu_device_bake_lean_detail(
    BTBHGPUDevice *device,
    const BTBHGPULeanDetailBake *bake,
    BTBHGPULeanDetailStatus *status
);
/* The device's lean surface detail now: BTBH_GPU_OK and `*status` filled (NONE, nothing held, before any bake);
   BTBH_GPU_INVALID_ARGUMENT for a NULL device or status, or a device shut down. The thread that presents. */
BTBHGPUResult btbh_gpu_device_lean_detail_status(
    const BTBHGPUDevice *device,
    BTBHGPULeanDetailStatus *status
);
/* Upload staging (since 0.11.0, asked for by Be The Bullet Hell v2): keeps up to `bytes` of upload buffers for reuse.
   Every upload copies its data into a transfer buffer (host-visible memory) first. By default (a budget of 0) each
   upload makes its own and releases it, and SDL frees that memory at the next frame that presents: after a level's
   load, the first frame frees every one the load made (SDL 3.4 on Vulkan: about 0.1 ms each, more for big ones; 17 to
   28 ms for a load of 140 uploads on an RTX 3070 Ti). With a budget, uploads take ranges of a few pooled transfer
   buffers instead (at most 16, 4 MiB or a power of two that holds the upload), and a pooled buffer starts again once
   the GPU has finished every upload that read it (checked with fences, never waited for), so a load makes a few
   buffers and frees none. Pooled: textures (made, loaded, updated, arrays, heightfields), the shared geometry buffers
   (models' primitives and BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS meshes), custom meshes with buffers of their own (made,
   updated, updated in part) and instance buffer uploads (plain and BTBH_GPU_INSTANCE_BUFFER_UPLOAD_NO_CYCLE). An
   upload recorded into a frame waiting for its canvas (a NO_CYCLE upload or a plain mesh update meanwhile) still
   makes its own; queued uploads are copied from the scene's own transfer buffer, as without a budget. An upload
   bigger than the budget, or one while every pooled buffer is still being read, makes its own too. The pool's memory
   stays allocated until the budget is lowered (idle buffers beyond it are released), btbh_gpu_window_staging_trim
   drops them (since 0.42.0) or the device shuts down.
   Uploads and frames are the same to the byte with or without it. One device at a time: another device's call, a
   NULL or shut-down device return BTBH_GPU_INVALID_ARGUMENT.
   Since 0.13.0 a device made with BTBH_GPU_BACKEND_VULKAN starts with a budget of
   BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET (32 MiB), when no other device has the pool; a Metal device starts with none.
   The environment variable BTBH_GPU_UPLOAD_STAGING_BUDGET=<bytes>, read when a device is made, sets the budget it starts
   with instead (0: none, 0.12.0's behaviour), and this call changes it at any time. Why (Be The Bullet Hell v1's exit
   stall): SDL 3.4 frees a released upload buffer's memory only in a submit that presents, or in SDL_DestroyGPUDevice
   (about 0.1 ms each on an RTX 3070 Ti), so every upload since the last presented frame (a level streamed in, then
   quit; a minimized window) waited for the device's destroy. 1,500 such uploads made the exit 246 ms instead of
   about 70; with the budget, 77 ms. */
BTBHGPUResult btbh_gpu_device_set_upload_staging_budget(
    BTBHGPUDevice *device,
    uint32_t bytes
);
/* Defined when btbh_gpu_device_set_upload_staging_budget exists (since 0.11.0). */
#define BTBH_GPU_HAS_UPLOAD_STAGING_BUDGET 1
/* The upload staging budget a Vulkan device starts with (since 0.13.0). */
#define BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET (32u * 1024u * 1024u)
/* The upload staging pool now (since 0.41.0, btbh_gpu_window_staging_stats and _reserve). */
typedef struct BTBHGPUStagingStats {
    uint32_t chunks;                        /* pooled transfer buffers, the reserved ones included (at most 16) */
    uint32_t reserved_chunks;               /* btbh_gpu_window_staging_reserve's */
    uint64_t pooled_bytes;                  /* every chunk's size, summed */
    uint64_t reserved_bytes;                /* the reserved chunks' */
    uint64_t largest_chunk_bytes;
    uint64_t largest_reserved_chunk_bytes;  /* the largest upload the pool takes beyond the budget */
    uint64_t budget_bytes;                  /* btbh_gpu_device_set_upload_staging_budget's: it caps the other chunks */
    uint64_t chunks_made;                   /* since the pool started (its growth: an allocation each on Vulkan) */
    uint64_t chunks_dropped;                /* trimmed, dropped for room or a slot, released with the reserve */
    /* (Since 0.42.0, in what was reserved[0] and [1]) An estimate of the bytes the pool dropped (any drop: a trim, the
       budget's, for room or a slot, the reserve's release) that SDL hasn't freed yet: those dropped since the device
       last presented two frames, counted from when the pool's fences said the GPU was done with the chunk, so a drop
       counts for 2 presented frames, or up to 3 when the GPU still read the chunk. The rule is SDL 3.4's Vulkan's: it
       destroys a released transfer buffer in the first submit that asks for a swapchain image after the GPU is done
       with it, and frees its memory in the next (Metal and D3D12 free it in the first submit of any kind after the GPU
       is done with it, so there it reads high). A frame that presents nothing (hidden, minimized), or whose present
       finds the pool's lock taken (another thread's upload making a chunk), doesn't count: the estimate only stays
       higher. Vulkan can still free later than it says, a presented frame or more after it reads 0: when the pool
       handed the fence of the chunk's last upload back before SDL had looked at it and a later submission took it (SDL
       hands a fence out again at once), SDL waits for that submission too; above all with a GPU-bound load screen, 3
       frames in flight or a long upload in flight. A chunk a failed submit read (a lost device) is never freed, though
       it leaves the count. A host (v2) should confirm that the memory came back with its own numbers (PSS, MemFree). */
    uint64_t dropped_unpresented_bytes;
    uint32_t reserved[6];                   /* 0 */
} BTBHGPUStagingStats;
/* The window's device's upload staging pool now (since 0.41.0). Before and after a load: chunks_made moving means the
   pool grew (on Vulkan a transfer buffer is an allocation of its own: on an Adreno 650 15 to 30 ms for 32 MiB).
   BTBH_GPU_OK (all 0 when another device has the pool, or none does); BTBH_GPU_INVALID_ARGUMENT for a NULL window or
   stats, a window not claimed, a device NULL or shut down. Threads: any (the pool has a lock of its own). */
BTBHGPUResult btbh_gpu_window_staging_stats(
    BTBHGPUWindow *window,
    BTBHGPUStagingStats *stats
);
/* Makes the upload staging pool's chunks now and keeps them (since 0.41.0, for Be The Bullet Hell v2's load screen):
   the uploads of the frames after it (a picker's models and textures) then take ranges of chunks made at load, not of
   a chunk made by the first frame that needs one. On Vulkan each chunk is a transfer buffer and an allocation of its
   own, so this moves that cost here (BTBH_GPU_LOG_LOADS=2 names each one purpose=staging_reserve).
   It makes chunks of one size until the reserved chunks of at least that size hold `bytes`: a power of two of at least
   4 MiB that holds largest_upload_bytes (the biggest single upload the frames make: a texture's pixels with its mips,
   a model's geometry), doubled until at most 4 such chunks hold `bytes`. Reserved chunks already that big count, so
   calling it again with the same arguments makes nothing (v2: at the game's load, again at each picker opening), and a
   call with a smaller size is met by bigger chunks. The reserved chunks stand outside the budget
   (btbh_gpu_device_set_upload_staging_budget, which caps the other chunks): no trim, no budget change and no drop for
   room takes them, and uploads use them as any chunk (once the GPU has finished every upload that read one), an upload
   above the budget too when a reserved chunk holds it. bytes 0 releases the reserve: its chunks are the pool's like any
   other, trimmed to the budget now (SDL frees their memory at a later presented frame).
   A device without a budget (Metal's default, or a budget of 0) gets the pool's reuse for the reserved chunks only.
   BTBH_GPU_OK; BTBH_GPU_INVALID_ARGUMENT, with nothing made and SDL's error set, for a NULL window, a window not
   claimed, a device NULL or shut down, another device holding the pool, bytes or largest_upload_bytes above
   BTBH_GPU_STAGING_RESERVE_MAX_BYTES, or chunks that would pass BTBH_GPU_STAGING_RESERVE_MAX_CHUNKS reserved chunks or
   BTBH_GPU_STAGING_RESERVE_MAX_BYTES reserved bytes; BTBH_GPU_DEVICE_FAILURE when a chunk can't be made (SDL's error)
   or every slot of the pool is lent: the chunks made before it stay reserved. stats (NULL: not written): the pool
   afterwards, on success and failure alike (but the refusals). Threads: any; the calls run one at a time (since the
   0.41.0 review: a lock of their own, held while the chunks are made, so a call's caps and a release see every other
   call's chunks; a spinlock, so a second call on another thread spins, yielding, for the whole of the first, up to 8
   chunks' allocations: call it from one thread), and the pool's other users wait only while a chunk is placed (the
   pool's lock). bytes 0 on a pool no device has yet returns BTBH_GPU_OK and leaves it free. */
BTBHGPUResult btbh_gpu_window_staging_reserve(
    BTBHGPUWindow *window,
    uint64_t bytes,
    uint64_t largest_upload_bytes,
    BTBHGPUStagingStats *stats
);
/* The most btbh_gpu_window_staging_reserve keeps (since 0.41.0): 512 MiB in all, and 8 chunks of the pool's 16 (the
   other 8 stay for the budget's). A phone's GPU memory is its CPU's: about 16 times what v2's picker needs (a 32 MiB
   chunk for its largest upload), so a units slip or a negative size cast to uint64_t is refused, not met by
   allocations until Android ends the game. */
#define BTBH_GPU_STAGING_RESERVE_MAX_BYTES (512ull * 1024ull * 1024ull)
#define BTBH_GPU_STAGING_RESERVE_MAX_CHUNKS 8u
/* Defined when btbh_gpu_window_staging_reserve, btbh_gpu_window_staging_stats and BTBHGPUStagingStats exist (since
   0.41.0). */
#define BTBH_GPU_HAS_STAGING_RESERVE 1
/* What btbh_gpu_window_staging_trim did (since 0.42.0). */
typedef struct BTBHGPUStagingTrimReport {
    BTBHGPUStagingStats before;     /* the pool as the call found it */
    BTBHGPUStagingStats after;      /* and as it left it */
    uint32_t dropped_chunks;        /* this call's (after.chunks_dropped - before.chunks_dropped) */
    uint32_t lent_chunks_kept;      /* unreserved chunks a range is lent from, so not dropped, counted while
                                       bytes_above_keep isn't 0 */
    uint64_t dropped_bytes;         /* this call's */
    uint64_t bytes_above_keep;      /* the unreserved chunks' bytes above keep_bytes afterwards (lent chunks, or the
                                       cap): 0 = done */
    uint32_t reserved[8];           /* 0 */
} BTBHGPUStagingTrimReport;
/* Drops the upload staging pool's idle growth now (since 0.42.0, for Be The Bullet Hell v2's load screens): the chunks
   that aren't reserved and have no range lent, largest first (as the budget's trim), until those chunks hold at most
   keep_bytes, or until the next would take this call's drops past max_drop_bytes (0: no cap). Largest first can end
   well below keep_bytes: 16 + 8 + 8 + 8 MiB kept at 32 drops the 16 MiB chunk and leaves 24. A capped call still
   drops one chunk when the pool is above keep_bytes and one can go, one bigger than the cap too, so a call each frame
   always gets there. Reserved chunks (btbh_gpu_window_staging_reserve) stay, and the budget
   (btbh_gpu_device_set_upload_staging_budget, which other threads' uploads read) is unchanged: an upload that later
   needs more than the chunks left hold makes a chunk again (an allocation on Vulkan), up to the budget. A chunk the GPU
   may still read goes too, as in the budget's trim: SDL frees a released transfer buffer once the GPU is done with it.
   When (v2): at the end of a load screen, once its uploads are done, while it still presents frames: until
   BTBHGPUStagingStats.dropped_unpresented_bytes is 0, 2 to 3 presented frames after the last drop (an estimate, and
   Vulkan's rule: see there). On Vulkan SDL destroys a dropped chunk's buffer in the first presented frame after the GPU
   is done with it and frees its memory in the second, so the cost lands on that second frame, linear in the bytes: on
   an Adreno 650 64 MiB 4.46 ms (median, max 7.8), 128 MiB 10.7 ms (max 15). max_drop_bytes spreads it over frames
   (each call's drops take their own 2 to 3).
   BTBH_GPU_OK, with nothing to drop too, and all 0 when no device has the pool yet (it stays free for any device);
   BTBH_GPU_INVALID_ARGUMENT, with nothing dropped and SDL's error set, for a NULL window, a window not claimed, a
   device NULL or shut down, another device holding the pool. report (NULL: not written): written on BTBH_GPU_OK only.
   Threads: any; the pool's lock for the whole call, so before, the drops and after are one step. It doesn't wait for a
   btbh_gpu_window_staging_reserve call on another thread making its chunks: those are placed between two trims, never
   inside one. */
BTBHGPUResult btbh_gpu_window_staging_trim(
    BTBHGPUWindow *window,
    uint64_t keep_bytes,
    uint64_t max_drop_bytes,
    BTBHGPUStagingTrimReport *report
);
/* Defined when btbh_gpu_window_staging_trim, BTBHGPUStagingTrimReport and
   BTBHGPUStagingStats.dropped_unpresented_bytes exist (since 0.42.0). */
#define BTBH_GPU_HAS_STAGING_TRIM 1
/* Upload batching (since 0.26.1, for Be The Bullet Hell v2's start on Android; nothing to call). A load's uploads made
   on the thread that made the device (models' primitives and BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS meshes, textures
   made, loaded, as arrays or heightfields, custom meshes made with buffers of their own) are recorded into one command
   buffer, the batch, instead of one each: on an Adreno 650 each command buffer cost about 5.6 ms (GPU memory the
   kernel allocates), on an RTX 3070 Ti about 0.025 ms. A batched upload's success means its copy is recorded; it is
   submitted at the next flush point: after 512 uploads' copy ranges; when the staging pool's bytes lent to it reach
   half the budget, or the pool's slots holding its ranges half the 16 (or its uploads' buffers of their own half the
   budget; 32 MiB without a budget); when an upload on that thread finds the pool busy, room can't be made from the
   chunks the batch doesn't hold, and the batch holds chunks of it; on that thread before any command buffer the
   renderer acquires or submits after it (a frame's, a render into a target's, a read-back's, an update's); at a
   frame's start; before a wait for the GPU; and at btbh_gpu_device_shutdown. On that thread every upload that finds
   the pool busy, with or without an open batch, retries it, dropping chunks nothing is lent from to make room (they
   are freed once the GPU is done with them), instead of taking a one-off upload buffer. So
   everything the renderer submits later on that thread runs after it, as each upload's own command buffer did.
   Updates (textures, meshes, instance buffers) still submit their own command buffer.
   Limits, as documented: uploads made on a thread other than the one that made the device are not batched (each
   submits its own command buffer, as before), and a flush point reached on another thread can't submit the batch
   (SDL submits a command buffer only on the thread that acquired it): a host that uses a resource uploaded on the
   device's thread in another thread's GPU work, before the device's thread presents, acquires or waits again, must
   turn the batch off (below). btbh_gpu_device_shutdown called on another thread submits an open batch from that
   thread (the device is going; nothing else of it may run then).
   Every batch whose submit fails is logged (SDL_Log, logcat on Android: its uploads, their copy ranges and SDL's
   error), and the next upload that would join a batch on that device fails with "An earlier upload batch failed to
   submit, its <n> uploads (<m> copy ranges) lost: <SDL's error>" in its report; later uploads batch again.
   The environment variable BTBH_GPU_UPLOAD_BATCH=0, read when a device is made, turns it off for that device (0.26.0's
   command buffer an upload). BTBH_GPU_LOG_UPLOADS=1 prints, at the first frame's start after a load's uploads and at
   the device's shutdown, a line "BTBH_GPU_UPLOADS batch=on|off uploads= own_submits= batches= submits= arena=u/o
   textures=u/o custom_meshes=u/o instance_buffers=u/o others=u/o flushes=... failed= lost= pool_fallbacks=n/m"
   (u/o: the uploads of each kind since the last line, and those submitted in a command buffer of their own; n/m:
   uploads the busy pool gave a buffer of their own, m of them while the batch was open). */
/* A model load's images decoded on worker threads (since 0.27.0, for Be The Bullet Hell v2's start; nothing to call).
   btbh_gpu_window_model_load_ex (and _load) first walks the model's materials as its material loop will and queues
   every image the loop would read and decode (an external file, an embedded image), but those the window's share cache
   will give it (BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES); the renderer's decode workers read the files and decode
   them (stb_image) meanwhile. The loop then takes each image's pixels where it would have decoded it, and makes every
   texture, its upload, its mips and every ORM composition on the calling thread in the same order with the same calls,
   so the textures are the same to the byte, upload batching (above) is unchanged, and a failure gives the message
   (and leaves SDL_GetError()) as it did. The workers touch no window, device or texture: loads on several threads or
   devices share them, each load decoding itself what no worker has started, and none waits for another load's images.
   Every queued image of a load is decoded or dropped before the call returns (an embedded one before the model's glTF
   data is freed; a failed load's images no worker has started are dropped at once). A load's memory for its images is
   bounded: the decoded images it holds for the loop and the workers' reads and decodes in flight (each counted with
   stb_image's working memory, 2.25x to 7.25x its RGBA8 pixels by format, and its file) stay within 64 MiB; a worker
   reads an image's first 64 KiB (its header) and the rest only if it fits, else leaves it to a later worker or to the
   calling thread, which reads and decodes what it needs as before. So a load takes at most 0.26.1's memory plus 64 MiB
   (and 64 KiB a worker reading a header; except a PNG with zlib data past its image, which stb accepts and which takes
   up to 1.75x more). An image whose header lies past its first 64 KiB (a JPEG with large EXIF, XMP or ICC data before
   its frame, a PNG with large metadata before its pixels) is never decoded ahead: the calling thread reads and decodes
   it, as before. A source the model reads for several slots is decoded once while it fits under that bound; past it
   the image is freed after a use and decoded again for the next, as 0.26.1 decoded each use. The workers are made with
   the first load that has images to decode and joined when the process's last device shuts down; a later device's
   first load makes them again. Texture loads (btbh_gpu_window_texture_load and the others) decode on the calling
   thread, as before: one image a call.
   Also since 0.27.0: an ORM texture whose occlusion and metallic-roughness are the same image (the same glTF image,
   buffer view or resolved path) decodes it once; and on arm64 (Android arm64-v8a, Apple Silicon, iOS) stb_image's
   JPEG decode takes its NEON paths (STBI_NEON), which stb documents as giving its C path's bytes, as SSE2 does on x86.
   The environment variable BTBH_GPU_DECODE_THREADS, read once (at the first model load with material textures), sets
   the workers: unset or empty 2, 0 none (every image read and decoded on the calling thread, as 0.26.1), 1 to 8 that
   many; anything else prints an error line (SDL_Log) and takes 2.
   BTBH_GPU_LOG_LOADS=1, read once (at the first load call; anything but 1 or 2 is off), times every load call's steps
   on its calling thread (btbh_gpu_window_model_load_ex, btbh_gpu_animation_library_load, the texture loads from files
   and from memory; a call inside another counts in the outer one) and prints their sums since the last report on
   stdout, at the first frame's start after a load and at a device's shutdown, as lines that start with
   "BTBH_GPU_LOAD_TIMES": the calls and their wall time; model and image file reads; glTF parse, buffers and
   validation; decodes by format (PNG, JPEG, other) on the calling thread and on the decode workers, with their pixels
   and encoded bytes; CPU conversions; texture creation, upload recording and mips; geometry unpacking and uploads;
   animations' decode; the upload batch's submits inside them; the decode workers' jobs, the calling thread's waits
   for them and the loads' sets' ends ("parallel decode: ... stopping"); the share cache's hits and misses and the
   image sources decoded more than once; and the calls by asset folder. BTBH_GPU_LOG_LOADS=2 adds a line a call.
   Off, a load call reads no clock and counts nothing (a few nanoseconds a call).
   Since 0.40.0 (RFC 0034, for v2's phone runs): every texture made from pixels (btbh_gpu_window_texture_create_rgba8,
   _r8, _rgba8_ex, _rgba8_mipmapped, btbh_gpu_window_texture_array_create_rgba8_ex) and every update with
   BTBH_GPU_TEXTURE_UPDATE_BATCHED (a recycled texture's) is a load call of its own (call=texture, path=-), counted
   with the textures, unless it runs inside another load call (a model's textures count in the model's). An update
   without the flag (a host's streamed texture: a fog of war, a minimap) prints a line that says call=texture_stream at
   BTBH_GPU_LOG_LOADS=2 only, and isn't summed, so a texture streamed every few frames doesn't print the sums after
   each. Each line a call
   (BTBH_GPU_LOG_LOADS=2) ends with, after its earlier fields: texture= (SDL_CreateGPUTexture) and sampler=
   (SDL_CreateGPUSampler), whose sum is create=; staging= (the staging bought and the pixels copied into it) and
   record= (the upload's recording, a batch submit included), whose sum is upload=; update= (the texture updates in
   the call); blocks_opened= (the geometry arena blocks the call opened, btbh_gpu_window_geometry_stats); and allocs=,
   alloc_mib=, alloc_ms= and frees=: the device memory blocks SDL allocated during the call (Vulkan's vkAllocateMemory:
   their count, MiB and time) and the blocks it freed. SDL places a resource in a block it has room in and allocates
   only when none has: a resource of 2 MiB or less in a new block of 16 MiB, a larger one in a block of its size
   rounded up to a multiple of 64 MiB, and a transfer buffer (the staging) in a block of its exact size. Those four
   come from a counter that patches/sdl-vk-pipeline-cache.patch adds to SDL (memory counters version 1; Android's build
   and a desktop build with -DBTBH_SDL_PATCH_PIPELINE_CACHE=ON); without it (an unpatched SDL, Metal, D3D12) they read
   n/a. They count the device's allocations on every thread during the call: on a host that makes GPU resources on one
   thread, what the call allocated. The counters are one device's, the first made while no live device had them: a
   call on another live device's window prints n/a for the four. They are read without SDL's lock (counters that only
   grow, one aligned 64-bit load each on the 64-bit targets the renderer builds for). Since 0.40.0's review, each line
   ends with origin=: renderer for a texture the renderer makes for itself (a font atlas, the scene's fallback textures
   and grey ramp, the SMAA lookup), host for the rest, so a reader of the log doesn't take the renderer's textures for
   the host's.
   Since 0.41.0 (for v2's first frames after its load screen, which allocated where the log couldn't say whose):
   - A font load (btbh_gpu_window_font_load, _ex) is a load call of its own, call=font with the font's path, counted
     with the textures; its atlas counts inside it (until 0.40.0 the atlas's own line said call=texture origin=renderer
     path=-).
   - With memory counters version 2 (the same patch since 0.41.0) allocs=, alloc_mib=, alloc_ms= and frees= count the
     calling thread's own allocations, every device's, so a call isn't charged with another thread's; the line says so
     with alloc_counts=thread (before origin=), and alloc_counts=device with version 1 (the device's, as before).
   - BTBH_GPU_LOG_LOADS=2 names every allocation the renderer makes outside a load call, with the per-thread counters
     (none without them): a line "BTBH_GPU_ALLOC frame= origin= purpose= site= allocs= alloc_mib= alloc_ms= frees=
     freed_mib= binds= bound_mib= defrag_moves= block_mib= type= host_visible= request_mib= request= size_class= what="
     for each SDL call of the core that made or may copy a GPU resource and moved the thread's counters: frame= the
     canvas presents so far; origin= renderer or host (a host's call that isn't a load call: a render target, a custom
     mesh, an instance buffer); purpose= what it is for (staging_pool: the staging pool's growth; staging_reserve:
     btbh_gpu_window_staging_reserve's chunks; staging_own: an upload's own buffer; scene_target, scene_buffer,
     first_draw_buffer: a scene's targets and buffers, the per-frame upload buffers made at its first draw;
     canvas_target, canvas_buffer; cycle: a copy SDL made of a resource a submitted frame still uses, a cycled target
     or buffer (frame_copies: btbh_gpu_window_scene_prewarm_frame_copies'); submit: SDL's cleanup at a submit, its
     defragmentation's moves (what=defrag); texture: a host's texture or render target; geometry_arena, fsr3,
     radiance_cascades, readback, ...); site= the function; binds= the resources bound to memory (a copy with room in
     a block allocates nothing; a fuller heap would); block_mib= and type= the last allocation's block and memory type;
     request_mib=,
     request= (image or buffer) and size_class= (small: 2 MiB or less, in a 16 MiB block; large: a block of its size
     rounded up to 64 MiB; dedicated: a transfer buffer's own) the resource that asked; what= the resource, one token
     (texture,WxHxD,type,format,levels=,usage; buffer,bytes,usage; transfer,bytes,upload; cycle_of=its names). At each
     frame's start the counted device's allocations since the last report that no line counted (SDL's own: uniform
     buffers, descriptor pools; another thread's outside a load call) print as "BTBH_GPU_ALLOC_FRAME frame=
     since_frame= allocs= alloc_mib= alloc_ms= frees= freed_mib= this_thread_allocs= this_thread_alloc_mib=
     last_block_mib= last_request_mib=" when there are any (a frame's start while a watched call or a load call is open
     on another thread, or one opened there while the report read, is skipped: the next report covers it, from
     since_frame=). The lines count the calling thread's allocations on every device (SDL's thread counters don't say
     which device) and the catch-all the counted device's: with a second device in use on a thread that also makes
     the counted device's resources, a line can name the other device's allocations and the catch-all then comes out
     short (never below 0). Below level 2 a watched call reads the level, one atomic (a create twice: before and after
     it), and zeroes its watch where it begins one (a create, a pass that cycles, a submit). */
double btbh_gpu_monotonic_elapsed_seconds(void);
BTBHGPUWindow *btbh_gpu_window_create(
    const BTBHGPUWindowDescriptor *descriptor,
    BTBHGPUWindowReport *report
);
BTBHGPUResult btbh_gpu_window_claim(
    BTBHGPUDevice *device,
    BTBHGPUWindow *window,
    BTBHGPUWindowReport *report
);
BTBHGPUResult btbh_gpu_window_resize(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUWindowReport *report
);
BTBHGPUResult btbh_gpu_window_minimize(
    BTBHGPUWindow *window,
    BTBHGPUWindowReport *report
);
BTBHGPUResult btbh_gpu_window_restore(
    BTBHGPUWindow *window,
    BTBHGPUWindowReport *report
);
/* Switches the window's present mode without recreating the window, e.g. from a Graphics menu's
   V-Sync row (since 0.3.0). present_mode is taken as BTBHGPUWindowDescriptor.present_mode is:
   0 for the default choice (the fastest mode the window supports), else that mode, or VSYNC where
   the window lacks it. The swapchain keeps its composition (SDR, or HDR: btbh_gpu_window_set_hdr).
   report->present_mode says what was taken, from the next frame on. Switching may wait for the GPU
   to finish the frames in flight; a request that resolves to the mode in use changes nothing. Call it between frames:
   while a frame is pending (a scene presented, its canvas not yet) it changes nothing and returns
   BTBH_GPU_INVALID_ARGUMENT. Before the claim it sets the mode the claim asks for. An unknown
   mode returns BTBH_GPU_INVALID_ARGUMENT without touching the report. */
BTBHGPUResult btbh_gpu_window_set_present_mode(
    BTBHGPUWindow *window,
    BTBHGPUPresentMode present_mode,
    BTBHGPUWindowReport *report
);
/* Presents the window's frame: the pending scene composited, or without one the window cleared to the colour.

   A lost swapchain surface (since 0.24.1; this call and btbh_gpu_window_canvas_present alike). Android destroys the
   window's surface when the app goes to the background; with SDL 3.4's Vulkan backend every later swapchain acquire
   can then fail ("vkGetPhysicalDeviceSurfacePresentModesKHR VK_ERROR_SURFACE_LOST_KHR"), which 0.24.0 returned as
   an error. Now an acquire whose SDL error names a lost surface skips the frame instead. Since the SDL 3.4.22 bump so
   does, before SDL is asked, a surface re-make SDL has pending (SDL 3.4.6 and later flag the surface when
   vkAcquireNextImageKHR or vkQueuePresentKHR meets the loss, answer the acquire with no image and the present with
   success, and would make the surface again at their next acquire: on Windows that leaves the old swapchain holding
   the window, on Android in the background it fails), and on Android a present while SDL reports the window minimized
   or hidden (the app is in the background), which doesn't ask SDL for an image. The renderer reads SDL's flag only on
   the SDL versions whose window data it knows (3.4.2 to 3.4.22): with another SDL a present's loss is SDL's own
   re-make again, which on Windows leaves the window dead. The renderer's recovery replaces SDL's re-make in every
   case:
   - the call returns BTBH_GPU_OK, and btbh_gpu_window_frame_skipped says 1 (this call's report also has
     swapchain_skipped 1): the frame's offscreen work (the scene, the canvas's target passes) is submitted, nothing is
     presented, and a read-back requested for the frame fails, as on a minimized window;
   - the next frame's start (its first present, or a scene prewarm before it) releases the window from the GPU device
     and claims it again, which makes a new surface, and gives the new swapchain the window's present mode (chosen
     again for the host's request) and its HDR composition (RFC 0017; SDR with the fallback LOST if the new surface
     doesn't offer it); the frames in flight, the device's setting, carry over. That frame draws as usual, and the
     first one says so with SDL_Log (logcat on Android), once a process, with the frames skipped. A re-make SDL has
     pending at a frame's start is made there, and that frame draws;
   - while the window is hidden, minimized (Android minimizes it in the background, at the pump below) or 0 x 0, the
     frames are skipped, no new surface is tried, and each waits for the GPU to finish the one before; at most one try
     a frame, at its start;
   - a surface still lost after 60 frames in a row that tried (a hidden, minimized or 0 x 0 frame starts the count
     again) fails the next frame, and each one after it, with BTBH_GPU_WINDOW_FAILURE and SDL's error, until an
     acquire succeeds;
   - meanwhile btbh_gpu_window_set_present_mode and btbh_gpu_window_set_hdr are taken for the new swapchain, which the
     reports show from the frame that makes it.
   The host must pump events (SDL_PollEvent or btbh_gpu_window_poll_events) between a skipped frame and its next
   present. On Android SDL marks the window minimized only when events are pumped, while Android drops the window's
   ANativeWindow as soon as the surface goes; a present before that pump would make the new surface from a window that
   is gone, which SDL 3.4.2 handed to the driver as NULL, and the process died; SDL 3.4.14 and later (0a7820f; the
   renderer pins 3.4.22) almost always fail that claim instead (SDL checks the window without its lock and reads it
   again for the driver: a race nanoseconds wide), and the renderer tries again at the next frame, counting it toward
   the bound. The renderer doesn't pump events inside a present. The pump makes such a try unlikely, not impossible:
   the surface can still go between the pump and that frame's try. A host that pumps once a frame sees one skipped
   frame in the background (SDL 3.4.22's pump returns once after the pause) and none or one when the app comes back;
   one that stops drawing on SDL_EVENT_WILL_ENTER_BACKGROUND until SDL_EVENT_DID_ENTER_FOREGROUND sees none or one
   when it comes back. SDL's own failed surface re-make ("Failed to recreate Vulkan surface!") can't happen through
   the renderer's acquires on SDL 3.4.2 to 3.4.22 any more; if it did, SDL keeps the destroyed surface, and neither a
   release nor SDL's next acquire is safe: that present fails, and so does every present of the window after it,
   without asking SDL (the setters keep their requests); the window can't present again, and its destroy still
   releases it from SDL, which destroys that surface again. A host that stops drawing in the background avoids it.
   Call the presents, and btbh_gpu_window_hdr_state, on one thread: a recovery releases SDL's window data. Other
   acquire failures fail the frame as before. */
BTBHGPUResult btbh_gpu_window_present_clear(
    BTBHGPUWindow *window,
    uint8_t red,
    uint8_t green,
    uint8_t blue,
    uint8_t alpha,
    BTBHGPUWindowReport *report
);
/* Since 0.24.1 (BTBH_GPU_WINDOW_HAS_SWAPCHAIN_SKIPPED): 1 when the window's last present,
   btbh_gpu_window_canvas_present or btbh_gpu_window_present_clear, returned BTBH_GPU_OK but skipped its frame because
   the window's swapchain surface is lost (see btbh_gpu_window_present_clear), the window minimized or hidden or not
   (on Android, since the SDL 3.4.22 bump, every present of a minimized or hidden window: the app is in the
   background): nothing was presented. 0 otherwise: a frame presented, a present that failed, the frame of a
   minimized or hidden window whose surface isn't lost (off Android; it presents nothing either, as before), no
   present yet, or a NULL window. The canvas's way to know (BTBHGPUCanvasReport keeps 0.24.0's layout);
   present_clear's report also says it. */
uint8_t btbh_gpu_window_frame_skipped(const BTBHGPUWindow *window);
BTBHGPUResult btbh_gpu_window_poll_events(
    BTBHGPUWindow *window,
    BTBHGPUPlatformSnapshot *snapshot
);

/* HDR output (RFC 0017, since 0.17.0, asked for by Be The Bullet Hell v2). A window is SDR until the host turns HDR on
   with btbh_gpu_window_set_hdr; its SDR frames are as before, byte for byte. In HDR:
   - the scene is tone mapped and graded exactly as in SDR, then highlights above the tone map's knee are lifted toward
     the peak, keeping their SDR hue (since 0.21.0 the host sets the knee, the shoulder and how much of the scene's own
     colour a highlight takes: BTBHGPUWindowHDRSettings' highlight controls);
   - the SDR range of the picture and the canvas (the UI) show at paper white;
   - the swapchain is HDR10 (BT.2020, PQ) or extended linear (scRGB; EDR on Apple). The renderer picks: HDR10 first,
     extended linear first on Apple.
   - The window's frame is drawn in RGBA16_FLOAT (its frame format) and an encode pass writes the swapchain image.
     Render targets and render_to_target stay in the SDR target format.
   SDL 3.4 (3.4.22 too) sends no HDR metadata (metadata_set stays 0), and does not update a window's HDR properties
   when it moves to another display (SDL issue #16068): os_hdr_enabled, sdr_white_level and hdr_headroom may be the
   old display's until SDL 3.6; `available` follows the swapchain's colour spaces there. */
typedef enum BTBHGPUHDRMode {
    BTBH_GPU_HDR_MODE_OFF = 0,    /* SDR, as before (the zero value) */
    /* HDR while BTBHGPUWindowHDRState.available is 1, SDR otherwise, following the OS and the display: a change is
       taken at the next frame's start (the first present with no frame pending), which then waits for the GPU once.
       Besides SDL's events, the frame start asks SDL again once a second (every frame while a change is pending), for
       lists that change with no event (Wine); that re-check doesn't undo a fallback, an event does. */
    BTBH_GPU_HDR_MODE_AUTO = 1,
    /* HDR whenever the swapchain offers an HDR composition, whatever the OS reports (for tests). */
    BTBH_GPU_HDR_MODE_FORCE = 2
} BTBHGPUHDRMode;

/* Why a mode that asks for HDR is not in HDR now (BTBHGPUWindowHDRState.fallback). */
typedef enum BTBHGPUHDRFallback {
    BTBH_GPU_HDR_FALLBACK_NONE = 0,           /* HDR is active, or the mode is OFF */
    BTBH_GPU_HDR_FALLBACK_UNSUPPORTED = 1,    /* the swapchain offers no HDR composition (or not the one named) */
    BTBH_GPU_HDR_FALLBACK_OS_SDR = 2,         /* AUTO: offered, but the OS reports the display SDR */
    /* SDL refused or failed the switch, or the HDR encode pass can't be made (message "The HDR encode is
       unavailable ..."); the window went back to SDR until the next set_hdr switch. */
    BTBH_GPU_HDR_FALLBACK_SWITCH_FAILED = 3,
    /* The swapchain lost its HDR composition (the display or the OS changed), or 3 swapchain acquires in a row failed
       in HDR; the window went back to SDR (logged). */
    BTBH_GPU_HDR_FALLBACK_LOST = 4,
    BTBH_GPU_HDR_FALLBACK_PENDING = 5         /* AUTO: waiting for the next frame's start to switch */
} BTBHGPUHDRFallback;

/* 32 bytes on 64-bit: mode 0, composition 1, flags 2, paper_white_nits 4, peak_nits 8, highlight_knee 12,
   highlight_shoulder 16, highlight_saturation 20, reserved 24.
   Match SDR: peak_nits equal to paper_white_nits gives P = 1 exactly (the peak over paper white). The highlight gain is
   then 1 everywhere and, with highlight_saturation 0, HDR shows the SDR picture as an SDR display at paper white would
   (the SDR frame's values, without its 8-bit dither). No other setting is needed. (With highlight_saturation above 0
   highlights still take the scene's colour at P = 1, under paper white.) */
typedef struct BTBHGPUWindowHDRSettings {
    uint8_t mode;               /* BTBHGPUHDRMode */
    /* 0: the renderer's pick (HDR10, then extended linear; extended linear first on Apple). Else
       BTBH_GPU_SWAPCHAIN_HDR10_ST2084 or BTBH_GPU_SWAPCHAIN_HDR_EXTENDED_LINEAR. */
    uint8_t composition;
    uint16_t flags;             /* 0 */
    /* The UI's and the SDR picture's white. 0: BTBH_GPU_HDR_DEFAULT_PAPER_WHITE_NITS. Clamped to 80..1000. */
    float paper_white_nits;
    /* The brightest highlight. 0, the automatic peak (since 0.21.0): the display's reported peak
       (BTBHGPUWindowHDRState.display_peak_nits) when it is above paper white, at most BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS;
       but under Wine/Proton a reported BTBH_GPU_HDR_GAMESCOPE_FALLBACK_PEAK_NITS (within 2 nits) is gamescope's fallback
       for a display whose EDID gives no peak (the TV is told 799), and gives BTBH_GPU_HDR_WINE_FALLBACK_PEAK_NITS;
       on Apple, where SDL reports the EDR headroom and no peak in nits, the headroom times paper white, at most
       BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS (BTBH_GPU_HDR_PEAK_EDR); with no peak reported above paper white,
       BTBH_GPU_HDR_DEFAULT_PEAK_NITS. BTBHGPUWindowHDRState.peak_source says which. (Before 0.21.0 the reported peak
       was taken uncapped, and Apple took 1000.) Clamped to paper_white_nits..10000. */
    float peak_nits;
    /* The highlight controls (since 0.21.0, RFC 0017 phase 2, BTBH_GPU_HAS_HDR_HIGHLIGHT_CONTROLS; 0.17.0 to 0.20.x
       refuse them unless 0). They are in heat units: the scene's exposed largest channel (exposure times the largest of
       red, green and blue, before the tone map: BTBHGPUScenePost.bloom_threshold's units). Like the nits, a change takes
       effect from the next frame, with no switch and no wait. Each is refused when not finite or below 0.
       - highlight_knee: where highlights start to rise above the SDR picture. 0: the tone mapper's own knee (0.80 for
         PBR Neutral, 0.476 for ACES, from the white point for Reinhard). Clamped to 0.05..1000.
       - highlight_shoulder: tau, the heat past the knee where the lift reaches half its way to the peak. 0:
         BTBH_GPU_HDR_DEFAULT_SHOULDER_SCALE times the knee in use (since 0.21.0; 4 before). Clamped to 0.05..10000.
       - highlight_saturation: 0 keeps the SDR picture's colour in highlights (its shoulder's desaturation: a lifted
         highlight is a brighter, paler SDR colour, as before 0.21.0); 1 moves a highlight's colour toward the scene's
         own hue and saturation as it rises (the weight is 0 at the knee and grows with the lift), keeping its
         brightness; between, a share of that. A colour that would pass the peak gives up saturation to fit under it,
         so the hottest cores still go white. Above 1 is taken as 1.
       The debug switches BTBH_GPU_HDR_KNEE, BTBH_GPU_HDR_SHOULDER and BTBH_GPU_HDR_HSAT win over the knee, shoulder
       and saturation (BTBH_GPU_HDR_OVERRIDE_TONE). The state reports the values in use. */
    float highlight_knee;
    float highlight_shoulder;
    float highlight_saturation;
    uint32_t reserved[2];       /* 0 */
} BTBHGPUWindowHDRSettings;

#define BTBH_GPU_HDR_DEFAULT_PAPER_WHITE_NITS 203.0f
#define BTBH_GPU_HDR_DEFAULT_PEAK_NITS 1000.0f
/* The automatic peak (peak_nits 0, since 0.21.0): the reported peak, at most this; under Wine a reported 1499 (within
   2 nits), gamescope's EDID fallback, gives BTBH_GPU_HDR_WINE_FALLBACK_PEAK_NITS. */
#define BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS 1000.0f
#define BTBH_GPU_HDR_GAMESCOPE_FALLBACK_PEAK_NITS 1499.0f
#define BTBH_GPU_HDR_WINE_FALLBACK_PEAK_NITS 800.0f
/* The default shoulder over the knee (highlight_shoulder 0, since 0.21.0; it was 4). */
#define BTBH_GPU_HDR_DEFAULT_SHOULDER_SCALE 8.0f

/* Where BTBHGPUWindowHDRState.peak_nits comes from (BTBHGPUWindowHDRState.peak_source, since 0.21.0). */
typedef enum BTBHGPUHDRPeakSource {
    BTBH_GPU_HDR_PEAK_SETTING = 0,        /* the settings' peak_nits, or BTBH_GPU_HDR_NITS */
    /* peak_nits 0: the display's reported peak (display_peak_nits), at most BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS. */
    BTBH_GPU_HDR_PEAK_REPORTED = 1,
    /* peak_nits 0, and no peak reported above paper white: BTBH_GPU_HDR_DEFAULT_PEAK_NITS. */
    BTBH_GPU_HDR_PEAK_DEFAULT = 2,
    /* peak_nits 0, under Wine/Proton, and the reported peak is gamescope's EDID fallback (1499: the display's EDID
       gives none, and the TV is told 799): BTBH_GPU_HDR_WINE_FALLBACK_PEAK_NITS. Show it as "not reported". */
    BTBH_GPU_HDR_PEAK_WINE_FALLBACK = 3,
    /* peak_nits 0, on Apple (relative_luminance 1), where SDL reports the display's EDR headroom (hdr_headroom: how far
       above the system's SDR white it goes) and no peak in nits (display_peak_nits stays 0): headroom times paper white
       (paper white is the system's SDR white there), at most BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS. Since 0.21.0's Mac check.
       P is what it was before, when the default 1000 was capped at the headroom; now peak_nits says what is used.
       macOS moves the headroom with the display's brightness, and the peak follows: the renderer reads SDL's value
       whenever it asks SDL again (a set_hdr that switches, btbh_gpu_window_hdr_state, an SDL HDR or display event, and
       AUTO's frame-start re-check once a second), and a change takes effect like a nits change, from the next frame.
       SDL 3.4 refreshes that value on macOS's screen-parameter notifications (and reports the current headroom when it
       is above 1, else the potential one). */
    BTBH_GPU_HDR_PEAK_EDR = 4
} BTBHGPUHDRPeakSource;

/* What made the state's latest change, its serial (BTBHGPUWindowHDRState.change_cause, since 0.19.1). */
typedef enum BTBHGPUHDRChangeCause {
    BTBH_GPU_HDR_CAUSE_CLAIM = 0,      /* the claim: nothing has changed since */
    /* btbh_gpu_window_set_hdr: a mode, composition or nits change the host made (a switch it asked for that fell back
       to SDR included: fallback and message say why). */
    BTBH_GPU_HDR_CAUSE_HOST = 1,
    /* An SDL event: the OS's HDR state changed, or the window moved to another display. Set at the
       btbh_gpu_window_poll_events that saw the event (with a new serial and hdr_changed), and kept by what the next
       frame's start makes of it (an AUTO switch, or what SDL then reports). A set_hdr between that poll and the frame
       start makes the state HOST. The frame start then takes SYSTEM again, with another serial, only if the event
       changed what SDL reports and the set_hdr didn't ask SDL: a set_hdr that changes the mode or composition asks it
       (the state stays HOST, its serial set_hdr's), one of nits alone doesn't. */
    BTBH_GPU_HDR_CAUSE_SYSTEM = 2,
    /* The renderer fell back to SDR on its own: the swapchain lost its HDR composition, swapchain acquires kept failing
       (fallback LOST), or the HDR encode couldn't be made (SWITCH_FAILED, "The HDR encode is unavailable ..."). */
    BTBH_GPU_HDR_CAUSE_FALLBACK = 3,
    /* The renderer's own re-check found what SDL reports changed with no event: AUTO's frame-start re-check (once a
       second, every frame while a change is pending), with the switch it makes, or btbh_gpu_window_hdr_state. */
    BTBH_GPU_HDR_CAUSE_RECHECK = 4
} BTBHGPUHDRChangeCause;

/* BTBHGPUWindowHDRState.overrides (since 0.19.1): the debug switches that override what the host asks for. */
enum {
    /* BTBH_GPU_HDR sets the mode and composition: the host's (set_hdr's) are kept but don't take effect, and the
       state's mode is the switch's. */
    BTBH_GPU_HDR_OVERRIDE_MODE = 1u << 0,
    /* BTBH_GPU_HDR_NITS sets paper white and peak: the host's nits don't take effect. */
    BTBH_GPU_HDR_OVERRIDE_NITS = 1u << 1,
    /* BTBH_GPU_HDR_SIMULATE runs the HDR path with the real swapchain left SDR: the screen shows SDR. */
    BTBH_GPU_HDR_OVERRIDE_SIMULATE = 1u << 2,
    /* Since 0.21.0: BTBH_GPU_HDR_KNEE, BTBH_GPU_HDR_SHOULDER or BTBH_GPU_HDR_HSAT sets the highlight knee, shoulder or
       saturation: the host's highlight_knee, highlight_shoulder or highlight_saturation (whichever a switch sets)
       doesn't take effect. */
    BTBH_GPU_HDR_OVERRIDE_TONE = 1u << 3
};

/* What the window can do and is doing. 224 bytes on 64-bit: serial 0, composition 4, swapchain_format 8,
   frame_format 12, target_format 16, mode 20, active 21, available 22, os_hdr_enabled 23, supported 24, under_wine 28,
   relative_luminance 29, metadata_set 30, fallback 31, sdr_white_level 32, hdr_headroom 36, display_sdr_white_nits 40,
   display_peak_nits 44, paper_white_nits 48, peak_nits 52, highlight_ratio 56, switch_count 60,
   last_switch_milliseconds 64, display_id 72, change_cause 76, overrides 77, peak_source 78, change_reserved 79,
   highlight_knee 80, highlight_shoulder 84, highlight_saturation 88, reserved 92, message 96. */
typedef struct BTBHGPUWindowHDRState {
    /* From 1; changes whenever anything below changes, when seen. One exception (since 0.21.0): highlight_knee and
       highlight_shoulder, when they follow the scene's tone mapper, change with it without a new serial. */
    uint32_t serial;
    BTBHGPUSwapchainComposition composition;   /* in use: SDR, or one of the HDR compositions */
    BTBHGPUTextureFormat swapchain_format;     /* the swapchain image's (RGB10A2_UNORM or RGBA16_FLOAT in HDR) */
    /* What the window's scene ends in, the canvas's screen passes draw in, and captures are: the swapchain's in SDR,
       RGBA16_FLOAT in HDR. */
    BTBHGPUTextureFormat frame_format;
    /* Render targets' (btbh_gpu_window_render_target_create) and what render_to_target writes: the SDR swapchain's, in
       SDR and HDR alike. */
    BTBHGPUTextureFormat target_format;
    uint8_t mode;                              /* the settings' BTBHGPUHDRMode */
    uint8_t active;                            /* 1: the window's frames are HDR */
    /* 1: HDR can be shown here. An HDR composition is offered (the one named, if the settings name one) and: on
       Windows, Wayland and X11 the OS reports HDR on; under Wine/Proton nothing more (gamescope offers HDR only while
       its output is HDR, and SDL's flag there depends on DXVK_HDR); on Apple the headroom is above 1. */
    uint8_t available;
    uint8_t os_hdr_enabled;                    /* SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN */
    /* SDL_WindowSupportsGPUSwapchainComposition for SDL's SDR, SDR_LINEAR, HDR_EXTENDED_LINEAR and HDR10_ST2084, in
       that order. */
    uint8_t supported[4];
    uint8_t under_wine;                        /* 1: running under Wine/Proton */
    uint8_t relative_luminance;                /* 1 on Apple: paper white is the system's SDR white, nits are ratios */
    uint8_t metadata_set;                      /* 1: HDR metadata reached the swapchain. 0 with SDL 3.4 (no call) */
    uint8_t fallback;                          /* BTBHGPUHDRFallback */
    float sdr_white_level;                     /* SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT (1.0 = 80 nits) */
    float hdr_headroom;                        /* SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT */
    float display_sdr_white_nits;              /* sdr_white_level * 80; 0 on Apple */
    /* hdr_headroom * display_sdr_white_nits; 0 when the headroom is 1 (SDR, or not reported: Wine without DXVK_HDR), and
       on Apple, where the nits are ratios (relative_luminance): there hdr_headroom says how far above paper white the
       display goes, and the automatic peak comes from it (BTBH_GPU_HDR_PEAK_EDR). */
    float display_peak_nits;
    float paper_white_nits;                    /* in use (the settings', resolved and clamped) */
    float peak_nits;                           /* in use */
    float highlight_ratio;                     /* the tone map's peak over paper white; 1 in SDR */
    uint32_t switch_count;                     /* composition switches since the claim */
    double last_switch_milliseconds;           /* the last switch's CPU time (SDL waits for the GPU in it) */
    uint32_t display_id;                       /* SDL_GetDisplayForWindow */
    /* Since 0.19.1, in what was the first reserved word (the state keeps its 224 bytes): what made the latest change
       (BTBHGPUHDRChangeCause). Read it when BTBHGPUPlatformSnapshot.hdr_changed is 1 to tell the host's own set_hdr
       from an SDL event, the renderer's fallback or its re-check; or compare serial with the one set_hdr returned. */
    uint8_t change_cause;
    /* Since 0.19.1: BTBH_GPU_HDR_OVERRIDE_* bits, the debug switches in force (read at the claim); 0 without any. With
       BTBH_GPU_HDR_OVERRIDE_MODE an HDR option does nothing: show it as overridden. */
    uint8_t overrides;
    /* Since 0.21.0, in what was change_reserved[0]: where peak_nits comes from (BTBHGPUHDRPeakSource). */
    uint8_t peak_source;
    uint8_t change_reserved[1];
    /* Since 0.21.0 (BTBH_GPU_HAS_HDR_HIGHLIGHT_CONTROLS), in what were the first three reserved words: the highlight
       knee and shoulder (tau) in use, in heat units, and the highlight saturation in use (the settings', resolved and
       clamped, or the debug switches'). Like the nits they are the next frame's. A knee from the tone mapper (the
       settings' highlight_knee 0, or BTBH_GPU_HDR_KNEE) is the one for the tone mapper of the window's latest scene
       present (taken when that present returns); before any, it is 0, and so is a default shoulder (8 times that
       knee). These follow the scene's tone mapper without a new serial; anything else in them changes only through
       set_hdr. */
    float highlight_knee;
    float highlight_shoulder;
    float highlight_saturation;
    uint32_t reserved[1];
    char message[128];                         /* the last refusal or fallback, in words; empty otherwise */
} BTBHGPUWindowHDRState;

/* Fills `state`, asking SDL again (the window's HDR properties and the compositions it offers). Call it on the thread
   that made the window, at any time, between frames or not; it never touches the GPU device's state. Since 0.24.1 that
   must also be the thread that presents: a present may make a lost surface again, which releases the SDL window data
   this call reads (see btbh_gpu_window_present_clear); while the surface is lost it keeps the compositions SDL listed
   before. When what it reports changed since the last state (SDL changed a list with no event, say), it takes a new
   serial (and the HDR line, with BTBH_GPU_HDR_LOG=1); the switch, if AUTO needs one, is the next frame's. Returns
   BTBH_GPU_INVALID_ARGUMENT for NULL or a window not claimed. */
BTBHGPUResult btbh_gpu_window_hdr_state(
    BTBHGPUWindow *window,
    BTBHGPUWindowHDRState *state
);
/* Takes HDR settings, and fills `state` with the result.
   - A mode or composition change switches the swapchain now. That waits for the GPU once, and makes the frame texture,
     the encode and fold passes and the canvas's screen pipelines (once a present has given the renderer its shader
     paths), so that the next frame makes little: call btbh_gpu_window_scene_prewarm after it for the scene's HDR post
     pipelines and its targets at the render size (while HDR is on, that prewarm makes the passes above too).
   - A change of nits, or (since 0.21.0) of the highlight controls, only takes effect from the next frame, with no
     wait: a calibration screen can call it every frame. A frame pending keeps the numbers it started with (its gain,
     its encode and its fold agree). It takes a new serial but doesn't raise BTBHGPUPlatformSnapshot.hdr_changed.
   - Returns BTBH_GPU_OK when the settings are taken, even when HDR could not become active: state->active is then 0,
     state->fallback and state->message say why, and the window is SDR and works.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, nothing taken, `state` filled with the current state where it can be:
     NULL window, settings or state; a window not claimed; a mode above 2; a composition not 0, 2 or 3; non-zero flags
     or reserved words; nits or (since 0.21.0) highlight controls that aren't finite or are below 0; a mode or
     composition change while a frame is pending (a scene presented, its canvas not yet), with message "A frame is
     pending: switch HDR between frames".
   The debug switch BTBH_GPU_HDR (off, auto, force, hdr10, scrgb) overrides the mode and composition the host asks for;
   BTBH_GPU_HDR_NITS=<paper>,<peak> the nits; BTBH_GPU_HDR_KNEE=<k> (the tone mapper's curve output where highlights
   start, 0 < k < 1) and BTBH_GPU_HDR_SHOULDER=<s> (tau as s times the knee) the knee and shoulder;
   BTBH_GPU_HDR_HSAT=<s> (0..1) the highlight saturation (since 0.21.0). */
BTBHGPUResult btbh_gpu_window_set_hdr(
    BTBHGPUWindow *window,
    const BTBHGPUWindowHDRSettings *settings,
    BTBHGPUWindowHDRState *state
);
/* Writes the window's HDR line into `buffer`, NUL-terminated and truncated to capacity - 1, and returns the characters
   written (0 for NULL arguments). For the host's own log. With BTBH_GPU_HDR_LOG=1 the renderer prints the same line
   through SDL_Log at the claim and at every change; it prints a fall back to SDR the host didn't ask for (event lost or
   encode) always. One line of key=value fields: event, serial, cause and overrides (since 0.19.1: the state's
   change_cause as claim, host, system, fallback or recheck; overrides as none, or mode, nits, simulate, tone joined by
   commas), gpu, wine, simulate, display, os_hdr, sdr_white, headroom, peak_reported, supported, available, mode,
   composition, swapchain, colorspace, frame, target, paper, peak, peak_source (since 0.21.0: setting, reported,
   default, wine_fallback or edr), P, knee, tau and hsat (since 0.21.0: the state's highlight_knee, highlight_shoulder and
   highlight_saturation; knee and tau read auto until the window's first scene present gives a tone mapper), metadata,
   fallback (with reason="..." when not none), switch_ms. BTBH_GPU_HDR_DESCRIBE_CAPACITY holds the longest line (1024
   since 0.21.0: with the new fields the Steam Machine's line passes 512 characters; it was 512, which now cuts the
   tail). */
#define BTBH_GPU_HDR_DESCRIBE_CAPACITY 1024u
uint32_t btbh_gpu_window_hdr_describe(
    BTBHGPUWindow *window,
    char *buffer,
    uint32_t capacity
);
/* Defined when the HDR declarations above exist (since 0.17.0). */
#define BTBH_GPU_HAS_HDR_OUTPUT 1
/* Defined when BTBHGPUWindowHDRState has change_cause (BTBHGPUHDRChangeCause) and overrides (since 0.19.1). */
#define BTBH_GPU_HAS_HDR_CHANGE_CAUSE 1
/* Defined when BTBHGPUWindowHDRSettings has highlight_knee, highlight_shoulder and highlight_saturation,
   BTBHGPUWindowHDRState reports them and peak_source, and peak_nits 0 is the automatic peak with its caps (since
   0.21.0, RFC 0017 phase 2). */
#define BTBH_GPU_HAS_HDR_HIGHLIGHT_CONTROLS 1
/* The single-pad view: the snapshot of the roster's lowest occupied slot (see
 * BTBH_GPU_GAMEPAD_CAPACITY), all zeros without a pad. It falls over to the next pad when that one
 * leaves; btbh_gpu_window_gamepad_snapshot_at holds one pad per player. */
BTBHGPUResult btbh_gpu_window_gamepad_snapshot(
    const BTBHGPUWindow *window,
    BTBHGPUGamepadSnapshot *snapshot
);
/* Rumbles the lowest occupied slot's pad (the one btbh_gpu_window_gamepad_snapshot reads): its low-
 * and high-frequency motors (0..65535) for duration_ms; a later call replaces the effect and zero
 * stops it. Without a pad, or on one without motors, it does nothing and still succeeds. */
BTBHGPUResult btbh_gpu_window_gamepad_rumble(
    BTBHGPUWindow *window,
    uint16_t low_frequency,
    uint16_t high_frequency,
    uint32_t duration_ms
);
/* The number of roster slots up to the highest occupied one, 0 to BTBH_GPU_GAMEPAD_CAPACITY (0
 * without a pad, or for a NULL window). Since 0.15.0; it changes only in
 * btbh_gpu_window_poll_events (and when the window is made). */
uint32_t btbh_gpu_window_gamepad_count(const BTBHGPUWindow *window);
/* Slot index's snapshot as of the last btbh_gpu_window_poll_events, as
 * btbh_gpu_window_gamepad_snapshot gives the lowest slot's. An empty slot reads as all zeros
 * (instance_id 0) and returns BTBH_GPU_OK. An index at or past BTBH_GPU_GAMEPAD_CAPACITY, a NULL
 * window or a NULL out returns BTBH_GPU_INVALID_ARGUMENT, with out (when not NULL) zeroed. Since
 * 0.15.0. */
BTBHGPUResult btbh_gpu_window_gamepad_snapshot_at(
    const BTBHGPUWindow *window,
    uint32_t index,
    BTBHGPUGamepadSnapshot *out
);
/* Slot index's pad: its identity (name, serial, GUID, vendor and product), kind, connection and
 * battery, read from SDL at the call. An empty slot reads as all zeros and returns BTBH_GPU_OK; the
 * arguments are checked as btbh_gpu_window_gamepad_snapshot_at's. Since 0.15.0. */
BTBHGPUResult btbh_gpu_window_gamepad_info_at(
    const BTBHGPUWindow *window,
    uint32_t index,
    BTBHGPUGamepadInfo *out
);
/* Rumbles slot index's pad as btbh_gpu_window_gamepad_rumble does the lowest one's. An empty slot,
 * or a pad without motors, does nothing and returns BTBH_GPU_OK; an index at or past
 * BTBH_GPU_GAMEPAD_CAPACITY or a NULL window returns BTBH_GPU_INVALID_ARGUMENT. Since 0.15.0. */
BTBHGPUResult btbh_gpu_window_gamepad_rumble_at(
    BTBHGPUWindow *window,
    uint32_t index,
    uint16_t low_frequency,
    uint16_t high_frequency,
    uint32_t duration_ms
);
BTBHGPUResult btbh_gpu_window_begin_frame(
    BTBHGPUWindow *window,
    BTBHGPUWindowReport *report,
    BTBHGPUPlatformSnapshot *snapshot
);
void btbh_gpu_window_set_frame_telemetry_enabled(
    BTBHGPUWindow *window,
    uint8_t enabled
);
uint32_t btbh_gpu_window_poll_frame_telemetry(
    BTBHGPUWindow *window,
    BTBHGPUFrameTelemetrySample *samples,
    uint32_t capacity
);
uint32_t btbh_gpu_window_finish_frame_telemetry(
    BTBHGPUWindow *window,
    BTBHGPUFrameTelemetrySample *samples,
    uint32_t capacity
);
BTBHGPUResult btbh_gpu_window_set_mouse_position(
    BTBHGPUWindow *window,
    float x,
    float y
);
BTBHGPUResult btbh_gpu_window_set_cursor_visible(
    BTBHGPUWindow *window,
    uint8_t visible
);
BTBHGPUResult btbh_gpu_window_set_clipboard_text(
    BTBHGPUWindow *window,
    const char *text
);
BTBHGPUResult btbh_gpu_window_show_file_dialog(
    BTBHGPUWindow *window,
    const BTBHGPUFileDialogDescriptor *descriptor,
    BTBHGPUFileDialogCallback callback,
    void *userdata,
    BTBHGPUFileDialogReport *report
);
uint8_t btbh_gpu_window_key_down(
    BTBHGPUWindow *window,
    uint16_t project_key
);
uint8_t btbh_gpu_window_key_pressed(
    BTBHGPUWindow *window,
    uint16_t project_key
);
uint8_t btbh_gpu_window_mouse_button_down(
    BTBHGPUWindow *window,
    uint8_t project_button
);
uint8_t btbh_gpu_window_mouse_button_pressed(
    BTBHGPUWindow *window,
    uint8_t project_button
);
uint8_t btbh_gpu_window_mouse_button_released(
    BTBHGPUWindow *window,
    uint8_t project_button
);
BTBHGPUTexture *btbh_gpu_window_texture_load(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_window_texture_load_ex(
    BTBHGPUWindow *window,
    const char *path,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
);
BTBHGPUTexture *btbh_gpu_window_render_target_create(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureReport *report
);
/* btbh_gpu_window_render_target_create with flags (since 0.17.0, RFC 0017). A render target is made in the window's
   target format: the SDR swapchain's, in SDR and HDR alike. BTBH_GPU_RENDER_TARGET_FRAME_FORMAT makes it in the
   window's frame format at the call instead (RGBA16_FLOAT while HDR is on, else the target format), for a copy of the
   scene that keeps its highlights (btbh_gpu_window_copy_pending_scene_texture: a pause backdrop). flags 0 is
   btbh_gpu_window_render_target_create. Other bits are refused (NULL, report->result BTBH_GPU_INVALID_ARGUMENT). */
enum {
    BTBH_GPU_RENDER_TARGET_FRAME_FORMAT = 1u << 0
};
BTBHGPUTexture *btbh_gpu_window_render_target_create_ex(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureFilter filter,
    uint32_t flags,
    BTBHGPUTextureReport *report
);
void btbh_gpu_texture_destroy(BTBHGPUTexture *texture);

/* A texture's description (btbh_gpu_texture_info, since 0.19.1, asked for by Be The Bullet Hell v2: which format its
   pause backdrop got). 32 bytes, no pointer: width 0, height 4, layer_count 8, mip_count 12, format 16, flags 20,
   reserved 24. */
typedef struct BTBHGPUTextureInfo {
    uint32_t width;
    uint32_t height;
    uint32_t layer_count;           /* 0: a 2D texture; else a 2D array texture of this many layers */
    uint32_t mip_count;
    /* RGBA8_UNORM, RGBA8_SRGB, BGRA8_UNORM, BGRA8_SRGB, RGB10A2_UNORM or RGBA16_FLOAT; INVALID for a format outside
       BTBHGPUTextureFormat (a heightfield's 32-bit float, a font atlas's one channel). A render target is in the
       window's target format, or with BTBH_GPU_RENDER_TARGET_FRAME_FORMAT in its frame format at the call
       (RGBA16_FLOAT while HDR was on): this says which it got. */
    BTBHGPUTextureFormat format;
    uint32_t flags;                 /* BTBH_GPU_TEXTURE_INFO_* bits */
    uint32_t reserved[2];           /* 0 */
} BTBHGPUTextureInfo;

/* BTBHGPUTextureInfo.flags (since 0.19.1). */
enum {
    /* A colour target: a render target (btbh_gpu_window_render_target_create, _ex) or a capture
       (btbh_gpu_window_capture_pending_scene_texture), which scenes, copies and the canvas can draw into. */
    BTBH_GPU_TEXTURE_INFO_RENDER_TARGET = 1u << 0,
    /* A heightfield (btbh_gpu_window_heightfield_create). */
    BTBH_GPU_TEXTURE_INFO_HEIGHTFIELD = 1u << 1
};

/* Fills `info` with what the texture is: its size, layers, mips, format and kind. It reads the renderer's own record
   and touches no GPU state: any thread, at any time while the texture lives. NULL texture or info:
   BTBH_GPU_INVALID_ARGUMENT, with info (when not NULL) zeroed. */
BTBHGPUResult btbh_gpu_texture_info(
    const BTBHGPUTexture *texture,
    BTBHGPUTextureInfo *info
);
/* Defined when btbh_gpu_texture_info and BTBHGPUTextureInfo exist (since 0.19.1). */
#define BTBH_GPU_HAS_TEXTURE_INFO 1
BTBHGPUFont *btbh_gpu_window_font_load(
    BTBHGPUWindow *window,
    const char *path,
    uint32_t base_size,
    const uint32_t *glyphs,
    uint32_t glyph_count,
    BTBHGPUFontReport *report
);
BTBHGPUResult btbh_gpu_font_glyph(
    const BTBHGPUFont *font,
    uint32_t codepoint,
    BTBHGPUFontGlyph *glyph
);
BTBHGPUTexture *btbh_gpu_font_atlas(BTBHGPUFont *font);
void btbh_gpu_font_destroy(BTBHGPUFont *font);
/* A font baked for readable small text (BTBHGPUFontDesc): oversampled and prefiltered with
   stb_truetype's packer, its atlas always sampled linearly. The glyphs from btbh_gpu_font_glyph have
   fractional offsets and advances (whole-pixel advances with snap_advances), and UVs that undo the
   oversampling: draw each glyph's quad at (pen + offset_x, baseline + offset_y), width x height
   output pixels, with no scaling. For sharp text put the baseline and each run's start on whole
   pixels, and each glyph's pen position on the 1/oversample_x pixel grid (whole pixels without
   oversampling); add btbh_gpu_font_kerning between glyphs. The canvas shader is the same.
   Codepoints the font lacks get a glyph with nothing in it (no advance), as with
   btbh_gpu_window_font_load. An invalid desc or argument returns NULL with the report's result
   BTBH_GPU_INVALID_ARGUMENT and the reason; report must not be NULL. report->base_size is
   pixel_size rounded to whole pixels; its ascent, descent and line_gap are
   btbh_gpu_font_metrics'. The atlas is RGBA8 (white, coverage in alpha), or R8 coverage with
   BTBH_GPU_FONT_FLAG_R8_ATLAS; report->atlas_width and atlas_height are its size either way. */
BTBHGPUFont *btbh_gpu_window_font_load_ex(
    BTBHGPUWindow *window,
    const char *path,
    const BTBHGPUFontDesc *desc,
    const uint32_t *glyphs,
    uint32_t glyph_count,
    BTBHGPUFontReport *report
);
/* Vertical metrics in pixels at the font's size. For a font from btbh_gpu_window_font_load the
   ascent, descent and line gap are what its report said (the ascent rounded down, a line gap of 2);
   x_height and cap_height are unrounded either way. With BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT (or _DOWN)
   they are at the vertical scale the glyphs were rasterised with: x_height a whole number, the rest
   scaled to match (see the flag); pixel_size is still the size asked for. */
BTBHGPUResult btbh_gpu_font_metrics(
    const BTBHGPUFont *font,
    BTBHGPUFontMetrics *metrics
);
/* How much further (negative: closer) the pen moves between left and right at the font's size, in
   pixels, from the font's kerning (GPOS pair adjustments or its kern table): 0 if none, or if either
   codepoint isn't one the font was baked with or the font lacks it. Whole pixels with snap_advances.
   Always 0 for a font from btbh_gpu_window_font_load. */
float btbh_gpu_font_kerning(
    const BTBHGPUFont *font,
    uint32_t left,
    uint32_t right
);
/* Every nonzero kerning pair of the font in one call, sorted by left, then right: the pairs
   btbh_gpu_font_kerning answers with something other than 0, with the same advances, between the
   codepoints the font was baked with and has. Copies the first min(count, capacity) of them into pairs
   and returns count, the number the font has, whatever capacity is: call it with NULL and 0 to size
   the array, then again to fill it. With pairs NULL nothing is copied. 0 for a font from
   btbh_gpu_window_font_load, a font without kerning, or a NULL font. It still answers after the
   font's window is destroyed. */
uint32_t btbh_gpu_font_kerning_pairs(
    const BTBHGPUFont *font,
    BTBHGPUFontKerningPair *pairs,
    uint32_t capacity
);
/* A batch with a texture is drawn as the texture x the vertex colour with
   textured_fragment_shader_path. A batch whose texture has one channel (a font atlas baked with
   BTBH_GPU_FONT_FLAG_R8_ATLAS) is drawn as white x its coverage x the vertex colour with
   production_canvas_coverage.frag from the same directory, loaded the first time a batch needs it (since
   0.5.0); if it can't be loaded the present fails with BTBH_GPU_INVALID_ARGUMENT and the path in the
   report, and draws nothing, as any other failed present.
   A lost swapchain surface (since 0.24.1) skips the frame instead of failing it, as btbh_gpu_window_present_clear
   says: BTBH_GPU_OK with drawable_width and drawable_height 0 in the report, and btbh_gpu_window_frame_skipped 1 (the
   report keeps 0.24.0's layout and has no field for it); the target passes and the pending scene's offscreen work are
   submitted, the screen passes skipped; the surface is made again at the next frame's start, and that frame draws. The
   host must pump events between a skipped frame and its next present, and present on one thread (see
   btbh_gpu_window_present_clear). */
BTBHGPUResult btbh_gpu_window_canvas_present(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *fragment_shader_path,
    const char *textured_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    const BTBHGPUCanvasVertex *vertices,
    uint32_t vertex_count,
    const BTBHGPUCanvasBatch *batches,
    uint32_t batch_count,
    const BTBHGPUCanvasPass *passes,
    uint32_t pass_count,
    BTBHGPUCanvasReport *report
);
/* A texture holding the finished scene. It is in the window's frame format (since 0.17.0: RGBA16_FLOAT while HDR is
   on, the highlights kept). */
BTBHGPUTexture *btbh_gpu_window_capture_pending_scene_texture(
    BTBHGPUWindow *window,
    BTBHGPUTextureReport *report
);
/* Copies the finished scene into a capture of the same size and format and releases the frame,
   so another scene can render before the canvas presents. Since 0.17.0 (RFC 0017) `destination` may be in the target
   format or the frame format: the same format is copied exactly; an SDR frame into an RGBA16_FLOAT target is blitted;
   an HDR frame into an SDR target has its highlights folded under paper white. */
BTBHGPUResult btbh_gpu_window_copy_pending_scene_texture(
    BTBHGPUWindow *window,
    BTBHGPUTexture *destination,
    BTBHGPUTextureReport *report
);
void btbh_gpu_window_request_presented_frame_readback(
    BTBHGPUWindow *window
);
/* The presented frame as RGBA8. While HDR is on (RFC 0017) it is the frame before the HDR encode, clamped to 0-1 and
   rounded: the UI and the SDR range as in SDR, highlights clipped at paper white. */
BTBHGPUResult btbh_gpu_window_readback_presented_frame(
    BTBHGPUWindow *window,
    uint8_t *rgba8,
    uint32_t byte_capacity,
    BTBHGPUCanvasReport *report
);
/* The presented frame as RGBA16F halves, 8 bytes a pixel (since 0.17.0, RFC 0017; request it as for the RGBA8
   read-back). While HDR is on it is the frame before the encode: sRGB-encoded, 1.0 = paper white, highlights above 1
   (the HDR encode decodes it with gamma 2.2). In SDR it is the 8-bit frame widened. */
BTBHGPUResult btbh_gpu_window_readback_presented_frame_rgba16f(
    BTBHGPUWindow *window,
    uint16_t *rgba16f,
    uint32_t byte_capacity,
    BTBHGPUCanvasReport *report
);
BTBHGPUResult btbh_gpu_write_png_rgba8(
    const char *path,
    uint32_t width,
    uint32_t height,
    const uint8_t *rgba8
);
/* Front faces wind clockwise round their outward normal (BTBHGPUSceneCullMode's BACK culls the others), in custom
 * meshes and loaded models alike. Since 0.28.0 a glTF's triangles (counter-clockwise in the file) are reversed at load,
 * except an unskinned primitive's under a node whose global transform mirrors (which its baked vertices already turn
 * clockwise); a skinned primitive's always (glTF ignores its node's transform). btbh_gpu_model_mesh_copy_indices gives
 * the reversed order, and btbh_gpu_model_mesh_copy_positions an index-less primitive's vertices reversed in threes.
 * The renderer doesn't follow a mirror applied at draw time: a skinned primitive whose joints mirror it (a palette's
 * determinant below 0), or any draw whose instance transform mirrors, is counter-clockwise on screen again, so BACK
 * shows its inside, and drawn with the other cull or double-sided its faces are lit from inside (a back face turns its
 * normal toward the viewer). Such parts want their own geometry with the triangles reversed.
 * Since 0.30.0 a glTF triangle primitive without NORMAL takes flat normals, as glTF 2.0 asks (before, every vertex
 * (0, 1, 0)): each triangle the outward normal of its face, through the node's transform as a NORMAL goes, and a
 * tangent from its uvs (TEXCOORD_0; its TANGENT is ignored, as glTF asks), so each triangle has three vertices of its
 * own. An indexed primitive is expanded to a vertex a corner, its indices then 0, 1, 2, ... (reversed as above):
 * btbh_gpu_model_mesh_info gives its index count as its vertex count, btbh_gpu_model_mesh_copy_positions a position a
 * corner and btbh_gpu_model_mesh_copy_indices those indices; a host that welds by index gets three vertices a
 * triangle (weld by position instead). A primitive with NORMAL loads as before.
 * Since 0.37.0 btbh_gpu_window_model_load_ex clears SDL's error when it starts (after its refusals), as
 * btbh_gpu_model_prepare and btbh_gpu_window_model_create_prepared do: a failure that sets no SDL error of its own (a
 * POSITION that isn't VEC3) reports an empty message, not an error the thread held before the call. Its file's read
 * cleared it before too (SDL's reads clear it), so a host rarely sees a difference. */
BTBHGPUModel *btbh_gpu_window_model_load(
    BTBHGPUWindow *window,
    const char *path,
    BTBHGPUModelReport *report
);
BTBHGPUModel *btbh_gpu_window_model_load_ex(
    BTBHGPUWindow *window,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
);
int32_t btbh_gpu_model_material_slot(
    const BTBHGPUModel *model,
    uint32_t mesh_index
);
BTBHGPUResult btbh_gpu_model_material_info(
    const BTBHGPUModel *model,
    uint32_t material_index,
    BTBHGPUModelMaterialInfo *info
);
BTBHGPUResult btbh_gpu_model_mesh_info(
    const BTBHGPUModel *model,
    uint32_t mesh_index,
    BTBHGPUModelMeshInfo *info
);
/* The vertices' positions and the indices a primitive draws, as btbh_gpu_model_mesh_info counts them: since 0.30.0 a
 * glTF primitive without NORMAL gives a position a corner, and, indexed, the indices 0, 1, 2, ... (reversed in threes;
 * see btbh_gpu_window_model_load). */
BTBHGPUResult btbh_gpu_model_mesh_copy_positions(
    const BTBHGPUModel *model,
    uint32_t mesh_index,
    float *positions,
    uint32_t float_capacity
);
BTBHGPUResult btbh_gpu_model_mesh_copy_indices(
    const BTBHGPUModel *model,
    uint32_t mesh_index,
    uint32_t *indices,
    uint32_t index_capacity
);
void btbh_gpu_model_destroy(BTBHGPUModel *model);
/* A model read, parsed and unpacked on any thread, made a window's on the device thread by
 * btbh_gpu_window_model_create_prepared (since 0.37.0, RFC 0025 phase 1, for Be The Bullet Hell v2's kaiju picker).
 * Opaque. It holds CPU memory only: no window, device, texture or GPU buffer, and no reference to one. */
typedef struct BTBHGPUModelPrepared BTBHGPUModelPrepared;
/* What btbh_gpu_window_model_load_ex(window, path, import_flags, report) does that needs no window, with its code: the
 * file read; the glTF parsed, its buffers loaded and validated; each triangle primitive a node instantiates unpacked
 * into the renderer's vertex layout (an unskinned node's transform baked, the triangles reversed, flat normals where it
 * has no NORMAL, joints and weights packed, its joint bounds) and the model's bounds; the materials' factors; and,
 * unless import_flags has BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES, every material image read and decoded to
 * RGBA8 (on the renderer's decode workers and this thread, as a load's: BTBH_GPU_DECODE_THREADS) and each ORM composed,
 * kept for the textures the create makes. The file and the glTF data are freed before it returns.
 * NULL when it fails, with report saying why: BTBH_GPU_INVALID_ARGUMENT for a NULL path; BTBH_GPU_DEVICE_FAILURE with
 * load_ex's message for a file it can't read or parse, a model without instantiated triangle meshes, a primitive it
 * can't unpack, no memory. On success report holds what load_ex's would (BTBH_GPU_OK, the bounds, the mesh and
 * material counts). glTF and GLB only: where the glTF parser fails, load_ex in a build with Assimp tries Assimp; this
 * refuses the file ("Could not parse glTF model"). A material texture that would fail isn't reported here: the create
 * reports it at its slot's turn, as load_ex does, unless the window's share cache gives that slot. NULL report: NULL,
 * nothing done.
 * Threads: any thread, several at once. It touches no window, device, texture, upload or window list, and needs no
 * window or device to exist. With images, while a device is live, it uses the decode workers, which a model load
 * starts and the last device's shutdown stops (a prepare running through that shutdown decodes the rest of its images
 * itself); with no live device when it starts, it decodes them all on its own thread and starts no worker (a device
 * made while it runs isn't used by it). The workers take every load's and prepare's images in the order they were
 * queued: a prepare with textures can keep them from a load_ex on the device thread, which then decodes its own images
 * itself (with IGNORE_MATERIAL_TEXTURES a prepare queues none). SDL keeps state for each thread that sets an SDL error,
 * and a failed prepare sets one (a read that fails, a flat-normal refusal): on a thread SDL didn't make (a host's own),
 * call SDL_CleanupTLS() before it exits, or that state leaks. With no SDL_Init in effect (before the first device, or
 * after SDL_Quit), call SDL_Init(0) on the main thread before prepares on several threads: SDL otherwise sets up its
 * thread-local storage at its first use without a lock, and two prepares failing at once can lose one thread's error
 * (its report's message can come out empty). It clears SDL's error when it starts, as load_ex does (since 0.37.0's
 * delta review). On Android give it an absolute path: SDL makes the state it reads a relative path through (the
 * asset manager, the internal storage path) at its first use without a lock, so let the process's first relative read
 * happen on one thread first. The unpack's float maths gives load_ex's bytes when the preparing and the device thread
 * have the same floating-point environment (rounding mode, flush to zero): a new thread starts with its creator's on
 * macOS, iOS, Linux and Android, and with the default (round to nearest, no flush to zero) on Windows; a host that
 * changes it on one of the two threads may see a value in the denormal range differ in its last bits.
 * BTBH_GPU_LOG_LOADS counts it as a call of its own ("model_prepare"; at level 2 its line says call=model_prepare),
 * its sums printed apart, on a line "BTBH_GPU_LOAD_TIMES   prepared off the device thread: ..." after the device
 * thread's lines, which keep their words. Those lines' "decoded sources so far" totals count the prepares' decodes too:
 * an image a prepare decoded and a load_ex decoded again counts as decoded more than once. */
BTBHGPUModelPrepared *btbh_gpu_model_prepare(
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
);
/* The same from the file's bytes, already in memory: read during the call only, never kept or written. `path` names
 * the model and isn't read: its folder resolves external buffers and images, and it names the model in the logs and in
 * the model's debug name. BTBH_GPU_INVALID_ARGUMENT also for NULL bytes or a byte_count of 0. */
BTBHGPUModelPrepared *btbh_gpu_model_prepare_memory(
    const void *bytes,
    size_t byte_count,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
);
/* Makes the prepared model the window's: its material textures made (the window's share cache asked first, with
 * BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES), its primitives uploaded into the window's geometry arenas, with
 * load_ex's calls in load_ex's order (each slot's texture with its mips in slot order, then each primitive's vertex
 * range and index range, into the upload batch on the device's thread). On success the model, its fields, its
 * buffers' bytes, its materials and textures, the report and the window's share cache are what
 * btbh_gpu_window_model_load_ex(window, path, import_flags, report) would have made at this point of the window's life.
 * The prepared model's contents then move into the model and it is spent: destroy still frees it, and a second create
 * refuses it. On failure it is left as it was: create it again (on this window or another) or destroy it.
 * NULL when it fails, with report saying why: BTBH_GPU_INVALID_ARGUMENT, with nothing made, for a NULL window or
 * prepared model, a window not claimed, a device shut down, a spent prepared model ("Prepared model was already
 * created"); BTBH_GPU_DEVICE_FAILURE with load_ex's message for a texture slot or an upload that fails (what it made
 * is released, as a failed load_ex releases it). NULL report: NULL, nothing done.
 * Where it differs from load_ex of the same file, by design: (1) a failure that needs no window (the read, the parse,
 * the counts, the geometry, no memory) is the prepare's; (2) a model whose geometry fails and one of whose texture
 * slots would fail too reports the geometry's message (the prepare meets it first; load_ex makes the textures first
 * and reports the first failing slot); never with IGNORE_MATERIAL_TEXTURES; (3) when load_ex fails on a CPU step after
 * some primitives were uploaded, their ranges are freed (until 0.40.0 left as holes, never reused), where the
 * prepare uploads nothing: after such a failure a later model's arena offsets can differ (its bytes and draws don't);
 * (4) no Assimp fallback; (5) refusals write BTBH_GPU_INVALID_ARGUMENT and a message where load_ex returns NULL and
 * leaves the report untouched; (6) with textures a prepared model holds every decoded image of the model and its
 * composed ORMs until the create (load_ex holds at most 64 MiB of them beside its decodes), and decodes the images the
 * window's share cache would have given (the textures are the same). The same in both: SDL's error is cleared when
 * load_ex, the prepare and the create start (after their refusals), so a failure that sets no SDL error of its own (a
 * POSITION that isn't VEC3, an empty image file) reports none in either, never an error the thread held before the
 * call (since 0.37.0's delta review; until then each reported its thread's last error).
 * Threads: where btbh_gpu_window_model_load_ex is called, the thread that made the device for batched uploads. One
 * call at a time on a prepared model: the host hands it over from the preparing thread (its own queue or channel orders
 * the two). BTBH_GPU_LOG_LOADS counts it with the models on the device thread's lines; at level 2 its own line says
 * call=model_create, not call=model (a script that sums the call=model lines leaves the creates out). */
BTBHGPUModel *btbh_gpu_window_model_create_prepared(
    BTBHGPUWindow *window,
    BTBHGPUModelPrepared *prepared,
    BTBHGPUModelReport *report
);
/* Frees a prepared model, spent or not, and what it holds (NULL: nothing). Any thread, once no call is using it. */
void btbh_gpu_model_prepared_destroy(BTBHGPUModelPrepared *prepared);
/* Defined when btbh_gpu_model_prepare, btbh_gpu_model_prepare_memory, btbh_gpu_window_model_create_prepared and
 * btbh_gpu_model_prepared_destroy exist (since 0.37.0). */
#define BTBH_GPU_HAS_MODEL_PREPARE 1
/* A window's geometry arenas (since 0.40.0, RFC 0034, for Be The Bullet Hell v2's kaiju picker): the vertex and index
 * buffers that models' primitives and BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS meshes take ranges of. A block is one GPU
 * buffer of 64 MiB (vertices) or 32 MiB (indices), or a range's size when a range is larger. On Vulkan SDL places a
 * buffer in device memory it already holds when some has room, else allocates (one vkAllocateMemory: on an Adreno 650
 * a 16-41 ms frame), so a block opened may cost an allocation; BTBH_GPU_LOG_LOADS=2's allocs= says whether the call
 * made one. Since 0.40.0 a freed range is reused: it is free at once, or, when the window holds a scene presented and
 * not yet submitted by its canvas, once that frame is submitted or dropped (an upload now would land before that
 * frame's draws). On Vulkan SDL's barrier orders a write into a reused range after every frame submitted before it (one
 * queue), so no frame reads another model's bytes. A range goes into the smallest free run that holds it (ties: the
 * lowest block, then offset), and a new block opens only when none does. Emptied blocks (no range left) are released
 * while the arena's free room without them stays at least the arena's floor, the largest first; one whose room the
 * floor needs is kept, and a smaller one may still go (SDL frees their memory at a later presented frame). A window
 * starts with no block and floors of one block (64 MiB of vertices, 32 MiB of indices), so once its last range goes it
 * keeps an emptied vertex block and an emptied index block (or a larger one-range block) until it is destroyed or
 * btbh_gpu_window_geometry_reserve(window, 0, 0, ...) lowers the floors; the reserve sets them. Bytes and draws are the
 * same as before; only offsets differ, which were never part of the contract. */
typedef struct BTBHGPUGeometryStats {
    uint32_t vertex_blocks;              /* blocks holding a buffer, the emptied ones kept included */
    uint32_t index_blocks;
    uint64_t vertex_capacity_bytes;      /* the blocks' sizes, summed: used + free + retired */
    uint64_t index_capacity_bytes;
    uint64_t vertex_used_bytes;          /* held by ranges */
    uint64_t index_used_bytes;
    uint64_t vertex_free_bytes;          /* free now: holes, the blocks' unused ends, emptied blocks kept */
    uint64_t index_free_bytes;
    uint64_t vertex_largest_free_bytes;  /* the largest free run: about the largest range that fits without a block */
    uint64_t index_largest_free_bytes;
    uint64_t vertex_retired_bytes;       /* freed while a frame was pending: free once it is submitted or dropped */
    uint64_t index_retired_bytes;
    uint64_t vertex_floor_bytes;         /* the free room the arena keeps emptied blocks for */
    uint64_t index_floor_bytes;
    uint64_t vertex_blocks_opened;       /* since the window was made */
    uint64_t index_blocks_opened;
    uint64_t vertex_blocks_released;
    uint64_t index_blocks_released;
    uint32_t reserved[8];                /* 0 */
} BTBHGPUGeometryStats;
/* The window's geometry arenas now (since 0.40.0, RFC 0034). Read it before and after a create to see whether the
 * create opened a block (the blocks_opened counts); BTBH_GPU_LOG_LOADS=2's lines say it too (blocks_opened=). It
 * first makes free the ranges retired for a frame since submitted, and releases emptied blocks past the floors.
 * BTBH_GPU_OK; BTBH_GPU_INVALID_ARGUMENT for a NULL window or stats. Threads: where btbh_gpu_window_model_load_ex is
 * called. */
BTBHGPUResult btbh_gpu_window_geometry_stats(
    BTBHGPUWindow *window,
    BTBHGPUGeometryStats *stats
);
/* Makes room in the window's geometry arenas before loads, at a moment the host picks (v2: its game load, topped up at
 * each picker opening), so the creates after it open no block (since 0.40.0, RFC 0034).
 * It opens blocks of the arena's size (64 MiB of vertices, 32 MiB of indices) now until the vertex arena's free room is
 * at least vertex_bytes and the index arena's at least index_bytes; bytes retired for a pending frame count (free
 * once it is submitted). Each block opened is one buffer, and on Vulkan may be one vkAllocateMemory (when SDL has no
 * room for it: the arena's note above): the cost this moves here. BTBH_GPU_LOG_LOADS=2 prints no line for the reserve;
 * read the stats' blocks_opened.
 * It also sets those sizes as the arenas' floors: from then on an emptied block is released only when the free room
 * left without it is still at least the floor, so a session's blocks stay for the next. 0 and 0 lower both floors to
 * nothing and release every emptied block now (SDL frees their memory at a later presented frame).
 * The room is best effort: ranges summing to vertex_bytes fit unless the free room is cut into runs too small for them.
 * btbh_gpu_model_prepared_geometry_bytes gives a model's sums and its largest range: reserve the sums plus the largest
 * range for a margin, and read the stats' blocks_opened after the creates to check.
 * BTBH_GPU_OK; BTBH_GPU_INVALID_ARGUMENT, with nothing done (no block opened, the floors as they were, stats not
 * written), for a NULL window, a window not claimed, a device NULL or shut down, or (since 0.40.0's review) a size
 * above BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES, which also sets SDL's error; BTBH_GPU_DEVICE_FAILURE when a block can't
 * be made: the floors are put back as they were before the call (since 0.40.0's review; until then they were set),
 * and the emptied blocks past them are released, those the call opened included (they count as opened and released).
 * stats (NULL: not written): the arenas afterwards.
 * Threads: where btbh_gpu_window_model_load_ex is called. */
BTBHGPUResult btbh_gpu_window_geometry_reserve(
    BTBHGPUWindow *window,
    uint64_t vertex_bytes,
    uint64_t index_bytes,
    BTBHGPUGeometryStats *stats
);
/* The most btbh_gpu_window_geometry_reserve takes for an arena (since 0.40.0's review): 2 GiB, 32 vertex blocks or 64
 * index blocks; about 45 times what v2's picker reserves (about 45 MiB of vertices and 9 MiB of indices, RFC 0034's
 * Q7), and a quarter of an 8 GiB phone's memory. Above it the reserve is refused before a block opens, so a negative
 * size cast to uint64_t or a units slip isn't met by opening blocks until SDL fails, or until a phone's memory (shared
 * with the CPU) runs out and Android ends the game. */
#define BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES (2048ull * 1024ull * 1024ull)
/* The bytes btbh_gpu_window_model_create_prepared places in the window's geometry arenas for this model (since 0.40.0,
 * RFC 0034): its primitives' vertices (96 bytes each) and indices (4 bytes each), summed, and its largest single range
 * (vertices or indices). A range is placed at a multiple of its stride, so a run that starts elsewhere (after a custom
 * mesh's range) gives up at most a stride's padding. The sums are what to give btbh_gpu_window_geometry_reserve (v2:
 * its 12 kaiju, summed, plus the largest range). The same before and after the create: a spent model keeps them. A
 * NULL out pointer is skipped. BTBH_GPU_INVALID_ARGUMENT for a NULL prepared.
 * Threads: any; one call at a time on a prepared model, as its other calls. */
BTBHGPUResult btbh_gpu_model_prepared_geometry_bytes(
    const BTBHGPUModelPrepared *prepared,
    uint64_t *vertex_bytes,
    uint64_t *index_bytes,
    uint64_t *largest_range_bytes
);
/* Defined when btbh_gpu_window_geometry_reserve, btbh_gpu_window_geometry_stats,
 * btbh_gpu_model_prepared_geometry_bytes and BTBHGPUGeometryStats exist, and the arenas reuse freed ranges (since
 * 0.40.0). */
#define BTBH_GPU_HAS_GEOMETRY_RESERVE 1
BTBHGPUInstanceBuffer *btbh_gpu_window_instance_buffer_create(
    BTBHGPUWindow *window,
    uint32_t capacity,
    uint32_t stride,
    BTBHGPUInstanceBufferReport *report
);
BTBHGPUResult btbh_gpu_instance_buffer_upload(
    BTBHGPUInstanceBuffer *buffer,
    uint32_t byte_offset,
    const void *bytes,
    uint32_t byte_count,
    BTBHGPUInstanceBufferReport *report
);
/* btbh_gpu_instance_buffer_upload_ex's flags (since 0.11.0). Without any, the upload is btbh_gpu_instance_buffer_upload:
 * a command buffer acquired and submitted per call (about 0.17 ms whatever its size) that cycles the buffer, so a frame
 * still drawing it keeps its data, but everything outside the uploaded range is undefined after it; a host that
 * changes part of a buffer has to upload all of it. */
enum {
    /* The upload is queued into the window's next scene and written in place. The bytes are copied at the call into
     * the window's upload queue (the one BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED uses), and the uploaded prefix (the
     * instances a batch may draw) grows at once. The next btbh_gpu_window_scene_present_instances(_with_visibility)
     * or btbh_gpu_window_scene_render_to_target of the buffer's window copies every queued upload into the GPU at the
     * start of its own command buffer, in one transfer and one copy pass with the scene's instances and the queued
     * mesh updates, before it draws anything: so the new data shows in the next scene that draws, whichever of the two
     * comes first, and in every one after it. The buffer isn't cycled: everything outside the range keeps its data.
     * Frames submitted before that scene, and a scene presented but not yet submitted by the canvas, draw the old data
     * (on the GPU's one queue the copy runs after them). Rules:
     * - Uploads of one buffer land in the order they were made, queued or not: where a later upload overlaps a queued
     *   one that no scene has copied yet, the later one's bytes land (a queued one it covers entirely is dropped),
     *   several queued uploads of one frame included. A BTBH_GPU_INSTANCE_BUFFER_UPLOAD_NO_CYCLE upload made after a
     *   queued one that a scene presented but not yet submitted by the canvas has copied goes into that frame after
     *   its draws, so it lands after it. A plain upload (no flags) cycles the buffer as always: after it only its own
     *   range is defined, a queued range that frame copied included.
     * - btbh_gpu_instance_buffer_destroy drops the buffer's queued uploads; one already copied into a frame that isn't
     *   submitted yet still runs (SDL frees the buffers after it).
     * - A scene that fails before it is submitted leaves the queue as it was, for the next one. A frame that copied
     *   queued uploads is submitted even when it is dropped (the canvas refuses its submission, or the next scene is
     *   presented without one), so that they land. A window closed with uploads queued drops them.
     * - The window's queue holds at most BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES at a time, queued mesh updates and
     *   instance uploads together (replaced ranges count until the next scene): past that the call fails with
     *   BTBH_GPU_INVALID_ARGUMENT and queues nothing.
     * A window that queues nothing draws as before. */
    BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED = 1u << 0,
    /* The upload is submitted at once, as without flags, but written in place: everything outside the range keeps its
     * data. Frames submitted before it draw the old data (the GPU runs the copy after them, waiting if they still read
     * the buffer). While a scene presented but not yet submitted by the canvas waits, the upload goes into that frame's
     * command buffer after its draws instead of a submission of its own: that frame draws the old data, every one after
     * it the new. Overlapping queued uploads not yet copied take its bytes, as above. With
     * BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED it changes nothing (a queued upload never cycles). */
    BTBH_GPU_INSTANCE_BUFFER_UPLOAD_NO_CYCLE = 1u << 1
};
/* btbh_gpu_instance_buffer_upload with BTBH_GPU_INSTANCE_BUFFER_UPLOAD_* flags; 0 is btbh_gpu_instance_buffer_upload.
 * An unknown bit fails with BTBH_GPU_INVALID_ARGUMENT. The range and the report are btbh_gpu_instance_buffer_upload's. */
BTBHGPUResult btbh_gpu_instance_buffer_upload_ex(
    BTBHGPUInstanceBuffer *buffer,
    uint32_t byte_offset,
    const void *bytes,
    uint32_t byte_count,
    uint32_t flags,
    BTBHGPUInstanceBufferReport *report
);
/* Defined when btbh_gpu_instance_buffer_upload_ex, BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED and
 * BTBH_GPU_INSTANCE_BUFFER_UPLOAD_NO_CYCLE exist (since 0.11.0). */
#define BTBH_GPU_HAS_QUEUED_INSTANCE_UPLOADS 1
void btbh_gpu_instance_buffer_destroy(BTBHGPUInstanceBuffer *buffer);
uint8_t btbh_gpu_pack_transform_stream_instances(
    float *destination,
    const void *positions,
    uint32_t position_stride,
    const void *rotations,
    uint32_t rotation_stride,
    const void *scales,
    uint32_t scale_stride,
    const void *colors,
    uint32_t color_stride,
    const void *customs,
    uint32_t custom_stride,
    uint32_t source_start,
    uint32_t count
);
/* The custom-mesh vertex (a loaded model's vertex too): BTBH_GPU_CUSTOM_MESH_VERTEX_FLOATS floats, 96 bytes,
 * position 0..2, normal 3..5, uv 6..7, tangent 8..11 (w the handedness), colour 12..15, joints 16..19, weights
 * 20..23. A static draw reads the joints' first float as its world-detail table index (since 0.8.0, RFC 0009:
 * BTBHGPUSceneWorldDetailTable) and nothing else of the joints and weights; a skinned draw reads them as bones. */
#define BTBH_GPU_CUSTOM_MESH_VERTEX_FLOATS 24u
#define BTBH_GPU_CUSTOM_MESH_DETAIL_INDEX_FLOAT 16u
BTBHGPUCustomMesh *btbh_gpu_window_custom_mesh_create(
    BTBHGPUWindow *window,
    const void *vertices,
    uint32_t vertex_byte_count,
    uint32_t vertex_count,
    const uint32_t *indices,
    uint32_t index_count,
    BTBHGPUCustomMeshReport *report
);
/* btbh_gpu_window_custom_mesh_create_ex's flags (since 0.10.0, RFC 0011). */
enum {
    /* The mesh's vertices and indices live in the window's shared geometry buffers, beside loaded models'
     * primitives, instead of two buffers of its own. Batches drawing such meshes one after another then bind no
     * vertex or index buffer between them, and a run of batches that differ only in their mesh and instance range
     * (btbh_gpu_window_scene_present_instances) costs little more than its draw calls. For meshes made once and
     * kept until the window closes: a level's or a game's kit, landmarks, set pieces. Rules:
     * - btbh_gpu_custom_mesh_update writes in place and must fit the mesh's ranges: at most the vertex count and
     *   the index count the mesh was created with (a mesh created without indices takes none). A bigger update
     *   fails with BTBH_GPU_INVALID_ARGUMENT and leaves the mesh as it was. An update shows in every frame
     *   submitted after it, a scene already presented but not yet submitted by the canvas included (a mesh with
     *   buffers of its own keeps the old data for that one).
     * - btbh_gpu_custom_mesh_destroy frees its ranges (since 0.40.0, RFC 0034; until then a hole never reused): free
     *   for the next mesh or model at once, or, when a scene is presented and its canvas not yet, once that frame is
     *   submitted. A shared buffer whose every range is gone is kept while the window's free room without it would
     *   fall below the arena's floor (one buffer by default; btbh_gpu_window_geometry_reserve sets it), else
     *   released; all go when the window closes.
     * Meshes that change size or are remade often (terrain chunks, per-stage meshes) should still keep buffers of
     * their own (no flag): their ranges of varied sizes cut the shared buffers' free room into small runs. */
    BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS = 1u << 0
};
/* btbh_gpu_window_custom_mesh_create with BTBH_GPU_CUSTOM_MESH_* flags; 0 is btbh_gpu_window_custom_mesh_create.
 * An unknown bit fails with BTBH_GPU_INVALID_ARGUMENT. The report is filled as by
 * btbh_gpu_window_custom_mesh_create. */
BTBHGPUCustomMesh *btbh_gpu_window_custom_mesh_create_ex(
    BTBHGPUWindow *window,
    const void *vertices,
    uint32_t vertex_byte_count,
    uint32_t vertex_count,
    const uint32_t *indices,
    uint32_t index_count,
    uint32_t flags,
    BTBHGPUCustomMeshReport *report
);
/* Defined when btbh_gpu_window_custom_mesh_create_ex and BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS exist (since 0.10.0). */
#define BTBH_GPU_HAS_SHARED_MESH_BUFFERS 1
BTBHGPUResult btbh_gpu_custom_mesh_update(
    BTBHGPUCustomMesh *mesh,
    const void *vertices,
    uint32_t vertex_byte_count,
    const uint32_t *indices,
    uint32_t index_count,
    BTBHGPUCustomMeshReport *report
);
/* btbh_gpu_custom_mesh_update_ex's flags (since 0.11.0). */
enum {
    /* The update is queued into the window's next scene instead of submitted on its own (btbh_gpu_custom_mesh_update
     * acquires and submits a command buffer per call, about 0.17 ms whatever its size). The data is copied at the
     * call, as without the flag, into a staging area of the window that grows as needed; the mesh's counts and
     * bounds change at once. The next btbh_gpu_window_scene_present_instances(_with_visibility) or
     * btbh_gpu_window_scene_render_to_target of the mesh's window copies every queued update into the GPU at the
     * start of its own command buffer, in one transfer and one copy pass with the scene's instances, before it draws
     * anything: so the new data shows in the next scene that draws, whichever of the two comes first, and in every
     * one after it. Rules:
     * - A later update of the same mesh, queued or not, replaces the queued ones that no scene has copied yet (a
     *   partial one, btbh_gpu_custom_mesh_update_range, only where it overlaps them). A plain update made after a
     *   queued one always lands after it: on a mesh in the shared buffers whose queued update a scene presented but
     *   not yet submitted by the canvas has copied, the plain update is recorded into that frame's command buffer
     *   after its draws, which keep the queued data.
     * - btbh_gpu_custom_mesh_destroy drops the mesh's queued update; one already copied into a frame that isn't
     *   submitted yet still runs (SDL frees the buffers after it).
     * - A mesh in the shared buffers (BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS): as without the flag, the update must fit
     *   the mesh's ranges and is written in place; a mesh with buffers of its own grows them at the call when the
     *   update needs more, and its frames in flight keep their data (SDL's cycling).
     * - A scene that fails before it is submitted leaves the queue as it was, for the next one. A frame that copied
     *   queued updates is submitted even when it is dropped (the canvas refuses its submission, or the next scene is
     *   presented without one), so that they land. A window closed with updates queued drops them.
     * - The queue holds at most BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES of data at a time, vertices and indices and
     *   queued instance buffer uploads (BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED) together (replaced updates count until
     *   the next scene): past that the call fails with BTBH_GPU_INVALID_ARGUMENT and queues nothing. One update's
     *   limits are btbh_gpu_custom_mesh_update's.
     * A window that queues nothing draws as before. */
    BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED = 1u << 0
};
#define BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES (256u * 1024u * 1024u)
/* btbh_gpu_custom_mesh_update with BTBH_GPU_CUSTOM_MESH_UPDATE_* flags; 0 is btbh_gpu_custom_mesh_update. An unknown
 * bit fails with BTBH_GPU_INVALID_ARGUMENT. The report is filled as by btbh_gpu_custom_mesh_update. */
BTBHGPUResult btbh_gpu_custom_mesh_update_ex(
    BTBHGPUCustomMesh *mesh,
    const void *vertices,
    uint32_t vertex_byte_count,
    const uint32_t *indices,
    uint32_t index_count,
    uint32_t flags,
    BTBHGPUCustomMeshReport *report
);
/* Defined when btbh_gpu_custom_mesh_update_ex and BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED exist (since 0.11.0). */
#define BTBH_GPU_HAS_QUEUED_MESH_UPDATES 1
/* A partial update (since 0.11.0): vertex_byte_count / 96 vertices written from vertex first_vertex, and index_count
 * indices from index first_index, in place (either part may be empty, not both; an empty part's pointer may be NULL).
 * The rest of the mesh keeps its data and its counts don't change: the range must lie within them (first_vertex plus
 * the vertices at most the vertex count, first_index + index_count at most the index count), and every index must be
 * below the vertex count. For meshes with buffers of their own and in the shared buffers alike. The mesh's bounds (the
 * opaque sort's, BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK) grow to cover the new vertices and never shrink: the old
 * vertices aren't kept to measure again (a whole update measures afresh); a position that isn't finite makes them
 * unknown, as on create. flags: 0 or BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED.
 * - 0: submitted at once without cycling (a mesh with buffers of its own too). Frames submitted before it draw the
 *   old data (the GPU runs the copy after them). While a scene presented but not yet submitted by the canvas waits, it
 *   goes into that frame's command buffer after its draws instead: that frame draws the old data, every one after it
 *   the new; a queued update that frame copied lands first.
 * - BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED: copied at the call and written by the window's next scene, as a queued whole
 *   update, never cycling. Updates of one mesh land in the order they were made: where a partial update overlaps
 *   queued ones not yet copied (whole or partial, queued or not), its data lands; a whole update replaces every
 *   queued partial one before it.
 * The report holds the mesh's counts. Refused with BTBH_GPU_INVALID_ARGUMENT, the mesh as it was: an unknown flag, no
 * data, a vertex byte count not a multiple of 96, a range past the counts, an index past the vertices, a full queue
 * (BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES). */
BTBHGPUResult btbh_gpu_custom_mesh_update_range(
    BTBHGPUCustomMesh *mesh,
    uint32_t first_vertex,
    const void *vertices,
    uint32_t vertex_byte_count,
    uint32_t first_index,
    const uint32_t *indices,
    uint32_t index_count,
    uint32_t flags,
    BTBHGPUCustomMeshReport *report
);
/* Defined when btbh_gpu_custom_mesh_update_range exists (since 0.11.0). */
#define BTBH_GPU_HAS_PARTIAL_MESH_UPDATES 1
void btbh_gpu_custom_mesh_destroy(BTBHGPUCustomMesh *mesh);
/* Same-material runs (since 0.10.0, RFC 0011). In every pass that draws batches (opaque, transparent, refraction, the
 * shadow maps, the radiance cascades' sources), a batch equal to the one the pass drew before it in every field but
 * kind, model, custom_mesh, material_slot, first_instance and instance_count (byte for byte, a float by its bits)
 * binds and pushes nothing but its vertex and index buffers before it draws; so do a model's second and later
 * primitives. A skinned geometry never starts or continues a run. What is drawn doesn't change. A host gains most by
 * submitting each instance buffer's batches grouped, outermost first:
 * 1. by static vertex shader: the batches whose world-detail table has map_layers together, the others together. Each
 *    switch between the two changes the pipeline, and SDL then writes all of its descriptor sets again. A coplanar
 *    overlay still has to follow what it lies on: put the overlays after the batches under them, grouped the same way;
 * 2. by material (every field but the six), mesh after mesh;
 * and by making the meshes drawn so with BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS, so that neighbours share their vertex
 * and index buffers. The instance buffer is part of the material: a run never spans two. With
 * BTBHGPUScenePost.opaque_sort, the opaque pass draws the batches it may move in its own order.
 * The environment variable BTBH_GPU_SCENE_RUNS, read once a present, is for measuring and debugging them: 0 turns runs
 * off (every batch binds and pushes its whole state); verify (since 0.13.0) keeps them on and checks every draw that
 * continues a run: it builds the uniforms, samplers, storage buffers, pipeline and stencil reference the batch would
 * push and bind without the run and compares them with what the pass holds. Each difference is logged with SDL_Log
 * (the first 64 a window finds), as a line starting "BTBH_GPU_SCENE_RUNS=verify: mismatch" that names the pass, the
 * batch and the field, and a window destroyed after it checked says how many draws it checked and how many
 * mismatches it found. The frames are those with runs on; verify costs the CPU work runs save, unset nothing. */
BTBHGPUResult btbh_gpu_window_scene_present_instances(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneReport *report
);
// As btbh_gpu_window_scene_present_instances, with per-batch visibility: scene_visibility
// (drawn in the scene) and directional_shadow_visibility (cast into the directional shadow
// maps), one byte (0 or 1) per batch; NULL means every batch. A batch with
// BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW casts into neither directional map, whatever its byte says.
BTBHGPUResult btbh_gpu_window_scene_present_instances_with_visibility(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneReport *report
);
/* Makes at load what the window's scene presents would make the first time they draw (since 0.7.0, asked for by
   Be The Bullet Hell v2). Without it, the first frame of a scene makes every pipeline, shader and target it needs,
   and a later frame stalls where it first draws a new kind of batch or turns a setting on. Call it with the shader
   paths, render size, lighting, post settings and batches the frames will present: those frames then make nothing.
   What it makes:
   - each batch's model pipelines for these settings: with the sun's shadow, the omni spot shadow or none; with the
     radiance cascades or not; with FSR 3's and the SSAO/SSR outputs or not; skinned or not; per blend, depth
     compare, cull mode and stencil use; the fast unlit shader where a batch takes it;
   - the shadow maps and their pipelines; the radiance cascades' and FSR 3's pipelines and resources; SMAA's or
     FXAA's. A device without one falls back as the present would;
   - the scene's targets at render_width x render_height and the window's drawable size; the post chain's pipelines
     (upscaling, SSAO resolve, HBAO, HDR composite and bloom, LUT, CAS, tilt-shift, the final pass); the distance
     pass and the refraction copy where a batch needs them.
   It runs the present's own steps, so the two make the same things. It draws nothing and leaves every frame's
   state alone (FSR 3's history and jitter, the retained shadow maps, the radiance cascades' history): the frames
   are the same to the byte with or without it. What exists is kept, so a second call with the same arguments makes
   nothing.
   - Settings change what a frame needs: call it once for each set the game presents (each quality preset), and
     again with the batches a level adds.
   - A batch is taken as the present takes it, but its instances aren't read: any first_instance and
     instance_count, an empty instance_buffer. Every batch counts, as with a scene_visibility of NULL.
   - The window's frames only, at its drawable size now: after a resize, or at another render size, the next
     present makes its targets anew (the pipelines stay). btbh_gpu_window_scene_render_to_target keeps its own
     targets and pipelines.
   - The first frame or two after it still cost a few milliseconds more than the next ones: the GPU API's first
     use of the new pipelines' render passes, descriptor pools and uniform buffers, which only drawing makes.
   - After a level's load, the first frame that presents also frees every upload buffer the load made (in its submit,
     outside the scene report's split): btbh_gpu_device_set_upload_staging_budget keeps them for reuse instead (and a
     Vulkan device has a budget from the start since 0.13.0).
   - Since 0.13.0, on Vulkan, when the renderer submitted command buffers since the last frame that presented (a
     level's uploads, renders into targets), it waits for the GPU once at its end, so that SDL takes back the
     descriptor-set caches those command buffers held: SDL 3.4 hands each command buffer one and takes them back only
     in a submit that presents or a wait, and without it the first frame after a load drew with an empty cache, making
     15 descriptor pools in its draws (about 0.5 ms; 24 ms once when the driver stalled). The wait lasts as long as the
     GPU still runs what was submitted; with nothing submitted since the last presented frame it doesn't happen.
   - The lazy creation log (btbh_gpu_window_set_lazy_creation_log_enabled, below) names what a frame made that a
     prewarm would have, and what nothing makes ahead.
   - Nothing is kept between runs unless the device names a pipeline cache file (since 0.27.0,
     BTBHGPUDeviceOptions.pipeline_cache_path, with an SDL built with patches/sdl-vk-pipeline-cache.patch): unpatched,
     SDL 3.4 makes its Vulkan pipelines without a pipeline cache, and the driver's own shader cache, where it has one,
     is what makes a later run's creations faster. With the cache a prewarm that made pipelines saves the file after
     it (at most every 2 s while prewarms keep making them).
   - Since 0.21.0 the post's prewarm_flags (BTBH_GPU_SCENE_PREWARM_*) are the call's options, which presents ignore,
     and a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS that the prepass can't draw is prewarmed without the
     bit instead of refused (the present still refuses it); since 0.21.1 so is a batch with
     BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES that can't take it (opaque, refracting, or with IN_VOLUMES), and since
     0.31.0 (RFC 0028) one with BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE that the fade refuses.
   - Since 0.44.0 (RFC 0036) the pipelines it makes are those of the set the window's cel look picks (the _cel twins
     while the look has a shading item, grades or steps the occlusion, btbh_gpu_window_scene_set_cel_look), and with
     BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS both sets.
   - Since 0.27.0 (asked for by Be The Bullet Hell v2, whose first frame made its canvas's pipelines: 73 ms on its
     Adreno 650) a call that succeeds also makes what the window's first btbh_gpu_window_canvas_present would make
     that doesn't depend on its batches, when the window has no canvas yet and the canvas's shaders sit beside
     post_fragment_shader_path under their production names (production_canvas.vert, production_canvas.frag,
     production_canvas_textured.frag, each with shader_format's extension, .spv or .metallib; the HDR passes'
     shaders are found the same way): the canvas's pipelines for each blend mode, solid and textured, in the window's
     target format; the coverage ones when the window holds a one-channel texture (an R8 font atlas); the RGBA16F
     ones while HDR is on. They count in prewarm_created_count (pipelines are counted, shaders aren't): 8 at the
     window's first prewarm, 4 more with an R8 atlas held, 8 more while HDR is on (12 with the atlas). The first
     canvas present keeps them when it is given those very paths and shader format and its target format is theirs
     (a host that passes the canvas the shaders by the same spellings as the scene's); otherwise it releases them,
     never drawn with, and makes its own as before. A host whose canvas shaders are elsewhere gets 0.26.1's lazy
     creation. A host that prewarms a window it doesn't finish with a canvas present (or doesn't want the canvas's
     prewarmed) sets BTBH_GPU_SCENE_PREWARM_NO_CANVAS in the post's prewarm_flags. btbh_gpu_window_scene_prewarm_views
     does the same.
   Call it between frames. While a scene waits for its canvas it returns BTBH_GPU_INVALID_ARGUMENT and leaves the
   frame as it was. Arguments the present would refuse (but those flagged batches), NULL paths, lighting, post or
   batches, batch_count 0, a size of 0 or a prewarm_flags bit it doesn't know return BTBH_GPU_INVALID_ARGUMENT. A
   shader that can't be loaded, or a pipeline the device refuses, returns the present's error with the path or SDL's
   message; what was made before it stays. On success the report holds drawable_width/height, batch_count,
   prepared_geometry_count and upscale_mode (what the frames will run: FSR 1 where FSR 3 is unavailable); its timings
   stay 0. Since 0.19.1 its prewarm_created_count says how many GPU objects the call made (0: it covered nothing
   new). Since 0.34.0 one failure differs: a call with BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES that fails only at the
   volumes' shares twin, its last step, has made the canvas's pipelines too and its report keeps drawable_width/height,
   batch_count, prepared_geometry_count and upscale_mode, which every other failure leaves at 0. */
BTBHGPUResult btbh_gpu_window_scene_prewarm(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_prewarm exists (since 0.7.0). */
#define BTBH_GPU_HAS_SCENE_PREWARM 1
/* What btbh_gpu_window_scene_prewarm_frame_copies makes copies for (since 0.41.0). */
typedef struct BTBHGPUSceneFrameCopiesDesc {
    uint32_t frames_in_flight;    /* 1 to 3: the frames the GPU runs at once (SDL_SetGPUAllowedFramesInFlight; 2 by
                                     default, 3 for a window that runs three) */
    uint32_t instance_count;      /* the most transient instances a frame draws (its batches' instance_count summed);
                                     0: the scene's instance buffers as they are */
    uint32_t bone_count;          /* the most bone matrices a frame uploads; 0: as they are */
    uint32_t extra_upload_bytes;  /* the window's upload queue a frame carries (queued mesh and instance buffer
                                     updates); the larger of it and the queue the window holds at the call is used
                                     (0: that queue) */
    /* Since the 0.41.0 review, in what were reserved[0] to [2]: */
    uint32_t flags;               /* BTBH_GPU_SCENE_FRAME_COPIES_*; 0: none */
    uint32_t canvas_vertex_count; /* the most vertices a canvas present uploads (btbh_gpu_window_canvas_present's
                                     vertex_count); 0: the canvas's buffers as they are */
    uint32_t particle_shadow;     /* the frames' BTBHGPUSceneLighting.particle_shadow (a frame that draws no lit
                                     particle makes no map, so its first that does would make it): the particle
                                     transmittance map's; 0: the map as it is */
    uint32_t reserved[1];         /* 0 */
} BTBHGPUSceneFrameCopiesDesc;
/* BTBHGPUSceneFrameCopiesDesc.flags (since the 0.41.0 review). TEMPORAL_MOTIONS: the frames pass
   post->temporal_instance_motions; honoured when the window's frames upload motions, that is when its last prewarm or
   frame into the window ran FSR 3 (BTBHGPUSceneReport.upscale_mode BTBH_GPU_SCENE_UPSCALE_FSR3): their upload then
   carries instance_count motions (16 bytes each) and the scene has a motion buffer, both made and copied here. Under
   the phone TAAU (which reads the motions on the CPU and uploads none), FSR 1 (FSR 3 asked for, not running) or
   LINEAR, and before any prewarm or frame, the flag makes nothing and costs nothing, so a game may set it whenever it
   passes motions. OMNI_SHADOW: the frames light an omni shadow
   (BTBHGPUSceneLighting.spot_shadow_is_omni with the spot's shadow on), perhaps not from the first: its cube map is
   made here (where the device can) and copied. */
#define BTBH_GPU_SCENE_FRAME_COPIES_TEMPORAL_MOTIONS 0x1u
#define BTBH_GPU_SCENE_FRAME_COPIES_OMNI_SHADOW 0x2u
/* Makes, at load, the copies of the scene's per-frame resources that SDL makes in the first frames after it (since
   0.41.0, for Be The Bullet Hell v2's first frames after its load screen). Each frame writes its depth target, the
   shadow maps it draws, the particle transmittance maps, its upload transfer buffer and its instance, bone and motion
   buffers with SDL's cycle: while an earlier frame still runs on the GPU, SDL makes another copy of each, so the
   frames after a load (2 or 3 in flight) each made one: on Vulkan a new memory block when SDL has no room (on an
   Adreno 650 frame 1 took a 64 MiB block for the depth target's copy, frames 2 and 3 a transfer buffer each, 15 to 30
   ms an allocation). BTBH_GPU_LOG_LOADS=2 names those (purpose=cycle).
   Call it on the load screen after btbh_gpu_window_scene_prewarm (whose targets it copies: at that render size and
   those settings), before the scene's frames; one call is enough. It first makes what the frames would make or grow:
   the upload buffers a frame of desc's instances, bones and (BTBH_GPU_SCENE_FRAME_COPIES_TEMPORAL_MOTIONS) motions
   needs with extra_upload_bytes or the window's upload queue now (the larger) after them, the motion buffer, the
   canvas's vertex buffer and its transfer buffer for canvas_vertex_count vertices, the particle transmittance map
   (particle_shadow, with the sun's map) and the omni shadow map (BTBH_GPU_SCENE_FRAME_COPIES_OMNI_SHADOW): as the
   frames size them, never smaller than they are. Then it writes each resource with cycle in one command buffer, which
   it submits and waits for, the scene's frames_in_flight + 1 times and the canvas's frames_in_flight times (on Metal
   frames_in_flight + 1 times): SDL then holds that many copies of each, all free, and the frames take them instead of
   making their own. (Why one more for the scene's: a frame records the scene before the canvas's swapchain acquire
   waits for the frame frames_in_flight before it, so on a GPU-bound device it writes a copy while the
   frames_in_flight before it still hold theirs; the canvas writes its buffers after that wait, which on Vulkan and
   D3D12 takes the oldest frame's copies back and on Metal doesn't. 0.41.0 before its review wrote the scene's
   frames_in_flight times, and such a frame made the last copy itself.) Copies SDL already holds are taken, not made
   again, so a second call with the same desc makes nothing. On Metal SDL takes copies back only at a submit or a
   device wait, not at a fence wait, so there the call also waits for the device to go idle (the work other threads
   submitted included); the Metal path (since the 0.41.0 review) is reasoned from SDL's Metal backend and not yet
   verified on a Mac.
   Covered: the scene's depth target, its shadow maps (the primary and the secondary sun's, the spot's or the omni map,
   a view's own two), the particle transmittance maps (the scene's, a view's own when it exists), the upload transfer
   buffer, the instance, bone and motion buffers, and the canvas's vertex and transfer buffers (when the window has
   its canvas: a scene prewarm makes it when it finds the canvas's shaders, else the first canvas present does; a
   present that releases a prewarmed canvas, made for other shaders, takes its copies with it). The copies go with
   their resource (a resize or a settings change that makes a target anew, a frame that needs bigger upload buffers
   than desc said).
   Not covered: the radiance cascades' targets, the volumes' transfer buffers (four take turns), a render into a
   target's own runtime, a view's own maps not made yet, the canvas's render targets, the upload queue's destination
   buffers (a queued update with cycle, a custom mesh's, is copied by SDL in the frame that carries it; its bytes ride
   in the frame's transfer, which is covered), and uploads outside the frame's transfer (the staging pool's chunks:
   btbh_gpu_window_staging_reserve; an upload's buffer of its own).
   The copies hold nothing a frame reads (each frame writes them first): the shadow maps a frame keeps over several
   frames are drawn again by the next frame. The frames are the same to the byte with or without it.
   copied_resources (NULL: not written): how many of the scene's and the canvas's resources it wrote (0 until a frame,
   a prewarm or this call made them). BTBH_GPU_OK; BTBH_GPU_INVALID_ARGUMENT, with nothing done, for a NULL window or
   desc, a window not claimed, a device NULL or shut down, a window without its scene yet (no prewarm, no present), a
   scene waiting for its canvas, frames_in_flight outside 1 to 3, sizes past 32 bits, a flag it doesn't know, a
   particle_shadow BTBHGPUSceneLighting refuses, or reserved not 0;
   BTBH_GPU_DEVICE_FAILURE when SDL fails (SDL's error; once it has begun writing, the retained shadow maps are drawn
   again by the next frame, as after a success). Threads: the window's. */
BTBHGPUResult btbh_gpu_window_scene_prewarm_frame_copies(
    BTBHGPUWindow *window,
    const BTBHGPUSceneFrameCopiesDesc *desc,
    uint32_t *copied_resources
);
/* Defined when btbh_gpu_window_scene_prewarm_frame_copies and BTBHGPUSceneFrameCopiesDesc exist (since 0.41.0). */
#define BTBH_GPU_HAS_SCENE_PREWARM_FRAME_COPIES 1
/* Defined when BTBHGPUSceneReport.prewarm_created_count exists (since 0.19.1). */
#define BTBH_GPU_HAS_PREWARM_CREATED_COUNT 1
// The primary directional shadow map's size in texels (256-8192 each way; by default 2048 x 2048), for
// a light-space region that isn't square. Taken at the next scene presented (the map is made anew).
uint8_t btbh_gpu_window_scene_set_directional_shadow_size(
    BTBHGPUWindow *window,
    uint32_t width,
    uint32_t height
);
/* How often the scene redraws each shadow map (public since 0.15.0; the call is older, and the Swift layer's scene
   uses it): every directional_frames frames for the primary directional (sun) map,
   secondary_directional_frames for the secondary directional map, and spot_frames for the spot or omni map. Each is
   1 to 60; 1, the default of a window that never calls this, redraws the map every frame. Returns 1, or 0 and
   changes nothing for a NULL window or a period outside 1-60. Taken from the next scene presented.
   - Between redraws a map is kept, and the scene reads it with the matrix it was drawn with, so its shadows stay
     right for what didn't move and lag a moving caster (or a moved light matrix) by up to period - 1 frames. The
     particle transmittance map (RFC 0013) is redrawn every frame, with the kept sun matrix.
   - The maps take turns: the n-th map a frame uses (in the order primary, secondary, spot; 0 for the first) is
     redrawn on the frames whose count, modulo its period, is n modulo its period. At periods 2, 2 and 1 the two
     directional maps alternate and the spot map is redrawn every frame. (Since 0.16.0, a frame of scene views counts
     a second view's own primary map right after the primary, and its own spot map right after the spot, each with
     that kind's period: btbh_gpu_window_scene_present_views.)
   - A map is redrawn whatever its period on the first frame that uses it after one that didn't, when its size
     changes, when the spot map switches between spot and omni, and after a frame whose submit failed.
   - Renders into a target: btbh_gpu_window_scene_render_to_target redraws every map each call. A target view of
     its own (btbh_gpu_window_scene_render_to_target_view, view_id 1 and up) follows these periods with its own frame
     count. */
uint8_t btbh_gpu_window_scene_set_shadow_update_periods(
    BTBHGPUWindow *window,
    uint32_t directional_frames,
    uint32_t secondary_directional_frames,
    uint32_t spot_frames
);
/* Defined when btbh_gpu_window_scene_set_shadow_update_periods is declared here (since 0.15.0; before, it was in the
   renderer's internal package header only, and a host declared it itself). */
#define BTBH_GPU_SCENE_HAS_SHADOW_UPDATE_PERIODS 1
/* Renders a scene into `target` (a render target of this window, btbh_gpu_window_render_target_create)
   apart from the window's frame, for a picture inside it (a unit's portrait). Arguments as
   btbh_gpu_window_scene_present_instances_with_visibility; the scene renders at render_width x
   render_height and is brought to the target's size: enlarged by post->upscale_mode (Lanczos or FSR 1)
   when it is smaller, else scaled bilinearly without sharpening (render it at twice the target's size
   to supersample it: it is halved exactly).
   - It is never temporal and leaves the window's temporal state alone: FSR 3 runs as FSR 1, the
     temporal_* fields of `post` are ignored, and the window's FSR 3 history, previous view-projection
     and bone palettes, retained shadow maps and radiance-cascade history are neither read nor written.
     The next frame's scene reprojects as if this one had not been drawn. Each call starts afresh
     itself (its shadow maps redrawn whatever the shadow update periods, no history of its own).
   - It has its own scene targets (at its render size), shadow maps and pipelines, made by the first
     call and kept with the window; models, meshes, textures and instance buffers are the window's.
   - Call it when no scene is waiting for its canvas: before the frame's scene present, or after its
     canvas present. It submits its own work; the canvas (or a later scene) can sample `target` in
     the same frame.
   report->drawable_width/height are the target's size. Fails with BTBH_GPU_INVALID_ARGUMENT, leaving
   the window as it was, for a texture that is not this window's render target or while a scene waits
   for its canvas. */
BTBHGPUResult btbh_gpu_window_scene_render_to_target(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneReport *report
);
/* btbh_gpu_window_scene_prewarm for btbh_gpu_window_scene_render_to_target into `target` (since 0.9.0, asked for by
   Be The Bullet Hell v2, whose first render to a target in a session, a card's live preview, stalled for 54-56 ms
   while it made that call's runtime). Makes what those renders would make the first time: their own scene runtime,
   each batch's model pipelines for these settings, their shadow maps and the cascades' and SMAA's or FXAA's
   resources, their scene targets at render_width x render_height and their post chain at the target's size. Call
   it with the target and the arguments the renders will take: they then make no shader, pipeline or target.
   - It runs btbh_gpu_window_scene_prewarm's steps with what btbh_gpu_window_scene_render_to_target does to the
     settings first (FSR 3 runs as FSR 1; a render at the target's size or bigger is scaled bilinearly), in that
     call's runtime, so the three can't drift apart. It draws nothing: the window's frames and their runtime are
     left alone, and a render to a target is the same to the byte with or without it.
   - The renders to every target of a window share one runtime: prewarm with the render size and the target size
     they will use. A render at another size makes its targets anew (the pipelines stay).
   - A second call with the same arguments makes nothing. Batches, settings and their limits are as for
     btbh_gpu_window_scene_prewarm: call it once per set of settings.
   Refusals: btbh_gpu_window_scene_prewarm's, and a target btbh_gpu_window_scene_render_to_target refuses (NULL,
   another window's, not a render target, an array), with BTBH_GPU_INVALID_ARGUMENT. On success the report holds
   drawable_width/height (the target's size), batch_count, prepared_geometry_count and upscale_mode (what the
   renders will run); its timings stay 0, and (since 0.19.1) prewarm_created_count is what the call made. */
BTBHGPUResult btbh_gpu_window_scene_prewarm_render_to_target(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_prewarm_render_to_target exists (since 0.9.0). */
#define BTBH_GPU_HAS_SCENE_RENDER_TO_TARGET_PREWARM 1

/* Target views (since 0.15.0, asked for by Be The Bullet Hell v2 for its local co-op split screen, which draws the
   second player's view into a target every frame): btbh_gpu_window_scene_render_to_target with a view, which can keep
   a runtime of its own between calls and shade only a rect of the target.
   - view_id 0: the runtime btbh_gpu_window_scene_render_to_target uses, every call afresh (its portraits).
   - view_id 1 to BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY: a runtime of the view's own, made by its first call (or its
     prewarm) and kept until btbh_gpu_window_scene_release_target_view or the window's destroy. It keeps its
     retained shadow maps and its own shadow frame count, so it follows the window's shadow update periods
     (btbh_gpu_window_scene_set_shadow_update_periods) as the window's frames do, and its radiance cascades keep their
     history (the field is reprojected from the view's last call), as the window's do from frame to frame. It is
     still never temporal: FSR 3 runs as FSR 1, as for every render to a target. A failed submit drops what it kept,
     as a failed frame does for the window's. It never reads or writes the window's runtime or another view's.
   - scissor_width and scissor_height both nonzero: only the rect (scissor_x, scissor_y, scissor_width,
     scissor_height), in the target's pixels (after mirror_horizontal's mirror, where it is set), is shaded. It is
     mapped to the render size (scaled, rounded outward)
     and every pass that writes the scene's targets or the post chain's is limited to it: the opaque, transparent and
     refraction passes, the SSAO and HBAO with their denoise and resolve (with the contact AO and the reflections),
     the distance pass, the radiance cascades' compose, bloom, the HDR composite, LUT, CAS, tilt-shift, the output
     pass, SMAA or FXAA, and FSR 1's EASU and RCAS or Lanczos at the target's size. The shadow maps are never limited,
     nor are the cascades' passes in their field; their per-pixel compute passes run whole, but stop at once where the
     depth outside the rect is the far plane's.
   - Outside the rect the target holds the clear colour (clear_red / 255 and so on, as a clear of the target stores
     it: an 8-bit UNORM target holds these bytes, an sRGB one their sRGB encoding, so clear_red 128 reads back about
     188). The passes that read their neighbours read cleared values there, so a band
     inside the rect's border differs from a render of the whole target: a seam of a few pixels where the
     anti-aliasing, CAS and FSR 1 read the clear (in the renderer's smoke 3 pixels at the render size, 19 target
     pixels when FSR 1 enlarges a half-size render), and a softer band as wide as the SSAO's, HBAO's and bloom's
     reach on screen (at 4K in the renderer's bench: 80 pixels for the HBAO, 300 for bloom, more than 8 of 255 steps
     within 57 and 152). Reflections that leave the rect find nothing there. To keep the band out of what is shown,
     grow the rect beyond it.
   Either size zero: the whole target (x and y are then ignored). reserved: zero. */
#define BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY 8u
typedef struct BTBHGPUSceneTargetView {
    uint32_t view_id;
    uint32_t scissor_x;
    uint32_t scissor_y;
    uint32_t scissor_width;
    uint32_t scissor_height;
    uint32_t reserved[3];
} BTBHGPUSceneTargetView;

/* btbh_gpu_window_scene_render_to_target into `target` with `view` (above). A NULL view is exactly
   btbh_gpu_window_scene_render_to_target, and so is view_id 0 with no rect. Arguments, timing (between frames, while
   no scene waits for its canvas) and refusals are render_to_target's, and with BTBH_GPU_INVALID_ARGUMENT, leaving the
   window as it was: a view_id over BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY, a reserved field that isn't zero, and a rect
   that doesn't fit in the target. */
BTBHGPUResult btbh_gpu_window_scene_render_to_target_view(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const float view_projection[16],
    const float camera_right[3],
    const float camera_up[3],
    const float camera_position[3],
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    const BTBHGPUSceneTargetView *view,
    BTBHGPUSceneReport *report
);
/* btbh_gpu_window_scene_prewarm_render_to_target for renders with `view`: in the view's runtime (view_id 1 and up:
   made here if it doesn't exist yet), and with what a rect needs besides. A NULL view, or view_id 0 without a rect, is
   exactly btbh_gpu_window_scene_prewarm_render_to_target; view_id 0 with a rect also makes the rect's 1x1 fill
   texture (in the target's format) in render_to_target's runtime. Refusals: its own, and those of
   btbh_gpu_window_scene_render_to_target_view for the view. */
BTBHGPUResult btbh_gpu_window_scene_prewarm_render_to_target_view(
    BTBHGPUWindow *window,
    BTBHGPUTexture *target,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    const BTBHGPUSceneTargetView *view,
    BTBHGPUSceneReport *report
);
/* Frees the runtime a target view keeps (its scene targets, shadow maps, pipelines and history); its next render makes
   it again, afresh. view_id 0 frees the runtime btbh_gpu_window_scene_render_to_target uses. A view without a runtime
   is left as it is. The window's frame, a scene waiting for its canvas included, isn't touched. A NULL window or a
   view_id over BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY returns BTBH_GPU_INVALID_ARGUMENT. */
BTBHGPUResult btbh_gpu_window_scene_release_target_view(
    BTBHGPUWindow *window,
    uint32_t view_id
);
/* Defined when BTBHGPUSceneTargetView and its three functions exist (since 0.15.0). */
#define BTBH_GPU_SCENE_HAS_TARGET_VIEWS 1

/* Scene views (since 0.16.0, RFC 0014, asked for by Be The Bullet Hell v2 for its local co-op split screen, which drew
   its second player's view into a target and laid it over the frame): one present that draws up to
   BTBH_GPU_SCENE_MAX_VIEWS cameras of the same batches and instances into the window's frame, each clipped to its half
   of it. The preparation, the upload and the post chain run once; each view draws its own geometry and its own
   screen-space passes. */
#define BTBH_GPU_SCENE_MAX_VIEWS 2u

/* BTBHGPUSceneView.flags. */
enum {
    /* A cut in this view alone (a player put elsewhere): it starts the view's histories anew, the other view's kept:
     * since 0.19.0 its volumes' (btbh_gpu_window_scene_set_volumes), and since 0.22.0 (RFC 0021 phase 2) its half-size
     * reflections' (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION). (FSR 3 over two views, RFC 0014 phase 2, isn't built: a
     * frame of two views never runs FSR 3.) */
    BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET = 1u << 0
};

/* One view of a scene presented by btbh_gpu_window_scene_present_views: a camera and the part of the frame it covers.
   144 bytes on 64-bit: view_projection 0, right 64, up 76, position 88, clip 100, visibility 112, shadow_visibility 120,
   lighting 128, flags 136, reserved 140. A zeroed view with a valid camera is the whole frame, every batch the call lets
   in and the call's lighting. */
typedef struct BTBHGPUSceneView {
    /* The camera, as btbh_gpu_window_scene_present_instances' view_projection, camera_right, camera_up and
       camera_position. */
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
    /* The view's half of the frame, in the window's drawable pixels (x right, y down from the top-left corner, before
       post->mirror_horizontal mirrors the frame): a pixel centre (x, y) is the view's where
       clip[0] * x + clip[1] * y + clip[2] >= 0. All zero: the whole frame (one view only); clip[0] and clip[1] 0 with
       clip[2] not is refused. With two views the halves should cover the frame once (the second view's clip the
       first's negated): each is widened by a quarter of a render pixel, so that no pixel is drawn by neither. A pixel
       whose centre lies within a quarter pixel of the line is drawn by both, the band by the line: none on a line
       along pixel edges, a column or row on one through pixel centres, about one pixel a row (or column) on a
       diagonal. There the nearer opaque surface shows, and the screen-space passes that write a pixel take the second
       view's; but both views' transparent and additive surfaces blend into it, and the HBAO's occlusion (which
       darkens by blending) can darken it twice. The screen-space passes' reads leave the band out: each view's
       samples come from pixels and texels it alone drew. */
    float clip[3];
    /* Per batch, 0 or 1: drawn in this view (the call's scene_visibility must let it in too). NULL: every batch the
       call's scene_visibility lets in. */
    const uint8_t *visibility;
    /* Per batch, 0 or 1: cast into this view's own sun and spot maps (below). NULL: the call's
       directional_shadow_visibility for the sun map, every batch with spot_shadow_visible for the spot map. A map two
       views share takes the call's (directional_shadow_visibility, and spot_shadow_visible alone). A batch with
       BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW still casts into no sun map. */
    const uint8_t *shadow_visibility;
    /* NULL: the call's lighting. Otherwise it is read only for:
       - directional_shadow_view_projection: the sun map's matrix. A view whose matrix equals view 0's byte for byte
         reads view 0's map; else it has a map of its own (with the sun map's size, and its own particle transmittance
         map), drawn from its own camera and shadow_visibility;
       - the spot light: spot_position_*, spot_range, spot_direction_*, spot_energy, spot_red, _green, _blue,
         spot_falloff, spot_inner_cutoff, spot_outer_cutoff, spot_occluder_shadow_strength, spot_occluder_shadow_reach,
         spot_occluder_flags, spot_occluder_ambient_share (since 0.25.0), spot_shadow_softness, spot_shadow_near and
         spot_shadow_view_projection, whose map is shared
         or the view's own by the same rule. Whether the spot casts a shadow, and whether it is omni, are the call's
         (spot_shadow_enabled, spot_shadow_is_omni). An omni map is always the call's: drawn from the call's
         omni_shadow_view_projection and spot position, and shared by the views;
       - lamp_count, lamp_core_radius, lamp_position_reach and lamp_color_energy;
       - point_light_count and point_lights.
       Every other field is the call's (the sky, the sun's direction and colour, the fill, the clouds, the fog, the
       shadows' settings): the view's isn't read. It must still be a valid lighting. */
    const BTBHGPUSceneLighting *lighting;
    uint32_t flags;      /* BTBH_GPU_SCENE_VIEW_* bits; 0 as before */
    uint32_t reserved;   /* 0 */
} BTBHGPUSceneView;

/* What one view drew (btbh_gpu_window_scene_present_views' view_reports). 32 bytes. */
typedef struct BTBHGPUSceneViewReport {
    /* Its draws in the opaque, transparent and refraction passes. */
    uint32_t primitive_draw_count;
    /* The instances of the batches it drew (each batch's instance_count, once a batch, after the host's culling and
       visibility). */
    uint32_t instance_count;
    /* The view whose sun map it read: itself, or view 0 when its matrix is view 0's. UINT32_MAX without the sun's
       shadow. */
    uint32_t sun_map;
    /* The same for the spot (or omni) map: 0 for an omni map. UINT32_MAX without the spot's shadow, and (since 0.45.1)
       when its map had no caster: the frame draws no pass for it and reads no spot shadow. */
    uint32_t spot_map;
    /* Its opaque order's sort (BTBHGPUScenePost.opaque_sort; 0 without one) and its draws' encoding, on the CPU. */
    double cpu_opaque_order_milliseconds;
    double cpu_geometry_encode_milliseconds;
} BTBHGPUSceneViewReport;

/* Presents one frame of up to BTBH_GPU_SCENE_MAX_VIEWS views of the same batches and instances, each clipped to its half
   of the frame. Arguments as btbh_gpu_window_scene_present_instances_with_visibility, with the camera replaced by views
   (view_count of them); the frame then waits for its canvas as a present's does. One view whose clip is zero and whose
   visibility, shadow_visibility and lighting are NULL draws that call's frame with the view's camera, byte for byte.
   - Once for the frame: the preparation, the upload, the shadow maps the views share, bloom, the LUT, CAS, tilt-shift
     and the output pass, SMAA or FXAA, the mirror and the upscaling. Bloom reaches across the line between the views
     (a texel of its widest level is 1/64 of the frame; a bright source on the line lifts the other half to about
     1/32 of the frame from it), and the anti-aliasing and FSR 1 a few pixels.
   - Per view, clipped to its half (each geometry pass and screen-space pass holds every view in turn): the opaque
     sort, the opaque, transparent and refraction passes, and the passes that read the camera, each keeping its
     samples to its own half: the SSAO or HBAO with their denoise and resolve (taps across the line, or in the band
     by it that both views draw, count for nothing),
     the reflections (since 0.16.1 a ray stops 1.5 render pixels inside the view's edge, up to 1.91 on a diagonal, and
     fades within 24 of the edge, which is the line widened a quarter pixel toward the other view: 1.25 to 1.66 and
     23.75 from the line; 0.16.0 faded it within 1/12 of the frame, as at the screen's edge), the distance pass and the
     HDR composite (the distance fog and the world-edge fade at each view's depth; the vignette stays centred on the
     frame). A refracting surface near the line may sample the other view's pixels as far as it displaces them.
   - Shadow maps: the secondary (fill) map is the call's, shared. A sun or spot map is shared by views whose matrices
     are equal, else each view has its own. Maps take turns under btbh_gpu_window_scene_set_shadow_update_periods: a
     view's own sun map counts right after view 0's in the order the periods use (primary, the views' own primary,
     secondary, spot, the views' own spot), so at a sun period of 2 the two sun maps are redrawn on alternate frames.
     Billboard casters face view 0's camera in a shared map and their own view's in an own map. A second view's own
     maps cost 16 MiB (a 2048 sun map), 4 MiB (the spot map) and its transmittance map.
   - With two views (or one whose clip isn't zero) the frame runs no radiance cascades (report.radiance_cascades:
     active_tier BTBH_GPU_SCENE_RC_OFF, fallback_reason BTBH_GPU_SCENE_RC_FALLBACK_VIEWS) and never FSR 3: FSR 1 runs
     instead (report.upscale_mode says BTBH_GPU_SCENE_UPSCALE_FSR1); the next frame that runs the cascades or FSR 3
     starts a new history (a refused present, or a prewarm, leaves the histories as they were).
   - Needs this release's scene vertex shaders (production_model.vert and its siblings, production_animated_model.vert:
     they write the clip distance) and production_post_view.vert beside the host's post vertex shader. With two views
     (or a clip), SPIR-V vertex shaders that don't write a clip distance are refused with BTBH_GPU_INVALID_ARGUMENT
     naming the path, as is a missing production_post_view.vert; Metal libraries aren't checked. One view with a zero
     clip draws exactly as the present does and needs neither.
   - report: the whole frame's, as the present's: its primitive_draw_count is every view's. view_reports, when not
     NULL, takes view_count entries: what each view drew (zeroed by the views' checks, and by an explicit device's lean
     refusal, which comes first: BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT, since 0.34.0; the two refusals before the views'
     checks, a NULL report and a frame Canvas2D hasn't finalized, leave them as they were).
   - Refused with BTBH_GPU_INVALID_ARGUMENT, naming the view, the window left as it was: views NULL, view_count 0 or
     above BTBH_GPU_SCENE_MAX_VIEWS; a view's view_projection, right, up or position not finite, or its view_projection
     not invertible; its clip not finite, or clip[0] and clip[1] both 0 with two views, or with clip[2] not 0 (one
     view); a visibility or shadow_visibility byte above 1; an unknown flag, or reserved not 0; a lighting the present
     would refuse; a lifted batch (height_lift with a heightfield) that would cast into a view's own sun map by its
     shadow_visibility byte, as by directional_shadow_visibility's; and every refusal of
     btbh_gpu_window_scene_present_instances_with_visibility.
   - The window's frame only: a picture in a target stays one view (btbh_gpu_window_scene_render_to_target_view). */
BTBHGPUResult btbh_gpu_window_scene_present_views(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const float *instances,
    uint32_t transient_instance_count,
    uint32_t logical_instance_count,
    const BTBHGPUSceneGeometryBatch *batches,
    const uint8_t *scene_visibility,
    const uint8_t *directional_shadow_visibility,
    uint32_t batch_count,
    uint8_t clear_red,
    uint8_t clear_green,
    uint8_t clear_blue,
    uint8_t clear_alpha,
    BTBHGPUSceneViewReport *view_reports,
    BTBHGPUSceneReport *report
);

/* btbh_gpu_window_scene_prewarm for btbh_gpu_window_scene_present_views with these views: its steps with the settings a
   frame of these views runs (no cascades and FSR 1 for two views), and besides, for two views (or a clip), the clipped
   screen-space passes' pipelines (production_post_view.vert with the SSAO's, HBAO's, distance and composite fragment
   shaders, those the settings use) and the views' own shadow maps and transmittance maps, as the present decides them
   from the views' lighting (the matrices are read only to tell which maps the views share). One view with a zero clip
   is exactly btbh_gpu_window_scene_prewarm. It draws nothing and leaves the frames' state alone (the radiance
   cascades' and FSR 3's histories, the retained shadow maps). Refusals: btbh_gpu_window_scene_prewarm's, and the views'
   as btbh_gpu_window_scene_present_views refuses them (their visibility isn't read). */
BTBHGPUResult btbh_gpu_window_scene_prewarm_views(
    BTBHGPUWindow *window,
    const char *vertex_shader_path,
    const char *animated_vertex_shader_path,
    const char *fast_shadow_vertex_shader_path,
    const char *fast_shadow_fragment_shader_path,
    const char *shadow_vertex_shader_path,
    const char *animated_shadow_vertex_shader_path,
    const char *shadow_fragment_shader_path,
    const char *fragment_shader_path,
    const char *unshadowed_fragment_shader_path,
    const char *post_vertex_shader_path,
    const char *post_fragment_shader_path,
    BTBHGPUShaderFormat shader_format,
    uint32_t render_width,
    uint32_t render_height,
    const BTBHGPUSceneView *views,
    uint32_t view_count,
    const BTBHGPUSceneLighting *lighting,
    const BTBHGPUScenePost *post,
    const BTBHGPUSceneGeometryBatch *batches,
    uint32_t batch_count,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_present_views, btbh_gpu_window_scene_prewarm_views and their structs exist (since
   0.16.0). */
#define BTBH_GPU_SCENE_HAS_VIEWS 1

/* Screen-space distortion (RFC 0018, since 0.18.0, asked for by Be The Bullet Hell v2): rings, discs and strips placed in
   the world for one frame bend the scene behind them (shockwaves, heat haze, lensing orbs). They are drawn into an
   offset field at half the render size, and the HDR composite shows the scene displaced by it, before the grading, the
   tone map, the anti-aliasing and the upscaling (HDR output reads the displaced picture). The canvas (the UI) is never
   displaced. A frame that draws no source is the same to the byte as without this. */

/* The most sources btbh_gpu_window_scene_set_distortion takes for one frame. */
#define BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES 240u

/* BTBHGPUSceneDistortionSource.shape. r is a point's distance from position in the shape's plane (world units); for a
   strip, from the segment between position and end. */
typedef enum BTBHGPUSceneDistortionShape {
    BTBH_GPU_SCENE_DISTORTION_RING = 0,    /* a band `width` wide whose middle lies `radius` from position */
    BTBH_GPU_SCENE_DISTORTION_DISC = 1,    /* a disc of `radius`: a blob, a lens */
    BTBH_GPU_SCENE_DISTORTION_STRIP = 2,   /* a capsule reaching `radius` each side of the segment position-end */
    BTBH_GPU_SCENE_DISTORTION_SHAPE_COUNT = 3
} BTBHGPUSceneDistortionShape;

/* BTBHGPUSceneDistortionSource.mode. */
typedef enum BTBHGPUSceneDistortionMode {
    /* The scene moves along the shape's outward direction on screen (away from position, or from the strip's segment):
       strength above 0 pushes it out (a disc magnifies, a ring's band bulges outward), below 0 pulls it in (a disc
       pinches). With x = (r - radius) / (width / 2) for a ring and u = r / radius for a disc or a strip, the
       displacement is strength * (1 - x^2)^2 * min(1, 2r / width) for a ring (|x| < 1) and
       strength * 3.4938562 * u * (1 - u^2)^2 for a disc or a strip (u < 1: 0 at the centre and the edge, strength at
       u = 0.447); nothing outside. */
    BTBH_GPU_SCENE_DISTORTION_PUSH = 0,
    /* Heat haze: the scene shimmers by an animated noise, strength * envelope * (N_x, N_y) on screen (x right, y up),
       each N a value noise in -1..1 over the shape's plane, haze_scale cells per world unit, drifting at haze_speed
       cells per second up the screen (a strip: along its segment), two octaves. The envelope is (1 - x^2)^2 *
       min(1, 2r / width) for a ring and (1 - u^2)^2 for a disc or a strip. */
    BTBH_GPU_SCENE_DISTORTION_HAZE = 1,
    BTBH_GPU_SCENE_DISTORTION_MODE_COUNT = 2
} BTBHGPUSceneDistortionMode;

/* BTBHGPUSceneDistortionSource.flags. */
enum {
    /* The shape lies in the world's x-z plane at its height: a ring on the ground, an ellipse under a tilted camera (its
       axes: the camera's right laid flat, and across it, up the screen; a strip: across its segment, horizontal).
       Without it the shape faces the camera: a ring or a disc lies in the camera's plane (right and up) through
       position, a circle on screen, and a strip is a ribbon about its segment, across it and the camera's view. */
    BTBH_GPU_SCENE_DISTORTION_FLAT = 1u << 0,
    /* (Since 0.32.0, RFC 0018 phase 2.) With FLAT: the shape lies on the window's distortion lift
       (btbh_gpu_window_scene_set_distortion_lift) instead of a level plane. Each point of it sits at the lift's surface
       under it plus the shape's own height: position[1] (and a strip's end[1]) is read as the height over the surface
       (a stomp's ring 0.15 over the street: position[1] = 0.15, whatever the street's height), and the shape's axes,
       radius, width and profile stay in the x-z plane as FLAT lays them. Without a lift set the source draws as
       without this flag, to the byte (position[1] is then the plane's height, as the surface is taken as 0). Without
       FLAT it is refused (a facing shape doesn't lie on the ground: give its position's height yourself). */
    BTBH_GPU_SCENE_DISTORTION_LIFT = 1u << 1
};

/* One distortion source for one frame. 64 bytes on 64-bit (no pointers): position 0, radius 12, end 16, width 28,
   strength 32, chroma 36, haze_scale 40, haze_speed 44, shape 48, mode 52, flags 56, reserved 60. A zeroed source draws
   nothing (its radius and strength are 0). shape and mode are uint32_t, so the layout never depends on an enum's size. */
typedef struct BTBHGPUSceneDistortionSource {
    float position[3];   /* world: the centre (RING, DISC), or the strip's first end */
    float radius;        /* world units: RING to the band's middle, DISC its radius, STRIP its half-width. 0: nothing */
    float end[3];        /* world: the strip's second end. 0 for RING and DISC */
    float width;         /* world units: RING the band's whole width (0: nothing). 0 for DISC and STRIP */
    /* The largest displacement, in pixels of a frame 1080 pixels high: strength / 1080 of the frame's height, so it
       reads the same at any resolution and render scale (12: 12 px at 1080p, 24 at 2160, 8.9 on the Deck's 800 lines).
       PUSH: signed, as above. HAZE: the largest along each axis (its sign is ignored). 0: nothing.
       A PUSH source's displacement is clamped so that no colour's picture folds over itself anywhere on the shape (red's
       too, at 1 + 0.35 * chroma times it), from the shape's projection where it is thinnest and most slanted on screen
       (so the far side of a large flat shape counts): about 0.26 of a facing disc's or strip's radius on screen and 0.29
       of a ring's width without chroma (0.32 of the radius pulling a disc in), less with chroma and for a flat shape
       under a tilted camera. The sources' displacements add up, and their sum is clamped to 64 pixels of a 1080-line
       frame. */
    float strength;
    /* 0..1: red displaced by 1 + 0.35 * chroma times the displacement, blue by 1 - 0.35 * chroma, so colours part along
       the bend (as REFRACT's dispersion). 0: none. Where sources overlap, their chroma is averaged by displacement. */
    float chroma;
    float haze_scale;    /* HAZE: noise cells per world unit (0: 1). 0 for PUSH */
    /* HAZE: cells per second the noise drifts (0: still). The drift is time_seconds times this, so a speed changed
       between frames moves the pattern at once (keep a source's speed, and ease its strength). 0 for PUSH */
    float haze_speed;
    uint32_t shape;      /* BTBHGPUSceneDistortionShape */
    uint32_t mode;       /* BTBHGPUSceneDistortionMode */
    uint32_t flags;      /* BTBH_GPU_SCENE_DISTORTION_* bits; 0: facing the camera */
    uint32_t reserved;   /* 0 */
} BTBHGPUSceneDistortionSource;

/* Sets the distortion sources of the window's next scene present (btbh_gpu_window_scene_present_instances,
   _with_visibility or btbh_gpu_window_scene_present_views). They are copied at the call. That present takes them and
   forgets them, drawn or not: the one after draws none unless this is called again.
   - A second call before the present replaces the first; source_count 0 clears them. A present refused before it
     begins (its arguments, batches, views or cameras invalid, or a scene waiting for its canvas) leaves them set; one
     that fails later has taken them.
   - They are drawn only when the present's post has BTBH_GPU_SCENE_POST_DISTORTION, and not in the radiance cascades'
     debug views. Renders into targets and prewarms neither draw nor take them.
   - A source is skipped (not drawn, not counted) when its radius or its strength is 0, or a ring's width is 0. In each
     view it is drawn when its bounds meet the view's frustum and its half of the frame (present_views), projected with
     the view's camera and clipped to its half; a PUSH source whose centre is behind the camera isn't drawn. A frame
     whose sources all draw nothing is as without them, to the byte.
     With two views (btbh_gpu_window_scene_present_views), the displacement fades to nothing within 8 render pixels of a
     view's edge (from 2.5 to 3.3 pixels from it), and no displaced read crosses it.
   - Where FSR 3 runs, displaced pixels are marked in its reactive mask by refraction's rule: min(1, the length of the
     displacement the pixel shows (the sources' summed and clamped) / 6 render pixels) times
     post->temporal_reactive_scale. The motion vectors stay the scene's.
   - time_seconds is the haze's clock: any steadily growing seconds (a game's time, stopped with its pause). Each
     source's drift (time_seconds times haze_speed) is wrapped on the CPU in double precision, but the clock itself is a
     float: past about 36 hours (2^17 s) its steps pass a 60 Hz frame and the haze moves in steps. A game that runs
     longer restarts its clock (the haze then jumps once).
   - Needs production_distortion.vert, production_distortion.frag, production_hdr_composite_distort.frag and
     production_hdr_composite_distort_reactive.frag beside the present's post fragment shader. A frame that draws a
     source without them fails with BTBH_GPU_INVALID_ARGUMENT, naming the file; so does a prewarm with the flag.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, and nothing is kept (the next present draws none):
     - a NULL window; sources NULL with a source_count above 0; a source_count above
       BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES;
     - time_seconds not finite;
     - a source with a field that isn't finite; radius, width or haze_scale below 0; chroma outside 0..1; an unknown
       shape, mode or flag; BTBH_GPU_SCENE_DISTORTION_LIFT without FLAT (since 0.32.0); reserved not 0; a field its
       shape or mode doesn't use that isn't 0 (end for RING and DISC, width for DISC and STRIP, haze_scale and
       haze_speed for PUSH).
     report may be NULL. Otherwise only its result and message are written; a refusal's message names the source and
     the field.
   Call it on the thread that presents, at any time between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_distortion(
    BTBHGPUWindow *window,
    const BTBHGPUSceneDistortionSource *sources,
    uint32_t source_count,
    float time_seconds,
    BTBHGPUSceneReport *report
);

/* Defined when btbh_gpu_window_scene_set_distortion, BTBHGPUSceneDistortionSource, its enums,
   BTBH_GPU_SCENE_POST_DISTORTION and BTBHGPUSceneReport.distortion_sources_drawn exist (since 0.18.0). */
#define BTBH_GPU_SCENE_HAS_DISTORTION 1

/* Sets the window's distortion lift (RFC 0018 phase 2, since 0.32.0, asked for by Be The Bullet Hell v2 for its stomp
   rings on uneven streets): the heightfield that the sources with BTBH_GPU_SCENE_DISTORTION_LIFT lie on. `lift` is a
   BTBHGPUSceneHeightLift as a lifted batch takes it (give the one the ground is drawn with): the surface is
   y = height_scale * h(u, v) + height_offset, h read bilinearly from the heightfield
   (btbh_gpu_window_heightfield_create) with clamped edges at u = x * world_to_uv[0] + world_to_uv[2],
   v = z * world_to_uv[1] + world_to_uv[3], and the point
   (x, y, z) of a lifted source's FLAT shape is drawn at (x, y + the surface's height there, z). The struct is copied at
   the call and the heightfield borrowed (btbh_gpu_texture_destroy of it clears the lift); the setting stays until the
   next call, for every scene present and prewarm. NULL, or a heightfield NULL, clears it. It is the distortion's own:
   the volume anchor (btbh_gpu_window_scene_set_volume_anchor) and the batches' lifts are set apart.
   - Each frame, the heightfield's samples under a lifted source's bounds (a ring's or a disc's square of radius
     (+ width / 2) about position, a strip's box) are surveyed on the CPU, up to 4,096 of them (past that the source is
     drawn as on uneven ground):
     - Where they are all the same (level ground: a street, a plaza), the source is drawn as without the flag with
       position[1] and end[1] raised by the lift there, to the byte: a flat lift at 0 draws the unflagged frame.
     - Elsewhere it is drawn as a grid of 16 x 16 cells over its bounds instead of one quad, each vertex lifted at its
       own x and z on the GPU (production_distortion_lift.vert): the shape follows the surface as a lifted mesh with
       vertices that far apart would (a ring 10 units across has one every 0.73 units), the surface linear across each
       triangle. A PUSH source's outward direction is taken on the surface as it lies on screen; the haze's noise stays
       in the shape's plane coordinates.
     - The fold clamp (a PUSH source's) is one strength for the whole source in a view, the least of: the plane's, as
       without the lift (at the lifted height); and, wherever the slope makes the surface thinner on screen than the
       plane there, every heightfield cell under the shape's band (bounds over all the slopes the bilinear surface takes
       in the cell) and every grid triangle under it (the surface the GPU draws), each taken at its middle. So the
       picture doesn't fold on the lift's surface at the heightfield's resolution, nor on the grid's triangles (within
       the clamp's margin); on level ground the clamp is the plane's (to the bit for rings and discs, within rounding
       for a rising strip). A steep place dims the whole shape, to nothing where the ground under its band turns
       edge-on to the camera (a slope as steep as the line of sight). Not covered: the push's direction turning from
       one grid triangle to the next where the ground creases between them (a seam); ground folded over on screen (a
       crest hiding part of the band), whose hidden part still draws; and, under a shape wider than 64 samples each way
       (past 4,096 cells), the cells (the triangles still count).
     - Its bounds (the culling by the views' frustums and halves) are lifted by the lowest and highest lift there.
     - No depth test, as without the lift: where the ground hides part of the shape on screen (a ridge before a valley)
       every layer of it draws.
   - Scene views, FSR 3's reactive mask, the sum's clamp, the report and the debug view are as without the lift: lifted
     sources draw into the same field.
   - A frame that draws a source on the grid needs production_distortion_lift.vert beside the post vertex shader, and a
     prewarm with BTBH_GPU_SCENE_POST_DISTORTION while a lift is set makes its pipeline (set the lift before the
     prewarm). A present or prewarm that would draw with it missing fails with BTBH_GPU_INVALID_ARGUMENT, naming it;
     frames whose lifted sources all lie on level ground don't need it.
   - Cost: nothing for a source without the flag. With it, the survey on the CPU and, on uneven ground, the clamp in
     each view (the grid's 289 lifted vertices and the cells under the band): about 23-33 microseconds a source and
     view for rings and discs of v2's size on the renderer's Windows PC, at most about 280 at the 4,096-cell limit.
     Past the limit (a shape wider than 64 samples each way) the cells are skipped: the cost falls off a cliff, and so
     does the clamp's cover of narrow features (see above). On the GPU 1,536 vertices a source on the grid instead of
     6, each with one bilinear read, and the same fill.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the lift it had (as btbh_gpu_window_scene_set_volume_anchor): a
     NULL window; a heightfield that isn't one (btbh_gpu_window_heightfield_create) or is another window's; a lift its
     own checks refuse (BTBHGPUSceneHeightLift: flags beyond BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS, which changes
     nothing here; reserved not 0; world_to_uv, height_scale or height_offset not finite; a world_to_uv scale of 0).
     report may be NULL; otherwise only its result and message are written.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_distortion_lift(
    BTBHGPUWindow *window,
    const BTBHGPUSceneHeightLift *lift,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_set_distortion_lift and BTBH_GPU_SCENE_DISTORTION_LIFT exist (since 0.32.0). */
#define BTBH_GPU_SCENE_HAS_DISTORTION_LIFT 1

/* A cover laid by facing (RFC 0020, since 0.18.0, asked for by Be The Bullet Hell v2 for its biomes): snow, sand or mud
   on whatever faces up, with a noisy edge, on the batches that ask for it. The window keeps two layers
   (btbh_gpu_window_scene_set_cover); a batch takes one by BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 or _COVER_1. Where
   it lies it replaces the surface's albedo, roughness, metalness, occlusion and normal by its own, before the
   lighting, so the reflections, the ambient occlusion and the radiance cascades see it as they see the surface. It is
   worked out from the world position and the normal alone: no texture, no pass. A covered batch draws with the cover
   variant of the scene fragment shader (btbh_gpu_window_scene_set_cover); a window that never sets a layer, or a batch
   without the bits, draws byte for byte as before, with the shaders it had.

   What a layer does, at a fragment of a batch that takes it (angles in degrees; slopes from level: 0 a face looking
   straight up, 90 a wall, 180 a face looking straight down):
   - the slope theta it reads is that of the vertex normal turned to the side seen, leaning toward the shading normal
     (the normal map's, the world detail's and the procedural detail's tilts) by normal_influence;
   - N, in -1..1, is value noise over the flat world x and z times noise_scale: two octaves (the second at 2.03 times
     the first's frequency, half as strong, fading out where its cells shrink under two pixels; COARSE: the first
     alone); 0 when edge_noise_degrees is 0;
   - the cover reaches theta_max = amount x slope_degrees + edge_noise_degrees x min(1, 4 x amount) x N (the noise's
     reach grows with the amount up to 0.25, so a thin cover thins out to nothing), and lies by
     c = saturate((theta_max - theta) / edge_degrees), shaped by the pattern's edge (SNOW smoothstep(0.3, 0.7, c),
     SAND c, MUD smoothstep(0.15, 0.55, c)). Where an octave fades, its share of N is taken as a box of the same spread
     and c as the edge's average over it, so a face far away has the coverage it averages to near by (a thin cover's
     far level faces as patchy as its near ones, not solid);
   - by c, the albedo moves to color (times 1 + grain x N: SNOW 0.04, SAND 0.10, MUD 0.15), the roughness to the
     layer's (MUD: down to 0.12 in its puddles, where N is low, the more so with BTBHGPUSceneLighting.surface_wetness,
     and by their share of the ground where the noise fades; with edge_noise_degrees 0, no puddles),
     the metalness to 0, the occlusion to 1, a glass detail's reflectance to a dielectric's, and the normal to the
     vertex normal tilted by the cover's own relief (bump: SNOW soft lumps from the first octave, SAND a fine grain
     from the second, MUD both; COARSE or bump 0: none); a see-through batch's alpha rises to c (snow on a glass roof
     is opaque);
   - the emission stays, and so do shadows, depth, coverage and motion. The radiance cascades' material sources (an
     unlit batch's colour projected from above) don't take it;
   - past the farthest it can reach (amount x slope_degrees + the noise's reach) a face is left as it is, and costs
     next to nothing (walls under a roof's snow). */

/* How many layers a window keeps. */
#define BTBH_GPU_SCENE_COVER_LAYER_COUNT 2u

/* BTBHGPUSceneCoverLayer.pattern: the cover's edge and relief. */
typedef enum BTBHGPUSceneCoverPattern {
    BTBH_GPU_SCENE_COVER_SNOW = 0,   /* a crisp edge, soft lumps; roughness 0 means 0.85 */
    BTBH_GPU_SCENE_COVER_SAND = 1,   /* a soft edge that thins into a dusting, a fine grain; roughness 0 means 0.95 */
    /* a blotchy edge, glossy puddles where the noise is low (glossier with BTBHGPUSceneLighting.surface_wetness);
       roughness 0 means 0.55 */
    BTBH_GPU_SCENE_COVER_MUD = 2,
    BTBH_GPU_SCENE_COVER_PATTERN_COUNT = 3
} BTBHGPUSceneCoverPattern;

/* BTBHGPUSceneCoverLayer.flags. */
enum {
    /* One octave of noise and no relief (bump is ignored): about half the cost, for a Deck-class preset. */
    BTBH_GPU_SCENE_COVER_LAYER_COARSE = 1u << 0,
    /* Since 0.19.1 (asked for by Be The Bullet Hell v2): the layer's colour is multiplied by each batch's colour factor
       (BTBHGPUSceneGeometryBatch.albedo_red, _green and _blue over 255, the factor the scene shader multiplies the
       batch's albedo by), so one layer follows each surface's tint (a biome's mood) instead of the host scaling the
       layer per frame. The instance's and the vertices' colours don't tint it, nor does the albedo texture. A batch
       whose factor is white (255, 255, 255) draws as without the flag. Draws with the same cover variants and
       pipelines; needs this release's cover shaders (older ones ignore the flag and draw the layer's own colour). */
    BTBH_GPU_SCENE_COVER_LAYER_BATCH_TINT = 1u << 1
};

/* One cover layer. 64 bytes, no pointer (the same on 32-bit): color 0, amount 12, slope_degrees 16, edge_degrees 20,
   edge_noise_degrees 24, noise_scale 28, roughness 32, bump 36, normal_influence 40, base_height 44, base_fade 48,
   wind 52, pattern 60, flags 61, reserved 62. A zeroed layer lays nothing (its amount is 0). */
typedef struct BTBHGPUSceneCoverLayer {
    float color[3];             /* linear albedo, each 0..1 */
    /* 0..1. 0: nothing (the layer is off). Above it, faces up to amount x slope_degrees from level take it: patches on
       level faces near 0.1, every level face by about 0.3, steep roofs near 1. */
    float amount;
    float slope_degrees;        /* the steepest slope it holds at amount 1, 0..90; 0 means 60 */
    float edge_degrees;         /* the slopes over which it thins out past that, 0..90; 0 means 8 */
    /* How far the noise moves the edge either way, 0..90 degrees of slope (scaled down below amount 0.25). 0: a clean
       line, and no noise is worked out (the cheapest; no grain, and MUD has no puddles). On level faces under a thin
       cover it is what breaks the cover into patches. */
    float edge_noise_degrees;
    float noise_scale;          /* noise cells per world unit, 0 or more; 0 means 1 */
    float roughness;            /* 0..1; 0: the pattern's */
    float bump;                 /* 0..1: its own relief's strength (0: flat, and no gradient is worked out) */
    /* 0..1: how far the surface's normal map, world detail and procedural detail tilt the slope the cover reads (snow
       caught in roof tiles' ridges). 0: the vertex normal alone. */
    float normal_influence;
    /* RFC 0020 phase 2 (not in this release; refused unless 0): below base_height (world y), every face takes the
       layer, walls and undersides too, fading out over base_fade above it: mud splashed up a wall's foot, a flood's
       line, sand drifted against walls. */
    float base_height;
    float base_fade;
    /* RFC 0020 phase 2 (not in this release; refused unless 0): the wind, x and z, its length 0..1: faces turned into
       it hold the layer steeper, and SAND's ripples lie across it. */
    float wind[2];
    uint8_t pattern;            /* BTBHGPUSceneCoverPattern */
    uint8_t flags;              /* BTBH_GPU_SCENE_COVER_LAYER_* bits */
    uint8_t reserved[2];        /* 0 */
} BTBHGPUSceneCoverLayer;

/* The window's cover (btbh_gpu_window_scene_set_cover). 136 bytes, no pointer: layers 0 and 64, flags 128, reserved
   132. */
typedef struct BTBHGPUSceneCover {
    BTBHGPUSceneCoverLayer layers[BTBH_GPU_SCENE_COVER_LAYER_COUNT];
    uint32_t flags;             /* 0 */
    uint32_t reserved;          /* 0 */
} BTBHGPUSceneCover;

/* Sets the cover the window's following scene presents draw (present_instances, _with_visibility, present_views,
   render_to_target and its target views). It is copied at the call and kept until the next call; NULL clears it.
   - A layer whose amount is 0 is off: the batches that take it draw as without the bit, to the byte, with the shaders
     and pipelines they have without it.
   - A batch whose layer is on, and a BTBH_GPU_SCENE_SURFACE_ICE batch, draw with the cover variant of the scene
     fragment shader the frame's shadows and cascades pick, a file beside the host's fragment shader:
     production_model_cover.frag or its _2d_shadows, _unshadowed, _rc, _rc_2d_shadows or _rc_unshadowed sibling (.spv
     or .metallib, of this release; the shaders without the cover don't change). A present that draws one where that
     file is missing (shaders from before 0.18.0) or doesn't name the cover's block (cover_color_roughness; a Metal
     library isn't read for it) fails with BTBH_GPU_INVALID_ARGUMENT, naming the file.
   - The cover variants have their own pipelines, made by the first frame that draws one or by
     btbh_gpu_window_scene_prewarm: it makes both a batch's pipelines when the batch has a cover bit (whether its layer
     is on or off then), and the cover variant's for still ice. A host that turns a layer on mid-game prewarms with the
     bits on its batches.
   - BTBH_DEBUG_COVER=1 (read at each present) draws each covered pixel's c in place of its colour, the first layer's in
     red and the second's in green, for tuning.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the setting it had:
     - a NULL window; the cover's flags or reserved not 0;
     - in a layer: a field that isn't finite; a colour, amount, roughness, bump or normal_influence outside 0..1;
       slope_degrees, edge_degrees or edge_noise_degrees outside 0..90; noise_scale below 0; a pattern at or past
       BTBH_GPU_SCENE_COVER_PATTERN_COUNT; an unknown flag; reserved not 0; base_height, base_fade or wind not 0 (phase
       2's).
     report may be NULL. Otherwise only its result and message are written; the message names the layer and the field.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_cover(
    BTBHGPUWindow *window,
    const BTBHGPUSceneCover *cover,
    BTBHGPUSceneReport *report
);

/* Defined when btbh_gpu_window_scene_set_cover, BTBHGPUSceneCover, BTBHGPUSceneCoverLayer, BTBHGPUSceneCoverPattern,
   BTBH_GPU_SCENE_COVER_LAYER_COARSE and BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0 and _1 exist (RFC 0020 phase 1, since
   0.18.0). */
#define BTBH_GPU_SCENE_HAS_COVER 1
/* Defined when BTBH_GPU_SCENE_COVER_LAYER_BATCH_TINT exists (since 0.19.1). */
#define BTBH_GPU_SCENE_HAS_COVER_BATCH_TINT 1

/* The cel look (RFC 0036 phase 1, since 0.44.0, asked for by Be The Bullet Hell v2): an opt-in toon look for the whole
   scene, set per frame. Its items, each turned on by its bit in BTBHGPUSceneCelLook.flags:
   - BANDS: the sun's diffuse light in two or three flat bands (band_shades), its shadow and the spot occluder's share
     inside the band; the fill, the spot and the lamps band their N.L with the same thresholds and keep their smooth
     falloff. Disney's retro-reflection terms are dropped. Point lights stay as they are.
   - HARD_SHADOWS: the sun's visibility (its shadow, the particles' and the clouds') thresholded at 0.5.
   - SHADOW_TINT: the diffuse light (ambient, sun, fill; not emission, not specular) takes shadow_tint in the sun's
     darkest band, toward 1 in its lit one. The band position follows the sun's direction and shadow whatever its
     energy (at 0 too), so the tint stays where it was as the sun fades out: move shadow_tint toward 1 to take it off.
   - SPECULAR: a hard highlight in place of the GGX lobe (sun, fill, spot, lamps): specular_strength times F0 where the
     lobe passes specular_threshold of its peak, only where the light reaches; since 0.45.0 (RFC 0036 decision 24)
     scaled as the lobe's peak falls on rougher surfaces, by min(1, (specular_roughness / roughness)^4): full up to
     specular_roughness (0 means 0.5, so a sixteenth at roughness 1), and 1 keeps every roughness at full strength
     (0.44.0's highlight). Strength 0 draws no highlight. Since 0.45.0 a surface's wet share (surface_wetness on the
     GROUND, FACADE, PAVING and FACADE_WEATHER details: the puddles, the wet walls) keeps the GGX lobe in proportion
     instead, so a wet street keeps its lamps' sheen at any strength, 0 too.
   - AMBIENT: the sky's light flattened toward its average (ambient_gradient) and its reflection scaled
     (ambient_reflection). The sky light is read at the band's normal (normal_detail), so ambient_gradient 1 is
     today's sky light only with normal_detail 1; below it a normal map's detail is partly lost.
   - AO_STEPS: the ambient occlusion (the HBAO's, the SSAO's and the material's) at the nearest of ao_steps levels,
     1/n .. 1, the darkest floored at 1/n (only an occlusion of 0 reads 0). ao_steps 1: every occlusion reads 1 (none,
     not off: the passes still run and cost what they did; turn them off where the look wants none).
   - RIM: a rim light on the albedo (rim_color x rim_strength, a light's energy as the sun's), where 1 - |N.V| passes
     rim_width; BTBH_GPU_SCENE_SURFACE_RIM batches keep their own rim instead. With rim_sun_energy above 0 (since
     0.45.0, decision 26) it follows the frame's sun, times min(1, BTBHGPUSceneLighting.directional_energy /
     rim_sun_energy): full from that energy up, none without a sun; 0 leaves it whatever the sun (0.44.0's).
   - GRADE: vibrance after the saturation, and with PBR Neutral its desaturation and shoulder (tone_keep_saturation,
     tone_shoulder_start: the HDR knee follows the shoulder; Reinhard and ACES ignore both, and draw as with them at 0),
     and a posterize of the display value (posterize_levels: its largest channel at the nearest of n levels 1/n .. 1,
     the darkest floored at 1/n, so only black stays black, the hue kept; before the dither, and with HDR output on the
     SDR part before the highlight lift).
   A threshold near the ends of its range (band_thresholds, specular_threshold, rim_width) keeps its edge inside 0..1:
   at 0 (or within the edge's half-width of it) a value of 0 lies wholly below the edge, at 1 a value of 1 wholly above
   it; so band_thresholds[0] 0 leaves only N.L x visibility 0 in the darkest band, and specular_threshold 0 draws the
   highlight wherever the lobe reaches past its edge.
   The shading items (all but GRADE) apply to the opaque pass's lit draws of surface NONE, GLITTER_STATIC, DISSOLVE,
   SHATTER, GLITTER and RIM drawn with the full scene files, without BTBH_GPU_SCENE_BATCH_NO_CEL, a water flow or a
   glass or lamp-lens detail (detail_parameters[3] 5 or 6). Everything else draws byte for byte as with the look off:
   transparent and refracting batches, unlit ones, WATER, PIXEL_WATER, GLINTS, ICE, the particles, FX cards; emission is
   never banded; the radiance cascades' bounce is added after the bands, unbanded. A lean frame
   (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) ignores the shading items (the lean files are unchanged); GRADE and
   AO_STEPS apply there too. A look whose flags are 0, NULL and a window that never calls the setter draw byte for byte
   as without it.
   The look draws from compile-time _cel twins (RFC 0036's decision 19), so the files a frame without it draws with
   are 0.43.0's to the byte and the look off costs nothing: the shading items from twins of the 24 full scene files
   (production_model*_cel.frag and *_cel_fade.frag; a frame whose look has a shading item draws with them the batches
   the shading items apply to, since 0.45.0 every other batch with its own file), GRADE from twins of the post tail
   (production_post_cel.frag, production_lut_cel.frag, production_tilt_shift_cel.frag and their _hdr_cel forms; a frame
   whose grading has a word not 0) and AO_STEPS from twins of the occlusion resolves (production_hbao_resolve_cel.frag,
   production_ssao_resolve_cel.frag). Changing fields within a set makes nothing; turning the shading, the grading or
   the AO steps on or off switches the frame to the other set of pipelines, which its first frame makes where missing
   (a hitch the lazy creation log names; the post tail's and the resolves' are small) unless a prewarm made them: one
   with the look set as it will be, or one with BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS, which makes both. */
enum {
    BTBH_GPU_SCENE_CEL_BANDS = 1u << 0,
    BTBH_GPU_SCENE_CEL_HARD_SHADOWS = 1u << 1,
    BTBH_GPU_SCENE_CEL_SHADOW_TINT = 1u << 2,
    BTBH_GPU_SCENE_CEL_SPECULAR = 1u << 3,
    BTBH_GPU_SCENE_CEL_AMBIENT = 1u << 4,
    BTBH_GPU_SCENE_CEL_AO_STEPS = 1u << 5,
    BTBH_GPU_SCENE_CEL_RIM = 1u << 6,
    BTBH_GPU_SCENE_CEL_GRADE = 1u << 7,
    /* RFC 0036 phase 2 (0.45.0): the ink outlines and the kaiju group's own style. Refused in this release. */
    BTBH_GPU_SCENE_CEL_INK = 1u << 8,
    BTBH_GPU_SCENE_CEL_INK_GROUP = 1u << 9
};

/* The window's cel look (btbh_gpu_window_scene_set_cel_look). 192 bytes, no pointer, the same on 32 and 64 bits:
   flags 0, band_count 4, band_thresholds 8, band_shades 16, band_softness 28, normal_detail 32, specular_threshold 36,
   specular_strength 40, shadow_tint 44, ambient_gradient 56, ambient_reflection 60, ao_steps 64, rim_color 68,
   rim_strength 80, rim_width 84, rim_softness 88, vibrance 92, tone_keep_saturation 96, tone_shoulder_start 100,
   posterize_levels 104, ink_color 108, ink_opacity 120, ink_thickness 124, ink_depth_threshold 128,
   ink_crease_degrees 132, ink_fade_start 136, ink_fade_end 140, ink_group_stencil 144, ink_group_color 148,
   ink_group_opacity 160, ink_group_thickness 164, specular_roughness 168 and rim_sun_energy 172 (since 0.45.0, in what
   was reserved[0] and [1]), reserved 176. Every float must be finite; the fields of an item whose bit is clear are
   otherwise ignored. btbh_gpu_scene_cel_look_defaults fills RFC 0036's starting set. */
typedef struct BTBHGPUSceneCelLook {
    uint32_t flags;                 /* BTBH_GPU_SCENE_CEL_* bits */
    uint32_t band_count;            /* 2 or 3; 0 means 3 */
    /* Where each brighter band starts, in N.L times the light's visibility, 0..1, ascending with three bands (two use
       band_thresholds[0] alone). */
    float band_thresholds[2];
    /* The light each band keeps, dark to lit, 0..4 (1 is today's at full light; two bands use [0] and [2]). */
    float band_shades[3];
    /* A band edge's half-width in N.L, 0..0.5; 0 means 1/32 (HARD_SHADOWS' and SPECULAR's edges too). */
    float band_softness;
    float normal_detail;            /* 0..1: 0 the vertex normal, 1 the shading normal (BANDS, AMBIENT, RIM) */
    float specular_threshold;       /* 0..1 of the lobe's peak */
    float specular_strength;        /* 0..16; 0: no specular */
    float shadow_tint[3];           /* the diffuse light's colour in the darkest band, linear, each 0..2 */
    float ambient_gradient;         /* 0..1: 0 flat (the sky light's average), 1 today's at the band's normal */
    float ambient_reflection;       /* 0..1: the sky reflection's share */
    uint32_t ao_steps;              /* 1..8 with AO_STEPS: 1 every occlusion reads 1 (passes still run), 2..8 levels */
    float rim_color[3];             /* linear, each 0..1 */
    float rim_strength;             /* 0..16, a light's energy */
    float rim_width;                /* 0..1: where 1 - |N.V| starts the rim; 0 means 0.6 */
    float rim_softness;             /* 0..0.5; 0 means 0.05 */
    float vibrance;                 /* -1..1; 0 none */
    float tone_keep_saturation;     /* 0..1: 0 PBR Neutral's desaturation, 1 none (PBR Neutral's; others ignore it) */
    float tone_shoulder_start;      /* 0..0.95: PBR Neutral's compression start, 0 means 0.76 (others ignore it) */
    uint32_t posterize_levels;      /* 0 off, 2..32 levels (1/n .. 1) */
    /* RFC 0036 phase 2 (0.45.0), not drawn in this release (finite, otherwise ignored). */
    float ink_color[3];
    float ink_opacity;
    float ink_thickness;
    float ink_depth_threshold;
    float ink_crease_degrees;
    float ink_fade_start;
    float ink_fade_end;
    uint32_t ink_group_stencil;
    float ink_group_color[3];
    float ink_group_opacity;
    float ink_group_thickness;
    /* Since 0.45.0 (RFC 0036 decisions 24 and 26; a renderer before refuses either unless 0, as reserved): */
    float specular_roughness;       /* 0..1: SPECULAR's full strength up to it; 0 means 0.5, 1 every roughness */
    float rim_sun_energy;           /* 0 or more: RIM at full strength from this sun energy; 0 whatever the sun */
    uint32_t reserved[4];           /* 0 */
} BTBHGPUSceneCelLook;

/* Sets the cel look the window's following scene presents draw (present_instances, _with_visibility, present_views,
   render_to_target and its target views; one look for every view). It is copied at the call and kept until the next
   call; NULL (or flags 0) clears it. Calling it every frame is fine; a call that turns the shading items, the grading
   or the AO steps on or off moves the following frames to the other set of pipelines (above): prewarm both
   (BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS) to switch without a hitch.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the look it had: a NULL window; an unknown flag; INK or INK_GROUP
     (phase 2's); a float that isn't finite; for an item whose bit is set, a field outside its range above (BANDS:
     band_count, band_thresholds (and their order), band_shades, band_softness, normal_detail; HARD_SHADOWS:
     band_softness; SHADOW_TINT: shadow_tint; SPECULAR: specular_threshold, specular_strength, specular_roughness,
     band_softness; AMBIENT: ambient_gradient, ambient_reflection, normal_detail; AO_STEPS: ao_steps; RIM: rim_color,
     rim_strength, rim_width, rim_softness, rim_sun_energy, normal_detail; GRADE: vibrance, tone_keep_saturation,
     tone_shoulder_start, posterize_levels); reserved not 0. report may be NULL. Otherwise only its result and message
     are written; the message names the field.
   - tone_keep_saturation and tone_shoulder_start are PBR Neutral's: a frame tone-mapped with Reinhard or ACES ignores
     them (RFC 0036's decision 21; 0.44.0's first build refused such a frame) and draws as with them at 0, so a look
     can keep them while the host switches tone mappers. Their ranges and finiteness are still checked here.
   - Needs this release's shaders, the _cel twins (above): the scene files' for the shading items
     (production_model_cel.frag and its _2d_shadows, _unshadowed, _rc, _cover and _fade siblings, which declare the
     look's words in fragment slot 3), the post tail's for GRADE (production_post_cel.frag, production_lut_cel.frag,
     production_tilt_shift_cel.frag and their _hdr_cel forms) and the occlusion resolves' for AO_STEPS
     (production_hbao_resolve_cel.frag, production_ssao_resolve_cel.frag). A missing one fails the present or prewarm
     that draws with it, naming it.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_cel_look(
    BTBHGPUWindow *window,
    const BTBHGPUSceneCelLook *look,
    BTBHGPUSceneReport *report
);

/* Fills `look` with RFC 0036's starting set (its decision 8): flags BANDS, SPECULAR, AMBIENT, AO_STEPS, RIM and GRADE;
   3 bands at 0.2 and 0.55, shades 0.35, 0.7 and 1, softness 1/32, normal detail 0.3; specular threshold 0.5, strength
   0.6, full up to roughness 0.5; shadow tint 1, 1, 1 (SHADOW_TINT and HARD_SHADOWS off: pick a tint); ambient
   gradient 0.25, reflection 0.2; 3 AO steps; rim white, strength 0.4, width 0.6, softness 0.05, whatever the sun
   (rim_sun_energy 0: the renderer doesn't know the host's sun); vibrance 0.2, keep saturation 1, shoulder 0.85 (PBR
   Neutral's; Reinhard and ACES ignore them); no posterize; the ink's fields at its starting set too
   (1.5 pixels, black, opacity 0.9, depth threshold 0.03, creases 45 degrees, fade 120 to 220), its bits clear. NULL
   is ignored. */
void btbh_gpu_scene_cel_look_defaults(BTBHGPUSceneCelLook *look);

/* RFC 0038 (since 0.47.0): how many effect volumes (BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME) a frame draws, and at what
   resolution. Each scene present weighs every instance of the effect volume batches it draws (the call's visibility
   and each view's letting the batch in): one whose box is off every view's screen is not drawn and not counted; the
   others are ranked nearest a view's camera first (ties in the batches' order, then the instances'). One whose box's
   screen rectangle covers at least half_screen_fraction of the frame (when that is above 0; a box the camera is in or
   beside counts as the whole frame) wants half resolution, any other full. The first full_max wanting full draw at
   full resolution; the rest, with those wanting half, draw at half resolution up to half_max, nearest first; the
   rest are not drawn (skipped). Nothing carries from one frame to the next: an instance near the fraction may switch
   between full and half as the camera moves.
   What it saves (RFC 0038's table): half resolution costs about a third of full on a large instance (a close inferno
   5.6 ms at full, 1.6 at half), and a frame with any instance at half pays the half pass's and the composite's fixed
   part (about 0.1 ms at 1920x1080). A small, far instance gains less at half: to cap many of them, lower half_max (the
   farthest are skipped) or full_max to 0 (all at half: ten infernos at v2's classic view 2.7 ms at full, 1.0 at
   half). */
typedef struct BTBHGPUSceneEffectVolumeBudget {
    uint32_t full_max;              /* the most instances drawn at full resolution; UINT32_MAX: no limit */
    uint32_t half_max;              /* the most drawn at half resolution after those; UINT32_MAX: no limit */
    float half_screen_fraction;     /* 0..1; 0: none by size (only over full_max) */
    uint32_t flags;                 /* 0 */
    uint32_t reserved[4];           /* 0 */
} BTBHGPUSceneEffectVolumeBudget;

/* The budget a window starts with: no limits, half resolution from 15% of the frame. */
#define BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT 0.15f

/* Sets the effect volume budget the window's following scene presents draw with (present_instances,
   _with_visibility, present_views, render_to_target and its target views). It is copied at the call and kept until
   the next call; NULL sets the defaults (btbh_gpu_scene_effect_volume_budget_defaults). Refused with
   BTBH_GPU_INVALID_ARGUMENT, keeping the budget it had: a NULL window; half_screen_fraction not finite or outside 0..1;
   flags or reserved not 0. report may be NULL; otherwise only its result and message are written. Call it on the
   thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_effect_volume_budget(
    BTBHGPUWindow *window,
    const BTBHGPUSceneEffectVolumeBudget *budget,
    BTBHGPUSceneReport *report
);

/* Fills `budget` with the defaults: full_max and half_max UINT32_MAX, half_screen_fraction
   BTBH_GPU_SCENE_EFFECT_VOLUME_HALF_SCREEN_FRACTION_DEFAULT, the rest 0. NULL is ignored. */
void btbh_gpu_scene_effect_volume_budget_defaults(BTBHGPUSceneEffectVolumeBudget *budget);

/* What the window's last scene present (or render) did with its effect volume instances, by the budget above: drawn
   at full resolution, at half, skipped over the budget, off the screen. All 0 for a frame without effect volumes and
   before the first present; a present that fails leaves its own counts or 0s. NULL arguments are ignored. */
typedef struct BTBHGPUSceneEffectVolumeStats {
    uint32_t full_count;
    uint32_t half_count;
    uint32_t skipped_count;
    uint32_t off_screen_count;
    uint32_t reserved[4];
} BTBHGPUSceneEffectVolumeStats;

void btbh_gpu_window_scene_effect_volume_stats(const BTBHGPUWindow *window, BTBHGPUSceneEffectVolumeStats *stats);

/* RFC 0039 (since 0.48.0): partly opaque media in the radiance cascades' field, such as dust, smoke, steam or fog.
   Light that crosses a texel keeps exp(-extinction x distance) of itself, whatever the medium's own brightness, so a
   cloud dims what lies behind it; lit particles (RFC 0013) take the field's light already. samples: width x height x
   2 floats, in occlusion_cascades[0].samples' order: the extinction a world unit (0: clear) and the medium's top (a
   world height: a ray piece that starts higher, on a roof, passes over it). width and height must be
   occlusion_cascades[0]'s, or a present draws without the media. Set the media before a prewarm and it makes their
   texture. Needs this release's radiance-cascade shaders: with older ones a present that runs the cascades with media
   set fails with BTBH_GPU_INVALID_ARGUMENT, naming the trace shader (SPIR-V; Metal libraries aren't checked). Cost:
   about 40 microseconds of GPU time at 64 x 64 texels, tier HIGH (RTX 3070 Ti). */
typedef struct BTBHGPUSceneRadianceCascadesMedia {
    uint32_t width;
    uint32_t height;
    const float *samples;
} BTBHGPUSceneRadianceCascadesMedia;

/* Sets the media the window's following presents and renders to targets draw with, copied at the call and kept until
   the next; NULL: none (as before, byte for byte). BTBH_GPU_INVALID_ARGUMENT, keeping what it had: a NULL window or
   samples, a size of 0 or over 1024, an extinction or top that isn't finite, an extinction below 0. report may be
   NULL. Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_radiance_cascades_media(
    BTBHGPUWindow *window,
    const BTBHGPUSceneRadianceCascadesMedia *media,
    BTBHGPUSceneReport *report
);
/* Defined when the media call and its struct exist (since 0.48.0). */
#define BTBH_GPU_SCENE_HAS_RC_MEDIA 1

/* RFC 0040 (since 0.49.0): how the radiance cascades' light gets from their resolve to the frame's pixels.
   - SMOOTH (0, the default): as before, an edge-aware filter over 3 x 3 texels of the resolve at every pixel.
   - FAST: HIGH, whose resolve is a texel a pixel already, is composed without the filter: sharper light, and no
     texture of the render size for it (8 bytes a pixel). LOW, resolved at a quarter of the size, filters the four
     texels round the pixel. Both come closer to a resolve at every pixel than SMOOTH, for less: the cascades' measured
     passes at 1920 x 1080 cost 193 microseconds instead of 438 at HIGH and 247 instead of 342 at LOW (RTX 3070 Ti).
   Shaders from before 0.49.0 draw LOW as SMOOTH does. */
typedef enum BTBHGPUSceneRadianceCascadesReconstruction {
    BTBH_GPU_SCENE_RC_RECONSTRUCTION_SMOOTH = 0,
    BTBH_GPU_SCENE_RC_RECONSTRUCTION_FAST = 1
} BTBHGPUSceneRadianceCascadesReconstruction;

/* Sets it for the window's following presents, renders to targets and prewarms, until the next call. A change at HIGH
   makes the cascades' textures anew at the next present and starts their history over, so set it once, before the
   prewarm. BTBH_GPU_INVALID_ARGUMENT, keeping what it had: a NULL window or another value. report may be NULL. Call it
   on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_radiance_cascades_reconstruction(
    BTBHGPUWindow *window,
    BTBHGPUSceneRadianceCascadesReconstruction reconstruction,
    BTBHGPUSceneReport *report
);
/* Defined when the reconstruction call and its enum exist (since 0.49.0). */
#define BTBH_GPU_SCENE_HAS_RC_RECONSTRUCTION 1

/* Wet ground that reads as wet by being dark, not by mirroring the sky (since 0.50.0, asked for by Be The Bullet Hell
   v2). It works on level faces of the GROUND and PAVING surface details (patterns 1 and 4), on top of what
   BTBHGPUSceneLighting.surface_wetness does and however wet that makes them, 0 too: a game fades it in and out with its
   rain itself. Zeroed: as before.
   - ground_darkening, 0 to 1: the ground's albedo times 1 - it, its gloss unchanged.
   - puddle_darkening, 0 to 1: the puddles' albedo times 1 - it, on top of the ground's. Linear:
     0.85 shows about 0.4 of the brightness round it on screen where the light on both is the same.
   - mirror_limit, 0 and up, 0 for none: how bright the sky, the sun (directional_*) and the fill
     (secondary_directional_*) may be as mirror images in the ground: each less than a matt surface of this albedo would
     show of the same light. It bends toward the limit and doesn't clip, so a mirror image far below it keeps nearly all
     its light. A city street's albedo is about 0.1 to 0.2. The lamps, the spot, the point lights, the cascades' light
     and the screen-space reflections aren't limited, so a soaked street (surface_wetness 1) keeps them while the sky's
     and the sun's glare is gone. It holds on a cover that lies on such ground too; the darkenings lie under it.
   The rings of BTBHGPUSceneLighting.rain take their depth from rain itself, which nothing else reads: a lower rain
   makes them shallower. */
typedef struct BTBHGPUSceneWetGround {
    float ground_darkening;
    float puddle_darkening;
    float mirror_limit;
    float reserved; /* 0 */
} BTBHGPUSceneWetGround;

/* Sets it for the window's following presents and renders to targets, copied at the call, until the next; NULL: none.
   BTBH_GPU_INVALID_ARGUMENT, keeping what it had: a NULL window, a value outside its range or not finite, reserved not
   0. No pipeline or texture depends on it, so it may change every frame. Shaders from before 0.50.0 ignore it. report
   may be NULL. Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_wet_ground(
    BTBHGPUWindow *window,
    const BTBHGPUSceneWetGround *wet_ground,
    BTBHGPUSceneReport *report
);
/* Defined when the wet ground call and its struct exist (since 0.50.0). */
#define BTBH_GPU_SCENE_HAS_WET_GROUND 1

/* A limit on how bright a surface's own light gets, pixel by pixel (since 0.52.0, asked for by Be The Bullet Hell v2): in
   HDR a body's faint lamps keep their light while its hottest stay under the display's peak. It holds for the lit batches
   with BTBH_GPU_SCENE_BATCH_FLAGS3_EMISSION_LIMIT, on all the light they give off by themselves: the emission (texture,
   colour, energy, the instance's light) and what the surface variant and the surface detail add to it (lit panes, a
   lamp's lens).
   - knee, 0 and up: a pixel whose strongest channel e is at most this keeps its light.
   - limit, above knee: what e comes near to however strong it is. Above the knee e becomes
     knee + (limit - knee) * (1 - exp(-(e - knee) / (limit - knee))), and the other channels are scaled with it, so the
     colour stays.
   Both are in the scene's values, before the exposure: divide by it for a limit on what is shown.
   The radiance cascades' source keeps the unlimited light, so the limited surface lights its surroundings as before. What
   reads the picture (bloom, the screen-space reflections) sees the limited light. Zeroed: none. */
typedef struct BTBHGPUSceneEmissionLimit {
    float knee;
    float limit;
    float reserved[2]; /* 0 */
} BTBHGPUSceneEmissionLimit;

/* Sets it for the window's following presents and renders to targets, copied at the call, until the next; NULL: none.
   BTBH_GPU_INVALID_ARGUMENT, keeping what it had: a NULL window, a knee below 0, a limit not above the knee (but both 0:
   none), a value not finite, reserved not 0. No pipeline or texture depends on it, so it may change every frame. Shaders
   from before 0.52.0 ignore it. report may be NULL. Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_emission_limit(
    BTBHGPUWindow *window,
    const BTBHGPUSceneEmissionLimit *emission_limit,
    BTBHGPUSceneReport *report
);
/* Defined when the emission limit's call, its struct and BTBH_GPU_SCENE_BATCH_FLAGS3_EMISSION_LIMIT exist (since
   0.52.0). */
#define BTBH_GPU_SCENE_HAS_EMISSION_LIMIT 1

/* Defined when btbh_gpu_window_scene_set_cel_look, btbh_gpu_scene_cel_look_defaults, BTBHGPUSceneCelLook, the
   BTBH_GPU_SCENE_CEL_* bits, BTBH_GPU_SCENE_BATCH_NO_CEL and BTBH_GPU_SCENE_PREWARM_CEL_BOTH_VARIANTS exist (RFC 0036
   phase 1, since 0.44.0). */
#define BTBH_GPU_SCENE_HAS_CEL_LOOK 1
/* Defined when BTBHGPUSceneCelLook.specular_roughness and rim_sun_energy, BTBHGPUSceneGeometryBatch.flags3 and
   BTBH_GPU_SCENE_BATCH_FLAGS3_CEL_FACE_NORMAL exist, and SPECULAR's highlight scales with the roughness and leaves a
   wet surface its GGX sheen (RFC 0036 decisions 24 to 27, since 0.45.0). A renderer before refuses a look with either
   field set (reserved not 0) and ignores flags3. */
#define BTBH_GPU_SCENE_HAS_CEL_SHADING_OPTIONS 1

/* Lit volumes (RFC 0019 phase 1, asked for by Be The Bullet Hell v2 and CHIMERA, after IO Interactive's Smolder): fog,
   height fog, media the game shapes with a texture over the world (fog of war, gas) and up to 128 small analytic volumes
   (smoke, steam, dust, explosions lit from inside), lit by the frame's sun with its shadow map, the sky, the street
   lamps and the point lights. They live in a camera-aligned froxel grid per view (QUALITY_LOW and up: lit, integrated
   front to back, its sun shadow smoothed over a few frames) or, at QUALITY_ANALYTIC, in closed form per pixel. The grid
   (and QUALITY_ANALYTIC) is laid over the opaque picture before the transparent pass: transparent batches draw over the
   volumes (or, with BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES, take them at their own depth; or, with
   BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES since 0.21.1, draw before them and take them with the ground they lie
   on), bloom and the HDR composite see them. A window that never sets them draws byte for byte as before. All lengths
   are world (render) units; a density is an extinction per unit. */

/* The most local volumes one setting holds. */
#define BTBH_GPU_SCENE_MAX_VOLUMES 128u
/* The fields one setting holds. */
#define BTBH_GPU_SCENE_VOLUME_FIELD_COUNT 2u

/* BTBHGPUSceneVolumes.quality. */
typedef enum BTBHGPUSceneVolumeQuality {
    /* Nothing (as without the call). */
    BTBH_GPU_SCENE_VOLUME_QUALITY_OFF = 0,
    /* No grid: each pixel takes the global medium and the ALONG_VIEW fields in closed form, unshadowed; local volumes and
       other fields aren't drawn (since 0.33.0, with BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS, a field without a texture is
       drawn too). Laid over the opaque picture in a pass of its own before the transparent pass, as the grid is. The
       fallback on a device without 3D RGBA16F and RGBA8 storage textures. */
    BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC = 1,
    /* The grid: 64 froxels across, 32 slices; one shadow tap; one noise octave. */
    BTBH_GPU_SCENE_VOLUME_QUALITY_LOW = 2,
    /* 96 across, 48 slices; two noise octaves. */
    BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM = 3,
    /* 160 across, 64 slices; four shadow taps; three noise octaves. */
    BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH = 4,
    BTBH_GPU_SCENE_VOLUME_QUALITY_COUNT = 5
} BTBHGPUSceneVolumeQuality;

/* BTBHGPUSceneVolumes.flags. */
enum {
    /* Each frame afresh: no history and no jitter (captures, tests, a scripted shot). */
    BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL = 1u << 0,
    /* The global medium (uniform and height fog) takes no light: its emission only. */
    BTBH_GPU_SCENE_VOLUMES_GLOBAL_UNLIT = 1u << 1,
    /* (Bit 2: refused; it was the first 0.19.0 build's composite fold, removed.) */
    /* Since 0.19.1 (asked for by Be The Bullet Hell v2): a prewarm (btbh_gpu_window_scene_prewarm, _prewarm_views) with
       the volumes set also makes the IN_VOLUMES variants' pipelines of every batch that could take them, with
       BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES or not: a lit particle not skinned, and a batch the fast unlit shader
       draws in the transparent pass. So a game that sets the bit on some draws of a kind needs no template with it.
       Presents ignore it. */
    BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES = 1u << 3,
    /* Since 0.20.0 (asked for by Be The Bullet Hell v2, whose distance haze rides the global medium): maximum_opacity
       caps the global medium alone (global_density and the height fog), as the HDR composite's fog_maximum_opacity
       caps its fog, and its in-scattered light is scaled with the cap as maximum_opacity scales light without the bit;
       the fields and the local volumes take no cap, as with maximum_opacity 0. At every quality, ANALYTIC and the
       IN_VOLUMES variants included. With maximum_opacity 0 or 1 it changes nothing: the frames, and the passes, are
       those without it. The model, along a pixel's ray up to its depth: T_g is the global medium's own transmittance
       and T_r the rest's (the fields' and the local volumes'); S_g is the global medium's light, seen through both, as
       without the bit; S_r is the rest's, seen through the rest and through the global medium's transmittance held at
       1 - maximum_opacity once it gets there; A is the global medium's opacity seen through the rest (the integral of
       T_r T_g times its extinction) and A_cap the part of A gathered while T_g is above 1 - maximum_opacity. The pixel
       takes S_r + S_g and T_r T_g short of the cap, and S_r + S_g * A_cap / A and T_r * (1 - maximum_opacity) past it:
       the global medium's light is what it sent short of the cap (with its colour averaged over all of it, as
       maximum_opacity averages it), so haze a field hides doesn't dim the haze in front of the field, and its light
       never falls with depth for a colour that doesn't change. Where the rest doesn't change over the global medium,
       A_cap / A is maximum_opacity / (1 - T_g), maximum_opacity's own rule. So the global medium alone draws as the
       bit clear would draw it alone (once it reaches the cap: dst (1 - cap) + its colour cap, the composite's capped
       fog), the rest alone as with maximum_opacity 0, and a field behind thick haze shows through it at
       1 - maximum_opacity, as the composite's fog laid over the field would leave it. QUALITY_ANALYTIC takes the
       global medium and the fields as evenly mixed along the ray, as it takes their colours. From QUALITY_LOW up the
       froxel and integrate passes run their global-cap variants (production_volume_froxel_global_cap.comp,
       production_volume_integrate_global_cap.comp); the grid's memory is the same. There a froxel holding the global
       medium stores its emission with its light per unit extinction, so with the bit that emission also stops at 65504
       a unit of opacity (Light, at btbh_gpu_window_scene_set_volumes). */
    BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL = 1u << 4,
    /* Since 0.33.0 (RFC 0030, asked for by Be The Bullet Hell v2): at QUALITY_ANALYTIC (asked, or on the DEVICE
       fallback) a field with a density, no texture and no ALONG_VIEW (a slab: mist, a storm, a ground fog) is drawn
       too, as an ALONG_VIEW field at its middle: its noise and world_rect are read once a ray, where the eye's ray
       meets y = (bottom + top) / 2, and its profile is integrated along the ray in closed form (exact for a slab
       everywhere, world_rect all 0; the noise doesn't vary along the ray, as every ALONG_VIEW field's there). With
       BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB and the window's volume anchor set it is read where the ray first meets
       the anchor's surface lifted by that middle, and the slab is the plane tilted there (RFC 0029): such a frame runs
       the analytic pass's churn variant, which carries the anchor's search. The IN_VOLUMES variants take it level, on
       the middle plane. A world_rect's walls lean along the view. It takes the sky and the unshadowed sun, as every
       field there. A field with a texture and without ALONG_VIEW stays out. From QUALITY_LOW up the bit changes
       nothing. Without it such a field isn't drawn at QUALITY_ANALYTIC, as before, and the frames are those without
       it, to the byte. With it, a frame of only such a slab at QUALITY_ANALYTIC draws instead of being empty. */
    BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS = 1u << 5,
    /* Since 0.34.0 (RFC 0030 phase 1b, asked for by Be The Bullet Hell v2, whose day ground fog runs a wake's
       CLEARS_SHARE clearing on some frames and not on others): a prewarm (btbh_gpu_window_scene_prewarm,
       _prewarm_views) with the volumes set also makes the froxel pass's variant this setting runs the other way round
       with the shares (a field's share of the lamps, btbh_gpu_window_scene_set_volume_lights, or a clearing's,
       BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE): its shares variant when the setting runs without them
       (production_volume_froxel_shares.comp, or production_volume_froxel_anchor_churn_shares.comp with a churn or an
       anchored field; their global-cap twins with BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL capping), and the pass
       it runs without them when it runs them. So one prewarm of a setting covers its frames with a share or a
       clearing's share and without: the shares are per frame, the churn, the anchor and the cap are the setting's
       (prewarm with the churn and the anchor that the frames will run set, as before). A frame that turns a churn or an
       anchor on that the prewarmed setting didn't run still makes its variant. Among them: a CLEARS_SHARE clearing with
       BTBH_GPU_SCENE_VOLUME_CHURN (a churn set, a noise_strength) that is in the setting only while it thins, or at
       density 0 otherwise (where it doesn't count): the setting without it runs no churn, so its twin is
       production_volume_froxel_shares.comp while the thinning frame runs
       production_volume_froxel_anchor_churn_shares.comp, and the other way round. At most one compute pipeline more a
       prewarm (0 where it exists; prewarm_created_count counts it), made last, after all the setting's own frames need:
       its file is needed beside the post fragment shader, and a prewarm that can't load it fails with
       BTBH_GPU_INVALID_ARGUMENT, naming it, the rest made. At QUALITY_ANALYTIC, asked or on the DEVICE fallback, the
       shares never run and the bit makes nothing: it is taken at every quality, so a host may set it on every setting.
       Presents ignore it: no frame changes, to the byte. Without it a prewarm makes what it made in 0.33.0: the variant
       the setting runs as set. Its value, 64, is also BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE's, a volume's flag
       (BTBHGPUSceneVolume.flags): that bit on the setting's flags was refused through 0.33.0 and is this one since
       0.34.0, taken without a word; set each on its own struct. */
    BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES = 1u << 6,
    /* Since 0.51.0 (asked for by CHIMERA, whose mist over water, 4 m thick, showed as horizontal stripes): media about
       as thin as the grid's slices, or thinner, draw without bands. Without it a froxel takes the medium at its slice's
       middle, and a pixel takes its slice's media as spread evenly over it, so a thin sheet seen from above comes and
       goes with where it falls among the slices. With it, from QUALITY_LOW up, a froxel takes the height fog and each
       local volume as its average over the slice (however thin), lit at the middle of what the slice holds and its
       noise read at the middle of what the volume has there, and a pixel takes the share of its slice's media that lies
       in front of it (by the slice's quarters; by its half with BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL
       capping). The fields and the clearings are still taken at the slice's middle; an IN_VOLUMES batch takes the
       averages, not the shares within a slice; the light is still one value a slice. It needs no more memory, pipelines
       or files, may change every frame and keeps the history. At QUALITY_ANALYTIC (its height fog is exact) it changes
       nothing; without it the frames are those before it, to the byte. */
    BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS = 1u << 7
};

/* BTBHGPUSceneVolume.shape. r is a point's distance from the centre in the volume's own frame (its half-axes are 1). */
typedef enum BTBHGPUSceneVolumeShape {
    BTBH_GPU_SCENE_VOLUME_ELLIPSOID = 0,  /* full inside, fading over edge_softness to 0 at the shell (r = 1) */
    BTBH_GPU_SCENE_VOLUME_BOX = 1,        /* full inside, fading over edge_softness to 0 at each face */
    /* exp(-4.5 r^2) inside the shell (r = 1 is 3 sigma), lowered by its value at the shell and scaled back to 1 at the
       centre, so it meets 0 there smoothly; edge_softness unused. */
    BTBH_GPU_SCENE_VOLUME_GAUSSIAN = 2,
    BTBH_GPU_SCENE_VOLUME_SHAPE_COUNT = 3
} BTBHGPUSceneVolumeShape;

/* BTBHGPUSceneVolume.flags. */
enum {
    BTBH_GPU_SCENE_VOLUME_UNLIT = 1u << 0,            /* no light: its emission only */
    BTBH_GPU_SCENE_VOLUME_NO_LOCAL_LIGHTS = 1u << 1,  /* the sun and the sky only (no lamps or point lights) */
    /* Inside its shape the global medium and the fields thin by (1 - w), w its shape's weight times its noise; its
       density (without CLEARS_SHARE), albedo, emission and light_scale are ignored (a clearing: the kaiju's presence, a
       vent parting mist). */
    BTBH_GPU_SCENE_VOLUME_CLEARS = 1u << 2,
    /* RFC 0019 phase 2 (its sun-ward optical depth in the particle transmittance map). Accepted; nothing more yet. */
    BTBH_GPU_SCENE_VOLUME_SUN_SHADOW = 1u << 3,
    /* RFC 0019 phase 3 (raymarched per pixel at QUALITY_HIGH). Accepted; drawn in the grid as every volume is. */
    BTBH_GPU_SCENE_VOLUME_HERO = 1u << 4,
    /* Since 0.32.0 (RFC 0029, asked for by Be The Bullet Hell v2): its noise churns with the window's volume churn
       (btbh_gpu_window_scene_set_volume_churn): its lattice turns in place as the churn's phase moves, so its pattern
       evolves without sliding (noise_offset still moves it). A CLEARS volume with it churns its ragged edge. Without a
       churn set, or without a noise_strength, it draws as without the bit. */
    BTBH_GPU_SCENE_VOLUME_CHURN = 1u << 5,
    /* Since 0.33.0 (RFC 0030, asked for by Be The Bullet Hell v2), with CLEARS (refused without it): density, 0..1, is
       the share the clearing thins. Inside its shape the global medium and the fields thin by
       1 - density * saturate(w), w its shape's weight times its noise (with CHURN, churned); several clearings'
       factors multiply, as without the bit. 1 is CLEARS without the bit, to the byte; 0 thins nothing (the volume is
       skipped, as a volume of density 0 is, and counted in volumes_culled; its half-axes are still checked). So a
       clearing can fade in place instead of shrinking. From QUALITY_LOW up, a frame whose setting has such a clearing
       with a density above 0 and below 1 (counted, even if culled: outside every view's grid) runs the froxel pass's
       shares variants (btbh_gpu_window_scene_set_volume_lights). QUALITY_ANALYTIC draws no clearing, with the bit or
       without. (A volume's flag: the same value on the setting's flags, BTBHGPUSceneVolumes.flags, is
       BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES since 0.34.0, refused before.) */
    BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE = 1u << 6
    /* (Bit 7: refused.) */
};

/* One local volume. 128 bytes, no pointer (the same on 32-bit): center 0, density 12, axis_x 16, edge_softness 28,
   axis_y 32, noise_strength 44, axis_z 48, noise_frequency 60, albedo 64, phase_g 76, emission 80, emission_falloff 92,
   noise_offset 96, light_scale 108, shape 112, flags 113, reserved16 114, source 116, reserved 120. A volume of density
   0 (and not CLEARS, or CLEARS with CLEARS_SHARE) is skipped. */
typedef struct BTBHGPUSceneVolume {
    float center[3];          /* world position */
    float density;            /* extinction at the core, >= 0 (since 0.33.0 with CLEARS_SHARE: 0..1, its share) */
    /* The half-axes (each a direction times its half-extent, world units): any orientation and scale, but with a density
       (or CLEARS) the three must span space. */
    float axis_x[3];
    float edge_softness;      /* 0..1: the share of the half-extent ELLIPSOID and BOX fade over (0: a hard edge) */
    float axis_y[3];
    /* 0..1: the noise's reach, the density times max(0, 1 + noise_strength * n), n a three-dimensional value noise in
       -1..1 (the quality's octaves) read at position * noise_frequency + noise_offset (0: none). */
    float noise_strength;
    float axis_z[3];
    float noise_frequency;    /* noise cells per world unit (0: one across the shortest half-axis) */
    float albedo[3];          /* single-scattering albedo, linear, 0..1 */
    float phase_g;            /* Henyey-Greenstein asymmetry, -0.95..0.95 (0 isotropic, above 0 forward) */
    /* The linear radiance a thick, black core shows by its own light (energy folded in), >= 0: the medium emits
       density * emission per unit length, so a thin volume glows less than a thick one. */
    float emission[3];
    float emission_falloff;   /* 0..1: the emission times 1 - emission_falloff * r (1: strongest at the core) */
    float noise_offset[3];    /* where the noise is read from, moved by the host (wind, rise, churn) */
    float light_scale;        /* scales the light it scatters, not its emission (0: 1), >= 0 (limited: see Light) */
    uint8_t shape;            /* BTBHGPUSceneVolumeShape */
    uint8_t flags;            /* BTBH_GPU_SCENE_VOLUME_* */
    uint16_t reserved16;      /* 0 */
    uint32_t source;          /* 0 (RFC 0019 phase 3: a density source) */
    uint32_t reserved[2];     /* 0 */
} BTBHGPUSceneVolume;

/* BTBHGPUSceneVolumeField.flags. */
enum {
    /* The texture is read where the eye's ray meets the plane y = anchor_height, so every point along a pixel's ray takes
       one value: the clear ground on screen is the revealed ground, and cliffs, roofs and props dim alike (fog of war).
       Without it the texture is read at each point's own x and z (a dust storm that walls off where it ends). */
    BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW = 1u << 0,
    BTBH_GPU_SCENE_VOLUME_FIELD_INVERT = 1u << 1,           /* 1 - the texel (a "revealed" texture as it is) */
    BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT = 1u << 2,            /* no light: its emission only, the game's own colour */
    BTBH_GPU_SCENE_VOLUME_FIELD_NO_LOCAL_LIGHTS = 1u << 3,  /* the sun and the sky only */
    /* Since 0.19.1 (asked for by Be The Bullet Hell v2): the density counts per unit of height a ray crosses, not per
       unit of its length (the extinction times the ray direction's |y|), so a ray takes the same from the field
       whatever its angle, as it would from a stack of horizontal sheets of the field's profile: each sheet at height y,
       dy thick, takes density * texel * profile(y) * dy of optical depth from any ray that crosses it, at bottom, top
       and the soft top alike. The fog of war then fogs the screen's top, where rays run flatter and longer, no more
       than its middle. With ALONG_VIEW the texel is still read where the ray meets anchor_height (with ANCHOR_LIFT,
       since 0.29.0, where it meets the anchor's surface). With ANCHOR_SLAB (since 0.32.0) the height is counted over
       the window's volume anchor: the extinction times |d.y - (dL/dx d.x + dL/dz d.z)|, d the ray's unit direction and
       L the anchor's lift, so a ray down to the ground takes the same from the slab on a hill's faces as on the floor. */
    BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT = 1u << 4,
    /* Since 0.29.0 (RFC 0019 phase 2, asked for by CHIMERA): with ALONG_VIEW (refused without it), the plane
       y = anchor_height is lifted by the window's volume anchor (btbh_gpu_window_scene_set_volume_anchor) as a
       BTBHGPUSceneHeightLift lifts a vertex, and the texture is read where the eye's ray first meets that surface: the
       sight edge lies on the ground at every height, not where the ray crosses one plane. Without an anchor set the
       field reads its plane, as without the bit, to the byte. */
    BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT = 1u << 5,
    /* Since 0.32.0 (RFC 0029, asked for by Be The Bullet Hell v2): bottom, top and the soft top lie over the window's
       volume anchor (btbh_gpu_window_scene_set_volume_anchor). At a point (x, y, z) the profile is read at
       y - lift(x, z), lift = height_scale * h(u, v) + height_offset, the lift the anchor gives a vertex at x, z, read
       bilinearly once a froxel (anchor_height plays no part). With a heightfield of world heights, bottom and top are
       heights over the ground: a slab that hugs the hills and sits on the valley floors. The texture and the noise are
       read as without the bit (at the point's own x, z and position; with ALONG_VIEW along the view, with ANCHOR_LIFT
       on the anchor's surface). With BY_HEIGHT the density counts the height over the anchor a ray crosses. Off the
       heightfield the lift carries its edge on (clamped) and is level there: past its last samples along x (or z) the
       slope along it is 0, the level slab at the edge's height, not tilted by the edge texels' slopes. Taken with
       or without ALONG_VIEW, ANCHOR_LIFT and BY_HEIGHT. At QUALITY_ANALYTIC (ALONG_VIEW fields only) the slab is the
       plane tilted by the anchor's slopes at the field's read point; the IN_VOLUMES variants read it level there.
       Without an anchor set the field is the level slab, to the byte. */
    BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB = 1u << 6
    /* (Bit 7: refused.) */
};

/* A medium the game shapes with a texture over the world's x and z. 112 bytes on 64-bit: texture 0, previous_texture 8,
   world_rect 16, bottom 32, top 36, top_softness 40, density 44, profile_exponent 48, albedo 52, phase_g 64, emission 68,
   anchor_height 80, noise_offset 84, noise_strength 96, noise_frequency 100, write_blend 104, channel 108, flags 109,
   light_scale_256 110 (reserved until 0.19.1). Zeroed (density 0): no field. */
typedef struct BTBHGPUSceneVolumeField {
    /* A linear RGBA8 2D texture of this window (btbh_gpu_window_texture_create_rgba8_ex, BTBH_GPU_TEXTURE_COLOR_SPACE_
       LINEAR), borrowed: btbh_gpu_texture_destroy of it drops the field from the window's setting (of
       previous_texture, only previous_texture: the field reads texture alone). Read bilinearly,
       clamped; channel picks r, g, b or a. NULL: 1 everywhere inside world_rect (all four 0: everywhere), a mist slab
       or a blizzard. */
    BTBHGPUTexture *texture;
    /* The write before texture's, of its size (RFC 0019's decision for CHIMERA: a field the game writes at 10 Hz is read
       as lerp(previous_texture, texture, write_blend), so its edges don't step). NULL: texture alone. */
    BTBHGPUTexture *previous_texture;
    float world_rect[4];      /* min x, min z, max x, max z the texture spans edge to edge; 0 outside it */
    float bottom;             /* world y the medium starts at (nothing below) */
    float top;                /* world y it reaches full density at, > bottom */
    float top_softness;       /* world units above top over which it fades to 0 (0: a hard top) */
    float density;            /* extinction at top, for a texel of 1, >= 0 */
    /* 0..8: the density climbs from bottom to top as h^profile_exponent, h = (y - bottom) / (top - bottom); 0 even through
       the slab, 1-2 top-heavy (a lid over the blocks). */
    float profile_exponent;
    float albedo[3];          /* 0..1 */
    float phase_g;            /* -0.95..0.95 */
    float emission[3];        /* as BTBHGPUSceneVolume.emission: an UNLIT field's colour, a lit field's glow */
    /* ALONG_VIEW's plane (world y); with ANCHOR_LIFT (since 0.29.0) the plane the window's volume anchor lifts (0 for a
       heightfield of world heights) */
    float anchor_height;
    float noise_offset[3];    /* the noise, as BTBHGPUSceneVolume's, read at each point's own position */
    float noise_strength;     /* 0..1 */
    float noise_frequency;    /* cells per world unit (0: 1) */
    float write_blend;        /* 0..1: how far the field has moved from previous_texture to texture (ignored without it) */
    uint8_t channel;          /* 0..3: the texel's r, g, b or a */
    uint8_t flags;            /* BTBH_GPU_SCENE_VOLUME_FIELD_* */
    /* Since 0.19.1 (was reserved, 0): scales the light the field scatters, not its emission, by light_scale_256 / 256
       (0: 1, as before; 512 twice, 64 a quarter; up to 256 times): a palette's dark albedo can light up without leaving
       0..1. The scattered light stops at its limit (btbh_gpu_window_scene_set_volumes, Light). Not refused when not 0
       (0.19.0 refused reserved unless 0): zero the field. */
    uint16_t light_scale_256;
} BTBHGPUSceneVolumeField;

/* What the window's scene presents draw as volumes (btbh_gpu_window_scene_set_volumes). 328 bytes on 64-bit: quality 0,
   flags 1, grid_width 2, grid_depth 4, global_start 6, global_ramp 7 (reserved16 until 0.19.1), near_distance 8,
   far_distance 12, slice_curve 16, temporal_blend 20,
   maximum_opacity 24, reactive_scale 28, global_albedo 32, global_density 44, global_emission 48, global_phase_g 60,
   height_density 64, height_base 68, height_falloff 72, sky_scale 76, local_light_scale 80, cascade_scale 84,
   cascade_height 88, volume_count 92, volumes 96, fields 104 and 216. Zeroed: QUALITY_OFF. */
typedef struct BTBHGPUSceneVolumes {
    uint8_t quality;            /* BTBHGPUSceneVolumeQuality */
    uint8_t flags;              /* BTBH_GPU_SCENE_VOLUMES_* */
    uint16_t grid_width;        /* froxels across, 16..256 (0: the quality's); the grid's rows follow the render aspect */
    uint16_t grid_depth;        /* slices, 8..128 (0: the quality's) */
    /* Since 0.19.1 (asked for by Be The Bullet Hell v2, so that its volumes can carry the distance haze; was
       reserved16, 0): the global medium (global_density and the height fog) starts at view depth
       far_distance * global_start / 255 and rises linearly from nothing to its full density over the next
       far_distance * global_ramp / 255 of view depth (0: at once), at every quality, ANALYTIC and the IN_VOLUMES
       variants included. Both 0: from near_distance, as before, to the byte. The fields, the local volumes and the
       height fog's dimming of the sun aren't shaped by it. The HDR composite's distance fog (BTBHGPUScenePost.fog_*)
       takes 1 - exp(-((depth - fog_start_distance) * fog_density)^2) at a view depth: the same as this with
       global_density 2 * ramp * fog_density^2, the start fog_start_distance and the ramp reaching far_distance
       (global_ramp = 255 - global_start), along the view's axis, with these limits: off the axis a ray crosses more
       of the medium, which the composite's fog doesn't count; the background takes the volumes' haze up to
       far_distance, where the composite leaves it unfogged; a surface past far_distance gains no more haze from the
       volumes, where the composite's keeps growing; and the start goes in steps of far_distance / 255, so a
       fog_start_distance between two steps isn't matched exactly. Since 0.20.0 the cap matches too: with
       BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL and maximum_opacity = fog_maximum_opacity the global medium's
       opacity stops where the composite's fog does (along the axis), and the fields stay uncapped, for a
       fog_maximum_opacity above 0. At 0 the composite draws no fog where maximum_opacity 0 caps nothing: draw no
       global medium then (global_density and height_density 0) rather than copy the 0. Not refused when not 0 (0.19.0
       refused reserved16 unless 0): zero the struct. */
    uint8_t global_start;
    uint8_t global_ramp;
    float near_distance;        /* view depth the volumes start at (0: the camera's near plane) */
    /* View depth they end at, > near_distance (required). A surface past it, and the background, take everything up to
       it. The grid's slices lie between the two: bracket the ground the camera sees. */
    float far_distance;
    float slice_curve;          /* 0..1: 0 even slices, 1 exponential (thin near the camera) */
    float temporal_blend;       /* 0..1: the new frame's share of the grid's sun visibility (0: 0.1; 1: no history) */
    /* 0..1: the most any pixel loses to the volumes, their light scaled with it (0: 1). With
       BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL (since 0.20.0) the most a pixel loses to the global medium alone
       (global_density and the height fog), the fields and the local volumes uncapped. */
    float maximum_opacity;
    float reactive_scale;       /* >= 0: FSR 3's reactive mask from the local volumes' opacity times this (0: none) */
    float global_albedo[3];     /* 0..1 */
    float global_density;       /* uniform extinction everywhere between near_distance and far_distance */
    float global_emission[3];
    float global_phase_g;       /* -0.95..0.95 */
    /* Height fog: height_density * exp(-height_falloff * (y - height_base)) more extinction, growing below height_base
       (capped at e^30 times); it dims the sun's light by its closed-form sun-ward transmittance. */
    float height_density;
    float height_base;
    float height_falloff;       /* 1 / world units, > 0 with a height_density */
    float sky_scale;            /* the sky's share of the light (0: 1), >= 0 */
    /* the lamps' and point lights' share (0: 1), >= 0; since 0.33.0 a field's times its own
       (btbh_gpu_window_scene_set_volume_lights) */
    float local_light_scale;
    float cascade_scale;        /* RFC 0019 phase 2 (the radiance cascades' share): >= 0, accepted and not read yet */
    float cascade_height;       /* RFC 0019 phase 2: >= 0, accepted and not read yet */
    uint32_t volume_count;      /* 0..BTBH_GPU_SCENE_MAX_VOLUMES */
    const BTBHGPUSceneVolume *volumes;   /* volume_count of them, copied at the call */
    BTBHGPUSceneVolumeField fields[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT];
} BTBHGPUSceneVolumes;

/* BTBHGPUSceneVolumeReport.fallback_reason. */
enum {
    BTBH_GPU_SCENE_VOLUME_FALLBACK_NONE = 0,
    BTBH_GPU_SCENE_VOLUME_FALLBACK_DEVICE = 1,         /* no 3D RGBA16F storage texture: ANALYTIC instead of the grid */
    BTBH_GPU_SCENE_VOLUME_FALLBACK_DEBUG_VIEW = 2,     /* the radiance cascades' debug views draw no volumes */
    BTBH_GPU_SCENE_VOLUME_FALLBACK_ORTHOGRAPHIC = 3,   /* a view that isn't perspective drew none */
    /* An empty frame (since 0.19.1, btbh_gpu_window_scene_set_volumes): nothing of the setting showed at the frame's
       quality, so no volume pass ran (it takes the place of ORTHOGRAPHIC where nothing could show at all). On the
       DEVICE fallback, where the ANALYTIC tier can't draw what the setting would show at the asked quality (local
       volumes, fields not along the view: since 0.33.0 those with a texture, or all without
       BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS), the empty frame says DEVICE, with quality ANALYTIC and view_count 0. */
    BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY = 4,
    /* Since 0.45.1: something a volume pass binds was missing (a pipeline, a sampler, a grid texture, a buffer), so the
       frame drew none, with quality OFF, rather than hand SDL or the driver a null object. A renderer bug: the log
       names the object once (a line starting "BTBH volumes:"). BTBH_GPU_DEBUG_VOLUME_MISSING=1 makes every frame that
       draws volumes take this fallback, to try a game's handling of it. */
    BTBH_GPU_SCENE_VOLUME_FALLBACK_MISSING = 5
};

/* What the window's last scene present drew of its volumes (btbh_gpu_window_scene_volume_report). 32 bytes: quality 0,
   fallback_reason 1, grid_width 2, grid_height 4, grid_depth 6, view_count 8, volumes_drawn 12, volumes_culled 16,
   history_reset 20, cpu_encode_milliseconds 24. */
typedef struct BTBHGPUSceneVolumeReport {
    uint8_t quality;            /* what ran: the asked quality, ANALYTIC on a fallback, OFF when none drew (or empty) */
    uint8_t fallback_reason;    /* BTBH_GPU_SCENE_VOLUME_FALLBACK_* */
    uint16_t grid_width;        /* 0 at ANALYTIC and OFF */
    uint16_t grid_height;
    uint16_t grid_depth;
    uint32_t view_count;        /* the views that drew them */
    uint32_t volumes_drawn;     /* local volumes that reached some view's grid (CLEARS ones included) */
    /* The others: density 0, outside every view's grid, or at ANALYTIC; on a frame that drew none (an empty one
       included) every one. */
    uint32_t volumes_culled;
    /* 1 when a view started its history afresh this frame (after a frame without volumes, say; since 0.19.1 an empty
       stretch keeps it, up to 60 frames) */
    uint32_t history_reset;
    /* The CPU the frame's volumes took to pack and encode (the cost log's waits not included, since 0.19.1); an empty
       frame's, what finding it empty took (about 0); 0 on other frames that drew none. */
    double cpu_encode_milliseconds;
} BTBHGPUSceneVolumeReport;

/* Sets the volumes of the window's scene presents (btbh_gpu_window_scene_present_instances, _with_visibility and
   btbh_gpu_window_scene_present_views) and prewarms. The struct and its volumes are copied at the call; the field
   textures are borrowed. The setting stays until the next call: call it every frame things move (a few kilobytes at
   most). NULL, or QUALITY_OFF, turns them off; what they made is kept for a later frame and freed with the window.
   - Renders into targets never draw them, nor do the radiance cascades' debug views or a view that isn't perspective.
   - Order: the grid is built after the shadow maps and laid over the opaque picture (and the background) after the
     ambient occlusion, the reflections and the distance pass, before the transparent pass. Transparent and refracting
     batches draw over the volumes (a batch with BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES takes them at its own depth;
     since 0.21.1 the transparent batches with BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES draw before them, in a pass
     of their own after the distance pass, and take them at the opaque depth under them, with the ground); bloom, the
     HDR composite (its distance fog and world-edge fade still at the opaque depth), the grading and the upscalers see
     them. QUALITY_ANALYTIC takes the same order. Each view of btbh_gpu_window_scene_present_views has its own grid and
     history; each pixel takes one view's volumes (the view whose half's plane gives it the larger signed distance, the
     first on a tie), so no pixel by the line takes both or neither.
   - Light: a lit medium scatters albedo times the light it receives: the sun (direction_*, colour and energy of the
     lighting's primary directional light) through its shadow map, the cloud layer's shadow and the height fog's
     sun-ward transmittance, times 4 pi times Henyey-Greenstein's phase over pi, as a lit surface takes the sun; the sky
     (the irradiance SH's mean with image-based lighting, else the ambient colour, times ambient_energy and sky_scale);
     each street lamp in reach (its falloff, the phase, 1 / pi) and point light (its falloff squared and the phase, eased
     under point_light_ceiling) times local_light_scale (since 0.33.0 a field's times its share too:
     btbh_gpu_window_scene_set_volume_lights). A view's own lamps and point lights light its grid. Since
     0.19.1 the light a medium scatters stops at 65504 (half float's largest) a unit of opacity, so that no light scale
     (a volume's light_scale, a field's light_scale_256, sky_scale, local_light_scale) writes an infinity into the grid
     or the picture for the temporal history and bloom to spread; emission isn't limited, but for (since 0.20.0) a
     froxel holding the global medium while BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL caps it, whose emission
     stops at 65504 a unit of opacity with its light.
   - The grid reads the sun map once a froxel, at a point jittered within it, and blends that visibility with the last
     frame's at the same place (temporal_blend; reprojected through the view's last camera; outside the last grid, the
     new one alone): its god rays settle over a few frames. Nothing else is kept: the extinction, the emission and every
     other light are this frame's, so a moving or growing volume, a flickering light or a colour change shows at once. A
     history starts afresh after a frame without volumes (an empty frame keeps it, below), a camera cut
     (post->temporal_reset, a view's BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET), a change of grid, or of near, far or slice
     curve by more than a thousandth (a near plane taken from the camera, near_distance 0, keeps it as the camera
     moves), and always with BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL (no jitter either). The kept visibility is dithered
     by half a level of its 8 bits, so that a small temporal_blend reaches its value on average.
   - FSR 3: from QUALITY_LOW up, the local volumes' opacity at each pixel times reactive_scale goes into its reactive
     mask (the strongest value written stays).
   - An empty frame (since 0.19.1, asked for by Be The Bullet Hell v2, which keeps its volumes on through stages without
     fog) runs none of the volumes' passes (the froxel and integrate passes, the apply pass and its reactive form, the
     analytic pass) and draws as a frame without volumes, to the byte, IN_VOLUMES batches on their plain pipelines. A
     frame is empty when its setting, at the quality the frame runs (ANALYTIC on the DEVICE fallback), has:
     - no global_density and no height_density;
     - no field with a density, with a texture or without one (a slab); at QUALITY_ANALYTIC no ALONG_VIEW field with
       one (the tier draws no other; since 0.33.0 with BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS no field without a texture
       either). A field with a density counts whatever its texture holds and wherever its world_rect lies;
     - and no local volume with a density, not CLEARS, that reaches a view's grid (the report's volumes_drawn less the
       clearings; none does when no view has slices, near past far); at QUALITY_ANALYTIC none counts, the tier drawing
       no local volume.
     Emission is emitted per unit of density (density * emission), so a setting without a density shows no emission;
     a CLEARS volume only thins the global medium and the fields, so it shows nothing on its own. The decision is the
     frame's: one view with something to draw draws every view's grid. The report says
     BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY, with quality OFF (DEVICE and ANALYTIC on the device fallback where the
     setting would show at the asked quality). An empty frame still makes (once) what a frame of its setting that draws
     makes, so the frame after it makes nothing, and a prewarm with an empty setting covers the frames that draw at its
     quality and grid; what the setting made (grids, pipelines, buffers) stays through an empty stretch. The grid's
     history (the sun's visibility, which doesn't depend on the medium) is kept through it too, as 0.19.0, which ran
     the grid on such frames, kept it converged: the first frame that draws reprojects the last drawn frame's through
     its camera. Not past 60 empty frames in a row (1 s at 60 Hz: shadows that moved meanwhile would linger in the god
     rays while it settles), nor across a camera cut on an empty frame; the frame that draws resets it on its own rules
     above. A setting with nothing that can show anywhere (no density at all, as above) isn't even packed: its CPU is
     about 0.
   - Needs production_volume_froxel.comp, production_volume_integrate.comp, production_volume_apply.frag,
     production_volume_apply_reactive.frag and production_volume_analytic.frag beside the present's post fragment
     shader (since 0.20.0, from QUALITY_LOW up with BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL capping,
     production_volume_froxel_global_cap.comp and production_volume_integrate_global_cap.comp in the place of the first
     two), and with IN_VOLUMES batches the _volumes variants beside its scene fragment shader (.spv or .metallib, of
     this release); since 0.29.0 and 0.32.0 the anchor and churn variants for the frames that run them
     (btbh_gpu_window_scene_set_volume_anchor, btbh_gpu_window_scene_set_volume_churn); since 0.33.0 the shares
     variants (btbh_gpu_window_scene_set_volume_lights, BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE). A present or prewarm that
     would draw volumes without the file it needs fails with BTBH_GPU_INVALID_ARGUMENT, naming it.
   - Prewarms (btbh_gpu_window_scene_prewarm, _prewarm_views) make the volumes' pipelines, grids and buffers for the
     setting set when they run, and the views they are given: set the volumes first, for each setting a preset uses.
     With BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES they also make the IN_VOLUMES variants of every batch that could
     take them (since 0.19.1); with BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES the froxel pass's variant the setting runs
     the other way round with the shares (since 0.34.0).
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the setting it had: a NULL window; a quality, shape or flag the
     renderer doesn't know; a volume's reserved field or source not 0; a value that isn't finite; far_distance not above
     near_distance (from ANALYTIC up); near_distance below 0; grid_width outside 16..256 or grid_depth outside 8..128
     (when not 0); slice_curve, temporal_blend, maximum_opacity, an albedo, edge_softness, noise_strength,
     emission_falloff or write_blend outside 0..1; a phase_g outside -0.95..0.95; a negative density, emission, scale,
     noise_frequency or top_softness; height_falloff not above 0 with a height_density; volume_count above
     BTBH_GPU_SCENE_MAX_VOLUMES, or volumes NULL with a count; a volume with a density (or CLEARS, whatever its
     density) whose half-axes don't span space; a field's texture or previous_texture that isn't a linear RGBA8 2D
     texture of this window, a previous_texture without a texture or of another size, a world_rect with no area (with
     a texture, or with a density unless all four are 0), top not above bottom, a profile_exponent outside 0..8, a
     channel above 3; since 0.29.0 a field with BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT and without ALONG_VIEW; since
     0.33.0 a volume with BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE and without CLEARS, or with both and a density above 1.
     report may be NULL. Otherwise only its result and message are written; the message names the volume or field and
     the field.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_volumes(
    BTBHGPUWindow *window,
    const BTBHGPUSceneVolumes *volumes,
    BTBHGPUSceneReport *report
);

/* The window's last scene present's volumes (all zero before one; after a present that drew none, zero but for its
   fallback_reason and volumes_culled, and an empty frame's cpu_encode_milliseconds). NULL window or report:
   BTBH_GPU_INVALID_ARGUMENT. */
BTBHGPUResult btbh_gpu_window_scene_volume_report(
    BTBHGPUWindow *window,
    BTBHGPUSceneVolumeReport *report
);

/* Defined when btbh_gpu_window_scene_set_volumes, btbh_gpu_window_scene_volume_report, their structs and enums and
   BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES exist (RFC 0019 phase 1). */
#define BTBH_GPU_SCENE_HAS_VOLUMES 1
/* Defined when an empty frame runs no volume pass and BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY says so (since 0.19.1). */
#define BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_EMPTY 1
/* Defined when a frame whose volume passes would bind a missing object draws none and
   BTBH_GPU_SCENE_VOLUME_FALLBACK_MISSING says so (since 0.45.1). */
#define BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_MISSING 1
/* Defined when BTBHGPUSceneVolumes.global_start and global_ramp, BTBHGPUSceneVolumeField.light_scale_256,
   BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT and BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES exist (since 0.19.1). */
#define BTBH_GPU_SCENE_HAS_VOLUME_HAZE 1
/* Defined when BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL exists (since 0.20.0). */
#define BTBH_GPU_SCENE_HAS_VOLUME_GLOBAL_CAP 1
/* Defined when BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS exists (since 0.51.0). */
#define BTBH_GPU_SCENE_HAS_VOLUME_THIN_LAYERS 1
/* Defined when BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS exists (since 0.33.0, RFC 0030). */
#define BTBH_GPU_SCENE_HAS_VOLUME_ANALYTIC_SLABS 1
/* Defined when BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE exists (since 0.33.0, RFC 0030). */
#define BTBH_GPU_SCENE_HAS_VOLUME_CLEARS_SHARE 1
/* Defined when BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES exists (since 0.34.0, RFC 0030 phase 1b). A renderer before it
   refuses the bit (the whole setting: btbh_gpu_window_scene_set_volumes). */
#define BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES 1

/* Sets the window's volume anchor (RFC 0019 phase 2, since 0.29.0, asked for by CHIMERA): the heightfield that lifts
   the plane of each ALONG_VIEW field with BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT, so that the field is read where the
   eye's ray first meets the ground instead of the plane y = anchor_height. `anchor` is a BTBHGPUSceneHeightLift as a
   lifted batch takes it: the surface is y = anchor_height + height_scale * h(u, v) + height_offset, h read bilinearly
   from the heightfield (btbh_gpu_window_heightfield_create) with clamped edges at u = x * world_to_uv[0] +
   world_to_uv[2], v = z * world_to_uv[1] + world_to_uv[3]. With the lift a host draws its ground with, the surface
   meets that ground at the lifted vertices and wherever a lifted cell is planar; between vertices the lifted mesh is
   linear and the surface bilinear. The struct is copied at the call and the heightfield borrowed
   (btbh_gpu_texture_destroy of it clears the anchor); the setting stays until the next call, for every scene present
   and prewarm, with or without volumes set. NULL, or a heightfield NULL, clears it.
   - Where: each anchored field's ray (a froxel's centre's at the grid's qualities, a pixel's at QUALITY_ANALYTIC) is
     searched where it lies within the surface's heights (the heightfield's lowest and highest samples, scaled and
     offset, widened by a millimetre and a ten-thousandth of their size and of anchor_height's, so that float keeps a
     span; past about 1e6 units the search loses float precision as the plane's read does): 16 even steps find the
     first step under the surface and 4 false-position steps refine the crossing, each a
     bilinear read of the heightfield; two fields with the same anchor_height share one search. Off the heightfield its
     edges carry on (clamped, as the lift's). Where the ray never meets the surface (it runs level, rises from under it,
     or starts under it: a camera inside a hill) the field is read at the point's own x and z, as the plane's rule does
     where the ray runs level or away from the plane.
   - The frames that draw an anchored field (a field with a density, ALONG_VIEW and ANCHOR_LIFT, with an anchor set) run
     the anchor variants of the froxel pass (production_volume_froxel_anchor.comp, with
     BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL capping production_volume_froxel_global_cap_anchor.comp) or of the
     analytic pass (production_volume_analytic_anchor.frag); every other frame runs the passes it ran before, to the
     byte. A present or prewarm that would run a missing variant fails with BTBH_GPU_INVALID_ARGUMENT, naming it.
   - Since 0.32.0 (RFC 0029) the anchor also lifts the slab of each field with BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB
     (one bilinear read a froxel, or a pixel at QUALITY_ANALYTIC, for both fields); the frames that draw such a field
     run the churn variants (btbh_gpu_window_scene_set_volume_churn), which also search for ANCHOR_LIFT.
   - The IN_VOLUMES variants (BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES) take the anchored fields from the grid at the
     grid's qualities; at QUALITY_ANALYTIC they read them on the plane y = anchor_height (they have no free texture
     slot).
   - Every view takes the one anchor, each along its own camera's rays.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the anchor it had: a NULL window; a heightfield that isn't one
     (btbh_gpu_window_heightfield_create) or is another window's; a lift its own checks refuse (BTBHGPUSceneHeightLift:
     flags beyond BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS, which changes nothing here; reserved not 0; world_to_uv,
     height_scale or height_offset not finite; a world_to_uv scale of 0). report may be NULL; otherwise only its result
     and message are written.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_volume_anchor(
    BTBHGPUWindow *window,
    const BTBHGPUSceneHeightLift *anchor,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_set_volume_anchor and BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT exist (since
   0.29.0). */
#define BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR 1
/* Defined when BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB exists (since 0.32.0, RFC 0029). */
#define BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR_SLAB 1

/* The window's volume churn (RFC 0029, since 0.32.0): btbh_gpu_window_scene_set_volume_churn. 32 bytes: phase 0,
   fields 4, flags 5, reserved16 6, reserved 8. */
typedef struct BTBHGPUSceneVolumeChurn {
    /* Turns, finite. Octave k (0 the coarsest) turns its lattice (k + 1) times a turn, so the noise at phase n + x is the
       noise at x for any whole n, and at a whole phase its lattice is the lattice without a churn, to the bit (the
       frame, drawn by the churn variants, matched the frame without a churn to the byte as measured with Vulkan on one
       driver, an RTX 3070 Ti's: it depends on how the driver's compiler contracts the arithmetic; see
       btbh_gpu_window_scene_set_volume_churn, Identity). The host moves it
       (its clock times a rate, about a quarter turn in the time its drift takes to cross a feature) and keeps it small:
       wrapping it at whole numbers (fract) changes nothing on screen, and past about 8,000 turns float's step is
       coarser than a 60 Hz frame's change. */
    float phase;
    uint8_t fields;           /* bit i: fields[i]'s noise churns (bits 0 and 1) */
    uint8_t flags;            /* 0 */
    uint16_t reserved16;      /* 0 */
    uint32_t reserved[6];     /* 0 */
} BTBHGPUSceneVolumeChurn;

/* Sets the window's volume churn (RFC 0029, since 0.32.0, asked for by Be The Bullet Hell v2, whose sandstorm slid as
   one piece when its noise_offset moved): the noise of the fields `fields` names and of the local volumes with
   BTBH_GPU_SCENE_VOLUME_CHURN evolves in place as `phase` moves, at no extra taps. Copied; it stays until the next
   call, for every scene present and prewarm, with or without volumes set. NULL clears it.
   - The churn: each lattice corner's value, today's a (the hash's low 24 bits, in -1..1) and the hash's top byte b,
     becomes a cos(theta_k) + b sin(theta_k), theta_k = 2 pi frac((k + 1) phase) for octave k; the sample points don't
     move, so nothing slides. At a whole phase the turn is (1, 0), today's lattice to the bit (the frame: Identity,
     below). The noise's variance is
     the same at every phase (the contrast doesn't pulse). Against phase 0 the pattern correlates as cos(2 pi phase) at
     QUALITY_LOW (one octave): 0 at a quarter turn, its negative at a half; at MEDIUM and HIGH, whose finer octaves turn
     faster, -0.2 and -0.6 there. The values reach +-sqrt(2) mid-turn instead of +-1 (the mean unchanged): a
     noise_strength of s can thicken a corner to 1 + 1.41 s.
   - Every quality churns: the grid's (LOW, MEDIUM, HIGH; fields, local volumes and clearings) and QUALITY_ANALYTIC's
     ALONG_VIEW fields (read once a ray). The IN_VOLUMES variants take it from the grid; at QUALITY_ANALYTIC they read
     the fields unchurned (no slot to tell them; RFC 0029, question 4).
   - It doesn't make a frame draw: an empty frame stays empty (btbh_gpu_window_scene_set_volumes).
   - The frames that draw a churning field (a churn set whose fields name a field with a density and a noise_strength;
     at QUALITY_ANALYTIC an ALONG_VIEW one), a churning volume (from QUALITY_LOW up: BTBH_GPU_SCENE_VOLUME_CHURN, a
     noise_strength, a density or CLEARS) or an anchored slab (BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB on a field with a
     density, at QUALITY_ANALYTIC an ALONG_VIEW one, with the volume anchor set) run the churn variants of the froxel
     pass (production_volume_froxel_anchor_churn.comp, with BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL capping
     production_volume_froxel_global_cap_anchor_churn.comp) or of the analytic pass
     (production_volume_analytic_anchor_churn.frag), which carry the anchor's search too. A whole phase still runs
     them, so a prewarm at phase 0 covers the frames after it. Inside them a field the churn doesn't name, a volume
     without the bit and every medium at a whole phase take the turn (1, 0): today's lattice values. Every other frame
     runs the passes it ran before (the anchor variants with an ANCHOR_LIFT field and an anchor), to the byte. A
     present or prewarm that would run a missing variant fails with BTBH_GPU_INVALID_ARGUMENT, naming it.
   - Identity: a frame that runs the churn variants where nothing churns (a whole phase, a flat anchor at 0 under
     ANCHOR_SLAB) is the frame without them to the byte where the shader compiler contracts the variant's arithmetic as
     the base pass's: measured with Vulkan on one driver (SPIR-V, an RTX 3070 Ti's); another driver may contract it
     otherwise. The metallibs are compiled without -fno-fast-math, so on Metal it is unverified: there such a frame
     may differ from the base pass's in the last bits.
   - Every view takes the one phase.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the churn it had: a NULL window, a phase that isn't finite, a bit
     of fields above 1, flags, reserved16 or a reserved word not 0. report may be NULL; otherwise only its result and
     message are written.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_volume_churn(
    BTBHGPUWindow *window,
    const BTBHGPUSceneVolumeChurn *churn,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_set_volume_churn, BTBHGPUSceneVolumeChurn and BTBH_GPU_SCENE_VOLUME_CHURN exist
   (since 0.32.0, RFC 0029). */
#define BTBH_GPU_SCENE_HAS_VOLUME_CHURN 1

/* The window's volume light shares (RFC 0030, since 0.33.0): btbh_gpu_window_scene_set_volume_lights. 32 bytes:
   field_local_light_scale 0, reserved 8. */
typedef struct BTBHGPUSceneVolumeLights {
    /* fields[i]'s share of the lamps and point lights, times BTBHGPUSceneVolumes.local_light_scale: finite, 0..65504
       (a half float's largest; 0: 1, as without the call). A field that takes no local light
       (BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT, _NO_LOCAL_LIGHTS) takes none whatever its share. The global medium and the
       local volumes take local_light_scale alone. */
    float field_local_light_scale[BTBH_GPU_SCENE_VOLUME_FIELD_COUNT];
    uint32_t reserved[6];     /* 0 */
} BTBHGPUSceneVolumeLights;

/* Sets the window's volume light shares (RFC 0030, since 0.33.0, asked for by Be The Bullet Hell v2, whose night fog
   took its lamps x3 through local_light_scale and lifted them in its smoke, its gas and its haze with it): each field's
   share of the lamps and point lights. Copied; it stays until the next call, for every scene present and prewarm, with
   or without volumes set. NULL clears it.
   - The rule: a field's lamps and point lights are local_light_scale times its share, their falloff and phase
     unchanged. The point lights are still eased under point_light_ceiling against the froxel's whole light: a share
     lifts what goes in, the ceiling still bounds what comes out. The sun, the sky, the emission and the mixture's phase
     don't change. The global medium (the haze) and the local volumes keep local_light_scale alone.
   - Only the grid's qualities (LOW, MEDIUM, HIGH) take lamps; QUALITY_ANALYTIC draws none, so the shares change
     nothing there. The IN_VOLUMES variants take the shares from the grid.
   - It doesn't make a frame draw: an empty frame stays empty (btbh_gpu_window_scene_set_volumes).
   - From QUALITY_LOW up, the frames that give a share other than 1 (and 0) to a field with a density that is lit and
     takes local lights, or whose setting has a BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE clearing with a density above 0 and
     below 1 (counted, even if culled: outside every view's grid), run the froxel pass's shares variants:
     production_volume_froxel_shares.comp (with
     BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL capping production_volume_froxel_global_cap_shares.comp), or, on a
     frame that runs the churn or the anchor variants, production_volume_froxel_anchor_churn_shares.comp (and
     production_volume_froxel_global_cap_anchor_churn_shares.comp), which carry the churn's and the anchor's reads. A
     share of 1 (or 0) and a clearing at 1 run nothing new, so a host prewarms with the shares it will use set (or,
     since 0.34.0, sets BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES on the setting: its prewarm makes the variant either
     way). Every other frame runs the passes it ran before, to the byte. A present or prewarm that would run a missing
     variant fails with BTBH_GPU_INVALID_ARGUMENT, naming it.
   - Identity: inside the variants a field's lamps take its scattering at 1, as the pass without them does, and then
     add what its share takes beyond 1, the scattering times (share - 1): 0 for a share of 1; a clearing without
     CLEARS_SHARE thins by 1 * saturate(w), its share 1. So a frame that runs them where neither is used is the frame
     without them to the byte where the shader compiler contracts the variant's arithmetic as the base pass's
     (measured with Vulkan on one driver, an RTX 3070 Ti's; on Metal unverified, as the churn's:
     btbh_gpu_window_scene_set_volume_churn).
   - Every view takes the same shares.
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the shares it had: a NULL window, a share that isn't finite, is
     below 0 or is above 65504 (a half float's largest: a larger one could overflow the scattering), a reserved word
     not 0. report may be NULL; otherwise only its result and message are written.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_volume_lights(
    BTBHGPUWindow *window,
    const BTBHGPUSceneVolumeLights *lights,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_set_volume_lights and BTBHGPUSceneVolumeLights exist (since 0.33.0, RFC 0030). */
#define BTBH_GPU_SCENE_HAS_VOLUME_LIGHTS 1

/* The height fade's pattern (RFC 0028 phase 2, since 0.35.0): btbh_gpu_window_scene_set_height_fade_pattern. */
typedef enum BTBHGPUSceneHeightFadePattern {
    /* The pattern on the render target's pixels, the same every frame (0.31.0's; the default). */
    BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_STABLE = 0,
    /* Interleaved gradient noise turned each frame while a temporal upscaler runs, so that its accumulation blends the
       fade (the stable pattern without one). */
    BTBH_GPU_SCENE_HEIGHT_FADE_PATTERN_TEMPORAL = 1
} BTBHGPUSceneHeightFadePattern;

/* Sets the window's height fade pattern (RFC 0028 phase 2, since 0.35.0, asked for by Be The Bullet Hell v2, whose
   "Above kaiju" camera fades the buildings in its way; BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE): STABLE (the default)
   or TEMPORAL. It stays until the next call, for every scene present of the window, and changes nothing but the faded
   batches' cut pixels.
   - TEMPORAL, on the frames a temporal upscaler runs on (FSR 3, BTBH_GPU_SCENE_UPSCALE_FSR3 where it runs: a window's
     frame of one view over the whole drawable; the phone TAAU, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE where it runs, only in
     SDR: an HDR frame runs it as LINEAR, so the stable pattern), cuts a pixel where s exceeds its interleaved gradient
     noise (Jimenez 2014) instead of its place in the 4 x 4 pattern, the noise turned by the golden ratio once a
     present. Any 16 such frames in a row cut each pixel within 2 times of 16 s (the 16 across the count's wrap, after
     2^32 such frames, over two years at 60 Hz: within about 3), and any region a share s, so the upscaler's
     accumulation shows about the blend (1 - s) building + s what is behind it, a soft see-through, where the stable
     pattern leaves a screen door of a 4-render-pixel period. Measured on a faded facade over a textured wall (RFC 0028
     phase 2): at rest the error a frame shows against the blend falls by a half to two thirds under FSR 3 and by over
     40 % under the TAAU against the stable pattern's, and no regular pattern is left, still or moving (while the camera
     pans under FSR 3 at 1x, the energy at the 4 x 4's frequencies a thirtieth or less of the stable's and of the turned
     4 x 4's); what is left is a fine grain that moves each frame.
   - Every other frame draws the stable pattern, to the byte, and doesn't move the count: SMAA, FXAA, FSR 1, LINEAR,
     FSR 3 where it doesn't run (it falls back to FSR 1), two views (present_views with clipped views: split co-op runs
     no temporal upscaler), a render into a target and its views (renderer-owned, apart from the window's history),
     a prewarm. So without a temporal upscaler TEMPORAL changes nothing, and the pattern never flickers at the frame
     rate. On Metal neither upscaler runs yet (FSR 3 keeps FSR 1, the TAAU runs as LINEAR), so there TEMPORAL draws the
     stable pattern. One count a window: a frame of one view (present, present_views with one view) takes the next
     place once the present returns BTBH_GPU_OK (a refused present leaves the count where it was).
   - Cost: about a dozen ALU a faded fragment on a temporal frame (the noise, in a branch on the phase, uniform over the
     draw), none on any other frame; the phase rides in the word it had (the prepass's fade block's z and the _fade
     files' lamp_controls.z); no new shader or pipeline, so a prewarm covers both patterns.
   - In motion the holes stay on the screen while the building moves: FSR 3's history still takes the building's motion
     through its dilation, so the background seen through the holes smears a little behind a faded top while the camera
     moves, about as much as through the stable pattern's. The grain's frame-to-frame flicker in a moving faded region
     is about the turned 4 x 4's (more at some speeds and directions, less at others).
   - BTBH_GPU_SCENE_HEIGHT_FADE (read once a present): "temporal" forces TEMPORAL, "stable" forces STABLE, whatever the
     window's; "0" ignores the bit (every batch draws as without it).
   - Refused with BTBH_GPU_INVALID_ARGUMENT, keeping the pattern it had: a NULL window, a pattern other than STABLE and
     TEMPORAL. report may be NULL; otherwise only its result and message are written.
   Call it on the thread that presents, between presents. */
BTBHGPUResult btbh_gpu_window_scene_set_height_fade_pattern(
    BTBHGPUWindow *window,
    BTBHGPUSceneHeightFadePattern pattern,
    BTBHGPUSceneReport *report
);
/* Defined when btbh_gpu_window_scene_set_height_fade_pattern and BTBHGPUSceneHeightFadePattern exist (since 0.35.0,
   RFC 0028 phase 2). */
#define BTBH_GPU_SCENE_HAS_HEIGHT_FADE_TEMPORAL 1

/* The lazy creation log (since 0.11.0, asked for by Be The Bullet Hell v2): what a window's scene presents, renders to
   a target and canvas presents made because nothing had made it before, with how long each took, and the SDL calls
   in them that took 1 ms or more over their usual time. It names what a prewarm missed. Off by default: turn it on
   per window with btbh_gpu_window_set_lazy_creation_log_enabled, or for every window with the environment variable
   BTBH_GPU_LOG_LAZY_CREATION=1, which also prints each entry with SDL_Log as one line starting "BTBH_GPU_LAZY": its
   frame=, call=, kind=, ms= and prewarm_covers= (the field below; since 0.25.0, "prewarm=" before, which read as "made
   by a prewarm"), then its name.
   Off, nothing is timed or kept, and on or off the frames are the same to the byte.
   - Recorded: shaders (the file read and the module), graphics and compute pipelines, samplers, textures (the scene's
     targets, the shadow maps, lookup tables, FSR 3's and the radiance cascades' resources), buffers and transfer
     buffers made or grown, each with its CPU time; and the slow calls: the scene's and the canvas's command buffer
     and upload buffer, the swapchain image, the frame's submit and a render to a target's submit (since 0.24.1 also
     a lost swapchain surface made again at a frame's start).
   - prewarm_covers 1: btbh_gpu_window_scene_prewarm (for a render to a target, its _render_to_target form) called
     with the frame's shader paths, settings, batches and render size, at the window's drawable size, makes it. Its
     shaders, pipelines, samplers and textures in a scene present or a render to a target. A texture made again
     after a window resize or at another render size counts too: only a prewarm after the change would have made it.
   - prewarm_covers 0: no prewarm makes it. The buffers that grow with a frame's instances, bones, motions, canvas
     vertices and the cascades' emitters and occlusion; everything the canvas makes (its pipelines are made by the
     first canvas present, those for font atlases by the first batch that draws one; since 0.27.0 a scene prewarm
     makes them ahead when it can, btbh_gpu_window_scene_prewarm, and what a canvas present still makes, the prewarm
     didn't: no prewarm yet, the canvas's shaders from elsewhere, or a set it couldn't foresee); the slow calls. SDL's own
     lazy work (its descriptor pools and uniform buffers, its deferred releases and memory clean-up on a presenting
     submit) shows only as a slow call around it.
   - Only the thread that presents is recorded; work on other threads (loading) isn't. */
typedef enum BTBHGPULazyCreationKind {
    BTBH_GPU_LAZY_CREATION_SHADER = 1,
    BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE = 2,
    BTBH_GPU_LAZY_CREATION_COMPUTE_PIPELINE = 3,
    BTBH_GPU_LAZY_CREATION_SAMPLER = 4,
    BTBH_GPU_LAZY_CREATION_TEXTURE = 5,
    BTBH_GPU_LAZY_CREATION_BUFFER = 6,
    BTBH_GPU_LAZY_CREATION_TRANSFER_BUFFER = 7,
    BTBH_GPU_LAZY_CREATION_SLOW_CALL = 8
} BTBHGPULazyCreationKind;

/* The call an entry happened in. */
typedef enum BTBHGPULazyCreationCall {
    BTBH_GPU_LAZY_CREATION_CALL_SCENE_PRESENT = 1,
    BTBH_GPU_LAZY_CREATION_CALL_RENDER_TO_TARGET = 2,
    BTBH_GPU_LAZY_CREATION_CALL_CANVAS_PRESENT = 3
} BTBHGPULazyCreationCall;

#define BTBH_GPU_LAZY_CREATION_NAME_CAPACITY 232u
/* How many entries a window keeps between two reports: when more are recorded, the oldest are dropped (a gap in
   sequence shows where). */
#define BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY 128u

typedef struct BTBHGPULazyCreationEntry {
    /* The frames the window had submitted before this one (its canvas presents): a scene present, a render to a
       target and the canvas present of one frame share it. */
    uint64_t frame_index;
    /* The entry's number among the window's, from 0 when its log was first turned on. */
    uint64_t sequence;
    /* The creation's CPU time (a shader's includes reading its file), or the slow call's. */
    uint32_t microseconds;
    uint8_t kind;           /* BTBHGPULazyCreationKind */
    uint8_t call;           /* BTBHGPULazyCreationCall */
    uint8_t prewarm_covers; /* 1 when a prewarm makes it (see above) */
    uint8_t reserved;
    /* What was made, NUL-terminated: a pipeline by its key (its vertex and fragment shader files, colour targets'
       formats and blending, depth-stencil format, depth test, stencil, cull mode), a shader by its file, a texture
       by its size, format and use, a buffer by its size and use, a slow call by its SDL function and its usual
       time; then where in the renderer. Cut at the capacity. */
    char name[BTBH_GPU_LAZY_CREATION_NAME_CAPACITY];
} BTBHGPULazyCreationEntry;

/* Turns the window's lazy creation log on (enabled 1) or off (0); turned off, it keeps what it recorded until the
   next report. BTBH_GPU_LOG_LAZY_CREATION=1 records every window whatever this says. A NULL window does nothing. */
void btbh_gpu_window_set_lazy_creation_log_enabled(
    BTBHGPUWindow *window,
    uint8_t enabled
);
/* Copies the oldest entries the window recorded since the last report, at most `capacity`, into `entries`, and
   forgets them; *count is how many it copied (0 when there are none, or the log was never on). Call it again while
   *count equals capacity to take the rest. NULL window or count, or NULL entries with a capacity, return
   BTBH_GPU_INVALID_ARGUMENT. */
BTBHGPUResult btbh_gpu_window_lazy_creation_report(
    BTBHGPUWindow *window,
    BTBHGPULazyCreationEntry *entries,
    uint32_t capacity,
    uint32_t *count
);
/* Defined when the lazy creation log exists (since 0.11.0). */
#define BTBH_GPU_HAS_LAZY_CREATION_LOG 1
BTBHGPUAnimationLibrary *btbh_gpu_animation_library_load(
    const char *path,
    BTBHGPUAnimationLibraryReport *report
);
float btbh_gpu_animation_library_duration(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index
);
BTBHGPUAnimationPose *btbh_gpu_animation_pose_create(
    const BTBHGPUAnimationLibrary *library
);
uint8_t btbh_gpu_animation_pose_set_samples(
    BTBHGPUAnimationPose *pose,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    uint32_t sample_count
);
/* The skeleton (since 0.30.0, RFC 0027): the glTF's nodes and skins by the file's own indices, which are the same in
 * the model loaded from that file. A NULL library returns 0, NULL or -1. */
/* The library's nodes: a mask's weights (btbh_gpu_animation_pose_set_mask). */
uint32_t btbh_gpu_animation_library_node_count(
    const BTBHGPUAnimationLibrary *library
);
/* The node's glTF name, NUL-terminated, valid while the library lives; NULL when it has none or past the count. */
const char *btbh_gpu_animation_library_node_name(
    const BTBHGPUAnimationLibrary *library,
    uint32_t node_index
);
/* The node's parent's index, or -1 for a root or past the count. */
int32_t btbh_gpu_animation_library_node_parent(
    const BTBHGPUAnimationLibrary *library,
    uint32_t node_index
);
uint32_t btbh_gpu_animation_library_skin_count(
    const BTBHGPUAnimationLibrary *library
);
/* The skin's joints (a palette's matrices for it), 0 past the count. */
uint32_t btbh_gpu_animation_library_skin_joint_count(
    const BTBHGPUAnimationLibrary *library,
    uint32_t skin_index
);
/* The skin's joint's node, or -1 past the counts. */
int32_t btbh_gpu_animation_library_skin_joint_node(
    const BTBHGPUAnimationLibrary *library,
    uint32_t skin_index,
    uint32_t joint_index
);
/* Pose layers (since 0.30.0, RFC 0027): masks by node, so the legs walk while the body digs. A mask is a weight in
 * [0, 1] for each of the library's nodes, kept on the pose under an id; each sample names a mask
 * (btbh_gpu_animation_pose_set_layered_samples). At each node n:
 * - The base: the samples on mask 0, each by its weight over the sum of theirs, blended as set_samples blends (every
 *   node). With no sample on mask 0, or their weights summing to 0, the base is every sample's blend, the masks
 *   ignored: no node falls back to its rest transform. The base never fades (set_layered_samples says what to send).
 * - The layer: the masked samples, each weighing w * mask[n] there; L is the sum of those. The layer's transform
 *   blends them by w * mask[n] / L, as the base blends.
 * - The node moves from the base toward the layer by min(1, L): translations and scales linearly, the rotation by the
 *   shortest slerp. Where L is 0 it keeps the base's bits; where L is 1 or more it takes the layer's transform.
 * So a masked sample's weight is a strength, not a share: a dig on the upper mask at 0.4 moves the upper body 0.4 of
 * the way from the gait to the dig, and fades out with its weight. The animated nodes a skin reads are the base's
 * samples' at every node and a masked sample's where the layer reaches (L above 0): a node the layer doesn't reach is
 * the base's, its mark included (which only matters for a node with a matrix that a clip animates).
 * One sample poses as its clip whatever its mask (and shares the library's kept palettes, as with set_samples). With
 * set_samples, NULL mask ids or every id 0, the palettes are bit for bit those before 0.30.0. CPU only: a layered blend
 * adds a pass over the nodes and a slerp at each node the layer reaches, when its palette is sampled (once a skin each
 * time its samples, or a mask they name, change). */
/* The masks a pose keeps: ids 1 .. BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY - 1; id 0 is every node at 1 and can't be
 * set. */
#define BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY 8u
/* Sets the pose's mask mask_id (1..7) to node_weights: node_count weights by library node, node_count the library's
 * node count (btbh_gpu_animation_library_node_count). The pose copies them. NULL node_weights clears the mask
 * (node_count unread): the samples that name it stay and leave the layer (as a mask of 0 would), and the next
 * set_layered_samples that names it is refused. Returns 1, or 0 and leaves the mask as it was: a NULL pose, an id of 0
 * or past 7, a node_count other than the library's (or 0), a weight that isn't finite or lies outside [0, 1]. When the
 * pose's current samples name the mask and its bits change (or it is cleared), the pose's kept palettes are sampled
 * again; weights with the same bits, or a mask its samples don't name, change nothing. */
uint8_t btbh_gpu_animation_pose_set_mask(
    BTBHGPUAnimationPose *pose,
    uint32_t mask_id,
    const float *node_weights,
    uint32_t node_count
);
/* set_samples with a mask id a sample (sample_count ids; NULL: every sample on mask 0, which is set_samples). Refuses
 * (0, the pose's samples as they were) what set_samples refuses (a NULL pose or array, no samples, a clip index past
 * the clips, a time or weight that isn't finite, a negative weight, the weights' sum not finite or not above 0), and a
 * mask id of 8 or more or one the pose has no mask for (btbh_gpu_animation_pose_set_mask).
 * The base never fades: mask 0's samples are normalised among themselves, so at any weight above 0 they pose the whole
 * body at full strength. When their weights reach 0, or the last of them is dropped, the pose jumps in one step to the
 * fallback above (every sample's blend as the base, the layer over it). So while a layer plays, keep the base's weights
 * summing above 0: move a share between clips on mask 0 rather than easing the base out (RFC 0027's "How v2 would use
 * it" gives such a composition). The fallback is for a host that sends only masked samples. */
uint8_t btbh_gpu_animation_pose_set_layered_samples(
    BTBHGPUAnimationPose *pose,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    const uint32_t *mask_ids,
    uint32_t sample_count
);
/* Defined when the skeleton queries, BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY and the two pose calls above exist (since
 * 0.30.0). */
#define BTBH_GPU_HAS_ANIMATION_POSE_LAYERS 1
/* Skeleton transforms (since 0.31.0), on the CPU: a clip's name, a node's rest transform, and node world matrices at
 * rest, in a clip at a time or in a pose, computed as the palettes are (the same sampling and composition, the same
 * arithmetic in the same order), so a joint's palette matrix is its node's world matrix times its inverse bind matrix,
 * to the bit.
 * - A matrix is 16 floats, column-major as the palettes and glTF: row r, column c at [c * 4 + r], the translation in
 *   [12], [13] and [14]; it maps a point p (a column vector) to M p.
 * - A world matrix is in the model's space (the glTF scene's, where its skinned vertices land), before the instance's
 *   transform: the node's parent's world matrix times the node's local matrix (a root's is its local matrix). The
 *   node's height in the model is [13].
 * - Each call returns 1, or 0 and leaves its outputs untouched: a NULL library, pose or output, a node past the count
 *   (btbh_gpu_animation_library_node_count) or another node count, and as each says.
 * - A world matrix call samples anew: it allocates scratch for every node, samples (a pose's call blends every sample,
 *   as its palette does) and composes every node's world matrix, then copies out one node's (_node_world_matrix) or
 *   every node's (_world_matrices). For more than one node, take them all in one call: k _node_world_matrix calls do
 *   that work k times. Read them once a frame, not once a vertex. */
/* The clip's glTF name, NUL-terminated, valid while the library lives; NULL when the clip has none or past the clips
 * (the library load's report.animation_count). Find a clip by name with it (an idle clip, say). */
const char *btbh_gpu_animation_library_animation_name(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index
);
/* The clip index that asks btbh_gpu_animation_library_node_world_matrix and _world_matrices for the rest pose. */
#define BTBH_GPU_ANIMATION_REST 0xFFFFFFFFu
/* The node's rest transform as the library decoded it, the transform every clip's channels start from: its translation,
 * rotation (x, y, z, w) and scale, each the file's floats (the rotation as written, not normalised; the matrices
 * normalise it), or the identity's part where the node gives none (0; 0, 0, 0, 1; 1). A node with a matrix gives the
 * identity's parts: the library keeps its matrix whole, not decomposed, and the world matrices below use it. The rest
 * pose is the nodes' transforms in the file, which may not be a pose a rig stands in (a bind pose lying on its back):
 * measure a standing rig in a clip's first pose (its idle clip at time 0) where it has one. */
uint8_t btbh_gpu_animation_library_node_rest_transform(
    const BTBHGPUAnimationLibrary *library,
    uint32_t node_index,
    float translation[3],
    float rotation[4],
    float scale[3]
);
/* The node's world matrix at rest (animation_index BTBH_GPU_ANIMATION_REST; time unread) or in clip animation_index at
 * `time` (a time before a channel's first key or past its last holds that key, as the palettes do).
 * - At rest every node takes its rest transform above, a node with a matrix its matrix.
 * - In a clip, the clip's channels over the rest transforms, sampled as a scene samples a geometry batch with this
 *   library, clip and time (BTBHGPUSceneGeometryBatch.animation_*); a node with a matrix keeps it unless the clip
 *   animates it (glTF forbids that; the clip then poses it from its rest parts above).
 * Also refused: a clip past the clips other than BTBH_GPU_ANIMATION_REST, a time that isn't finite (with a clip), a clip
 * whose channels the library can't read (a clip the palettes refuse). */
uint8_t btbh_gpu_animation_library_node_world_matrix(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    uint32_t node_index,
    float matrix[16]
);
/* Every node's world matrix at once, as _node_world_matrix gives each (the same bits): node_count * 16 floats in
 * `matrices`, by library node; node_count the library's node count (another count is refused). One call's work. */
uint8_t btbh_gpu_animation_library_world_matrices(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    float *matrices,
    uint32_t node_count
);
/* The node's world matrix in the pose's current samples, as a scene draws the pose (BTBHGPUSceneGeometryBatch.
 * animation_pose): their blend (btbh_gpu_animation_pose_set_samples), or the layers over the base when a sample is
 * masked and there are two or more (btbh_gpu_animation_pose_set_layered_samples, its masks as set when called). Also
 * refused: a pose without samples, or one with a clip the library can't sample. */
uint8_t btbh_gpu_animation_pose_node_world_matrix(
    const BTBHGPUAnimationPose *pose,
    uint32_t node_index,
    float matrix[16]
);
/* Every node's world matrix in the pose at once, as _node_world_matrix gives each (the same bits): node_count * 16
 * floats, node_count the library's node count (another count is refused). One blend. */
uint8_t btbh_gpu_animation_pose_world_matrices(
    const BTBHGPUAnimationPose *pose,
    float *matrices,
    uint32_t node_count
);
/* For tests and tools (public since 0.31.0; internal before, the same functions, their result a uint8_t now where it was
 * a bool): a pose's palette and local transforms computed on the CPU, as a scene samples the pose, without the palettes
 * a window keeps across presents (each call samples anew and allocates its scratch). A scene samples its poses itself:
 * these aren't needed to draw one.
 * The skin's palette for the pose: the skin's joint count (btbh_gpu_animation_library_skin_joint_count) of matrices,
 * 16 floats each, column-major (above), each joint's world matrix times its inverse bind matrix, the bone palette a
 * scene draws the pose with. matrix_capacity: the matrices `matrices` has room for, at least the joint count. Returns
 * 1, or 0 with the matrices untouched: a NULL pose or matrices, a pose without samples, a skin past the count or
 * without joints, a capacity below the joint count, a clip or skin the library can't sample. */
uint8_t btbh_gpu_animation_pose_sample_skin(
    const BTBHGPUAnimationPose *pose,
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity
);
/* The pose's blended local transforms, before they become matrices: 3, 4 and 3 floats a node (translation, rotation
 * x, y, z, w, scale) by library node, node_count the library's node count. The base, or the layers over it when a
 * sample is masked and there are two or more (the palette's blend, the same arithmetic in the same order). Each
 * sample starts from the rest transforms (btbh_gpu_animation_library_node_rest_transform): a node with a matrix that
 * no sample animates blends the identity's parts here, though the palettes use its matrix. Returns 1, or 0 with the
 * arrays untouched: a NULL pose or array, a pose without samples, another node count, a clip the library can't
 * sample. */
uint8_t btbh_gpu_animation_pose_sample_local_transforms(
    const BTBHGPUAnimationPose *pose,
    float *translations,
    float *rotations,
    float *scales,
    uint32_t node_count
);
/* Defined when btbh_gpu_animation_library_animation_name, BTBH_GPU_ANIMATION_REST, the five skeleton transform calls
 * and the two test hooks above are in this header (since 0.31.0). */
#define BTBH_GPU_HAS_ANIMATION_SKELETON_TRANSFORMS 1
/* A pose's palette from the palettes the window keeps across presents (since 0.42.0, for Be The Bullet Hell v2, whose
 * CPU rays hit a kaiju's posed body: 22-32 capsules a model, placed from the palette every 0.05 s, where
 * btbh_gpu_animation_pose_sample_skin, which samples anew each call, took 15-45 us a read, its fades the worst).
 * - The palette: the skin's joint count (btbh_gpu_animation_library_skin_joint_count of the pose's library) of
 *   matrices in `matrices`, 16 floats each, column-major, the rows and the bits btbh_gpu_animation_pose_sample_skin
 *   gives for the pose's current samples (the palette the window's scenes draw the pose with). Returns the joint
 *   count, or 0 with `matrices` and `*sampled` untouched: a NULL window, and what sample_skin refuses (a NULL pose or
 *   matrices, a pose without samples, a skin past the count or without joints, a matrix_capacity below the joint
 *   count, a clip or skin the library can't sample).
 * - The key is the pose's current samples, as a scene keys a pose's batch: a pose of one sample shares its library's
 *   key at that clip and time (a batch drawn with that library object, clip and time keeps the same palette, to the
 *   bit; another load of the same file is another library); a blend or a layered pose has its own, new whenever
 *   set_samples, set_layered_samples or set_mask changes the samples or a mask they name.
 * - Kept under the key: copied (*sampled 0), and the copy counts as a use, as a scene's does. Not kept: sampled
 *   (sample_skin itself, the call a scene makes; *sampled 1) and kept under the key when there is room, so the
 *   window's next scene that draws the pose copies it: whichever of the read and the draw comes first samples, and the
 *   other copies. *sampled 1 says the call sampled, not that it kept the palette.
 * - Room: a spare block of the palette's size, or matrices the kept palettes' budget has left. Unlike a scene's
 *   sample, a read frees nothing and evicts no palette to make room, and never marks the use full (a use: a frame, or
 *   16 scenes rendered without one), so a read between a present and the next frame's scene can't push out a palette
 *   that scene would copy, nor stop that scene's own stores. With the budget full the read keeps nothing, and the draw
 *   samples and keeps the palette as before.
 * - The call doesn't make the window's kept palettes: a window that has none (it has drawn no skinned geometry yet, or
 *   freed them, about 8 frames after the last skinned draw and the last read) samples every read and keeps nothing.
 *   Once they exist, reads keep them alive: a palette read at least every 8 or so frames stays kept, and a read that
 *   misses keeps its palette where there is room, also while the window draws nothing skinned.
 * - Read only the skins the window draws the pose with (the skins its model's primitives use): a skin no draw uses
 *   misses every time, so its read samples, saves nothing and keeps a palette nothing copies. Read through the window
 *   that draws the pose (its presents and its scenes rendered into targets share its palettes; another window keeps
 *   its own). sampled: NULL is not written.
 * - Threads: the thread that renders the window's scenes, between its presents and renders into targets, not during
 *   one: the kept palettes have no lock (a scene samples and keeps its palettes on its calling thread; no worker thread
 *   touches them). The pose as for sample_skin: not changed during the call.
 * - The renderer's scene telemetry (package-internal, read by the Swift package and the tests; not in this header): a
 *   draw that copies a palette a read kept counts it among the palettes it copied rather than sampled, though no scene
 *   sampled it, and the sample's time leaves the draw's bone sampling time (the read took it). */
uint32_t btbh_gpu_window_animation_pose_kept_palette(
    BTBHGPUWindow *window,
    const BTBHGPUAnimationPose *pose,
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity,
    uint8_t *sampled
);
/* Defined when btbh_gpu_window_animation_pose_kept_palette exists (since 0.42.0). */
#define BTBH_GPU_HAS_ANIMATION_POSE_KEPT_PALETTE 1
/* Host-set local transforms on a pose's nodes (since 0.46.0, for Be The Bullet Hell v2's procedural bodies: a
 * spring-chain spine bent from code where no clip fits).
 * - After the pose's samples are blended into local transforms (btbh_gpu_animation_pose_set_samples, or
 *   _set_layered_samples and its masks), each listed node's translation, rotation and scale are replaced by the
 *   host's; then the world matrices and the palettes compose as usual, so the node's children follow it.
 * - node_indices: node_count library node indices (btbh_gpu_animation_library_node_count), each at most once, in any
 *   order. In the same order: translations 3 floats a node; rotations 4 (x, y, z, w), each normalised as a clip's
 *   sampled key is, so a rotation that a clip's channel holds gives that channel's bits; scales 3. A NULL array keeps
 *   that part from the blend at every listed node; at least one must be given.
 * - An overridden node with a matrix (glTF's `matrix`) is posed from its parts: the parts not given are the blend's
 *   (the identity's where no sample animates it), not its matrix's.
 * - The pose copies them. They stay until the next call, which replaces them all; set_samples, set_layered_samples and
 *   set_mask leave them. node_count 0, or NULL node_indices, clears them (the arrays unread).
 * - Returns 1, or 0 and leaves the overrides as they were: a NULL pose, node_count above the library's node count, a
 *   node index past the count or the same node twice, every array NULL with nodes listed, a float that isn't finite, a
 *   rotation whose squared length is below 1e-12.
 * - Every read of the pose takes them: the scenes' palettes, btbh_gpu_window_animation_pose_kept_palette,
 *   btbh_gpu_animation_pose_sample_skin, _node_world_matrix, _world_matrices and _sample_local_transforms (which
 *   returns the overridden values). Those still refuse a pose without samples: set its samples too.
 * - Kept palettes: a pose with overrides is kept under its own key, never its library's at a clip and time (one
 *   sample included). A call that changes the overrides' bits (their nodes, order, parts or values after the
 *   normalisation) gives the pose a new key, as set_samples does; the same bits keep it. Cleared, a pose of one sample
 *   shares its library's key again.
 * - Motion vectors (FSR 3): a scene keeps the palette it drew a pose with last frame, as for any other change of the
 *   pose, so a bent body moves.
 * - CPU only: when a palette is sampled, a copy of the given parts at each listed node. Threads: as set_samples. */
uint8_t btbh_gpu_animation_pose_set_node_overrides(
    BTBHGPUAnimationPose *pose,
    const uint32_t *node_indices,
    const float *translations,
    const float *rotations,
    const float *scales,
    uint32_t node_count
);
/* Defined when btbh_gpu_animation_pose_set_node_overrides exists (since 0.46.0). */
#define BTBH_GPU_HAS_ANIMATION_POSE_NODE_OVERRIDES 1
void btbh_gpu_animation_pose_destroy(
    BTBHGPUAnimationPose *pose
);
void btbh_gpu_animation_library_destroy(
    BTBHGPUAnimationLibrary *library
);
void btbh_gpu_window_destroy(BTBHGPUWindow *window);

/* Raw-pixel textures. Pixels are tightly packed RGBA8, row 0 at the top.
 * generate_mipmaps: 0 none, 1 the full chain, n > 1 at most n levels. */
BTBHGPUTexture *btbh_gpu_window_texture_create_rgba8_ex(
    BTBHGPUWindow *window,
    const uint8_t *pixels,
    uint32_t width,
    uint32_t height,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
);
/* A 2D array texture (RFC 0001's functions, since 0.8.0): layer_count layers of one size and colour space, each
 * with its own mips, sampled through the slots that take an array (BTBHGPUSceneWorldDetailTable.map_layers). Every
 * other texture slot (a batch's four, a world detail's three, the canvas's texture and target, the post LUT, the
 * capture destination, the render-to-target target) refuses one with BTBH_GPU_INVALID_ARGUMENT, and so does
 * btbh_gpu_texture_update_rgba8. btbh_gpu_texture_destroy frees it. The report's width, height and mip_count
 * describe one layer.
 * - layer_pixels: layer_count pointers, each to width * height * 4 bytes (tightly packed RGBA8, row 0 at the top).
 * - layer_count: 1..BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS; generate_mipmaps as btbh_gpu_window_texture_create_rgba8_ex
 *   (every layer gets its own chain).
 * - A NULL or out-of-range argument, a NULL layer pointer, or more than 4 GiB to upload: NULL with
 *   BTBH_GPU_INVALID_ARGUMENT and the reason in the report (when there is a report). A device that can't sample a
 *   2D array in the format: BTBH_GPU_MISSING_CAPABILITY. */
#define BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS 256u
BTBHGPUTexture *btbh_gpu_window_texture_array_create_rgba8_ex(
    BTBHGPUWindow *window,
    const uint8_t *const *layer_pixels,
    uint32_t width,
    uint32_t height,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
);
/* The same from image files (PNG, JPG, ...), one per layer, in order, decoded to RGBA8. Every image must have the
 * first one's size: otherwise NULL with BTBH_GPU_INVALID_ARGUMENT, naming the path. A file that can't be read or
 * decoded fails as with btbh_gpu_window_texture_load_ex (BTBH_GPU_DEVICE_FAILURE), and the message names the
 * path. */
BTBHGPUTexture *btbh_gpu_window_texture_array_load_ex(
    BTBHGPUWindow *window,
    const char *const *layer_paths,
    uint32_t layer_count,
    uint8_t generate_mipmaps,
    BTBHGPUTextureFilter filter,
    BTBHGPUTextureWrap wrap,
    BTBHGPUTextureColorSpace color_space,
    BTBHGPUTextureReport *report
);
/* Defined when the two functions above and BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS exist (since 0.8.0). */
#define BTBH_GPU_HAS_TEXTURE_ARRAYS 1
/* A heightfield for BTBHGPUSceneHeightLift (RFC 0012, since 0.11.0): width x height samples, row by row along u
 * (heights[j * width + i]), rows along v; sample (i, j) sits at the texel centre ((i + 0.5) / width,
 * (j + 0.5) / height), so a host whose lattice is (x0 + i * step, z0 + j * step) maps it with
 * world_to_uv = { 1 / (width * step), 1 / (height * step), 0.5 / width - x0 / (width * step),
 * 0.5 / height - z0 / (height * step) }. Kept on the GPU as RGBA16F: the height and its slope along u and v (central
 * differences in heights per sample, one-sided at the edges), filtered bilinearly and clamped at the edges, one mip.
 * The renderer keeps the heights on the CPU too (the opaque sort lifts a lifted batch's depth with them). Heights
 * are stored as half floats: within 8 to 16 units they are rounded to 1/128, so give values within a few hundred
 * units, or normalise them and use height_scale. Only BTBHGPUSceneHeightLift.heightfield takes one: every other
 * texture slot refuses it with BTBH_GPU_INVALID_ARGUMENT (as an array texture), and so does
 * btbh_gpu_texture_update_rgba8. btbh_gpu_texture_destroy frees it. width and height: 2..BTBH_GPU_HEIGHTFIELD_MAX_SIZE.
 * A NULL or out-of-range argument, or a height that isn't finite or lies past +-32768 (halves hold the heights and
 * their differences; the message names the sample): NULL with BTBH_GPU_INVALID_ARGUMENT; a device that can't sample
 * RGBA16F: BTBH_GPU_MISSING_CAPABILITY. report must not be NULL; its width and height are the field's, its mip_count
 * 1. */
BTBHGPUTexture *btbh_gpu_window_heightfield_create(
    BTBHGPUWindow *window,
    const float *heights,
    uint32_t width,
    uint32_t height,
    BTBHGPUTextureReport *report
);
/* Replaces a region of a raw-pixel texture. Submits its own upload, so call it
 * before the scene or canvas present that samples the texture. Only an RGBA8 or RGBA8 sRGB texture takes RGBA8
 * pixels: any other (a one-channel font atlas, BTBH_GPU_FONT_FLAG_R8_ATLAS; a render target, in the swapchain's
 * format, often BGRA8, or RGBA16F with BTBH_GPU_RENDER_TARGET_FRAME_FORMAT) is BTBH_GPU_INVALID_ARGUMENT (since
 * 0.40.0's review; until then only R8 was refused, and the copy wrote 4 bytes a texel into the other formats); so are
 * an array texture (it has layers) and a heightfield (it holds halves). */
BTBHGPUResult btbh_gpu_texture_update_rgba8(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height
);
/* btbh_gpu_texture_update_rgba8_ex's flags (since 0.40.0, RFC 0034). */
enum {
    /* Into the device thread's upload batch (0.26.1), with the mips, instead of a command buffer of its own (on an
     * Adreno 650 about 5.6 ms each), and never cycled: SDL makes no second image. The pixels' staging is the upload
     * pool's, as a create's (btbh_gpu_texture_update_rgba8_ex says when it allocates). */
    BTBH_GPU_TEXTURE_UPDATE_BATCHED = 1u << 0
};
/* btbh_gpu_texture_update_rgba8 with flags (since 0.40.0, RFC 0034); flags 0 is that call. With
 * BTBH_GPU_TEXTURE_UPDATE_BATCHED, for a host that recycles textures instead of destroying and making them (v2's picker
 * maps: a map of a model gone filled with the next model's pixels):
 * - On the thread that made the device the copy and the texture's whole mip chain go into the upload batch (made as
 *   btbh_gpu_texture_update_rgba8 makes them, from level 0); on another thread, or with the batch off
 *   (BTBH_GPU_UPLOAD_BATCH=0), into a command buffer of their own. Either way the texture is never cycled: no second
 *   image. The staging is a range of the upload pool (32 MiB on Vulkan by default), as a create's: it allocates when
 *   the pool grows a chunk, or when the pixels don't fit a free range (larger than the pool, or the pool busy) and get
 *   a transfer buffer of their own; on Metal (no pool) they always get one.
 * - Ordering: frames submitted before the call sample the old pixels (on Vulkan SDL's barriers, on its one queue,
 *   order the copy and the mips' blits after their reads; on Metal its hazard tracking does); frames submitted after
 *   it sample the new ones. A frame recorded and not yet submitted (a scene presented, its canvas not yet) is
 *   submitted after the batch, so it samples the new pixels.
 * What the host guarantees: (1) no frame presented and not yet submitted by its canvas samples the texture, unless
 * that frame should show the new pixels (update after the canvas present, as v2 does: it detaches a map at the top of a
 * present and fills it 9 or more frames later); (2) no compute work of the host's still samples it (SDL's barrier
 * covers the vertex and fragment shaders' reads, which is where the renderer samples textures); (3) one call at a time
 * on the texture, none during its destroy. The texels and mips are btbh_gpu_texture_update_rgba8's, to the byte.
 * Refusals as that call's (a texture not RGBA8 or RGBA8 sRGB, an array texture, a heightfield, a region outside the
 * texture), and
 * BTBH_GPU_INVALID_ARGUMENT for an unknown flag bit; BTBH_GPU_DEVICE_FAILURE when SDL fails (a batch's failure is
 * reported by a later upload, as the batch's other uploads). The load log counts a batched update as a load call
 * (call=texture, update=1); without the flag it prints a call=texture_stream line at BTBH_GPU_LOG_LOADS=2 only. */
BTBHGPUResult btbh_gpu_texture_update_rgba8_ex(
    BTBHGPUTexture *texture,
    const uint8_t *pixels,
    uint32_t x,
    uint32_t y,
    uint32_t width,
    uint32_t height,
    uint32_t flags
);
/* Defined when btbh_gpu_texture_update_rgba8_ex and BTBH_GPU_TEXTURE_UPDATE_BATCHED exist (since 0.40.0). */
#define BTBH_GPU_HAS_TEXTURE_UPDATE_BATCHED 1
/* The SDL_Window behind a BTBH window, for hosts that drive SDL themselves. */
struct SDL_Window *btbh_gpu_window_sdl_window(BTBHGPUWindow *window);

#if defined(__cplusplus)
}
#endif

#include "btbh_gpu_sdf_terrain.h"

#endif
