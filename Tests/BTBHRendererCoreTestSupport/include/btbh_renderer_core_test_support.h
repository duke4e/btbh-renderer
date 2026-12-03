/* BTBHRendererTests' window on the core's private rules (since 0.27.1). This target is in no product: only the
 * package's tests link it, so what it exports reaches no host. */
#ifndef BTBH_RENDERER_CORE_TEST_SUPPORT_H
#define BTBH_RENDERER_CORE_TEST_SUPPORT_H

#include "btbh_renderer_core.h"

#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

/* The core's handle generation rule (btbh_handle_generation_advance, a static inline function of the core's private
   btbh_handle_generation.h), compiled from the same header. */
BTBHHandleResult btbh_renderer_core_test_generation_advance(uint32_t generation, uint32_t *out_generation);

#if defined(__cplusplus)
}
#endif

#endif
