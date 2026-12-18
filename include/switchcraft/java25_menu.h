#pragma once

#include <stddef.h>
#include <stdio.h>

/* Console-only startup menu text. This deliberately has no libnx dependency so
 * the visible labels and fresh-process instructions can be host-checked. */
static inline int sc_java25_menu_format(char *buffer, size_t capacity,
                                        const char *revision) {
    if (!buffer || capacity == 0) return -1;
    if (!revision || !*revision) revision = "unknown";
    return snprintf(buffer, capacity,
        "SWITCHCRAFT JAVA25 UNIFIED HOST\n"
        "Source: %s | Hardware: NOT TESTED\n"
        "A: Hello (Class 69) | X: JNI/FFM Suite | Y: JVMTI Agent\n"
        "ZR: SDL3 FFM | ZL: LWJGL Core + Vulkan FFM\n"
        "B: SDL3/Vulkan + VMA | R: FreeType/OpenAL | L: STB + Shaders\n"
        "+: exit without starting a VM\n"
        "Use application-mode hbmenu. Each choice starts at most one VM.\n"
        "Or run the 1-click AutoTest Suite from minecraft-launcher.nro.\n",
        revision);
}
