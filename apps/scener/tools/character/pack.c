/* Native Asset Browser worker. Only validated manifest names become paths. */
#include "../../plugins/models/character/spec_xml.h"
#include <orion/user/zip.h>
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#ifndef PATH_MAX
#define PATH_MAX 32768
#endif
#define fileno _fileno
#define mkdir(path, mode) (_mkdir(path))
#define rmdir _rmdir
#define unlink _unlink
#define strcasecmp _stricmp
#define strdup _strdup
#else
#include <strings.h>
#endif
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#include <sys/mman.h>
#else
#define lstat stat
#define access _access
#define F_OK 0
#endif
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/sha.h>
#endif

#define BASE "build/characters/base.bin"
#define HARBOR_SOURCE "pack:harbor-district/1"
#define LIMIT (256u * 1024 * 1024)
#define JSON_LIMIT (1024u * 1024)
static const char url[] = "https://drive.usercontent.google.com/download?id=1PULgjnKwWUdhOtQGdR7kafbWezM5HsHt&export=download&confirm=t";
static const char pinned[] = "28cefac5dd8d983ebcee2710e7998e5faef84437102b8aaee28addc9a1a046e8";
static volatile sig_atomic_t cancelled;

#ifdef _WIN32
static bool make_stage(char *path) {
    char *mark = path + strlen(path) - 6;
    for (unsigned i = 0; i < 128; i++) {
        unsigned value = (unsigned)GetCurrentProcessId() ^ (unsigned)GetTickCount() + i;
        snprintf(mark, 7, "%06x", value & 0xffffff);
        if (!_mkdir(path)) return true;
        if (errno != EEXIST) return false;
    }
    return false;
}
#else
#define make_stage mkdtemp
#endif

static void cancel_job(int sig) { (void)sig; cancelled = 1; }

static bool path_format(char *out, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out, PATH_MAX, fmt, ap);
    va_end(ap);
    return n >= 0 && n < PATH_MAX;
}

static char *absolute_path(const char *path, char *out) {
#ifdef _WIN32
    return _fullpath(out, path, PATH_MAX);
#else
    return realpath(path, out);
#endif
}

static bool regular(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode) && st.st_size > 0;
}

static bool valid_name(const char *s) {
    return *s && strlen(s) <= 127 && !s[strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")];
}

static bool valid_id(const char *s) {
    return *s && *s != '-' && strlen(s) <= 64 && !s[strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789-")];
}

static const char *field(const json_t *obj, const char *key) {
    const json_t *value = json_get(obj, key);
    return value && value->kind == JSON_STRING ? value->string : "";
}

static json_t *read_json(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    struct stat st;
    json_t *result = NULL;
    if (!fstat(fileno(f), &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= JSON_LIMIT) {
        size_t n = (size_t)st.st_size;
        char *data = malloc(n + 1), error[CHARACTER_ERROR];
        if (data && fread(data, 1, n, f) == n) {
            data[n] = 0;
            result = json_parse(data, n, error);
        }
        free(data);
    }
    fclose(f);
    return result;
}

static bool valid_names(const json_t *names) {
    if (!names || names->kind != JSON_ARRAY || !names->count) return false;
    for (const json_t *name = names->first; name; name = name->next) {
        if (name->kind != JSON_STRING || !valid_name(name->string)) return false;
        for (const json_t *other = names->first; other != name; other = other->next)
            if (!strcasecmp(other->string, name->string)) return false;
    }
    return true;
}

#include "pack_catalog.h"

static bool matches(const void *data, size_t n, const char *expected) {
    unsigned char hash[32];
    char hex[65];
#ifdef __APPLE__
    CC_SHA256(data, (CC_LONG)n, hash);
#else
    SHA256(data, n, hash);
#endif
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", hash[i]);
    return !strcmp(hex, expected);
}

static bool directories(char *path) {
    char *start = path + (path[0] && path[1] == ':' ? 2 : 1);
    for (char *p = start; ; p++) {
        if (*p && *p != '/' && *p != '\\') continue;
        char c = *p;
        *p = 0;
        int result = mkdir(path, 0700);
        *p = c;
        if (result && errno != EEXIST) return false;
        if (!c) return true;
    }
}

static void discard(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char path[PATH_MAX];
        struct stat st;
        if (!path_format(path, "%s/%s", dir, e->d_name) || lstat(path, &st)) continue;
        if (S_ISDIR(st.st_mode)) discard(path);
        else unlink(path);
    }
    closedir(d);
    rmdir(dir);
}

static bool write_entry(const char *stage, const char *relative, const void *data, size_t n) {
    char path[PATH_MAX];
    if (!path_format(path, "%s/%s", stage, relative)) return false;
    FILE *out = fopen(path, "wbx");
    if (!out) return false;
    bool ok = fwrite(data, 1, n, out) == n;
    return fclose(out) == 0 && ok;
}

static bool extract(const zip_t *zip, const char *stage, const json_t *manifest, size_t remaining) {
    const json_t *names = json_get(manifest, "characters"), *hashes = json_get(manifest, "sha256");
    if (!valid_names(names) || !hashes || hashes->kind != JSON_OBJECT ||
        hashes->count != names->count * 2 + 1 || zip_entry_count(zip) != hashes->count + 1) return false;
    char path[PATH_MAX];
    if (!path_format(path, "%s/characters", stage) || !directories(path) ||
        !path_format(path, "%s/build/characters", stage) || !directories(path)) return false;
    for (int i = 0; i < zip_entry_count(zip); i++) {
        const char *entry = zip_entry_name(zip, i);
        if (!strcmp(entry, "manifest.json")) continue;
        if (cancelled) return false;
        const char *character = NULL;
        bool spec = false;
        if (strcmp(entry, BASE)) {
            if (strncmp(entry, "characters/", 11)) return false;
            for (const json_t *name = names->first; name; name = name->next) {
                size_t len = strlen(name->string);
                if (strncmp(entry + 11, name->string, len)) continue;
                const char *ext = entry + 11 + len;
                spec = !strcmp(ext, ".xml");
                if (spec || !strcmp(ext, ".jpg")) { character = name->string; break; }
            }
            if (!character) return false;
        }
        size_t n = 0;
        uint8_t *bytes = zip_extract_limited(zip, i, spec && remaining > JSON_LIMIT ? JSON_LIMIT : remaining, &n);
        bool ok = bytes && n && matches(bytes, n, field(hashes, entry));
        if (ok && spec) {
            char error[CHARACTER_ERROR], drawing[160];
            snprintf(drawing, sizeof drawing, "characters/%s.jpg", character);
            json_t *obj = spec_xml_parse((char *)bytes, n, error);
            ok = !strcmp(field(obj, "name"), character) &&
                 !strcmp(field(obj, "drawingSHA256"), field(hashes, drawing));
            json_free(obj);
        }
        if (ok) ok = write_entry(stage, entry, bytes, n);
        free(bytes);
        if (!ok) return false;
        remaining -= n;
    }
    return true;
}

static bool install(const zip_t *zip, const char *root, bool harbor) {
    int index = -1;
    for (int i = 0; i < zip_entry_count(zip); i++) {
        if (strcmp(zip_entry_name(zip, i), "manifest.json")) continue;
        if (index >= 0) return false;
        index = i;
    }
    size_t n = 0;
    uint8_t *data = index < 0 ? NULL : zip_extract_limited(zip, index, JSON_LIMIT, &n);
    if (!data) return false;
    char error[CHARACTER_ERROR], stage[PATH_MAX], parent[PATH_MAX], target[PATH_MAX];
    json_t *m = json_parse((char *)data, n, error);
    const char *id = field(m, "id");
    const json_t *v = json_get(m, "version"), *format = json_get(m, "format");
    bool ok = valid_id(id) && format && format->integer && format->number == 1 &&
              v && v->integer && v->number >= 1 && v->number <= 999999999 &&
              (!harbor || (!strcmp(id, "harbor-district") && v->number == 1)) &&
              path_format(parent, "%s/%s", root, id) && directories(parent) &&
              path_format(target, "%s/%d", parent, (int)v->number) &&
              path_format(stage, "%s/.install-XXXXXX", parent) && make_stage(stage);
    if (ok) {
        ok = extract(zip, stage, m, LIMIT - n) && !cancelled && write_entry(stage, "manifest.json", data, n);
        if (ok) {
#if defined(__APPLE__)
            ok = !renamex_np(stage, target, RENAME_EXCL);
#elif defined(_WIN32)
            ok = MoveFileA(stage, target) != 0;
#else
            ok = access(target, F_OK) && !rename(stage, target);
#endif
        }
        if (!ok) discard(stage);
        else puts(target);
    }
    json_free(m);
    free(data);
    return ok;
}

static size_t receive(char *data, size_t size, size_t count, void *ctx) {
    FILE *out = ctx;
    size_t n = size * count;
    if (cancelled || ftell(out) + n > LIMIT) return 0;
    return fwrite(data, 1, n, out);
}

static FILE *fetch(void) {
    const char *inbox = getenv("SCENER_PACK_INBOX"), *home = getenv("HOME");
#ifdef _WIN32
    if (!home || !*home) home = getenv("USERPROFILE");
#endif
    char path[PATH_MAX];
    if (inbox && *inbox && path_format(path, "%s/harbor-district-1.scenerpack", inbox) && regular(path)) return fopen(path, "rb");
    if (home && path_format(path, "%s/Downloads/harbor-district-1.scenerpack", home) && regular(path)) return fopen(path, "rb");
    FILE *out = tmpfile();
    if (!out) return NULL;
    CURL *curl = curl_easy_init();
    if (!curl) { fclose(out); return NULL; }
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
    CURLcode code = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    if (code != CURLE_OK || fflush(out)) {
        fprintf(stderr, "Drive download failed: %s\n", curl_easy_strerror(code));
        fclose(out);
        return NULL;
    }
    return out;
}

int main(int argc, char **argv) {
    char location[PATH_MAX];
    const char *root = getenv("SCENER_ASSET_ROOT"), *home = getenv("HOME");
#ifdef _WIN32
    home = getenv("APPDATA");
#endif
    if (!root || !*root) {
        if (!home || !path_format(location,
#ifdef _WIN32
                                  "%s/Scener/Assets",
#else
                                  "%s/Library/Application Support/Scener/Assets",
#endif
                                  home)) return 1;
        root = location;
    }
    if (argc == 2 && !strcmp(argv[1], "catalog")) return catalog(root);
    bool harbor = argc == 3 && !strcmp(argv[1], "fetch") && !strcmp(argv[2], HARBOR_SOURCE);
    if (!harbor && (argc != 3 || strcmp(argv[1], "install"))) {
        fprintf(stderr, "Usage: scener-pack catalog | fetch " HARBOR_SOURCE " | install FILE\n");
        return 2;
    }
    signal(SIGTERM, cancel_job);
    FILE *in = harbor ? fetch() : fopen(argv[2], "rb");
    if (!in) return 1;
    struct stat st;
    bool ok = false;
    if (!fstat(fileno(in), &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= LIMIT) {
        size_t size = (size_t)st.st_size;
#ifdef _WIN32
        void *bytes = malloc(size);
        if (bytes && !fseek(in, 0, SEEK_SET) && fread(bytes, 1, size, in) == size) {
#else
        void *bytes = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fileno(in), 0);
        if (bytes != MAP_FAILED) {
#endif
            if (harbor && !matches(bytes, size, pinned)) fprintf(stderr, "Harbor District archive SHA-256 mismatch\n");
            else {
                zip_t *zip = zip_open_memory(bytes, size);
                ok = zip && install(zip, root, harbor);
                zip_close(zip);
            }
#ifndef _WIN32
            munmap(bytes, size);
#endif
        }
#ifdef _WIN32
        free(bytes);
#endif
    }
    fclose(in);
    if (!ok) fprintf(stderr, "Cannot install pack. Check the archive and whether the version already exists.\n");
    return ok ? 0 : 1;
}
