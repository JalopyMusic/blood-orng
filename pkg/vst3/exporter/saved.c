// The window's calls for its own saved data are pointers in the table at
// `data`. Blood 0.0.28 lets a project call a pointer from its own packages,
// never from one it fetched, and no grant changes that
// (github.com/anomalyco/blood/issues/3764). So each call passes through one
// line here, as in ../host/calls.c. No state, no memory, no decisions.
#include <stdint.h>
typedef const uint64_t *T;
uint64_t ovx_shown(T data){return ((uint64_t (*)(T))data[0])(data);}
int32_t ovx_edited(T data,const uint64_t *rows,uint64_t n){return ((int32_t (*)(T,const uint64_t *,uint64_t))data[1])(data,rows,n);}
int32_t ovx_stepped(T data,int32_t way){return ((int32_t (*)(T,int32_t))data[2])(data,way);}
uint32_t ovx_counted(T data,int32_t way){return ((uint32_t (*)(T,int32_t))data[3])(data,way);}
