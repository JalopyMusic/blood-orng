// The one thing a CLAP host looks for by name is a record, `clap_entry`
// (entry.h of CLAP 1.2.9). Blood exports functions and no records, and keeps
// nothing between two calls. So the record is C, and so are the two words that
// its three functions hand to Blood: where the plug-in's card is, and a lock.
#include <stdbool.h>
#include <stdint.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define SHOWN __declspec(dllexport)
#else
#define SHOWN __attribute__((visibility("default")))
#endif
#if defined(ORNG_ENGINE_APART)
#include <dlfcn.h>
#endif

bool orng_clap_init(uintptr_t *ground);
void orng_clap_deinit(uintptr_t *ground);
const void *orng_clap_factory(uintptr_t *ground, const char *id);

static uintptr_t ground[2];

static bool init(const char *path) {
    (void)path;
#if defined(ORNG_ENGINE_APART)
    // On a Mac the Blood code is a library of its own beside this file. Blood
    // leaves a function there for the end of each thread, and a host may unload
    // a plug-in while such threads live. So that library stays until the
    // program ends.
    Dl_info at;
    if (!dladdr((void *)orng_clap_init, &at) || !dlopen(at.dli_fname, RTLD_NOW | RTLD_NODELETE)) return false;
#endif
#if defined(_WIN32)
    // The same on Windows, where the Blood code is in this file: it stays
    // until the program ends, and that is settled before Blood's first call.
    HMODULE stays;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void *)ground, &stays)) return false;
#endif
    return orng_clap_init(ground);
}
static void deinit(void) { orng_clap_deinit(ground); }
static const void *get_factory(const char *id) { return orng_clap_factory(ground, id); }

SHOWN const struct {
    uint32_t major, minor, revision;
    bool (*init)(const char *path);
    void (*deinit)(void);
    const void *(*get_factory)(const char *id);
} clap_entry = {1, 2, 9, init, deinit, get_factory};
