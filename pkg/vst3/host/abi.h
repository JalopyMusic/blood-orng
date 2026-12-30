// The declarations follow Steinberg's VST 3.8 pluginterfaces. Keep STEINBERG-LICENSE.txt with this file.
// C view of Steinberg 3.8 pluginterfaces on 64-bit Darwin, Linux and Windows. No SDK implementation.
#pragma once
#include <stdint.h>
#include <string.h>
typedef int32_t I;
typedef uint32_t U;
typedef uint8_t Byte;
typedef uint16_t W;
typedef uint64_t Layout;
typedef const Byte *ID;
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef ERROR
#endif
#define WORD(x) ((x)>>24)&255,((x)>>16)&255,((x)>>8)&255,(x)&255
#ifdef _WIN32
#define GUID(n,a,b,c,d) static const Byte n[16]={ \
 (a)&255,((a)>>8)&255,((a)>>16)&255,((a)>>24)&255, \
 ((b)>>16)&255,((b)>>24)&255,(b)&255,((b)>>8)&255,WORD(c),WORD(d)}
#else
#define GUID(n,a,b,c,d) static const Byte n[16]={WORD(a),WORD(b),WORD(c),WORD(d)}
#endif
GUID(unknownID,0,0,0xc0000000,0x46);
GUID(baseID,0x22888ddb,0x156e45ae,0x8358b348,0x08190625);
GUID(factoryID,0x7a4d811c,0x52114a1f,0xaed9d2ee,0x0b43bf9f);
GUID(factory2ID,0x0007b650,0xf24b4c0b,0xa464edb9,0xf00b2abb);
GUID(factory3ID,0x4555a2ab,0xc1234e57,0x9b122910,0x36878931);
GUID(componentID,0xe831ff31,0xf2d54301,0x928ebbee,0x25697802);
GUID(processorID,0x42043f99,0xb7da453c,0xa569e79d,0x9aaec33d);
GUID(controllerID,0xdcd7bbe3,0x7742448d,0xa874aacc,0x979c759e);
GUID(streamID,0xc3bf6ea2,0x30994752,0x9b6bf990,0x1ee33e9b);
GUID(applicationID,0x58e595cc,0xdb2d4969,0x8b6aaf8c,0x36a664e5);
GUID(changesID,0xa4779663,0x0bb64a56,0xb44384a8,0x466feb9d);
GUID(queueID,0x01263a18,0xed074f6f,0x98c9d356,0x4686f9ba);
GUID(eventsID,0x3a2c4214,0x346349fe,0xb2c4f397,0xb9695a44);
static inline int eq(ID a,ID b){return a && b && !memcmp(a,b,16);}
#ifdef _WIN32
enum { OK=S_OK, NO=S_FALSE, INVALID=E_INVALIDARG, UNIMPL=E_NOTIMPL, ERROR=E_FAIL,
       NOT_READY=E_UNEXPECTED, NO_INTERFACE=E_NOINTERFACE };
// FUID bytes in Blood and preset strings use the SDK’s printed order.
// The same permutation converts both ways at a Windows boundary.
static inline void ov3_swap_uid(Byte *p){
    Byte tmp[8]={p[3],p[2],p[1],p[0],p[5],p[4],p[7],p[6]};
    memcpy(p,tmp,sizeof tmp);
}
#else
enum { OK=0, NO=1, INVALID=2, UNIMPL=3, ERROR=4, NOT_READY=5, NO_INTERFACE=-1 };
#endif
enum { MONO=1<<19, STEREO=3 };
typedef struct {char vendor[64],url[256],email[128]; I flags;} FactoryInfo;
typedef struct {Byte cid[16]; I many; char category[32],name[64];} Class;
typedef struct {Class base; U flags; char tags[128],vendor[64],version[64],sdk[64];} Class2;
typedef struct {I media,dir,channels; W name[128]; I type; U flags;} Bus;
typedef struct {U id; W title[128],label[128],unit[128]; I steps; double value; I group,flags;} Param;
typedef struct {I mode,bits,max; double rate;} Setup;
typedef struct {I channels; uint64_t silent; union {float **f; double **d;};} Audio;
typedef struct {
    I bus,offset; double ppq; W flags,type;
    union {
        struct {int16_t channel,pitch; float tuning,velocity; I length,id;} on;
        struct {int16_t channel,pitch; float velocity; I id; float tuning;} off;
        uint64_t storage[8]; // room for any Event union arm, including future data
    };
} Event;
typedef struct {
    I mode,bits,n,ni,no; Audio *in,*out;
    void *changes,*feedback,*events,*output_events,*context;
} Block;
#define UNKNOWN I (*query)(void *,ID,void **); U (*retain)(void *); U (*release)(void *)
#define BASE UNKNOWN; I (*init)(void *,void *); I (*term)(void *)
typedef struct {UNKNOWN;} Unknown;
typedef struct {
    UNKNOWN; I (*info)(void *,FactoryInfo *); I (*count)(void *);
    I (*get)(void *,I,Class *); I (*create)(void *,ID,ID,void **); I (*get2)(void *,I,Class2 *);
} Factory;
typedef struct {
    BASE; I (*controller)(void *,Byte *); I (*mode)(void *,I); I (*count)(void *,I,I);
    I (*bus)(void *,I,I,I,Bus *); I (*route)(void *,void *,void *);
    I (*activate)(void *,I,I,I,Byte); I (*active)(void *,Byte);
    I (*restore)(void *,void *); I (*save)(void *,void *);
} Component;
typedef struct {
    UNKNOWN; I (*set)(void *,Layout *,I,Layout *,I); I (*get)(void *,I,I,Layout *);
    I (*supports)(void *,I); U (*latency)(void *); I (*setup)(void *,Setup *);
    I (*start)(void *,Byte); I (*process)(void *,Block *); U (*tail)(void *);
} Processor;
typedef struct {
    BASE; I (*sync)(void *,void *); I (*load)(void *,void *); I (*save)(void *,void *);
    I (*count)(void *); I (*info)(void *,I,Param *); I (*format)(void *,U,double,W *);
    I (*parse)(void *,U,W *,double *); double (*plain)(void *,U,double);
    double (*normalized)(void *,U,double); double (*get)(void *,U);
    I (*set)(void *,U,double); I (*handler)(void *,void *); void *(*view)(void *,const char *);
} Controller;
typedef struct {
    UNKNOWN; I (*read)(void *,void *,I,I *); I (*write)(void *,void *,I,I *);
    I (*seek)(void *,int64_t,I,int64_t *); I (*tell)(void *,int64_t *);
} Stream;
typedef struct {
    UNKNOWN; U (*id)(void *); I (*count)(void *); I (*get)(void *,I,I *,double *);
    I (*add)(void *,I,double,I *);
} Queue;
typedef struct {
    UNKNOWN; I (*count)(void *); void *(*get)(void *,I); void *(*add)(void *,const U *,I *);
} Changes;
typedef struct {UNKNOWN; I (*count)(void *); I (*get)(void *,I,Event *); I (*add)(void *,Event *);} Events;
#define VT(T,p) (*(const T *const *)(p))
static inline void ov3_wide(W *dst,const char *s){
    int i=0;
    for(;i<127 && s[i];i++) dst[i]=(unsigned char)s[i];
    dst[i]=0;
}
_Static_assert(sizeof(Param)==792 && sizeof(Bus)==276 && sizeof(Block)==80,"64-bit ABI");
typedef struct {
    U flags;
    double rate;
    int64_t frame,system,continuous;
    double quarter,bar,cycle_start,cycle_end,bpm;
    I beats,denominator;
    U chord;
    I smpte;
    U fps,format;
    I next_clock;
} Context;
_Static_assert(sizeof(Context)==112,"ProcessContext 64-bit");

// IUnitInfo prefix used for reading a controller's factory programs.
GUID(unitsID,0x3d4bd6b5,0x913a4fd2,0xa886e768,0xa5eb92c1);
typedef struct {I id,parent; W name[128]; I list;} UnitData;
typedef struct {I id; W name[128]; I count;} BankData;
typedef struct {
    UNKNOWN; I (*count)(void *); I (*unit)(void *,I,UnitData *);
    I (*lists)(void *); I (*list)(void *,I,BankData *);
    I (*name)(void *,I,I,W *);
} Units;
_Static_assert(sizeof(UnitData)==268 && sizeof(BankData)==264,"VST unit descriptors");
GUID(handlerID,0x93a0bea3,0x0bd045db,0x8e890b0c,0xc1e46ac6);
typedef struct {
    UNKNOWN; I (*begin)(void *,U); I (*perform)(void *,U,double);
    I (*end)(void *,U); I (*restart)(void *,I);
} EditHandler;

GUID(midiID,0xdf0ff9f7,0x49b74669,0xb63ab732,0x7adbf5e5);
typedef struct {UNKNOWN; I (*assign)(void *,I,int16_t,int16_t,U *);} Midi;
