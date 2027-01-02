#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Installed packs mirror the native author's directory layout. */
static int character_folder(char *out, size_t capacity, const char *scene, const char *source)
{
    int n;
    if (!source) source = "characters";
    if (!strncmp(source, "pack:", 5)) {
        const char *id = source + 5;
        size_t length = strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-");
        if (!length || length > 64 || id[0] == '-' || id[length] != '/') return 0;
        const char *version = id + length + 1;
        size_t digits = strspn(version, "0123456789");
        if (!digits || digits > 9 || version[0] == '0' || version[digits]) return 0;
        const char *root = getenv("SCENER_ASSET_ROOT");
        if (root && *root)
            n = snprintf(out, capacity, "%s/%s/characters", root, id);
        else {
#ifdef _WIN32
            const char *home = getenv("APPDATA");
            if (!home || !*home) return 0;
            n = snprintf(out, capacity, "%s/Scener/Assets/%s/characters", home, id);
#else
            const char *home = getenv("HOME");
            if (!home || !*home) return 0;
            n = snprintf(out, capacity, "%s/Library/Application Support/Scener/Assets/%s/characters", home, id);
#endif
        }
    } else if (*source == '/' || !*scene)
        n = snprintf(out, capacity, "%s", source);
    else
        n = snprintf(out, capacity, "%s%s%s", scene, scene[strlen(scene)-1] == '/' ? "" : "/", source);
    return n >= 0 && (size_t)n < capacity;
}
