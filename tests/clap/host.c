// A small CLAP host for the checks: it loads one .clap the way a DAW does and
// calls it through the records and functions of CLAP's interface, with the VST3
// of the same plug-in beside it. Same input and same knob moves into both: every
// sample has to be equal, and so has every saved byte. No window, no audio device.
// The records below are written from the headers of CLAP 1.2.9
// (github.com/free-audio/clap, MIT); tests/au/vst3.c drives the VST3.
//   host PLUGIN.clap-file VST3-file PLUGIN_ID [one check]
#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "vst3.h"
#include "../way.h"
// A library, a name in it, a second thread. On Windows by the four functions'
// own declarations: its big header has names that are used here for other things.
#ifdef _WIN32
#include <process.h>
__declspec(dllimport) void *__stdcall LoadLibraryExA(const char *path, void *none, unsigned long how);
__declspec(dllimport) void *__stdcall GetProcAddress(void *library, const char *name);
__declspec(dllimport) unsigned long __stdcall WaitForSingleObject(void *thread, unsigned long wait);
__declspec(dllimport) int __stdcall CloseHandle(void *thread);
static void *library(const char *path) { return LoadLibraryExA(path, NULL, 0x100 | 0x800); } // beside itself, then the system
static void *named(void *image, const char *name) { return GetProcAddress(image, name); }
typedef struct { void *(*run)(void *); void *context; void *handle; } Thread;
static unsigned __stdcall thread_run(void *t) { ((Thread *)t)->run(((Thread *)t)->context); return 0; }
static void thread_start(Thread *t) { t->handle = (void *)_beginthreadex(NULL, 0, thread_run, t, 0, NULL); }
static void thread_join(Thread *t) { WaitForSingleObject(t->handle, 0xFFFFFFFF); CloseHandle(t->handle); }
#else
#include <dlfcn.h>
#include <pthread.h>
static void *library(const char *path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
static void *named(void *image, const char *name) { return dlsym(image, name); }
typedef struct { void *(*run)(void *); void *context; pthread_t handle; } Thread;
static void thread_start(Thread *t) { pthread_create(&t->handle, NULL, t->run, t->context); }
static void thread_join(Thread *t) { pthread_join(t->handle, NULL); }
#endif

typedef struct { uint32_t major, minor, revision; } Version;
typedef struct Plugin Plugin;
typedef struct Host Host;
typedef struct Process Process;
typedef struct {
    Version version;
    const char *id, *name, *vendor, *url, *manual, *support, *release, *description;
    const char *const *features;
} Descriptor;
struct Plugin {
    const Descriptor *desc;
    void *data;
    bool (*init)(const Plugin *);
    void (*destroy)(const Plugin *);
    bool (*activate)(const Plugin *, double rate, uint32_t least, uint32_t most);
    void (*deactivate)(const Plugin *);
    bool (*start)(const Plugin *);
    void (*stop)(const Plugin *);
    void (*reset)(const Plugin *);
    int32_t (*process)(const Plugin *, const Process *);
    const void *(*extension)(const Plugin *, const char *);
    void (*on_main)(const Plugin *);
};
struct Host {
    Version version;
    void *data;
    const char *name, *vendor, *url, *release;
    const void *(*extension)(const Host *, const char *);
    void (*restart)(const Host *);
    void (*process)(const Host *);
    void (*callback)(const Host *);
};
typedef struct {
    Version version;
    bool (*init)(const char *path);
    void (*deinit)(void);
    const void *(*factory)(const char *id);
} Entry;
typedef struct Factory {
    uint32_t (*count)(const struct Factory *);
    const Descriptor *(*descriptor)(const struct Factory *, uint32_t);
    const Plugin *(*create)(const struct Factory *, const Host *, const char *id);
} Factory;
typedef struct { float **data32; double **data64; uint32_t channels, latency; uint64_t constant; } Buffer;
typedef struct { uint32_t size, time; uint16_t space, type; uint32_t flags; } Header;
typedef struct { Header h; uint32_t id; void *cookie; int32_t note; int16_t port, channel, key; double value; } Value;
typedef struct { Header h; int32_t note; int16_t port, channel, key; double velocity; } Note;
typedef struct { Header h; uint16_t port; uint8_t data[3]; } Midi;
typedef union { Header h; Value v; Note n; Midi m; } Any;
typedef struct Events {
    void *ctx;
    uint32_t (*size)(const struct Events *);
    const Header *(*get)(const struct Events *, uint32_t);
} Events;
typedef struct OutEvents { void *ctx; bool (*push)(const struct OutEvents *, const Header *); } OutEvents;
struct Process {
    int64_t steady;
    uint32_t frames;
    const void *transport;
    const Buffer *in;
    Buffer *out;
    uint32_t ins, outs;
    const Events *in_events;
    const OutEvents *out_events;
};
typedef struct { uint32_t id, flags; void *cookie; char name[256], module[1024]; double min, max, first; } ParamInfo;
typedef struct {
    uint32_t (*count)(const Plugin *);
    bool (*info)(const Plugin *, uint32_t index, ParamInfo *);
    bool (*value)(const Plugin *, uint32_t id, double *);
    bool (*to_text)(const Plugin *, uint32_t id, double, char *, uint32_t);
    bool (*from_text)(const Plugin *, uint32_t id, const char *, double *);
    void (*flush)(const Plugin *, const Events *, const OutEvents *);
} Params;
typedef struct Stream { void *ctx; int64_t (*move)(const struct Stream *, void *, uint64_t); } Stream;
typedef struct { bool (*save)(const Plugin *, const Stream *); bool (*load)(const Plugin *, const Stream *); } State;
typedef struct { uint32_t id; char name[256]; uint32_t flags, channels; const char *type; uint32_t pair; } PortInfo;
typedef struct { uint32_t (*count)(const Plugin *, bool input); bool (*get)(const Plugin *, uint32_t, bool input, PortInfo *); } Ports;
typedef struct { uint32_t id, dialects, preferred; char name[256]; } NotePortInfo;
typedef struct { uint32_t (*count)(const Plugin *, bool input); bool (*get)(const Plugin *, uint32_t, bool input, NotePortInfo *); } NotePorts;
typedef struct { uint32_t (*get)(const Plugin *); } Tail;
typedef Tail Latency;
_Static_assert(sizeof(ParamInfo) == 1320 && sizeof(PortInfo) == 288 && sizeof(Value) == 56 && sizeof(Note) == 40 &&
               sizeof(Midi) == 24 && sizeof(Plugin) == 96 && sizeof(Buffer) == 32 && sizeof(Process) == 64, "CLAP's records");

static int failures, instrument, notes_only, no_input, plain_gain, id_count, continuous_count, has_data, asked_for_tape, asked_for_life;
// The most bytes of one saved song this test keeps. A plug-in with data of its
// own, a recording for one, saves far more than its controls.
#define SONG (1 << 20)
// A test plug-in with data of its own (tests/doc/tape) counts here what it has alive.
#ifdef _WIN32
#define SHOWN __declspec(dllexport)
#else
#define SHOWN __attribute__((used, visibility("default")))
#endif
static atomic_llong living;
SHOWN void probe_alive(long long by) { atomic_fetch_add(&living, by); }
// And how often a sound of it was offered a document before it had heard which plug-in it belongs to.
static atomic_llong unowned;
SHOWN void probe_unowned(long long by) { atomic_fetch_add(&unowned, by); }
// A test plug-in that wants to know when a plug-in begins and ends (tests/life/teller)
// passes on here what it was told. It gets a new number each time.
static atomic_int begun, ended, greeted;
static atomic_ullong last_begun, last_ended;
SHOWN uint64_t probe_made(const char *name, uint64_t n) {
    if (n == 14 && !memcmp(name, "ORNG test host", 14)) atomic_fetch_add(&greeted, 1);
    uint64_t number = 5000 + (uint64_t)atomic_fetch_add(&begun, 1);
    atomic_store(&last_begun, number);
    return number;
}
SHOWN void probe_gone(uint64_t number) {
    atomic_fetch_add(&ended, 1);
    atomic_store(&last_ended, number);
}
static const char *clap_path, *vst3_path, *plugin_id;
static const Entry *entry;
static const Factory *factory;
static uint32_t ids[32], continuous[32], bypass_id;
static bool switches[32];
static V3 *told; // the VST3, asked what a place on a knob means
#define CHECK(ok, ...) do { if (!(ok)) { failures++; printf("  FAIL %s line %d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ---- The host's side ----
static atomic_int rescans;
static void rescan(const Host *h, uint32_t flags) { (void)h; if (flags & 1) rescans++; }
static void clear_param(const Host *h, uint32_t id, uint32_t flags) { (void)h; (void)id; (void)flags; }
static void request_flush(const Host *h) { (void)h; }
static const struct { void (*rescan)(const Host *, uint32_t); void (*clear)(const Host *, uint32_t, uint32_t); void (*flush)(const Host *); }
    host_params = {rescan, clear_param, request_flush};
// What a host is told about its project (ext/state.h), and the turn on the main
// thread that a plug-in asks for (host.h). The thread of main() is the main thread.
static _Thread_local int main_side;
static atomic_int dirties, dirties_elsewhere, turns_asked;
static void mark_dirty(const Host *h) { (void)h; atomic_fetch_add(main_side ? &dirties : &dirties_elsewhere, 1); }
static const struct { void (*mark_dirty)(const Host *); } host_state = {mark_dirty};
static void ask_turn(const Host *h) { (void)h; atomic_fetch_add(&turns_asked, 1); }
static const void *host_extension(const Host *h, const char *id) {
    (void)h;
    return !strcmp(id, "clap.params") ? (const void *)&host_params : !strcmp(id, "clap.state") ? (const void *)&host_state : NULL;
}
static void host_nothing(const Host *h) { (void)h; }
static const Host host = {{1, 2, 9}, NULL, "ORNG test host", "Jalopy Music", "", "1", host_extension, host_nothing, host_nothing, ask_turn};
// A host that keeps no state side and gives no turns, and one whose state side is empty.
static const void *no_state(const Host *h, const char *id) { (void)h; return strcmp(id, "clap.params") ? NULL : &host_params; }
static const Host deaf_host = {{1, 2, 9}, NULL, "ORNG test host", "Jalopy Music", "", "1", no_state, host_nothing, host_nothing, NULL};
static const struct { void (*mark_dirty)(const Host *); } empty_state = {NULL};
static const void *hollow_state(const Host *h, const char *id) {
    (void)h;
    return !strcmp(id, "clap.params") ? (const void *)&host_params : !strcmp(id, "clap.state") ? (const void *)&empty_state : NULL;
}
static const Host hollow_host = {{1, 2, 9}, NULL, "ORNG test host", "Jalopy Music", "", "1", hollow_state, host_nothing, host_nothing, ask_turn};
static const Host *hosting = &host;

typedef struct { Any *items; uint32_t n; } List;
static atomic_ullong heard; // how the thread counted when the plug-in asked the host for its events
static uint32_t list_size(const Events *e) { atomic_store(&heard, way()); return ((List *)e->ctx)->n; }
static const Header *list_get(const Events *e, uint32_t i) { return &((List *)e->ctx)->items[i].h; }
static bool no_push(const OutEvents *o, const Header *h) { (void)o; (void)h; return true; }
static const OutEvents nowhere = {NULL, no_push};
static Any value_event(uint32_t time, uint32_t id, double value) {
    Any a = {.v = {{sizeof(Value), time, 0, 5, 0}, id, NULL, -1, -1, -1, -1, value}};
    return a;
}
static Any note_event(uint32_t time, bool on, int key, int channel, double velocity) {
    Any a = {.n = {{sizeof(Note), time, 0, on ? 0 : 1, 0}, -1, 0, (int16_t)channel, (int16_t)key, velocity}};
    return a;
}

typedef struct { uint8_t *data; int64_t size, at, room, piece; int fail_at; } Bytes;
static int64_t stream_write(const Stream *s, void *from, uint64_t n) {
    Bytes *b = s->ctx;
    if (b->fail_at >= 0 && b->at >= b->fail_at) return -1;
    int64_t take = (int64_t)n;
    if (b->piece && take > b->piece) take = b->piece;
    if (take > b->room - b->size) return -1;
    memcpy(b->data + b->size, from, (size_t)take);
    b->size += take; b->at += take;
    return take;
}
static int64_t stream_read(const Stream *s, void *to, uint64_t n) {
    Bytes *b = s->ctx;
    if (b->fail_at >= 0 && b->at >= b->fail_at) return -1;
    int64_t take = b->size - b->at;
    if (take > (int64_t)n) take = (int64_t)n;
    if (b->piece && take > b->piece) take = b->piece;
    if (b->fail_at >= 0 && take > b->fail_at - b->at) take = b->fail_at - b->at; // good up to the break
    memcpy(to, b->data + b->at, (size_t)take);
    b->at += take;
    return take;
}

typedef struct { const Plugin *p; const Params *params; const State *state; double rate; uint32_t max; bool active; } Rig;
static Rig *rig_make(double rate, uint32_t max, bool activate) {
    const Plugin *p = factory->create(factory, hosting, plugin_id);
    if (!p || !p->init(p)) return NULL;
    Rig *r = calloc(1, sizeof *r);
    r->p = p; r->rate = rate; r->max = max;
    r->params = p->extension(p, "clap.params");
    r->state = p->extension(p, "clap.state");
    if (!r->params || !r->state) return NULL;
    if (activate) {
        if (!p->activate(p, rate, 1, max) || !p->start(p)) return NULL;
        r->active = true;
    }
    return r;
}
static Rig *rig_new(double rate, uint32_t max) { return rig_make(rate, max, true); }
static void rig_stop(Rig *r) { if (r->active) { r->p->stop(r->p); r->p->deactivate(r->p); r->active = false; } }
static void rig_free(Rig *r) { if (!r) return; rig_stop(r); r->p->destroy(r->p); free(r); }
// One block. Input and output may be the same memory.
static int32_t rig_block(Rig *r, float *in_l, float *in_r, float *out_l, float *out_r, uint32_t frames, Any *events, uint32_t count) {
    float *in[2] = {in_l, in_r}, *out[2] = {out_l, out_r};
    Buffer ib = {in, NULL, 2, 0, 0}, ob = {out, NULL, 2, 0, 0};
    List list = {events, count};
    Events ev = {&list, list_size, list_get};
    Process pr = {0, frames, NULL, no_input ? NULL : &ib, &ob, no_input ? 0 : 1, 1, &ev, &nowhere};
    return r->p->process(r->p, &pr);
}
static double get(Rig *r, uint32_t id) { double v = NAN; return r->params->value(r->p, id, &v) ? v : NAN; }
// A value without sound: in a block of no frames while the plug-in runs, through flush while it does not.
static void set(Rig *r, uint32_t id, double value) {
    Any a = value_event(0, id, value);
    if (r->active) { rig_block(r, NULL, NULL, NULL, NULL, 0, &a, 1); return; }
    List list = {&a, 1};
    Events ev = {&list, list_size, list_get};
    r->params->flush(r->p, &ev, &nowhere);
}
static int save(Rig *r, uint8_t *data, int room) {
    Bytes b = {data, 0, 0, room, 0, -1};
    Stream s = {&b, stream_write};
    if (r->state->save(r->p, &s)) return (int)b.size;
    if (b.size > room - 64) printf("  the plug-in saves more than the %d bytes this test keeps for one song\n", room);
    return -1;
}
static int song_of(V3 *v, uint8_t *out) {
    int n = v3_save(v, out, SONG);
    if (n < 0) printf("  the VST3 saved nothing: it failed, or its song is larger than the %d bytes this test keeps\n", SONG);
    return n;
}
static bool load(Rig *r, const uint8_t *data, int size) {
    if (size < 0) { // a song that could not be saved: the check that saved it has said so
        failures++;
        printf("  FAIL there is no saved song to load\n");
        return false;
    }
    Bytes b = {(uint8_t *)data, size, 0, size, 0, -1};
    Stream s = {&b, stream_read};
    return r->state->load(r->p, &s);
}
static bool about(double a, double b) { return fabs(a - b) <= 1e-9 * (1 + fabs(b)); }

// ---- The same performance through both formats ----
typedef struct { long frame; uint32_t id; double value; } Edit;
typedef struct { long frame; bool on; int pitch, channel; float velocity; } Key;
typedef struct { const Edit *edits; int edit_count; const Key *keys; int key_count; long frames; const int *blocks; int block_count; } Score;
static float *noise(long frames) {
    float *x = malloc(sizeof(float) * 2 * (size_t)frames);
    uint32_t seed = 12345;
    for (long i = 0; i < 2 * frames; i++) {
        seed = seed * 1664525u + 1013904223u;
        x[i] = (float)((seed >> 8) / 8388608.0 - 1.0);
    }
    return x;
}
static void split(const float *input, long frames, float *l, float *r) {
    for (long i = 0; i < frames; i++) { l[i] = input ? input[2 * i] : 0; r[i] = input ? input[2 * i + 1] : 0; }
}
static int by_time(const void *a, const void *b) { return (int)((const Any *)a)->h.time - (int)((const Any *)b)->h.time; }
static bool play_clap(Rig *r, const Score *s, const float *input, bool in_place, float *left, float *right) {
    float *in_l = malloc(4 * (size_t)s->frames), *in_r = malloc(4 * (size_t)s->frames);
    split(input, s->frames, in_l, in_r);
    if (in_place) { memcpy(left, in_l, 4 * (size_t)s->frames); memcpy(right, in_r, 4 * (size_t)s->frames); }
    bool ok = true;
    long at = 0;
    for (int b = 0; ok && at < s->frames; b++) {
        long n = s->blocks[b % s->block_count];
        if (n > s->frames - at) n = s->frames - at;
        Any events[256];
        uint32_t count = 0;
        for (int i = 0; i < s->edit_count; i++)
            if (s->edits[i].frame >= at && s->edits[i].frame < at + n)
                events[count++] = value_event((uint32_t)(s->edits[i].frame - at), s->edits[i].id, s->edits[i].value);
        for (int i = 0; i < s->key_count; i++)
            if (s->keys[i].frame >= at && s->keys[i].frame < at + n)
                events[count++] = note_event((uint32_t)(s->keys[i].frame - at), s->keys[i].on, s->keys[i].pitch, s->keys[i].channel, s->keys[i].velocity);
        qsort(events, count, sizeof *events, by_time); // CLAP wants them in order of time
        ok = rig_block(r, in_place ? left + at : in_l + at, in_place ? right + at : in_r + at, left + at, right + at, (uint32_t)n, events, count) != 0;
        at += n;
    }
    free(in_l); free(in_r);
    return ok;
}
// The VST3 host's side of the same edits: a step at k is "old value at k-1, new value at k".
static bool play_vst3(V3 *v, const Score *s, const float *input, double *held, float *left, float *right) {
    float *in_l = malloc(4 * (size_t)s->frames), *in_r = malloc(4 * (size_t)s->frames);
    split(input, s->frames, in_l, in_r);
    bool ok = true;
    long at = 0;
    for (int b = 0; ok && at < s->frames; b++) {
        long n = s->blocks[b % s->block_count];
        if (n > s->frames - at) n = s->frames - at;
        V3Point points[512];
        V3Note notes[64];
        int pc = 0, nc = 0;
        for (int c = 0; c < id_count; c++) {
            long last = -1;
            for (int i = 0; i < s->edit_count; i++) {
                const Edit *e = &s->edits[i];
                if (e->id != ids[c] || e->frame < at || e->frame >= at + n) continue;
                long k = e->frame - at;
                if (!switches[c] && k > last + 1) points[pc++] = (V3Point){e->id, (int32_t)(k - 1), held[c]};
                held[c] = switches[c] ? e->value >= 0.5 : e->value;
                points[pc++] = (V3Point){e->id, (int32_t)k, held[c]};
                last = k;
            }
        }
        for (int i = 0; i < s->key_count; i++) {
            const Key *k = &s->keys[i];
            if (k->frame >= at && k->frame < at + n) notes[nc++] = (V3Note){(int32_t)(k->frame - at), k->on ? k->velocity : 0, k->pitch, k->channel};
        }
        float *in[2] = {in_l + at, in_r + at}, *out[2] = {left + at, right + at};
        ok = v3_process(v, in, out, (int)n, points, pc, notes, nc);
        at += n;
    }
    free(in_l); free(in_r);
    return ok;
}
static long first_difference(const float *a, const float *b, long n) {
    for (long i = 0; i < n; i++) if (memcmp(&a[i], &b[i], 4)) return i;
    return -1;
}
static void defaults(double *held) {
    V3Knob knob;
    for (int c = 0; c < id_count && v3_knob(told, c, &knob); c++) held[c] = knob.first;
}
static void compare(const Score *s, double rate, bool in_place, const char *what) {
    float *input = instrument ? NULL : noise(s->frames);
    size_t n = (size_t)s->frames;
    float *cl = calloc(n, 4), *cr = calloc(n, 4), *vl = calloc(n, 4), *vr = calloc(n, 4);
    double held[32];
    int before = failures;
    defaults(held);
    Rig *r = rig_new(rate, 512);
    V3 *v = v3_open(vst3_path, rate, 512, 2);
    CHECK(r && v, "%s: could not open both formats", what);
    if (r && v) {
        CHECK(play_clap(r, s, input, in_place, cl, cr), "%s: the CLAP plug-in refused a block", what);
        CHECK(play_vst3(v, s, input, held, vl, vr), "%s: the VST3 refused a block", what);
        long d = first_difference(cl, vl, s->frames);
        CHECK(d < 0, "%s: left differs from the VST3 at frame %ld: %.9g against %.9g", what, d, cl[d < 0 ? 0 : d], vl[d < 0 ? 0 : d]);
        d = first_difference(cr, vr, s->frames);
        CHECK(d < 0, "%s: right differs from the VST3 at frame %ld: %.9g against %.9g", what, d, cr[d < 0 ? 0 : d], vr[d < 0 ? 0 : d]);
        double energy = 0;
        for (long i = 0; i < s->frames; i++) energy += fabs(cl[i]);
        CHECK(notes_only || energy > 1, "%s: the output is silent, so the comparison says nothing", what);
        if (failures == before) printf("  %s: %ld frames at %.0f Hz, every sample equal to the VST3\n", what, s->frames, rate);
    }
    rig_free(r);
    if (v) v3_close(v);
    free(input); free(cl); free(cr); free(vl); free(vr);
}
// A drum kit answers few keys. Two that sound, so that every check has something to hear.
static int key_a = 60, key_b = 72;
static bool sounds(int key) {
    float zero[512] = {0}, l[512], rr[512];
    double energy = 0;
    Rig *r = rig_new(48000, 512);
    Any on = note_event(0, true, key, 0, 100 / 127.0);
    if (r && rig_block(r, zero, zero, l, rr, 512, &on, 1)) for (int i = 0; i < 512; i++) energy += fabs(l[i]);
    rig_free(r);
    return energy > 0.01;
}
static void find_keys(void) {
    if (sounds(key_a) && sounds(key_b)) return;
    int found[2], n = 0;
    for (int i = 0; i < 128 && n < 2; i++) {
        int key = (36 + i) % 128; // the bass drum of most kits first
        if (sounds(key)) found[n++] = key;
    }
    if (!n) return; // the checks say that it is silent
    key_a = found[0];
    key_b = found[n - 1];
}
static const int mixed_blocks[] = {1, 7, 64, 512, 3, 256, 100, 511, 2};
static Score main_score(Edit *edits, Key *keys) {
    Score s = {.edits = edits, .keys = keys, .frames = 6000, .blocks = mixed_blocks, .block_count = 9};
    uint32_t a = continuous[0], b = continuous[continuous_count > 1 ? 1 : 0];
    Edit e[] = {{0, a, 0.25}, {700, a, 0.8}, {701, a, 0.1}, {1500, bypass_id, 1}, {1510, bypass_id, 0},
                {2600, b, 0.625}, {3000, bypass_id, 1}, {3500, bypass_id, 0}, {5999, a, 1}};
    memcpy(edits, e, sizeof e);
    s.edit_count = 9;
    if (instrument) {
        Key k[] = {{0, true, key_a, 0, 100 / 127.0f}, {300, true, key_b, 0, 0.5f}, {900, false, key_a, 0, 0}, {901, true, 67, 1, 1.0f},
                   {2000, false, key_b, 0, 0}, {2500, true, 48, 0, 0.25f}, {4000, false, 67, 1, 0}, {5000, false, 48, 0, 0}};
        memcpy(keys, k, sizeof k);
        s.key_count = 8;
    }
    return s;
}

// ---- The checks ----
static void test_entry(void) {
    CHECK(entry->version.major == 1, "the entry speaks CLAP %u", entry->version.major);
    CHECK(!entry->factory("clap.plugin-factory-of-another-kind") && !entry->factory(""), "a factory nobody knows");
    CHECK(factory->count(factory) == 1, "one plug-in");
    const Descriptor *d = factory->descriptor(factory, 0);
    CHECK(d && !factory->descriptor(factory, 1), "its descriptor, and none after it");
    if (!d) return;
    CHECK(!strcmp(d->id, plugin_id), "the id is %s", d->id);
    CHECK(d->name && *d->name && d->vendor && *d->vendor && d->release && *d->release, "name, vendor and version");
    CHECK(d->url && d->manual && d->support && d->description, "CLAP wants a text everywhere, an empty one where there is nothing to say");
    printf("  %s, \"%s\" by %s, version %s\n", d->id, d->name ? d->name : "", d->vendor ? d->vendor : "", d->release ? d->release : "");
    bool kind = false;
    int n = 0;
    for (; d->features && d->features[n]; n++) if (!strcmp(d->features[n], instrument ? "instrument" : notes_only ? "note-effect" : "audio-effect")) kind = true;
    CHECK(kind && n >= (notes_only ? 1 : 2), "the features say what it is");
    char longer[300];
    snprintf(longer, sizeof longer, "%sx", plugin_id);
    CHECK(!factory->create(factory, &host, longer) && !factory->create(factory, &host, "") , "a plug-in under another id");
    Host old = host;
    old.version.major = 0;
    CHECK(!factory->create(factory, &old, plugin_id), "a host from before CLAP 1");
    // A second init counts, and one deinit leaves the plug-in usable.
    CHECK(entry->init(clap_path), "a second init");
    entry->deinit();
    Rig *r = rig_new(48000, 64);
    CHECK(r != NULL, "after init, init, deinit the plug-in still opens");
    if (r) {
        CHECK(r->p->desc == d, "the plug-in names its descriptor");
        CHECK(!r->p->extension(r->p, "clap.nothing-like-this"), "an extension nobody knows");
        const Ports *ports = r->p->extension(r->p, "clap.audio-ports");
        PortInfo info;
        uint32_t own = no_input ? 0 : 1, inputs = ports ? ports->count(r->p, true) : 9;
        CHECK(ports && ports->count(r->p, false) == 1 && (inputs == own || inputs == own + 1), "ports");
        CHECK(ports && !ports->get(r->p, inputs, true, &info), "no input after the last");
        CHECK(ports && ports->get(r->p, 0, false, &info) && info.channels == 2 && (info.flags & 1) && !strcmp(info.type, "stereo"), "a stereo main output");
        CHECK(ports && !ports->get(r->p, 1, false, &info), "no second output");
        if (!no_input) {
            PortInfo in;
            CHECK(ports->get(r->p, 0, true, &in) && in.channels == 2 && in.pair == info.id && info.pair == in.id && in.id != info.id, "input and output may share memory");
        }
        const NotePorts *notes = r->p->extension(r->p, "clap.note-ports");
        uint32_t outs = (uint32_t)v3_note_outputs(told);
        CHECK(!!notes == (instrument || outs), "note ports only on an instrument and on a plug-in that sends notes");
        NotePortInfo np;
        if (notes) CHECK(notes->count(r->p, true) == 1 && notes->count(r->p, false) == outs && notes->get(r->p, 0, true, &np) && (np.dialects & 1), "one note input that takes CLAP notes, and an output if the VST3 has one");
    }
    rig_free(r);
}
static void test_parameters(void) {
    Rig *r = rig_new(48000, 64);
    CHECK(r->params->count(r->p) == (uint32_t)id_count, "%u parameters, the VST3 has %d", r->params->count(r->p), id_count);
    int bypasses = 0;
    for (int i = 0; i < id_count; i++) {
        ParamInfo info;
        V3Knob knob;
        memset(&info, 0x55, sizeof info);
        CHECK(r->params->info(r->p, (uint32_t)i, &info) && v3_knob(told, i, &knob), "parameter %d", i);
        CHECK(info.id == knob.id, "parameter %d has id %u, in the VST3 %u", i, info.id, knob.id);
        CHECK(info.min == 0 && info.max == 1 && info.first == knob.first, "parameter %u runs from %g to %g and starts at %g", info.id, info.min, info.max, info.first);
        CHECK(!!(info.flags & 1) == (knob.steps == 1) && (info.flags & 32) && !!(info.flags & 16) == !!knob.bypass, "parameter %u has flags %u", info.id, info.flags);
        CHECK(info.name[0] && memchr(info.name, 0, 256) && memchr(info.module, 0, 1024), "parameter %u has a name that ends", info.id);
        CHECK(get(r, info.id) == knob.first, "a fresh plug-in starts at its defaults");
        bypasses += (info.flags & 16) != 0;
        // The text: what the VST3 would show, number and unit. And back.
        const double places[] = {0, 0.2, 0.5, 0.875, 1};
        for (int k = 0; k < 5; k++) {
            char text[64] = "", small[4] = "zzz";
            double back = -1;
            CHECK(r->params->to_text(r->p, info.id, places[k], text, sizeof text) && text[0], "parameter %u has no text for %g", info.id, places[k]);
            CHECK(r->params->from_text(r->p, info.id, text, &back), "parameter %u does not read its own text \"%s\"", info.id, text);
            if (knob.steps == 1) {
                CHECK(!strcmp(text, places[k] >= 0.5 ? "On" : "Off") && back == (places[k] >= 0.5), "switch %u says \"%s\" for %g", info.id, text, places[k]);
            } else {
                double shown = strtod(text, NULL);
                double span = fabs(v3_plain(told, info.id, 1) - v3_plain(told, info.id, 0));
                // The same digits as the VST3 shows, then nothing or a space and the unit.
                char same[128] = "";
                int n = v3_text(told, info.id, places[k], same);
                CHECK(n && !strncmp(text, same, (size_t)n) && (!text[n] || text[n] == ' '), "parameter %u at %g shows \"%s\", the VST3 shows \"%s\"", info.id, places[k], text, same);
                CHECK(fabs(v3_plain(told, info.id, back) - shown) <= span * 1e-6 + 1e-9, "parameter %u reads \"%s\" as %g", info.id, text, back);
                if (knob.unit[0]) CHECK(strstr(text, " ") && strlen(text) > strlen(knob.unit), "parameter %u shows \"%s\" without its unit", info.id, text);
            }
            CHECK(r->params->to_text(r->p, info.id, places[k], small, sizeof small) && !small[3], "a text for a small room must end inside it");
        }
        double v;
        CHECK(!r->params->to_text(r->p, info.id, NAN, (char[8]){0}, 8) && !r->params->from_text(r->p, info.id, "no number", &v), "not a number, and no number");
    }
    double v;
    char text[16];
    CHECK(bypasses == 1, "%d bypass parameters", bypasses);
    CHECK(!r->params->info(r->p, (uint32_t)id_count, &(ParamInfo){0}) && !r->params->value(r->p, 4000000000u, &v) &&
          !r->params->to_text(r->p, 4000000000u, 0.5, text, sizeof text), "a parameter that is not there");
    // Values: held inside the range, a switch 0 or 1, read back at once and after a block.
    uint32_t id = continuous[0];
    float l[64] = {0}, rr[64] = {0};
    set(r, id, 0.375); CHECK(get(r, id) == 0.375, "a value read back: %g", get(r, id));
    set(r, id, 7); CHECK(get(r, id) == 1, "a value above the range is held at the top: %g", get(r, id));
    set(r, id, -3); CHECK(get(r, id) == 0, "a value below the range is held at the bottom: %g", get(r, id));
    set(r, id, 0.375); set(r, id, NAN); CHECK(get(r, id) == 0.375, "not a number is left out: %g", get(r, id));
    set(r, bypass_id, 0.7); CHECK(get(r, bypass_id) == 1, "a switch is 0 or 1: %g", get(r, bypass_id));
    set(r, bypass_id, 0);
    Any a = value_event(10, id, 0.625);
    CHECK(rig_block(r, l, rr, l, rr, 64, &a, 1) && get(r, id) == 0.625, "a value inside a block shows after it: %g", get(r, id));
    // A value for one note or one key is not a value for the plug-in.
    a = value_event(0, id, 0.9); a.v.key = 60;
    rig_block(r, l, rr, l, rr, 64, &a, 1);
    a = value_event(0, id, 0.9); a.v.note = 3;
    rig_block(r, l, rr, l, rr, 64, &a, 1);
    a = value_event(0, id, 0.9); a.h.space = 7; // another maker's kind of event
    rig_block(r, l, rr, l, rr, 64, &a, 1);
    a = value_event(0, 4000000000u, 0.9);
    rig_block(r, l, rr, l, rr, 64, &a, 1);
    CHECK(get(r, id) == 0.625, "an event for a note, a key, another kind or another parameter moved the knob to %g", get(r, id));
    // The word the plug-in gave for a parameter may come back with the event, also a wrong one.
    ParamInfo second;
    r->params->info(r->p, 1, &second);
    a = value_event(0, id, 0.25); a.v.cookie = second.cookie;
    rig_block(r, l, rr, l, rr, 64, &a, 1);
    CHECK(get(r, id) == 0.25 && (ids[1] == id || get(r, ids[1]) != 0.25), "an event with another parameter's cookie");
    // A stopped plug-in takes values through flush.
    rig_stop(r);
    set(r, id, 0.75);
    CHECK(get(r, id) == 0.75, "a stopped plug-in does not hear a change: %g", get(r, id));
    CHECK(r->p->activate(r->p, 48000, 1, 64) && r->p->start(r->p), "start again");
    r->active = true;
    CHECK(get(r, id) == 0.75 && rig_block(r, l, rr, l, rr, 64, NULL, 0) && get(r, id) == 0.75, "the value survives the start: %g", get(r, id));
    rig_free(r);
}
static void test_sound(void) {
    Edit edits[16];
    Key keys[16];
    Score s = main_score(edits, keys);
    compare(&s, 48000, false, "mixed block sizes");
    compare(&s, 44100, true, "input and output in the same memory");
    static const int small[] = {32};
    s.blocks = small; s.block_count = 1;
    compare(&s, 96000, false, "blocks of 32");
}
// Where inside a block does a change land. Only a plain gain shows it in the level.
static void test_automation(void) {
    if (!plain_gain) { printf("  not run: reading the landing frame off the output needs a plain gain; here the comparison with the VST3 covers timing\n"); return; }
    Rig *r = rig_new(48000, 512);
    uint32_t id = continuous[0];
    float in[512], l[512], rr[512];
    for (int i = 0; i < 512; i++) in[i] = 1;
    const uint32_t spots[] = {0, 1, 63, 64, 255, 511};
    int exact = 0;
    for (int k = 0; k < 6; k++) {
        set(r, id, 0.5);
        rig_block(r, in, in, l, rr, 512, NULL, 0);
        Any a = value_event(spots[k], id, 1);
        rig_block(r, in, in, l, rr, 512, &a, 1);
        bool ok = (spots[k] == 0 || l[spots[k] - 1] == 1.0f) && l[spots[k]] == 2.0f && l[511] == 2.0f;
        CHECK(ok, "a change for frame %u: level %g before it, %g on it", spots[k], spots[k] ? l[spots[k] - 1] : 0, l[spots[k]]);
        exact += ok;
    }
    // Two changes in one block, and one whose time lies beyond the block: on its last frame.
    set(r, id, 0.5);
    rig_block(r, in, in, l, rr, 512, NULL, 0);
    Any two[] = {value_event(100, id, 1), value_event(300, id, 0.5)};
    rig_block(r, in, in, l, rr, 512, two, 2);
    CHECK(l[99] == 1.0f && l[100] == 2.0f && l[299] == 2.0f && l[300] == 1.0f, "two changes in one block: %g %g %g %g", l[99], l[100], l[299], l[300]);
    Any late = value_event(9000, id, 1);
    rig_block(r, in, in, l, rr, 512, &late, 1);
    CHECK(l[510] == 1.0f && l[511] == 2.0f && get(r, id) == 1, "a change timed beyond the block: %g %g", l[510], l[511]);
    // Out of order, which CLAP forbids and hosts still do: each lands on its own frame.
    set(r, id, 0.5);
    rig_block(r, in, in, l, rr, 512, NULL, 0);
    Any mixed[] = {value_event(300, id, 0.5), value_event(100, id, 1)};
    rig_block(r, in, in, l, rr, 512, mixed, 2);
    CHECK(l[99] == 1.0f && l[100] == 2.0f && l[300] == 1.0f, "two changes sent in the wrong order: %g %g %g", l[99], l[100], l[300]);
    if (exact == 6) printf("  a change lands on its frame: 6 of 6 places in a block of 512, exact\n");
    rig_free(r);
}
static void test_state(void) {
    Rig *r = rig_new(48000, 512);
    V3 *v = v3_open(vst3_path, 48000, 512, 2);
    float zl[64] = {0}, zr[64] = {0}, ol[64], orr[64];
    float *in[2] = {zl, zr}, *out[2] = {ol, orr};
    V3Point points[32];
    static uint8_t a[SONG], b[SONG], c[SONG];
    for (int i = 0; i < id_count; i++) {
        double place = switches[i] ? (i % 2) : 0.125 + 0.75 * i / id_count;
        set(r, ids[i], place);
        points[i] = (V3Point){ids[i], 0, place};
    }
    CHECK(v3_process(v, in, out, 64, points, id_count, NULL, 0), "VST3 block");
    // A block in the plug-in too: one may have data of its own from its first block on.
    rig_block(r, zl, zr, ol, orr, 64, NULL, 0);
    int na = save(r, a, SONG), nb = song_of(v, b);
    CHECK(na == nb && na > 0 && !memcmp(a, b, (size_t)na), "the CLAP plug-in saves %d bytes and the VST3 %d, or other ones", na, nb);
    if (na != nb || na <= 0) { v3_close(v); rig_free(r); return; } // the rest would compare nothing
    printf("  same values: %d saved bytes, identical in both formats\n", na);
    // The same again after a block, and through a stream that takes three bytes at a time.
    rig_block(r, zl, zr, ol, orr, 64, NULL, 0);
    Bytes slow = {c, 0, 0, SONG, 3, -1};
    Stream ws = {&slow, stream_write};
    CHECK(r->state->save(r->p, &ws) && slow.size == na && !memcmp(a, c, (size_t)na), "saved in pieces of three bytes");
    // The VST3's song into a fresh plug-in, running and not, whole and in pieces.
    for (int way = 0; way < 4; way++) {
        Rig *fresh = rig_make(48000, 512, way < 2);
        Bytes from = {b, nb, 0, nb, way % 2 ? 7 : 0, -1};
        Stream rs = {&from, stream_read};
        int before = rescans;
        CHECK(fresh->state->load(fresh->p, &rs), "the VST3's song was refused (way %d)", way);
        CHECK(rescans == before + 1, "the host was told %d times that values moved (way %d)", rescans - before, way);
        for (int i = 0; i < id_count; i++) CHECK(about(get(fresh, ids[i]), points[i].value), "way %d: control %u shows %g at once", way, ids[i], get(fresh, ids[i]));
        if (way >= 2) { fresh->p->activate(fresh->p, 48000, 1, 512); fresh->p->start(fresh->p); fresh->active = true; }
        rig_block(fresh, zl, zr, ol, orr, 64, NULL, 0);
        for (int i = 0; i < id_count; i++) CHECK(about(get(fresh, ids[i]), points[i].value), "way %d: control %u shows %g after a block", way, ids[i], get(fresh, ids[i]));
        int nc = save(fresh, c, SONG);
        CHECK(nc == nb && !memcmp(b, c, (size_t)nb), "way %d: the song came back as other bytes", way);
        before = rescans;
        CHECK(load(fresh, b, nb) && rescans == before, "the same song again moves nothing, the host was told %d times", rescans - before);
        rig_free(fresh);
    }
    // And the plug-in's song into a fresh VST3.
    V3 *other = v3_open(vst3_path, 48000, 512, 2);
    CHECK(v3_load(other, a, na), "the VST3 refused the CLAP plug-in's song");
    v3_process(other, in, out, 64, NULL, 0, NULL, 0);
    int nc = song_of(other, c);
    CHECK(nc == na && !memcmp(a, c, (size_t)na), "through the VST3 the song came back as other bytes");
    if (other) v3_close(other);
    if (!has_data) {
        // A song that a later build of this plug-in saved, with data of its own
        // after the controls: the controls are taken and the data is left, as
        // the VST3 does. The frame is the VST3's: "ODOC", version 1, eight
        // bytes, their XXH64.
        static const uint8_t frame[32] = {'O', 'D', 'O', 'C', 1, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 'O', 'R', 'N', 'G', 'D', 'A', 'T', 'A',
                                          0x13, 0xac, 0x2b, 0x30, 0x27, 0x00, 0xf9, 0xb4};
        memcpy(c, b, (size_t)nb);
        memcpy(c + nb, frame, 32);
        Rig *older = rig_new(48000, 512);
        CHECK(older && load(older, c, nb + 32), "a song with data of a later build was refused");
        for (int i = 0; i < id_count; i++) CHECK(about(get(older, ids[i]), points[i].value), "after a song with data of a later build control %u shows %g", ids[i], get(older, ids[i]));
        CHECK(save(older, c, SONG) == nb && !memcmp(c, b, (size_t)nb), "after a song with data of a later build the plug-in saves other bytes than its controls");
        printf("  a song with data of a later build: the controls taken, the data left\n");
        rig_free(older);
    }
    // Both loaded with the same song play the same sound.
    Edit edits[16];
    Key keys[16];
    Score s = main_score(edits, keys);
    s.edit_count = 0;
    float *input = instrument ? NULL : noise(s.frames);
    size_t n = (size_t)s.frames;
    float *cl = calloc(n, 4), *cr = calloc(n, 4), *vl = calloc(n, 4), *vr = calloc(n, 4);
    double held[32];
    Rig *loaded = rig_new(48000, 512);
    V3 *recalled = v3_open(vst3_path, 48000, 512, 2);
    CHECK(load(loaded, b, nb) && v3_load(recalled, b, nb), "the song into both");
    for (int i = 0; i < id_count; i++) held[i] = points[i].value;
    CHECK(play_clap(loaded, &s, input, false, cl, cr) && play_vst3(recalled, &s, input, held, vl, vr), "both play");
    long d = first_difference(cl, vl, s.frames), e = first_difference(cr, vr, s.frames);
    CHECK(d < 0 && e < 0, "after the same song the sound differs at frame %ld", d < 0 ? e : d);
    if (d < 0 && e < 0) printf("  the VST3's song into the CLAP plug-in and back: same values, same bytes, same %ld samples\n", s.frames);
    rig_free(loaded); v3_close(recalled);
    free(input); free(cl); free(cr); free(vl); free(vr);
    v3_close(v);
    rig_free(r);
}
static uint32_t crc32c(const uint8_t *p, size_t n) {
    uint32_t c = ~0u;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82F63B78u & (0u - (c & 1)));
    }
    return ~c;
}
static void seal(uint8_t *packet, int size) {
    uint32_t sum = crc32c(packet, (size_t)size - 4);
    memcpy(packet + size - 4, &sum, 4);
}
static void test_hostile_state(void) {
    for (int running = 0; running < 2; running++) {
        Rig *r = rig_make(48000, 512, running);
        uint32_t id = continuous[0];
        set(r, id, 0.4);
        static uint8_t good[SONG], bad[SONG], now[SONG];
        int n = save(r, good, SONG), tried = 0, taken = 0;
        // The controls come first. A plug-in with data of its own has that after them.
        int p = 28 + 12 * id_count;
        CHECK(n == p || (has_data && n >= p + 24), "a song of %d bytes", n);
        if (n < p) { rig_free(r); continue; }
        uint32_t sum;
        memcpy(&sum, good + p - 4, 4);
        CHECK(sum == crc32c(good, (size_t)p - 4), "this test no longer knows the song's checksum");
#define REFUSED(bytes, size, what) do { \
            int before = rescans; tried++; \
            bool ok = load(r, bytes, size); \
            if (ok) taken++; \
            CHECK(!ok, "hostile song accepted: %s", what); \
            CHECK(save(r, now, SONG) == n && !memcmp(now, good, (size_t)n) && get(r, id) == 0.4 && rescans == before, "%s changed the plug-in", what); \
        } while (0)
        REFUSED(good, 0, "an empty song");
        REFUSED(good, n - 1, "one byte short");
        REFUSED(good, 5, "five bytes");
        memcpy(bad, good, (size_t)n); bad[28 + 3] ^= 0x10;
        REFUSED(bad, n, "one flipped bit in a value");
        memcpy(bad, good, (size_t)n); bad[p - 1] ^= 1;
        REFUSED(bad, n, "a wrong checksum");
        memcpy(bad, good, (size_t)n); bad[0] ^= 1; seal(bad, p);
        REFUSED(bad, n, "another plug-in's class, checksum right");
        double two = 2.0, nan = NAN, minus = -0.25;
        memcpy(bad, good, (size_t)n); memcpy(bad + 28, &two, 8); seal(bad, p);
        REFUSED(bad, n, "a value of 2.0, checksum right");
        memcpy(bad, good, (size_t)n); memcpy(bad + 28, &nan, 8); seal(bad, p);
        REFUSED(bad, n, "not a number, checksum right");
        memcpy(bad, good, (size_t)n); memcpy(bad + 28, &minus, 8); seal(bad, p);
        REFUSED(bad, n, "a negative value, checksum right");
        memcpy(bad, good, (size_t)n); bad[16] ^= 7; seal(bad, p);
        REFUSED(bad, n, "an unknown version of the song, checksum right");
        // A stream that breaks in the middle, in reading and in writing.
        Bytes broken = {good, n, 0, n, 0, n / 2};
        Stream rs = {&broken, stream_read};
        tried++;
        CHECK(!r->state->load(r->p, &rs) && get(r, id) == 0.4, "a stream that broke half way was taken as a song");
        Bytes full = {now, 0, 0, n / 2, 0, -1};
        Stream ws = {&full, stream_write};
        CHECK(!r->state->save(r->p, &ws), "a save into a stream without room said it worked");
        // After all that a good song still loads.
        set(r, id, 0.9);
        CHECK(load(r, good, n) && get(r, id) == 0.4, "a good song after the bad ones");
        float l[64] = {0}, rr[64] = {0};
        CHECK(rig_block(r, l, rr, l, rr, running ? 64 : 0, NULL, 0) || !running, "still plays");
        if (running) printf("  %d damaged songs offered to a running plug-in and %d to a stopped one, %d accepted\n", tried, tried, taken);
        rig_free(r);
    }
}
static void test_blocks(void) {
    Rig *r = rig_new(48000, 512);
    uint32_t id = continuous[0];
    float *in = malloc(4 * 600), *l = malloc(4 * 600), *rr = malloc(4 * 600);
    for (int i = 0; i < 600; i++) in[i] = 1;
    // No frames: values count, no sample is written.
    l[0] = 77;
    Any a = value_event(0, id, 0.5);
    CHECK(rig_block(r, in, in, l, rr, 0, &a, 1) && l[0] == 77 && get(r, id) == 0.5, "a block of no frames");
    CHECK(rig_block(r, in, in, l, rr, 1, NULL, 0) && rig_block(r, in, in, l, rr, 512, NULL, 0), "one frame, and the most");
    CHECK(rig_block(r, in, in, l, rr, 513, NULL, 0) == 0, "more frames than promised were taken");
    CHECK(rig_block(r, in, in, l, rr, 64, NULL, 0), "and a good block after the refused one");
    // Records a host must not send: no output, one channel, no memory.
    float *one[1] = {l}, *none[2] = {NULL, NULL}, *two[2] = {in, in};
    Buffer ib = {two, NULL, 2, 0, 0}, mono = {one, NULL, 1, 0, 0}, empty = {none, NULL, 2, 0, 0}, nothing = {NULL, NULL, 2, 0, 0};
    Process pr = {0, 64, NULL, instrument ? NULL : &ib, &mono, instrument ? 0 : 1, 1, NULL, NULL};
    CHECK(r->p->process(r->p, &pr) == 0, "a mono output was taken");
    pr.out = &empty; CHECK(r->p->process(r->p, &pr) == 0, "an output without memory was taken");
    pr.out = &nothing; CHECK(r->p->process(r->p, &pr) == 0, "an output without a list was taken");
    pr.outs = 0; CHECK(r->p->process(r->p, &pr) == 0, "no output was taken");
    // No list of events at all is no events.
    float *good[2] = {l, rr};
    Buffer ob = {good, NULL, 2, 0, 0};
    pr.out = &ob; pr.outs = 1;
    CHECK(r->p->process(r->p, &pr) != 0, "a block without a list of events");
    if (!instrument) {
        // An effect whose input is not connected plays silence in.
        pr.ins = 0; pr.in = NULL;
        CHECK(r->p->process(r->p, &pr) != 0, "a block without input");
    }
    // More changes than there is room for: the last one still counts.
    uint32_t many = 5000;
    Any *flood = malloc(sizeof(Any) * many);
    for (uint32_t i = 0; i < many; i++) flood[i] = value_event(i % 512, id, (i % 100) / 100.0);
    qsort(flood, many, sizeof *flood, by_time);
    double last = flood[many - 1].v.value;
    CHECK(rig_block(r, in, in, l, rr, 512, flood, many) && get(r, id) == last, "after %u changes in one block the knob shows %g, the last one said %g", many, get(r, id), last);
    free(flood);
    // Stop and start keep the values and take another rate and size.
    set(r, id, 0.875);
    rig_stop(r);
    CHECK(get(r, id) == 0.875, "a stopped plug-in shows %g", get(r, id));
    CHECK(!r->p->activate(r->p, 0, 1, 64) && !r->p->activate(r->p, NAN, 1, 64) && !r->p->activate(r->p, 48000, 1, 0), "a rate of 0, no rate, no frames");
    CHECK(r->p->activate(r->p, 22050, 1, 32) && r->p->start(r->p), "start at another rate");
    r->active = true;
    CHECK(get(r, id) == 0.875 && rig_block(r, in, in, l, rr, 32, NULL, 0) && rig_block(r, in, in, l, rr, 33, NULL, 0) == 0, "values and the new size hold");
    CHECK(!r->p->activate(r->p, 48000, 1, 64), "a second activate was taken");
    free(in); free(l); free(rr);
    rig_free(r);
    // Destroyed while running, as a host that crashes out does.
    r = rig_new(48000, 64);
    r->p->destroy(r->p);
    free(r);
}
// A plug-in that asks is told once when it begins, with the host's name, and once
// when it ends, with the number it gave. A new rate in between is neither.
static void test_life(void) {
    int begun0 = atomic_load(&begun), ended0 = atomic_load(&ended), greeted0 = atomic_load(&greeted);
    Rig *a = rig_new(48000, 512);
    if (atomic_load(&begun) == begun0) {
        if (asked_for_life) CHECK(0, "a plug-in began and was not told");
        else printf("  not run: this plug-in does not ask when it begins and ends\n");
        rig_free(a);
        return;
    }
    uint64_t number_a = atomic_load(&last_begun);
    CHECK(atomic_load(&begun) == begun0 + 1, "one new plug-in, and it was told %d times", atomic_load(&begun) - begun0);
    CHECK(atomic_load(&greeted) == greeted0 + 1, "the plug-in did not get the host's name, ORNG test host");
    float l[64] = {0}, rr[64] = {0};
    for (int turn = 0; turn < 3; turn++) {
        rig_stop(a);
        a->active = a->p->activate(a->p, 96000, 1, 512) && a->p->start(a->p);
        CHECK(a->active && rig_block(a, l, rr, l, rr, 64, NULL, 0), "a new rate and a block after it");
    }
    CHECK(atomic_load(&begun) == begun0 + 1 && atomic_load(&ended) == ended0,
          "three new rates: the plug-in was told of %d more and of %d ends", atomic_load(&begun) - begun0 - 1, atomic_load(&ended) - ended0);
    Rig *b = rig_new(44100, 512);
    uint64_t number_b = atomic_load(&last_begun);
    CHECK(atomic_load(&begun) == begun0 + 2 && number_b != number_a, "a second plug-in beside the first");
    rig_free(a);
    CHECK(atomic_load(&ended) == ended0 + 1 && atomic_load(&last_ended) == number_a,
          "the first was destroyed: %d ends, the last with the number %llu, its own is %llu", atomic_load(&ended) - ended0,
          (unsigned long long)atomic_load(&last_ended), (unsigned long long)number_a);
    CHECK(rig_block(b, l, rr, l, rr, 64, NULL, 0), "the second after the first was destroyed");
    rig_free(b);
    CHECK(atomic_load(&ended) == ended0 + 2 && atomic_load(&last_ended) == number_b,
          "the second was destroyed: %d ends, the last with the number %llu, its own is %llu", atomic_load(&ended) - ended0,
          (unsigned long long)atomic_load(&last_ended), (unsigned long long)number_b);
    printf("  two plug-ins: each began once with the host's name, kept its number over three new rates, and ended once with it\n");
}
// Numbers too small to hear are zero inside the plug-in. The host's thread and
// the host's own functions go on in the host's way.
static void test_tiny_numbers(void) {
    Rig *r = rig_new(48000, 512);
    float in[513], l[513], rr[513];
    const float least = 1.1754943508222875e-38f; // the smallest at full precision
    const float enough = 1.5f * least, less = 0.75f * least;
    uint64_t before = plain_way(), ways[] = {before, before | ROUND, before | ROUND | TINY};
    for (int i = 0; i < 3; i++) {
        float low = 1, small = 1, up = 0;
        for (int k = 0; k < 513; k++) in[k] = 0;
        go(ways[i]);
        if (plain_gain) { // a quarter of a number that is just large enough; one that is too small; one that is large enough
            for (int k = 0; k < 512; k++) in[k] = enough;
            set(r, continuous[0], 0.125); rig_block(r, in, in, l, rr, 512, NULL, 0); low = l[511];
            for (int k = 0; k < 512; k++) in[k] = less;
            set(r, continuous[0], 0.5); rig_block(r, in, in, l, rr, 512, NULL, 0); small = l[511];
            for (int k = 0; k < 512; k++) in[k] = enough;
            set(r, continuous[0], 0.5); rig_block(r, in, in, l, rr, 512, NULL, 0); up = l[511];
        } else rig_block(r, in, in, l, rr, 512, NULL, 0);
        uint64_t asked = atomic_load(&heard), after = way();
        int32_t taken = rig_block(r, in, in, l, rr, 513, NULL, 0);
        uint64_t then = way();
        go(before);
        CHECK(!taken, "513 frames were taken");
        if (plain_gain) {
            CHECK(low == 0 && small == 0, "a number too small to hear gives %g and %g", (double)low, (double)small);
            CHECK(up == enough, "one that is large enough gives %g", (double)up);
        }
        CHECK(after == ways[i] && then == ways[i], "the host's thread counted with %llx, and now with %llx, after a refused block %llx",
              (unsigned long long)ways[i], (unsigned long long)after, (unsigned long long)then);
        CHECK(asked == ways[i], "the host's own function ran with %llx instead of %llx", (unsigned long long)asked, (unsigned long long)ways[i]);
    }
    rig_free(r);
}
static void test_reset(void) {
    // Sound, then reset, then silence in: an effect with memory must be silent at once.
    Rig *r = rig_new(48000, 512), *fresh = rig_new(48000, 512);
    float *input = noise(512), in_l[512], in_r[512], zero[512] = {0}, l[512], rr[512], fl[512], fr[512];
    split(input, 512, in_l, in_r);
    Any on = note_event(0, true, key_a, 0, 0.8);
    for (int i = 0; i < 8; i++) rig_block(r, in_l, in_r, l, rr, 512, i ? NULL : &on, i ? 0 : 1);
    r->p->reset(r->p);
    rig_block(r, zero, zero, l, rr, 512, NULL, 0);
    rig_block(fresh, zero, zero, fl, fr, 512, NULL, 0);
    CHECK(!memcmp(l, fl, sizeof l) && !memcmp(rr, fr, sizeof rr), "after reset the plug-in does not sound like a fresh one");
    if (!memcmp(l, fl, sizeof l)) printf("  after reset: the same 512 samples as a fresh plug-in\n");
    const Tail *tail = r->p->extension(r->p, "clap.tail");
    if (tail) printf("  it names a tail of %u frames at 48000 Hz\n", tail->get(r->p));
    free(input);
    rig_free(r); rig_free(fresh);
}
// Is what came out the input, late by `told`? Counts the samples that are not, from `from` on.
static uint32_t not_late(float *in[2], float *out[2], uint32_t told, uint32_t from, uint32_t to) {
    uint32_t wrong = 0;
    for (uint32_t i = from; i < to; i++) wrong += out[0][i] != in[0][i - told] || out[1][i] != in[1][i - told];
    return wrong;
}
// How late the sound is. Switched off that has one answer: the input, late by the number told.
static void test_latency(void) {
    const double rates[] = {44100, 48000, 96000};
    for (int k = 0; k < 3; k++) {
        Rig *r = rig_new(rates[k], 512);
        const Latency *latency = r ? r->p->extension(r->p, "clap.latency") : NULL;
        CHECK(latency, "it has no clap.latency");
        if (!latency) { rig_free(r); break; }
        uint32_t told = latency->get(r->p);
        CHECK(told <= rates[k], "%u samples are more than a second", told);
        printf("  %g Hz: %u samples late\n", rates[k], told);
        if (no_input || !bypass_id || told > rates[k]) { rig_free(r); continue; }
        // Always as long as the delay and a good piece more, however long it is.
        uint32_t frames = told + 16384;
        float *input = noise(frames), *in[2], *out[2];
        for (int c = 0; c < 2; c++) { in[c] = malloc(frames * sizeof(float)); out[c] = malloc(frames * sizeof(float)); }
        split(input, frames, in[0], in[1]);
        set(r, bypass_id, 1);
        // Blocks of odd sizes. The first frames may still be fading.
        const uint32_t sizes[] = {512, 1, 64, 333, 7, 256};
        for (uint32_t i = 0, at = 0; at < frames; i++) {
            uint32_t n = sizes[i % 6] < frames - at ? sizes[i % 6] : frames - at;
            rig_block(r, in[0] + at, in[1] + at, out[0] + at, out[1] + at, n, NULL, 0);
            at += n;
        }
        uint32_t wrong = not_late(in, out, told, told + 64, frames);
        CHECK(!wrong, "switched off, %u of the samples are not the input %u samples late", wrong, told);
        CHECK(get(r, bypass_id) == 1, "the host reads Bypass as %g", get(r, bypass_id));
        // A reset forgets what waits: silence in is silence out for longer than the delay.
        // So does a stop alone: some hosts begin again without a reset and without a new activate.
        float zero[512] = {0}, l[512], rr[512];
        for (int way = 0; way < 2; way++) {
            rig_block(r, in[0], in[1], out[0], out[1], 512, NULL, 0);
            if (way) { r->p->stop(r->p); CHECK(r->p->start(r->p), "it does not start again after a stop"); } else r->p->reset(r->p);
            int old = 0;
            for (uint32_t at = 0; at < told + 512; at += 512) {
                rig_block(r, zero, zero, l, rr, 512, NULL, 0);
                for (int i = 0; i < 512; i++) old += l[i] != 0 || rr[i] != 0;
            }
            CHECK(!old, "after a %s %d samples of old sound come out", way ? "stop alone" : "reset", old);
        }
        // Wrong changes of a knob and of Bypass, every third block. A host cannot make the plug-in
        // refuse a block with them: both are taken alike, and the sound stays the input, as late.
        const double values[] = {1e9, NAN, 2, INFINITY};
        const uint32_t places[] = {0, 64, 4000000000u};
        r->p->reset(r->p);
        uint32_t blocks = frames / 64;
        for (uint32_t i = 0; i < blocks; i++) {
            Any change = value_event(places[i / 3 % 3], i % 2 ? bypass_id : continuous[0], values[i / 3 % 4]);
            int32_t said = rig_block(r, in[0] + 64 * i, in[1] + 64 * i, out[0] + 64 * i, out[1] + 64 * i, 64, &change, i % 3 == 0);
            CHECK(said != 0, "a block with %g at %u for control %u is refused", change.v.value, change.h.time, change.v.id);
        }
        wrong = not_late(in, out, told, told, 64 * blocks);
        CHECK(!wrong, "after wrong changes %u of the samples are not the input %u samples late", wrong, told);
        CHECK(get(r, bypass_id) == 1, "after wrong changes the host reads Bypass as %g", get(r, bypass_id));
        CHECK(latency->get(r->p) == told, "the number changed while it was active");
        for (int c = 0; c < 2; c++) { free(in[c]); free(out[c]); }
        free(input);
        rig_free(r);
    }
}
// A second input, as hosts really send it. Only for the plug-in of tests/side, which gives back
// what it hears there and nothing else, and 7 and -7 while nothing is there.
enum { SIDE_MOST = 512 };
static int32_t beside(Rig *r, uint32_t frames, uint32_t ins, uint32_t channels, bool no_list, float *side[2], float *out[2]) {
    static float quiet[SIDE_MOST];
    float *in[2] = {quiet, quiet};
    Buffer ib[2] = {{in, NULL, 2, 0, 0}, {no_list ? NULL : side, NULL, channels, 0, 0}}, ob = {out, NULL, 2, 0, 0};
    List list = {NULL, 0};
    Events ev = {&list, list_size, list_get};
    Process pr = {0, frames, NULL, ib, &ob, ins, 1, &ev, &nowhere};
    return r->p->process(r->p, &pr);
}
static bool level(float *out[2], uint32_t n, float l, float r) {
    for (uint32_t i = 0; i < n; i++) if (out[0][i] != l || out[1][i] != r) return false;
    return true;
}
// A key is down, and its release comes in a block that has to be refused. The plug-in never hears of it, so it
// has to begin anew, or it would hold that key for ever. In both formats: from the next good block on it is a fresh one.
static void test_refused(void) {
    if (!instrument) { printf("  not run: a plug-in that hears no notes loses none\n"); return; }
    enum { MOST = 512, OVER = MOST + 1 };
    static float zero[OVER], a[2][OVER], b[2][OVER];
    float *in[2] = {zero, zero}, *one[2] = {a[0], a[1]}, *two[2] = {b[0], b[1]};
    Rig *r = rig_new(48000, MOST), *fresh = rig_new(48000, MOST);
    V3 *v = v3_open(vst3_path, 48000, MOST, 2), *new = v3_open(vst3_path, 48000, MOST, 2);
    CHECK(r && fresh && v && new, "it does not open");
    if (!r || !fresh || !v || !new) return;
    Any on = note_event(0, true, key_a, 0, 0.8), off = note_event(0, false, key_a, 0, 0);
    V3Note down = {0, 0.8f, key_a, 0}, up = {0, 0, key_a, 0};
    for (int i = 0; i < 4; i++) {
        CHECK(rig_block(r, zero, zero, a[0], a[1], MOST, i ? NULL : &on, i ? 0 : 1), "refused");
        CHECK(v3_process(v, in, two, MOST, NULL, 0, i ? NULL : &down, i ? 0 : 1), "the VST3 refuses a good block");
    }
    for (int i = 0; i < 3; i++) { // the first brings the release, more follow
        CHECK(!rig_block(r, zero, zero, a[0], a[1], OVER, i ? NULL : &off, i ? 0 : 1), "%d frames were taken", OVER);
        CHECK(!v3_process(v, in, two, OVER, NULL, 0, i ? NULL : &up, i ? 0 : 1), "the VST3 took %d frames", OVER);
    }
    for (int i = 0; i < 24; i++) { // a release that comes after all, and later a new note
        Any *e = i == 2 ? &off : i == 12 ? &on : NULL;
        V3Note *n = i == 2 ? &up : i == 12 ? &down : NULL;
        CHECK(rig_block(r, zero, zero, a[0], a[1], MOST, e, e ? 1 : 0) && rig_block(fresh, zero, zero, b[0], b[1], MOST, i == 12 ? e : NULL, i == 12 ? 1 : 0), "refused");
        CHECK(!memcmp(a, b, sizeof a), "after a refused block, in block %d, it does not sound like a fresh one", i);
        CHECK(v3_process(v, in, one, MOST, NULL, 0, n, n ? 1 : 0) && v3_process(new, in, two, MOST, NULL, 0, i == 12 ? n : NULL, i == 12 ? 1 : 0), "the VST3 refuses a good block");
        CHECK(!memcmp(a, b, sizeof a), "after a refused block, in block %d, the VST3 does not sound like a fresh one", i);
    }
    printf("  a release lost in a refused block: from the next one on it sounds like a fresh plug-in, in both formats\n");
    v3_close(v); v3_close(new);
    rig_free(r); rig_free(fresh);
}
static void test_side(void) {
    Rig *r = rig_new(48000, SIDE_MOST);
    const Ports *ports = r ? r->p->extension(r->p, "clap.audio-ports") : NULL;
    if (!ports || ports->count(r->p, true) != 2 || strcmp(plugin_id, "org.example.listener")) {
        printf("  not run: only the plug-in of tests/side gives back what it hears beside its input\n");
        rig_free(r);
        return;
    }
    PortInfo info;
    CHECK(ports->get(r->p, 1, true, &info) && !strcmp(info.name, "Sidechain") && info.id == 2 && !(info.flags & 1) &&
          info.channels == 2 && !strcmp(info.type, "stereo") && info.pair == UINT32_MAX, "the second input is not a stereo one called Sidechain");
    float *noisy = noise(SIDE_MOST), s[2][SIDE_MOST], o[2][SIDE_MOST], *side[2] = {s[0], s[1]}, *out[2] = {o[0], o[1]};
    split(noisy, SIDE_MOST, s[0], s[1]);
    const uint32_t sizes[] = {64, 1, 512, 17, 333};
    for (int k = 0; k < 5; k++) {
        uint32_t n = sizes[k];
        size_t bytes = n * sizeof(float);
        CHECK(beside(r, n, 2, 2, false, side, out) && !memcmp(o[0], s[0], bytes) && !memcmp(o[1], s[1], bytes), "it does not hear the second input");
        CHECK(beside(r, n, 1, 0, false, side, out) && level(out, n, 7, -7), "a host that sends one input only: something old is heard");
        CHECK(beside(r, n, 2, 0, false, side, out) && level(out, n, 7, -7), "no channels: something old is heard");
        CHECK(beside(r, n, 2, 2, true, side, out) && level(out, n, 7, -7), "no buffers: something old is heard");
        CHECK(beside(r, n, 2, 1, false, side, out) && !memcmp(o[0], s[0], bytes) && !memcmp(o[1], s[0], bytes), "one channel is not given on both sides");
    }
    s[0][3] = NAN; s[1][5] = INFINITY; s[0][7] = 1e9f;
    CHECK(beside(r, 64, 2, 2, false, side, out) && o[0][3] == 0 && o[1][5] == 0 && o[0][7] == 0 && o[0][4] == s[0][4], "what is no number, or no possible level, gets in");
    free(noisy);
    rig_free(r);
}
// The song as CLAP tells it. Beats and seconds are whole numbers there, 2 to the 31st for one.
typedef struct {
    Header h; uint32_t flags; int64_t beat, second; double tempo, faster; int64_t loop[4], bar; int32_t bar_number; uint16_t upper, lower;
} Transport;
_Static_assert(sizeof(Transport) == 104, "CLAP's transport");
#define BEATS(x) ((int64_t)((x) * 2147483648.0))
enum { TELL_TEMPO = 1, TELL_BEAT = 2, TELL_METER = 8, TELL_PLAYS = 16, TELL_ALL = 27 };
// What the plug-in of tests/song says about number `what`: the beat, the tempo, the bar, the meter, whether it plays.
static bool told_song(Rig *r, int what, const Transport *t, float *out[2]) {
    static float quiet[SIDE_MOST];
    float *in[2] = {quiet, quiet};
    Buffer ib = {in, NULL, 2, 0, 0}, ob = {out, NULL, 2, 0, 0};
    set(r, continuous[0], what / 4.0);
    List list = {NULL, 0};
    Events ev = {&list, list_size, list_get};
    Process pr = {0, SIDE_MOST, t, &ib, &ob, 1, 1, &ev, &nowhere};
    return r->p->process(r->p, &pr) != 0;
}
static void test_song(void) {
    if (strcmp(plugin_id, "org.example.songteller")) { printf("  not run: only the plug-in of tests/song says what it hears of the song\n"); return; }
    Rig *r = rig_new(48000, SIDE_MOST);
    CHECK(r != NULL, "it does not open");
    if (!r) return;
    float a[SIDE_MOST], b[SIDE_MOST], *out[2] = {a, b};
    const uint32_t n = SIDE_MOST;
    Transport t = {.h = {sizeof t, 0, 0, 9, 0}, .flags = TELL_ALL, .beat = BEATS(1.5), .tempo = 90, .bar = BEATS(-4), .upper = 7, .lower = 8};
    for (int k = 0; k < 3; k++) { // each block a jump, and another tempo
        t.beat = BEATS(1.5 + 3 * k); t.tempo = k == 1 ? 180 : 90;
        CHECK(told_song(r, 0, &t, out), "refused");
        uint32_t wrong = 0;
        for (uint32_t i = 0; i < n; i++) wrong += a[i] != (float)(1.5 + 3 * k + i * t.tempo / (60 * 48000.)) || b[i] != 1;
        CHECK(!wrong, "the beat is wrong at %u samples of block %d, it begins with %.9g", wrong, k, a[0]);
    }
    CHECK(told_song(r, 1, &t, out) && level(out, n, 90, 1), "the tempo is %g", a[0]);
    CHECK(told_song(r, 2, &t, out) && level(out, n, -4, 1), "the bar began at %g", a[0]);
    CHECK(told_song(r, 3, &t, out) && level(out, n, 708, 1), "the meter is %g", a[0]);
    CHECK(told_song(r, 4, &t, out) && level(out, n, 0, 1), "it does not play");
    t.beat = BEATS(2); t.flags = TELL_ALL & ~TELL_PLAYS;
    CHECK(told_song(r, 0, &t, out) && level(out, n, 2, 1), "a song that stands moves on");
    CHECK(told_song(r, 4, &t, out) && level(out, n, 0, 0), "a song that stands plays");
    t.flags = TELL_PLAYS | TELL_TEMPO;
    CHECK(told_song(r, 0, &t, out) && level(out, n, 0, 0), "a beat nobody told");
    CHECK(told_song(r, 3, &t, out) && level(out, n, 0, 0), "a meter nobody told");
    t.flags = TELL_PLAYS | TELL_BEAT;
    CHECK(told_song(r, 1, &t, out) && level(out, n, 0, 0), "a tempo nobody told: %g", a[0]);
    for (int what = 0; what < 5; what++) CHECK(told_song(r, what, NULL, out) && level(out, n, 0, 0), "no song, and number %d says %g", what, a[0]);
    const double bad[] = {0, -120, NAN, INFINITY, 1e9};
    t.flags = TELL_ALL;
    for (int k = 0; k < 5; k++) { t.tempo = bad[k]; CHECK(told_song(r, 1, &t, out) && level(out, n, 0, 0), "a tempo of %g is believed", bad[k]); }
    rig_free(r);
}
// The notes the plug-in of tests/notes sends, with an account of every key.
typedef struct { Note got[4096]; int n, on[128], begun, ended, wrong, asked; uint32_t last; bool refuse; } Sent;
static bool take_note(const OutEvents *o, const Header *h) {
    Sent *s = o->ctx;
    const Note *e = (const Note *)h;
    if (++s->asked > 5000) { printf("  FAIL the plug-in asks for ever\n"); exit(1); }
    if (s->refuse) return false;
    if (h->size != sizeof(Note) || h->space || h->type > 1 || e->channel != 0 || e->port != 0 || e->key < 0 || e->key > 127 || h->time < s->last || h->time >= SIDE_MOST) { s->wrong++; return false; }
    s->last = h->time;
    if (h->type == 0) { s->wrong += s->on[e->key]++ != 0; s->begun++; } else { s->wrong += s->on[e->key]-- != 1; s->ended++; }
    if (s->n < 4096) s->got[s->n++] = *e;
    return true;
}
static uint32_t too_long; // a frame more than promised, so that the plug-in has to refuse the block
static bool send_block(Rig *r, Sent *s, bool listed, Any *events, uint32_t count) {
    float a[SIDE_MOST], b[SIDE_MOST], *out[2] = {a, b};
    Buffer ob = {out, NULL, 2, 0, 0};
    List list = {events, count};
    Events ev = {&list, list_size, list_get};
    OutEvents to = {s, take_note};
    Process pr = {0, SIDE_MOST + too_long, NULL, NULL, &ob, 0, 1, &ev, listed ? &to : NULL};
    s->n = 0; s->last = 0; s->asked = 0;
    return r->p->process(r->p, &pr) != 0;
}
static bool was(const Sent *s, int i, bool on, uint32_t time, int key) { return i < s->n && s->got[i].h.type == !on && s->got[i].h.time == time && s->got[i].key == key; }
static int ringing(const Sent *s) { int n = 0; for (int k = 0; k < 128; k++) n += s->on[k]; return n; }
static bool stop_start(Rig *r) { rig_stop(r); r->active = r->p->activate(r->p, r->rate, 1, r->max) && r->p->start(r->p); return r->active; }
static void test_notes_out(void) {
    if (strcmp(plugin_id, "org.example.sender")) { printf("  not run: only the plug-in of tests/notes sends notes\n"); return; }
    Rig *r = rig_new(48000, SIDE_MOST);
    CHECK(r != NULL, "it does not open");
    if (!r) return;
    const NotePorts *ports = r->p->extension(r->p, "clap.note-ports");
    const Ports *sound = r->p->extension(r->p, "clap.audio-ports");
    NotePortInfo port;
    CHECK(ports && ports->count(r->p, true) == 1 && ports->count(r->p, false) == 1 && ports->get(r->p, 0, false, &port) && !ports->get(r->p, 1, false, &port), "no way in or out for notes");
    CHECK(sound && sound->count(r->p, true) == 0 && sound->count(r->p, false) == 1, "it has a sound input");
    static Sent s;
    memset(&s, 0, sizeof s);
    Any e[40];
    for (int k = 0; k < 50; k++) { // a thousand notes, an octave higher than they come
        for (int i = 0; i < 20; i++) e[i] = note_event((uint32_t)(i * 3 + k % 3), true, 20 + i, 0, (i + 1) / 20.0);
        CHECK(send_block(r, &s, true, e, 20) && s.n == 20, "20 notes in, %d out", s.n);
        for (int i = 0; i < s.n; i++) CHECK(was(&s, i, true, (uint32_t)(i * 3 + k % 3), 32 + i) && fabs(s.got[i].velocity - (i + 1) / 20.0) < 1e-6, "note %d is not where it was played", i);
        for (int i = 0; i < 20; i++) e[i] = note_event((uint32_t)(i * 3), false, 20 + i, 0, 0);
        CHECK(send_block(r, &s, true, e, 20) && s.n == 20, "20 ends in, %d out", s.n);
        for (int i = 0; i < s.n; i++) CHECK(was(&s, i, false, (uint32_t)(i * 3), 32 + i), "end %d is not where it was let go", i);
    }
    CHECK(s.begun == 1000 && s.ended == 1000 && !ringing(&s) && !s.wrong, "1000 notes: %d beginnings, %d ends, %d hang", s.begun, s.ended, ringing(&s));
    // From here on the sound function forgets every end.
    set(r, continuous[0], 0.25);
    CHECK(send_block(r, &s, true, NULL, 0), "refused");
    e[0] = note_event(5, true, 60, 0, 0.5); e[1] = note_event(6, true, 64, 0, 0.5);
    CHECK(send_block(r, &s, true, e, 2) && ringing(&s) == 2, "two notes begin, %d are on", ringing(&s));
    CHECK(stop_start(r), "it does not start again");
    e[0].h.time = 0;
    CHECK(send_block(r, &s, true, e, 1) && s.n == 3 && was(&s, 0, false, 0, 60) && was(&s, 1, false, 0, 64) && was(&s, 2, true, 0, 60), "the first block after a stop has %d events, not both ends and then the new note", s.n);
    r->p->reset(r->p);
    CHECK(send_block(r, &s, true, NULL, 0) && s.n == 1 && !ringing(&s), "a reset leaves %d on", ringing(&s));
    e[0].h.time = 5;
    CHECK(send_block(r, &s, true, e, 2) && ringing(&s) == 2, "two notes begin, %d are on", ringing(&s));
    r->p->stop(r->p); CHECK(r->p->start(r->p), "it does not start again after a stop");
    CHECK(send_block(r, &s, true, NULL, 0) && s.n == 2 && !ringing(&s), "a stop alone leaves %d on", ringing(&s));
    // Bypass at its sample. After it what comes in goes through.
    e[0] = note_event(0, true, 50, 0, 1); e[1] = value_event(30, bypass_id, 1); e[2] = note_event(30, true, 51, 0, 1); e[3] = note_event(40, false, 51, 0, 0);
    CHECK(send_block(r, &s, true, e, 4) && s.n == 4 && was(&s, 0, true, 0, 50) && was(&s, 1, false, 30, 50) && was(&s, 2, true, 30, 51) && was(&s, 3, false, 40, 51), "Bypass: %d events", s.n);
    e[0] = value_event(0, bypass_id, 0);
    CHECK(send_block(r, &s, true, e, 1) && !ringing(&s), "after Bypass %d are on", ringing(&s));
    // A host that has no room, and one without a list.
    e[0] = note_event(3, true, 40, 0, 1);
    CHECK(send_block(r, &s, true, e, 1) && ringing(&s) == 1, "refused");
    s.refuse = true; CHECK(stop_start(r) && send_block(r, &s, true, NULL, 0), "refused"); s.refuse = false;
    CHECK(send_block(r, &s, true, NULL, 0) && was(&s, 0, false, 0, 40), "an end the host did not take is not told again");
    CHECK(send_block(r, &s, true, e, 1) && send_block(r, &s, false, NULL, 0) && send_block(r, &s, true, NULL, 0) && was(&s, 0, false, 0, 40), "a block without a list leaves a note on");
    // A key that is on begins again, and the host has no room for its end: asked once, not for ever.
    CHECK(send_block(r, &s, true, e, 1) && ringing(&s) == 1, "refused");
    s.refuse = true; s.asked = 0; CHECK(send_block(r, &s, true, e, 1) && s.asked == 1, "a full host is asked %d times", s.asked); s.refuse = false;
    CHECK(send_block(r, &s, true, NULL, 0) && s.n == 1 && !ringing(&s), "after a full host %d are on", ringing(&s));
    // A list that breaks a rule: nothing of it is sent, what is on ends, and the block is refused.
    CHECK(send_block(r, &s, true, e, 1) && ringing(&s) == 1, "refused");
    set(r, continuous[0], 0.75);
    e[1] = note_event(5, true, 41, 0, 1);
    CHECK(!send_block(r, &s, true, e + 1, 1) && s.n == 1 && was(&s, 0, false, 0, 40), "a broken list: %d events, %d on", s.n, ringing(&s));
    // The end of a key comes in a refused block: what the plug-in holds is forgotten with it.
    set(r, continuous[0], 1);
    e[0] = note_event(0, true, 40, 0, 1); e[1] = note_event(0, false, 40, 0, 0);
    CHECK(send_block(r, &s, true, e, 1) && s.n == 2 && was(&s, 0, true, 8, 40), "it does not go on: %d events", s.n);
    too_long = 1; CHECK(!send_block(r, &s, true, e + 1, 1), "%d frames were taken", SIDE_MOST + 1); too_long = 0;
    for (int k = 0; k < 9; k++) CHECK(send_block(r, &s, true, k == 5 ? e + 1 : NULL, k == 5) && s.n == 0, "after a refused block it goes on with a key that nobody holds");
    // As many ends at one sample as there is room for, then two more: refused whole, never two as one.
    static Any many[258];
    set(r, continuous[0], 0);
    for (int i = 0; i < 258; i++) many[i] = note_event(9, false, i < 2 ? 40 : i % 128, i / 128, 0);
    CHECK(send_block(r, &s, true, e, 1) && ringing(&s) == 1 && send_block(r, &s, true, many + 2, 256), "256 ends at one sample are refused");
    CHECK(send_block(r, &s, true, NULL, 0) && !ringing(&s), "256 ends at one sample leave %d on", ringing(&s));
    CHECK(send_block(r, &s, true, e, 1) && ringing(&s) == 1 && !send_block(r, &s, true, many, 258), "258 ends at one sample are taken");
    CHECK(send_block(r, &s, true, NULL, 0) && !ringing(&s), "258 ends at one sample leave %d on", ringing(&s));
    // Far too many.
    set(r, continuous[0], 0.5);
    for (int k = 0; k < 4; k++) CHECK(send_block(r, &s, true, NULL, 0) && s.n > 0 && s.n < 4096, "a flood: %d events", s.n);
    set(r, continuous[0], 0);
    CHECK(send_block(r, &s, true, NULL, 0) && stop_start(r) && send_block(r, &s, true, NULL, 0) && !ringing(&s), "after a flood %d hang", ringing(&s));
    CHECK(!s.wrong, "%d notes begin twice, end without a beginning or are out of order", s.wrong);
    rig_free(r);
}
static void test_two_copies(void) {
    Rig *a = rig_new(48000, 512), *b = rig_new(48000, 512);
    uint32_t id = continuous[0];
    set(a, id, 0.1); set(b, id, 0.9);
    float *input = noise(512), in_l[512], in_r[512], al[512], ar[512], bl[512], br[512], vl[512], vr[512];
    split(input, 512, in_l, in_r);
    Any on = note_event(0, true, key_a, 0, 0.8);
    rig_block(a, in_l, in_r, al, ar, 512, &on, instrument);
    rig_block(b, in_l, in_r, bl, br, 512, &on, instrument);
    CHECK(get(a, id) == 0.1 && get(b, id) == 0.9, "each copy keeps its own value: %g and %g", get(a, id), get(b, id));
    for (int which = 0; which < 2; which++) {
        V3 *v = v3_open(vst3_path, 48000, 512, 2);
        V3Point p = {id, 0, which ? 0.9 : 0.1};
        V3Note note = {0, 0.8f, key_a, 0};
        float *in[2] = {in_l, in_r}, *out[2] = {vl, vr};
        v3_process(v, in, out, 512, &p, 1, &note, instrument);
        CHECK(!memcmp(which ? bl : al, vl, sizeof vl) && !memcmp(which ? br : ar, vr, sizeof vr), "copy %d does not sound like a VST3 alone with its setting", which + 1);
        v3_close(v);
    }
    static uint8_t song[SONG];
    int n = save(a, song, SONG);
    CHECK(load(b, song, n) && get(b, id) == 0.1, "the first copy's song into the second");
    set(a, id, 0.55);
    CHECK(get(b, id) == 0.1, "a change on the first moved the second");
    rig_free(a);
    CHECK(rig_block(b, in_l, in_r, bl, br, 64, NULL, 0) && get(b, id) == 0.1, "the second copy after the first closed");
    rig_free(b);
    free(input);
    printf("  two copies: each equals a VST3 alone with its settings\n");
}
// The main thread reads values, saves and loads while the audio thread plays.
typedef struct { Rig *r; atomic_int stop; atomic_long blocks; int bad; } Race;
static void *race_audio(void *context) {
    Race *x = context;
    float in[64], l[64], rr[64];
    for (int i = 0; i < 64; i++) in[i] = 0.5f;
    for (long i = 0; !x->stop; i++) {
        Any a[2] = {value_event((uint32_t)(i % 64), continuous[0], (i % 101) / 100.0), note_event(0, i % 2 == 0, key_a, 0, 0.7)};
        if (!rig_block(x->r, in, in, l, rr, 64, a, instrument ? 2 : 1)) x->bad++;
        for (int k = 0; k < 64; k++) if (!isfinite(l[k]) || fabsf(l[k]) > 1000) x->bad++;
        x->blocks++;
    }
    return NULL;
}
static void test_threads(void) {
    Race race = {.r = rig_new(48000, 64)};
    static uint8_t song[SONG], other[SONG];
    int n = save(race.r, song, SONG);
    Thread audio = {race_audio, &race, 0};
    thread_start(&audio);
    int odd = 0;
    for (int i = 0; i < 3000 || race.blocks < 200; i++) {
        double v = get(race.r, continuous[0]);
        if (!(v >= 0 && v <= 1)) odd++;
        if (save(race.r, other, SONG) != n) odd++;
        if (i % 3 == 0 && !load(race.r, song, n)) odd++;
        char text[32];
        race.r->params->to_text(race.r->p, continuous[0], 0.5, text, sizeof text);
    }
    race.stop = 1;
    thread_join(&audio);
    CHECK(!odd && !race.bad, "%d odd answers on the main thread, %d bad blocks", odd, race.bad);
    printf("  two threads on one plug-in: %ld blocks played beside 3000 rounds of reading, saving and loading\n", (long)race.blocks);
    rig_free(race.r);
}
// A note with the host's number on it: type 0 begins, 1 releases, 2 chokes.
static Any numbered(uint32_t time, int type, int key, int channel, int32_t id) {
    Any a = {.n = {{sizeof(Note), time, 0, (uint16_t)type, 0}, id, 0, (int16_t)channel, (int16_t)key, type == 0 ? 100 / 127.0 : 0}};
    return a;
}
static Any midi_bytes(uint32_t time, int status, int one, int two) {
    Any a = {.m = {{sizeof(Midi), time, 0, 10, 0}, 0, {(uint8_t)status, (uint8_t)one, (uint8_t)two}}};
    return a;
}
// Blocks of 512: the events of the first `given` blocks, then silence from the host. The sound of the
// first four blocks, and how loud the block four seconds later is.
enum { STORY = 4 * 512 };
typedef struct { float sound[STORY]; double late; bool ok; } Told;
static Told tell(Any *blocks[], const uint32_t counts[], int given) {
    Told t = {.ok = true};
    Rig *r = rig_new(48000, 512);
    float zero[512] = {0}, l[512], rt[512];
    for (int b = 0; b < 400; b++) {
        if (!rig_block(r, zero, zero, l, rt, 512, b < given ? blocks[b] : NULL, b < given ? counts[b] : 0)) t.ok = false;
        if (b < 4) memcpy(t.sound + 512 * b, l, sizeof l);
    }
    for (int i = 0; i < 512; i++) t.late += fabs(l[i]);
    rig_free(r);
    return t;
}
static Told tell_one(Any *events, uint32_t count) { Any *b[1] = {events}; return tell(b, &count, 1); }
// What the VST3 plays in four blocks of 512 for a key pressed at frame 5, and released at frame 200 or held.
static void vst3_story(bool released, float *sound) {
    V3 *v = v3_open(vst3_path, 48000, 512, 2);
    float zero[512] = {0}, rr[512];
    V3Note notes[2] = {{5, 100 / 127.0f, key_a, 0}, {200, 0, key_a, 0}};
    for (int b = 0; v && b < 4; b++) {
        float *in[2] = {zero, zero}, *out[2] = {sound + 512 * b, rr};
        v3_process(v, in, out, 512, NULL, 0, notes, b ? 0 : released ? 2 : 1);
    }
    if (v) v3_close(v);
}
// Whether this instrument answers a release at all. A drum may not, and may ring for seconds:
// so no check asks for silence after a release. Each compares with a note released in the plain
// way, and that one with the VST3.
static bool answers_release(void) {
    static float let_go[STORY], kept[STORY];
    vst3_story(true, let_go);
    vst3_story(false, kept);
    return memcmp(let_go, kept, sizeof kept) != 0;
}
static void test_notes(void) {
    if (!instrument) { printf("  not run: no notes are answered with sound here\n"); return; }
    Any plain[2] = {note_event(5, true, key_a, 0, 100 / 127.0), note_event(200, false, key_a, 0, 0)};
    Told ended = tell_one(plain, 2), goes_on = tell_one(plain, 1);
    double energy = 0;
    for (int i = 0; i < 512; i++) energy += fabs(goes_on.sound[i]);
    CHECK(energy > 0.01, "a note makes no sound");
    // A released note and a held one, each as the VST3 plays it.
    static float want[STORY];
    vst3_story(true, want);
    CHECK(ended.ok && !memcmp(ended.sound, want, sizeof want), "a note released at frame 200 does not sound like the VST3's");
    vst3_story(false, want);
    CHECK(goes_on.ok && !memcmp(goes_on.sound, want, sizeof want), "a held note does not sound like the VST3's");
    // The same notes as MIDI bytes play the same sound as CLAP's own note events.
    Any bytes[2] = {midi_bytes(5, 0x90, key_a, 100), midi_bytes(200, 0x80, key_a, 0)};
    Told midi = tell_one(bytes, 2);
    CHECK(midi.ok && !memcmp(midi.sound, ended.sound, sizeof midi.sound) && midi.late == ended.late, "MIDI bytes and CLAP notes sound different");
    // A release for every key (-1) is a release of this key. A note on every key, or on key 300, is no note.
    Any all[2] = {plain[0], note_event(200, false, -1, -1, 0)};
    Told every = tell_one(all, 2);
    CHECK(every.ok && !memcmp(every.sound, ended.sound, sizeof every.sound) && every.late == ended.late, "a release for every key is not the release of the key that sounds");
    Any none[2] = {note_event(0, true, -1, 0, 0.8), note_event(0, true, 300, 0, 0.8)};
    Told nothing = tell_one(none, 2);
    double heard = 0;
    for (int i = 0; i < STORY; i++) heard += fabs(nothing.sound[i]);
    CHECK(nothing.ok, "a note without a key, or on key 300, was refused");
    CHECK(heard < 1e-3, "a note without a key sounds: %g", heard);
    printf("  key %d: MIDI bytes sound like CLAP notes; a release, for its key and for every key, sounds like the VST3's\n", key_a);
    if (!answers_release()) printf("  this instrument does not answer a release, so the checks of releases say little here\n");
}
static void test_note_numbers(void) {
    if (!instrument) return; // the check "notes" has said so
    // The reference has no numbers: that is the path compared with the VST3 above.
    Any plain[2] = {note_event(5, true, key_a, 0, 100 / 127.0), note_event(200, false, key_a, 0, 0)};
    Told ended = tell_one(plain, 2), goes_on = tell_one(plain, 1);
    // The host numbers the note 7 and lets it go in each way that events.h allows.
    struct { const char *what; Any off; } ends[] = {
        {"its key, the number left open", numbered(200, 1, key_a, 0, -1)},
        {"its number alone", numbered(200, 1, -1, -1, 7)},
        {"its number and its key", numbered(200, 1, key_a, 0, 7)},
        {"every key", numbered(200, 1, -1, -1, -1)},
        {"its key on every channel", numbered(200, 1, key_a, -1, -1)},
        {"a choke for every key", numbered(200, 2, -1, -1, -1)},
        {"a choke with its number", numbered(200, 2, -1, -1, 7)},
        {"the MIDI bytes of its key", midi_bytes(200, 0x80, key_a, 0)},
    };
    int same = 0;
    for (size_t i = 0; i < sizeof ends / sizeof ends[0]; i++) {
        Any e[2] = {numbered(5, 0, key_a, 0, 7), ends[i].off};
        Told t = tell_one(e, 2);
        bool equal = t.ok && !memcmp(t.sound, ended.sound, sizeof t.sound) && t.late == ended.late;
        CHECK(equal, "note number 7, released by %s: not the sound of a plain release; four seconds later %g, held %g", ends[i].what, t.late, goes_on.late);
        same += equal;
    }
    // MIDI's "all notes off" (123) and "all sound off" (120) on the note's channel end it as well.
    for (int cc = 120; cc <= 123; cc += 3) {
        Any e[2] = {numbered(5, 0, key_a, 0, 7), midi_bytes(200, 0xB0, cc, 0)};
        Told t = tell_one(e, 2);
        CHECK(t.ok && !memcmp(t.sound, ended.sound, sizeof t.sound), "MIDI controller %d does not end the note: four seconds later %g", cc, t.late);
    }
    // A release that names another note leaves this one alone.
    struct { const char *what; Any off; } others[] = {
        {"another number", numbered(200, 1, -1, -1, 8)},
        {"its key on another channel", numbered(200, 1, key_a, 1, -1)},
        {"another key with its number", numbered(200, 1, (key_a + 1) % 128, 0, 7)},
        {"all notes off on another channel", midi_bytes(200, 0xB1, 123, 0)},
    };
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        Any e[2] = {numbered(5, 0, key_a, 0, 7), others[i].off};
        Told t = tell_one(e, 2);
        CHECK(t.ok && !memcmp(t.sound, goes_on.sound, sizeof t.sound) && t.late == goes_on.late, "a release for %s ended note 7 on key %d of channel 0", others[i].what, key_a);
    }
    // A release in a block without sound is not lost: it counts at the start of the next block.
    {
        Rig *r = rig_new(48000, 512), *q = rig_new(48000, 512);
        float zero[512] = {0}, l[512], rt[512], ql[512], qr[512];
        Any on = numbered(5, 0, key_a, 0, 7), off = numbered(0, 1, key_a, 0, -1), plain_on = note_event(5, true, key_a, 0, 100 / 127.0), plain_off = note_event(0, false, key_a, 0, 0);
        rig_block(r, zero, zero, l, rt, 512, &on, 1);
        CHECK(rig_block(r, zero, zero, l, rt, 0, &off, 1), "a block without sound was refused");
        rig_block(r, zero, zero, l, rt, 512, NULL, 0);
        rig_block(q, zero, zero, ql, qr, 512, &plain_on, 1);
        rig_block(q, zero, zero, ql, qr, 512, &plain_off, 1);
        CHECK(!memcmp(l, ql, sizeof l), "a release in a block without sound was lost");
        rig_free(r); rig_free(q);
    }
    // More notes than the edge remembers (256), every one numbered, then one "every key".
    {
        // Beside it the same notes, each released by its own key and number. The numbers stay:
        // an instrument may hold two notes on one key apart by them.
        static Any many[601], each[1200];
        for (int i = 0; i < 600; i++) {
            int key = i % 3 == 0 ? key_a : i % 3 == 1 ? key_b : 20 + i % 90, channel = i % 16;
            many[i] = numbered((uint32_t)(i / 2), 0, key, channel, 1000 + i);
            each[i] = many[i];
            each[600 + i] = numbered(400, 1, key, channel, 1000 + i);
        }
        many[600] = numbered(400, 1, -1, -1, -1);
        Told t = tell_one(many, 601), want = tell_one(each, 1200);
        CHECK(t.ok && want.ok && !memcmp(t.sound, want.sound, sizeof t.sound) && t.late == want.late,
              "600 numbered notes and one release for every key: not the sound of the same notes, each released by its key and number; four seconds later %g against %g", t.late, want.late);
    }
    printf("  a numbered note ends by its key, by its number, by every key, by a choke and by MIDI: %d ways, each the very samples of a plain release\n", same + 2);
    printf("  a release for another number, key or channel leaves it as a held note\n");
}
static void test_note_room(void) {
    if (!instrument) return; // the check "notes" has said so
    // Two releases for every key, then a new note, all in one block. Then that note is let go by its number alone.
    Any r1[1] = {note_event(0, true, key_a, 0, 100 / 127.0)};
    Any r2[2] = {note_event(10, false, key_a, 0, 0), note_event(20, true, key_b, 0, 100 / 127.0)};
    Any r3[1] = {note_event(0, false, key_b, 0, 0)};
    Any *reference[3] = {r1, r2, r3};
    uint32_t reference_n[3] = {1, 2, 1};
    Any b1[1] = {numbered(0, 0, key_a, 0, 3)};
    Any b2[3] = {numbered(10, 1, -1, -1, -1), numbered(10, 1, -1, -1, -1), numbered(20, 0, key_b, 0, 9)};
    Any b3[1] = {numbered(0, 1, -1, -1, 9)};
    Any *blocks[3] = {b1, b2, b3};
    uint32_t blocks_n[3] = {1, 3, 1};
    Told want = tell(reference, reference_n, 3), got = tell(blocks, blocks_n, 3);
    double second = 0;
    for (int i = 512 + 20; i < 1024; i++) second += fabs(want.sound[i]);
    CHECK(second > 0.01, "the second note makes no sound");
    CHECK(got.ok && !memcmp(got.sound, want.sound, sizeof got.sound) && got.late == want.late,
          "two releases for every key and a new note in one block: not the sound of one release and the note; four seconds later %g", got.late);
    // A hundred of them in one block leave room for the note as well.
    static Any flood[101];
    for (int i = 0; i < 100; i++) flood[i] = numbered(10, 1, -1, -1, -1);
    flood[100] = numbered(20, 0, key_b, 0, 9);
    Any *more[3] = {b1, flood, b3};
    uint32_t more_n[3] = {1, 101, 1};
    Told wet = tell(more, more_n, 3);
    CHECK(wet.ok && !memcmp(wet.sound, want.sound, sizeof wet.sound), "a hundred releases for every key in one block swallowed the note after them");
    if (!failures) printf("  releases for every key take no room from the notes after them: 2 and 100 in one block, then a note, every sample as with one release\n");
}
// Under a held key the host has to keep calling: only with no key held may the tail decide.
static void test_tail(void) {
    Rig *r = rig_new(48000, 512);
    const Tail *tail = r->p->extension(r->p, "clap.tail");
    float zero[512] = {0}, l[512], rt[512];
    if (!instrument || !tail) {
        if (instrument) printf("  not run: what an instrument with a tail answers under a held key; this one names no tail\n");
        if (tail) CHECK(rig_block(r, zero, zero, l, rt, 512, NULL, 0) == 3, "an effect with a tail does not answer 3 (go on until the tail has run out)");
        rig_free(r);
        return;
    }
    Any on = numbered(0, 0, key_a, 0, 7), off = numbered(0, 1, -1, -1, 7);
    CHECK(rig_block(r, zero, zero, l, rt, 512, NULL, 0) == 3, "with no key held the answer is not 3 (the tail decides)");
    CHECK(rig_block(r, zero, zero, l, rt, 512, &on, 1) == 1, "the block that begins a note does not answer 1 (go on)");
    CHECK(rig_block(r, zero, zero, l, rt, 512, NULL, 0) == 1, "under a held key the answer is not 1: a host may stop calling");
    CHECK(rig_block(r, zero, zero, l, rt, 512, &off, 1) == 3, "after the release the answer is not 3");
    printf("  an instrument with a tail of %u frames: 1 (go on) under a held key, 3 (the tail decides) with none\n", tail->get(r->p));
    rig_free(r);
}
// ---- A plug-in's own data beside its controls (tests/doc/tape: its first switch is Record) ----
static double quiet_run(Rig *r, float *left, long frames) {
    float zl[256] = {0}, zr[256] = {0}, rr[256];
    double energy = 0;
    for (long at = 0; at < frames; at += 256) {
        rig_block(r, zl, zr, left + at, rr, 256, NULL, 0);
        for (int i = 0; i < 256; i++) energy += fabs(left[at + i]);
    }
    return energy;
}
typedef struct { Rig *r; atomic_int stop; atomic_long blocks; uint32_t record; } Taping;
static void *keep_taping(void *context) {
    Taping *t = context;
    float in[256], l[256], rr[256];
    for (int i = 0; i < 256; i++) in[i] = 0.25f;
    for (int i = 0; !atomic_load(&t->stop); i++) {
        Any e = value_event(0, t->record, (i / 7) % 2);
        rig_block(t->r, in, in, l, rr, 256, &e, i % 7 == 0 ? 1 : 0);
        atomic_fetch_add(&t->blocks, 1);
    }
    return NULL;
}
// For the last part of the check below: a song whose tape holds `level` after
// its first sample (which is the first of the tape before) and whose first knob
// stands at `gain` of its way.
static int tape_song(Rig *r, uint32_t record, double gain, float level, uint8_t *out) {
    float in[64], l[64], rr[64];
    for (int i = 0; i < 64; i++) in[i] = level;
    Any on = value_event(0, record, 1), off[2] = {value_event(0, record, 0), value_event(0, continuous[0], gain)};
    rig_block(r, in, in, l, rr, 64, &on, 1);
    for (int i = 0; i < 3; i++) rig_block(r, in, in, l, rr, 64, NULL, 0);
    rig_block(r, in, in, l, rr, 64, off, 2);
    return save(r, out, SONG);
}
static bool is(float x, float y) { return fabsf(x - y) < 1e-6f; }
static long first_other(const uint8_t *a, const uint8_t *b, long n) {
    for (long i = 0; i < n; i++) if (a[i] != b[i]) return i;
    return -1;
}
static double seconds(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}
// With 0.25 coming in, the first song gives 0.5 (knob at nothing, tape of 0.5)
// and the second 0 (knob fully open, tape of -0.25); the first sample of a tape
// gives 0 or 0.25. The controls of one with the tape of the other give 0.75 or -0.25.
typedef struct { Rig *r; atomic_int stop; atomic_long blocks; long mixed, other; } Whole;
static void *whole_blocks(void *context) {
    Whole *t = context;
    float in[64], l[64], rr[64];
    for (int i = 0; i < 64; i++) in[i] = 0.25f;
    while (!atomic_load(&t->stop)) {
        if (!rig_block(t->r, in, in, l, rr, 64, NULL, 0)) { t->other++; continue; }
        int mixed = 0, other = 0;
        for (int i = 0; i < 64; i++) {
            if (is(l[i], 0.75f) || is(l[i], -0.25f)) mixed = 1;
            else if (!is(l[i], 0) && !is(l[i], 0.25f) && !is(l[i], 0.5f)) other = 1;
        }
        t->mixed += mixed;
        t->other += other;
        atomic_fetch_add(&t->blocks, 1);
    }
    return NULL;
}
static void test_saved_data(void) {
    if (!has_data) { printf("  not run: this plug-in has no data of its own\n"); return; }
    if (!asked_for_tape) { printf("  not run: making a recording and loading it back. That check knows only the tape recorder of tests/doc. The saved bytes compared above hold this plug-in's data too\n"); return; }
    long long alive_before = atomic_load(&living);
    uint32_t record = 0; // the tape's first switch; its second is Bypass
    for (int i = id_count - 1; i >= 0; i--) if (switches[i] && ids[i] != bypass_id) record = ids[i];
    int packet = 28 + 12 * id_count;
    uint8_t *a = malloc(SONG), *b = malloc(SONG), *c = malloc(SONG + 1);
    // 1. A take made in both formats: the same sound, and the same bytes in the song.
    long frames = 6000;
    float *input = noise(frames), *cl = calloc((size_t)frames, 4), *cr = calloc((size_t)frames, 4), *vl = calloc((size_t)frames, 4), *vr = calloc((size_t)frames, 4);
    Edit edits[] = {{300, record, 1}, {2300, record, 0}};
    Score s = {.edits = edits, .edit_count = 2, .frames = frames, .blocks = mixed_blocks, .block_count = 9};
    double held[32];
    defaults(held);
    Rig *r = rig_new(48000, 512);
    V3 *v = v3_open(vst3_path, 48000, 512, 2);
    CHECK(r && v, "could not open both formats");
    if (!r || !v) return;
    CHECK(play_clap(r, &s, input, false, cl, cr) && play_vst3(v, &s, input, held, vl, vr), "a block was refused");
    long d = first_difference(cl, vl, frames);
    CHECK(d < 0, "while taping, left differs from the VST3 at frame %ld", d);
    CHECK(atomic_load(&living) > alive_before, "this test does not see the tape recorder's count of what is alive");
    int na = save(r, a, SONG), nb = song_of(v, b);
    CHECK(na == nb && na > 0 && !memcmp(a, b, (size_t)na), "after a take the CLAP plug-in saves %d bytes and the VST3 %d, or other ones", na, nb);
    CHECK(na >= packet + 24 + 8 * 2000, "the take of 2000 samples is not in the %d saved bytes", na);
    if (na != nb || na < packet + 24) { // nothing below can be judged without the song
        rig_free(r); v3_close(v);
        free(a); free(b); free(c); free(input); free(cl); free(cr); free(vl); free(vr);
        return;
    }
    Bytes slow = {c, 0, 0, SONG, 1000, -1};
    Stream ws = {&slow, stream_write};
    CHECK(r->state->save(r->p, &ws) && slow.size == na && !memcmp(a, c, (size_t)na), "saved in pieces of a thousand bytes, the song is another");
    printf("  a take in both formats: every sample equal, and %d saved bytes identical\n", na);
    // 2. The VST3's song in a fresh plug-in, read in pieces: the tape plays, as in a fresh VST3.
    float heard[1024], wanted_l[1024], wanted_r[1024], zero[1024] = {0};
    Rig *f = rig_new(48000, 512);
    V3 *w = v3_open(vst3_path, 48000, 512, 2);
    Bytes from = {b, nb, 0, nb, 777, -1};
    Stream rs = {&from, stream_read};
    CHECK(f && w && f->state->load(f->p, &rs), "the CLAP plug-in refused the VST3's song");
    CHECK(v3_load(w, a, na), "the VST3 refused the CLAP plug-in's song");
    double energy = quiet_run(f, heard, 1024);
    for (long at = 0; at < 1024; at += 256) {
        float *in[2] = {zero, zero}, *out[2] = {wanted_l + at, wanted_r + at};
        v3_process(w, in, out, 256, NULL, 0, NULL, 0);
    }
    CHECK(energy > 1, "the loaded tape does not play: the sound never got it");
    d = first_difference(heard, wanted_l, 1024);
    CHECK(d < 0, "the loaded tape differs from the VST3's at frame %ld", d);
    CHECK(save(f, c, SONG) == nb && !memcmp(c, b, (size_t)nb), "saved again after playing, the song changed");
    CHECK(song_of(w, c) == na && !memcmp(c, a, (size_t)na), "the VST3 saves the CLAP plug-in's song with other bytes");
    // 3. Loaded into a plug-in that does not run, and saved at once: nothing waits
    //    for a sound. Then it starts and the sound gets the tape; and again at another rate.
    float again[1024];
    Rig *g = rig_make(48000, 512, false);
    CHECK(g && load(g, b, nb), "a plug-in that does not run refused the song");
    CHECK(save(g, c, SONG) == nb && !memcmp(c, b, (size_t)nb), "saved right after loading, the song is not the one loaded");
    CHECK(g->p->activate(g->p, 48000, 1, 512) && g->p->start(g->p), "could not start the plug-in");
    g->active = true;
    CHECK(quiet_run(g, again, 1024) > 1 && first_difference(again, heard, 1024) < 0, "loaded while it did not run, then started: the tape is gone or another");
    rig_stop(g);
    CHECK(save(g, c, SONG) == nb && !memcmp(c, b, (size_t)nb), "saved after a stop, the song changed");
    CHECK(g->p->activate(g->p, 44100, 1, 512) && g->p->start(g->p), "could not start the plug-in again");
    g->active = true;
    CHECK(quiet_run(g, again, 1024) > 1 && first_difference(again, heard, 1024) < 0, "after a stop and a start the tape is gone or another");
    // 4. Whatever does not fit is refused whole: the song stays as it was.
    struct { const char *what; long at; int change; long size; } bad[] = {
        {"the last byte is missing", -1, 0, nb - 1}, {"it ends inside the data", -1, 0, packet + 24 + 100},
        {"another tag", packet, 1, nb}, {"another version of the frame", packet + 4, 1, nb},
        {"a longer length than there is", packet + 8, 8, nb}, {"one byte of the data changed", packet + 16 + 8 + 8 * 500, 1, nb},
        {"the check sum changed", nb - 3, 1, nb}, {"one byte more", -1, 0, nb + 1}, {"a frame of ten bytes", -1, 0, packet + 10}};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        memcpy(c, b, (size_t)nb);
        c[nb] = 0;
        if (bad[i].at >= 0) c[bad[i].at] = (uint8_t)(c[bad[i].at] + bad[i].change);
        CHECK(!load(g, c, (int)bad[i].size), "a damaged song was taken: %s", bad[i].what);
        int now = save(g, c, SONG);
        CHECK(now == nb && !memcmp(c, b, (size_t)nb), "a refused song changed the plug-in: %s (it saves %d bytes now, the first other one at %ld)", bad[i].what, now, first_other(c, b, nb));
    }
    printf("  9 damaged songs refused, the plug-in's own song untouched each time\n");
    // 5. A song from before there was data: taken, and it empties the tape.
    CHECK(load(g, b, packet), "a song with the controls only was refused");
    CHECK(save(g, c, SONG) == packet + 24, "right after a song without data the plug-in saves %d bytes, not the empty frame", save(g, c, SONG));
    CHECK(quiet_run(g, again, 1024) == 0, "a song without data left the old tape playing");
    CHECK(save(g, c, SONG) == packet + 24, "after a song without data the plug-in saves %d bytes, not the empty frame", save(g, c, SONG));
    // 6. Songs loaded and saved while the sound runs and tapes.
    Taping t = {.r = r, .record = record};
    Thread taping = {keep_taping, &t, 0};
    thread_start(&taping);
    int refused = 0, unsaved = 0;
    for (int i = 0; i < 300 || (atomic_load(&t.blocks) < 3000 && i < 10000000); i++) {
        if (i % 3 == 0) refused += !load(r, b, i % 2 ? nb : packet);
        unsaved += save(r, c, SONG) < packet + 24;
    }
    atomic_store(&t.stop, 1);
    thread_join(&taping);
    CHECK(!refused && !unsaved, "beside a running sound %d loads were refused and %d saves failed", refused, unsaved);
    // 7. Two songs loaded in turn without a pause, beside the blocks: every block
    //    has the controls and the tape of one song, never one of each.
    Rig *h = rig_new(48000, 512);
    uint8_t *first = malloc(SONG), *second = malloc(SONG);
    int n1 = tape_song(h, record, 0.0, 0.5f, first), n2 = tape_song(h, record, 1.0, -0.25f, second);
    CHECK(n1 > packet + 24 && n2 > packet + 24, "could not make the two songs");
    if (n1 > 0 && n2 > 0) {
        float in[64], l[64], rr[64];
        for (int i = 0; i < 64; i++) in[i] = 0.25f;
        CHECK(load(h, first, n1) && rig_block(h, in, in, l, rr, 64, NULL, 0) && is(l[0], 0) && is(l[40], 0.5f), "this test no longer knows the first song: %g, %g", l[0], l[40]);
        CHECK(load(h, second, n2) && rig_block(h, in, in, l, rr, 64, NULL, 0) && is(l[0], 0.25f) && is(l[40], 0), "this test no longer knows the second song: %g, %g", l[0], l[40]);
        Whole whole = {.r = h};
        Thread blocks = {whole_blocks, &whole, 0};
        long loads = 0;
        refused = 0;
        thread_start(&blocks);
        // Two seconds, and on a slow or busy machine longer: until there is enough of both to say anything.
        double begun = seconds();
        for (double spent = 0; spent < 2 || ((loads < 1000 || atomic_load(&whole.blocks) < 1000) && spent < 120); loads++) {
            refused += !load(h, loads % 2 ? second : first, loads % 2 ? n2 : n1);
            spent = seconds() - begun;
        }
        atomic_store(&whole.stop, 1);
        thread_join(&blocks);
        long done = atomic_load(&whole.blocks);
        CHECK(!refused && loads >= 1000 && done >= 1000, "%ld loads beside %ld blocks in two minutes, %d refused: too few to say anything", loads, done, refused);
        CHECK(!whole.mixed, "%ld of %ld blocks had the controls of one song and the tape of another", whole.mixed, done);
        CHECK(!whole.other, "%ld of %ld blocks gave a sound that neither song gives, or none", whole.other, done);
        if (!whole.mixed && !whole.other) printf("  %ld loads beside %ld blocks: each block had the controls and the tape of one song\n", loads, done);
    }
    free(first); free(second);
    rig_free(h);
    rig_free(r); rig_free(f); rig_free(g);
    v3_close(v); v3_close(w);
    CHECK(atomic_load(&living) == alive_before, "%lld pieces of the plug-in's data are still alive after everything closed", atomic_load(&living) - alive_before);
    free(a); free(b); free(c); free(input); free(cl); free(cr); free(vl); free(vr);
}
// A long walk of random steps on one plug-in: songs loaded in pieces of any
// size, broken streams and single wrong bits, stops, starts at three rates,
// takes, blocks, and the plug-in thrown away while it runs. After every step
// the saved song has to be the expected one. It came from a reader's own test.
enum { WALK_SONGS = 6 };
// ---- The host hears that the song changed ----
// A take, with nothing else touched, has to mark the project: else a host closes
// it without a question and the take is gone. The audio runs on a thread of its
// own here, as in a host, and the host marks only on its main thread.
typedef struct { Rig *r; uint32_t record; int open; atomic_int stop, taken; } Take;
static void *one_take(void *context) {
    Take *t = context;
    float in[64], l[64], rr[64];
    for (int i = 0; i < 64; i++) in[i] = 0.25f;
    Any on = value_event(0, t->record, 1), off = value_event(0, t->record, 0);
    rig_block(t->r, in, in, l, rr, 64, &on, 1);
    for (int i = 0; i < 3; i++) rig_block(t->r, in, in, l, rr, 64, NULL, 0);
    if (!t->open) rig_block(t->r, in, in, l, rr, 64, &off, 1);
    atomic_store(&t->taken, 1);
    while (!atomic_load(&t->stop)) rig_block(t->r, in, in, l, rr, 64, NULL, 0);
    return NULL;
}
// One take on an audio thread; `open` leaves it running. Back when the thread
// has made it and, if `wait`, the plug-in has asked for its turn or two seconds are over.
static void take(Rig *r, uint32_t record, int open, bool wait) {
    Take t = {.r = r, .record = record, .open = open};
    int asked = atomic_load(&turns_asked);
    Thread th = {.run = one_take, .context = &t};
    thread_start(&th);
    double until = seconds() + 2;
    while (!atomic_load(&t.taken) || (wait && atomic_load(&turns_asked) == asked && seconds() < until)) { }
    atomic_store(&t.stop, 1);
    thread_join(&th);
}
static void test_told(void) {
    if (!has_data) { printf("  not run: this plug-in has no data of its own\n"); return; }
    if (!asked_for_tape) { printf("  not run: a take that marks the project. That check knows only the tape recorder of tests/doc\n"); return; }
    uint32_t record = 0;
    for (int i = id_count - 1; i >= 0; i--) if (switches[i] && ids[i] != bypass_id) record = ids[i];
    uint8_t *song = malloc(SONG);
    float in[64], l[64], rr[64];
    for (int i = 0; i < 64; i++) in[i] = 0.25f;
    // 1. Nothing recorded: nothing asked, nothing told.
    Rig *r = rig_new(48000, 64);
    CHECK(r, "no plug-in");
    if (!r) { free(song); return; }
    int asked = atomic_load(&turns_asked), dirty = atomic_load(&dirties), elsewhere = atomic_load(&dirties_elsewhere);
    for (int i = 0; i < 50; i++) rig_block(r, in, in, l, rr, 64, NULL, 0);
    set(r, continuous[0], 0.75);
    r->p->on_main(r->p);
    CHECK(atomic_load(&turns_asked) == asked && atomic_load(&dirties) == dirty, "blocks and a knob with no take: %d turns asked and the project marked %d times",
        atomic_load(&turns_asked) - asked, atomic_load(&dirties) - dirty);
    // 2. A take on the audio thread: the plug-in asks for a turn, tells nothing
    // from that thread, and in the turn marks the project, once.
    take(r, record, 0, true);
    CHECK(atomic_load(&turns_asked) > asked, "a take was made and the plug-in asked the host for no turn on the main thread");
    CHECK(atomic_load(&dirties_elsewhere) == elsewhere, "the project was marked from the audio thread: a host allows that on its main thread only");
    CHECK(atomic_load(&dirties) == dirty, "the project was marked before the host gave the turn");
    r->p->on_main(r->p);
    CHECK(atomic_load(&dirties) == dirty + 1, "after a take and the turn on the main thread the project is marked %d times, not once", atomic_load(&dirties) - dirty);
    r->p->on_main(r->p);
    for (int i = 0; i < 50; i++) rig_block(r, in, in, l, rr, 64, NULL, 0);
    r->p->on_main(r->p);
    CHECK(atomic_load(&dirties) == dirty + 1, "one take marked the project %d times", atomic_load(&dirties) - dirty);
    int n = save(r, song, SONG);
    // A second take, the same sound again and a save between: it is told like the first.
    asked = atomic_load(&turns_asked); dirty = atomic_load(&dirties);
    take(r, record, 0, true);
    CHECK(atomic_load(&turns_asked) > asked, "a second take was made and the plug-in asked the host for no turn");
    r->p->on_main(r->p);
    CHECK(atomic_load(&dirties) == dirty + 1, "a second take marked the project %d times, not once", atomic_load(&dirties) - dirty);
    // 3. A loaded song, and controls set again, are no news: the host knows what it loaded.
    asked = atomic_load(&turns_asked); dirty = atomic_load(&dirties);
    CHECK(load(r, song, n), "the song was refused");
    for (int i = 0; i < 50; i++) rig_block(r, in, in, l, rr, 64, NULL, 0);
    set(r, continuous[0], 0.25);
    r->p->on_main(r->p);
    CHECK(atomic_load(&turns_asked) == asked && atomic_load(&dirties) == dirty, "a loaded song: %d turns asked and the project marked %d times",
        atomic_load(&turns_asked) - asked, atomic_load(&dirties) - dirty);
    // A take, and a song loaded before the host gives its turn: the take is gone
    // with the song it was made in, and the host knows what it loaded.
    take(r, record, 0, true);
    dirty = atomic_load(&dirties);
    CHECK(load(r, song, n), "the song was refused");
    for (int i = 0; i < 5; i++) rig_block(r, in, in, l, rr, 64, NULL, 0);
    r->p->on_main(r->p);
    CHECK(atomic_load(&dirties) == dirty, "a song loaded over a take marked the project, %d times", atomic_load(&dirties) - dirty);
    // 4. The sound stops. A take that the host gave no turn for is told there and
    // then, and so is one that the stop itself ends.
    take(r, record, 0, true);
    CHECK(atomic_load(&dirties) == dirty, "the project was marked before the host gave the turn");
    rig_stop(r);
    CHECK(atomic_load(&dirties) == dirty + 1, "the sound stopped with a take the host had not heard of: marked %d times, not once", atomic_load(&dirties) - dirty);
    r->p->on_main(r->p); // the turn comes late: nothing is left to tell
    CHECK(atomic_load(&dirties) == dirty + 1, "the late turn marked the project again");
    CHECK(r->p->activate(r->p, 48000, 1, 64) && r->p->start(r->p), "it does not start again");
    r->active = true;
    take(r, record, 1, false);
    rig_stop(r);
    CHECK(atomic_load(&dirties) == dirty + 2, "the stop ended a take: marked %d times since the one before, not once", atomic_load(&dirties) - dirty - 1);
    CHECK(atomic_load(&dirties_elsewhere) == elsewhere, "the project was marked from another thread than the main one");
    // A plug-in that goes with a take untold says nothing more: the host is taking it away.
    CHECK(r->p->activate(r->p, 48000, 1, 64) && r->p->start(r->p), "it does not start again");
    r->active = true;
    take(r, record, 0, true);
    dirty = atomic_load(&dirties);
    r->p->stop(r->p);
    r->p->destroy(r->p);
    free(r);
    CHECK(atomic_load(&dirties) == dirty, "a plug-in that was destroyed while it ran marked the project");
    // 5. A host with no state side and no turns to give, and one whose state side
    // is empty: a take is made, saved and nothing is called.
    const Host *others[2] = {&deaf_host, &hollow_host};
    for (int i = 0; i < 2; i++) {
        hosting = others[i];
        Rig *q = rig_new(48000, 64);
        hosting = &host;
        CHECK(q, "no plug-in in a host that keeps no state side");
        if (!q) continue;
        dirty = atomic_load(&dirties);
        take(q, record, 0, false);
        q->p->on_main(q->p);
        take(q, record, 1, false);
        rig_stop(q);
        CHECK(save(q, song, SONG) > 28 + 12 * id_count + 24, "the take is not in the song");
        CHECK(atomic_load(&dirties) == dirty && atomic_load(&dirties_elsewhere) == elsewhere, "a host that does not listen was told");
        rig_free(q);
    }
    free(song);
}

static unsigned roll(unsigned *x, unsigned n) { *x = *x * 1103515245u + 12345u; return (*x >> 16) % n; }
static void test_random_songs(void) {
    if (!has_data) { printf("  not run: this plug-in has no data of its own\n"); return; }
    if (!asked_for_tape) { printf("  not run: a random walk through songs with recordings. That check knows only the tape recorder of tests/doc\n"); return; }
    int before = failures;
    long long alive_before = atomic_load(&living);
    static uint8_t song[WALK_SONGS][SONG], now[SONG], want[SONG];
    int size[WALK_SONGS], packet = 28 + 12 * id_count;
    float gain[WALK_SONGS], level[WALK_SONGS];
    uint32_t record = 0; // the tape's first switch; its second is Bypass
    for (int i = id_count - 1; i >= 0; i--) if (switches[i] && ids[i] != bypass_id) record = ids[i];
    // Five songs with a tape each, and one that is only the controls of the first.
    Rig *maker = rig_new(48000, 512);
    for (int k = 0; k < WALK_SONGS - 1; k++) {
        gain[k] = (float)(k + 1) / 8; level[k] = 0.1f * (float)(k + 1);
        size[k] = tape_song(maker, record, gain[k], level[k], song[k]);
        CHECK(size[k] > packet + 24, "song %d has no tape: %d bytes", k, size[k]);
    }
    rig_free(maker);
    if (failures != before) return;
    memcpy(song[WALK_SONGS - 1], song[0], (size_t)packet);
    size[WALK_SONGS - 1] = packet; gain[WALK_SONGS - 1] = gain[0]; level[WALK_SONGS - 1] = 0;
    // What a plug-in with data saves after a song without any: an empty document.
    static const uint8_t empty[24] = {'O','D','O','C', 1,0,0,0, 0,0,0,0,0,0,0,0, 0x99,0xe9,0xd8,0x51,0x37,0xdb,0x46,0xef};
    static const double rates[] = {44100, 48000, 96000};
    unsigned x = 12345;
    long steps = 0, loads = 0, bad = 0, taken = 0, starts = 0, takes = 0, heard = 0, thrown = 0;
    Rig *r = rig_make(48000, 512, false);
    int wanted = save(r, want, SONG), which = -1; // which: the song whose sound is known
    float in[64], l[64], rr[64];
    for (int i = 0; i < 64; i++) in[i] = 0.25f;
    // Four seconds, and on a slow or busy machine longer: until there were enough steps.
    double begun = seconds();
    for (double spent = 0; (spent < 4 || (steps < 20000 && spent < 120)) && failures < before + 6; steps++) {
        unsigned kind = roll(&x, 10);
        if (kind < 3) { // a good song, in pieces of any size
            int k = (int)roll(&x, WALK_SONGS);
            Bytes b = {song[k], size[k], 0, size[k], 1 + roll(&x, 5000), -1};
            Stream st = {&b, stream_read};
            CHECK(r->state->load(r->p, &st), "a good song was refused");
            loads++; which = k;
            wanted = size[k]; memcpy(want, song[k], (size_t)wanted);
            if (wanted == packet) { memcpy(want + packet, empty, 24); wanted += 24; }
        } else if (kind == 3) { // the stream breaks, or one bit is wrong: nothing may change
            int k = (int)roll(&x, WALK_SONGS - 1);
            memcpy(now, song[k], (size_t)size[k]);
            Bytes b = {now, size[k], 0, size[k], 1 + roll(&x, 5000), -1};
            if (roll(&x, 2)) b.fail_at = (int)roll(&x, (unsigned)size[k]);
            else now[roll(&x, (unsigned)size[k])] ^= (uint8_t)(1u << roll(&x, 8));
            Stream st = {&b, stream_read};
            bad++;
            if (r->state->load(r->p, &st)) taken++;
        } else if (kind == 4) {
            rig_stop(r);
        } else if (kind == 5 && !r->active) {
            r->active = r->p->activate(r->p, rates[roll(&x, 3)], 1, 512) && r->p->start(r->p);
            CHECK(r->active, "the plug-in did not start");
            starts++;
        } else if (kind == 6 && r->active && roll(&x, 4) == 0) { // a take
            set(r, record, 1);
            for (int i = 0; i < 3; i++) rig_block(r, in, in, l, rr, 64, NULL, 0);
            set(r, record, 0);
            rig_block(r, in, in, l, rr, 64, NULL, 0);
            wanted = save(r, want, SONG); which = -1; takes++;
            CHECK(wanted > packet + 24 + 8 * 190, "a take is not in the song: %d bytes", wanted);
        } else if (kind == 7 && r->active) {
            rig_block(r, in, in, l, rr, 64, NULL, 0);
        } else if (kind == 8 && roll(&x, 20) == 0) { // thrown away, half the time while it runs
            if (r->active && roll(&x, 2)) { r->p->destroy(r->p); free(r); } else rig_free(r);
            r = rig_make(48000, 512, roll(&x, 2));
            if (!r) { CHECK(0, "no new plug-in"); break; }
            wanted = save(r, want, SONG); which = -1; thrown++;
        } else if (kind == 9 && r->active && which >= 0) { // the last good song once more, and listen
            Bytes b = {song[which], size[which], 0, size[which], 0, -1};
            Stream st = {&b, stream_read};
            CHECK(r->state->load(r->p, &st), "a good song was refused");
            rig_block(r, in, in, l, rr, 64, NULL, 0);
            heard++;
            CHECK(fabsf(l[40] - (level[which] + gain[which] * 0.25f)) < 1e-3f, "song %d sounds %g, expected %g", which, l[40], level[which] + gain[which] * 0.25f);
        }
        int n = save(r, now, SONG);
        CHECK(n == wanted && !memcmp(now, want, n > 0 ? (size_t)n : 0), "after step %ld, of kind %u, the song has %d bytes, expected %d, or other ones: first at %ld",
            steps, kind, n, wanted, first_other(now, want, n < wanted ? n : wanted));
        spent = seconds() - begun;
    }
    rig_free(r);
    CHECK(!taken, "%ld of %ld broken songs were taken", taken, bad);
    if (failures == before) {
        CHECK(steps >= 20000, "only %ld steps in two minutes: too few to say anything", steps);
        CHECK(loads && bad && starts && takes && heard && thrown, "the walk left out a kind of step: %ld loads, %ld broken songs, %ld starts, %ld takes, %ld listened to, %ld thrown away", loads, bad, starts, takes, heard, thrown);
    }
    CHECK(atomic_load(&living) == alive_before, "%lld pieces of the plug-in's data are still alive after everything closed", atomic_load(&living) - alive_before);
    if (failures == before) printf("  %ld random steps, the saved song as expected after each: %ld songs loaded in pieces, %ld broken ones refused, %ld starts, %ld takes, %ld listened to, %ld plug-ins thrown away\n", steps, loads, bad, starts, takes, heard, thrown);
}
static void run(const char *name, void (*test)(void), const char *only) {
    if (only && strcmp(only, name)) return;
    int before = failures;
    test();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", name);
}
int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: host PLUGIN.clap-file VST3-file PLUGIN_ID [check]\n"); return 2; }
    clap_path = argv[1]; vst3_path = argv[2]; plugin_id = argv[3];
    const char *only = argc > 4 ? argv[4] : NULL;
    main_side = 1;
    setvbuf(stdout, NULL, _IONBF, 0); // a check that crashes has still said where it was
#ifdef LINKED
    extern const Entry clap_entry;
    entry = &clap_entry;
    (void)library; (void)named; // the plug-in is part of this program: nothing to load
#else
    void *image = library(clap_path);
    if (!image) { fprintf(stderr, "cannot load %s\n", clap_path); return 2; }
    entry = named(image, "clap_entry");
#endif
    if (!entry || !entry->init(clap_path)) { fprintf(stderr, "no clap_entry, or its init refused\n"); return 2; }
    factory = entry->factory("clap.plugin-factory");
    told = v3_open(vst3_path, 48000, 512, 2);
    if (!factory || !told) { fprintf(stderr, "no plug-in factory, or no VST3\n"); return 2; }
    // Nothing to check without a plug-in: said here, so that no check falls over a missing one.
    Rig *first = rig_make(48000, 64, false);
    if (!first) { fprintf(stderr, "the library makes no plug-in with the ID %s, or it has no parameters or no state\n", plugin_id); return 2; }
    rig_free(first);
    const Descriptor *d = factory->descriptor(factory, 0);
    for (int n = 0; d && d->features && d->features[n]; n++) {
        if (!strcmp(d->features[n], "instrument")) instrument = 1;
        if (!strcmp(d->features[n], "note-effect")) notes_only = 1;
    }
    no_input = instrument || notes_only; // played with notes, no sound goes in
    V3Knob knob;
    for (; id_count < 32 && v3_knob(told, id_count, &knob); id_count++) {
        ids[id_count] = knob.id;
        switches[id_count] = knob.steps == 1;
        if (knob.bypass) bypass_id = knob.id;
        else if (knob.steps != 1) continuous[continuous_count++] = knob.id;
    }
    if (!continuous_count || !bypass_id) { fprintf(stderr, "expected a knob and a bypass switch\n"); return 2; }
    if (!instrument) { // a plain gain: half way is level 1, the top level 2
        Rig *r = rig_new(48000, 64);
        float in[64], l[64], m[64], rr[64];
        for (int i = 0; i < 64; i++) in[i] = 1;
        if (r) {
            set(r, continuous[0], 0.5); rig_block(r, in, in, l, rr, 64, NULL, 0);
            set(r, continuous[0], 1); rig_block(r, in, in, m, rr, 64, NULL, 0);
            plain_gain = l[63] == 1.0f && m[63] == 2.0f && l[0] == 1.0f;
        }
        rig_free(r);
    }
    // Data of its own: the VST3 says so, by a song longer than its controls. Asking
    // the plug-in would let one pass that leaves the data out.
    static uint8_t first_song[SONG];
    has_data = song_of(told, first_song) > 28 + 12 * id_count;
    asked_for_tape = only && (!strcmp(only, "saved-data") || !strcmp(only, "random-songs") || !strcmp(only, "told"));
    asked_for_life = only && !strcmp(only, "life");
    printf("%s with %d controls, %s\n", instrument ? "instrument" : notes_only ? "plug-in only for notes" : "effect", id_count, clap_path);
    if (instrument) {
        find_keys();
        printf("  keys %d and %d\n", key_a, key_b);
    }
    run("entry", test_entry, only);
    run("parameters", test_parameters, only);
    run("sound", test_sound, only);
    run("automation", test_automation, only);
    run("state", test_state, only);
    run("hostile-state", test_hostile_state, only);
    run("blocks", test_blocks, only);
    run("tiny-numbers", test_tiny_numbers, only);
    run("reset", test_reset, only);
    run("latency", test_latency, only);
    run("refused", test_refused, only);
    run("side", test_side, only);
    run("song", test_song, only);
    run("notes-out", test_notes_out, only);
    run("two-copies", test_two_copies, only);
    run("life", test_life, only);
    run("notes", test_notes, only);
    run("note-numbers", test_note_numbers, only);
    run("note-room", test_note_room, only);
    run("tail", test_tail, only);
    run("threads", test_threads, only);
    run("saved-data", test_saved_data, only);
    run("told", test_told, only);
    run("random-songs", test_random_songs, only);
    // Everything back: after the last deinit the library holds nothing.
    v3_close(told);
    entry->deinit();
    if (!only) {
        if (entry->factory("clap.plugin-factory")) { failures++; printf("  FAIL after deinit the library still hands out its factory\n"); }
        if (!entry->init(clap_path) || !entry->factory("clap.plugin-factory")) { failures++; printf("  FAIL the library does not start a second time\n"); }
        entry->deinit();
    }
    if (atomic_load(&unowned)) { failures++; printf("  FAIL a sound was offered a document before orng_join_sound, %lld times\n", (long long)atomic_load(&unowned)); }
    printf("%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASS", failures);
    return failures != 0;
}
