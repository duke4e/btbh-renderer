/* The handle pool's generation rule (private to the core: not in include/). A static inline function, so the core
 * library exports no symbol for it and a host sees none; the package's tests reach the same code through
 * BTBHRendererCoreTestSupport, a target only BTBHRendererTests links (since 0.27.1: the test used to call a hidden
 * symbol of the core, which Swift 6.4's default build system, swiftbuild, links across an image boundary). */
#ifndef BTBH_HANDLE_GENERATION_H
#define BTBH_HANDLE_GENERATION_H

#include "btbh_renderer_core.h"

#include <stdint.h>

/* The generation after `generation`: BTBH_HANDLE_EXHAUSTED at UINT32_MAX (a slot retires rather than wrap to 0, the
   invalid generation), BTBH_HANDLE_INVALID_ARGUMENT for 0 or no output. */
static inline BTBHHandleResult btbh_handle_generation_advance(uint32_t generation, uint32_t *out_generation) {
    if (generation == 0u || !out_generation) return BTBH_HANDLE_INVALID_ARGUMENT;
    if (generation == UINT32_MAX) return BTBH_HANDLE_EXHAUSTED;
    *out_generation = generation + 1u;
    return BTBH_HANDLE_OK;
}

#endif
