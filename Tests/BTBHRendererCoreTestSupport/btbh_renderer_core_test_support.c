#include "btbh_renderer_core_test_support.h"

#include "../../Sources/BTBHRendererCore/btbh_handle_generation.h"

BTBHHandleResult btbh_renderer_core_test_generation_advance(uint32_t generation, uint32_t *out_generation) {
    return btbh_handle_generation_advance(generation, out_generation);
}
