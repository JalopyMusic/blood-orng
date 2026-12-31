// The VST3 of the same plug-in, driven through its real function tables, for
// comparison with the Audio Unit. Uses the declarations in tests/abi.h.
#include "abi.h"
#include "vst3.h"
#include <stdlib.h>
#ifdef _WIN32 // abi.h has brought the system's header
static void *library(const char *path) {
    HMODULE lib = LoadLibraryExA(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    unsigned char (*start)(void) = lib ? (unsigned char (*)(void))(void *)GetProcAddress(lib, "InitDll") : NULL;
    return start && start() ? lib : NULL;
}
static void *named(void *lib, const char *name) { return (void *)GetProcAddress(lib, name); }
#else
#include <dlfcn.h>
static void *library(const char *path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
static void *named(void *lib, const char *name) { return dlsym(lib, name); }
#endif

typedef struct { const Stream *vt; uint8_t *data; I size, capacity, at; } Bytes;
typedef struct { const Queue *vt; U id; I count; const V3Point *first; } Lane;
typedef struct { const Changes *vt; I count; Lane lanes[32]; } Edits;
typedef struct { const Events *vt; I count; const V3Note *notes; } Keys;
struct V3 { void *image, *component, *processor, *controller; int channels, instrument; };

static I no_query(void *p, ID id, void **out) { (void)p; (void)id; if (out) *out = NULL; return NO_INTERFACE; }
static U one(void *p) { (void)p; return 1; }
static I stream_read(void *p, void *dst, I n, I *done) {
    Bytes *b = p;
    I take = b->size - b->at < n ? b->size - b->at : n;
    memcpy(dst, b->data + b->at, (size_t)take);
    b->at += take;
    if (done) *done = take;
    return OK;
}
static I stream_write(void *p, void *src, I n, I *done) {
    Bytes *b = p;
    if (n > b->capacity - b->size) return ERROR;
    memcpy(b->data + b->size, src, (size_t)n);
    b->size += n;
    if (done) *done = n;
    return OK;
}
static I stream_seek(void *p, int64_t to, I mode, int64_t *result) { (void)p; (void)to; (void)mode; (void)result; return UNIMPL; }
static I stream_tell(void *p, int64_t *result) { if (result) *result = ((Bytes *)p)->at; return OK; }
static const Stream stream_table = {no_query, one, one, stream_read, stream_write, stream_seek, stream_tell};

static U lane_id(void *p) { return ((Lane *)p)->id; }
static I lane_count(void *p) { return ((Lane *)p)->count; }
static I lane_get(void *p, I i, I *at, double *value) {
    Lane *l = p;
    if (i < 0 || i >= l->count) return INVALID;
    // Points of one control are consecutive in the caller's list.
    *at = l->first[i].at;
    *value = l->first[i].value;
    return OK;
}
static I lane_add(void *p, I at, double v, I *index) { (void)p; (void)at; (void)v; (void)index; return UNIMPL; }
static const Queue lane_table = {no_query, one, one, lane_id, lane_count, lane_get, lane_add};
static I edits_count(void *p) { return ((Edits *)p)->count; }
static void *edits_get(void *p, I i) { Edits *e = p; return i < 0 || i >= e->count ? NULL : &e->lanes[i]; }
static void *edits_add(void *p, const U *id, I *index) { (void)p; (void)id; (void)index; return NULL; }
static const Changes edits_table = {no_query, one, one, edits_count, edits_get, edits_add};

static I keys_count(void *p) { return ((Keys *)p)->count; }
static I keys_get(void *p, I i, Event *e) {
    Keys *k = p;
    if (i < 0 || i >= k->count || !e) return INVALID;
    const V3Note *n = &k->notes[i];
    memset(e, 0, sizeof *e);
    e->offset = n->at;
    if (n->velocity > 0) {
        e->type = 0;
        e->on.channel = (int16_t)n->channel; e->on.pitch = (int16_t)n->pitch; e->on.velocity = n->velocity; e->on.id = -1;
    } else {
        e->type = 1;
        e->off.channel = (int16_t)n->channel; e->off.pitch = (int16_t)n->pitch; e->off.id = -1;
    }
    return OK;
}
static I keys_add(void *p, Event *e) { (void)p; (void)e; return UNIMPL; }
static const Events keys_table = {no_query, one, one, keys_count, keys_get, keys_add};

V3 *v3_open(const char *binary, double rate, int max_frames, int channels) {
    V3 *v = calloc(1, sizeof *v);
    v->image = library(binary);
    if (!v->image) return NULL;
    void *(*get)(void) = (void *(*)(void))named(v->image, "GetPluginFactory");
    void *factory = get ? get() : NULL;
    Class2 info;
    if (!factory || VT(Factory, factory)->get2(factory, 0, &info)) return NULL;
    v->instrument = strstr(info.tags, "Instrument") != NULL;
    if (VT(Factory, factory)->create(factory, info.base.cid, componentID, &v->component)) return NULL;
    void *c = v->component;
    if (VT(Component, c)->init(c, NULL) || VT(Component, c)->query(c, processorID, &v->processor)) return NULL;
    void *p = v->processor;
    Layout layout = channels == 1 ? MONO : STEREO, in = layout;
    // An instrument, and a plug-in only for notes, has no sound input to name.
    int ins = !v->instrument && VT(Component, c)->count(c, 0, 0) > 0;
    if (VT(Processor, p)->set(p, ins ? &in : NULL, ins, &layout, 1)) return NULL;
    v->channels = channels;
    if (ins) VT(Component, c)->activate(c, 0, 0, 0, 1);
    else VT(Component, c)->activate(c, 1, 0, 0, 1);
    VT(Component, c)->activate(c, 0, 1, 0, 1);
    Setup setup = {.mode = 0, .bits = 0, .max = max_frames, .rate = rate};
    if (VT(Processor, p)->setup(p, &setup) || VT(Component, c)->active(c, 1) || VT(Processor, p)->start(p, 1)) return NULL;
    Byte controller[16];
    if (VT(Component, c)->controller(c, controller) || VT(Factory, factory)->create(factory, controller, controllerID, &v->controller) ||
        VT(Controller, v->controller)->init(v->controller, NULL)) return NULL;
    return v;
}
int v3_note_outputs(V3 *v) { return VT(Component, v->component)->count(v->component, 1, 1); }
int v3_knob(V3 *v, int place, V3Knob *out) {
    Param p;
    if (place < 0 || place >= VT(Controller, v->controller)->count(v->controller) ||
        VT(Controller, v->controller)->info(v->controller, place, &p)) return 0;
    *out = (V3Knob){.id = p.id, .steps = p.steps, .bypass = (p.flags & 65536) != 0, .first = p.value};
    for (int i = 0; i < 127 && p.unit[i]; i++) out->unit[i] = (char)p.unit[i];
    return 1;
}
double v3_plain(V3 *v, uint32_t id, double normalized) { return VT(Controller, v->controller)->plain(v->controller, id, normalized); }
int v3_text(V3 *v, uint32_t id, double normalized, char text[128]) {
    W wide[128] = {0};
    if (VT(Controller, v->controller)->format(v->controller, id, normalized, wide) != OK) return 0;
    int n = 0;
    for (; n < 127 && wide[n]; n++) text[n] = wide[n] < 128 ? (char)wide[n] : '?';
    text[n] = 0;
    return n;
}
double v3_normalized(V3 *v, uint32_t id, double plain) { return VT(Controller, v->controller)->normalized(v->controller, id, plain); }
int v3_save(V3 *v, uint8_t *data, int capacity) {
    Bytes b = {&stream_table, data, 0, capacity, 0};
    return VT(Component, v->component)->save(v->component, &b) ? -1 : b.size;
}
int v3_load(V3 *v, const uint8_t *data, int size) {
    Bytes b = {&stream_table, (uint8_t *)data, size, size, 0};
    return VT(Component, v->component)->restore(v->component, &b) == OK;
}
int v3_process(V3 *v, float **in, float **out, int frames, const V3Point *points, int point_count,
               const V3Note *notes, int note_count) {
    Edits edits = {.vt = &edits_table};
    for (int i = 0; i < point_count; i++) {
        if (!i || points[i].id != points[i - 1].id) {
            if (edits.count == 32) return 0;
            edits.lanes[edits.count++] = (Lane){&lane_table, points[i].id, 0, &points[i]};
        }
        edits.lanes[edits.count - 1].count++;
    }
    Keys keys = {&keys_table, note_count, notes};
    Audio input = {.channels = v->channels, .f = in}, output = {.channels = v->channels, .f = out};
    Block block = {.mode = 0, .bits = 0, .n = frames, .ni = v->instrument ? 0 : 1, .no = 1,
                   .in = v->instrument ? NULL : &input, .out = &output,
                   .changes = point_count ? &edits : NULL, .events = note_count ? &keys : NULL};
    return VT(Processor, v->processor)->process(v->processor, &block) == OK;
}
long v3_latency(V3 *v) { return (long)VT(Processor, v->processor)->latency(v->processor); }
void v3_close(V3 *v) {
    if (!v) return;
    VT(Processor, v->processor)->start(v->processor, 0);
    VT(Component, v->component)->active(v->component, 0);
    VT(Controller, v->controller)->term(v->controller);
    VT(Unknown, v->controller)->release(v->controller);
    VT(Component, v->component)->term(v->component);
    VT(Unknown, v->processor)->release(v->processor);
    VT(Unknown, v->component)->release(v->component);
    free(v);
}
