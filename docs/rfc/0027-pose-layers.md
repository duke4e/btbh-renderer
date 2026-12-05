# RFC 0027: Pose layers: masks by node, so a kaiju's legs walk while its body digs

- **Status:** Accepted by v2 (2026-12-05): all five defaults ("Decisions (v2, 2026-12-05)", at the end). Built for
  0.30.0 on `feature/0.30.0-pose-layers`.
- **Requested by:** Be The Bullet Hell v2, for its owner ("when we dig and move, the legs mostly stand still"), on
  2026-12-05, ahead of v2's other open asks. v2's proposal: joint masks on an animations object, a mask id on each blend
  sample, the samples normalised per joint, and skeleton queries.
- **Affects:**
  - Be The Bullet Hell v2 adopts it: its `KaijuAnimator` (`v2-render/src/bodies.rs`) and `Animations::blend`
    (`v2-platform/src/gpu.rs`).
  - Be The Bullet Hell (v1, Swift), CHIMERA and Tyrian3D change nothing.
  - Additive: six library queries, two pose calls, a capacity and a `HAS_` macro. No struct changes, no shader, nothing on
    the GPU.
- **Depends on:** nothing. Drafted from master `0ff9583b` (v0.28.0). `model.c` is `src/gpu/btbh_gpu_model.c`.

## Summary

- **A mask is a weight from 0 to 1 for each node of the animation library**, kept on a pose under an id from 1 to 7
  (`btbh_gpu_animation_pose_set_mask`). Id 0 is the whole body, every node at 1, and can't be set.
- **Each sample names a mask** (`btbh_gpu_animation_pose_set_layered_samples`: clip, seconds, weight, mask id).
- **Mask 0's samples are the base:** they blend over the whole body, their weights normalised among themselves, as
  every blend does today.
- **The masked samples are a layer over the base.** At each node, a masked sample's weight there is its weight times
  its mask's weight for that node. The layer's pose at the node blends those samples, normalised by their sum there,
  `L`. The node then moves from the base toward the layer by `min(1, L)`. Rotations use the shortest slerp, as the blend
  does today; translations and scales blend linearly.
- **A masked sample's weight is a strength, not a share.** At a dig's weight 0.4, the upper body is 0.4 of the way from
  the gait to the dig, and it fades out with the weight. "Why not normalise per joint" explains why this differs from
  v2's proposal.
- **No base, no rest pose:** with no sample on mask 0 (or their weights summing to 0), the base is every sample's blend
  over the whole body, as today's rule would give it. No node falls back to its rest transform.
- **The base never fades:** it is normalised among its own samples, so a host keeps its weights above 0 while a layer
  plays. The fallback above is for a host that sends only masked samples ("The base never fades", below).
- **Skeleton queries:** the library's node count, each node's name and parent, its skins, and each skin joint's node.
- **Identity:** a pose blended with `set_samples`, or with `set_layered_samples` and every mask id 0, gives today's
  palettes, bit for bit. A node where the layer's strength is 0 keeps the base's bits.
- **Cost:** CPU only, in the palette sampling the present already does once per pose change and skin. That is one more
  pass over the nodes for the layer, plus one slerp at each node the layer reaches. The same C code runs on Vulkan,
  Metal and the phone's lean tier.

## Need

v2's kaiju animator eases five channels (moving, three digs, hurt) toward the action, each by `BLEND_TAU` 0.1 s. It
then blends their clips with `btbh_gpu_animation_pose_set_samples`, whose weights are normalised over the whole skeleton.
While the kaiju digs, the dig channel goes to 1 and the gait to 0, even when the kaiju moves. The legs then play the dig
clip, and the attack clips have planted feet. It shows on every kaiju, most on the owner's licensed Unity models.

v2 wants the gait on the legs and the dig on the spine, arms, head and jaw, with a soft seam of one or two joints at
0.5. It builds the masks from the hierarchy, falling back to names for odd rigs (the centipede, the crab).

## Design

### The masks

```c
/* Masks a pose keeps: ids 1 .. BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY - 1; id 0 is every node at 1. */
#define BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY 8u

uint8_t btbh_gpu_animation_pose_set_mask(
    BTBHGPUAnimationPose *pose,
    uint32_t mask_id,          /* 1..7 */
    const float *node_weights, /* node_count weights in [0, 1], by library node; NULL clears the mask */
    uint32_t node_count        /* the library's node count (btbh_gpu_animation_library_node_count) */
);
```

The call returns 1, or 0 and leaves the mask as it was when the arguments are wrong:
- a NULL pose;
- an id of 0 or one past the capacity;
- a count other than the library's node count;
- a weight that isn't finite or lies outside [0, 1].

The pose copies the weights. If its current samples name the mask and the weights' bits change, the pose's serial moves,
so the palettes kept across presents are sampled again. Clearing a mask (NULL weights; the count is then ignored, and
clearing one never set does nothing) that the current samples name keeps the samples: the cleared mask counts as 0 at
every node, so its samples drop out of the layer, and the serial moves. The next `set_layered_samples` that names a
cleared mask is refused. A count of 0 is refused. "Same bits" is bitwise: -0 written over +0 is a change.

**Masks are per node, not per skin joint.** The blend already runs on the library's nodes (`model.c`
`btbh_gpu_animation_library_sample_skin_blended`), and a skin's joints are nodes. A node outside the skin, such as an
armature root that moves the whole rig, can be masked as well. v2 maps joints to nodes with
`btbh_gpu_animation_library_skin_joint_node`.

**Masks are per pose, not per library.** A blended pose's palettes are kept under the pose's serial. A mask that
changed on a shared library would have to invalidate every pose made from it, while a pose that owns its masks only
moves its own serial. v2 blends with one pose of its own per kaiju (`Gpu::own_pose`) and sets its masks once after
making it. Eight floats of overhead per pose and 150 floats per mask are nothing.

### The samples

```c
uint8_t btbh_gpu_animation_pose_set_layered_samples(
    BTBHGPUAnimationPose *pose,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    const uint32_t *mask_ids,  /* sample_count ids; NULL: every sample on mask 0 */
    uint32_t sample_count
);
```

It refuses what `set_samples` refuses (an index past the clips; a time or weight that isn't finite; a negative weight;
the weights' sum not finite or not above 0). It also refuses a mask id at or past the capacity and an id the pose has no
mask for. A refused call leaves the pose's samples as they were, as `set_samples` does. `set_samples` is
`set_layered_samples` with NULL mask ids.

### The blend at a node `n`

1. **The base:** the samples on mask 0, each weighted by its weight over their sum, blended as today (translations and
   scales summed, rotations by the running shortest slerp in the samples' order). If there is no sample on mask 0, or
   their weights sum to 0, every sample is in the base with its weight over the sum of all weights: today's blend of the
   whole list, with the masks ignored.
2. **The layer:** each masked sample `s` weighs `w_s * mask_s[n]` here; `L = sum` of those. If `L` is 0, the node keeps
   the base's bits. Otherwise the layer's local transform blends those samples with weights `w_s * mask_s[n] / L`, in the
   same way and order as the base.
3. **The node:** with `a = min(1, L)`, the translation and scale are `base + (layer - base) * a`, and the rotation is
   `slerp_shortest(base, layer, a)` (`model.c` `btbh_gpu_animation_slerp_shortest`). At `a = 1` the node takes the
   layer's transform outright, not the result of a slerp at 1.

The animated-node marks the skin matrices read (`animated_nodes`) are the base's samples' at every node, as today, and a
masked sample's at the nodes where the layer blends it (`L` above 0). So a node the layer doesn't reach is the base's,
its mark included. A mark matters only at a node with a matrix that a clip animates (glTF forbids it, but
`Tests/Fixtures/animation-samplers.gltf`'s arm is one): unmarked, its matrix poses it.

**The base never fades.** Mask 0's samples are normalised among themselves, so at any weight above 0 they pose the whole
body at full strength: easing them all toward 0 changes nothing until the sum reaches 0. In that step (or when the base's
last sample is dropped) the pose jumps to the fallback, the whole list over the whole body. The CPU test measures it on
the rig: `[Walk w on mask 0, Dig 0.6 on the upper mask]` with `w` eased from 1 to 0 in 256 steps is flat to the bit,
then moves the palette by 2.38 in the step into `w = 0` (the dig's whole range on the upper mask is 1.92). So **a host
keeps the base's weights summing above 0 while a layer plays**: it moves a share between clips on mask 0 rather than
easing the base out ("How v2 would use it" gives such a composition). The fallback is for a host that sends only masked
samples: their layer then lies over the whole list's blend, not over the rest pose.

**One sample** poses as its clip whatever its mask: a layer of one sample over a base of itself is itself. It is kept
under its library's, clip's and time's key, as today, so the masked and unmasked single sample share palettes
bit for bit.

### Why not normalise per joint (v2's proposal)

In v2's form, the gait has the legs mask (0 on the upper body) and the dig has the upper mask. An upper-body joint's
only weight is then the dig's, so normalised it plays the dig at full strength for any dig weight above 0. When the
weight reaches 0 it snaps to the fallback, so a dig easing out over `BLEND_TAU` holds the arms in the dig pose and then
jumps. The cure, putting a small upper weight in the gait's mask, makes a full dig never quite full. In the layer form
the dig's weight is the upper body's distance from the gait to the dig, so it fades in and out with v2's ease. It is the
form engines use for this, Unity's override layers with an avatar mask and Unreal's layered blend per bone.

### How v2 would use it (its call)

- **Masks:** the upper mask is 1 from the spine up (arms, head, jaw), 0 on the pelvis and legs, and 0.5 on one or two
  joints at the seam. A legs mask isn't needed, because the base is the whole body.
- **Moving and digging:** the gait on mask 0; the digs and the hurt on the upper mask at their eased weights. The legs
  walk, and the upper body digs at the dig's strength.
- **Standing and digging:** the dig on mask 0 as today, so the whole body plays it.
- **The composition**, which crosses between the two and never empties the base. With v2's eased channels `w0` (the
  gait), `d_i` (the digs, `d` their sum), `h` (the hurt) and moving `m`:
  - the base (mask 0): the gait clips at `w0 + (d + h) * m`, each dig at `d_i * (1 - m)`, the hurt at `h * (1 - m)`;
  - the layer (the upper mask): each dig at `d_i * m`, the hurt at `h * m`.

  The base's sum stays `w0 + d + h`, whatever `m` is, so it never reaches 0 while a dig or the hurt plays, even with the
  gait channel at 0. Moving, the gait takes the digs' and the hurt's share of the base and they play on the upper body
  at their strength; standing, they play on the whole body as today. The CPU test eases all five channels linearly
  through nine states (the gait channel to 0 while digging and moving, a dig changing while moving, stopping and
  starting while digging, a hurt, every channel at once), 256 steps each: the largest palette step is 0.022, under the
  bound of the dig's own ease (4 x 1.92 / 256 = 0.030), against the 2.38 of an emptied base.

### The skeleton queries

```c
uint32_t btbh_gpu_animation_library_node_count(const BTBHGPUAnimationLibrary *library);
/* The node's glTF name, NUL-terminated, valid while the library lives; NULL when it has none or past the count. */
const char *btbh_gpu_animation_library_node_name(const BTBHGPUAnimationLibrary *library, uint32_t node);
/* The node's parent's index, or -1 for a root or past the count. */
int32_t btbh_gpu_animation_library_node_parent(const BTBHGPUAnimationLibrary *library, uint32_t node);
uint32_t btbh_gpu_animation_library_skin_count(const BTBHGPUAnimationLibrary *library);
uint32_t btbh_gpu_animation_library_skin_joint_count(const BTBHGPUAnimationLibrary *library, uint32_t skin);
/* The skin's joint's node, or -1 past the counts. */
int32_t btbh_gpu_animation_library_skin_joint_node(const BTBHGPUAnimationLibrary *library, uint32_t skin,
                                                   uint32_t joint);
#define BTBH_GPU_HAS_ANIMATION_POSE_LAYERS 1
```

A NULL library returns 0, NULL or -1. Node indices are the glTF's, and they are the same in the model loaded from the
same file.

## Identity

- `set_samples` keeps its code path. With every mask id 0 (or NULL ids), `set_layered_samples` runs the same arithmetic
  in the same order, so the palettes are bit for bit today's. The CPU test compares the palettes' bits for blends of
  one to eight samples on the fixtures: 384 palettes.
- The layered code itself (a masked sample in a blend of two or more) gives today's palettes where its layer is 0. The
  CPU test names a mask of 0 at every node: every sample on it (no base, so the whole list), two to eight samples, is
  `set_samples`'s palette of the list to the bit; one to eight samples on mask 0 and one more on it is `set_samples`'s
  palette of the one to eight to the bit: 120 palettes.
- Every palette compared is made (each call returns 1): on `animation-samplers.gltf`, which refuses some clips and
  skins, the blends use only those it samples. Its refusals are checked apart: every pose refuses what `set_samples`
  refuses (36 calls).
- The renderer's 20-run identity check draws no layered pose, so it stays at 0 px against 0.29.0.
- v2 checks its kaiju and its army with the masks off, and with the masks set but every sample on mask 0.

## Cost

The present samples a blended pose's palette once each time its serial moves, for each skin it draws (`model.c`
`btbh_gpu_animation_pose_sample_skin`). A layered blend adds one pass over the nodes for the layer's samples (as many
clip samples as today, since each sample is sampled once) and one slerp per node with `L > 0`. For one kaiju of about
150 joints and up to eight samples, the extra is a few microseconds a frame on the desktop and a little more on the
phone. The CPU test prints the time per layered and per plain blend on the fixtures; it is a record, not a gate.

## Tests

`Tests/btbh_gpu_animation_layers_test.c` (CPU, a ctest target, so `check.ps1` and `check.sh` run it):
- **Identity:** bit-equal palettes from `set_samples` and from `set_layered_samples` with mask 0, for one to eight
  samples, also with masks set but unnamed.
- **The rules:** a mask of 1 at strength 1 takes the layer's transform outright, and a mask of 0 keeps the base's bits.
  A strength of 0.5 at a seam node lies halfway (translations exactly, rotations by the slerp). A layer weight of 1e-6
  lands within 1e-5 of the base (no snap), and the pose is continuous across the dig weight's ease to 0. Weights over 1
  are capped (an `a` of 1).
- **No base:** only masked samples give the unmasked whole-body blend at strength 0 nodes; no node at rest.
- **The base rule:** a base eased to 0 under a layer is flat to the bit, then jumps to the fallback in the step into 0
  (and when it is dropped); v2's composition above, every channel eased, keeps each palette step under the bound the
  dig's own ease is held to (4 x its range / the steps).
- **The hemisphere:** `Tests/Fixtures/layered-rig-negated-dig.gltf` (`layered-rig.py --negate-dig`: each of Dig's
  rotation keys as `-q`) puts Walk and Dig's rotations at a dot product below 0, so the blends take the shortest slerp's
  flip, which the first rig's never do. Its palettes are the first rig's to the bit, for the dig over the gait at
  strengths 1e-6, 0.25, 0.5, 0.999, 1 and 1.5 and for three masked samples with no base.
- **Refusals:** id 0, an id past the capacity, an unset id, the wrong node count, NaN, -0.1 and 1.1 weights. Each leaves
  the pose's samples or mask as they were.
- **The serial:** it moves when a named mask's bits change, and stays when a mask is set to the same bits or a mask the
  samples don't name changes.
- **The queries:** checked against cgltf's own reading of the fixtures.

A skinned fixture with a spine and legs (`Tests/Fixtures/layered-rig.gltf`: a root, a pelvis with two legs, a spine with
two arms and a head; two clips that move every joint differently) drives the rules.

## Not in this RFC

- **Additive layers** (a hurt flinch added on top of whatever plays). v2 can ask once the override layer is in.
- **Root motion per layer.**
- **The Swift layer's animation trees** (`GPUResourceBackend.animationPose`), which no game uses for this. They can come
  later if asked.

## Questions for v2

Each has a default, and 0.30.0 is being built with it. Answer only where you want otherwise.

1. **The layer form, not normalising per joint** (the reasons are above). Default: the layer form.
2. **Masks on the pose**, set once after `Gpu::own_pose`, not on the shared animations. Default: on the pose.
3. **Masks by library node**, with joints mapped to nodes by `skin_joint_node`. Default: by node.
4. **Seven masks a pose.** Default: 7 (v2 uses two or three).
5. **Version:** 0.30.0, with the glTF loader's flat normals (no v2 asset is affected). It is tagged after 0.29.0 (which
   waits for the Mac's gate C) and after v2's gates on it. Default: 0.30.0.

## Decisions (v2, 2026-12-05)

- **1-5: the defaults.** The layer form (v2 agreed that normalising per joint snaps as a dig eases out), masks on the
  pose, by node, seven a pose, 0.30.0 with the glTF loader's flat normals.
- **v2's composition:** the upper mask from the node queries (1 from the spine up, 0 on the pelvis and legs, 0.5 at
  the seam), hand overrides by node name for odd Unity rigs (the centipede, crab, beetles); the base the gait at its
  weights plus the dig at dig x (1 - moving), the layer the digs and the hurt on the upper mask at dig x moving, so a
  standing dig still plays on the whole body and standing and moving cross smoothly.
  - The review of the implementation added one term: as written, a moving dig with the gait channel at 0 empties the
    base, which jumps ("The base never fades"). The composition in "How v2 would use it" gives the gait the digs' and
    the hurt's share while moving (`w0 + (d + h) * m`), so the base's sum stays `w0 + d + h`.
- **Its switch:** `KaijuAnimator` sends layered samples only under `BTBH_GPU_HAS_ANIMATION_POSE_LAYERS` and a switch
  of its own; with it off, today's samples, and v2's gate A pixel-checks the kaiju and the army unchanged from 0.29.0 to
  0.30.0.

## Implementation notes (0.30.0)

- Every sample on mask 0 (or NULL ids) is stored as no ids: that pose is a `set_samples` pose, serial and palettes
  included.
- The test (12,391 checks on `Tests/Fixtures/layered-rig.gltf` and `layered-rig-negated-dig.gltf`, made by
  `layered-rig.py` byte for byte, and six other skinned fixtures) reads each node's local transform through an internal
  hook, `btbh_gpu_animation_pose_sample_local_transforms` (`src/gpu/btbh_gpu_internal.h`). Since 0.31.0 it and
  `btbh_gpu_animation_pose_sample_skin` are in the public header, their result a `uint8_t` (it was a `bool`), beside
  the skeleton queries (a clip's name, a node's rest transform, and node or all-node world matrices at rest, in a
  clip or in a pose): CHANGELOG, 0.31.0, has the full list.
- Timing on the desktop (a record): a plain blend 1.8 microseconds, a layered one 1.6 on the 12-node rig, whose upper
  mask reaches 5 nodes.
