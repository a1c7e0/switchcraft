#include "switchcraft/lwjgl_core.h"

#include <stddef.h>
#include <string.h>

/* Emitted by scripts/build-lwjgl-core.py from nm on the compiled upstream
 * objects. Keeping the inventory derived from object definitions prevents
 * resolver claims for declarations that did not make it into this build. */
#include "lwjgl_core_exports.inc"

int sc_lwjgl_core_available(const char *module) {
    return module != NULL && strcmp(module, "lwjgl") == 0;
}

uintptr_t sc_lwjgl_core_lookup(const char *module, const char *name) {
    size_t lo = 0;
    size_t hi = sizeof(sc_lwjgl_core_exports) / sizeof(sc_lwjgl_core_exports[0]);
    /* NULL is the Java resolver's global native scope. Named requests are
     * deliberately restricted to the one exact module owned by this provider. */
    if ((module != NULL && !sc_lwjgl_core_available(module)) || name == NULL) return 0;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = strcmp(name, sc_lwjgl_core_exports[mid].name);
        if (cmp == 0)
            return (uintptr_t)sc_lwjgl_core_exports[mid].address;
        if (cmp < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return 0;
}
