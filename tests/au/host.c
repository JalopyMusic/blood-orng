// Checks one ORNG Audio Unit through Apple's own entry points (AudioUnitRender,
// AudioUnitSetProperty and so on), with the VST3 of the same plug-in beside it.
// No audio device, no window, nothing installed: the factory is registered for
// this process only.
//   host UNIT VST3 [test-name]
// UNIT is the path of the program inside NAME.component, or "linked" when au.c
// is compiled into this program (sanitizer and planted-fault builds, tests/au/run.sh).
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/MIDIServices.h> // only the shape of a packet list
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "vst3.h"
#include "../way.h"

#ifdef LINKED
extern void *OrngAUFactory(const AudioComponentDescription *);
#endif
static V3 *told; // the VST3's controller says what its host is told about each knob

static AudioComponent component;
static const char *vst3_path, *test_name = "";
static int failures, instrument, notes_alone, plain_gain, has_data, asked_for_tape, asked_for_life;
// A test plug-in with data of its own (tests/doc/tape) counts here what it has alive.
static atomic_llong living;
__attribute__((used, visibility("default"))) void probe_alive(long long by) { atomic_fetch_add(&living, by); }
// And how often a sound of it was offered a document before it had heard which unit it belongs to.
static atomic_llong unowned;
__attribute__((used, visibility("default"))) void probe_unowned(long long by) { atomic_fetch_add(&unowned, by); }
// A test plug-in that wants to know when a unit begins and ends (tests/life/teller)
// passes on here what it was told. It gets a new number each time.
static atomic_int begun, ended, named;
static atomic_ullong last_begun, last_ended;
__attribute__((used, visibility("default"))) uint64_t probe_made(const char *host, uint64_t n) {
    (void)host;
    if (n) atomic_fetch_add(&named, 1);
    uint64_t number = 5000 + (uint64_t)atomic_fetch_add(&begun, 1);
    atomic_store(&last_begun, number);
    return number;
}
__attribute__((used, visibility("default"))) void probe_gone(uint64_t number) {
    atomic_fetch_add(&ended, 1);
    atomic_store(&last_ended, number);
}
static AudioUnitParameterID ids[32], continuous[32], bypass_id;
// The most bytes of one saved state this test keeps. A plug-in with data of its
// own, a recording for one, saves far more than its controls.
#define SONG (1 << 20)
static int id_count, continuous_count;
#define CHECK(ok, ...) do { if (!(ok)) { failures++; printf("  FAIL %s line %d: ", test_name, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define G kAudioUnitScope_Global
#define P(x) kAudioUnitProperty_##x

// ---- One Audio Unit instance with its input ----
typedef struct {
    AudioUnit u;
    double rate, time;
    int channels, max;
    const float *feed; // interleaved stereo source, or NULL for a constant
    size_t fed;
    float steady;
    int gives; // a host that fills so many channels only and says so, or 0 for all
    uint64_t heard; // how the thread counted while the unit asked for its input
} Rig;
static OSStatus pull(void *context, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                     UInt32 frames, AudioBufferList *io) {
    (void)flags; (void)time; (void)bus;
    Rig *r = context;
    r->heard = way();
    if (r->gives) io->mNumberBuffers = (UInt32)r->gives;
    for (UInt32 k = 0; k < io->mNumberBuffers; k++) {
        float *dst = io->mBuffers[k].mData;
        for (UInt32 i = 0; i < frames; i++) dst[i] = r->feed ? r->feed[2 * (r->fed + i) + k] : r->steady;
    }
    if (r->feed) r->fed += frames;
    return noErr;
}
static AudioStreamBasicDescription format(double rate, int channels) {
    return (AudioStreamBasicDescription){rate, kAudioFormatLinearPCM,
        kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, (UInt32)channels, 32, 0};
}
static Rig *rig_new(double rate, int channels, int max) {
    Rig *r = calloc(1, sizeof *r);
    r->rate = rate; r->channels = channels; r->max = max; r->steady = 1;
    if (AudioComponentInstanceNew(component, &r->u)) { free(r); return NULL; }
    AudioStreamBasicDescription f = format(rate, channels);
    UInt32 frames = (UInt32)max;
    OSStatus s = AudioUnitSetProperty(r->u, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f);
    if (!instrument) {
        AURenderCallbackStruct cb = {pull, r};
        s |= AudioUnitSetProperty(r->u, P(StreamFormat), kAudioUnitScope_Input, 0, &f, sizeof f);
        s |= AudioUnitSetProperty(r->u, P(SetRenderCallback), kAudioUnitScope_Input, 0, &cb, sizeof cb);
    }
    s |= AudioUnitSetProperty(r->u, P(MaximumFramesPerSlice), G, 0, &frames, sizeof frames);
    s |= AudioUnitInitialize(r->u);
    if (s) { AudioComponentInstanceDispose(r->u); free(r); return NULL; }
    return r;
}
static void rig_free(Rig *r) {
    if (!r) return;
    AudioComponentInstanceDispose(r->u);
    free(r);
}
static OSStatus rig_render(Rig *r, float *left, float *right, UInt32 frames) {
    struct { AudioBufferList list; AudioBuffer second; } io = {.list.mNumberBuffers = (UInt32)r->channels};
    io.list.mBuffers[0] = (AudioBuffer){1, frames * 4, left};
    if (r->channels == 2) io.list.mBuffers[1] = (AudioBuffer){1, frames * 4, right};
    AudioTimeStamp t = {.mSampleTime = r->time, .mFlags = kAudioTimeStampSampleTimeValid};
    AudioUnitRenderActionFlags flags = 0;
    OSStatus s = AudioUnitRender(r->u, &flags, &t, 0, frames, &io.list);
    r->time += frames;
    return s;
}
static float get(Rig *r, AudioUnitParameterID id) {
    AudioUnitParameterValue v = NAN;
    AudioUnitGetParameter(r->u, id, G, 0, &v);
    return v;
}
static OSStatus set(Rig *r, AudioUnitParameterID id, float plain, UInt32 offset) {
    return AudioUnitSetParameter(r->u, id, G, 0, plain, offset);
}
static bool switch_id(AudioUnitParameterID id) {
    for (int i = 0; i < continuous_count; i++) if (continuous[i] == id) return false;
    return true;
}
// Where a switch stands in a fresh unit. A plug-in whose switches are all off may rightly be silent.
static float resting(AudioUnit u, AudioUnitParameterID id) {
    AudioUnitParameterInfo info = {0};
    UInt32 size = sizeof info;
    if (AudioUnitGetProperty(u, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &size)) return 0;
    if (info.cfNameString && info.flags & kAudioUnitParameterFlag_CFNameRelease) CFRelease(info.cfNameString);
    return info.defaultValue;
}
// From the knob's position, 0 to 1, to what the host sees: its own unit, -18 for -18 dB.
static double to_unit(AudioUnitParameterID id, double position) { return switch_id(id) ? position : v3_plain(told, id, position); }
// The same in percent of the way: 50 is the middle of any knob, -30 on one from -60 to 0 dB.
static float part(AudioUnitParameterID id, double percent) { return (float)to_unit(id, percent / 100); }
// What the plug-in makes of a host's value: the knob's position, or 0 or 1 for a switch.
static double inward(AudioUnitParameterID id, float plain) { return switch_id(id) ? plain >= 0.5f : v3_normalized(told, id, plain); }
static bool about(double got, double want) { return fabs(got - want) <= 1e-6 * (1 + fabs(want)); }
static bool stands(Rig *r, AudioUnitParameterID id, double percent) { return about(get(r, id), part(id, percent)); }

// ---- State helpers ----
static CFDictionaryRef class_info(AudioUnit u) {
    CFPropertyListRef plist = NULL;
    UInt32 size = sizeof plist;
    if (AudioUnitGetProperty(u, P(ClassInfo), G, 0, &plist, &size)) return NULL;
    return plist;
}
static OSStatus set_class_info(AudioUnit u, CFPropertyListRef plist) {
    return AudioUnitSetProperty(u, P(ClassInfo), G, 0, &plist, sizeof plist);
}
static int packet_of(CFDictionaryRef d, uint8_t *out, int capacity) {
    CFDataRef data = d ? CFDictionaryGetValue(d, CFSTR(kAUPresetDataKey)) : NULL;
    if (!data || CFGetTypeID(data) != CFDataGetTypeID()) return -1;
    if (CFDataGetLength(data) > capacity) {
        printf("  the unit saves %ld bytes, and this test keeps only %d for one state\n", (long)CFDataGetLength(data), capacity);
        return -1;
    }
    CFDataGetBytes(data, CFRangeMake(0, CFDataGetLength(data)), out);
    return (int)CFDataGetLength(data);
}
static CFMutableDictionaryRef with_packet(CFDictionaryRef d, const uint8_t *bytes, long size) {
    CFMutableDictionaryRef copy = CFDictionaryCreateMutableCopy(NULL, 0, d);
    if (size < 0) { // a state that could not be read: the check that read it has said so
        failures++;
        printf("  FAIL %s: there is no saved state to offer\n", test_name);
        size = 0;
    }
    CFDataRef data = CFDataCreate(NULL, bytes, size);
    CFDictionarySetValue(copy, CFSTR(kAUPresetDataKey), data);
    CFRelease(data);
    return copy;
}
static int song_of(V3 *v, uint8_t *out) {
    int n = v3_save(v, out, SONG);
    if (n < 0) printf("  the VST3 saved nothing: it failed, or its state is larger than the %d bytes this test keeps\n", SONG);
    return n;
}
static uint32_t crc32c(const uint8_t *p, size_t n) {
    uint32_t c = ~0u;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c & 1 ? (c >> 1) ^ 0x82F63B78u : c >> 1;
    }
    return ~c;
}
static void seal(uint8_t *packet, int size) {
    uint32_t sum = crc32c(packet, (size_t)size - 4);
    memcpy(packet + size - 4, &sum, 4);
}

// ---- The same performance through both formats ----
typedef struct { long frame; AudioUnitParameterID id; float plain; } Edit;
typedef struct { long frame; int status, pitch, velocity; } Key;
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
static bool play_unit(Rig *r, const Score *s, float *left, float *right) {
    long at = 0;
    for (int b = 0; at < s->frames; b++) {
        long n = s->blocks[b % s->block_count];
        if (n > s->frames - at) n = s->frames - at;
        for (int i = 0; i < s->edit_count; i++)
            if (s->edits[i].frame >= at && s->edits[i].frame < at + n)
                if (set(r, s->edits[i].id, s->edits[i].plain, (UInt32)(s->edits[i].frame - at))) return false;
        for (int i = 0; i < s->key_count; i++)
            if (s->keys[i].frame >= at && s->keys[i].frame < at + n)
                if (MusicDeviceMIDIEvent(r->u, (UInt32)s->keys[i].status, (UInt32)s->keys[i].pitch, (UInt32)s->keys[i].velocity,
                                         (UInt32)(s->keys[i].frame - at))) return false;
        if (rig_render(r, left + at, right + at, (UInt32)n)) return false;
        at += n;
    }
    return true;
}
// The VST3 host's side of the same edits: a step at k is "old value at k-1, new value at k".
static bool play_vst3(V3 *v, const Score *s, const float *input, int channels, double *held, float *left, float *right) {
    long at = 0;
    float *in_l = malloc(sizeof(float) * (size_t)s->frames), *in_r = malloc(sizeof(float) * (size_t)s->frames);
    for (long i = 0; i < s->frames; i++) {
        in_l[i] = input ? input[2 * i] : 0;
        in_r[i] = input ? input[2 * i + 1] : 0;
    }
    bool ok = true;
    for (int b = 0; ok && at < s->frames; b++) {
        long n = s->blocks[b % s->block_count];
        if (n > s->frames - at) n = s->frames - at;
        V3Point points[256];
        V3Note notes[64];
        int pc = 0, nc = 0;
        for (int c = 0; c < id_count; c++) {
            long last = -1;
            for (int i = 0; i < s->edit_count; i++) {
                const Edit *e = &s->edits[i];
                if (e->id != ids[c] || e->frame < at || e->frame >= at + n) continue;
                long k = e->frame - at;
                if (!switch_id(e->id) && k > last + 1) points[pc++] = (V3Point){e->id, (int32_t)(k - 1), held[c]};
                held[c] = inward(e->id, e->plain);
                points[pc++] = (V3Point){e->id, (int32_t)k, held[c]};
                last = k;
            }
        }
        for (int i = 0; i < s->key_count; i++) {
            const Key *k = &s->keys[i];
            if (k->frame < at || k->frame >= at + n) continue;
            bool on = (k->status & 0xf0) == 0x90 && k->velocity;
            notes[nc++] = (V3Note){(int32_t)(k->frame - at), on ? k->velocity / 127.0f : 0, k->pitch, k->status & 15};
        }
        float *in[2] = {in_l + at, in_r + at}, *out[2] = {left + at, right + at};
        (void)channels;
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
    Rig *r = rig_new(48000, 2, 512);
    for (int c = 0; c < id_count; c++) held[c] = inward(ids[c], get(r, ids[c]));
    rig_free(r);
}
// How many frames later the sound comes out than it went in, as the unit tells it; none when it tells
// nonsense, which check 'delay' reports. A check that has to hear something listens that much longer:
// a plug-in that looks a tenth of a second ahead is silent for the whole of a short score.
static long frames_late(AudioUnit u, double rate) {
    Float64 seconds = 0;
    UInt32 size = sizeof seconds;
    if (AudioUnitGetProperty(u, P(Latency), G, 0, &seconds, &size) || !(seconds >= 0 && seconds <= 1)) return 0;
    return lround(seconds * rate);
}
// Plays the score through a fresh unit and a fresh VST3 and compares every sample.
static void compare(const Score *score, double rate, int channels, const char *what) {
    double held[32];
    int before = failures;
    defaults(held);
    Rig *r = rig_new(rate, channels, 512);
    V3 *v = v3_open(vst3_path, rate, 512, channels);
    Score longer = *score, *s = &longer;
    if (r) longer.frames += frames_late(r->u, rate);
    float *input = instrument ? NULL : noise(s->frames);
    float *ul = calloc((size_t)s->frames, 4), *ur = calloc((size_t)s->frames, 4), *vl = calloc((size_t)s->frames, 4), *vr = calloc((size_t)s->frames, 4);
    CHECK(r && v, "%s: could not open both formats", what);
    if (r && v) {
        r->feed = input;
        if (channels == 1 && input) for (long i = 0; i < s->frames; i++) input[2 * i + 1] = input[2 * i];
        CHECK(play_unit(r, s, ul, ur), "%s: the Audio Unit refused a call", what);
        CHECK(play_vst3(v, s, input, channels, held, vl, vr), "%s: the VST3 refused a block", what);
        long d = first_difference(ul, vl, s->frames);
        CHECK(d < 0, "%s: left differs from the VST3 at frame %ld: %.9g against %.9g", what, d, ul[d < 0 ? 0 : d], vl[d < 0 ? 0 : d]);
        if (channels == 2) {
            d = first_difference(ur, vr, s->frames);
            CHECK(d < 0, "%s: right differs from the VST3 at frame %ld", what, d);
        }
        double energy = 0;
        for (long i = 0; i < s->frames; i++) energy += fabs(ul[i]);
        CHECK(notes_alone ? energy == 0 : energy > 1, notes_alone ? "%s: a unit for notes alone gives sound" : "%s: the output is silent, so the comparison says nothing", what);
        if (failures == before) printf("  %s: %ld frames, %d channel(s), %.0f Hz, every sample equal to the VST3\n", what, s->frames, channels, rate);
    }
    rig_free(r); v3_close(v);
    free(input); free(ul); free(ur); free(vl); free(vr);
}
// A drum kit answers few keys. Two that sound, so that every test has something to hear.
static int key_a = 60, key_b = 72;
// An instrument that says its sound comes out late is heard that much later: the checks of keys
// listen so many more blocks of 512 before they call a key silent, or silenced.
static int blocks_late(Rig *r) { return (int)((frames_late(r->u, 48000) + 511) / 512); }
// One block of 512 from sample `from` on, and the blocks a late unit needs after it: how much was heard
// on both sides. A block that was refused is not silence: then the answer is -1.
static double heard_late(Rig *r, int from) {
    float l[512], rr[512];
    double energy = 0;
    for (int block = 0, more = blocks_late(r); block <= more; block++) {
        if (rig_render(r, l, rr, 512)) return -1;
        for (int i = block ? 0 : from; i < 512; i++) energy += fabs(l[i]) + (r->channels == 2 ? fabs(rr[i]) : 0);
    }
    return energy;
}
static bool sounds(int key) {
    double energy = 0;
    Rig *r = rig_new(48000, 2, 512);
    if (r && !MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key, 100, 0)) energy = heard_late(r, 0);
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
    if (!n) return; // the tests say that it is silent
    key_a = found[0];
    key_b = found[n - 1];
}
static const int mixed_blocks[] = {1, 7, 64, 512, 3, 256, 100, 511, 2};
static Score main_score(Edit *edits, Key *keys) {
    Score s = {.edits = edits, .keys = keys, .frames = 6000, .blocks = mixed_blocks, .block_count = 9};
    AudioUnitParameterID a = continuous[0], b = continuous[continuous_count > 1 ? 1 : 0];
    Edit e[] = {{0, a, part(a, 25)}, {700, a, part(a, 80)}, {701, a, part(a, 10)}, {1500, bypass_id, 1}, {1510, bypass_id, 0},
                {2600, b, part(b, 62.5)}, {3000, bypass_id, 1}, {3500, bypass_id, 0}, {5999, a, part(a, 100)}};
    memcpy(edits, e, sizeof e);
    s.edit_count = 9;
    if (instrument) {
        Key k[] = {{10, 0x90, key_a, 100}, {10, 0x91, 64, 90}, {777, 0x90, 67, 127}, {2000, 0x80, key_a, 0},
                   {2500, 0x91, 64, 0}, {4000, 0x90, 67, 0}, {4100, 0x92, 48, 1}};
        memcpy(keys, k, sizeof k);
        s.key_count = 7;
    }
    return s;
}

// ---- Tests ----
static void test_parameters(void) {
    Rig *r = rig_new(48000, 2, 512);
    CHECK(r, "no instance");
    if (!r) return;
    CHECK(id_count >= 2 && continuous_count >= 1 && bypass_id, "expected a continuous control and a bypass switch");
    for (int i = 0; i < id_count; i++) {
        AudioUnitParameterInfo info;
        UInt32 size = sizeof info;
        CHECK(!AudioUnitGetProperty(r->u, P(ParameterInfo), G, ids[i], &info, &size), "no info for %u", (unsigned)ids[i]);
        bool sw = info.unit == kAudioUnitParameterUnit_Boolean;
        double lo = to_unit(ids[i], 0), hi = to_unit(ids[i], 1);
        CHECK(info.minValue == (float)lo && info.maxValue == (float)hi, "range of %u is %g to %g, the VST3 says %g to %g",
              (unsigned)ids[i], info.minValue, info.maxValue, lo, hi);
        CHECK((info.flags & kAudioUnitParameterFlag_IsWritable) && (info.flags & kAudioUnitParameterFlag_IsReadable), "flags");
        bool is_straight = !sw && about(to_unit(ids[i], 0.5), (lo + hi) / 2);
        CHECK(!!(info.flags & kAudioUnitParameterFlag_CanRamp) == is_straight, "only a knob with a straight scale says it can ramp (%u)", (unsigned)ids[i]);
        CHECK(sw || is_straight == !(info.flags & kAudioUnitParameterFlag_DisplayLogarithmic), "a bent scale is shown bent (%u)", (unsigned)ids[i]);
        CHECK(get(r, ids[i]) == info.defaultValue, "a fresh unit starts at its defaults");
        if (info.cfNameString) CFRelease(info.cfNameString);
    }
    AudioUnitParameterValue v;
    CHECK(AudioUnitGetParameter(r->u, 99999, G, 0, &v) == kAudioUnitErr_InvalidParameter, "unknown parameter");
    CHECK(set(r, continuous[0], NAN, 0) == kAudioUnitErr_InvalidParameterValue, "not a number");
    AudioUnitParameterID id = continuous[0];
    double span = to_unit(id, 1) - to_unit(id, 0);
    CHECK(!set(r, id, (float)(to_unit(id, 1) + span), 0) && get(r, id) == part(id, 100), "a value above the range is held at the top");
    CHECK(!set(r, id, part(id, 37.5), 0) && stands(r, id, 37.5), "read back at once without a render");
    float l[64], rr[64];
    CHECK(!rig_render(r, l, rr, 64) && stands(r, id, 37.5), "and after one");
    if (!instrument) {
        UInt32 on = 1, size = sizeof on;
        CHECK(!AudioUnitSetProperty(r->u, P(BypassEffect), G, 0, &on, sizeof on) && get(r, bypass_id) == 1, "bypass property moves the switch");
        CHECK(!set(r, bypass_id, 0, 0) && !AudioUnitGetProperty(r->u, P(BypassEffect), G, 0, &on, &size) && on == 0, "and the switch moves the property");
    }
    rig_free(r);
}
// A knob speaks to the host in its own unit: the same number the person reads and the VST3 host gets.
static void test_units(void) {
    Rig *r = rig_new(48000, 2, 512);
    V3 *v = v3_open(vst3_path, 48000, 512, 2);
    CHECK(r && v, "could not open both formats");
    if (!r || !v) return;
    static const struct { const char *letters; UInt32 unit; } known[] = {
        {"", kAudioUnitParameterUnit_Generic}, {"%", kAudioUnitParameterUnit_Percent}, {"s", kAudioUnitParameterUnit_Seconds},
        {"Hz", kAudioUnitParameterUnit_Hertz}, {"dB", kAudioUnitParameterUnit_Decibels}, {"ms", kAudioUnitParameterUnit_Milliseconds}};
    V3Point points[32];
    int own = 0;
    for (int c = 0; c < id_count; c++) {
        AudioUnitParameterID id = ids[c];
        points[c] = (V3Point){id, 0, 0};
        if (switch_id(id)) continue;
        char shown[128] = "";
        V3Knob knob = {0};
        for (int k = 0; v3_knob(told, k, &knob) && knob.id != id; k++) {}
        CHECK(knob.id == id, "the VST3 has no control %u", (unsigned)id);
        const char *letters = knob.unit;
        AudioUnitParameterInfo info = {0};
        UInt32 size = sizeof info, want = kAudioUnitParameterUnit_CustomUnit;
        CHECK(!AudioUnitGetProperty(r->u, P(ParameterInfo), G, id, &info, &size), "no info for %u", (unsigned)id);
        for (size_t k = 0; k < sizeof known / sizeof known[0]; k++) if (!strcmp(known[k].letters, letters)) want = known[k].unit;
        CHECK(info.unit == want, "control %u with the unit \"%s\" has Apple's unit %u, expected %u", (unsigned)id, letters, (unsigned)info.unit, (unsigned)want);
        if (info.unit == kAudioUnitParameterUnit_CustomUnit) {
            CHECK(info.unitName && CFStringGetCString(info.unitName, shown, sizeof shown, kCFStringEncodingUTF8) && !strcmp(shown, letters),
                  "control %u: the host is shown \"%s\" as the unit, the plug-in says \"%s\"", (unsigned)id, shown, letters);
        } else CHECK(!info.unitName, "a unit Apple knows needs no letters");
        if (info.unitName) CFRelease(info.unitName);
        if (info.cfNameString) CFRelease(info.cfNameString);
        double lo = to_unit(id, 0), hi = to_unit(id, 1);
        if (lo != 0 || hi != 100) own++;
        // There and back at six places, and outside both ends.
        static const double places[] = {0, 0.1, 0.37, 0.5, 0.9, 1};
        for (int k = 0; k < 6; k++) {
            float plain = (float)to_unit(id, places[k]);
            CHECK(!set(r, id, plain, 0) && about(get(r, id), plain), "control %u set to %g %s reads %g", (unsigned)id, plain, letters, get(r, id));
        }
        CHECK(!set(r, id, (float)(hi + (hi - lo)), 0) && get(r, id) == (float)hi, "control %u above its range is held at the top", (unsigned)id);
        CHECK(!set(r, id, (float)(lo - (hi - lo)), 0) && get(r, id) == (float)lo, "control %u below its range is held at the bottom", (unsigned)id);
        // The value the host wrote lands where the VST3 puts the same value.
        float plain = (float)to_unit(id, 0.2 + 0.6 * c / id_count);
        set(r, id, plain, 0);
        points[c].value = inward(id, plain);
        printf("  %u: %g to %g %s, %s scale; %g %s is the knob at %.6f\n", (unsigned)id, lo, hi, letters,
               about(to_unit(id, 0.5), (lo + hi) / 2) ? "straight" : "bent", plain, letters, points[c].value);
    }
    for (int c = 0; c < id_count; c++) if (switch_id(ids[c])) set(r, ids[c], 0, 0);
    float silence[64] = {0}, out_l[64], out_r[64], *in[2] = {silence, silence}, *out[2] = {out_l, out_r};
    static uint8_t a[SONG], b[SONG];
    CHECK(v3_process(v, in, out, 64, points, id_count, NULL, 0), "VST3 block");
    // A block in the unit too: a plug-in may have data of its own from its first block on.
    CHECK(!rig_render(r, out_l, out_r, 64), "the unit's block");
    CFDictionaryRef d = class_info(r->u);
    int na = packet_of(d, a, SONG), nb = song_of(v, b);
    CHECK(d && na > 0 && na == nb && !memcmp(a, b, (size_t)na), "values set in their units save other bytes than the same values in the VST3");
    if (d) CFRelease(d);
    printf("  %d of %d knobs have a range of their own\n", own, continuous_count);
    v3_close(v);
    rig_free(r);
}
static void test_same_samples(void) {
    Edit edits[16];
    Key keys[16];
    Score s = main_score(edits, keys);
    compare(&s, 48000, 2, "mixed block sizes");
    compare(&s, 44100, 1, "mono");
    static const int small[] = {32};
    s.blocks = small; s.block_count = 1;
    compare(&s, 96000, 2, "blocks of 32");
}
// The measured part: where inside a block does a change land, and how straight is a ramp.
static void test_automation(void) {
    if (!plain_gain) { // only a plain gain shows its control in the level of a constant input
        printf("  not run: reading the landing frame off the output needs a plain gain; here the comparison with the VST3 covers timing\n");
        return;
    }
    AudioUnitParameterID id = continuous[0];
    Rig *r = rig_new(48000, 2, 512);
    float l[1024], rr[1024];
    static const int spots[] = {0, 1, 2, 31, 63, 64, 255, 256, 509, 510, 511};
    int wrong = 0, tried = 0;
    for (int way = 0; way < 2; way++) for (int k = 0; k < 11; k++) {
        set(r, id, 50, 0);
        rig_render(r, l, rr, 512);
        if (way == 0) set(r, id, 100, (UInt32)spots[k]);
        else {
            AudioUnitParameterEvent e = {.scope = G, .parameter = id, .eventType = kParameterEvent_Immediate,
                                         .eventValues.immediate = {(UInt32)spots[k], 100}};
            CHECK(!AudioUnitScheduleParameters(r->u, &e, 1), "schedule refused");
        }
        rig_render(r, l, rr, 512);
        int landed = 512;
        for (int i = 0; i < 512; i++) if (l[i] != 1.0f) { landed = i; break; }
        for (int i = landed; i < 512; i++) if (l[i] != 2.0f) wrong++;
        tried++;
        if (landed != spots[k]) wrong++;
    }
    CHECK(!wrong, "a step landed on the wrong frame %d time(s)", wrong);
    printf("  step inside a block: %d positions through SetParameter and ScheduleParameters, error 0 frames\n", tried);
    // Beyond the block: it waits for its frame.
    set(r, id, 50, 0);
    rig_render(r, l, rr, 512);
    set(r, id, 100, 700);
    rig_render(r, l, rr, 512);
    rig_render(r, l + 512, rr + 512, 512);
    int landed = -1;
    for (int i = 0; i < 1024; i++) if (l[i] != 1.0f) { landed = i; break; }
    CHECK(landed == 700, "an edit 700 frames ahead landed at %d", landed);
    // A ramp in one block, from 0 to 100 percent over 256 frames starting at frame 100.
    double worst = 0;
    for (int shape = 0; shape < 3; shape++) {
        int block = shape == 0 ? 512 : 64;
        set(r, id, 50, 0);
        rig_render(r, l, rr, 512);
        for (int at = 0; at < 512; at += block) {
            bool running = at < 100 + 256 && at + block > 100;
            // 0: whole ramp in one block. 1: sent again in every block it touches, as Apple describes.
            // 2: sent once and left to run.
            if (shape == 2 ? (at <= 100 && at + block > 100) : running) {
                AudioUnitParameterEvent e = {.scope = G, .parameter = id, .eventType = kParameterEvent_Ramped,
                                             .eventValues.ramp = {100 - at, 256, 0, 100}};
                CHECK(!AudioUnitScheduleParameters(r->u, &e, 1), "ramp refused");
            }
            rig_render(r, l + at, rr + at, (UInt32)block);
        }
        for (int i = 0; i < 512; i++) {
            double ideal = i < 100 ? 1.0 : i >= 356 ? 2.0 : 2.0 * (i - 100) / 256.0;
            double error = fabs(l[i] - ideal);
            if (error > worst) worst = error;
        }
        CHECK(l[99] == 1.0f && l[100] == 0.0f && l[356] == 2.0f && l[511] == 2.0f, "ramp shape %d misses its ends: %g %g %g", shape, l[99], l[100], l[356]);
        CHECK(get(r, id) == 100, "the control shows the ramp's end");
    }
    CHECK(worst == 0, "ramp error %.3g where every value is a binary fraction", worst);
    printf("  ramp 0 to 100 percent over 256 frames, three ways of sending it: every frame exact\n");
    // A ramp with awkward numbers, 13 to 71 percent over 300 frames from frame 37, in blocks of 64 and sent once.
    for (int shape = 0; shape < 2; shape++) {
        set(r, id, 50, 0);
        rig_render(r, l, rr, 512);
        for (int at = 0; at < 512; at += 64) {
            if (shape ? at == 0 : (at < 337 && at + 64 > 37)) {
                AudioUnitParameterEvent e = {.scope = G, .parameter = id, .eventType = kParameterEvent_Ramped,
                                             .eventValues.ramp = {37 - at, 300, 13, 71}};
                AudioUnitScheduleParameters(r->u, &e, 1);
            }
            rig_render(r, l + at, rr + at, 64);
        }
        for (int i = 0; i < 512; i++) {
            double ideal = i < 37 ? 1.0 : i >= 337 ? 1.42 : 2.0 * (0.13 + (0.71 - 0.13) * (i - 37) / 300.0);
            double error = fabs(l[i] - ideal);
            if (error > worst) worst = error;
        }
    }
    CHECK(worst < 2.5e-7, "ramp error %.3g", worst);
    printf("  ramp 13 to 71 percent over 300 frames: largest distance from the straight line %.3g (one step of a 32-bit float near 1.4 is 1.2e-7)\n", worst);
    rig_free(r);
}
static void test_state(void) {
    static uint8_t a[SONG], b[SONG];
    int before = failures;
    Rig *r = rig_new(48000, 2, 512);
    V3 *v = v3_open(vst3_path, 48000, 512, 2);
    CHECK(r && v, "could not open both formats");
    if (!r || !v) return;
    float silence[512] = {0}, out_l[512], out_r[512], *in[2] = {silence, silence}, *out[2] = {out_l, out_r};
    // 1. The same values give the same bytes.
    V3Point points[32];
    for (int c = 0; c < id_count; c++) {
        float plain = switch_id(ids[c]) ? 0 : (float)to_unit(ids[c], 0.125 + 0.25 * (c % 4));
        set(r, ids[c], plain, 0);
        points[c] = (V3Point){ids[c], 0, inward(ids[c], plain)};
    }
    CHECK(v3_process(v, in, out, 64, points, id_count, NULL, 0), "VST3 block");
    CHECK(!rig_render(r, out_l, out_r, 64), "the unit's block"); // as in "units"
    CFDictionaryRef d = class_info(r->u);
    int na = packet_of(d, a, SONG), nb = song_of(v, b);
    CHECK(d && na > 0 && na == nb && !memcmp(a, b, (size_t)na), "the Audio Unit's state bytes differ from the VST3's (%d against %d bytes)", na, nb);
    printf("  same values: %d state bytes, identical in both formats\n", na);
    CHECK(d && CFDictionaryGetValue(d, CFSTR(kAUPresetNameKey)) && CFDictionaryGetValue(d, CFSTR(kAUPresetVersionKey)) &&
          CFDictionaryGetValue(d, CFSTR(kAUPresetTypeKey)) && CFDictionaryGetValue(d, CFSTR(kAUPresetSubtypeKey)) &&
          CFDictionaryGetValue(d, CFSTR(kAUPresetManufacturerKey)), "Apple's keys are all there");
    // 2. A state saved by the VST3 opens in a fresh Audio Unit.
    for (int c = 0; c < id_count; c++) points[c].value = switch_id(ids[c]) ? resting(r->u, ids[c]) : 0.3 + 0.6 * c / id_count;
    v3_process(v, in, out, 64, points, id_count, NULL, 0);
    nb = song_of(v, b);
    Rig *fresh = rig_new(48000, 2, 512);
    CFMutableDictionaryRef from_vst3 = with_packet(d, b, nb);
    CHECK(!set_class_info(fresh->u, from_vst3), "the Audio Unit refused the VST3's state");
    for (int c = 0; c < id_count; c++)
        CHECK(about(get(fresh, ids[c]), switch_id(ids[c]) ? resting(r->u, ids[c]) : to_unit(ids[c], 0.3 + 0.6 * c / id_count)), "control %u after the VST3's state: %g", (unsigned)ids[c], get(fresh, ids[c]));
    CFDictionaryRef again = class_info(fresh->u);
    na = packet_of(again, a, SONG);
    CHECK(na == nb && na > 0 && !memcmp(a, b, (size_t)nb), "saved again from the Audio Unit, the bytes changed");
    // The same with every switch in its other position, so that a forgotten switch shows. Bypass is one of them: no sound is asked for.
    for (int c = 0; c < id_count; c++) if (switch_id(ids[c])) points[c].value = 1 - resting(r->u, ids[c]);
    v3_process(v, in, out, 64, points, id_count, NULL, 0);
    static uint8_t turned[SONG], kept[SONG]; // a plug-in with data of its own saves far more than its controls
    int nt = v3_save(v, turned, SONG);
    Rig *other_way = rig_new(48000, 2, 512);
    CFMutableDictionaryRef from_turned = with_packet(d, turned, nt);
    CHECK(!set_class_info(other_way->u, from_turned), "the Audio Unit refused the VST3's state with its switches turned");
    for (int c = 0; c < id_count; c++) if (switch_id(ids[c]))
        CHECK(get(other_way, ids[c]) == 1 - resting(r->u, ids[c]), "switch %u was turned in the VST3's state and is not here", (unsigned)ids[c]);
    CFDictionaryRef saved = class_info(other_way->u);
    CHECK(packet_of(saved, kept, SONG) == nt && !memcmp(kept, turned, (size_t)nt), "saved again with its switches turned, the bytes changed");
    if (saved) CFRelease(saved);
    CFRelease(from_turned); rig_free(other_way);
    // 3. And back: the Audio Unit's state opens in a fresh VST3, which saves the same bytes.
    V3 *other = v3_open(vst3_path, 48000, 512, 2);
    CHECK(v3_load(other, a, na), "the VST3 refused the Audio Unit's state");
    v3_process(other, in, out, 64, NULL, 0, NULL, 0);
    static uint8_t c2[SONG];
    int nc = song_of(other, c2);
    CHECK(nc == na && na > 0 && !memcmp(c2, a, (size_t)na), "after the round trip the VST3 saves other bytes");
    // 4. Through a preset file's two encodings.
    for (int form = 0; form < 2; form++) {
        CFDataRef file = CFPropertyListCreateData(NULL, again, form ? kCFPropertyListBinaryFormat_v1_0 : kCFPropertyListXMLFormat_v1_0, 0, NULL);
        CFPropertyListRef parsed = file ? CFPropertyListCreateWithData(NULL, file, kCFPropertyListImmutable, NULL, NULL) : NULL;
        Rig *reader = rig_new(48000, 2, 512);
        CHECK(parsed && !set_class_info(reader->u, parsed), "preset file form %d refused", form);
        for (int c = 0; c < id_count; c++) CHECK(get(reader, ids[c]) == get(fresh, ids[c]), "preset file form %d changed control %u", form, (unsigned)ids[c]);
        rig_free(reader);
        if (parsed) CFRelease(parsed);
        if (file) CFRelease(file);
    }
    // 5. The sound after a recall is the VST3's sound after the same recall.
    Edit edits[16];
    Key keys[16];
    Score s = main_score(edits, keys);
    s.edit_count = 0; // only the recalled values
    s.frames += frames_late(fresh->u, 48000);
    float *input = instrument ? NULL : noise(s.frames);
    float *ul = calloc((size_t)s.frames, 4), *ur = calloc((size_t)s.frames, 4), *vl = calloc((size_t)s.frames, 4), *vr = calloc((size_t)s.frames, 4);
    double held[32] = {0};
    V3 *recalled = v3_open(vst3_path, 48000, 512, 2);
    v3_load(recalled, a, na);
    fresh->feed = input;
    CHECK(play_unit(fresh, &s, ul, ur) && play_vst3(recalled, &s, input, 2, held, vl, vr), "playing after recall");
    long diff = first_difference(ul, vl, s.frames);
    CHECK(diff < 0 && first_difference(ur, vr, s.frames) < 0, "after the same recall the sound differs at frame %ld", diff);
    double energy = 0;
    for (long i = 0; i < s.frames; i++) energy += fabs(ul[i]);
    CHECK(notes_alone ? energy == 0 : energy > 1, notes_alone ? "a unit for notes alone gives sound after recall" : "silent after recall");
    if (failures == before) printf("  VST3 state into the Audio Unit and back: same values, same bytes, same %ld samples\n", s.frames);
    free(input); free(ul); free(ur); free(vl); free(vr);
    v3_close(recalled); v3_close(other); v3_close(v);
    CFRelease(from_vst3);
    if (again) CFRelease(again);
    if (d) CFRelease(d);
    rig_free(fresh); rig_free(r);
}
static void test_hostile_state(void) {
    Rig *r = rig_new(48000, 2, 512);
    AudioUnitParameterID id = continuous[0];
    set(r, id, part(id, 40), 0);
    float held = get(r, id);
    CHECK(stands(r, id, 40), "the control shows %g", held);
    CFDictionaryRef good = class_info(r->u);
    static uint8_t packet[SONG], bad[SONG + 64], now[SONG];
    int n = packet_of(good, packet, SONG);
    CHECK(good && n > 0, "no state to start from");
    if (!good || n <= 0) return;
    // The controls come first. A plug-in with data of its own has that after them.
    int p = has_data ? 28 + 12 * id_count : n;
    uint32_t sum;
    memcpy(&sum, packet + p - 4, 4);
    CHECK(sum == crc32c(packet, (size_t)p - 4), "this test no longer knows the packet's checksum");
    int value_at = 28, tried = 0, taken = 0;
#define REFUSED(plist, what) do { \
        CFTypeRef candidate = (plist); tried++; \
        OSStatus status = set_class_info(r->u, candidate); \
        CFDictionaryRef after = class_info(r->u); \
        int kept = packet_of(after, now, SONG); \
        if (!status) taken++; \
        CHECK(status, "hostile state accepted: %s", what); \
        CHECK(kept == n && !memcmp(now, packet, (size_t)n) && get(r, id) == held, "%s changed the unit", what); \
        if (after) CFRelease(after); \
        if (candidate) CFRelease(candidate); \
    } while (0)
    REFUSED(NULL, "no object at all");
    REFUSED(CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks), "an array");
    REFUSED(CFStringCreateWithCString(NULL, "state", kCFStringEncodingASCII), "a string");
    CFMutableDictionaryRef m = CFDictionaryCreateMutableCopy(NULL, 0, good);
    CFDictionaryRemoveValue(m, CFSTR(kAUPresetDataKey));
    REFUSED(m, "no data");
    m = CFDictionaryCreateMutableCopy(NULL, 0, good);
    CFDictionarySetValue(m, CFSTR(kAUPresetDataKey), CFSTR("text"));
    REFUSED(m, "data that is text");
    REFUSED(with_packet(good, packet, 0), "empty data");
    REFUSED(with_packet(good, packet, n - 1), "one byte short");
    memcpy(bad, packet, (size_t)n); bad[n] = 0;
    REFUSED(with_packet(good, bad, n + 1), "one byte long");
    uint8_t *huge = calloc(1, 1 << 20);
    REFUSED(with_packet(good, huge, 1 << 20), "a megabyte");
    free(huge);
    memcpy(bad, packet, (size_t)n); bad[value_at + 3] ^= 0x10;
    REFUSED(with_packet(good, bad, n), "one flipped bit in a value");
    memcpy(bad, packet, (size_t)n); bad[p - 1] ^= 1;
    REFUSED(with_packet(good, bad, n), "a wrong checksum");
    memcpy(bad, packet, (size_t)n); bad[0] ^= 1; seal(bad, p);
    REFUSED(with_packet(good, bad, n), "another plug-in's class, checksum right");
    double two = 2.0, nan = NAN, minus = -0.25;
    memcpy(bad, packet, (size_t)n); memcpy(bad + value_at, &two, 8); seal(bad, p);
    REFUSED(with_packet(good, bad, n), "a value of 2.0, checksum right");
    memcpy(bad, packet, (size_t)n); memcpy(bad + value_at, &nan, 8); seal(bad, p);
    REFUSED(with_packet(good, bad, n), "not a number, checksum right");
    memcpy(bad, packet, (size_t)n); memcpy(bad + value_at, &minus, 8); seal(bad, p);
    REFUSED(with_packet(good, bad, n), "a negative value, checksum right");
    memcpy(bad, packet, (size_t)n); bad[16] ^= 7; seal(bad, p);
    REFUSED(with_packet(good, bad, n), "an unknown packet version, checksum right");
    const void *keys[] = {CFSTR(kAUPresetVersionKey), CFSTR(kAUPresetTypeKey), CFSTR(kAUPresetSubtypeKey), CFSTR(kAUPresetManufacturerKey)};
    for (int k = 0; k < 4; k++) {
        SInt32 other = 77;
        CFNumberRef number = CFNumberCreate(NULL, kCFNumberSInt32Type, &other);
        m = CFDictionaryCreateMutableCopy(NULL, 0, good);
        CFDictionarySetValue(m, keys[k], number);
        CFRelease(number);
        REFUSED(m, "a wrong version, type, subtype or maker");
        m = CFDictionaryCreateMutableCopy(NULL, 0, good);
        CFDictionarySetValue(m, keys[k], CFSTR("aufx"));
        REFUSED(m, "text where a number belongs");
        m = CFDictionaryCreateMutableCopy(NULL, 0, good);
        CFDictionaryRemoveValue(m, keys[k]);
        REFUSED(m, "a missing number");
    }
    CFPropertyListRef pointer = good;
    CHECK(AudioUnitSetProperty(r->u, P(ClassInfo), G, 0, &pointer, 4), "a wrong size for the property");
    CHECK(AudioUnitSetProperty(r->u, P(ClassInfo), kAudioUnitScope_Input, 0, &pointer, sizeof pointer), "the wrong scope");
    if (!has_data) {
        // A song that a later build of this plug-in saved, with data of its own
        // after the controls: the controls are taken and the data is left, as
        // the VST3 does. The frame is the VST3's: "ODOC", version 1, eight
        // bytes, their XXH64.
        static const uint8_t frame[32] = {'O', 'D', 'O', 'C', 1, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 'O', 'R', 'N', 'G', 'D', 'A', 'T', 'A',
                                          0x13, 0xac, 0x2b, 0x30, 0x27, 0x00, 0xf9, 0xb4};
        memcpy(bad, packet, (size_t)n); memcpy(bad + n, frame, 32); bad[n + 20] ^= 1;
        REFUSED(with_packet(good, bad, n + 32), "data of a later build with one bit flipped");
        memcpy(bad + n, frame, 32);
        REFUSED(with_packet(good, bad, n + 31), "data of a later build, cut short");
        REFUSED(with_packet(good, bad, n + 33), "data of a later build and one byte more");
        set(r, id, part(id, 90), 0);
        m = with_packet(good, bad, n + 32);
        CHECK(!set_class_info(r->u, m) && stands(r, id, 40), "a song with data of a later build was refused, or its controls were not taken");
        CFRelease(m);
        CFDictionaryRef after = class_info(r->u);
        CHECK(packet_of(after, now, SONG) == n && !memcmp(now, packet, (size_t)n), "after a song with data of a later build the unit saves other bytes than its controls");
        if (after) CFRelease(after);
        V3 *same = v3_open(vst3_path, 48000, 512, 2);
        CHECK(same && v3_load(same, bad, n + 32), "the VST3 refuses a song with data of a later build: then the two formats differ");
        if (same) v3_close(same);
        printf("  a song with data of a later build: the controls taken, the data left, in both formats\n");
    }
    // A wrong name is only a name: the state itself still loads.
    set(r, id, part(id, 90), 0);
    m = CFDictionaryCreateMutableCopy(NULL, 0, good);
    SInt32 seven = 7;
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberSInt32Type, &seven);
    CFDictionarySetValue(m, CFSTR(kAUPresetNameKey), number);
    CFRelease(number);
    CHECK(!set_class_info(r->u, m) && stands(r, id, 40), "a good state with a damaged name must still load");
    CFRelease(m);
    float l[64], rr[64];
    CHECK(!rig_render(r, l, rr, 64) && isfinite(l[0]), "still renders");
    printf("  %d damaged states offered, %d accepted\n", tried, taken);
    CFRelease(good);
    rig_free(r);
}
static void test_formats(void) {
    AudioUnit u;
    CHECK(!AudioComponentInstanceNew(component, &u), "no instance");
    AudioStreamBasicDescription good = format(48000, 2), now;
    UInt32 size = sizeof now;
    CHECK(!AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &good, sizeof good), "plain stereo float refused");
    int tried = 0, taken = 0;
    for (int k = 0; k < 9; k++) {
        AudioStreamBasicDescription f = good;
        switch (k) {
        case 0: f.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved; f.mBitsPerChannel = 16; f.mBytesPerFrame = f.mBytesPerPacket = 2; break;
        case 1: f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked; f.mBytesPerFrame = f.mBytesPerPacket = 8; break; // interleaved stereo
        case 2: f.mChannelsPerFrame = 3; break;
        case 3: f.mSampleRate = 0; break;
        case 4: f.mSampleRate = NAN; break;
        case 5: f.mFormatFlags |= kAudioFormatFlagIsBigEndian; break;
        case 6: f.mBitsPerChannel = 64; f.mBytesPerFrame = f.mBytesPerPacket = 8; break;
        case 7: f.mFormatID = kAudioFormatMPEG4AAC; break;
        case 8: f.mChannelsPerFrame = 0; break;
        }
        tried++;
        OSStatus s = AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f);
        if (!s) taken++;
        CHECK(s, "wrong stream format %d accepted", k);
        size = sizeof now;
        AudioUnitGetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &now, &size);
        CHECK(!memcmp(&now, &good, sizeof good), "wrong stream format %d changed the format", k);
    }
    printf("  %d wrong stream formats offered, %d accepted\n", tried, taken);
    Float64 bad_rate = -1;
    CHECK(AudioUnitSetProperty(u, P(SampleRate), kAudioUnitScope_Output, 0, &bad_rate, sizeof bad_rate), "a negative rate");
    if (!instrument) {
        AudioStreamBasicDescription mono = format(48000, 1);
        CHECK(!AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Input, 0, &mono, sizeof mono), "mono input alone is a valid format");
        CHECK(AudioUnitInitialize(u) == kAudioUnitErr_FormatNotSupported, "one channel in and two out must not start");
        CHECK(!AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Input, 0, &good, sizeof good), "back to stereo");
    } else {
        CHECK(AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Input, 0, &good, sizeof good), "an instrument has no input to format");
    }
    CHECK(!AudioUnitInitialize(u), "matching formats start");
    AudioStreamBasicDescription other = format(96000, 2);
    CHECK(AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &other, sizeof other) == kAudioUnitErr_Initialized, "a format change while running");
    CHECK(!AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &good, sizeof good), "the same format again is no change");
    AudioComponentInstanceDispose(u);
    static const double rates[] = {11025, 22050, 44100, 48000, 88200, 96000, 192000};
    for (int k = 0; k < 7; k++) for (int channels = 1; channels <= 2; channels++) {
        Rig *r = rig_new(rates[k], channels, 256);
        float l[256], rr[256];
        CHECK(r && !rig_render(r, l, rr, 256), "%g Hz with %d channel(s)", rates[k], channels);
        rig_free(r);
    }
}
static void test_blocks(void) {
    Rig *r = rig_new(48000, 2, 512);
    float *l = malloc(4 * 4096), *rr = malloc(4 * 4096);
    AudioUnitParameterID id = continuous[0];
    // Nothing happens in an empty block, and an edit waiting for a frame still arrives.
    set(r, id, part(id, 50), 0);
    rig_render(r, l, rr, 512);
    set(r, id, part(id, 100), 5);
    CHECK(!rig_render(r, l, rr, 0), "an empty block is not an error");
    CHECK(!rig_render(r, l, rr, 0), "nor a second one");
    CHECK(!rig_render(r, l, rr, 64), "the next real block");
    if (plain_gain) CHECK(l[4] == 1.0f && l[5] == 2.0f, "the edit for frame 5 arrived at the wrong place after empty blocks: %g %g", l[4], l[5]);
    // Too long a block is refused and writes nothing.
    for (int i = 0; i < 4096; i++) l[i] = rr[i] = 7;
    OSStatus s = rig_render(r, l, rr, 513);
    CHECK(s == kAudioUnitErr_TooManyFramesToProcess, "513 frames with a limit of 512 gave %d", (int)s);
    CHECK(l[0] == 7 && l[512] == 7, "a refused block wrote samples");
    OSStatus last = 0;
    UInt32 size = sizeof last;
    CHECK(!AudioUnitGetProperty(r->u, P(LastRenderError), G, 0, &last, &size) && last == s, "the last render error is kept for the host");
    CHECK(!rig_render(r, l, rr, 512), "and the unit goes on afterwards");
    // Buffers: none given, too small, too many.
    struct { AudioBufferList list; AudioBuffer second; } io = {.list.mNumberBuffers = 2};
    io.list.mBuffers[0] = io.list.mBuffers[1] = (AudioBuffer){1, 64 * 4, NULL};
    AudioTimeStamp t = {.mSampleTime = 1e6, .mFlags = kAudioTimeStampSampleTimeValid};
    AudioUnitRenderActionFlags flags = 0;
    CHECK(!AudioUnitRender(r->u, &flags, &t, 0, 64, &io.list) && io.list.mBuffers[0].mData && io.list.mBuffers[1].mData, "without buffers the unit lends its own");
    io.list.mBuffers[0] = (AudioBuffer){1, 8, l};
    io.list.mBuffers[1] = (AudioBuffer){1, 64 * 4, rr};
    CHECK(AudioUnitRender(r->u, &flags, &t, 0, 64, &io.list), "a buffer of 8 bytes for 64 frames");
    io.list.mNumberBuffers = 1;
    io.list.mBuffers[0] = (AudioBuffer){1, 64 * 4, l};
    CHECK(AudioUnitRender(r->u, &flags, &t, 0, 64, &io.list), "one buffer for two channels");
    io.list.mNumberBuffers = 2;
    CHECK(AudioUnitRender(r->u, &flags, &t, 1, 64, &io.list) == kAudioUnitErr_InvalidElement, "an output that does not exist");
    AudioBufferList *none = NULL;
    CHECK(AudioUnitRender(r->u, &flags, &t, 0, 64, none), "no buffer list");
    // The limit changes only while stopped.
    UInt32 max = 64;
    CHECK(AudioUnitSetProperty(r->u, P(MaximumFramesPerSlice), G, 0, &max, sizeof max) == kAudioUnitErr_Initialized, "the limit changed while running");
    CHECK(!AudioUnitUninitialize(r->u), "stop");
    CHECK(rig_render(r, l, rr, 64) == kAudioUnitErr_Uninitialized, "a render while stopped");
    max = 0;
    CHECK(AudioUnitSetProperty(r->u, P(MaximumFramesPerSlice), G, 0, &max, sizeof max), "a limit of zero");
    max = 4096;
    CHECK(!AudioUnitSetProperty(r->u, P(MaximumFramesPerSlice), G, 0, &max, sizeof max) && !AudioUnitInitialize(r->u), "a larger limit and start");
    CHECK(!rig_render(r, l, rr, 4096) && rig_render(r, l, rr, 4097) == kAudioUnitErr_TooManyFramesToProcess, "the new limit holds");
    CHECK(stands(r, id, 100), "values survive stop and start");
    rig_free(r);
    // A host that gives one channel where two were agreed: the other is silence, not what lay there a block ago.
    if (!instrument) {
        float *in = noise(576), *quiet = malloc(2 * 576 * 4);
        static float out[2][2][64];
        memcpy(quiet, in, 2 * 576 * 4);
        for (int i = 512; i < 576; i++) quiet[2 * i + 1] = 0;
        bool ran = true;
        for (int w = 0; w < 2; w++) {
            Rig *q = rig_new(48000, 2, 512);
            if (!q) { ran = false; break; }
            q->feed = w ? quiet : in;
            ran = ran && !rig_render(q, l, rr, 512);
            q->gives = w ? 0 : 1;
            ran = ran && !rig_render(q, out[w][0], out[w][1], 64);
            rig_free(q);
        }
        CHECK(ran, "a host that gives one channel of two is refused");
        CHECK(!memcmp(out[0], out[1], sizeof out[0]), "one channel given where two were agreed: the other is not silence");
        free(in); free(quiet);
    }
    free(l); free(rr);
}
// Numbers too small to hear are zero inside the unit. The host's thread, its input and
// what listens to the render go on in the host's own way.
static uint64_t listened[2];
static OSStatus listen(void *context, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *t, UInt32 bus, UInt32 n, AudioBufferList *io) {
    (void)context; (void)t; (void)bus; (void)n; (void)io;
    listened[(*flags & kAudioUnitRenderAction_PostRender) != 0] = way();
    return noErr;
}
static void test_tiny_numbers(void) {
    Rig *r = rig_new(48000, 2, 512);
    float l[513], rr[513];
    const float least = 1.1754943508222875e-38f; // the smallest at full precision
    CHECK(!AudioUnitAddRenderNotify(r->u, listen, NULL), "somebody listens to the render");
    uint64_t before = plain_way(), ways[] = {before, before | ROUND, before | ROUND | TINY};
    for (int i = 0; i < 3; i++) {
        float low = 1, in = 1, up = 0;
        go(ways[i]);
        if (plain_gain) {
            r->steady = 1.5f * least; set(r, continuous[0], 12.5f, 0); rig_render(r, l, rr, 512); low = l[511];
            r->steady = 0.75f * least; set(r, continuous[0], 50, 0); rig_render(r, l, rr, 512); in = l[511];
            r->steady = 1.5f * least; set(r, continuous[0], 50, 0); rig_render(r, l, rr, 512); up = l[511];
        } else rig_render(r, l, rr, 512);
        uint64_t after = way();
        OSStatus refused = rig_render(r, l, rr, 513);
        uint64_t then = way();
        go(before);
        CHECK(refused == kAudioUnitErr_TooManyFramesToProcess, "513 frames were taken");
        if (plain_gain) {
            CHECK(low == 0 && in == 0, "a number too small to hear gives %g and %g", (double)low, (double)in);
            CHECK(up == 1.5f * least, "one that is large enough gives %g", (double)up);
        }
        CHECK(after == ways[i] && then == ways[i], "the host's thread counted with %llx, and now with %llx, after a refused block %llx",
              (unsigned long long)ways[i], (unsigned long long)after, (unsigned long long)then);
        CHECK(listened[0] == ways[i] && listened[1] == ways[i] && (instrument || r->heard == ways[i]), "the host's own functions ran with %llx, %llx and %llx instead of %llx",
              (unsigned long long)listened[0], (unsigned long long)r->heard, (unsigned long long)listened[1], (unsigned long long)ways[i]);
    }
    rig_free(r);
}
static void test_two_copies(void) {
    // Every knob differs between the two copies: the first at 10 percent against 90, the next 15 against 85 and so on.
    Edit ea[32], eb[32];
    for (int i = 0; i < continuous_count; i++) {
        ea[i] = (Edit){0, continuous[i], part(continuous[i], 10 + 5 * (i % 8))};
        eb[i] = (Edit){0, continuous[i], part(continuous[i], 90 - 5 * (i % 8))};
    }
    Key ka[] = {{5, 0x90, key_a, 100}}, kb[] = {{5, 0x90, key_b, 100}};
    static const int blocks[] = {64};
    int before = failures;
    Rig *ra = rig_new(48000, 2, 512), *rb = rig_new(48000, 2, 512);
    CHECK(ra && rb, "two instances");
    const long n = 2048 + (frames_late(ra->u, 48000) + 63) / 64 * 64; // whole blocks, and long enough to hear both
    Score a = {ea, continuous_count, ka, instrument, n, blocks, 1}, b = {eb, continuous_count, kb, instrument, n, blocks, 1};
    float *input = instrument ? NULL : noise(n);
    float *al = calloc((size_t)n, 4), *ar = calloc((size_t)n, 4), *bl = calloc((size_t)n, 4), *br = calloc((size_t)n, 4), *vl = calloc((size_t)n, 4), *vr = calloc((size_t)n, 4);
    ra->feed = rb->feed = input;
    // Interleaved, block by block, as a host with two tracks does.
    for (int i = 0; i < continuous_count; i++) {
        set(ra, ea[i].id, ea[i].plain, 0);
        set(rb, eb[i].id, eb[i].plain, 0);
    }
    for (long at = 0; at < n; at += 64) {
        if (instrument && at == 0) {
            MusicDeviceMIDIEvent(ra->u, 0x90, (UInt32)key_a, 100, 5);
            MusicDeviceMIDIEvent(rb->u, 0x90, (UInt32)key_b, 100, 5);
        }
        CHECK(!rig_render(ra, al + at, ar + at, 64) && !rig_render(rb, bl + at, br + at, 64), "render");
    }
    CHECK(stands(ra, continuous[0], 10) && stands(rb, continuous[0], 90), "each copy keeps its own value: %g and %g", get(ra, continuous[0]), get(rb, continuous[0]));
    float *first = calloc((size_t)n, 4);
    bool deaf = false; // its knobs change nothing that can be heard, in the VST3 neither
    for (int which = 0; which < 2; which++) {
        double held[32];
        defaults(held);
        V3 *v = v3_open(vst3_path, 48000, 512, 2);
        CHECK(play_vst3(v, which ? &b : &a, input, 2, held, vl, vr), "VST3 twin");
        long d = first_difference(which ? bl : al, vl, n);
        CHECK(d < 0, "copy %d differs from a VST3 alone with the same settings at frame %ld", which + 1, d);
        if (!which) memcpy(first, vl, (size_t)n * 4);
        else deaf = first_difference(first, vl, n) < 0;
        v3_close(v);
    }
    free(first);
    CHECK(deaf || first_difference(al, bl, n) >= 0, "two copies with different settings sound the same");
    // A state loaded into one does not reach the other, and closing one leaves the other whole.
    CFDictionaryRef state = class_info(ra->u);
    CHECK(!set_class_info(rb->u, state) && stands(rb, continuous[0], 10), "state from the first into the second");
    set(ra, continuous[0], part(continuous[0], 55), 0);
    CHECK(stands(rb, continuous[0], 10), "an edit on the first moved the second");
    CFRelease(state);
    rig_free(ra);
    rb->feed = NULL; // the noise is used up: a constant from here
    CHECK(!rig_render(rb, bl, br, 64) && stands(rb, continuous[0], 10), "the second copy after the first closed");
    if (failures == before) printf("  two copies, rendered in turn: each equals a VST3 alone with its settings%s\n", deaf ? ". The settings of this plug-in change nothing that is heard, so that the two differ is not shown" : "");
    rig_free(rb);
    free(input); free(al); free(ar); free(bl); free(br); free(vl); free(vr);
}
// A plug-in that asks is told once when a unit begins and once when it ends, with
// the number it gave. A new rate in between is neither.
static void test_life(void) {
    int begun0 = atomic_load(&begun), ended0 = atomic_load(&ended), named0 = atomic_load(&named);
    Rig *a = rig_new(48000, 2, 512);
    if (atomic_load(&begun) == begun0) {
        if (asked_for_life) CHECK(0, "a unit began and the plug-in was not told");
        else printf("  not run: this plug-in does not ask when a unit begins and ends\n");
        rig_free(a);
        return;
    }
    uint64_t number_a = atomic_load(&last_begun);
    CHECK(atomic_load(&begun) == begun0 + 1, "one new unit, and the plug-in was told %d times", atomic_load(&begun) - begun0);
    CHECK(atomic_load(&named) == named0, "an Audio Unit knows no name of its host when it begins, and gave one");
    float l[64], r[64];
    AudioStreamBasicDescription f = format(96000, 2);
    for (int turn = 0; turn < 3; turn++) {
        OSStatus s = AudioUnitUninitialize(a->u);
        s |= AudioUnitSetProperty(a->u, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f);
        if (!instrument) s |= AudioUnitSetProperty(a->u, P(StreamFormat), kAudioUnitScope_Input, 0, &f, sizeof f);
        s |= AudioUnitInitialize(a->u);
        CHECK(!s && !rig_render(a, l, r, 64), "a new rate and a block after it");
    }
    CHECK(atomic_load(&begun) == begun0 + 1 && atomic_load(&ended) == ended0,
          "three new rates: the plug-in was told of %d units more and of %d ends", atomic_load(&begun) - begun0 - 1, atomic_load(&ended) - ended0);
    Rig *b = rig_new(44100, 2, 512);
    uint64_t number_b = atomic_load(&last_begun);
    CHECK(atomic_load(&begun) == begun0 + 2 && number_b != number_a, "a second unit beside the first");
    rig_free(a);
    CHECK(atomic_load(&ended) == ended0 + 1 && atomic_load(&last_ended) == number_a,
          "the first unit closed: %d ends, the last with the number %llu, its own is %llu", atomic_load(&ended) - ended0,
          (unsigned long long)atomic_load(&last_ended), (unsigned long long)number_a);
    CHECK(!rig_render(b, l, r, 64), "the second unit after the first closed");
    rig_free(b);
    CHECK(atomic_load(&ended) == ended0 + 2 && atomic_load(&last_ended) == number_b,
          "the second unit closed: %d ends, the last with the number %llu, its own is %llu", atomic_load(&ended) - ended0,
          (unsigned long long)atomic_load(&last_ended), (unsigned long long)number_b);
    if (!strcmp(test_name, "life")) printf("  two units: each began once with its own number, kept it over three new rates, and ended once with it\n");
}
// A render is held inside the unit while another thread stops or closes it.
typedef struct { atomic_int inside, go, returned; AudioUnit u; int dispose; } Latch;
static OSStatus hold(void *context, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *t, UInt32 bus, UInt32 n, AudioBufferList *io) {
    (void)t; (void)bus; (void)n; (void)io;
    Latch *l = context;
    if (*flags & kAudioUnitRenderAction_PreRender) {
        atomic_store(&l->inside, 1);
        while (!atomic_load(&l->go)) usleep(200);
    }
    return noErr;
}
static void *closer(void *context) {
    Latch *l = context;
    if (l->dispose) AudioComponentInstanceDispose(l->u);
    else AudioUnitUninitialize(l->u);
    atomic_store(&l->returned, 1);
    return NULL;
}
typedef struct { Rig *r; OSStatus status; float l[256], rr[256]; } Job;
static void *one_render(void *context) {
    Job *j = context;
    j->status = rig_render(j->r, j->l, j->rr, 256);
    return NULL;
}
static void test_close_during_render(void) {
    for (int dispose = 0; dispose < 2; dispose++) {
        Rig *r = rig_new(48000, 2, 512);
        Latch latch = {.u = r->u, .dispose = dispose};
        Job job = {.r = r};
        pthread_t renderer, other;
        if (instrument) MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0);
        // A late plug-in is silent at first: that time is played away, so that the held block has something to give.
        for (long gone = 0, late = frames_late(r->u, 48000); gone < late; gone += 256)
            CHECK(!rig_render(r, job.l, job.rr, 256), "a block before the held one was refused");
        CHECK(!AudioUnitAddRenderNotify(r->u, hold, &latch), "notify");
        pthread_create(&renderer, NULL, one_render, &job);
        while (!atomic_load(&latch.inside)) usleep(200);
        pthread_create(&other, NULL, closer, &latch);
        usleep(100000);
        int early = atomic_load(&latch.returned);
        CHECK(!early, "%s returned while a render was still inside the unit", dispose ? "close" : "stop");
        if (early) {
            // Let go now, the render would run on in memory that is given back, and this host
            // would fall over without a word. What was seen is the verdict.
            printf("FAILED: %d failure(s)\n", failures);
            fflush(NULL);
            _exit(1);
        }
        atomic_store(&latch.go, 1);
        pthread_join(renderer, NULL);
        pthread_join(other, NULL);
        CHECK(job.status == noErr, "the held render failed with %d", (int)job.status);
        double energy = 0;
        for (int i = 0; i < 256; i++) energy += fabs(job.l[i]);
        CHECK(notes_alone ? energy == 0 : energy > 0.01 && isfinite(energy), notes_alone ? "a unit for notes alone gave sound" : "the held render gave no sound");
        printf("  %s during a render: waited for it, the render finished whole\n", dispose ? "close" : "stop");
        if (!dispose) {
            CHECK(rig_render(r, job.l, job.rr, 64) == kAudioUnitErr_Uninitialized, "render after stop");
            AudioComponentInstanceDispose(r->u);
        }
        free(r);
    }
}
// Two control threads against a running render thread. The thread sanitizer is the judge.
typedef struct { Rig *r; atomic_int stop; atomic_long blocks; int bad; float places[101]; } Race;
static OSStatus nothing(void *c, AudioUnitRenderActionFlags *f, const AudioTimeStamp *t, UInt32 b, UInt32 n, AudioBufferList *io) {
    (void)c; (void)f; (void)t; (void)b; (void)n; (void)io;
    return noErr;
}
static void listener(void *c, AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s, AudioUnitElement e) {
    (void)u; (void)id; (void)s; (void)e;
    atomic_fetch_add((atomic_int *)c, 1);
}
static void *race_render(void *context) {
    Race *x = context;
    float l[64], rr[64];
    while (!atomic_load(&x->stop)) {
        OSStatus s = rig_render(x->r, l, rr, 64);
        if (s) x->bad++;
        for (int i = 0; i < 64; i++) if (!isfinite(l[i]) || fabsf(l[i]) > 1000) x->bad++;
        atomic_fetch_add(&x->blocks, 1);
    }
    return NULL;
}
static void *race_keys(void *context) {
    Race *x = context;
    for (int i = 0; i < 3000; i++) {
        if (instrument) MusicDeviceMIDIEvent(x->r->u, i & 1 ? 0x90 : 0x80, (UInt32)(i % 4 < 2 ? key_a : key_b), 100, (UInt32)(i % 64));
        set(x->r, continuous[0], x->places[i % 101], (UInt32)(i % 64));
        (void)get(x->r, continuous[0]);
    }
    return NULL;
}
// A host loads a state and right after it sends a change with a place inside
// the block, while blocks run. The change came later, so it has to hold.
typedef struct { Rig *r; atomic_bool stop; atomic_long blocks; } Running;
static void *keep_rendering(void *context) {
    Running *t = context;
    float l[64], r[64];
    while (!atomic_load(&t->stop)) {
        rig_render(t->r, l, r, 64);
        atomic_fetch_add(&t->blocks, 1);
    }
    return NULL;
}
static void test_change_after_load(void) {
    if (!continuous_count) { printf("  not run: this plug-in has only switches, and the check changes a knob\n"); return; }
    Running t = {.r = rig_new(48000, 2, 512)};
    Rig *r = t.r;
    AudioUnitParameterID id = continuous[0];
    float l[64], q[64], want = part(id, 50);
    r->feed = NULL;
    r->steady = 0.25f;
    CFDictionaryRef song[2];
    for (int s = 0; s < 2; s++) {
        set(r, id, part(id, s ? 90 : 20), 0);
        rig_render(r, l, q, 64);
        song[s] = class_info(r->u);
    }
    CHECK(song[0] && song[1], "no state to load");
    if (!song[0] || !song[1]) return;
    pthread_t thread;
    pthread_create(&thread, NULL, keep_rendering, &t);
    long tries = 0, lost = 0, refused = 0;
    // A second, and on a slow or busy machine longer: until there were enough tries.
    CFAbsoluteTime begun = CFAbsoluteTimeGetCurrent();
    for (double spent = 0; spent < 1 || (tries - refused < 500 && spent < 120); tries++) {
        set_class_info(r->u, song[tries % 2]);
        if (set(r, id, want, 5)) refused++; // the queue is full: nothing was promised
        else {
            long b = atomic_load(&t.blocks);
            while (atomic_load(&t.blocks) < b + 4) sched_yield();
            if (fabsf(get(r, id) - want) > 1e-4f * fabsf(want) + 1e-6f) lost++;
        }
        spent = CFAbsoluteTimeGetCurrent() - begun;
    }
    atomic_store(&t.stop, true);
    pthread_join(thread, NULL);
    CHECK(tries - refused >= 500, "only %ld tries in two minutes, %ld refused: too few to say anything", tries - refused, refused);
    CHECK(!lost, "%ld of %ld times a change sent right after a load was lost: the loaded state landed on top of it", lost, tries - refused);
    if (!lost) printf("  %ld times a load and right after it a change inside the block: the change held each time\n", tries - refused);
    CFRelease(song[0]); CFRelease(song[1]);
    rig_free(r);
}
static void test_threads(void) {
    Rig *r = rig_new(48000, 2, 512);
    Race race = {.r = r};
    // Asked of the VST3 before the threads start: they share the unit only.
    for (int i = 0; i <= 100; i++) race.places[i] = part(continuous[0], i);
    r->steady = 0.25f;
    atomic_int heard = 0;
    pthread_t renderer, keys;
    CHECK(!AudioUnitAddPropertyListener(r->u, P(PresentPreset), listener, &heard), "listener");
    pthread_create(&renderer, NULL, race_render, &race);
    pthread_create(&keys, NULL, race_keys, &race);
    int refused = 0;
    for (int i = 0; i < 1500; i++) {
        set(r, continuous[0], race.places[i % 100], 0);
        set(r, bypass_id, (float)(i & 1), 0);
        float v = get(r, continuous[0]);
        if (!(v >= race.places[0] && v <= race.places[100])) race.bad++;
        AudioUnitParameterEvent e = {.scope = G, .parameter = continuous[0], .eventType = kParameterEvent_Ramped,
                                     .eventValues.ramp = {i % 64, 200, race.places[0], race.places[100]}};
        AudioUnitScheduleParameters(r->u, &e, 1);
        CFDictionaryRef d = class_info(r->u);
        if (!d || set_class_info(r->u, d)) refused++;
        if (d) CFRelease(d);
        if (!instrument) {
            UInt32 on = (UInt32)(i & 1);
            AURenderCallbackStruct cb = {pull, r};
            AudioUnitSetProperty(r->u, P(BypassEffect), G, 0, &on, sizeof on);
            AudioUnitSetProperty(r->u, P(SetRenderCallback), kAudioUnitScope_Input, 0, &cb, sizeof cb);
        }
        AudioUnitAddRenderNotify(r->u, nothing, &race);
        AudioUnitRemoveRenderNotify(r->u, nothing, &race);
        if (i % 50 == 0) AudioUnitReset(r->u, G, 0);
        AUPreset preset = {-1, CFSTR("Race")};
        AudioUnitSetProperty(r->u, P(PresentPreset), G, 0, &preset, sizeof preset);
    }
    pthread_join(keys, NULL);
    while (atomic_load(&race.blocks) < 200) usleep(1000);
    atomic_store(&race.stop, 1);
    pthread_join(renderer, NULL);
    CHECK(!race.bad, "%d bad results while three threads worked on one unit", race.bad);
    CHECK(!refused, "%d of the unit's own states were refused", refused);
    CHECK(atomic_load(&heard) == 1500, "the property listener heard %d of 1500 changes", atomic_load(&heard));
    printf("  three threads on one unit: %ld blocks rendered beside 1500 rounds of edits, states and resets\n", atomic_load(&race.blocks));
    rig_free(r);
}
static void test_properties(void) {
    Rig *r = rig_new(48000, 2, 512);
    UInt32 size = 0, word = 0;
    Boolean writable = 0;
    CHECK(AudioUnitGetPropertyInfo(r->u, 0x7fff0001, G, 0, &size, &writable) == kAudioUnitErr_InvalidProperty, "unknown property");
    CHECK(AudioUnitGetPropertyInfo(r->u, P(ClassInfo), 9, 0, &size, &writable) == kAudioUnitErr_InvalidScope, "unknown scope");
    CHECK(AudioUnitGetPropertyInfo(r->u, P(StreamFormat), kAudioUnitScope_Output, 3, &size, &writable) == kAudioUnitErr_InvalidElement, "unknown element");
    size = 2;
    CHECK(AudioUnitGetProperty(r->u, P(MaximumFramesPerSlice), G, 0, &word, &size), "too little room for the answer");
    CHECK(AudioUnitSetProperty(r->u, P(ElementCount), G, 0, &word, sizeof word) == kAudioUnitErr_PropertyNotWritable, "writing a read-only property");
    size = sizeof word;
    CHECK(!AudioUnitGetProperty(r->u, P(ElementCount), kAudioUnitScope_Input, 0, &word, &size) && (word == (instrument ? 0u : 1u) || (!instrument && word == 2)), "inputs: %u", (unsigned)word);
    Float64 seconds = -1;
    size = sizeof seconds;
    CHECK(!AudioUnitGetProperty(r->u, P(Latency), G, 0, &seconds, &size) && fabs(seconds * 48000 - (double)v3_latency(told)) < 1e-6,
          "latency: %.9g seconds, the VST3 says %ld samples", seconds, v3_latency(told));
    size = sizeof seconds;
    CHECK(!AudioUnitGetProperty(r->u, P(TailTime), G, 0, &seconds, &size) && seconds >= 0 && seconds <= 86400, "tail %g", seconds);
    AUPreset preset = {-1, CFSTR("Morning take")}, back = {0, NULL};
    size = sizeof back;
    CHECK(!AudioUnitSetProperty(r->u, P(PresentPreset), G, 0, &preset, sizeof preset) &&
          !AudioUnitGetProperty(r->u, P(PresentPreset), G, 0, &back, &size) && back.presetName &&
          CFStringCompare(back.presetName, CFSTR("Morning take"), 0) == kCFCompareEqualTo, "the preset name comes back");
    if (back.presetName) CFRelease(back.presetName);
    CFDictionaryRef d = class_info(r->u);
    CFStringRef name = d ? CFDictionaryGetValue(d, CFSTR(kAUPresetNameKey)) : NULL;
    CHECK(name && CFStringCompare(name, CFSTR("Morning take"), 0) == kCFCompareEqualTo, "and is saved with the state");
    if (d) CFRelease(d);
    preset.presetNumber = 3;
    CHECK(AudioUnitSetProperty(r->u, P(PresentPreset), G, 0, &preset, sizeof preset), "a factory preset that does not exist");
    CHECK(AudioUnitReset(r->u, 9, 0) == kAudioUnitErr_InvalidScope && !AudioUnitReset(r->u, G, 0), "reset");
    rig_free(r);
}
// A key sent for frame k has to sound as in the VST3 with the same key at the same frame. It need
// not be the sound of frame 0 moved by k: the oscillators of many synths run on between keys.
static void test_keys(void) {
    if (!instrument) return;
    if (notes_alone) { printf("  not run: a unit for notes alone gives no sound. What it does with keys is in the check of notes\n"); return; }
    static const int spots[] = {1, 17, 255, 510, 511};
    static const int blocks[] = {512};
    double held[32];
    defaults(held);
    Rig *r = rig_new(48000, 2, 512);
    CHECK(!MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0), "key refused");
    long frames = 1024 + 512L * blocks_late(r); // two blocks of sound, however late it comes
    CHECK(heard_late(r, 0) > 0.01, "a key gives no sound");
    rig_free(r);
    float *l = calloc((size_t)frames * 4, sizeof *l), *rr = l + frames, *vl = rr + frames, *vr = vl + frames;
    int wrong = 0;
    for (int k = 0; k < 5; k++) {
        Key key = {spots[k], 0x90, key_a, 100};
        Score s = {.keys = &key, .key_count = 1, .frames = frames, .blocks = blocks, .block_count = 1};
        r = rig_new(48000, 2, 512);
        V3 *v = v3_open(vst3_path, 48000, 512, 2);
        CHECK(play_unit(r, &s, l, rr), "key refused");
        CHECK(play_vst3(v, &s, NULL, 2, held, vl, vr), "VST3 twin");
        rig_free(r);
        v3_close(v);
        long d = first_difference(l, vl, frames);
        if (d < 0) d = first_difference(rr, vr, frames);
        CHECK(d < 0, "a key for frame %d: the Audio Unit differs from the VST3 at frame %ld", spots[k], d);
        if (d >= 0) wrong++;
    }
    free(l);
    r = rig_new(48000, 2, 512);
    CHECK(MusicDeviceMIDIEvent(r->u, 0x90, 200, 100, 0) && MusicDeviceMIDIEvent(r->u, 0x10, 60, 100, 0), "broken MIDI");
    CHECK(!MusicDeviceMIDIEvent(r->u, 0xb0, 7, 100, 0), "a controller is taken and ignored");
    rig_free(r);
    printf("  key at 5 positions inside a block: every sample equal to the VST3 in %d cases\n", 5 - wrong);
}

// What the host sends after a Reset belongs to the time after it.
static void test_after_reset(void) {
    float l[512], rr[512];
    Rig *r = rig_new(48000, 2, 512);
    if (instrument) {
        CHECK(r && !rig_render(r, l, rr, 512) && !AudioUnitReset(r->u, G, 0), "a block and a Reset are refused");
        CHECK(!MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0), "key refused");
        double heard = heard_late(r, 0);
        CHECK(heard >= 0, "a block after Reset is refused");
        CHECK(notes_alone ? heard == 0 : heard > 0.01, notes_alone ? "a unit for notes alone gives sound" : "a key sent after Reset gives no sound");
        // And a key from before the Reset is gone, also where its sound was still on the way out.
        rig_free(r);
        r = rig_new(48000, 2, 512);
        CHECK(r && !MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0) && !AudioUnitReset(r->u, G, 0), "a key and a Reset are refused");
        heard = heard_late(r, 0);
        CHECK(heard >= 0, "a block after Reset is refused");
        CHECK(heard == 0, "a key sent before Reset still sounds after it");
        // A key that sounded before the Reset: what of it was still waiting to come out is gone too.
        rig_free(r);
        r = rig_new(48000, 2, 512);
        CHECK(r && !MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0) && !rig_render(r, l, rr, 512), "a key and its block are refused");
        CHECK(!MusicDeviceMIDIEvent(r->u, 0x80, (UInt32)key_a, 0, 0) && !rig_render(r, l, rr, 512) && !AudioUnitReset(r->u, G, 0), "its end, a block and a Reset are refused");
        int waits = blocks_late(r);
        if (waits) {
            heard = heard_late(r, 0);
            CHECK(heard >= 0, "a block after Reset is refused");
            CHECK(heard == 0, "sound of a late unit that was on its way out before Reset comes out after it");
        }
        if (failures == 0 && notes_alone) printf("  Reset, key, block: silence, as from a unit for notes alone at any time\n");
        else if (failures == 0) printf("  Reset, key, block: sound. Key, Reset, block: silence\n");
    } else {
        AudioUnitParameterID id = continuous[0];
        rig_render(r, l, rr, 512);
        AudioUnitReset(r->u, G, 0);
        set(r, id, part(id, 80), 100);
        rig_render(r, l, rr, 512);
        CHECK(stands(r, id, 80), "a change at frame 100 sent after Reset is lost: the control shows %g", get(r, id));
        if (stands(r, id, 80)) printf("  Reset, change at frame 100, block: the control shows %g\n", get(r, id));
    }
    rig_free(r);
}
// A refused block is a reset for a plug-in that hears notes: the end of a key may have gone with it.
static void test_refused(void) {
    if (!instrument) { printf("  not run: a plug-in that hears no notes loses none\n"); return; }
    enum { MOST = 512, OVER = MOST + 1 };
    static float a[2][OVER], b[2][OVER];
    Rig *r = rig_new(48000, 2, MOST), *fresh = rig_new(48000, 2, MOST);
    CHECK(r && fresh, "no unit");
    if (!r || !fresh) { rig_free(r); rig_free(fresh); return; }
    CHECK(!MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0), "key refused");
    for (int i = 0; i < 4; i++) CHECK(!rig_render(r, a[0], a[1], MOST), "a good block is refused");
    for (int i = 0; i < 3; i++) { // the first brings the release, more follow
        if (!i) CHECK(!MusicDeviceMIDIEvent(r->u, 0x80, (UInt32)key_a, 0, 0), "release refused");
        CHECK(rig_render(r, a[0], a[1], OVER) == kAudioUnitErr_TooManyFramesToProcess, "%d frames were taken", OVER);
    }
    for (int i = 0; i < 24; i++) { // a release that comes after all, and later a new note
        if (i == 2) CHECK(!MusicDeviceMIDIEvent(r->u, 0x80, (UInt32)key_a, 0, 0), "release refused");
        if (i == 12) CHECK(!MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0) && !MusicDeviceMIDIEvent(fresh->u, 0x90, (UInt32)key_a, 100, 0), "key refused");
        CHECK(!rig_render(r, a[0], a[1], MOST) && !rig_render(fresh, b[0], b[1], MOST), "a good block is refused");
        CHECK(!memcmp(a, b, sizeof a), "after a refused block, in block %d, it does not sound like a fresh one", i);
    }
    rig_free(r); rig_free(fresh);
    // The same with a pause after the refused block, in which the host calls nothing but two empty blocks, no
    // Reset and no stop: the clearing is still owed, comes with the next block that has frames, and comes once.
    // A key sent in the pause belongs to the time after it and sounds on through the blocks that follow.
    r = rig_new(48000, 2, MOST); fresh = rig_new(48000, 2, MOST);
    CHECK(r && fresh, "no unit");
    if (!r || !fresh) { rig_free(r); rig_free(fresh); return; }
    CHECK(!MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0), "key refused");
    for (int i = 0; i < 4; i++) CHECK(!rig_render(r, a[0], a[1], MOST), "a good block is refused");
    CHECK(!MusicDeviceMIDIEvent(r->u, 0x80, (UInt32)key_a, 0, 0), "release refused");
    CHECK(rig_render(r, a[0], a[1], OVER) == kAudioUnitErr_TooManyFramesToProcess, "%d frames were taken", OVER);
    usleep(50000);
    CHECK(!rig_render(r, a[0], a[1], 0) && !rig_render(r, a[0], a[1], 0), "an empty block is refused");
    usleep(50000);
    CHECK(!MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_b, 100, 0) && !MusicDeviceMIDIEvent(fresh->u, 0x90, (UInt32)key_b, 100, 0), "key refused");
    for (int i = 0; i < 12; i++) {
        CHECK(!rig_render(r, a[0], a[1], MOST) && !rig_render(fresh, b[0], b[1], MOST), "a good block is refused");
        CHECK(!memcmp(a, b, sizeof a), "a refused block, a pause, a key: in block %d after them it does not sound like a fresh one with that key", i);
    }
    if (failures == 0) printf("  a release lost in a refused block: from the next one on it sounds like a fresh unit, also after a pause, and a key sent in the pause sounds on\n");
    rig_free(r); rig_free(fresh);
}
// A preset wins over a change that was still waiting for its frame when the preset came.
static void test_preset_order(void) {
    if (!continuous_count) return;
    float l[512], rr[512];
    AudioUnitParameterID id = continuous[0];
    Rig *r = rig_new(48000, 2, 512);
    set(r, id, part(id, 30), 0);
    rig_render(r, l, rr, 512);
    CFDictionaryRef saved = class_info(r->u);
    set(r, id, part(id, 90), 100);
    CHECK(!set_class_info(r->u, saved), "state refused");
    CFRelease(saved);
    rig_render(r, l, rr, 512);
    CHECK(stands(r, id, 30), "a waiting change overrides a preset loaded after it: the control shows %g, the preset says %g", get(r, id), part(id, 30));
    // The other way round the change wins: it was sent after the preset.
    saved = class_info(r->u);
    set_class_info(r->u, saved);
    CFRelease(saved);
    set(r, id, part(id, 70), 100);
    rig_render(r, l, rr, 512);
    CHECK(stands(r, id, 70), "a change sent after a preset is lost: the control shows %g", get(r, id));
    if (stands(r, id, 70)) printf("  change then preset: the preset holds. Preset then change: the change holds\n");
    rig_free(r);
}
// What is left four seconds after some keys were pressed at a frame and released in the ordinary
// way. A deep kick or a cymbal rings on by design, and then no message can be heard to end it.
static double rest(int first, int count, UInt32 frame) {
    float l[512], rr[512];
    double sum = 0;
    Rig *r = rig_new(48000, 2, 512);
    for (int k = 0; k < count; k++) MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)(first + k), 100, frame);
    rig_render(r, l, rr, 512);
    for (int k = 0; k < count; k++) MusicDeviceMIDIEvent(r->u, 0x80, (UInt32)(first + k), 0, 0);
    for (int block = 0; block < 400; block++) rig_render(r, l, rr, 512);
    for (int i = 0; i < 512; i++) sum += fabs(l[i]);
    rig_free(r);
    return sum;
}
// A host that stops says "all notes off". The keys have to let go.
static void test_notes_off(void) {
    if (!instrument) return;
    static float l[512], rr[512];
    for (int controller = 120; controller <= 123; controller += 3) {
        Rig *r = rig_new(48000, 2, 512);
        Rig *held = rig_new(48000, 2, 512);
        MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_a, 100, 0);
        MusicDeviceMIDIEvent(held->u, 0x90, (UInt32)key_a, 100, 0);
        rig_render(r, l, rr, 512);
        rig_render(held, l, rr, 512);
        CHECK(!MusicDeviceMIDIEvent(r->u, 0xb0, (UInt32)controller, 0, 0), "controller %d refused", controller);
        double after = 0, still = 0;
        for (int block = 0; block < 400; block++) {
            rig_render(r, l, rr, 512);
            if (block == 399) for (int i = 0; i < 512; i++) after += fabs(l[i]);
            rig_render(held, l, rr, 512);
            if (block == 399) for (int i = 0; i < 512; i++) still += fabs(l[i]);
        }
        if (still > 0.001 && rest(key_a, 1, 0) >= still / 100)
            printf("  not run: a released key rings on for four seconds, controller %d shows nothing here\n", controller);
        else if (still > 0.001) CHECK(after < still / 100, "controller %d: the key still sounds four seconds later (%g, held key %g)", controller, after, still);
        else printf("  not run: a held key has faded by itself after four seconds, controller %d shows nothing here\n", controller);
        rig_free(r);
        rig_free(held);
    }
}
// A panic button sends "all sound off" and "all notes off" on all sixteen channels at once.
// None of it may be refused, and a key pressed right after it has to sound.
static void test_panic(void) {
    if (!instrument) return;
    if (notes_alone) { printf("  not run: a unit for notes alone gives no sound. What it does with keys is in the check of notes\n"); return; }
    static float l[512], rr[512];
    Rig *r = rig_new(48000, 2, 512);
    for (UInt32 key = 40; key < 48; key++) MusicDeviceMIDIEvent(r->u, 0x90, key, 100, 0);
    rig_render(r, l, rr, 512);
    int refused = 0;
    for (UInt32 round = 0; round < 3; round++) // three times in a row, as an impatient hand does
        for (UInt32 channel = 0; channel < 16; channel++)
            for (UInt32 controller = 120; controller <= 123; controller += 3)
                refused += MusicDeviceMIDIEvent(r->u, 0xb0 | channel, controller, 0, 0) != noErr;
    CHECK(refused == 0, "%d of 96 panic messages refused", refused);
    CHECK(!MusicDeviceMIDIEvent(r->u, 0x90, (UInt32)key_b, 100, 100), "the key after a panic is refused");
    rig_render(r, l, rr, 512);
    for (int block = 0; block < 400; block++) rig_render(r, l, rr, 512);
    // Beside it: a unit that only ever got the new key, at the same frame.
    static float bl[512], br[512];
    Rig *alone = rig_new(48000, 2, 512);
    rig_render(alone, bl, br, 512);
    MusicDeviceMIDIEvent(alone->u, 0x90, (UInt32)key_b, 100, 100);
    for (int block = 0; block < 401; block++) rig_render(alone, bl, br, 512);
    double after = 0, only = 0;
    for (int i = 0; i < 512; i++) { after += fabs(l[i]); only += fabs(bl[i]); }
    if (only > 0.001 && rest(40, 8, 0) >= only / 100)
        printf("  not run: released keys ring on for four seconds, so who still sounds after a panic cannot be heard\n");
    else if (only > 0.001) {
        CHECK(after > only / 2 && after < only * 2, "four seconds after a panic and one new key: %g, a unit with only that key: %g", after, only);
        if (after > only / 2 && after < only * 2) printf("  panic on 16 channels three times, then one key: nothing refused, only that key sounds\n");
    } else printf("  not run: a held key has faded by itself after four seconds, so who still sounds after a panic cannot be heard\n");
    rig_free(alone);
    // A key the host has sent for a later frame of the block is pressed after the panic, and the next one lets it go.
    Rig *late = rig_new(48000, 2, 512);
    MusicDeviceMIDIEvent(late->u, 0x90, (UInt32)key_a, 100, 300);
    MusicDeviceMIDIEvent(late->u, 0xb0, 123, 0, 0);
    CHECK(heard_late(late, 300) > 0.01, "a key at frame 300 is silent because of all notes off at frame 0");
    MusicDeviceMIDIEvent(late->u, 0xb0, 123, 0, 0);
    Rig *held = rig_new(48000, 2, 512);
    MusicDeviceMIDIEvent(held->u, 0x90, (UInt32)key_a, 100, 300);
    rig_render(held, bl, br, 512);
    for (int block = 0; block < 400; block++) { rig_render(late, l, rr, 512); rig_render(held, bl, br, 512); }
    double let_go = 0, still = 0;
    for (int i = 0; i < 512; i++) { let_go += fabs(l[i]); still += fabs(bl[i]); }
    if (still > 0.001 && rest(key_a, 1, 300) >= still / 100)
        printf("  not run: a released key rings on for four seconds, so the all notes off after it cannot be heard\n");
    else if (still > 0.001) CHECK(let_go < still / 100, "a key pressed after an earlier all notes off is not let go by the next one (%g, held %g)", let_go, still);
    rig_free(held);
    rig_free(late);
    rig_free(r);
}
// ---- Listeners that come and go ----
// A listener takes another one off the list, as a host does when it closes a
// view, and frees what that one hung on: the one that is off is not called.
typedef struct { void *other; int calls; } Remover;
static int off_list_calls;
static void off_list(void *c, AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s, AudioUnitElement e) {
    (void)c; (void)u; (void)id; (void)s; (void)e;
    off_list_calls++;
}
static void removes(void *c, AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s, AudioUnitElement e) {
    (void)s; (void)e;
    Remover *h = c;
    h->calls++;
    if (h->other) { AudioUnitRemovePropertyListenerWithUserData(u, id, off_list, h->other); free(h->other); h->other = NULL; }
}
static void test_listeners(void) {
    float l[64], rr[64];
    Rig *r = rig_new(48000, 2, 64);
    CHECK(r, "no unit");
    if (!r) return;
    rig_render(r, l, rr, 64);
    CFDictionaryRef song = class_info(r->u);
    CHECK(song, "no state");
    if (!song) { rig_free(r); return; }
    Remover remover = {.other = calloc(1, sizeof(int))};
    CHECK(!AudioUnitAddPropertyListener(r->u, P(ClassInfo), removes, &remover) && !AudioUnitAddPropertyListener(r->u, P(ClassInfo), off_list, remover.other), "listeners");
    off_list_calls = 0;
    CHECK(!set_class_info(r->u, song), "the song was refused");
    CHECK(remover.calls == 1, "at a load the first listener heard %d times, not once", remover.calls);
    CHECK(off_list_calls == 0, "a load called a listener that was off the list, %d times", off_list_calls);
    // Hung on again, it hears again.
    void *again = calloc(1, sizeof(int));
    CHECK(!AudioUnitAddPropertyListener(r->u, P(ClassInfo), off_list, again), "listener");
    CHECK(!set_class_info(r->u, song), "the song was refused");
    CHECK(remover.calls == 2 && off_list_calls == 1, "a listener hung on again: the first heard %d times and it %d, not 2 and 1", remover.calls, off_list_calls);
    AudioUnitRemovePropertyListenerWithUserData(r->u, P(ClassInfo), off_list, again);
    free(again);
    CFRelease(song);
    rig_free(r);
}
// How late the sound comes out. The unit says seconds; times the rate that is the
// whole number the plug-in names and the VST3 passes on. Switched off, an effect
// has to be late by exactly that number, or the track jumps when Bypass is pressed.
static void late_heard(void *c, AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s, AudioUnitElement e) {
    (void)u; (void)s; (void)e;
    if (id == P(Latency)) ++*(int *)c;
}
// ---- A second input ----
// What a host does with input 1 of an effect that asks for one. The sound is looked at only for the plug-in
// of tests/side, which gives back what it hears there and nothing else, and 7 and -7 while nothing is there.
enum { SIDE_MOST = 512 };
typedef struct {
    const float *left, *right; // what the second input carries
    size_t at;
    long calls, wrong_bus;
    OSStatus answer;
    float own[2][SIDE_MOST]; // a host that brings its own buffers puts them in here
    bool brings;
    int gives; // so many channels only, and it says so; 0 for all
} Beside;
static OSStatus pull_beside(void *context, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *time, UInt32 bus,
                            UInt32 frames, AudioBufferList *io) {
    (void)flags; (void)time;
    Beside *b = context;
    b->calls++;
    if (bus != 1) b->wrong_bus++;
    if (b->answer) return b->answer;
    if (b->gives) io->mNumberBuffers = (UInt32)b->gives;
    for (UInt32 k = 0; k < io->mNumberBuffers; k++) {
        if (b->brings) { io->mBuffers[k].mData = b->own[k]; io->mBuffers[k].mDataByteSize = frames * 4; }
        float *dst = io->mBuffers[k].mData;
        if (!dst) return kAudioUnitErr_InvalidParameter;
        memcpy(dst, (k ? b->right : b->left) + b->at, frames * 4);
    }
    b->at += frames;
    return noErr;
}
// A unit with both inputs set up; the second with `channels` channels, at `side_rate`, and its own buffers or the unit's.
static AudioUnit side_unit(Rig *main_in, Beside *b, int channels, double side_rate, bool brings, OSStatus *switched_on) {
    AudioUnit u;
    if (AudioComponentInstanceNew(component, &u)) return NULL;
    AudioStreamBasicDescription f = format(48000, 2), g = format(side_rate, channels);
    UInt32 frames = SIDE_MOST, no = 0;
    AURenderCallbackStruct cb = {pull, main_in}, sc = {pull_beside, b};
    OSStatus s = AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f);
    s |= AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Input, 0, &f, sizeof f);
    s |= AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Input, 1, &g, sizeof g);
    s |= AudioUnitSetProperty(u, P(SetRenderCallback), kAudioUnitScope_Input, 0, &cb, sizeof cb);
    if (b) s |= AudioUnitSetProperty(u, P(SetRenderCallback), kAudioUnitScope_Input, 1, &sc, sizeof sc);
    if (brings) s |= AudioUnitSetProperty(u, P(ShouldAllocateBuffer), kAudioUnitScope_Input, 1, &no, sizeof no);
    s |= AudioUnitSetProperty(u, P(MaximumFramesPerSlice), G, 0, &frames, sizeof frames);
    if (b) b->brings = brings;
    if (s) { AudioComponentInstanceDispose(u); return NULL; }
    *switched_on = AudioUnitInitialize(u);
    return u;
}
static OSStatus side_render(AudioUnit u, double *time, float *left, float *right, UInt32 frames) {
    struct { AudioBufferList list; AudioBuffer second; } io = {.list.mNumberBuffers = 2};
    io.list.mBuffers[0] = (AudioBuffer){1, frames * 4, left};
    io.list.mBuffers[1] = (AudioBuffer){1, frames * 4, right};
    AudioTimeStamp t = {.mSampleTime = *time, .mFlags = kAudioTimeStampSampleTimeValid};
    AudioUnitRenderActionFlags flags = 0;
    *time += frames;
    return AudioUnitRender(u, &flags, &t, 0, frames, &io.list);
}
static bool level(const float *l, const float *r, UInt32 n, float left, float right) {
    for (UInt32 i = 0; i < n; i++) if (l[i] != left || r[i] != right) return false;
    return true;
}
static void test_side(void) {
    Rig feed = {.steady = 0.25f}; // the first input: a constant, which the plug-in of tests/side does not give back
    UInt32 count = 0, size = sizeof count;
    OSStatus on = -1;
    AudioUnit plain = side_unit(&feed, NULL, 2, 48000, false, &on);
    if (!plain) { // one input, or none
        Rig *r = rig_new(48000, 2, 512);
        AudioStreamBasicDescription f = format(48000, 2);
        CHECK(r && !AudioUnitGetProperty(r->u, P(ElementCount), kAudioUnitScope_Input, 0, &count, &size) && count == (instrument ? 0u : 1u), "inputs: %u", (unsigned)count);
        CHECK(r && AudioUnitSetProperty(r->u, P(StreamFormat), kAudioUnitScope_Input, 1, &f, sizeof f) == kAudioUnitErr_InvalidElement, "a format for an input that is not there was taken");
        printf("  not run: this plug-in did not ask for a second input, and the unit has none\n");
        rig_free(r);
        return;
    }
    // What the host is told about it.
    CFStringRef name = NULL;
    AudioStreamBasicDescription seen = {0}, third = format(48000, 2);
    size = sizeof count;
    CHECK(!AudioUnitGetProperty(plain, P(ElementCount), kAudioUnitScope_Input, 0, &count, &size) && count == 2, "inputs: %u", (unsigned)count);
    size = sizeof name;
    CHECK(!AudioUnitGetProperty(plain, P(ElementName), kAudioUnitScope_Input, 1, &name, &size) && name && CFEqual(name, CFSTR("Sidechain")), "the second input is not called Sidechain");
    if (name) CFRelease(name);
    name = NULL; size = sizeof name;
    CHECK(!AudioUnitGetProperty(plain, P(ElementName), kAudioUnitScope_Input, 0, &name, &size) && name && CFEqual(name, CFSTR("Input")), "the first input is not called Input");
    if (name) CFRelease(name);
    size = sizeof seen;
    CHECK(!AudioUnitGetProperty(plain, P(StreamFormat), kAudioUnitScope_Input, 1, &seen, &size) && seen.mSampleRate == 48000 && seen.mChannelsPerFrame == 2, "the format of the second input: %.0f Hz, %u channels", seen.mSampleRate, (unsigned)seen.mChannelsPerFrame);
    CHECK(AudioUnitSetProperty(plain, P(StreamFormat), kAudioUnitScope_Input, 2, &third, sizeof third) == kAudioUnitErr_InvalidElement, "a third input was taken");
    CHECK(on == noErr, "with nothing connected to the second input the unit is not switched on: %d", (int)on);
    // Is it the plug-in that gives back what it hears? Nothing connected: 7 and -7.
    float l[SIDE_MOST], r[SIDE_MOST];
    double time = 0;
    bool listener = !on && !side_render(plain, &time, l, r, 64) && level(l, r, 64, 7, -7);
    AudioComponentInstanceDispose(plain);
    // Another rate than the output's is not switched on, and three channels are not taken.
    Beside b = {0};
    AudioUnit odd = side_unit(&feed, &b, 2, 44100, false, &on);
    CHECK(odd && on != noErr, "a second input at 44100 Hz beside sound at 48000 Hz was switched on");
    if (odd) AudioComponentInstanceDispose(odd);
    CHECK(!side_unit(&feed, &b, 3, 48000, false, &on), "a second input with three channels was taken");
    if (!listener) {
        // Any other plug-in: how loud its sound is with the second input loud, against silent but connected.
        // A sentence, not a verdict: what a plug-in does with that input is its own business.
        static float full[SIDE_MOST], none[SIDE_MOST];
        double heard[2] = {0, 0};
        for (int i = 0; i < SIDE_MOST; i++) full[i] = i % 2 ? 0.9f : -0.9f;
        for (int loud = 0; loud < 2; loud++) {
            b = (Beside){.left = loud ? full : none, .right = loud ? full : none};
            AudioUnit u = side_unit(&feed, &b, 2, 48000, false, &on);
            CHECK(u && !on, "no unit with both inputs connected");
            time = 0;
            for (int k = 0; u && !on && k < 16; k++) {
                b.at = 0;
                CHECK(!side_render(u, &time, l, r, SIDE_MOST), "a block with both inputs was refused");
                if (k >= 8) for (int i = 0; i < SIDE_MOST; i++) heard[loud] += fabs(l[i]) + fabs(r[i]);
            }
            if (u) AudioComponentInstanceDispose(u);
        }
        printf("  two inputs, the second called Sidechain. With it loud the sound is %.3f times as loud as with it silent\n", heard[0] > 0 ? heard[1] / heard[0] : -1.0);
        printf("  not run: only the plug-in of tests/side gives back what it hears there, sample for sample\n");
        return;
    }
    float *noisy = noise(8 * SIDE_MOST), *sl = calloc(8 * SIDE_MOST, 4), *sr = calloc(8 * SIDE_MOST, 4);
    for (long i = 0; i < 8 * SIDE_MOST; i++) { sl[i] = noisy[2 * i]; sr[i] = noisy[2 * i + 1]; }
    static const UInt32 sizes[] = {64, 1, 512, 17, 333};
    for (int brings = 0; brings < 2; brings++) {
        const char *who = brings ? "the host's buffers" : "the unit's buffers";
        b = (Beside){.left = sl, .right = sr};
        AudioUnit u = side_unit(&feed, &b, 2, 48000, brings, &on);
        CHECK(u && !on, "%s: no unit", who);
        if (!u || on) { if (u) AudioComponentInstanceDispose(u); continue; }
        time = 0;
        for (int k = 0; k < 5; k++) {
            UInt32 n = sizes[k];
            size_t was = b.at;
            long calls = b.calls;
            CHECK(!side_render(u, &time, l, r, n) && !memcmp(l, sl + was, n * 4) && !memcmp(r, sr + was, n * 4), "%s, %u frames: it does not hear the second input", who, (unsigned)n);
            CHECK(b.calls == calls + 1 && !b.wrong_bus, "%s: the second input was asked %ld times in a block, %ld times with another number than 1", who, b.calls - calls, b.wrong_bus);
            // The host says for one block that nothing is connected: nothing old is heard.
            b.answer = kAudioUnitErr_NoConnection;
            CHECK(!side_render(u, &time, l, r, n) && level(l, r, n, 7, -7), "%s, %u frames: the host said that nothing is connected, and something old is heard", who, (unsigned)n);
            b.answer = noErr;
        }
        // Taken away for good, and connected again.
        AURenderCallbackStruct none = {NULL, NULL}, again = {pull_beside, &b};
        CHECK(!AudioUnitSetProperty(u, P(SetRenderCallback), kAudioUnitScope_Input, 1, &none, sizeof none), "taking the second input away was refused");
        CHECK(!side_render(u, &time, l, r, 64) && level(l, r, 64, 7, -7), "%s: the second input was taken away, and something old is heard", who);
        CHECK(!AudioUnitSetProperty(u, P(SetRenderCallback), kAudioUnitScope_Input, 1, &again, sizeof again), "connecting the second input again was refused");
        size_t was = b.at;
        CHECK(!side_render(u, &time, l, r, 64) && !memcmp(l, sl + was, 64 * 4) && !memcmp(r, sr + was, 64 * 4), "%s: connected again, it does not hear the second input", who);
        // One channel given where two were agreed: the other is silence, not what was there a block ago.
        was = b.at;
        b.gives = 1;
        float other = 0;
        CHECK(!side_render(u, &time, l, r, 64) && !memcmp(l, sl + was, 64 * 4), "%s: a host that gives one channel of two is not heard", who);
        for (int i = 0; i < 64; i++) other = fmaxf(other, fabsf(r[i]));
        CHECK(other == 0, "%s: one channel given where two were agreed, and the other is %g, not silence", who, (double)other);
        b.gives = 0;
        // An error of the second input is the block's error, as with the first.
        b.answer = kAudioUnitErr_InvalidParameter;
        CHECK(side_render(u, &time, l, r, 64) == kAudioUnitErr_InvalidParameter, "%s: an error of the second input was swallowed", who);
        b.answer = noErr;
        // What is no number is silence, and its neighbour is untouched.
        float *bl = malloc(64 * 4), *br = malloc(64 * 4);
        memcpy(bl, sl, 64 * 4); memcpy(br, sr, 64 * 4);
        bl[3] = NAN; br[5] = INFINITY; bl[7] = -INFINITY; br[9] = 2000;
        b.left = bl; b.right = br; b.at = 0;
        CHECK(!side_render(u, &time, l, r, 64) && l[3] == 0 && r[5] == 0 && l[7] == 0 && r[9] == 0 && l[4] == bl[4] && r[3] == br[3], "%s: what is no number, or no possible level, gets in", who);
        free(bl); free(br);
        AudioComponentInstanceDispose(u);
    }
    // A host that never looked at the second input: its rate is still the 44100 Hz of a fresh unit. The unit is
    // switched on all the same, and what is connected there later at that other rate is not heard, nor asked.
    Rig *bare = rig_new(48000, 2, 512);
    b = (Beside){.left = sl, .right = sr};
    AURenderCallbackStruct later = {pull_beside, &b};
    CHECK(bare && !rig_render(bare, l, r, 64) && level(l, r, 64, 7, -7), "a host that set up one input only: no unit, or something is heard beside it");
    if (bare) {
        CHECK(!AudioUnitSetProperty(bare->u, P(SetRenderCallback), kAudioUnitScope_Input, 1, &later, sizeof later), "connecting later was refused");
        CHECK(!rig_render(bare, l, r, 64) && level(l, r, 64, 7, -7) && !b.calls, "a second input at another rate, connected later, is heard or asked (%ld times)", b.calls);
    }
    rig_free(bare);
    // One channel is given on both sides.
    b = (Beside){.left = sl, .right = sr};
    AudioUnit mono = side_unit(&feed, &b, 1, 48000, false, &on);
    CHECK(mono && !on, "a second input with one channel was not taken");
    if (mono && !on) {
        time = 0;
        CHECK(!side_render(mono, &time, l, r, 333) && !memcmp(l, sl, 333 * 4) && !memcmp(r, sl, 333 * 4), "one channel is not given on both sides");
    }
    if (mono) AudioComponentInstanceDispose(mono);
    printf("  two inputs, the second called Sidechain: heard sample for sample in blocks of 64, 1, 512, 17 and 333, from the unit's buffers and the host's;\n"
           "  not connected, taken away, refused for one block, or one channel short: nothing old is heard; one channel on both sides; no number becomes silence\n");
    free(noisy); free(sl); free(sr);
}
// ---- The song ----
// What a host answers when a unit asks where its song stands. The answers are looked at only for the plug-in
// of tests/song: its knob chooses beat, tempo, bar, meter or "plays"; left is the number, right 1 if it was said.
typedef struct {
    bool beat_there, bar_there, state_there; // the host answers that question, or says it cannot
    Float64 beat, tempo, bar, frame;
    Float32 upper;
    UInt32 lower;
    Boolean plays, records;
    long asked;
} Song;
static OSStatus song_beat(void *context, Float64 *beat, Float64 *tempo) {
    Song *s = context;
    s->asked++;
    if (!s->beat_there) return kAudioUnitErr_CannotDoInCurrentContext;
    if (beat) *beat = s->beat;
    if (tempo) *tempo = s->tempo;
    return noErr;
}
static OSStatus song_bar(void *context, UInt32 *to_next, Float32 *upper, UInt32 *lower, Float64 *bar) {
    Song *s = context;
    s->asked++;
    if (!s->bar_there) return kAudioUnitErr_CannotDoInCurrentContext;
    if (to_next) *to_next = 0;
    if (upper) *upper = s->upper;
    if (lower) *lower = s->lower;
    if (bar) *bar = s->bar;
    return noErr;
}
static OSStatus song_state2(void *context, Boolean *plays, Boolean *records, Boolean *changed, Float64 *frame, Boolean *cycles, Float64 *from, Float64 *to) {
    Song *s = context;
    s->asked++;
    if (!s->state_there) return kAudioUnitErr_CannotDoInCurrentContext;
    if (plays) *plays = s->plays;
    if (records) *records = s->records;
    if (changed) *changed = 0;
    if (frame) *frame = s->frame;
    if (cycles) *cycles = 0;
    if (from) *from = 0;
    if (to) *to = 0;
    return noErr;
}
static OSStatus song_state(void *context, Boolean *plays, Boolean *changed, Float64 *frame, Boolean *cycles, Float64 *from, Float64 *to) {
    return song_state2(context, plays, NULL, changed, frame, cycles, from, to);
}
enum { SAY_BEAT, SAY_TEMPO, SAY_BAR, SAY_METER, SAY_PLAYS, SONG_N = 256 };
static float song_l[SONG_N], song_r[SONG_N];
// The knob glides to a new value in the kit, so the first block after a turn is thrown away.
static bool song_ask(Rig *r, int what) {
    if (set(r, continuous[0], part(continuous[0], 25 * what), 0) || rig_render(r, song_l, song_r, SONG_N)) return false;
    return !rig_render(r, song_l, song_r, SONG_N);
}
static bool says(double value, int said) {
    for (int i = 0; i < SONG_N; i++) if (song_l[i] != (float)value || song_r[i] != said) return false;
    return true;
}
static void test_song(void) {
    if (instrument || !continuous_count) { printf("  not run: an instrument gets the song with its notes, as before\n"); return; }
    Rig *r = rig_new(48000, 2, 512);
    Song s = {.beat_there = true, .bar_there = true, .state_there = true, .beat = 2, .tempo = 97.5, .bar = -4, .frame = 4800, .upper = 7, .lower = 8, .plays = 1};
    HostCallbackInfo all = {&s, song_beat, song_bar, song_state, song_state2}, none = {0};
    CHECK(r, "no unit");
    if (!r) return;
    // Before the host gave anything to ask with: nothing is said.
    bool before = song_ask(r, SAY_TEMPO) && says(0, 0);
    CHECK(!AudioUnitSetProperty(r->u, P(HostCallbacks), G, 0, &all, sizeof all), "the host's questions about its song were refused");
    UInt32 size = sizeof all;
    Boolean writable = 0;
    CHECK(!AudioUnitGetPropertyInfo(r->u, P(HostCallbacks), G, 0, &size, &writable) && writable && size == sizeof all, "the property for the song's questions: %u bytes, writable %d", (unsigned)size, writable);
    bool teller = song_ask(r, SAY_TEMPO) && says(97.5, 1);
    if (!teller) {
        // Whoever did not ask for the song costs the host no questions.
        CHECK(!s.asked, "this plug-in did not ask for the song, and the host was asked %ld times", s.asked);
        printf("  the host's questions are taken, and never asked. Not run: only the plug-in of tests/song says what it hears of the song\n");
        rig_free(r);
        return;
    }
    CHECK(before, "before the host gave its questions something was said of the song");
    // Each question once in a block.
    long asked = s.asked;
    CHECK(!rig_render(r, song_l, song_r, SONG_N) && s.asked == asked + 3, "one block asked the host %ld times, not 3", s.asked - asked);
    // The beat moves on with every sample, from the number of this very block: another tempo, and each block a jump.
    for (int k = 0; k < 4; k++) {
        s.beat = 1.5 + k * 3; s.tempo = k == 2 ? 180 : 90;
        CHECK(song_ask(r, SAY_BEAT), "a block was refused");
        long wrong = -1;
        for (int i = 0; i < SONG_N && wrong < 0; i++) if (song_l[i] != (float)(s.beat + i * s.tempo / (60 * 48000.)) || song_r[i] != 1) wrong = i;
        CHECK(wrong < 0, "block %d, sample %ld: beat %.9g, said %g", k, wrong, song_l[wrong < 0 ? 0 : wrong], song_r[wrong < 0 ? 0 : wrong]);
    }
    s.beat = 2; s.tempo = 90;
    CHECK(song_ask(r, SAY_TEMPO) && says(90, 1), "the tempo is %g", song_l[0]);
    CHECK(song_ask(r, SAY_BAR) && says(-4, 1), "the bar began at %g", song_l[0]);
    CHECK(song_ask(r, SAY_METER) && says(708, 1), "the meter is %g", song_l[0]);
    CHECK(song_ask(r, SAY_PLAYS) && says(0, 1), "it does not play");
    // The song stands while sound goes on: the place stays, and is still told.
    s.plays = 0;
    CHECK(song_ask(r, SAY_BEAT) && says(2, 1), "a song that stands moves on: %g at the end", song_l[SONG_N - 1]);
    CHECK(song_ask(r, SAY_PLAYS) && says(0, 0), "a song that stands plays");
    s.plays = 1;
    // Only what was answered. A host that cannot say the beat and the tempo:
    s.beat_there = false;
    CHECK(song_ask(r, SAY_BEAT) && says(0, 0), "a beat nobody told: %g", song_l[0]);
    CHECK(song_ask(r, SAY_TEMPO) && says(0, 0), "a tempo nobody told: %g", song_l[0]);
    CHECK(song_ask(r, SAY_BAR) && says(-4, 1) && song_ask(r, SAY_PLAYS) && says(0, 1), "without beat and tempo the bar and 'plays' are lost");
    s.beat_there = true; s.bar_there = false;
    CHECK(song_ask(r, SAY_BAR) && says(0, 0) && song_ask(r, SAY_METER) && says(0, 0), "a bar or a meter nobody told");
    // No answer about whether it plays: then it does not play, and the beat stays at the block's first number.
    s.bar_there = true; s.state_there = false;
    CHECK(song_ask(r, SAY_PLAYS) && says(0, 0), "a host that does not say whether it plays: it plays");
    CHECK(song_ask(r, SAY_BEAT) && says(2, 1) && song_ask(r, SAY_TEMPO) && says(90, 1), "without 'plays' the beat or the tempo is lost");
    s.state_there = true;
    // An older host has one question less: the struct without its last place.
    CHECK(!AudioUnitSetProperty(r->u, P(HostCallbacks), G, 0, &all, 32), "the older, shorter form of the song's questions was refused");
    CHECK(song_ask(r, SAY_PLAYS) && says(0, 1) && song_ask(r, SAY_TEMPO) && says(90, 1), "with the older form the song is lost");
    CHECK(AudioUnitSetProperty(r->u, P(HostCallbacks), G, 0, &all, 24) != noErr, "24 bytes were taken for the song's questions");
    CHECK(!AudioUnitSetProperty(r->u, P(HostCallbacks), G, 0, &all, sizeof all), "the full form again");
    // What cannot be is as if it had not been said, and never a refusal.
    const double bad[] = {0, -120, NAN, INFINITY, 1e9};
    for (int k = 0; k < 5; k++) {
        s.tempo = bad[k]; s.beat = k < 2 ? 2 : bad[k] * 1e9; s.bar = s.beat; s.upper = k == 0 ? 0 : k == 1 ? 3.5f : (float)(1 << 20); s.lower = 4;
        CHECK(song_ask(r, SAY_TEMPO) && says(0, 0), "a tempo of %g is believed", bad[k]);
        CHECK(song_ask(r, SAY_BEAT) && (k < 2 ? says(2, 1) : says(0, 0)), "a beat of %g is believed: %g", s.beat, song_l[0]);
        CHECK(song_ask(r, SAY_BAR) && (k < 2 ? says(2, 1) : says(0, 0)), "a bar at %g is believed", s.bar);
        CHECK(song_ask(r, SAY_METER) && says(0, 0), "a meter of %g/4 is believed", s.upper);
    }
    s.upper = 7; s.lower = 0;
    CHECK(song_ask(r, SAY_METER) && says(0, 0), "a meter of 7/0 is believed");
    s = (Song){.beat_there = true, .bar_there = true, .state_there = true, .beat = 2, .tempo = 90, .bar = -4, .upper = 7, .lower = 8, .plays = 1};
    CHECK(song_ask(r, SAY_METER) && says(708, 1), "after nonsense the song is not heard again");
    // The host takes its questions back: nothing is said any more, in none of the five.
    CHECK(!AudioUnitSetProperty(r->u, P(HostCallbacks), G, 0, &none, sizeof none), "taking the questions back was refused");
    for (int what = 0; what < 5; what++) CHECK(song_ask(r, what) && says(0, 0), "no song any more, and number %d says %g, said %g", what, song_l[0], song_r[0]);
    // And one that answers none of them.
    s.beat_there = s.bar_there = s.state_there = false;
    CHECK(!AudioUnitSetProperty(r->u, P(HostCallbacks), G, 0, &all, sizeof all), "the questions again");
    for (int what = 0; what < 5; what++) CHECK(song_ask(r, what) && says(0, 0), "a host that answers nothing, and number %d says %g, said %g", what, song_l[0], song_r[0]);
    printf("  the song: tempo, beat, bar and meter arrive, the beat for every sample, also after a jump and at another tempo; a song that stands stays;\n"
           "  half of it told, nothing told, the questions taken back, nonsense: nothing made up, no block refused; the older form of the questions is taken\n");
    rig_free(r);
}
// ---- Notes going out ----
// What a host is given when a plug-in sends notes. The notes themselves are looked at only for the plug-in of
// tests/notes: its knob chooses 0 what comes in an octave higher, 1 beginnings without an end, 2 far too many.
enum { NOTE_N = 256, NOTE_MOST = 8192 };
typedef struct { int at, on, ch, key, loud; } Told;
static Told sent[NOTE_MOST];
static int sent_n, sounding[16][128], note_wrong, note_last, note_begun, note_ended, note_refuse;
static char note_why[160];
static void odd(const char *what, int at, int key) { if (!note_wrong++) snprintf(note_why, sizeof note_why, "%s: key %d at sample %d", what, key, at); }
static OSStatus take_notes(void *context, const AudioTimeStamp *time, UInt32 output, const struct MIDIPacketList *list) {
    (void)context;
    if (note_refuse) return kAudioUnitErr_CannotDoInCurrentContext;
    if (!time || output != 0 || !list) { odd("a call without a time, a list, or for another output", -1, -1); return noErr; }
    const MIDIPacket *p = &list->packet[0];
    for (UInt32 i = 0; i < list->numPackets; i++, p = MIDIPacketNext(p)) {
        if (p->length % 3) odd("a packet that is no row of notes", (int)p->timeStamp, p->length);
        for (int b = 0; b + 3 <= p->length; b += 3) {
            int status = p->data[b] & 0xf0, ch = p->data[b] & 15, key = p->data[b + 1], loud = p->data[b + 2], at = (int)p->timeStamp;
            int on = status == 0x90 && loud > 0;
            if ((status != 0x90 && status != 0x80) || key > 127 || loud > 127) { odd("no such note", at, key); continue; }
            if (p->timeStamp >= NOTE_N || at < note_last) odd("out of order, or past the block", at, key);
            note_last = at;
            if (on) { if (sounding[ch][key]++) odd("begins twice", at, key); note_begun++; }
            else { if (!sounding[ch][key]) odd("ends without a beginning", at, key); else sounding[ch][key]--; note_ended++; }
            if (sent_n < NOTE_MOST) sent[sent_n++] = (Told){at, on, ch, key, loud};
        }
    }
    return noErr;
}
static int on_now(void) { int n = 0; for (int c = 0; c < 16; c++) for (int k = 0; k < 128; k++) n += sounding[c][k]; return n; }
static float note_l[NOTE_N], note_r[NOTE_N];
static bool note_run(Rig *r) { // one block
    sent_n = 0; note_last = 0;
    return !rig_render(r, note_l, note_r, NOTE_N);
}
static void note(Rig *r, int on, int at, int ch, int key, int loud) { MusicDeviceMIDIEvent(r->u, (UInt32)((on ? 0x90 : 0x80) | ch), (UInt32)key, (UInt32)loud, (UInt32)at); }
static bool went(int i, int on, int at, int ch, int key) { return i < sent_n && sent[i].on == on && sent[i].at == at && sent[i].ch == ch && sent[i].key == key; }
static bool again(Rig *r) { return !AudioUnitUninitialize(r->u) && !AudioUnitInitialize(r->u); } // a stop and a start
#define TIDY(when) do { CHECK(!note_wrong, "%s: %s", when, note_why); CHECK(!on_now(), "%s: %d notes hang", when, on_now()); } while (0)
static void test_notes(void) {
    Rig *r = rig_new(48000, 2, 512);
    CHECK(r, "no unit");
    if (!r) return;
    CFArrayRef names = NULL;
    UInt32 size = sizeof names;
    AUMIDIOutputCallbackStruct to = {take_notes, NULL};
    OSStatus has = AudioUnitGetProperty(r->u, P(MIDIOutputCallbackInfo), G, 0, &names, &size);
    if (has) {
        // Asked, not set: macOS takes a host's place for notes itself and answers 0, whatever the unit would say.
        UInt32 room = 0;
        Boolean writable = 0;
        OSStatus place = AudioUnitGetPropertyInfo(r->u, P(MIDIOutputCallback), G, 0, &room, &writable);
        CHECK(has == kAudioUnitErr_InvalidProperty && place == kAudioUnitErr_InvalidProperty,
              "a plug-in that sends no notes: its list of outputs for notes answers %d, its place for the host's function %d", (int)has, (int)place);
        CHECK(!notes_alone, "a unit for notes alone has no output for notes");
        printf("  not run: this plug-in sends no notes, and the unit has no output for them\n");
        rig_free(r);
        return;
    }
    CHECK(names && CFArrayGetCount(names) == 1 && CFEqual(CFArrayGetValueAtIndex(names, 0), CFSTR("Notes")), "not one output for notes called Notes");
    if (names) CFRelease(names);
    CHECK(!AudioUnitSetProperty(r->u, P(MIDIOutputCallback), G, 0, &to, sizeof to), "the host's place for notes was refused");
    memset(sounding, 0, sizeof sounding);
    sent_n = note_wrong = note_begun = note_ended = note_refuse = 0;
    // Is it the plug-in that sends what comes in an octave higher?
    note(r, 1, 9, 3, 60, 100);
    // Told by the key alone. Where the note lands and how loud it is are what the check is about.
    bool sender = notes_alone && continuous_count && note_run(r) && sent_n >= 1 && sent[0].on && sent[0].ch == 3 && sent[0].key == 72;
    bool first = sent_n == 1 && went(0, 1, 9, 3, 72) && sent[0].loud == 100;
    if (!sender) {
        // Any other plug-in that sends notes: three keys held for two seconds, let go, a stop. What it sends
        // comes in order inside each block, nothing begins twice, and nothing is left on.
        CHECK(!note_wrong, "the first key: %s", note_why);
        note(r, 0, 0, 3, 60, 0);
        int blocks = 0;
        if (instrument) {
            note(r, 1, 0, 0, 60, 100); note(r, 1, 0, 0, 64, 100); note(r, 1, 0, 0, 67, 100);
            for (; blocks < 375; blocks++) CHECK(note_run(r), "block %d", blocks);
            note(r, 0, 0, 0, 60, 0); note(r, 0, 0, 0, 64, 0); note(r, 0, 0, 0, 67, 0);
            for (int k = 0; k < 60; k++) CHECK(note_run(r), "a block after the keys");
        }
        CHECK(again(r) && note_run(r), "stop and start");
        TIDY("three keys held");
        int three = note_begun, three_ended = note_ended, after = 0;
        if (instrument) {
            // A key is held, and its end comes with a block that is too long and goes with it. A refused block
            // is a reset: the plug-in must not go on playing a key that nobody can let go any more.
            static float over_l[513], over_r[513];
            note(r, 1, 0, 0, 60, 100);
            for (int k = 0; k < 100; k++) CHECK(note_run(r), "a block with a key held");
            note(r, 0, 0, 0, 60, 0);
            CHECK(rig_render(r, over_l, over_r, 513) == kAudioUnitErr_TooManyFramesToProcess, "513 frames with a limit of 512 were taken");
            int begun = note_begun;
            for (int k = 0; k < 375; k++) CHECK(note_run(r), "a block after a refused one");
            CHECK(note_begun == begun, "a key whose end went with a refused block: %d notes begin after it", note_begun - begun);
            TIDY("after a refused block");
            after = begun - three;
        }
        if (notes_alone) CHECK(note_begun > 0, "a unit for notes alone sent no note in two seconds with three keys held");
        if (instrument) printf("  one output for notes, called Notes: three keys held for two seconds, %d notes sent and %d ended, in order, none left on after a stop;\n"
                               "  a key held, %d notes, its end in a refused block: not one note more\n", three, three_ended, after);
        else printf("  one output for notes, called Notes: an effect gets no keys in an Audio Unit, so none were played; what it sent by itself came in order and none is left on after a stop\n");
        printf("  not run: note for note at its sample. That is checked with the kit's own plug-in of tests/notes, which sends what comes in an octave higher\n");
        rig_free(r);
        return;
    }
    CHECK(first, "the first note, played at sample 9 and 100 loud, comes as %d events, at sample %d, %d loud", sent_n, sent[0].at, sent[0].loud);
    note(r, 0, 0, 3, 60, 0);
    CHECK(note_run(r) && sent_n == 1 && went(0, 0, 0, 3, 72), "the first note does not end");
    // A thousand notes: each begins and ends once, at the sample and as loud as it was played. The sound is silence.
    int played = 0, loud = 0;
    note_begun = note_ended = 0;
    while (played < 1000) {
        int from = played;
        for (int k = 0; k < 20; k++, played++) note(r, 1, (k * 13 + played) % 7 + k * 12, played % 16, 20 + k, 6 * (k + 1));
        CHECK(note_run(r) && sent_n == 20, "20 notes in, %d out", sent_n);
        for (int k = 0; k < 20; k++) CHECK(went(k, 1, (k * 13 + from + k) % 7 + k * 12, (from + k) % 16, 32 + k) && sent[k].loud == 6 * (k + 1),
                                           "note %d is not where it was played: key %d at %d, %d loud", from + k, sent[k].key, sent[k].at, sent[k].loud);
        for (int i = 0; i < NOTE_N; i++) if (note_l[i] != 0 || note_r[i] != 0) loud++;
        for (int k = 0; k < 20; k++) note(r, 0, k * 12, (from + k) % 16, 20 + k, 0);
        CHECK(note_run(r) && sent_n == 20, "20 ends in, %d out", sent_n);
        for (int k = 0; k < 20; k++) CHECK(went(k, 0, k * 12, (from + k) % 16, 32 + k), "end %d is not where it was let go", from + k);
    }
    CHECK(note_begun == 1000 && note_ended == 1000, "1000 notes: %d beginnings, %d ends", note_begun, note_ended);
    CHECK(!loud, "a unit for notes alone gave sound in %d samples", loud);
    TIDY("a thousand notes");
    // A key there is no octave for is not sent, and an end without a beginning is not either.
    note(r, 1, 0, 0, 120, 127); note(r, 0, 9, 0, 120, 0); note(r, 0, 9, 0, 40, 0);
    CHECK(note_run(r) && sent_n == 0, "%d notes that cannot be", sent_n);
    // The sound function forgets every end. After a stop the first block brings them, before anything new.
    // (The knob glides to its new value, so the block after a turn is thrown away.)
    CHECK(!set(r, continuous[0], part(continuous[0], 25), 0) && note_run(r), "the knob");
    note(r, 1, 5, 2, 60, 64); note(r, 1, 5, 3, 64, 64);
    CHECK(note_run(r) && sent_n == 2 && on_now() == 2, "two notes begin, %d are on", on_now());
    note(r, 1, 30, 2, 60, 64);
    CHECK(note_run(r) && sent_n == 2 && went(0, 0, 30, 2, 60) && went(1, 1, 30, 2, 60), "a key that is on begins again without an end");
    CHECK(again(r), "stop and start");
    note(r, 1, 0, 2, 60, 64);
    CHECK(note_run(r) && sent_n == 3 && went(0, 0, 0, 2, 60) && went(1, 0, 0, 3, 64) && went(2, 1, 0, 2, 60), "the first block after a stop: %d events, not both ends and then the new note", sent_n);
    CHECK(again(r) && note_run(r), "stop and start");
    TIDY("after a stop");
    CHECK(again(r) && note_run(r) && sent_n == 0, "an end comes twice");
    // The same after a reset.
    note(r, 1, 5, 4, 61, 64);
    CHECK(note_run(r) && on_now() == 1 && !AudioUnitReset(r->u, G, 0) && note_run(r) && sent_n == 1 && went(0, 0, 0, 4, 61), "after a reset the note that was on does not end in the first block");
    TIDY("after a reset");
    // Bypass, at its sample. After it the incoming notes go through as they are.
    note(r, 1, 0, 0, 50, 127); note(r, 1, 100, 0, 51, 127); note(r, 1, 101, 0, 52, 127);
    CHECK(!set(r, bypass_id, 1, 100) && note_run(r), "Bypass at sample 100");
    CHECK(sent_n == 4 && went(0, 1, 0, 0, 50) && went(1, 0, 100, 0, 50) && went(2, 1, 100, 0, 51) && went(3, 1, 101, 0, 52), "Bypass at 100: %d events, the first end at %d", sent_n, sent_n > 1 ? sent[1].at : -1);
    note(r, 0, 7, 0, 51, 0);
    CHECK(note_run(r) && sent_n == 1 && went(0, 0, 7, 0, 51), "an end does not pass through Bypass");
    note(r, 1, 60, 0, 70, 127);
    CHECK(!set(r, bypass_id, 0, 60) && note_run(r), "Bypass off at sample 60");
    CHECK(sent_n == 2 && went(0, 0, 60, 0, 52) && went(1, 1, 60, 0, 70), "Bypass off at 60: %d events", sent_n);
    CHECK(again(r) && note_run(r), "stop and start");
    TIDY("Bypass");
    // A host that takes nothing, or has no place for notes in a block: the ends are not forgotten.
    note(r, 1, 3, 0, 40, 127);
    CHECK(note_run(r), "a block");
    note_refuse = 1; CHECK(again(r) && note_run(r), "a block the host takes nothing of"); note_refuse = 0;
    CHECK(note_run(r) && sent_n == 1 && went(0, 0, 0, 0, 40), "an end the host did not take is not told again");
    note_refuse = 1; note(r, 1, 3, 0, 41, 127); CHECK(note_run(r), "a block"); note_refuse = 0;
    CHECK(note_run(r) && sent_n == 0, "a beginning the host did not take gets an end");
    TIDY("a host that takes nothing");
    // A host that gave no place for notes yet: what the plug-in sends meanwhile is told to nobody, and so is its end.
    // (Taking the place away again is not tried. macOS 26 puts a function of its own between the host and the unit,
    // answers -4 to a host that clears it without telling the unit, and then calls nothing: the host falls.)
    Rig *bare = rig_new(48000, 2, 512);
    CHECK(bare, "no second unit");
    if (bare) {
        note(bare, 1, 3, 0, 44, 127);
        CHECK(note_run(bare) && sent_n == 0, "a unit sends notes to a host that gave no place for them");
        CHECK(!AudioUnitSetProperty(bare->u, P(MIDIOutputCallback), G, 0, &to, sizeof to) && note_run(bare) && sent_n == 0, "a note nobody was told of ends: %d events", sent_n);
        note(bare, 0, 5, 0, 44, 0); note(bare, 1, 6, 0, 45, 127);
        CHECK(note_run(bare) && sent_n == 1 && went(0, 1, 6, 0, 57), "after the host gave its place: %d events, not only the new note", sent_n);
        note(bare, 0, 0, 0, 45, 0);
        CHECK(note_run(bare) && sent_n == 1 && went(0, 0, 0, 0, 57), "the new note does not end");
        rig_free(bare);
    }
    TIDY("a host without a place for notes");
    // A list that breaks a rule: nothing of it is sent, what is on ends, and the block is refused.
    note(r, 1, 3, 0, 40, 127);
    CHECK(note_run(r) && sent_n == 1 && went(0, 1, 3, 0, 40), "a block");
    note(r, 1, 5, 0, 41, 127);
    CHECK(!set(r, continuous[0], part(continuous[0], 75), 0) && !note_run(r), "a list that cannot be is taken");
    CHECK(sent_n == 1 && went(0, 0, 0, 0, 40), "a list that cannot be: %d events, not one end", sent_n);
    CHECK(!set(r, continuous[0], part(continuous[0], 25), 0) && note_run(r) && sent_n == 0, "%d events after a refused block", sent_n);
    TIDY("a broken list");
    // The end of a key comes with a block that is refused: what the plug-in holds is forgotten with it.
    // (The knob at its far end: the last key that is down begins and ends again in every block.)
    static float long_l[513], long_r[513];
    CHECK(!set(r, continuous[0], part(continuous[0], 100), 0) && note_run(r), "the knob");
    note(r, 1, 0, 0, 40, 127);
    CHECK(note_run(r) && sent_n == 2 && went(0, 1, 8, 0, 40) && went(1, 0, 16, 0, 40), "it does not go on with a key that is down: %d events", sent_n);
    note(r, 0, 0, 0, 40, 0);
    CHECK(rig_render(r, long_l, long_r, 513) == kAudioUnitErr_TooManyFramesToProcess, "513 frames with a limit of 512 were taken");
    for (int k = 0; k < 9; k++) {
        if (k == 5) note(r, 0, 0, 0, 40, 0);
        CHECK(note_run(r) && sent_n == 0, "after a refused block it goes on with a key that nobody holds: %d events in block %d", sent_n, k);
    }
    TIDY("a refused block");
    // As many ends at one sample as there is room for, then two more: refused whole, never two as one.
    CHECK(!set(r, continuous[0], part(continuous[0], 0), 0) && note_run(r), "the knob");
    note(r, 1, 3, 0, 40, 127);
    CHECK(note_run(r) && on_now() == 1, "a note");
    for (int i = 2; i < 258; i++) note(r, 0, 9, i / 128, i % 128, 0);
    CHECK(note_run(r), "256 ends at one sample are refused");
    CHECK(note_run(r) && !on_now(), "256 ends at one sample leave %d on", on_now());
    note(r, 1, 3, 0, 40, 127);
    CHECK(note_run(r) && on_now() == 1, "a note");
    for (int i = 0; i < 258; i++) note(r, 0, 9, i / 128, i < 2 ? 40 : i % 128, 0);
    CHECK(!note_run(r), "258 ends at one sample are taken");
    CHECK(note_run(r) && !on_now(), "258 ends at one sample leave %d on", on_now());
    TIDY("many ends at one sample");
    // More notes waiting for later blocks than there is room for: an end the host was told is taken is never
    // dropped. The block is refused, and that is a reset: what is on ends, and what waited is gone.
    note(r, 1, 0, 0, 60, 100);
    CHECK(note_run(r) && sent_n == 1 && went(0, 1, 0, 0, 72), "a note");
    int taken = 0, refused_at = 0;
    for (int batch = 1; batch <= 3 && !refused_at; batch++) {
        for (int k = 0; k < 4096; k++) taken += !MusicDeviceMIDIEvent(r->u, 0x80, 40, 0, 50000);
        if (!note_run(r)) refused_at = batch;
    }
    CHECK(refused_at && taken == 4096 * refused_at, "%d ends for later blocks were taken, more than there is room for, and no block was refused", taken);
    note(r, 0, 0, 0, 60, 0);
    CHECK(note_run(r) && sent_n == 1 && went(0, 0, 0, 0, 72), "after a full queue: %d events, not the one end", sent_n);
    for (int k = 0; k < 200; k++) CHECK(note_run(r) && sent_n == 0, "after a full queue: %d events in a later block", sent_n);
    TIDY("a full queue");
    // Far too many: no more than there is room for, in order, and nothing hangs.
    CHECK(!set(r, continuous[0], part(continuous[0], 50), 0) && note_run(r), "the knob");
    for (int k = 0; k < 4; k++) {
        CHECK(note_run(r) && sent_n > 0 && sent_n < NOTE_MOST, "a flood: %d events", sent_n);
        CHECK(!note_wrong, "a flood: %s", note_why);
    }
    CHECK(!set(r, continuous[0], part(continuous[0], 0), 0) && note_run(r) && again(r) && note_run(r), "after the flood");
    TIDY("a flood");
    printf("  notes going out: 1000 beginnings and 1000 ends, each at its sample and as loud; after a stop or a reset every end in the first block;\n"
           "  Bypass ends at its sample and lets what comes in through; a host that takes nothing loses no end, one without a place for notes hears none; a broken list is refused whole and ends what is on;\n"
           "  a refused block is a reset, also when the queue of coming notes is full or 258 ends come at one sample; a flood is bounded; the sound is silence\n");
    rig_free(r);
}
static double seconds_late(AudioUnit u) {
    Float64 seconds = -1;
    UInt32 size = sizeof seconds;
    return AudioUnitGetProperty(u, P(Latency), G, 0, &seconds, &size) ? -1 : seconds;
}
static void test_delay(void) {
    static const double rates[] = {44100, 48000, 96000};
    long said[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++) {
        double rate = rates[i];
        V3 *v = v3_open(vst3_path, rate, 512, 2);
        Rig *r = rig_new(rate, 2, 512);
        CHECK(v && r, "could not open both formats at %.0f Hz", rate);
        if (!v || !r) { rig_free(r); v3_close(v); continue; }
        long want = v3_latency(v);
        double seconds = seconds_late(r->u);
        said[i] = -1;
        CHECK(seconds >= 0 && fabs(seconds * rate - (double)want) < 1e-6,
              "at %.0f Hz the Audio Unit says %.9g seconds, %.6f samples, and the VST3 says %ld samples", rate, seconds, seconds * rate, want);
        if (!(seconds >= 0 && seconds <= 1)) { // the lists below are sized from this number
            CHECK(0, "at %.0f Hz the Audio Unit says %.9g seconds: not between none and one, so nothing more is measured", rate, seconds);
            rig_free(r); v3_close(v);
            continue;
        }
        long late = lround(seconds * rate); // only now: the number is one a list can be sized from
        said[i] = late;
        if (instrument) {
            printf("  at %.0f Hz: %ld samples late, as the VST3 says. An instrument has no input to compare with: not measured\n", rate, late);
            rig_free(r); v3_close(v);
            continue;
        }
        // Switched off: noise in, and after the fade the output is the input, late by exactly the number said.
        // After `settle` frames the delay itself and the fade of 32 samples are over, however long the delay is.
        long settle = late + 2048, frames = settle + 4096;
        float *input = noise(frames), *l = calloc((size_t)frames, 4), *rr = calloc((size_t)frames, 4);
        r->feed = input;
        CHECK(!set(r, bypass_id, 1, 0), "Bypass was refused");
        long at = 0, bad = -1;
        static const int sizes[] = {512, 1, 64, 333, 512, 7};
        for (int b = 0; at < frames; b++) {
            long n = sizes[b % 6] < frames - at ? sizes[b % 6] : frames - at;
            if (rig_render(r, l + at, rr + at, (UInt32)n)) { CHECK(0, "a block was refused"); break; }
            at += n;
        }
        for (long k = settle; k < frames && bad < 0; k++)
            if (l[k] != input[2 * (k - late)] || rr[k] != input[2 * (k - late) + 1]) bad = k;
        if (bad >= 0) { // say how late it really is, if it is the input at all
            long really = -1;
            for (long d = 0; d < settle && really < 0; d++) {
                long k = settle;
                while (k < frames && l[k] == input[2 * (k - d)] && rr[k] == input[2 * (k - d) + 1]) k++;
                if (k == frames) really = d;
            }
            if (really >= 0) CHECK(0, "at %.0f Hz, switched off, the sound is %ld samples late and the host is told %ld", rate, really, late);
            else CHECK(0, "at %.0f Hz, switched off, the output is not the input: frame %ld is %.9g, and the input %ld samples before is %.9g", rate, bad, l[bad], late, input[2 * (bad - late)]);
        }
        // Only the sound function hears "on": the host still sees the switch where it put it.
        UInt32 off = 0, size = sizeof off;
        CHECK(get(r, bypass_id) == 1 && !AudioUnitGetProperty(r->u, P(BypassEffect), G, 0, &off, &size) && off == 1,
              "switched off, the host reads Bypass as %g and the property as %u", get(r, bypass_id), off);
        // After a reset nothing of the old sound waits: silence in, silence out from the first sample
        // and for as long as the delay is, since what was held back would come out that much later.
        float quiet[1024] = {0}, ql[512], qr[512];
        long loud = -1;
        CHECK(!AudioUnitReset(r->u, G, 0), "reset");
        for (long done = 0; done < late + 512 && loud < 0; done += 512) {
            r->feed = quiet; r->fed = 0;
            if (rig_render(r, ql, qr, 512)) { CHECK(0, "a block after the reset was refused"); break; }
            for (long k = 0; k < 512 && loud < 0; k++) if (ql[k] != 0 || qr[k] != 0) loud = done + k;
        }
        CHECK(loud < 0, "at %.0f Hz, switched off and after a reset, sound from before comes out at frame %ld: %.9g", rate, loud, ql[loud < 0 ? 0 : loud % 512]);
        rig_free(r);
        if (i == 1) {
            // With one channel the same holds. And with nothing connected silence stays silence.
            Rig *m = rig_new(rate, 1, 512);
            CHECK(m, "no unit with one channel");
            if (m) {
                m->feed = input;
                CHECK(!set(m, bypass_id, 1, 0), "Bypass was refused");
                for (at = 0; at < frames; at += 512) if (rig_render(m, l + at, NULL, at + 512 <= frames ? 512 : (UInt32)(frames - at))) { CHECK(0, "a block was refused"); break; }
                bad = -1;
                for (long k = settle; k < frames && bad < 0; k++) if (l[k] != input[2 * (k - late)]) bad = k;
                CHECK(bad < 0, "one channel, switched off: frame %ld is %.9g, and the input %ld samples before is %.9g", bad, l[bad < 0 ? 0 : bad], late, input[2 * ((bad < 0 ? late : bad) - late)]);
                rig_free(m);
            }
            AudioUnit open = NULL;
            AudioStreamBasicDescription f = format(rate, 2);
            UInt32 most = 512;
            CHECK(!AudioComponentInstanceNew(component, &open) && !AudioUnitSetProperty(open, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f) &&
                  !AudioUnitSetProperty(open, P(StreamFormat), kAudioUnitScope_Input, 0, &f, sizeof f) &&
                  !AudioUnitSetProperty(open, P(MaximumFramesPerSlice), G, 0, &most, sizeof most) && !AudioUnitInitialize(open) &&
                  !AudioUnitSetParameter(open, bypass_id, G, 0, 1, 0), "a unit with nothing connected");
            if (open) {
                Rig bare = {.u = open, .rate = rate, .channels = 2, .max = 512};
                long loud = -1;
                for (at = 0; at < 2048; at += 512) {
                    for (long k = 0; k < 512; k++) l[at + k] = rr[at + k] = 0.25f; // what a host may have left in its buffers
                    if (rig_render(&bare, l + at, rr + at, 512)) { CHECK(0, "a block with nothing connected was refused"); break; }
                }
                // A plug-in that tells no delay switches itself off, and one that sounds without any input
                // fades out as it likes: its first block is not looked at.
                for (long k = late ? 0 : 512; k < 2048 && loud < 0; k++) if (l[k] != 0 || rr[k] != 0) loud = k;
                CHECK(loud < 0, "nothing connected and switched off: frame %ld is %.9g, not silence", loud, l[loud < 0 ? 0 : loud]);
                AudioComponentInstanceDispose(open);
            }
            // Changes no host should send, while switched off: a value far out of range and a place at
            // or past the end of the block, for a knob and for Bypass alike. The unit brings a value into
            // range and drops a change with a wrong place before the plug-in sees it, so no block is
            // refused; the same answer for both, and the output stays the input, exactly as late. A change
            // for a frame four thousand million ahead, here "Bypass off", waits for that frame: it is not taken now.
            Rig *w = rig_new(rate, 2, 512);
            CHECK(w && continuous_count, "no unit, or no knob to send a wrong change to");
            if (w && continuous_count) {
                w->feed = input;
                CHECK(!set(w, bypass_id, 1, 0), "Bypass was refused");
                AudioUnitParameterID knob = continuous[0];
                long refused = 0, unlike = 0;
                for (at = 0; at < frames; at += 64) {
                    if (at >= 512 && at / 64 % 3 == 0) {
                        static const UInt32 places[] = {0, 64, 4000000000u};
                        static const float values[] = {1e9f, -1e9f, 2};
                        UInt32 place = places[at / 192 % 3];
                        float value = values[at / 576 % 3];
                        OSStatus a = AudioUnitSetParameter(w->u, knob, G, 0, value, place);
                        float press = place > 64 ? 0 : value > 0 ? value : 1;
                        OSStatus b = AudioUnitSetParameter(w->u, bypass_id, G, 0, press, place);
                        AudioUnitParameterEvent e[2] = {{.scope = G, .parameter = knob, .eventType = kParameterEvent_Immediate},
                                                        {.scope = G, .parameter = bypass_id, .eventType = kParameterEvent_Immediate}};
                        e[0].eventValues.immediate.bufferOffset = e[1].eventValues.immediate.bufferOffset = place ? place : 64;
                        e[0].eventValues.immediate.value = value;
                        e[1].eventValues.immediate.value = press;
                        OSStatus c = AudioUnitScheduleParameters(w->u, &e[0], 1), d = AudioUnitScheduleParameters(w->u, &e[1], 1);
                        if (a != b || c != d) unlike++;
                    }
                    if (rig_render(w, l + at, rr + at, at + 64 <= frames ? 64 : (UInt32)(frames - at))) refused++;
                }
                CHECK(!unlike, "a wrong change was answered differently for a knob and for Bypass, %ld times", unlike);
                CHECK(!refused, "%ld blocks were refused after wrong changes. Then this check has to show that a refused block is never heard later, and it does not yet", refused);
                bad = -1;
                for (long k = settle; k < frames && bad < 0; k++) if (l[k] != input[2 * (k - late)] || rr[k] != input[2 * (k - late) + 1]) bad = k;
                CHECK(bad < 0, "after wrong changes, switched off: frame %ld is %.9g, and the input %ld samples before is %.9g", bad, l[bad < 0 ? 0 : bad], late, input[2 * ((bad < 0 ? late : bad) - late)]);
                CHECK(get(w, bypass_id) == 1, "after wrong changes the host reads Bypass as %g", get(w, bypass_id));
                rig_free(w);
            }
        }
        // Switched on, where an impulse comes out highest. An echo is late on purpose, so this is a sentence, not a verdict.
        r = rig_new(rate, 2, 512);
        if (r) {
            memset(input, 0, sizeof(float) * 2 * (size_t)frames);
            input[2 * 100] = input[2 * 100 + 1] = 0.5f;
            r->feed = input;
            long peak = 0, as_high = 0;
            for (at = 0; at < frames; at += 512) if (rig_render(r, l + at, rr + at, at + 512 <= frames ? 512 : (UInt32)(frames - at))) break;
            for (long k = 0; k < frames; k++) if (fabs(l[k]) > fabs(l[peak])) peak = k;
            for (long k = 0; k < frames; k++) if (fabs(l[k]) == fabs(l[peak])) as_high++;
            if (l[peak] != 0 && as_high > 1) printf("  at %.0f Hz: told %ld samples; switched off exactly as late; switched on an impulse leaves no single highest place (%ld frames are as high), so it is not measured\n", rate, late, as_high);
            else if (l[peak] == 0) printf("  at %.0f Hz, switched on: an impulse gives silence, so its place is not measured\n", rate);
            else if (peak - 100 == late) printf("  at %.0f Hz: told %ld samples (%.6f ms); switched off the input comes out exactly as late; switched on an impulse is highest %ld samples late\n", rate, late, 1000 * seconds, peak - 100);
            else printf("  at %.0f Hz: told %ld samples; switched off exactly as late. LOOK: switched on an impulse is highest %ld samples late, not %ld. Right for an echo; otherwise orng_latency should say %ld\n", rate, late, peak - 100, late, peak - 100);
            rig_free(r);
        }
        free(input); free(l); free(rr);
        v3_close(v);
    }
    // The number is there before the unit is switched on, follows the rate, and the
    // host is told when a new rate made it another one: then, and only then.
    AudioUnit u = NULL;
    int heard = 0;
    CHECK(!AudioComponentInstanceNew(component, &u), "no unit");
    if (!u) return;
    CHECK(!AudioUnitAddPropertyListener(u, P(Latency), late_heard, &heard), "listener");
    double first = seconds_late(u);
    CHECK(first >= 0, "a unit that is not switched on does not say how late it is");
    AudioStreamBasicDescription f = format(96000, 2);
    CHECK(!AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f), "96 kHz was refused");
    double then = seconds_late(u);
    CHECK(fabs(then * 96000 - (double)said[2]) < 1e-6, "set to 96 kHz before switching on, the unit says %.6f samples, and switched on at that rate %ld", then * 96000, said[2]);
    CHECK(heard == (then != first), "the rate went to 96 kHz and the delay from %.9g to %.9g seconds: the host was told %d times", first, then, heard);
    if (!instrument) AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Input, 0, &f, sizeof f);
    int before = heard;
    CHECK(!AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f) && !AudioUnitInitialize(u), "the unit does not switch on at 96 kHz");
    CHECK(heard == before && seconds_late(u) == then, "the same rate again and switching on: the host was told %d more times that the delay changed", heard - before);
    AudioComponentInstanceDispose(u);
    printf("  before switching on and at a new rate the number follows; told to the host %d time(s)\n", heard);
}
// A plug-in that says it is more than a second late is not switched on. Only
// when asked for by name, with a plug-in made for it: no other check can run on one.
static int too_late(void) {
    AudioUnit u = NULL;
    AudioStreamBasicDescription f = format(48000, 2);
    if (AudioComponentInstanceNew(component, &u)) { printf("FAIL too-late: no unit\n"); return 1; }
    AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Output, 0, &f, sizeof f);
    AudioUnitSetProperty(u, P(StreamFormat), kAudioUnitScope_Input, 0, &f, sizeof f);
    double seconds = seconds_late(u);
    OSStatus answer = AudioUnitInitialize(u);
    AudioComponentInstanceDispose(u);
    if (!(seconds > 1)) { printf("FAIL too-late: this plug-in says %.9g seconds, not more than one, so the check says nothing\n", seconds); return 1; }
    if (answer != kAudioUnitErr_FailedInitialization) {
        printf("FAIL too-late: a plug-in that says it is %.6f seconds late was switched on (answer %d)\n", seconds, (int)answer);
        return 1;
    }
    printf("PASS too-late: it says %.6f seconds, and AudioUnitInitialize refuses\n", seconds);
    return 0;
}
// ---- A plug-in's own data beside its controls (tests/doc/tape: its first switch is Record) ----
static int state_of(Rig *r, uint8_t *out) {
    CFDictionaryRef d = class_info(r->u);
    int n = packet_of(d, out, SONG);
    if (d) CFRelease(d);
    return n;
}
static OSStatus load_into(Rig *r, const uint8_t *bytes, long n) {
    CFDictionaryRef d = class_info(r->u);
    CFMutableDictionaryRef with = with_packet(d, bytes, n);
    OSStatus s = set_class_info(r->u, with);
    CFRelease(with);
    CFRelease(d);
    return s;
}
static double quiet_run(Rig *r, float *left, long frames) {
    float right[512];
    double energy = 0;
    r->feed = NULL;
    r->steady = 0;
    for (long at = 0; at < frames; at += 256) rig_render(r, left + at, right, 256);
    for (long i = 0; i < frames; i++) energy += fabs(left[i]);
    return energy;
}
typedef struct { Rig *r; atomic_bool stop; AudioUnitParameterID record; } Taping;
static void *keep_taping(void *context) {
    Taping *t = context;
    float l[256], r[256];
    for (int i = 0; !atomic_load(&t->stop); i++) {
        if (i % 7 == 0) set(t->r, t->record, (i / 7) % 2, 0);
        rig_render(t->r, l, r, 256);
    }
    return NULL;
}
// For the last part of the check below: a song whose tape holds `level` after
// its first sample (which is the first of the tape before) and whose first knob
// stands at `gain` of its way.
static int tape_song(Rig *r, AudioUnitParameterID record, double gain, float level, uint8_t *out) {
    float l[64], rr[64];
    r->feed = NULL;
    r->steady = level;
    set(r, record, 1, 0);
    for (int i = 0; i < 4; i++) rig_render(r, l, rr, 64);
    set(r, record, 0, 0);
    set(r, continuous[0], (float)to_unit(continuous[0], gain), 0);
    rig_render(r, l, rr, 64);
    return state_of(r, out);
}
static int is(float x, float y) { return fabsf(x - y) < 1e-6f; }
// With 0.25 coming in, the first song gives 0.5 (knob at nothing, tape of 0.5)
// and the second 0 (knob fully open, tape of -0.25); the first sample of a tape
// gives 0 or 0.25. The controls of one with the tape of the other give 0.75 or -0.25.
typedef struct { Rig *r; atomic_bool stop; atomic_long blocks; long mixed, other; } Whole;
static void *whole_blocks(void *context) {
    Whole *t = context;
    float l[64], r[64];
    while (!atomic_load(&t->stop)) {
        if (rig_render(t->r, l, r, 64)) { t->other++; continue; }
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
    AudioUnitParameterID record = 0; // the tape's first switch; its second is Bypass
    for (int i = id_count - 1; i >= 0; i--) if (switch_id(ids[i])) record = ids[i];
    int packet = 28 + 12 * id_count;
    uint8_t *a = malloc(SONG), *b = malloc(SONG), *c = malloc(SONG);
    // 1. A take made in both formats: the same sound, and the same bytes in the song.
    long frames = 6000;
    float *input = noise(frames), *ul = calloc((size_t)frames, 4), *ur = calloc((size_t)frames, 4), *vl = calloc((size_t)frames, 4), *vr = calloc((size_t)frames, 4);
    Edit edits[] = {{300, record, 1}, {2300, record, 0}};
    Score s = {.edits = edits, .edit_count = 2, .frames = frames, .blocks = mixed_blocks, .block_count = 9};
    double held[32];
    defaults(held);
    Rig *r = rig_new(48000, 2, 512);
    V3 *v = v3_open(vst3_path, 48000, 512, 2);
    CHECK(r && v, "could not open both formats");
    if (!r || !v) return;
    r->feed = input;
    CHECK(play_unit(r, &s, ul, ur) && play_vst3(v, &s, input, 2, held, vl, vr), "a block was refused");
    long d = first_difference(ul, vl, frames);
    CHECK(d < 0, "while taping, left differs from the VST3 at frame %ld", d);
    int na = state_of(r, a), nb = v3_save(v, b, SONG);
    CHECK(na == nb && na > 0 && !memcmp(a, b, (size_t)na), "after a take the Audio Unit saves %d bytes and the VST3 %d, or other ones", na, nb);
    CHECK(na >= packet + 24 + 8 * 2000, "the take of 2000 samples is not in the %d saved bytes", na);
    printf("  a take in both formats: every sample equal, and %d saved bytes identical\n", na);
    // 2. The VST3's song in a fresh Audio Unit: the tape plays, as in a fresh VST3.
    float heard[1024], wanted_l[1024], wanted_r[1024], zero[1024] = {0};
    Rig *f = rig_new(48000, 2, 512);
    V3 *w = v3_open(vst3_path, 48000, 512, 2);
    CHECK(f && w && !load_into(f, b, nb), "the Audio Unit refused the VST3's song");
    CHECK(v3_load(w, a, na), "the VST3 refused the Audio Unit's song");
    double energy = quiet_run(f, heard, 1024);
    for (long at = 0; at < 1024; at += 256) {
        float *in[2] = {zero, zero}, *out[2] = {wanted_l + at, wanted_r + at};
        v3_process(w, in, out, 256, NULL, 0, NULL, 0);
    }
    CHECK(energy > 1, "the loaded tape does not play: the sound never got it");
    d = first_difference(heard, wanted_l, 1024);
    CHECK(d < 0, "the loaded tape differs from the VST3's at frame %ld", d);
    CHECK(state_of(f, c) == nb && !memcmp(c, b, (size_t)nb), "saved again after playing, the song changed");
    CHECK(v3_save(w, c, SONG) == na && !memcmp(c, a, (size_t)na), "the VST3 saves the Audio Unit's song with other bytes");
    // 3. Loaded and saved at once, before any block: nothing waits for the sound. Then a new sound gets it.
    float again[1024];
    Rig *g = rig_new(48000, 2, 512);
    CHECK(g && !load_into(g, b, nb), "a second unit refused the song");
    CHECK(state_of(g, c) == nb && !memcmp(c, b, (size_t)nb), "saved right after loading, the song is not the one loaded");
    CHECK(!AudioUnitUninitialize(g->u) && !AudioUnitInitialize(g->u), "could not stop and start the unit");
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
        CHECK(load_into(g, c, bad[i].size) != 0, "a damaged song was taken: %s", bad[i].what);
        CHECK(state_of(g, c) == nb && !memcmp(c, b, (size_t)nb), "a refused song changed the unit: %s", bad[i].what);
    }
    printf("  9 damaged songs refused, the unit's own song untouched each time\n");
    // 5. A song from before there was data: taken, and it empties the tape.
    CHECK(!load_into(g, b, packet), "a song with the controls only was refused");
    CHECK(quiet_run(g, again, 1024) == 0, "a song without data left the old tape playing");
    CHECK(state_of(g, c) == packet + 24, "after a song without data the unit saves %d bytes, not the empty frame", state_of(g, c));
    // 6. Songs loaded and saved while the sound runs and tapes.
    Taping t = {.r = r, .record = record};
    pthread_t thread;
    r->feed = NULL;
    r->steady = 0.25f;
    pthread_create(&thread, NULL, keep_taping, &t);
    int refused = 0, unsaved = 0;
    for (int i = 0; i < 300; i++) {
        if (i % 3 == 0) refused += load_into(r, b, i % 2 ? nb : packet) != 0;
        unsaved += state_of(r, c) < packet + 24;
        usleep(200);
    }
    atomic_store(&t.stop, true);
    pthread_join(thread, NULL);
    CHECK(!refused && !unsaved, "beside a running sound %d loads were refused and %d saves failed", refused, unsaved);
    // 7. Two songs loaded in turn without a pause, beside the blocks: every block
    //    has the controls and the tape of one song, never one of each.
    Rig *h = rig_new(48000, 2, 512);
    uint8_t *first = malloc(SONG), *second = malloc(SONG);
    int n1 = tape_song(h, record, 0.0, 0.5f, first), n2 = tape_song(h, record, 1.0, -0.25f, second);
    CHECK(n1 > packet + 24 && n2 > packet + 24, "could not make the two songs");
    if (n1 > 0 && n2 > 0) {
        CFDictionaryRef plain = class_info(h->u);
        CFMutableDictionaryRef songs[2] = {with_packet(plain, first, n1), with_packet(plain, second, n2)};
        float l[64], rr[64];
        h->steady = 0.25f;
        CHECK(!set_class_info(h->u, songs[0]) && !rig_render(h, l, rr, 64) && is(l[0], 0) && is(l[40], 0.5f), "this test no longer knows the first song: %g, %g", l[0], l[40]);
        CHECK(!set_class_info(h->u, songs[1]) && !rig_render(h, l, rr, 64) && is(l[0], 0.25f) && is(l[40], 0), "this test no longer knows the second song: %g, %g", l[0], l[40]);
        Whole whole = {.r = h};
        long loads = 0;
        refused = 0;
        pthread_create(&thread, NULL, whole_blocks, &whole);
        // Two seconds, and on a slow or busy machine longer: until there is enough of both to say anything.
        CFAbsoluteTime begun = CFAbsoluteTimeGetCurrent();
        for (double spent = 0; spent < 2 || ((loads < 1000 || atomic_load(&whole.blocks) < 1000) && spent < 120); loads++) {
            refused += set_class_info(h->u, songs[loads % 2]) != 0;
            spent = CFAbsoluteTimeGetCurrent() - begun;
        }
        atomic_store(&whole.stop, true);
        pthread_join(thread, NULL);
        long blocks = atomic_load(&whole.blocks);
        CHECK(!refused && loads >= 1000 && blocks >= 1000, "%ld loads beside %ld blocks in two minutes, %d refused: too few to say anything", loads, blocks, refused);
        CHECK(!whole.mixed, "%ld of %ld blocks had the controls of one song and the tape of another", whole.mixed, blocks);
        CHECK(!whole.other, "%ld of %ld blocks gave a sound that neither song gives, or none", whole.other, blocks);
        if (!whole.mixed && !whole.other) printf("  %ld loads beside %ld blocks: each block had the controls and the tape of one song\n", loads, blocks);
        CFRelease(songs[0]); CFRelease(songs[1]); CFRelease(plain);
    }
    free(first); free(second);
    rig_free(h);
    rig_free(r); rig_free(f); rig_free(g);
    v3_close(v); v3_close(w);
    CHECK(atomic_load(&living) == alive_before, "%lld pieces of the plug-in's data are still alive after everything closed", atomic_load(&living) - alive_before);
    free(a); free(b); free(c); free(input); free(ul); free(ur); free(vl); free(vr);
}
// ---- The host hears that the song changed ----
// A take, with nothing else touched, has to reach the host: else it closes the
// project without a question and the take is gone. The unit tells the listeners
// of its state (ClassInfo) and of the name of that state (PresentPreset), on the
// main thread, from a clock on the main loop. This test is the main thread and
// turns that loop; the audio runs on a thread of its own, as in a host.
typedef struct { atomic_int info, preset, elsewhere, inside, deepest, turns; } Hears;
static void hears(void *c, AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s, AudioUnitElement e) {
    (void)u; (void)s; (void)e;
    Hears *h = c;
    if (!pthread_main_np()) atomic_fetch_add(&h->elsewhere, 1);
    atomic_fetch_add(id == P(ClassInfo) ? &h->info : &h->preset, 1);
    int depth = atomic_fetch_add(&h->inside, 1) + 1;
    if (depth > atomic_load(&h->deepest)) atomic_store(&h->deepest, depth);
    // A host may open a dialog from here: its loop turns, and the clock comes by again.
    if (atomic_load(&h->turns) && id == P(ClassInfo)) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.7, false);
    atomic_fetch_sub(&h->inside, 1);
}
static void turn(double seconds) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, seconds, false); }
static void hang(Rig *r, AudioUnitPropertyListenerProc call, void *context) {
    CHECK(!AudioUnitAddPropertyListener(r->u, P(ClassInfo), call, context) && !AudioUnitAddPropertyListener(r->u, P(PresentPreset), call, context), "listeners");
}
typedef struct { Rig *r; AudioUnitParameterID record; int open; Hears *inside; atomic_int stop, taken; } Take;
static void *one_take(void *context) {
    Take *t = context;
    float l[64], rr[64];
    while (t->inside && !atomic_load(&t->inside->inside) && !atomic_load(&t->stop)) usleep(1000); // not before a listener is at work
    t->r->feed = NULL;
    t->r->steady = 0.25f;
    set(t->r, t->record, 1, 0);
    for (int i = 0; i < 4; i++) rig_render(t->r, l, rr, 64);
    if (!t->open) { set(t->r, t->record, 0, 0); rig_render(t->r, l, rr, 64); }
    atomic_store(&t->taken, 1);
    while (!atomic_load(&t->stop)) rig_render(t->r, l, rr, 64);
    return NULL;
}
// One take on a render thread; `open` leaves it running. Back when it is made.
static void take(Rig *r, AudioUnitParameterID record, int open) {
    Take t = {.r = r, .record = record, .open = open};
    pthread_t th;
    pthread_create(&th, NULL, one_take, &t);
    while (!atomic_load(&t.taken)) sched_yield();
    atomic_store(&t.stop, 1);
    pthread_join(th, NULL);
}
// A listener that closes the unit it hears of.
typedef struct { AudioUnit u; atomic_int calls, elsewhere; } Closes;
static void closes(void *c, AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s, AudioUnitElement e) {
    (void)id; (void)s; (void)e;
    Closes *h = c;
    // Not from a render: Apple's dispose waits for the render it would be called from.
    if (!pthread_main_np()) { atomic_fetch_add(&h->elsewhere, 1); return; }
    if (atomic_fetch_add(&h->calls, 1) == 0) AudioComponentInstanceDispose(u);
}
// Units that another thread closes while the clock is in them.
typedef struct { atomic_int inside, entered; } Slow;
static void slow(void *c, AudioUnit u, AudioUnitPropertyID id, AudioUnitScope s, AudioUnitElement e) {
    (void)u; (void)id; (void)s; (void)e;
    Slow *h = c;
    atomic_store(&h->inside, 1);
    atomic_store(&h->entered, 1);
    usleep(20000);
    atomic_store(&h->inside, 0);
}
typedef struct { AudioUnitParameterID record; atomic_int done, early, never; } Closing;
static void *close_inside(void *context) {
    Closing *t = context;
    for (int i = 0; i < 6; i++) {
        Rig *r = rig_new(48000, 2, 64);
        Slow s = {0};
        if (!r) { atomic_fetch_add(&t->never, 1); continue; }
        AudioUnitAddPropertyListener(r->u, P(ClassInfo), slow, &s);
        float l[64], rr[64];
        r->steady = 0.25f;
        set(r, t->record, 1, 0);
        for (int k = 0; k < 4; k++) rig_render(r, l, rr, 64);
        set(r, t->record, 0, 0);
        rig_render(r, l, rr, 64);
        for (int k = 0; k < 2000 && !atomic_load(&s.entered); k++) usleep(1000);
        if (!atomic_load(&s.entered)) atomic_fetch_add(&t->never, 1);
        AudioComponentInstanceDispose(r->u);
        if (atomic_load(&s.inside)) atomic_fetch_add(&t->early, 1); // the close came back while the listener was still at work
        free(r);
    }
    atomic_store(&t->done, 1);
    return NULL;
}
static void test_told(void) {
    if (!has_data) { printf("  not run: this plug-in has no data of its own\n"); return; }
    if (!asked_for_tape) { printf("  not run: a take that the host hears of. That check knows only the tape recorder of tests/doc\n"); return; }
    AudioUnitParameterID record = 0;
    for (int i = id_count - 1; i >= 0; i--) if (switch_id(ids[i])) record = ids[i];
    uint8_t *song = malloc(SONG);
    float l[64], rr[64];
    Hears h = {0};
    // 1. Nothing recorded: nothing told.
    Rig *r = rig_new(48000, 2, 64);
    CHECK(r, "no unit");
    if (!r) { free(song); return; }
    hang(r, hears, &h);
    r->steady = 0.25f;
    for (int i = 0; i < 50; i++) rig_render(r, l, rr, 64);
    set(r, continuous[0], (float)to_unit(continuous[0], 0.75), 0);
    rig_render(r, l, rr, 64);
    turn(0.7);
    CHECK(!atomic_load(&h.info) && !atomic_load(&h.preset), "blocks and a knob with no take: the listeners heard %d and %d times", atomic_load(&h.info), atomic_load(&h.preset));
    // 2. A take on the render thread: nothing is told from there, and the main
    // loop tells both listeners within the second, once.
    take(r, record, 0);
    CHECK(!atomic_load(&h.info) && !atomic_load(&h.preset) && !atomic_load(&h.elsewhere), "the listeners were told from the render thread: a host expects them on its main thread");
    turn(0.7);
    CHECK(atomic_load(&h.info) == 1 && atomic_load(&h.preset) == 1, "after a take the listeners of the state heard %d times and those of its name %d, not once each",
        atomic_load(&h.info), atomic_load(&h.preset));
    for (int i = 0; i < 50; i++) rig_render(r, l, rr, 64);
    turn(0.7);
    CHECK(atomic_load(&h.info) == 1 && atomic_load(&h.preset) == 1, "one take was told %d and %d times", atomic_load(&h.info), atomic_load(&h.preset));
    int n = state_of(r, song);
    // A second take, the same sound again and a save between: it is told like the first.
    take(r, record, 0);
    turn(0.7);
    CHECK(atomic_load(&h.info) == 2 && atomic_load(&h.preset) == 2, "a second take: the listeners heard %d and %d times in all, not twice", atomic_load(&h.info), atomic_load(&h.preset));
    // 3. A loaded song, and controls set again, are no news: the host knows what
    // it loaded. (Setting the state tells its listeners at once, as setting any
    // property does: that is counted before the clock gets its turn.)
    CHECK(!load_into(r, song, n), "the song was refused");
    int info = atomic_load(&h.info), preset = atomic_load(&h.preset);
    for (int i = 0; i < 50; i++) rig_render(r, l, rr, 64);
    set(r, continuous[0], (float)to_unit(continuous[0], 0.25), 0);
    rig_render(r, l, rr, 64);
    turn(0.7);
    CHECK(atomic_load(&h.info) == info && atomic_load(&h.preset) == preset, "a loaded song was told as news: %d and %d times more", atomic_load(&h.info) - info, atomic_load(&h.preset) - preset);
    // 4. The sound stops in the middle of a take: what the stop finished is told too.
    take(r, record, 1);
    CHECK(!AudioUnitUninitialize(r->u), "uninitialize");
    turn(0.7);
    CHECK(atomic_load(&h.info) == info + 1 && atomic_load(&h.preset) == preset + 1, "the stop ended a take: %d and %d times more, not once each", atomic_load(&h.info) - info, atomic_load(&h.preset) - preset);
    CHECK(state_of(r, song) > n, "the take that the stop ended is not in the song");
    CHECK(!AudioUnitInitialize(r->u), "initialize again");
    // 5. A listener that turns the loop itself, as a host with a dialog does: the
    // clock comes by and does not come in a second time. What was made meanwhile
    // is told afterwards.
    atomic_store(&h.turns, 1);
    take(r, record, 0);
    Take late = {.r = r, .record = record, .inside = &h};
    pthread_t th;
    pthread_create(&th, NULL, one_take, &late);
    turn(0.5); // the first take is told, and inside that call the loop turns 0.7 s more, in which the second take is made
    CHECK(atomic_load(&late.taken), "the second take was not made while the listener turned the loop");
    atomic_store(&late.stop, 1);
    pthread_join(th, NULL);
    atomic_store(&h.turns, 0);
    CHECK(atomic_load(&h.deepest) == 1, "the clock came into a listener that was still at work: %d deep", atomic_load(&h.deepest));
    turn(0.7);
    CHECK(atomic_load(&h.info) == info + 3 && atomic_load(&h.preset) == preset + 3, "two takes around a listener that turned the loop: %d and %d times more, not twice each",
        atomic_load(&h.info) - info - 1, atomic_load(&h.preset) - preset - 1);
    CHECK(!atomic_load(&h.elsewhere), "listeners were called on another thread than the main one, %d times", atomic_load(&h.elsewhere));
    // 6. A unit that goes with a take untold says nothing more.
    take(r, record, 0);
    rig_free(r);
    turn(0.7);
    CHECK(atomic_load(&h.info) == info + 3 && atomic_load(&h.preset) == preset + 3, "a unit that was closed told its listeners afterwards");
    // 7. A listener that closes the unit it hears of: the one after it hears nothing, and nothing reads the unit again.
    Rig *q = rig_new(48000, 2, 64);
    CHECK(q, "no unit");
    if (q) {
        Closes c = {.u = q->u};
        hang(q, closes, &c);
        q->steady = 0.25f;
        take(q, record, 0);
        turn(0.7);
        CHECK(!atomic_load(&c.elsewhere), "listeners were called on another thread than the main one, %d times", atomic_load(&c.elsewhere));
        CHECK(atomic_load(&c.calls) == 1, "a listener closed its unit: listeners were called %d times, not once", atomic_load(&c.calls));
        if (atomic_load(&c.calls)) free(q); else rig_free(q); // the listener has disposed of the unit
    }
    // 8. Another thread closes units while the clock is in them: the close comes
    // back only when the listener has left.
    Closing closing = {.record = record};
    pthread_create(&th, NULL, close_inside, &closing);
    while (!atomic_load(&closing.done)) turn(0.05);
    pthread_join(th, NULL);
    CHECK(!atomic_load(&closing.never), "%d of 6 units were never told of their take", atomic_load(&closing.never));
    CHECK(!atomic_load(&closing.early), "%d of 6 units were closed while a call of the clock was still in them", atomic_load(&closing.early));
    // 9. A listener takes another one off the list and frees what it hung on:
    // the clock does not call the one that is off.
    r = rig_new(48000, 2, 64);
    CHECK(r, "no unit");
    if (r) {
        Remover remover = {.other = calloc(1, sizeof(int))};
        CHECK(!AudioUnitAddPropertyListener(r->u, P(ClassInfo), removes, &remover) && !AudioUnitAddPropertyListener(r->u, P(ClassInfo), off_list, remover.other), "listeners");
        r->steady = 0.25f;
        off_list_calls = 0;
        take(r, record, 0);
        turn(0.7);
        CHECK(remover.calls == 1, "after a take the first listener heard %d times, not once", remover.calls);
        CHECK(off_list_calls == 0, "the clock called a listener that was off the list, %d times", off_list_calls);
        rig_free(r);
    }
    // 10. A take, and a song loaded before the clock comes: the take is gone with
    // the song it was made in, and the host knows what it loaded.
    r = rig_new(48000, 2, 64);
    CHECK(r, "no unit");
    if (r) {
        Hears late = {0};
        r->steady = 0.25f;
        rig_render(r, l, rr, 64);
        n = state_of(r, song);
        hang(r, hears, &late);
        take(r, record, 0);
        CHECK(!load_into(r, song, n), "the song was refused");
        info = atomic_load(&late.info); preset = atomic_load(&late.preset);
        for (int i = 0; i < 5; i++) rig_render(r, l, rr, 64);
        turn(0.7);
        CHECK(atomic_load(&late.info) == info && atomic_load(&late.preset) == preset, "a song loaded over a take was told as changed: %d and %d times more",
            atomic_load(&late.info) - info, atomic_load(&late.preset) - preset);
        rig_free(r);
    }
    free(song);
}
static void run(const char *name, void (*test)(void), const char *only) {
    if (only && strcmp(only, name)) return;
    int before = failures;
    test_name = name;
    test();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", name);
    fflush(stdout);
}
// Makes nothing. It only shows whether macOS takes any Audio Unit at all here.
static AudioComponentPlugInInterface *nobody(const AudioComponentDescription *d) { (void)d; return NULL; }
// Ends with 0: all right, 1: a check failed, 2: the unit cannot be loaded, 3: no unit can be tested here.
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: host UNIT-PROGRAM|linked VST3-PROGRAM [test]\n"); return 2; }
    vst3_path = argv[2];
    const char *only = argc > 3 ? argv[3] : NULL;
    asked_for_tape = only && (!strcmp(only, "saved-data") || !strcmp(only, "told"));
    asked_for_life = only && !strcmp(only, "life");
    AudioComponentFactoryFunction factory = NULL;
#ifdef LINKED
    factory = (AudioComponentFactoryFunction)OrngAUFactory;
#else
    void *image = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (image) factory = (AudioComponentFactoryFunction)dlsym(image, "OrngAUFactory");
#endif
    if (!factory) { fprintf(stderr, "no Audio Unit factory in %s\n", argv[1]); return 2; }
    told = v3_open(vst3_path, 48000, 512, 2);
    if (!told) { fprintf(stderr, "could not open the VST3 %s\n", vst3_path); return 2; }
    // The unit says which kind it is by which description it accepts.
    AudioComponentDescription d = {kAudioUnitType_Effect, 'Test', 'OrnG', 0, 0};
    AudioComponentPlugInInterface *probe = factory(&d);
    if (!probe) {
        d.componentType = kAudioUnitType_MusicDevice;
        probe = factory(&d);
        instrument = 1;
    }
    if (!probe) { // only notes: they come in as with an instrument, and its sound is silence
        d.componentType = kAudioUnitType_MIDIProcessor;
        probe = factory(&d);
        notes_alone = 1;
    }
    if (!probe) { fprintf(stderr, "the factory makes neither an effect nor an instrument, nor a unit for notes alone\n"); return 2; }
    probe->Close(probe); // never opened: only asked which kind it is
    d.componentFlags = kAudioComponentFlag_SandboxSafe; // As its Info.plist says. In some sandboxes macOS opens no other.
    component = AudioComponentRegister(&d, CFSTR("ORNG: Under test"), 0x100, factory);
    if (!component) {
        AudioComponentDescription empty = {kAudioUnitType_Effect, 'None', 'OrnG', kAudioComponentFlag_SandboxSafe, 0};
        if (!AudioComponentRegister(&empty, CFSTR("ORNG: Nobody"), 0x100, nobody)) {
            fprintf(stderr, "macOS registers no Audio Unit in this process, not even an empty one\n");
            return 3;
        }
        fprintf(stderr, "could not register the factory in this process\n");
        return 2;
    }
    if (only && !strcmp(only, "too-late")) return too_late();
    Rig *r = rig_new(48000, 2, 512);
    if (!r) { fprintf(stderr, "could not open an instance\n"); return 2; }
    UInt32 size = sizeof ids;
    AudioUnitGetProperty(r->u, P(ParameterList), G, 0, ids, &size);
    id_count = (int)(size / sizeof ids[0]);
    for (int i = 0; i < id_count; i++) {
        AudioUnitParameterInfo info;
        size = sizeof info;
        AudioUnitGetProperty(r->u, P(ParameterInfo), G, ids[i], &info, &size);
        if (info.cfNameString) CFRelease(info.cfNameString);
        if (info.unit != kAudioUnitParameterUnit_Boolean) continuous[continuous_count++] = ids[i];
    }
    // Another switch may stand before the bypass, so the VST3 says which one it is.
    V3Knob knob;
    for (int k = 0; v3_knob(told, k, &knob); k++) if (knob.bypass) bypass_id = knob.id;
    // A plain gain shows its first control in the level of a constant input: 50 gives 1, 100 gives 2.
    if (!instrument && continuous_count) {
        float l[64], rr[64], m[64];
        set(r, continuous[0], 50, 0);
        rig_render(r, l, rr, 64);
        set(r, continuous[0], 100, 0);
        rig_render(r, m, rr, 64);
        plain_gain = l[63] == 1.0f && m[63] == 2.0f && l[0] == 1.0f;
    }
    // Data of its own: the VST3 says so, by a song longer than its controls. Asking
    // the unit would let one pass that leaves the data out.
    static uint8_t song[SONG];
    has_data = song_of(told, song) > 28 + 12 * id_count;
    rig_free(r);
    printf("%s with %d controls, %s\n", notes_alone ? "unit for notes alone" : instrument ? "instrument" : "effect", id_count, argv[1]);
    if (instrument) {
        find_keys();
        printf("keys %d and %d\n", key_a, key_b);
    }
    run("parameters", test_parameters, only);
    run("units", test_units, only);
    run("same-samples", test_same_samples, only);
    run("automation", test_automation, only);
    run("keys", test_keys, only);
    run("state", test_state, only);
    run("hostile-state", test_hostile_state, only);
    run("formats", test_formats, only);
    run("blocks", test_blocks, only);
    run("tiny-numbers", test_tiny_numbers, only);
    run("two-copies", test_two_copies, only);
    run("after-reset", test_after_reset, only);
    run("refused", test_refused, only);
    run("preset-order", test_preset_order, only);
    run("notes-off", test_notes_off, only);
    run("panic", test_panic, only);
    run("properties", test_properties, only);
    run("life", test_life, only);
    run("close-during-render", test_close_during_render, only);
    run("threads", test_threads, only);
    run("change-after-load", test_change_after_load, only);
    run("listeners", test_listeners, only);
    run("delay", test_delay, only);
    run("saved-data", test_saved_data, only);
    run("told", test_told, only);
    run("side", test_side, only);
    run("song", test_song, only);
    run("notes", test_notes, only);
    // Counted by the tape recorder while the checks of data ran; told under the one that was asked for, or the first of them.
    if (atomic_load(&unowned)) { failures++; printf("  FAIL %s: a sound was offered a document before orng_join_sound, %lld times\n", only ? only : "saved-data", (long long)atomic_load(&unowned)); }
    printf("%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
