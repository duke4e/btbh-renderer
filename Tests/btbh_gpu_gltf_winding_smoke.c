/* The glTF winding (0.28.0): the renderer's front faces wind clockwise round their outward normal (the model
 * pipelines' SDL_GPU_FRONTFACE_CLOCKWISE), a glTF's counter-clockwise, and since 0.28.0 the glTF loader reverses each
 * triangle (btbh_gpu_model.c), except an unskinned primitive's under a node whose global transform mirrors (its baked
 * vertices are already clockwise). Before 0.28.0 every glTF primitive, skinned or not, showed its inside under
 * BTBH_GPU_SCENE_CULL_BACK.
 *
 * A unit cube on a ground slab under a high sun with its shadow, seen from above and to the side (its top, its sunlit
 * +x side and its unlit +z side), rendered into a 320 x 240 target and read back, under each sun shadow filter (TENT,
 * SOFT, TENT_PCF):
 * - The reference: the cube as a custom mesh wound clockwise round its outward normals, drawn with CULL_BACK. Its top
 *   is lit and brighter than its sides, its sunlit side brighter than its unlit one.
 * - The same cube from Tests/Fixtures, counter-clockwise outward as glTF has it, with a single-sided material, drawn
 *   with the same batch and material: winding-cube.gltf (indexed) and winding-cube-unindexed.gltf (no indices: its
 *   vertex order is reversed) with CULL_BACK draw the reference to the byte (the same triangles as the reference's);
 *   winding-cube-mirrored.gltf (under a node scaled (-1, 1, 1): not reversed) within MIRRORED_PIXELS pixels and
 *   MIRRORED_LEVELS levels (the mirror maps each face's diagonal onto the other diagonal, so the rasteriser splits each
 *   face differently and the interpolants along the split round differently). Each shows its outside, as above.
 * - winding-cube-skinned.gltf (one joint, an identity inverse bind matrix and a clip that holds the joint still) takes a
 *   bone palette, the identity, so the animated pipeline draws it (production_animated_model.vert and the animated
 *   shadow pipeline), within SKINNED_PIXELS pixels and SKINNED_LEVELS levels of the reference: its vertex shader blends
 *   the palette, multiplies the positions and normals through it and normalises again, so their rounding may differ
 *   from the static shader's. It shows its outside, as above.
 * - CULL_NONE: each cube, the reference's mesh too, draws the reference within the same bounds (double-sided lights as
 *   single-sided).
 * - CULL_FRONT: each cube draws what the reference's mesh draws with CULL_FRONT (its inside) within the same bounds,
 *   and that is NOT the reference (INSIDE_PIXELS and INSIDE_LEVELS at the least): the comparison can fail.
 * - btbh_gpu_model_mesh_copy_indices gives each of winding-cube.gltf's and winding-cube-skinned.gltf's triangles with
 *   its second and third corners swapped, winding-cube-mirrored.gltf's in the file's order (its positions mirrored);
 *   winding-cube-unindexed.gltf has no indices and its positions come reversed in threes. Every triangle each gives is
 *   clockwise round its outward normal.
 * - For the record (no check but the indexed glTF cube drawing the reference to the byte): under a higher sun that
 *   grazes the sunlit side (76 degrees off its normal) with a map four times as coarse, the reference culled back and
 *   none. For each picture the faces' mean levels, and on the sunlit side the jumps between neighbouring pixels along a
 *   row and its spread (the sun shadow's acne would show there as stripes).
 * - Be The Bullet Hell v2's Model Lab stripes (0.28.0): its plain cube close up, 640 x 360, under its frame's sun (28
 *   degrees high, 5 degrees round from the cube's +x side, so +z faces the sun 4.4 degrees past grazing and -z turns
 *   from it as far, each 9.6 texels wide in the map) and its sun matrix (v2-platform camera.rs: its view's up is
 *   forward x right, which turns the camera's winding round, so a culled draw leaves the faces the culling would keep
 *   from the camera's side: CULL_BACK on a clockwise mesh puts its back faces in the map), the map 2048 texels over
 *   19.5 units round the view. SOFT and TENT_PCF; normals out, in (the lab's inside-out cube, 0.27.0's glTF cube) and
 *   smooth; culled back or none; a sun matrix v2's way round or the camera's. Where the map holds a grazing side that is
 *   lit (+z culled none, or culled back under the camera's way round; -z lit through normals turned in, culled back
 *   under v2's) SOFT's receiver plane left it stripes, one a texel (7 a row); since 0.28.0's plane none (checked, with
 *   the cases without stripes before). The smooth cubes are for the record. lab-<filter>-<case>.png when dumping.
 * - Flat normals (0.30.0): glTF 2.0 asks a client to calculate flat normals for a primitive without NORMAL, and to
 *   ignore its TANGENT. The same cube without NORMAL, its triangles winding-cube.gltf's (the same corners in the same
 *   order): flat-cube.gltf (its 8 corners shared by its 36 indices, a uv each, and a TANGENT along +y with w -1 to
 *   ignore), flat-cube-unindexed.gltf (no indices), flat-cube-mirrored.gltf (under a node scaled (-1, 1, 1), its
 *   positions and indices sparse: the base data is wrong where the sparse values put it right) and
 *   flat-cube-skinned.gltf (two joints held still, the +x half's corners on joint 1, the -x half's on joint 0, its node
 *   mirrored, which glTF ignores). Each draws, under every filter and cull above, what its twin with the normals given
 *   draws, to the byte (and so the reference within the twin's bounds). Their mesh copies and their vertices on the
 *   GPU, read back: 36 vertices, each triangle three of its own (indexed: the indices 0..35, reversed as above), each
 *   with its face's outward normal, the renderer's front (clockwise) round it, a unit tangent at right angles to it
 *   (glTF's from the uvs where they have area, else the default; w turned under the mirror), the colour white; the uvs,
 *   joints and weights of the corners they came from; the model's bounds and the skinned cube's joint boxes those of
 *   the shared corners.
 * - Review 1 (0.30.0):
 *   - A small mirror: winding-cube-small-mirror.gltf and flat-cube-small-mirror.gltf, the cube 1000 times as large
 *     under a node scaled (-0.001, 0.001, 0.001) (a determinant of -1e-9, below FLT_EPSILON), draw the cube under the
 *     mirror scaled 1 to the byte, every filter and cull. Before 0.30.0 the normal matrix dropped such a determinant's
 *     sign and their normals pointed inward.
 *   - flat-transformed.gltf: under a scale (1.5, 0.6, 1) after a turn (not its own inverse transpose), the cube without
 *     NORMAL and with it: every normal perpendicular to its baked face (a normal through the transform itself would
 *     lean off it), outward, the flat one the given one's to the byte; two triangles without area keep (0, 1, 0) and +x
 *     through the transforms, nothing not finite.
 *   - flat-corner-limit.gltf: 44,739,243 indices on a triangle without NORMAL, one corner past what a primitive can
 *     draw: the load fails and its message names the primitive.
 *   - Posed: flat-cube-skinned.gltf and its twin skinned by cube-pose.gltf's palette, scale (1.6, 0.7, 1) after a turn
 *     of -35 degrees (normals through the animated shader's cofactor): the twin's picture to the byte, and the cube
 *     posed on the CPU (each face's normal from its posed corners) within the skinned bounds; that cube with its
 *     normals through the palette itself differs (the check can fail).
 *   - A normal map: flat-cube-uv.gltf (no NORMAL, each face's uvs turned or mirrored) takes, triangle by triangle,
 *     the tangents of its twin winding-cube-uv.gltf, which gives glTF's (along increasing u, w so that the bitangent
 *     points up the image), to the byte; drawn with ridges in a normal map (culled back and none) it draws the twin to
 *     the byte, and the ridges change the picture. (Review 2) The same pair under a mirroring node and under a
 *     non-uniform scale after a turn (flat-cube-uv-nodes.gltf, winding-cube-uv-nodes.gltf): the same, the mirror's w
 *     turned.
 * - Primitives with NORMAL load as before 0.30.0, to the byte: winding-cube*.gltf's, skinned-quad.gltf's and
 *   skinned-two-part.gltf's vertices and indices on the GPU, read back, hash to what 0.28.0's loader made of them;
 *   winding-cube.gltf's indices and its vertices' positions, normals, uvs, tangents and colours are the reference
 *   mesh's bytes. With the loader from before 0.30.0 the flat checks fail (8 vertices, each normal (0, 1, 0)) and these
 *   pass.
 *
 * BTBH_WINDING_SMOKE_DUMP=<dir> writes the pictures as PNGs: <filter>-<cube>-<cull>.png, <filter>-ground-back.png (no
 * cube) and grazing-<filter>-<cube>-<cull>.png. It needs a GPU and the production shaders; with no device it is skipped
 * (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define WIDTH 320u
#define HEIGHT 240u
#define PIXELS (WIDTH * HEIGHT)

/* The mirrored cube against the reference: its faces split along their other diagonals (Vulkan here: 1 px, 1 level at
   most). */
#define MIRRORED_PIXELS 64u
#define MIRRORED_LEVELS 2
/* The skinned cube against the reference: the animated vertex shader's rounding (Vulkan here: to the byte). */
#define SKINNED_PIXELS 64u
#define SKINNED_LEVELS 2
/* The inside against the outside, at the least. */
#define INSIDE_PIXELS 2000u
#define INSIDE_LEVELS 32

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static const char *const shader_names[11] = {
    "production_model.vert",
    "production_animated_model.vert",
    "production_shadow_fast.vert",
    "production_shadow_fast.frag",
    "production_shadow.vert",
    "production_animated_shadow.vert",
    "production_shadow.frag",
    "production_model.frag",
    "production_model_unshadowed.frag",
    "production_post.vert",
    "production_post.frag",
};
static char shader_paths[11][1024];

/* ---- Vectors and cameras ---- */

static float dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void cross3(const float a[3], const float b[3], float out[3]) {
    const float x = a[1] * b[2] - a[2] * b[1];
    const float y = a[2] * b[0] - a[0] * b[2];
    const float z = a[0] * b[1] - a[1] * b[0];
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

static void normalize3(float v[3]) {
    const float length = sqrtf(dot3(v, v));
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

static void multiply(const float a[16], const float b[16], float out[16]) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[k * 4 + row] * b[column * 4 + k];
            }
            out[column * 4 + row] = sum;
        }
    }
}

static void invert(const float m[16], float out[16]) {
    double a[4][8];
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            a[row][column] = m[column * 4 + row];
            a[row][column + 4] = row == column ? 1.0 : 0.0;
        }
    }
    for (int pivot = 0; pivot < 4; ++pivot) {
        int best = pivot;
        for (int row = pivot + 1; row < 4; ++row) {
            if (fabs(a[row][pivot]) > fabs(a[best][pivot])) {
                best = row;
            }
        }
        for (int column = 0; column < 8; ++column) {
            const double swap = a[pivot][column];
            a[pivot][column] = a[best][column];
            a[best][column] = swap;
        }
        const double scale = a[pivot][pivot];
        assert(fabs(scale) > 1.0e-12);
        for (int column = 0; column < 8; ++column) {
            a[pivot][column] /= scale;
        }
        for (int row = 0; row < 4; ++row) {
            if (row != pivot) {
                const double factor = a[row][pivot];
                for (int column = 0; column < 8; ++column) {
                    a[row][column] -= factor * a[pivot][column];
                }
            }
        }
    }
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            out[column * 4 + row] = (float)a[row][column + 4];
        }
    }
}

typedef struct SmokeCamera {
    float view_projection[16];
    float inverse[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

/* A camera at `eye` looking at `target` (y up) through `projection`. */
static SmokeCamera look_at(const float eye[3], const float target[3], const float projection[16]) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    normalize3(forward);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    float side[3];
    cross3(forward, world_up, side);
    normalize3(side);
    float up[3];
    cross3(side, forward, up);
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(eye, side), -dot3(eye, up), dot3(eye, forward), 1.0f,
    };
    multiply(projection, view, camera.view_projection);
    invert(camera.view_projection, camera.inverse);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

/* The picture's perspective: 0.6 radians tall, depth 0..1 from 0.1 to 50 units. */
static void perspective(float out[16]) {
    const float near_plane = 0.1f;
    const float far_plane = 50.0f;
    const float h = 1.0f / tanf(0.3f);
    const float aspect = (float)WIDTH / (float)HEIGHT;
    const float r = far_plane / (near_plane - far_plane);
    const float matrix[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    memcpy(out, matrix, sizeof(matrix));
}

/* An orthographic box `half` wide each way round its eye's axis, 1 to 30 units deep (the sun's map). */
static void orthographic(float half, float out[16]) {
    const float rcp = 1.0f / half;
    const float range = 1.0f / (1.0f - 30.0f);
    const float matrix[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range * 1.0f, 1.0f,
    };
    memcpy(out, matrix, sizeof(matrix));
}

/* The ray through a pixel's centre: its origin on the near plane and its direction. */
static void pixel_ray(const SmokeCamera *camera, uint32_t px, uint32_t py, float origin[3], float direction[3]) {
    const float ndc_x = 2.0f * ((float)px + 0.5f) / (float)WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * ((float)py + 0.5f) / (float)HEIGHT;
    float points[2][3];
    for (int which = 0; which < 2; ++which) {
        const float depth = which == 0 ? 0.0f : 0.5f;
        float h[4];
        for (int row = 0; row < 4; ++row) {
            h[row] = camera->inverse[0 * 4 + row] * ndc_x + camera->inverse[1 * 4 + row] * ndc_y +
                camera->inverse[2 * 4 + row] * depth + camera->inverse[3 * 4 + row];
        }
        points[which][0] = h[0] / h[3];
        points[which][1] = h[1] / h[3];
        points[which][2] = h[2] / h[3];
    }
    for (int axis = 0; axis < 3; ++axis) {
        origin[axis] = points[0][axis];
        direction[axis] = points[1][axis] - points[0][axis];
    }
}

/* ---- The cube ---- */

/* The cube stands on the ground: its centre at y = CUBE_LIFT, its local -0.5..0.5 (its bottom a hair above the ground,
   so where it is drawn, culled front, the two don't fight). */
#define CUBE_LIFT 0.502f

static const float cube_normals[6][3] = {
    {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
    {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f},
};

/* Vertex `index` (0..23) of the unit cube, four a face (as the fixtures have them): the face's u = (n.y, n.z, n.x), its
   v = n x u (so u x v = n), corners at (-u, -v), (u, -v), (u, v), (-u, v) halves, the uv along them, the tangent u. */
static void cube_vertex(uint32_t index, float position[3], float normal[3], float tangent[3], float uv[2]) {
    const float *n = cube_normals[index / 4u];
    const uint32_t corner = index % 4u;
    const float u[3] = {n[1], n[2], n[0]};
    float v[3];
    cross3(n, u, v);
    const float su = (corner == 1u || corner == 2u) ? 0.5f : -0.5f;
    const float sv = corner >= 2u ? 0.5f : -0.5f;
    for (int axis = 0; axis < 3; ++axis) {
        position[axis] = 0.5f * n[axis] + su * u[axis] + sv * v[axis];
        normal[axis] = n[axis];
        tangent[axis] = u[axis];
    }
    uv[0] = su + 0.5f;
    uv[1] = sv + 0.5f;
}

/* The fixtures' triangles (index k of 36): corners 0, 1, 2 and 0, 2, 3 of each face, counter-clockwise round its
   outward normal, as glTF wants them. */
static uint32_t file_index(uint32_t k) {
    static const uint32_t pattern[6] = {0u, 1u, 2u, 0u, 2u, 3u};
    return (k / 6u) * 4u + pattern[k % 6u];
}

/* The reference's: the fixtures' with each triangle's second and third corners swapped (clockwise). */
static uint32_t reference_index(uint32_t k) {
    const uint32_t corner = k % 3u;
    const uint32_t first = k - corner;
    return file_index(first + (corner == 0u ? 0u : 3u - corner));
}

/* A vertex as the loader and custom meshes have it: position 3, normal 3, uv 2, tangent 4, colour 4, joints 4,
   weights 4 floats. */
#define VERTEX_FLOATS 24u

/* The reference's vertices and indices: winding-cube.gltf's indices, and its vertices' positions, normals, uvs,
   tangents and colours, as the loader makes them, to the byte (the loader packs the joints and weights its own way). */
static void reference_cube(float vertices[24][VERTEX_FLOATS], uint32_t indices[36]) {
    memset(vertices, 0, 24u * VERTEX_FLOATS * sizeof(float));
    for (uint32_t index = 0u; index < 24u; ++index) {
        float *vertex = vertices[index];
        cube_vertex(index, &vertex[0], &vertex[3], &vertex[8], &vertex[6]);
        vertex[11] = 1.0f;   /* the tangent's handedness */
        for (int channel = 12; channel < 16; ++channel) {
            vertex[channel] = 1.0f;   /* white */
        }
        vertex[20] = 1.0f;   /* joint 0, weight 1 (as the loader leaves an unskinned vertex) */
    }
    for (uint32_t k = 0u; k < 36u; ++k) {
        indices[k] = reference_index(k);
    }
}

static BTBHGPUCustomMesh *create_reference_cube(BTBHGPUWindow *window) {
    float vertices[24][VERTEX_FLOATS];
    uint32_t indices[36];
    reference_cube(vertices, indices);
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u, indices,
        36u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "reference cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* The ground: a level square GROUND_HALF each way round the origin, wound clockwise round +y. */
#define GROUND_HALF 6.0f

static BTBHGPUCustomMesh *create_ground(BTBHGPUWindow *window) {
    float vertices[4][24];
    memset(vertices, 0, sizeof(vertices));
    const float corners[4][2] = {{-1.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, -1.0f}, {-1.0f, -1.0f}};
    for (int corner = 0; corner < 4; ++corner) {
        float *vertex = vertices[corner];
        vertex[0] = corners[corner][0] * GROUND_HALF;
        vertex[2] = corners[corner][1] * GROUND_HALF;
        vertex[4] = 1.0f;
        vertex[6] = 0.5f + 0.5f * corners[corner][0];
        vertex[7] = 0.5f + 0.5f * corners[corner][1];
        vertex[8] = 1.0f;
        vertex[11] = 1.0f;
        for (int channel = 12; channel < 16; ++channel) {
            vertex[channel] = 1.0f;
        }
        vertex[20] = 1.0f;
    }
    /* Corners 0 (-x, +z), 1 (+x, +z), 2 (+x, -z), 3 (-x, -z): 0, 2, 1 runs clockwise seen from above (as the cube's
       top does). */
    const uint32_t indices[6] = {0u, 2u, 1u, 0u, 3u, 2u};
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 4u, indices, 6u,
        &report);
    if (mesh == NULL) {
        fprintf(stderr, "ground: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* ---- The window and the pictures ---- */

typedef enum CubeKind {
    CUBE_MESH = 0,      /* the reference's custom mesh */
    CUBE_GLTF,          /* winding-cube.gltf */
    CUBE_UNINDEXED,     /* winding-cube-unindexed.gltf */
    CUBE_MIRRORED,      /* winding-cube-mirrored.gltf */
    CUBE_SKINNED,       /* winding-cube-skinned.gltf, animated */
    CUBE_SMALL_MIRRORED, /* winding-cube-small-mirror.gltf: 1000 times the cube under a mirror scaled 0.001 */
    CUBE_FLAT,          /* flat-cube.gltf: no NORMAL, 8 shared corners */
    CUBE_FLAT_UNINDEXED, /* flat-cube-unindexed.gltf: no NORMAL, no indices */
    CUBE_FLAT_MIRRORED, /* flat-cube-mirrored.gltf: no NORMAL, under a mirror, sparse */
    CUBE_FLAT_SKINNED,  /* flat-cube-skinned.gltf: no NORMAL, two joints, animated */
    CUBE_FLAT_SMALL_MIRRORED, /* flat-cube-small-mirror.gltf: no NORMAL, under the mirror scaled 0.001 */
    CUBE_KIND_COUNT,
    CUBE_ABSENT = CUBE_KIND_COUNT
} CubeKind;

static const char *const kind_names[CUBE_KIND_COUNT] = {"mesh", "gltf", "unindexed", "mirrored", "skinned",
    "small-mirrored", "flat", "flat-unindexed", "flat-mirrored", "flat-skinned", "flat-small-mirrored"};
static const char *const fixture_names[CUBE_KIND_COUNT] = {
    NULL,
    "winding-cube.gltf",
    "winding-cube-unindexed.gltf",
    "winding-cube-mirrored.gltf",
    "winding-cube-skinned.gltf",
    "winding-cube-small-mirror.gltf",
    "flat-cube.gltf",
    "flat-cube-unindexed.gltf",
    "flat-cube-mirrored.gltf",
    "flat-cube-skinned.gltf",
    "flat-cube-small-mirror.gltf",
};

static bool kind_skinned(int kind) {
    return kind == CUBE_SKINNED || kind == CUBE_FLAT_SKINNED;
}

static bool kind_mirrored(int kind) {
    return kind == CUBE_MIRRORED || kind == CUBE_FLAT_MIRRORED || kind == CUBE_SMALL_MIRRORED ||
        kind == CUBE_FLAT_SMALL_MIRRORED;
}

static bool kind_small(int kind) {
    return kind == CUBE_SMALL_MIRRORED || kind == CUBE_FLAT_SMALL_MIRRORED;
}

/* A flat cube's twin: the same cube with its normals given (winding-cube*.gltf). */
static int flat_twin(int kind) {
    return kind - CUBE_FLAT + CUBE_GLTF;
}

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *ground;
    BTBHGPUCustomMesh *cube;
    BTBHGPUModel *models[CUBE_KIND_COUNT];
    BTBHGPUAnimationLibrary *hold;        /* winding-cube-skinned.gltf's clip */
    BTBHGPUAnimationLibrary *hold_flat;   /* flat-cube-skinned.gltf's (two joints) */
    BTBHGPUTexture *picture;
} SmokeWindow;

static const float eye[3] = {2.4f, 2.3f, 2.9f};
static const float look_target[3] = {0.0f, 0.45f, 0.0f};
static SmokeCamera camera;

/* A sun: toward it (normalised where used), its map's box `half` units each way round the origin. */
typedef struct Sun {
    const char *name;
    float to_sun[3];
    float half;
} Sun;

/* The checks' sun: high (55 degrees), from +x and -z, so the top takes the most light, the +x side some (63 degrees
   off its normal) and the +z side none; the cube's shadow falls on the ground to the camera's left. Its map 8 x 8
   units. */
static const Sun check_sun = {"", {0.55f, 1.0f, -0.45f}, 4.0f};
/* For the record: a higher sun (72 degrees) that grazes the +x side (76 degrees off its normal, past the 73 degrees
   where the SOFT filter's receiver plane clamped before 0.28.0; it clamps at 87 now), its map 32 x 32 units (texels four
   times as wide). */
static const Sun grazing_sun = {"grazing-", {0.25f, 1.0f, -0.2f}, 16.0f};

static const char *const filter_names[BTBH_GPU_SCENE_SHADOW_FILTER_COUNT] = {"tent", "soft", "tent-pcf"};
static const char *const cull_names[BTBH_GPU_SCENE_CULL_COUNT] = {"none", "front", "back"};

static BTBHGPUSceneLighting sun_lighting(const Sun *given, uint8_t filter) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    float to_sun[3] = {given->to_sun[0], given->to_sun[1], given->to_sun[2]};
    normalize3(to_sun);
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.35f;
    lighting.directional_energy = 2.0f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.95f;
    lighting.directional_blue = 0.9f;
    lighting.directional_x = -to_sun[0];
    lighting.directional_y = -to_sun[1];
    lighting.directional_z = -to_sun[2];
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    /* The sun's map: its box round the origin, along the sun, 10 units out. */
    const float sun[3] = {to_sun[0] * 10.0f, to_sun[1] * 10.0f, to_sun[2] * 10.0f};
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    float projection[16];
    orthographic(given->half, projection);
    const SmokeCamera light = look_at(sun, origin, projection);
    memcpy(lighting.directional_shadow_view_projection, light.view_projection,
        sizeof(lighting.directional_shadow_view_projection));
    lighting.directional_shadow_enabled = 1u;
    lighting.directional_shadow_softness = 1.0f;
    lighting.directional_shadow_filter = filter;
    return lighting;
}

/* Reinhard with a white point of 1, no other effect. */
static BTBHGPUScenePost plain_post(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return post;
}

/* One batch's material, the same for every cube: white, the instance's colour, no normal map (normal_scale 0: the
   interpolated normal alone, so the uv and the tangent don't light). */
static BTBHGPUSceneGeometryBatch base_batch(BTBHGPUSceneCullMode cull) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.material_slot = -1;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 0.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = cull;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 1u;
    batch.instance_count = 1u;
    return batch;
}

static void instance(float out[24], float y, const float colour[4]) {
    memset(out, 0, 24u * sizeof(float));
    out[0] = 1.0f;
    out[5] = 1.0f;
    out[10] = 1.0f;
    out[13] = y;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
}

/* The texture's bytes, RGBA (4 a texel), read back through SDL_GPU. */
static uint8_t *read_texture(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    assert(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    const uint32_t size = texture->width * texture->height * 4u;
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    SDL_GPUTextureRegion region;
    SDL_zero(region);
    region.texture = texture->texture;
    region.w = texture->width;
    region.h = texture->height;
    region.d = 1u;
    SDL_GPUTextureTransferInfo destination;
    SDL_zero(destination);
    destination.transfer_buffer = transfer;
    SDL_DownloadFromGPUTexture(copy, &region, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    uint8_t *pixels = malloc(size);
    assert(pixels != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(pixels, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    if (texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
        texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
        for (uint32_t index = 0u; index < size; index += 4u) {
            const uint8_t blue = pixels[index];
            pixels[index] = pixels[index + 2u];
            pixels[index + 2u] = blue;
        }
    }
    return pixels;
}

static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_WINDING_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, WIDTH, HEIGHT, pixels);
}

/* The ground and `cube` (a batch drawn at the cube's place; NULL: none) under `sun` with `filter`, read back, dumped
   as `name`. */
static uint8_t *picture_of(SmokeWindow *smoke, const BTBHGPUSceneGeometryBatch *cube, const Sun *sun, uint8_t filter,
    const char *name) {
    static const float ground_colour[4] = {0.55f, 0.55f, 0.55f, 1.0f};
    static const float cube_colour[4] = {0.9f, 0.6f, 0.35f, 1.0f};
    float instances[2][24];
    BTBHGPUSceneGeometryBatch batches[2];
    instance(instances[0], 0.0f, ground_colour);
    batches[0] = base_batch(BTBH_GPU_SCENE_CULL_BACK);
    batches[0].kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batches[0].custom_mesh = smoke->ground;
    batches[0].first_instance = 0u;
    uint32_t count = 1u;
    if (cube != NULL) {
        instance(instances[1], CUBE_LIFT, cube_colour);
        batches[1] = *cube;
        batches[1].first_instance = 1u;
        batches[1].instance_count = 1u;
        count = 2u;
    }
    const BTBHGPUSceneLighting lighting = sun_lighting(sun, filter);
    const BTBHGPUScenePost post = plain_post();
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(smoke->window, smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5],
        shader_paths[6], shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT,
        WIDTH, HEIGHT, camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post,
        &instances[0][0], count, count, batches, NULL, NULL, count, 20u, 24u, 30u, 255u, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "picture %s: %s\n", name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    uint8_t *pixels = read_texture(smoke->window, smoke->picture);
    dump(name, pixels);
    return pixels;
}

/* The ground and `kind`'s cube (none for CUBE_ABSENT) drawn with `cull` under `sun` with `filter`, read back. */
static uint8_t *picture(SmokeWindow *smoke, CubeKind kind, BTBHGPUSceneCullMode cull, const Sun *sun, uint8_t filter) {
    char name[128];
    (void)snprintf(name, sizeof(name), "%s%s-%s-%s", sun->name, filter_names[filter],
        kind == CUBE_ABSENT ? "ground" : kind_names[kind], cull_names[cull]);
    if (kind == CUBE_ABSENT) {
        return picture_of(smoke, NULL, sun, filter, name);
    }
    BTBHGPUSceneGeometryBatch batch = base_batch(cull);
    if (kind == CUBE_MESH) {
        batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
        batch.custom_mesh = smoke->cube;
    } else {
        batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
        batch.model = smoke->models[kind];
    }
    if (kind_skinned(kind)) {
        batch.animation_library = kind == CUBE_SKINNED ? smoke->hold : smoke->hold_flat;
        batch.animation_index = 0u;
        batch.animation_time = 0.25f;
    }
    return picture_of(smoke, &batch, sun, filter, name);
}

/* ---- Comparisons ---- */

typedef struct Difference {
    uint32_t pixels;   /* that differ in any channel */
    int largest;       /* the largest difference of a channel, in levels */
} Difference;

static Difference difference(const uint8_t *a, const uint8_t *b) {
    Difference result;
    memset(&result, 0, sizeof(result));
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        bool differs = false;
        for (uint32_t channel = 0u; channel < 4u; ++channel) {
            const int d = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
            result.largest = d > result.largest ? d : result.largest;
            differs = differs || d != 0;
        }
        result.pixels += differs ? 1u : 0u;
    }
    return result;
}

static void expect_match(const char *what, const uint8_t *picture_bytes, const uint8_t *reference, uint32_t pixels,
    int levels) {
    const Difference d = difference(picture_bytes, reference);
    printf("%s: %u px differ, largest %d levels (allowed %u px, %d levels)\n", what, d.pixels, d.largest, pixels,
        levels);
    assert(d.pixels <= pixels && d.largest <= levels);
}

static void expect_differ(const char *what, const uint8_t *picture_bytes, const uint8_t *reference) {
    const Difference d = difference(picture_bytes, reference);
    printf("%s: %u px differ, largest %d levels (at least %u px, %d levels: it must NOT match)\n", what, d.pixels,
        d.largest, INSIDE_PIXELS, INSIDE_LEVELS);
    assert(d.pixels >= INSIDE_PIXELS && d.largest >= INSIDE_LEVELS);
}

/* ---- The cube's faces in the picture ---- */

/* The faces the camera sees: the top (+y), the sunlit side (+x) and the unlit side (+z). */
#define FACES 3
static const char *const face_names[FACES] = {"top", "sunlit side", "unlit side"};
static const int face_axes[FACES] = {1, 0, 2};
/* Which face each pixel shows (FACES: none); only pixels whose ray meets the face FACE_INSET inside its edges. */
#define FACE_INSET 0.04f
static uint8_t face_map[PIXELS];

static void map_faces(void) {
    uint32_t counts[FACES] = {0u, 0u, 0u};
    for (uint32_t py = 0u; py < HEIGHT; ++py) {
        for (uint32_t px = 0u; px < WIDTH; ++px) {
            float origin[3];
            float direction[3];
            pixel_ray(&camera, px, py, origin, direction);
            uint8_t found = FACES;
            for (uint8_t face = 0u; face < FACES && found == FACES; ++face) {
                const int axis = face_axes[face];
                const float plane = axis == 1 ? CUBE_LIFT + 0.5f : 0.5f;
                const float t = (plane - origin[axis]) / direction[axis];
                if (!(t > 0.0f)) {
                    continue;
                }
                bool inside = true;
                for (int other = 0; other < 3; ++other) {
                    if (other == axis) {
                        continue;
                    }
                    const float centre = other == 1 ? CUBE_LIFT : 0.0f;
                    const float at = origin[other] + t * direction[other] - centre;
                    inside = inside && fabsf(at) <= 0.5f - FACE_INSET;
                }
                if (inside) {
                    found = face;
                }
            }
            face_map[py * WIDTH + px] = found;
            if (found < FACES) {
                counts[found] += 1u;
            }
        }
    }
    printf("faces in the picture: top %u px, sunlit side %u px, unlit side %u px\n", counts[0], counts[1], counts[2]);
    for (int face = 0; face < FACES; ++face) {
        assert(counts[face] > 1500u);
    }
}

static int level_of(const uint8_t *pixels, uint32_t index) {
    return (int)pixels[index * 4u] + (int)pixels[index * 4u + 1u] + (int)pixels[index * 4u + 2u];
}

typedef struct Faces {
    double mean[FACES];        /* the face's mean level (the channels' mean) */
    uint32_t jumps;            /* sunlit side: neighbouring pixels across a row that differ by over 4 levels */
    double mean_jump;          /* sunlit side: their mean difference, in levels */
    int spread;                /* sunlit side: its brightest pixel less its darkest, in levels */
} Faces;

static Faces faces_of(const uint8_t *pixels) {
    Faces result;
    memset(&result, 0, sizeof(result));
    double sums[FACES] = {0.0, 0.0, 0.0};
    uint32_t counts[FACES] = {0u, 0u, 0u};
    int darkest = 3 * 255;
    int brightest = 0;
    double jump_sum = 0.0;
    uint32_t pairs = 0u;
    for (uint32_t py = 0u; py < HEIGHT; ++py) {
        for (uint32_t px = 0u; px < WIDTH; ++px) {
            const uint32_t index = py * WIDTH + px;
            const uint8_t face = face_map[index];
            if (face >= FACES) {
                continue;
            }
            const int level = level_of(pixels, index);
            sums[face] += (double)level / 3.0;
            counts[face] += 1u;
            if (face == 1u) {
                darkest = level < darkest ? level : darkest;
                brightest = level > brightest ? level : brightest;
                if (px + 1u < WIDTH && face_map[index + 1u] == 1u) {
                    const int jump = abs(level - level_of(pixels, index + 1u));
                    jump_sum += (double)jump / 3.0;
                    pairs += 1u;
                    result.jumps += jump > 12 ? 1u : 0u;
                }
            }
        }
    }
    for (int face = 0; face < FACES; ++face) {
        result.mean[face] = counts[face] > 0u ? sums[face] / (double)counts[face] : 0.0;
    }
    result.mean_jump = pairs > 0u ? jump_sum / (double)pairs : 0.0;
    result.spread = (brightest - darkest + 1) / 3;
    return result;
}

static void print_faces(const char *what, const Faces *faces) {
    printf("%s: %s %.1f, %s %.1f, %s %.1f; sunlit side: %u jumps over 4 levels, mean jump %.2f, spread %d levels\n",
        what, face_names[0], faces->mean[0], face_names[1], faces->mean[1], face_names[2], faces->mean[2],
        faces->jumps, faces->mean_jump, faces->spread);
}

/* The outside under a high sun: the top lit and brighter than the sides, the sunlit side brighter than the unlit. */
static void expect_outside(const char *what, const uint8_t *pixels) {
    const Faces faces = faces_of(pixels);
    print_faces(what, &faces);
    assert(faces.mean[0] > faces.mean[1] + 10.0);
    assert(faces.mean[0] > faces.mean[2] + 40.0);
    assert(faces.mean[1] > faces.mean[2] + 10.0);
}

/* ---- The loaded meshes' triangles ---- */

static void file_position(uint32_t vertex, float position[3]) {
    float normal[3];
    float tangent[3];
    float uv[2];
    cube_vertex(vertex, position, normal, tangent, uv);
}

static bool same_position(const float *a, const float b[3]) {
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

/* Whether the triangle a, b, c winds clockwise round its outward normal (the cube's centre is the origin). */
static bool clockwise_outward(const float *a, const float *b, const float *c) {
    const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float ac[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    float n[3];
    cross3(ab, ac, n);
    const float centroid[3] = {(a[0] + b[0] + c[0]) / 3.0f, (a[1] + b[1] + c[1]) / 3.0f, (a[2] + b[2] + c[2]) / 3.0f};
    return dot3(n, centroid) < 0.0f;
}

static void check_indices(const SmokeWindow *smoke) {
    for (int kind = CUBE_GLTF; kind <= CUBE_SMALL_MIRRORED; ++kind) {
        const BTBHGPUModel *model = smoke->models[kind];
        BTBHGPUModelMeshInfo info;
        memset(&info, 0, sizeof(info));
        assert(btbh_gpu_model_mesh_info(model, 0u, &info) == BTBH_GPU_OK);
        assert(btbh_gpu_model_mesh_info(model, 1u, &info) == BTBH_GPU_INVALID_ARGUMENT);
        const bool unindexed = kind == CUBE_UNINDEXED;
        const bool mirrored = kind_mirrored(kind);
        assert(info.vertex_count == (unindexed ? 36u : 24u));
        assert(info.index_count == (unindexed ? 0u : 36u));
        float positions[36 * 3];
        assert(btbh_gpu_model_mesh_copy_positions(model, 0u, positions, info.vertex_count * 3u) == BTBH_GPU_OK);
        uint32_t indices[36];
        if (unindexed) {
            assert(btbh_gpu_model_mesh_copy_indices(model, 0u, NULL, 0u) == BTBH_GPU_OK);
            assert(btbh_gpu_model_mesh_copy_indices(model, 0u, indices, 36u) == BTBH_GPU_INVALID_ARGUMENT);
            /* Its vertices, in threes, with each triangle's second and third swapped. */
            for (uint32_t k = 0u; k < 36u; ++k) {
                float expected[3];
                file_position(reference_index(k), expected);
                assert(same_position(&positions[k * 3u], expected));
                indices[k] = k;
            }
        } else {
            assert(btbh_gpu_model_mesh_copy_indices(model, 0u, indices, 35u) == BTBH_GPU_INVALID_ARGUMENT);
            assert(btbh_gpu_model_mesh_copy_indices(model, 0u, indices, 36u) == BTBH_GPU_OK);
            for (uint32_t k = 0u; k < 36u; ++k) {
                /* The mirrored cube keeps the file's order; the others swap corners 1 and 2. */
                const uint32_t expected = mirrored ? file_index(k) : reference_index(k);
                if (indices[k] != expected) {
                    fprintf(stderr, "%s: index %u is %u, not %u\n", kind_names[kind], k, indices[k], expected);
                }
                assert(indices[k] == expected);
            }
            for (uint32_t vertex = 0u; vertex < 24u; ++vertex) {
                float expected[3];
                file_position(vertex, expected);
                if (mirrored) {
                    expected[0] = -expected[0];
                }
                assert(same_position(&positions[vertex * 3u], expected));
            }
        }
        for (uint32_t t = 0u; t < 12u; ++t) {
            assert(clockwise_outward(&positions[indices[t * 3u] * 3u], &positions[indices[t * 3u + 1u] * 3u],
                &positions[indices[t * 3u + 2u] * 3u]));
        }
    }
    printf("mesh copies: winding-cube.gltf and winding-cube-skinned.gltf give each file triangle with corners 1 and 2 "
           "swapped, winding-cube-mirrored.gltf and winding-cube-small-mirror.gltf the file's order (their positions "
           "mirrored), "
           "winding-cube-unindexed.gltf no indices and its vertices reversed in threes; every triangle is clockwise "
           "round its outward normal\n");
}

/* The skinned cubes' batches take a bone palette (so the animated pipeline draws them): the identity for each joint
   (one for winding-cube-skinned.gltf, two for flat-cube-skinned.gltf). */
static void check_palette(const SmokeWindow *smoke) {
    for (int kind = CUBE_SKINNED; kind <= CUBE_FLAT_SKINNED; kind += CUBE_FLAT_SKINNED - CUBE_SKINNED) {
        const uint32_t joints = kind == CUBE_SKINNED ? 1u : 2u;
        BTBHGPUSceneGeometryBatch batch = base_batch(BTBH_GPU_SCENE_CULL_BACK);
        batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
        batch.model = smoke->models[kind];
        batch.animation_library = kind == CUBE_SKINNED ? smoke->hold : smoke->hold_flat;
        batch.animation_index = 0u;
        batch.animation_time = 0.25f;
        uint32_t *offsets = NULL;
        uint32_t geometries = 0u;
        float *matrices = NULL;
        uint32_t bones = 0u;
        assert(btbh_gpu_scene_prepare_bones_for_test(&batch, 1u, NULL, &offsets, &geometries, &matrices, &bones,
            NULL));
        assert(geometries == 1u && bones == joints && offsets != NULL && matrices != NULL);
        assert(offsets[0] != UINT32_MAX);
        float largest = 0.0f;
        for (uint32_t element = 0u; element < 16u * joints; ++element) {
            const float identity = element % 16u % 5u == 0u ? 1.0f : 0.0f;
            const float off = fabsf(matrices[offsets[0] * 16u + element] - identity);
            largest = off > largest ? off : largest;
        }
        printf("%s cube: its draw takes a palette of %u bone%s (the animated pipeline), %g off the identity at most\n",
            kind_names[kind], bones, bones == 1u ? "" : "s", (double)largest);
        assert(largest <= 1.0e-6f);
        free(offsets);
        free(matrices);
    }
}

/* ---- The loaded vertices on the GPU ---- */

/* `size` bytes of `buffer` from `offset`, read back through SDL_GPU (after the thread's upload batch). */
static uint8_t *read_buffer(BTBHGPUWindow *window, SDL_GPUBuffer *buffer, uint32_t offset, uint32_t size) {
    SDL_GPUDevice *device = window->device->gpu;
    btbh_gpu_upload_batch_flush(device, BTBH_GPU_UPLOAD_FLUSH_READBACK);
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    SDL_GPUBufferRegion source;
    SDL_zero(source);
    source.buffer = buffer;
    source.offset = offset;
    source.size = size;
    SDL_GPUTransferBufferLocation destination;
    SDL_zero(destination);
    destination.transfer_buffer = transfer;
    SDL_DownloadFromGPUBuffer(copy, &source, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    uint8_t *bytes = malloc(size);
    assert(bytes != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(bytes, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return bytes;
}

/* A loaded primitive's vertices (VERTEX_FLOATS a vertex) and indices (NULL without) as its GPU buffers hold them. */
typedef struct GpuPrimitive {
    float *vertices;
    uint32_t vertex_count;
    uint32_t *indices;
    uint32_t index_count;
} GpuPrimitive;

static GpuPrimitive read_primitive(BTBHGPUWindow *window, const BTBHGPUModel *model, uint32_t mesh) {
    assert(mesh < model->primitive_count);
    const BTBHGPUModelPrimitive *primitive = &model->primitives[mesh];
    GpuPrimitive result;
    memset(&result, 0, sizeof(result));
    const uint32_t vertex_bytes = VERTEX_FLOATS * (uint32_t)sizeof(float);
    assert(primitive->vertex_base >= 0 && primitive->vertex_count > 0u);
    result.vertex_count = primitive->vertex_count;
    result.vertices = (float *)read_buffer(window, primitive->vertex_buffer,
        (uint32_t)primitive->vertex_base * vertex_bytes, primitive->vertex_count * vertex_bytes);
    result.index_count = primitive->index_count;
    if (primitive->index_count > 0u) {
        result.indices = (uint32_t *)read_buffer(window, primitive->index_buffer,
            primitive->first_index * (uint32_t)sizeof(uint32_t), primitive->index_count * (uint32_t)sizeof(uint32_t));
    }
    return result;
}

static void free_primitive(GpuPrimitive *primitive) {
    free(primitive->vertices);
    free(primitive->indices);
    memset(primitive, 0, sizeof(*primitive));
}

/* FNV-1a, 64 bits. */
static uint64_t fnv1a(uint64_t hash, const void *bytes, size_t size) {
    const uint8_t *at = (const uint8_t *)bytes;
    for (size_t index = 0u; index < size; ++index) {
        hash ^= at[index];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

/* The fixtures with NORMAL: each primitive's vertex count, index count, vertex bytes and index bytes on the GPU,
   hashed, as 0.28.0's loader (master 0ff9583b) made them. Their values need no rounding (unit axes, identity or mirroring
   transforms), so any compiler's build makes the same bytes. */
typedef struct NormalFixture {
    const char *name;
    uint32_t meshes;
    uint64_t hashes[2];
} NormalFixture;

static const NormalFixture normal_fixtures[] = {
    {"winding-cube.gltf", 1u, {0x2ec90a94ac91a9f9ull}},
    {"winding-cube-unindexed.gltf", 1u, {0x94cfe98cecc6c701ull}},
    {"winding-cube-mirrored.gltf", 1u, {0xe1b7ab206bd58879ull}},
    {"winding-cube-skinned.gltf", 1u, {0x2ec90a94ac91a9f9ull}},   /* (winding-cube.gltf's: its joint 0 at weight 1) */
    {"skinned-quad.gltf", 1u, {0x7a8de9b381cdccc5ull}},
    {"skinned-two-part.gltf", 2u, {0xbb057a29ea6bae49ull, 0x9713fb43d5bba329ull}},
};

static void check_with_normals(SmokeWindow *smoke) {
    bool same = true;
    for (size_t fixture = 0u; fixture < sizeof(normal_fixtures) / sizeof(normal_fixtures[0]); ++fixture) {
        const NormalFixture *given = &normal_fixtures[fixture];
        char path[1200];
        (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, given->name);
        BTBHGPUModelReport report;
        memset(&report, 0, sizeof(report));
        BTBHGPUModel *model = btbh_gpu_window_model_load(smoke->window, path, &report);
        if (model == NULL) {
            fprintf(stderr, "%s: %s\n", given->name, report.message);
        }
        assert(model != NULL && model->primitive_count == given->meshes);
        for (uint32_t mesh = 0u; mesh < given->meshes; ++mesh) {
            GpuPrimitive gpu = read_primitive(smoke->window, model, mesh);
            uint64_t hash = 0xcbf29ce484222325ull;
            hash = fnv1a(hash, &gpu.vertex_count, sizeof(gpu.vertex_count));
            hash = fnv1a(hash, &gpu.index_count, sizeof(gpu.index_count));
            hash = fnv1a(hash, gpu.vertices, (size_t)gpu.vertex_count * VERTEX_FLOATS * sizeof(float));
            if (gpu.indices != NULL) {
                hash = fnv1a(hash, gpu.indices, (size_t)gpu.index_count * sizeof(uint32_t));
            }
            printf("with NORMAL: %s mesh %u: %u vertices, %u indices, bytes hash %016llx (0.28.0's %016llx)\n",
                given->name, mesh, gpu.vertex_count, gpu.index_count, (unsigned long long)hash,
                (unsigned long long)given->hashes[mesh]);
            same = same && hash == given->hashes[mesh];
            if (fixture == 0u) {
                /* winding-cube.gltf: the reference mesh's positions, normals, uvs, tangents, colours and indices (its
                   joints and weights are packed: weight 1 in slot 1). */
                float vertices[24][VERTEX_FLOATS];
                uint32_t indices[36];
                reference_cube(vertices, indices);
                assert(gpu.vertex_count == 24u && gpu.index_count == 36u);
                for (uint32_t vertex = 0u; vertex < 24u; ++vertex) {
                    assert(memcmp(&gpu.vertices[vertex * VERTEX_FLOATS], vertices[vertex], 16u * sizeof(float)) == 0);
                }
                assert(memcmp(gpu.indices, indices, sizeof(indices)) == 0);
            }
            free_primitive(&gpu);
        }
        btbh_gpu_model_destroy(model);
    }
    printf("with NORMAL: winding-cube.gltf's indices and vertices (but their packed joints and weights) on the GPU are "
           "the reference mesh's, to the byte\n");
    assert(same);
}

/* A flat cube's face for its triangle t (of the file's 12, two a face), the outward normal in the model's space. */
static void face_normal(int kind, uint32_t t, float normal[3]) {
    const float *n = cube_normals[t / 2u];
    normal[0] = kind_mirrored(kind) ? -n[0] : n[0];
    normal[1] = n[1];
    normal[2] = n[2];
}

/* A flat triangle's tangent as glTF has it, in the file's space: from its corners a, b, c and their uvs (NULL: none),
   the direction in which u grows across it (MikkTSpace's on a triangle with vertices of its own), w so that
   cross(normal, tangent) * w points up the image (v shrinking: glTF's uvs run down an image, its normal textures' +Y is
   up). Without uvs, or uvs without area: the default, +x made perpendicular to the normal (+z near the x axis), w 1.
   True when the uvs gave it. */
static bool expected_tangent(const float *const corners[3], const float *const uvs[3], const float normal[3],
    float tangent[4]) {
    if (uvs != NULL) {
        const double du_b = (double)uvs[1][0] - uvs[0][0];
        const double dv_b = (double)uvs[1][1] - uvs[0][1];
        const double du_c = (double)uvs[2][0] - uvs[0][0];
        const double dv_c = (double)uvs[2][1] - uvs[0][1];
        const double area = du_b * dv_c - du_c * dv_b;
        if (area != 0.0) {
            /* The inverse of the uvs' map: the position's derivatives along u and v. */
            double along_u[3];
            double along_v[3];
            for (int axis = 0; axis < 3; ++axis) {
                const double b = (double)corners[1][axis] - corners[0][axis];
                const double c = (double)corners[2][axis] - corners[0][axis];
                along_u[axis] = (dv_c * b - dv_b * c) / area;
                along_v[axis] = (du_b * c - du_c * b) / area;
            }
            const double into = along_u[0] * normal[0] + along_u[1] * normal[1] + along_u[2] * normal[2];
            double length = 0.0;
            for (int axis = 0; axis < 3; ++axis) {
                along_u[axis] -= normal[axis] * into;
                length += along_u[axis] * along_u[axis];
            }
            length = sqrt(length);
            for (int axis = 0; axis < 3; ++axis) {
                tangent[axis] = (float)(along_u[axis] / length);
            }
            float bitangent[3];
            cross3(normal, tangent, bitangent);
            const double up_v = bitangent[0] * along_v[0] + bitangent[1] * along_v[1] + bitangent[2] * along_v[2];
            tangent[3] = up_v > 0.0 ? -1.0f : 1.0f;
            return true;
        }
    }
    const bool near_x = fabsf(normal[0]) >= 0.9f;
    const float axis[3] = {near_x ? 0.0f : 1.0f, 0.0f, near_x ? 1.0f : 0.0f};
    const float along = dot3(normal, axis);
    for (int index = 0; index < 3; ++index) {
        tangent[index] = axis[index] - normal[index] * along;
    }
    normalize3(tangent);
    tangent[3] = 1.0f;
    return false;
}

/* A flat cube's tangent for the file's triangle t, in the model's space: flat-cube.gltf's uvs are its corners'
   (x + 0.5, z + 0.5) (a top and a bottom with area, sides without), flat-cube-unindexed.gltf's winding-cube's, the
   other flat cubes have none; under the mirror x and w turn. */
static bool flat_cube_tangent(int kind, uint32_t t, float tangent[4]) {
    float positions[3][3];
    float uv_values[3][2];
    const float *corners[3];
    const float *uvs[3];
    for (uint32_t c = 0u; c < 3u; ++c) {
        float normal[3];
        float unused[3];
        cube_vertex(file_index(t * 3u + c), positions[c], normal, unused, uv_values[c]);
        if (kind == CUBE_FLAT) {
            uv_values[c][0] = positions[c][0] + 0.5f;
            uv_values[c][1] = positions[c][2] + 0.5f;
        }
        corners[c] = positions[c];
        uvs[c] = uv_values[c];
    }
    const bool has_uvs = kind == CUBE_FLAT || kind == CUBE_FLAT_UNINDEXED;
    const bool from_uvs = expected_tangent(corners, has_uvs ? uvs : NULL, cube_normals[t / 2u], tangent);
    if (kind_mirrored(kind)) {
        tangent[0] = -tangent[0];
        tangent[3] = -tangent[3];
    }
    return from_uvs;
}

static void check_flat(SmokeWindow *smoke) {
    for (int kind = CUBE_FLAT; kind < CUBE_KIND_COUNT; ++kind) {
        const BTBHGPUModel *model = smoke->models[kind];
        const bool unindexed = kind == CUBE_FLAT_UNINDEXED;
        const bool mirrored = kind_mirrored(kind);
        const bool skinned = kind_skinned(kind);
        /* Each triangle has three vertices of its own. */
        BTBHGPUModelMeshInfo info;
        memset(&info, 0, sizeof(info));
        assert(btbh_gpu_model_mesh_info(model, 0u, &info) == BTBH_GPU_OK);
        if (info.vertex_count != 36u) {
            fprintf(stderr, "%s: %u vertices, not 36\n", kind_names[kind], info.vertex_count);
        }
        assert(info.vertex_count == 36u);
        assert(info.index_count == (unindexed ? 0u : 36u));
        float positions[36 * 3];
        assert(btbh_gpu_model_mesh_copy_positions(model, 0u, positions, 36u * 3u) == BTBH_GPU_OK);
        uint32_t indices[36];
        if (unindexed) {
            assert(btbh_gpu_model_mesh_copy_indices(model, 0u, NULL, 0u) == BTBH_GPU_OK);
            for (uint32_t k = 0u; k < 36u; ++k) {
                indices[k] = k;
            }
        } else {
            assert(btbh_gpu_model_mesh_copy_indices(model, 0u, indices, 36u) == BTBH_GPU_OK);
            /* 0..35, each triangle's corners 1 and 2 swapped (the mirrored cube's in order). */
            for (uint32_t k = 0u; k < 36u; ++k) {
                const uint32_t corner = k % 3u;
                const uint32_t expected = mirrored ? k : k - corner + (corner == 0u ? 0u : 3u - corner);
                assert(indices[k] == expected);
            }
        }
        GpuPrimitive gpu = read_primitive(smoke->window, model, 0u);
        assert(gpu.vertex_count == 36u && gpu.index_count == info.index_count);
        assert(unindexed || memcmp(gpu.indices, indices, sizeof(indices)) == 0);
        for (uint32_t k = 0u; k < 36u; ++k) {
            /* The drawn corner k: the file's, mirrored or reversed as its twin's. */
            float expected[3];
            file_position(mirrored ? file_index(k) : reference_index(k), expected);
            if (mirrored) {
                expected[0] = 0.0f - expected[0];
            }
            assert(same_position(&positions[indices[k] * 3u], expected));
            assert(same_position(&gpu.vertices[indices[k] * VERTEX_FLOATS], expected));
        }
        uint32_t from_uvs = 0u;
        for (uint32_t t = 0u; t < 12u; ++t) {
            float normal[3];
            face_normal(kind, t, normal);
            float expected_frame[4];
            from_uvs += flat_cube_tangent(kind, t, expected_frame) ? 1u : 0u;
            const float *corners[3];
            for (uint32_t c = 0u; c < 3u; ++c) {
                corners[c] = &gpu.vertices[indices[t * 3u + c] * VERTEX_FLOATS];
            }
            /* The renderer's front: clockwise round the outward normal. */
            const float ab[3] = {corners[1][0] - corners[0][0], corners[1][1] - corners[0][1],
                corners[1][2] - corners[0][2]};
            const float ac[3] = {corners[2][0] - corners[0][0], corners[2][1] - corners[0][1],
                corners[2][2] - corners[0][2]};
            float turn[3];
            cross3(ab, ac, turn);
            assert(dot3(turn, normal) < 0.0f);
            assert(clockwise_outward(corners[0], corners[1], corners[2]));
            for (uint32_t c = 0u; c < 3u; ++c) {
                const float *vertex = corners[c];
                const float *vertex_normal = &vertex[3];
                const float *uv = &vertex[6];
                const float *tangent = &vertex[8];
                const float *colour = &vertex[12];
                const float *joints = &vertex[16];
                const float *weights = &vertex[20];
                if (!(vertex_normal[0] == normal[0] && vertex_normal[1] == normal[1] &&
                        vertex_normal[2] == normal[2])) {
                    fprintf(stderr, "%s: triangle %u's corner %u has the normal (%g, %g, %g), not (%g, %g, %g)\n",
                        kind_names[kind], t, c, (double)vertex_normal[0], (double)vertex_normal[1],
                        (double)vertex_normal[2], (double)normal[0], (double)normal[1], (double)normal[2]);
                }
                assert(vertex_normal[0] == normal[0] && vertex_normal[1] == normal[1] &&
                    vertex_normal[2] == normal[2]);
                assert(fabsf(dot3(tangent, vertex_normal)) <= 1.0e-6f);
                assert(fabsf(dot3(tangent, tangent) - 1.0f) <= 1.0e-6f);
                if (!(tangent[0] == expected_frame[0] && tangent[1] == expected_frame[1] &&
                        tangent[2] == expected_frame[2] && tangent[3] == expected_frame[3])) {
                    fprintf(stderr, "%s: triangle %u's corner %u has the tangent (%g, %g, %g, %g), not (%g, %g, %g, "
                        "%g)\n", kind_names[kind], t, c, (double)tangent[0], (double)tangent[1], (double)tangent[2],
                        (double)tangent[3], (double)expected_frame[0], (double)expected_frame[1],
                        (double)expected_frame[2], (double)expected_frame[3]);
                }
                assert(tangent[0] == expected_frame[0] && tangent[1] == expected_frame[1] &&
                    tangent[2] == expected_frame[2] && tangent[3] == expected_frame[3]);
                assert(colour[0] == 1.0f && colour[1] == 1.0f && colour[2] == 1.0f && colour[3] == 1.0f);
                /* Its corner's joint (the skinned cube's +x half joint 1, the rest joint 0) at weight 1, as the loader
                   packs it. */
                float expected_joints[4] = {skinned && vertex[0] > 0.0f ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
                float expected_weights[4] = {1.0f, 0.0f, 0.0f, 0.0f};
                btbh_gpu_model_pack_gltf_bone_weights(expected_joints, expected_weights);
                assert(memcmp(joints, expected_joints, sizeof(expected_joints)) == 0);
                assert(memcmp(weights, expected_weights, sizeof(expected_weights)) == 0);
                if (kind == CUBE_FLAT) {
                    /* Its corner's uv: (x + 0.5, z + 0.5). */
                    assert(uv[0] == vertex[0] + 0.5f && uv[1] == vertex[2] + 0.5f);
                } else if (unindexed) {
                    float file_uv[2];
                    float unused[3];
                    float unused_normal[3];
                    cube_vertex(reference_index(indices[t * 3u + c]), unused, unused_normal, unused, file_uv);
                    assert(uv[0] == file_uv[0] && uv[1] == file_uv[1]);
                }
            }
        }
        /* The model's bounds are its twin's; its joint boxes (the TAAU's moving bodies) the twin's (one joint, the
           cube), the skinned cube's those of the corners each of its two joints weighs. */
        const BTBHGPUModel *twin = smoke->models[flat_twin(kind)];
        for (int axis = 0; axis < 3; ++axis) {
            assert(model->minimum[axis] == twin->minimum[axis] && model->maximum[axis] == twin->maximum[axis]);
        }
        const BTBHGPUModelPrimitive *primitive = &model->primitives[0];
        const BTBHGPUModelPrimitive *twin_primitive = &twin->primitives[0];
        assert(primitive->joint_bounds != NULL && twin_primitive->joint_bound_count == 1u);
        if (skinned) {
            assert(primitive->joint_bound_count == 2u);
            for (uint32_t joint = 0u; joint < 2u; ++joint) {
                const float *box = &primitive->joint_bounds[joint * 6u];
                const float x = joint == 0u ? -0.5f : 0.5f;
                assert(box[0] == x && box[1] == -0.5f && box[2] == -0.5f);
                assert(box[3] == x && box[4] == 0.5f && box[5] == 0.5f);
            }
        } else {
            assert(primitive->joint_bound_count == 1u);
            assert(memcmp(primitive->joint_bounds, twin_primitive->joint_bounds, 6u * sizeof(float)) == 0);
        }
        free_primitive(&gpu);
        printf("%s: 36 vertices, three a triangle, each its face's outward normal (the clockwise front round it), a "
               "unit tangent at right angles to it (from the uvs on %u of 12 triangles, else the default), its "
               "corner's attributes; bounds as %s's\n", kind_names[kind], from_uvs, kind_names[flat_twin(kind)]);
    }
}

/* ---- A transform that isn't its own inverse transpose, triangles without area ---- */

/* flat-transformed.gltf: under a node scaled (1.5, 0.6, 1) whose child turns 30 degrees about y and 20 about x, the
   cube without NORMAL (mesh 0), with NORMAL and TANGENT (mesh 1, winding-cube.gltf's) and two triangles without area
   (mesh 2). Every normal of the cubes is perpendicular to its baked triangle (a normal through the transform M rather
   than its inverse transpose would lean off it), outward, the triangle clockwise round it; the flat cube's are the
   given cube's to the byte, triangle by triangle. The triangles without area keep the default: (0, 1, 0) and +x (w 1)
   through the node's transforms, the given cube's top's to the byte; nothing not finite. */
static void check_transformed(SmokeWindow *smoke) {
    BTBHGPUModelReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUModel *model = btbh_gpu_window_model_load(smoke->window, BTBH_GPU_SMOKE_FIXTURE_DIR "/flat-transformed.gltf",
        &report);
    if (model == NULL) {
        fprintf(stderr, "flat-transformed.gltf: %s\n", report.message);
    }
    assert(model != NULL && model->primitive_count == 3u);
    GpuPrimitive cubes[2] = {read_primitive(smoke->window, model, 0u), read_primitive(smoke->window, model, 1u)};
    GpuPrimitive flat = read_primitive(smoke->window, model, 2u);
    assert(cubes[0].vertex_count == 36u && cubes[0].index_count == 36u);
    assert(cubes[1].vertex_count == 24u && cubes[1].index_count == 36u);
    assert(flat.vertex_count == 6u && flat.index_count == 6u);
    /* The cube's centre, baked: the node's transform has no translation. */
    double worst_lean = 0.0;
    for (uint32_t which = 0u; which < 2u; ++which) {
        for (uint32_t t = 0u; t < 12u; ++t) {
            const float *corners[3];
            for (uint32_t c = 0u; c < 3u; ++c) {
                corners[c] = &cubes[which].vertices[cubes[which].indices[t * 3u + c] * VERTEX_FLOATS];
            }
            const float ab[3] = {corners[1][0] - corners[0][0], corners[1][1] - corners[0][1],
                corners[1][2] - corners[0][2]};
            const float ac[3] = {corners[2][0] - corners[0][0], corners[2][1] - corners[0][1],
                corners[2][2] - corners[0][2]};
            float turn[3];
            cross3(ab, ac, turn);
            const float *flat_normal = &cubes[0].vertices[cubes[0].indices[t * 3u] * VERTEX_FLOATS + 3u];
            for (uint32_t c = 0u; c < 3u; ++c) {
                const float *normal = &corners[c][3];
                const float *tangent = &corners[c][8];
                for (int axis = 0; axis < 3; ++axis) {
                    assert(isfinite(normal[axis]) && isfinite(tangent[axis]));
                }
                assert(fabsf(dot3(normal, normal) - 1.0f) <= 1.0e-5f);
                assert(dot3(turn, normal) < 0.0f);
                assert(dot3(normal, corners[c]) > 0.0f);
                const double lean_b = fabs(dot3(normal, ab)) / sqrt(dot3(ab, ab));
                const double lean_c = fabs(dot3(normal, ac)) / sqrt(dot3(ac, ac));
                worst_lean = fmax(worst_lean, fmax(lean_b, lean_c));
                assert(lean_b <= 1.0e-5 && lean_c <= 1.0e-5);
                assert(fabsf(dot3(tangent, normal)) <= 1.0e-5f);
                /* The flat cube's normal is the given cube's, to the byte. */
                assert(memcmp(normal, flat_normal, 3u * sizeof(float)) == 0);
            }
        }
    }
    /* The given cube's top (+y, its vertices 8..11): NORMAL (0, 1, 0), TANGENT (1, 0, 0, 1), as the defaults. */
    const float *top = &cubes[1].vertices[8u * VERTEX_FLOATS];
    for (uint32_t corner = 0u; corner < 6u; ++corner) {
        const float *vertex = &flat.vertices[corner * VERTEX_FLOATS];
        for (uint32_t index = 0u; index < VERTEX_FLOATS; ++index) {
            assert(isfinite(vertex[index]));
        }
        assert(memcmp(&vertex[3], &top[3], 3u * sizeof(float)) == 0);
        assert(memcmp(&vertex[8], &top[8], 4u * sizeof(float)) == 0);
    }
    printf("transformed (scaled (1.5, 0.6, 1) after a turn): the cubes' normals unit, outward, the triangles clockwise "
           "round them, at most %.2g off perpendicular to their faces; the flat cube's the given cube's to the byte; "
           "the triangles without area keep (0, 1, 0) and +x through the transforms, nothing not finite\n",
        worst_lean);
    free_primitive(&cubes[0]);
    free_primitive(&cubes[1]);
    free_primitive(&flat);
    btbh_gpu_model_destroy(model);
}

/* ---- The corner limit ---- */

/* flat-corner-limit.gltf: a triangle without NORMAL drawn by 44,739,243 indices, one corner past the vertices a
   primitive can draw: the load fails, its message naming the primitive. */
static void check_corner_limit(SmokeWindow *smoke) {
    BTBHGPUModelReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUModel *model = btbh_gpu_window_model_load(smoke->window,
        BTBH_GPU_SMOKE_FIXTURE_DIR "/flat-corner-limit.gltf", &report);
    printf("flat-corner-limit.gltf: %s (%s)\n", model == NULL ? "refused" : "loaded", report.message);
    assert(model == NULL && report.result != BTBH_GPU_OK);
    assert(strstr(report.message, "glTF mesh 0 \"limit\" primitive 0") != NULL);
    assert(strstr(report.message, "44739243 corners") != NULL);
}

/* ---- The pictures against the reference ---- */

static void check_filter(SmokeWindow *smoke, uint8_t filter) {
    printf("-- the sun's shadow filter %s\n", filter_names[filter]);
    uint8_t *ground = picture(smoke, CUBE_ABSENT, BTBH_GPU_SCENE_CULL_BACK, &check_sun, filter);
    uint8_t *pictures[CUBE_KIND_COUNT][BTBH_GPU_SCENE_CULL_COUNT];
    for (int kind = 0; kind < CUBE_KIND_COUNT; ++kind) {
        for (int cull = 0; cull < BTBH_GPU_SCENE_CULL_COUNT; ++cull) {
            pictures[kind][cull] = picture(smoke, (CubeKind)kind, (BTBHGPUSceneCullMode)cull, &check_sun, filter);
        }
    }
    const uint8_t *reference = pictures[CUBE_MESH][BTBH_GPU_SCENE_CULL_BACK];
    const uint8_t *inside = pictures[CUBE_MESH][BTBH_GPU_SCENE_CULL_FRONT];
    char what[160];
    /* The reference: the cube (and its shadow) is there, its outside lit as a high sun lights it. */
    const Difference cube = difference(reference, ground);
    printf("%s reference (mesh, back culled): the cube and its shadow cover %u px\n", filter_names[filter],
        cube.pixels);
    assert(cube.pixels > 8000u);
    (void)snprintf(what, sizeof(what), "%s mesh back", filter_names[filter]);
    expect_outside(what, reference);

    for (int kind = 0; kind < CUBE_KIND_COUNT; ++kind) {
        const uint32_t pixels = kind_mirrored(kind) ? MIRRORED_PIXELS : (kind_skinned(kind) ? SKINNED_PIXELS : 0u);
        const int levels = kind_mirrored(kind) ? MIRRORED_LEVELS : (kind_skinned(kind) ? SKINNED_LEVELS : 0);
        if (kind >= CUBE_FLAT) {
            /* Without NORMAL: the twin's pictures (its normals given), to the byte. */
            for (int cull = 0; cull < BTBH_GPU_SCENE_CULL_COUNT; ++cull) {
                (void)snprintf(what, sizeof(what), "%s %s %s against %s (normals given)", filter_names[filter],
                    kind_names[kind], cull_names[cull], kind_names[flat_twin(kind)]);
                expect_match(what, pictures[kind][cull], pictures[flat_twin(kind)][cull], 0u, 0);
            }
        }
        if (kind_small(kind)) {
            /* (0.30.0) Under the mirror scaled 0.001 (a determinant of -1e-9): the cube under the mirror scaled 1,
               to the byte. Before 0.30.0 its normals pointed inward. */
            for (int cull = 0; cull < BTBH_GPU_SCENE_CULL_COUNT; ++cull) {
                (void)snprintf(what, sizeof(what), "%s %s %s against mirrored (scaled 1)", filter_names[filter],
                    kind_names[kind], cull_names[cull]);
                expect_match(what, pictures[kind][cull], pictures[CUBE_MIRRORED][cull], 0u, 0);
            }
        }
        if (kind != CUBE_MESH) {
            (void)snprintf(what, sizeof(what), "%s %s back against the reference", filter_names[filter],
                kind_names[kind]);
            expect_match(what, pictures[kind][BTBH_GPU_SCENE_CULL_BACK], reference, pixels, levels);
            (void)snprintf(what, sizeof(what), "%s %s back", filter_names[filter], kind_names[kind]);
            expect_outside(what, pictures[kind][BTBH_GPU_SCENE_CULL_BACK]);
        }
        (void)snprintf(what, sizeof(what), "%s %s none (double-sided) against the reference", filter_names[filter],
            kind_names[kind]);
        expect_match(what, pictures[kind][BTBH_GPU_SCENE_CULL_NONE], reference, pixels, levels);
        if (kind != CUBE_MESH) {
            (void)snprintf(what, sizeof(what), "%s %s front against the mesh's front (its inside)",
                filter_names[filter], kind_names[kind]);
            expect_match(what, pictures[kind][BTBH_GPU_SCENE_CULL_FRONT], inside, pixels, levels);
        }
    }
    /* The check can fail: the inside is not the reference. */
    (void)snprintf(what, sizeof(what), "%s mesh front (its inside) against the reference", filter_names[filter]);
    expect_differ(what, inside, reference);
    (void)snprintf(what, sizeof(what), "%s mesh front (inside, for the record)", filter_names[filter]);
    const Faces inside_faces = faces_of(inside);
    print_faces(what, &inside_faces);

    free(ground);
    for (int kind = 0; kind < CUBE_KIND_COUNT; ++kind) {
        for (int cull = 0; cull < BTBH_GPU_SCENE_CULL_COUNT; ++cull) {
            free(pictures[kind][cull]);
        }
    }
}

/* ---- Skinned through a palette that isn't its own inverse transpose ---- */

/* The pixels of a and b that differ by more than `levels` in a channel. */
static uint32_t pixels_over(const uint8_t *a, const uint8_t *b, int levels) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PIXELS; ++index) {
        bool over = false;
        for (uint32_t channel = 0u; channel < 4u; ++channel) {
            over = over || abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]) > levels;
        }
        count += over ? 1u : 0u;
    }
    return count;
}

/* The CPU's posed cube with its normals through the palette itself, not its inverse transpose: at least
   POSED_WRONG_PIXELS pixels more than POSED_LEVELS off the right one. */
#define POSED_LEVELS 8
#define POSED_WRONG_PIXELS 2000u

/* cube-pose.gltf's palette, every joint's: its node's scale (1.6, 0.7, 1) times its inverse bind matrix, a turn of -35
   degrees about y (column-major): the cube's sunlit +x side turns toward the camera. */
static void pose_palette(double palette[16]) {
    const double angle = -35.0 * 3.14159265358979323846 / 180.0;
    const double c = cos(angle);
    const double s = sin(angle);
    const double turn[16] = {c, 0.0, -s, 0.0, 0.0, 1.0, 0.0, 0.0, s, 0.0, c, 0.0, 0.0, 0.0, 0.0, 1.0};
    const double scale[3] = {1.6, 0.7, 1.0};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            palette[column * 4 + row] = (row < 3 ? scale[row] : 1.0) * turn[column * 4 + row];
        }
    }
}

/* The cube posed by the palette on the CPU, a custom mesh: its normals each face's own, from its posed corners
   (`wrong`: the bind normal through the palette itself). */
static BTBHGPUCustomMesh *create_posed_cube(BTBHGPUWindow *window, bool wrong) {
    double palette[16];
    pose_palette(palette);
    float vertices[24][VERTEX_FLOATS];
    uint32_t indices[36];
    reference_cube(vertices, indices);
    for (uint32_t face = 0u; face < 6u; ++face) {
        double posed[4][3];
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float *p = vertices[face * 4u + corner];
            for (int row = 0; row < 3; ++row) {
                posed[corner][row] = palette[row] * p[0] + palette[4 + row] * p[1] + palette[8 + row] * p[2];
            }
        }
        double normal[3];
        if (wrong) {
            const float *n = cube_normals[face];
            for (int row = 0; row < 3; ++row) {
                normal[row] = palette[row] * n[0] + palette[4 + row] * n[1] + palette[8 + row] * n[2];
            }
        } else {
            const double e1[3] = {posed[1][0] - posed[0][0], posed[1][1] - posed[0][1], posed[1][2] - posed[0][2]};
            const double e2[3] = {posed[3][0] - posed[0][0], posed[3][1] - posed[0][1], posed[3][2] - posed[0][2]};
            normal[0] = e1[1] * e2[2] - e1[2] * e2[1];
            normal[1] = e1[2] * e2[0] - e1[0] * e2[2];
            normal[2] = e1[0] * e2[1] - e1[1] * e2[0];
            const double outward = normal[0] * posed[0][0] + normal[1] * posed[0][1] + normal[2] * posed[0][2];
            if (outward < 0.0) {
                for (int row = 0; row < 3; ++row) {
                    normal[row] = -normal[row];
                }
            }
        }
        const double length = sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            float *vertex = vertices[face * 4u + corner];
            const float u[3] = {vertex[8], vertex[9], vertex[10]};
            for (int row = 0; row < 3; ++row) {
                vertex[row] = (float)posed[corner][row];
                vertex[3 + row] = (float)(normal[row] / length);
                vertex[8 + row] = (float)(palette[row] * u[0] + palette[4 + row] * u[1] + palette[8 + row] * u[2]);
            }
            normalize3(&vertex[8]);
        }
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u, indices,
        36u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "posed cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* flat-cube-skinned.gltf and its twin (winding-cube-skinned.gltf, normals given) skinned by cube-pose.gltf's palette,
   scale (1.6, 0.7, 1) after a turn about y: not its own inverse transpose, so the animated vertex shader's cofactor
   turns the normals otherwise than the palette would. The flat cube draws its twin to the byte, and the cube posed on
   the CPU (each face's normal from its posed corners) within the skinned bounds (SKINNED_PIXELS, SKINNED_LEVELS: the
   GPU skins the positions and normals, the CPU poses them); that cube with its normals through the palette itself is
   off on at least POSED_WRONG_PIXELS. */
static void check_posed(SmokeWindow *smoke) {
    BTBHGPUAnimationLibraryReport library_report;
    memset(&library_report, 0, sizeof(library_report));
    BTBHGPUAnimationLibrary *pose = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/cube-pose.gltf",
        &library_report);
    if (pose == NULL) {
        fprintf(stderr, "cube-pose.gltf: %s\n", library_report.message);
    }
    assert(pose != NULL);
    BTBHGPUCustomMesh *meshes[2] = {create_posed_cube(smoke->window, false), create_posed_cube(smoke->window, true)};
    const uint8_t filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT;
    uint8_t *posed[2];
    const int models[2] = {CUBE_FLAT_SKINNED, CUBE_SKINNED};
    for (int which = 0; which < 2; ++which) {
        BTBHGPUSceneGeometryBatch batch = base_batch(BTBH_GPU_SCENE_CULL_BACK);
        batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
        batch.model = smoke->models[models[which]];
        batch.animation_library = pose;
        batch.animation_index = 0u;
        batch.animation_time = 0.25f;
        char name[64];
        (void)snprintf(name, sizeof(name), "posed-%s", kind_names[models[which]]);
        posed[which] = picture_of(smoke, &batch, &check_sun, filter, name);
    }
    uint8_t *cpu[2];
    for (int which = 0; which < 2; ++which) {
        BTBHGPUSceneGeometryBatch batch = base_batch(BTBH_GPU_SCENE_CULL_BACK);
        batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
        batch.custom_mesh = meshes[which];
        cpu[which] = picture_of(smoke, &batch, &check_sun, filter, which == 0 ? "posed-cpu" : "posed-cpu-wrong");
    }
    expect_match("posed flat-skinned against skinned (normals given)", posed[0], posed[1], 0u, 0);
    expect_match("posed flat-skinned against the cube posed on the CPU", posed[0], cpu[0], SKINNED_PIXELS,
        SKINNED_LEVELS);
    const uint32_t wrong = pixels_over(cpu[1], cpu[0], POSED_LEVELS);
    const uint32_t wrong_skinned = pixels_over(posed[0], cpu[1], POSED_LEVELS);
    printf("the CPU's cube with its normals through the palette itself: %u px over %d levels off the right one, %u off "
           "the skinned flat cube (at least %u: the check can fail)\n", wrong, POSED_LEVELS, wrong_skinned,
        POSED_WRONG_PIXELS);
    assert(wrong >= POSED_WRONG_PIXELS && wrong_skinned >= POSED_WRONG_PIXELS);
    for (int which = 0; which < 2; ++which) {
        free(posed[which]);
        free(cpu[which]);
        btbh_gpu_custom_mesh_destroy(meshes[which]);
    }
    btbh_gpu_animation_library_destroy(pose);
}

/* ---- A normal map on a cube without NORMAL ---- */

/* The normal map: 32 x 32 texels, linear, rg a tangent-space normal (OpenGL +Y): four ridges across u (x tilting
   -0.55..0.55 round the texture), every texel leaning 0.3 up the image (+Y). */
static BTBHGPUTexture *create_ridges(BTBHGPUWindow *window) {
    uint8_t pixels[32u * 32u * 4u];
    for (uint32_t y = 0u; y < 32u; ++y) {
        for (uint32_t x = 0u; x < 32u; ++x) {
            uint8_t *texel = &pixels[(y * 32u + x) * 4u];
            const double tilt = 0.55 * sin(2.0 * 3.14159265358979323846 * ((double)x + 0.5) / 8.0);
            texel[0] = (uint8_t)lround(127.5 + 127.5 * tilt);
            texel[1] = (uint8_t)lround(127.5 + 127.5 * 0.3);
            texel[2] = 255u;
            texel[3] = 255u;
        }
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 32u, 32u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &report);
    if (texture == NULL) {
        fprintf(stderr, "ridges: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

static BTBHGPUModel *load_fixture(SmokeWindow *smoke, const char *name) {
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, name);
    BTBHGPUModelReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUModel *model = btbh_gpu_window_model_load(smoke->window, path, &report);
    if (model == NULL) {
        fprintf(stderr, "%s: %s\n", name, report.message);
    }
    assert(model != NULL);
    return model;
}

/* flat-cube-uv.gltf (no NORMAL; each face's uvs turned a quarter more than the last, the second and fifth faces'
   mirrored in u) and its twin winding-cube-uv.gltf, whose TANGENT is glTF's (along increasing u; w so that
   cross(normal, tangent) * w points up the image, v shrinking, as the normal texture's +Y); and the same pair twice
   over, flat-cube-uv-nodes.gltf and winding-cube-uv-nodes.gltf: under a mirroring node, and under a non-uniform scale
   after a turn. Read back, each flat primitive's normals and tangents are its twin's to the byte, triangle by triangle
   (under the mirror each w the plain cube's turned); drawn with the ridges, culled back and none, each flat model draws
   its twin to the byte, and the ridges change it (it is not the model drawn without them). */
static void check_normal_map(SmokeWindow *smoke) {
    static const char *const names[2][2] = {
        {"flat-cube-uv.gltf", "winding-cube-uv.gltf"},
        {"flat-cube-uv-nodes.gltf", "winding-cube-uv-nodes.gltf"},
    };
    static const char *const pair_names[2] = {"uv cube", "uv cubes under a mirror and a stretched turn"};
    BTBHGPUTexture *ridges = create_ridges(smoke->window);
    float plain_w[12];
    for (int pair = 0; pair < 2; ++pair) {
        BTBHGPUModel *models[2] = {load_fixture(smoke, names[pair][0]), load_fixture(smoke, names[pair][1])};
        const uint32_t primitives = pair == 0 ? 1u : 2u;
        assert(models[0]->primitive_count == primitives && models[1]->primitive_count == primitives);
        uint32_t turned = 0u;
        for (uint32_t primitive = 0u; primitive < primitives; ++primitive) {
            GpuPrimitive flat = read_primitive(smoke->window, models[0], primitive);
            GpuPrimitive given = read_primitive(smoke->window, models[1], primitive);
            assert(flat.vertex_count == 36u && given.vertex_count == 24u);
            for (uint32_t t = 0u; t < 12u; ++t) {
                const float *given_tangent = &given.vertices[given.indices[t * 3u] * VERTEX_FLOATS + 8u];
                for (uint32_t c = 0u; c < 3u; ++c) {
                    const float *vertex = &flat.vertices[flat.indices[t * 3u + c] * VERTEX_FLOATS];
                    if (memcmp(&vertex[8], given_tangent, 4u * sizeof(float)) != 0) {
                        fprintf(stderr, "%s, primitive %u: triangle %u's tangent (%g, %g, %g, %g), the twin's (%g, %g, "
                            "%g, %g)\n", names[pair][0], primitive, t, (double)vertex[8], (double)vertex[9],
                            (double)vertex[10], (double)vertex[11], (double)given_tangent[0],
                            (double)given_tangent[1], (double)given_tangent[2], (double)given_tangent[3]);
                    }
                    assert(memcmp(&vertex[8], given_tangent, 4u * sizeof(float)) == 0);
                    assert(memcmp(&vertex[3], &given.vertices[given.indices[t * 3u + c] * VERTEX_FLOATS + 3u],
                        3u * sizeof(float)) == 0);
                    assert(fabsf(dot3(&vertex[3], &vertex[8])) <= 1.0e-5f);
                }
                if (pair == 0) {
                    float fallback[4];
                    (void)expected_tangent(NULL, NULL, cube_normals[t / 2u], fallback);
                    turned += memcmp(given_tangent, fallback, 4u * sizeof(float)) != 0 ? 1u : 0u;
                    plain_w[t] = given_tangent[3];
                } else {
                    /* Under the mirror (primitive 0) the handedness turns; under the stretched turn it stays. */
                    assert(given_tangent[3] == (primitive == 0u ? -plain_w[t] : plain_w[t]));
                }
            }
            free_primitive(&flat);
            free_primitive(&given);
        }
        if (pair == 0) {
            printf("uv cube: the flat cube's tangents are the twin's glTF tangents to the byte; %u of 12 triangles' "
                   "differ from the default frame (their ridges would turn with it)\n", turned);
            assert(turned >= 8u);
        } else {
            printf("uv cubes under a mirror and a stretched turn: each flat primitive's normals and tangents are the "
                   "twin's to the byte (the mirror's w turned)\n");
        }
        const uint8_t filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT;
        static const BTBHGPUSceneCullMode culls[2] = {BTBH_GPU_SCENE_CULL_BACK, BTBH_GPU_SCENE_CULL_NONE};
        for (int which_cull = 0; which_cull < 2; ++which_cull) {
            uint8_t *mapped[2];
            for (int which = 0; which < 2; ++which) {
                BTBHGPUSceneGeometryBatch batch = base_batch(culls[which_cull]);
                batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
                batch.model = models[which];
                batch.normal_texture = ridges;
                batch.normal_scale = 1.0f;
                char name[64];
                (void)snprintf(name, sizeof(name), "ridges%s-%s-%s", pair == 0 ? "" : "-nodes",
                    which == 0 ? "flat" : "given", cull_names[culls[which_cull]]);
                mapped[which] = picture_of(smoke, &batch, &check_sun, filter, name);
            }
            BTBHGPUSceneGeometryBatch plain = base_batch(culls[which_cull]);
            plain.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
            plain.model = models[0];
            uint8_t *unmapped = picture_of(smoke, &plain, &check_sun, filter, pair == 0 ? "ridges-none" :
                "ridges-nodes-none");
            char what[160];
            (void)snprintf(what, sizeof(what), "ridges on the flat %s %s against the twin (normals and tangents given)",
                pair_names[pair], cull_names[culls[which_cull]]);
            expect_match(what, mapped[0], mapped[1], 0u, 0);
            const Difference ridged = difference(mapped[0], unmapped);
            printf("ridges on the flat %s %s against no normal map: %u px differ, largest %d levels (at least 4000 "
                   "px, 24 levels)\n", pair_names[pair], cull_names[culls[which_cull]], ridged.pixels, ridged.largest);
            assert(ridged.pixels >= 4000u && ridged.largest >= 24);
            free(mapped[0]);
            free(mapped[1]);
            free(unmapped);
        }
        btbh_gpu_model_destroy(models[0]);
        btbh_gpu_model_destroy(models[1]);
    }
    btbh_gpu_texture_destroy(ridges);
}

/* For the record, under the grazing sun: the reference's sunlit side culled back and none (and the two pictures
   against each other), where the sun's shadow acne would show; the indexed glTF cube draws the reference there too. */
static void probe_grazing(SmokeWindow *smoke, uint8_t filter) {
    uint8_t *back = picture(smoke, CUBE_MESH, BTBH_GPU_SCENE_CULL_BACK, &grazing_sun, filter);
    uint8_t *none = picture(smoke, CUBE_MESH, BTBH_GPU_SCENE_CULL_NONE, &grazing_sun, filter);
    uint8_t *gltf = picture(smoke, CUBE_GLTF, BTBH_GPU_SCENE_CULL_BACK, &grazing_sun, filter);
    char what[160];
    (void)snprintf(what, sizeof(what), "grazing %s mesh back", filter_names[filter]);
    const Faces back_faces = faces_of(back);
    print_faces(what, &back_faces);
    (void)snprintf(what, sizeof(what), "grazing %s mesh none", filter_names[filter]);
    const Faces none_faces = faces_of(none);
    print_faces(what, &none_faces);
    const Difference d = difference(none, back);
    printf("grazing %s mesh none against back (for the record): %u px differ, largest %d levels\n",
        filter_names[filter], d.pixels, d.largest);
    (void)snprintf(what, sizeof(what), "grazing %s gltf back against the mesh's", filter_names[filter]);
    expect_match(what, gltf, back, 0u, 0);
    free(back);
    free(none);
    free(gltf);
}

/* ---- The Model Lab's stripes (Be The Bullet Hell v2) ---- */

/* v2's lab frame (a RenderDoc capture of its plain cube, 2026-12-04): a cube 2.11 units a side seen close up under a
   sun 28 degrees high whose map, 2048 texels a side, covers 19.5 units round the view (v2-platform camera.rs
   sun_shadow_view_projection), from 5 degrees round the cube's +x side. One side faces the sun 4.4 degrees past
   grazing (+z here, 9.6 of the map's texels wide), the opposite one turns from it as far (-z). */
#define LAB_WIDTH 640u
#define LAB_HEIGHT 360u
#define LAB_PIXELS (LAB_WIDTH * LAB_HEIGHT)
#define LAB_EDGE 2.11f
#define LAB_RADIUS 19.5f
/* A grazing side without stripes: its brightest pixel less its darkest, in levels, at most (6 on Vulkan here; room
   for another GPU's rounding: the stripes it guards against spread 12 to 19). */
#define LAB_SPREAD 11

static const float lab_to_sun[3] = {0.87958f, 0.46947f, 0.07695f};

/* The sun's matrix as v2 makes it (`mirrored`: its view's up is forward x right, so the map sees every triangle wound
   the other way round from the camera, which looks along +forward with up = right x forward), or with up = right x
   forward (as this smoke's look_at and the camera agree). */
static void lab_sun_matrix(bool mirrored, float out[16]) {
    const float forward[3] = {-lab_to_sun[0], -lab_to_sun[1], -lab_to_sun[2]};
    const float back[3] = {0.0f, 0.0f, -1.0f};
    float right[3];
    cross3(back, forward, right);
    normalize3(right);
    float up[3];
    if (mirrored) {
        cross3(forward, right, up);
    } else {
        cross3(right, forward, up);
    }
    const float depth = LAB_RADIUS * 2.0f + 50.0f;
    const float centre[3] = {0.0f, 0.5f * LAB_EDGE, 0.0f};
    const float eye_at[3] = {centre[0] - forward[0] * depth, centre[1] - forward[1] * depth,
        centre[2] - forward[2] * depth};
    const float far_plane = depth * 2.0f;
    const float view[16] = {
        right[0], up[0], forward[0], 0.0f,
        right[1], up[1], forward[1], 0.0f,
        right[2], up[2], forward[2], 0.0f,
        -dot3(eye_at, right), -dot3(eye_at, up), -dot3(eye_at, forward), 1.0f,
    };
    const float projection[16] = {
        1.0f / LAB_RADIUS, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f / LAB_RADIUS, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f / far_plane, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };
    multiply(projection, view, out);
}

/* The lab's camera: 0.8 radians tall, close up. */
static SmokeCamera lab_camera(const float at[3]) {
    const float near_plane = 0.1f;
    const float far_plane = 100.0f;
    const float h = 1.0f / tanf(0.4f);
    const float aspect = (float)LAB_WIDTH / (float)LAB_HEIGHT;
    const float r = far_plane / (near_plane - far_plane);
    const float projection[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    const float target[3] = {0.0f, 0.5f * LAB_EDGE, 0.0f};
    return look_at(at, target, projection);
}

/* The cubes: the reference's mesh (normals outward), the same mesh with its normals turned in (v2's inside-out test
   cube, or 0.27.0's glTF cube, whose back faces turned their outward normals in) and with smooth normals (each corner's
   along its diagonal, as a smooth-shaded body's round its terminator). */
typedef enum LabNormals { LAB_NORMALS_OUT = 0, LAB_NORMALS_IN, LAB_NORMALS_SMOOTH, LAB_NORMALS_COUNT } LabNormals;

static BTBHGPUCustomMesh *create_lab_cube(BTBHGPUWindow *window, LabNormals normals) {
    float vertices[24][24];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t index = 0u; index < 24u; ++index) {
        float *vertex = vertices[index];
        cube_vertex(index, &vertex[0], &vertex[3], &vertex[8], &vertex[6]);
        if (normals == LAB_NORMALS_IN) {
            vertex[3] = -vertex[3];
            vertex[4] = -vertex[4];
            vertex[5] = -vertex[5];
        } else if (normals == LAB_NORMALS_SMOOTH) {
            vertex[3] = vertex[0];
            vertex[4] = vertex[1];
            vertex[5] = vertex[2];
            normalize3(&vertex[3]);
        }
        vertex[11] = 1.0f;
        for (int channel = 12; channel < 16; ++channel) {
            vertex[channel] = 1.0f;
        }
        vertex[20] = 1.0f;
    }
    for (uint32_t k = 0u; k < 36u; ++k) {
        indices[k] = reference_index(k);
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u, indices,
        36u, &report);
    assert(mesh != NULL);
    return mesh;
}

/* Which side of the lab's cube each pixel shows (0 +x, 1 -x, 2 +y, 3 +z, 4 -z; 5 none), its hit 3 % of the edge
   inside the side's edges. */
static uint8_t lab_side_at(const SmokeCamera *view, uint32_t px, uint32_t py) {
    const float ndc_x = 2.0f * ((float)px + 0.5f) / (float)LAB_WIDTH - 1.0f;
    const float ndc_y = 1.0f - 2.0f * ((float)py + 0.5f) / (float)LAB_HEIGHT;
    float points[2][3];
    for (int which = 0; which < 2; ++which) {
        const float depth = which == 0 ? 0.0f : 0.5f;
        float h[4];
        for (int row = 0; row < 4; ++row) {
            h[row] = view->inverse[0 * 4 + row] * ndc_x + view->inverse[1 * 4 + row] * ndc_y +
                view->inverse[2 * 4 + row] * depth + view->inverse[3 * 4 + row];
        }
        for (int axis = 0; axis < 3; ++axis) {
            points[which][axis] = h[axis] / h[3];
        }
    }
    const float half = 0.5f * LAB_EDGE;
    const float centre[3] = {0.0f, half, 0.0f};
    float best = 1.0e30f;
    uint8_t side = 5u;
    static const int axes[5] = {0, 0, 1, 2, 2};
    static const float signs[5] = {1.0f, -1.0f, 1.0f, 1.0f, -1.0f};
    for (uint8_t s = 0u; s < 5u; ++s) {
        const int axis = axes[s];
        const float direction = points[1][axis] - points[0][axis];
        const float t = (centre[axis] + signs[s] * half - points[0][axis]) / direction;
        if (!(t > 0.0f) || t >= best) {
            continue;
        }
        bool inside = true;
        for (int other = 0; other < 3; ++other) {
            if (other != axis) {
                const float at = points[0][other] + t * (points[1][other] - points[0][other]) - centre[other];
                inside = inside && fabsf(at) <= half * 0.97f;
            }
        }
        if (inside) {
            best = t;
            side = s;
        }
    }
    return side;
}

typedef struct Stripes {
    uint32_t pixels;    /* of the side */
    double mean;        /* its mean level */
    double bands;       /* light bands a row crosses, on average over the rows the side fills 40 pixels of: falls of 3
                           levels from a row's last maximum (after a rise of 3 from its last minimum) */
    int spread;         /* its brightest pixel less its darkest, in levels */
} Stripes;

static Stripes stripes_of(const SmokeCamera *view, const uint8_t *pixels, uint8_t side) {
    Stripes result;
    memset(&result, 0, sizeof(result));
    double sum = 0.0;
    int darkest = 255;
    int brightest = 0;
    uint32_t rows = 0u;
    uint32_t falls = 0u;
    for (uint32_t py = 0u; py < LAB_HEIGHT; ++py) {
        double row[LAB_WIDTH];
        uint32_t n = 0u;
        for (uint32_t px = 0u; px < LAB_WIDTH; ++px) {
            if (lab_side_at(view, px, py) != side) {
                continue;
            }
            const int level = level_of(pixels, py * LAB_WIDTH + px) / 3;
            sum += (double)level;
            darkest = level < darkest ? level : darkest;
            brightest = level > brightest ? level : brightest;
            row[n++] = (double)level;
        }
        result.pixels += n;
        if (n < 40u) {
            continue;
        }
        rows += 1u;
        double extreme = row[0];
        bool falling = false;
        for (uint32_t i = 1u; i < n; ++i) {
            const double p = row[i];
            if (!falling) {
                if (p > extreme) {
                    extreme = p;
                } else if (extreme - p >= 3.0) {
                    falls += 1u;
                    falling = true;
                    extreme = p;
                }
            } else if (p < extreme) {
                extreme = p;
            } else if (p - extreme >= 3.0) {
                falling = false;
                extreme = p;
            }
        }
    }
    result.mean = result.pixels > 0u ? sum / (double)result.pixels : 0.0;
    result.bands = rows > 0u ? (double)falls / (double)rows : 0.0;
    result.spread = result.pixels > 0u ? brightest - darkest : 0;
    return result;
}

typedef struct LabCase {
    const char *name;
    bool mirrored;      /* v2's sun matrix */
    LabNormals normals;
    BTBHGPUSceneCullMode cull;
    bool sunward_side;  /* the camera on the +z side (the side 4.4 degrees past grazing toward the sun), else -z */
    bool checked;       /* its grazing side must show no stripes (the others are for the record) */
} LabCase;

static const LabCase lab_cases[] = {
    /* v2's panels: the side turned from the sun lit through normals turned in (0.27.0's CCW cube culled front, or an
       inside-out file culled back): the map holds the sides turned from the sun, the side itself among them. */
    {"v2-in-back", true, LAB_NORMALS_IN, BTBH_GPU_SCENE_CULL_BACK, false, true},
    /* Double-sided: the map holds the nearest, the sides toward the sun; the side lies behind the cube. */
    {"v2-in-none", true, LAB_NORMALS_IN, BTBH_GPU_SCENE_CULL_NONE, false, false},
    /* 0.28.0's bodies in v2: clockwise, normals out, culled back: the map holds the sides turned from the sun. */
    {"v2-out-back", true, LAB_NORMALS_OUT, BTBH_GPU_SCENE_CULL_BACK, false, true},
    {"v2-out-back-sunward", true, LAB_NORMALS_OUT, BTBH_GPU_SCENE_CULL_BACK, true, true},
    /* The same with smooth normals: where they turn to the sun on the side turned from it, the side is lit and
       compared against itself. */
    {"v2-smooth-back", true, LAB_NORMALS_SMOOTH, BTBH_GPU_SCENE_CULL_BACK, false, false},
    /* And double-sided (as v2 drew its skinned bodies before 0.28.0): the map holds the sides toward the sun. */
    {"v2-smooth-none", true, LAB_NORMALS_SMOOTH, BTBH_GPU_SCENE_CULL_NONE, false, false},
    /* The side toward the sun in the map: v2 double-sided, or culled back under a sun matrix the camera's way round. */
    {"v2-out-none-sunward", true, LAB_NORMALS_OUT, BTBH_GPU_SCENE_CULL_NONE, true, true},
    {"native-out-back-sunward", false, LAB_NORMALS_OUT, BTBH_GPU_SCENE_CULL_BACK, true, true},
};

static void probe_lab_stripes(BTBHGPUDevice *device) {
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH lab stripes",
        .width = LAB_WIDTH,
        .height = LAB_HEIGHT,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    BTBHGPUWindow *window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(window != NULL);
    assert(btbh_gpu_window_claim(device, window, &window_report) == BTBH_GPU_OK);
    BTBHGPUCustomMesh *ground = create_ground(window);
    BTBHGPUCustomMesh *cubes[LAB_NORMALS_COUNT];
    for (int normals = 0; normals < LAB_NORMALS_COUNT; ++normals) {
        cubes[normals] = create_lab_cube(window, (LabNormals)normals);
    }
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(window, LAB_WIDTH, LAB_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_NEAREST, &texture_report);
    assert(target != NULL);
    static const float eye_from_shade[3] = {2.6f, 3.0f, -3.6f};
    static const float eye_from_sun[3] = {2.6f, 3.0f, 3.6f};
    static const uint8_t filters[2] = {BTBH_GPU_SCENE_SHADOW_FILTER_SOFT, BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF};
    for (uint32_t f = 0u; f < 2u; ++f) {
        for (uint32_t c = 0u; c < sizeof(lab_cases) / sizeof(lab_cases[0]); ++c) {
            const LabCase *lab = &lab_cases[c];
            const SmokeCamera view = lab_camera(lab->sunward_side ? eye_from_sun : eye_from_shade);
            BTBHGPUSceneLighting lighting = sun_lighting(&check_sun, filters[f]);
            lighting.directional_x = -lab_to_sun[0];
            lighting.directional_y = -lab_to_sun[1];
            lighting.directional_z = -lab_to_sun[2];
            lighting.directional_energy = 4.8f;
            lighting.ambient_energy = 0.6f;
            lab_sun_matrix(lab->mirrored, lighting.directional_shadow_view_projection);
            static const float ground_colour[4] = {0.55f, 0.55f, 0.55f, 1.0f};
            static const float cube_colour[4] = {0.9f, 0.6f, 0.35f, 1.0f};
            float instances[2][24];
            instance(instances[0], 0.0f, ground_colour);
            instance(instances[1], 0.502f * LAB_EDGE, cube_colour);
            instances[1][0] = LAB_EDGE;
            instances[1][5] = LAB_EDGE;
            instances[1][10] = LAB_EDGE;
            BTBHGPUSceneGeometryBatch batches[2];
            batches[0] = base_batch(BTBH_GPU_SCENE_CULL_BACK);
            batches[0].kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
            batches[0].custom_mesh = ground;
            batches[1] = base_batch(lab->cull);
            batches[1].kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
            batches[1].custom_mesh = cubes[lab->normals];
            batches[1].first_instance = 1u;
            const BTBHGPUScenePost post = plain_post();
            BTBHGPUSceneReport report;
            memset(&report, 0, sizeof(report));
            const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(window, target, shader_paths[0],
                shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], shader_paths[6],
                shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT, LAB_WIDTH,
                LAB_HEIGHT, view.view_projection, view.right, view.up, view.position, &lighting, &post,
                &instances[0][0], 2u, 2u, batches, NULL, NULL, 2u, 20u, 24u, 30u, 255u, &report);
            if (result != BTBH_GPU_OK) {
                fprintf(stderr, "lab %s: %s\n", lab->name, report.message);
            }
            assert(result == BTBH_GPU_OK);
            uint8_t *pixels = read_texture(window, target);
            const char *directory = SDL_getenv("BTBH_WINDING_SMOKE_DUMP");
            if (directory != NULL && directory[0] != '\0') {
                char path[1024];
                (void)snprintf(path, sizeof(path), "%s/lab-%s-%s.png", directory, filter_names[filters[f]],
                    lab->name);
                (void)btbh_gpu_write_png_rgba8(path, LAB_WIDTH, LAB_HEIGHT, pixels);
            }
            const Stripes grazing = stripes_of(&view, pixels, lab->sunward_side ? 3u : 4u);
            const Stripes lit = stripes_of(&view, pixels, 0u);
            printf("lab %s %s: grazing side %u px, mean %.1f, %.2f bands a row, spread %d levels; +x side mean "
                   "%.1f, %.2f bands a row%s\n", filter_names[filters[f]], lab->name, grazing.pixels, grazing.mean,
                grazing.bands, grazing.spread, lit.mean, lit.bands, lab->checked ? "" : " (for the record)");
            /* (Before 0.28.0's receiver plane, SOFT drew v2-in-back with 7.07 bands a row, a spread of 19 levels, and
               v2-out-none-sunward and native-out-back-sunward with 7.29, 12 levels; TENT_PCF none.) */
            assert(grazing.pixels > 20000u && lit.pixels > 10000u);
            assert(!lab->checked || (grazing.bands < 0.05 && grazing.spread <= LAB_SPREAD));
            free(pixels);
        }
    }
    btbh_gpu_texture_destroy(target);
    for (int normals = 0; normals < LAB_NORMALS_COUNT; ++normals) {
        btbh_gpu_custom_mesh_destroy(cubes[normals]);
    }
    btbh_gpu_custom_mesh_destroy(ground);
    btbh_gpu_window_destroy(window);
}

/* ---- Main ---- */

static SmokeWindow open_window(BTBHGPUDevice *device) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH glTF winding smoke",
        .width = WIDTH,
        .height = HEIGHT,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    smoke.ground = create_ground(smoke.window);
    smoke.cube = create_reference_cube(smoke.window);
    for (int kind = CUBE_GLTF; kind < CUBE_KIND_COUNT; ++kind) {
        char path[1200];
        (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_SMOKE_FIXTURE_DIR, fixture_names[kind]);
        BTBHGPUModelReport model_report;
        memset(&model_report, 0, sizeof(model_report));
        smoke.models[kind] = btbh_gpu_window_model_load(smoke.window, path, &model_report);
        if (smoke.models[kind] == NULL) {
            fprintf(stderr, "%s: %s\n", fixture_names[kind], model_report.message);
        }
        assert(smoke.models[kind] != NULL);
    }
    BTBHGPUAnimationLibraryReport animation_report;
    memset(&animation_report, 0, sizeof(animation_report));
    smoke.hold = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/winding-cube-skinned.gltf",
        &animation_report);
    if (smoke.hold == NULL) {
        fprintf(stderr, "winding-cube-skinned.gltf's clip: %s\n", animation_report.message);
    }
    assert(smoke.hold != NULL);
    memset(&animation_report, 0, sizeof(animation_report));
    smoke.hold_flat = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/flat-cube-skinned.gltf",
        &animation_report);
    if (smoke.hold_flat == NULL) {
        fprintf(stderr, "flat-cube-skinned.gltf's clip: %s\n", animation_report.message);
    }
    assert(smoke.hold_flat != NULL);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke.picture = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_NEAREST,
        &texture_report);
    assert(smoke.picture != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->picture);
    btbh_gpu_animation_library_destroy(smoke->hold_flat);
    btbh_gpu_animation_library_destroy(smoke->hold);
    for (int kind = CUBE_GLTF; kind < CUBE_KIND_COUNT; ++kind) {
        btbh_gpu_model_destroy(smoke->models[kind]);
    }
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_custom_mesh_destroy(smoke->ground);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    float projection[16];
    perspective(projection);
    camera = look_at(eye, look_target, projection);
    map_faces();
    SmokeWindow smoke = open_window(device);

    check_indices(&smoke);
    check_with_normals(&smoke);
    check_flat(&smoke);
    check_transformed(&smoke);
    check_corner_limit(&smoke);
    check_palette(&smoke);
    for (uint8_t filter = 0u; filter < BTBH_GPU_SCENE_SHADOW_FILTER_COUNT; ++filter) {
        check_filter(&smoke, filter);
    }
    check_posed(&smoke);
    check_normal_map(&smoke);
    for (uint8_t filter = 0u; filter < BTBH_GPU_SCENE_SHADOW_FILTER_COUNT; ++filter) {
        probe_grazing(&smoke, filter);
    }

    close_window(&smoke);
    probe_lab_stripes(device);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("glTF winding smoke passed\n");
    return 0;
}
