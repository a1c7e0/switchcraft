/* Public SDL functions present in the pinned Switch archive are generated into
 * the exact-name table. Vulkan global lookup exposes only gIPA; Vulkan device
 * functions continue through real instance/device dispatch. */
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>
#include <switchcraft/native_lookup.h>
#include "sdl_symbols_generated.h"
#include <string.h>
extern PFN_vkVoidFunction vkGetInstanceProcAddr(VkInstance, const char *);
#define SDL_SYM(name) {"SDL3", #name, (ScNativeFunction)name},
static const ScNativeSymbol sdl_symbols[] = {
    SC_SDL_SYMBOLS(SDL_SYM)
};
static const ScNativeSymbol vulkan_symbols[] = {
    {"vulkan", "vkGetInstanceProcAddr", (ScNativeFunction)vkGetInstanceProcAddr}
};
ScNativeFunction sc_horizon_native_lookup(const char *module, const char *name) {
    if (module && name && strcmp(module, "SDL3") == 0) {
        size_t lo = 0;
        size_t hi = sizeof(sdl_symbols) / sizeof(sdl_symbols[0]);
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            int cmp = strcmp(name, sdl_symbols[mid].name);
            if (cmp == 0)
                return sdl_symbols[mid].function;
            if (cmp < 0)
                hi = mid;
            else
                lo = mid + 1;
        }
        return NULL;
    }
    return sc_lookup_table(vulkan_symbols, sizeof(vulkan_symbols)/sizeof(vulkan_symbols[0]), module, name);
}
