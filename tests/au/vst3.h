// A VST3 processor as the comparison for the Audio Unit of the same plug-in.
#pragma once
#include <stdint.h>
typedef struct V3 V3;
typedef struct { uint32_t id; int32_t at; double value; } V3Point; // normalized; one control's points in a row
typedef struct { int32_t at; float velocity; int pitch, channel; } V3Note; // velocity 0 or less is a release
V3 *v3_open(const char *binary, double rate, int max_frames, int channels);
int v3_save(V3 *v, uint8_t *data, int capacity);
int v3_load(V3 *v, const uint8_t *data, int size);
int v3_process(V3 *v, float **in, float **out, int frames, const V3Point *points, int point_count,
               const V3Note *notes, int note_count);
// What the VST3 host is told about a control: by its place in the list, and a value there and back.
typedef struct { uint32_t id; int steps; int bypass; double first; char unit[128]; } V3Knob;
int v3_knob(V3 *v, int place, V3Knob *out);
int v3_note_outputs(V3 *v); // ways out for notes, 0 for most plug-ins
double v3_plain(V3 *v, uint32_t id, double normalized);
// The text the VST3 shows for a value, without the unit. Letters outside ASCII become '?'. 0 if it has none.
int v3_text(V3 *v, uint32_t id, double normalized, char text[128]);
double v3_normalized(V3 *v, uint32_t id, double plain);
// How late the sound is, in samples at the rate it was opened with.
long v3_latency(V3 *v);
void v3_close(V3 *v);
