// Between the VST3 view and the native child. Main thread only.
#pragma once
#include <stdint.h>

// Events of orng_gesture below zero. exporter/gesture.blood gives the meaning.
enum { PRESS=-1,DRAG=-2,RELEASE=-3,CANCEL=-4,REFUSED=-5,CHARACTER=-6 };

#ifndef _WIN32
typedef struct {
    // Nonzero consumes the event. The editor may be gone when this returns.
    int32_t (*input)(void *panel,int32_t event,int32_t x,int32_t y,double time);
    // Fill a top-down 0xRRGGBB buffer. Zero leaves the view unpainted.
    int32_t (*paint)(void *panel,uint32_t *rgb,uint32_t width,uint32_t height);
} ChildEvents;

// A child in no window yet. The caller owns it until close.
void *orng_child_open(int32_t width,int32_t height,void *panel,const ChildEvents *events);
// Add it to the host's NSView. Zero if it cannot be painted or did not stay.
// The host's own code runs in here. If that closed the child, the child leaves
// and dies before this returns zero.
int32_t orng_child_place(void *child,void *parent);
// After this no event reaches the panel, even if something else keeps the NSView.
void orng_child_close(void *child);
void orng_child_redraw(void *child);
// Timestamp of the key-down AppKit is dispatching now, or -1. Zero is a real one.
double orng_child_key_time(void);
#endif
