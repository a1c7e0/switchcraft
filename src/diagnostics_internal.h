#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool sc_ffi_vmem_run(void);
bool sc_vulkan_offscreen_run(int mode, bool *gpu_exit_required);
bool sc_vulkan_offscreen_suite(bool *gpu_exit_required);
bool sc_vulkan_present_run(bool present, unsigned target_frames, bool *gpu_exit_required);

#ifdef __cplusplus
}
#endif
