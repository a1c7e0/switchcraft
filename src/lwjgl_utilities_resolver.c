#include "switchcraft/lwjgl_utilities.h"

#include <stddef.h>
#include <string.h>

/* Generated from defined global function symbols in the compiled module objects. */
#include "lwjgl_utilities_exports.inc"

int sc_lwjgl_utilities_available(const char *module) {
    return module != NULL &&
           (strcmp(module, "lwjgl_stb") == 0 || strcmp(module, "lwjgl_vma") == 0);
}

static uintptr_t lookup_module_symbol(const char *module, const char *name) {
    size_t lo = 0;
    size_t hi = sizeof(sc_lwjgl_utilities_exports) / sizeof(sc_lwjgl_utilities_exports[0]);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const struct sc_lwjgl_utilities_export *entry = &sc_lwjgl_utilities_exports[mid];
        int cmp = strcmp(module, entry->module);
        if (cmp == 0)
            cmp = strcmp(name, entry->name);
        if (cmp == 0)
            return (uintptr_t)entry->address;
        if (cmp < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return 0;
}

uintptr_t sc_lwjgl_utilities_lookup(const char *module, const char *name) {
    uintptr_t address;
    if (name == NULL) return 0;
    if (module != NULL) {
        if (!sc_lwjgl_utilities_available(module)) return 0;
        return lookup_module_symbol(module, name);
    }
    address = lookup_module_symbol("lwjgl_stb", name);
    if (address != 0) return address;
    return lookup_module_symbol("lwjgl_vma", name);
}
