// A plug-in's functions are pointers in its tables. Blood 0.0.28 lets a project
// call a pointer from its own packages, never from one it fetched, and no grant
// changes that (github.com/anomalyco/blood/issues/3764). So each kind of call
// passes through one line here. No state, no memory, no decisions. The folder
// needs no C on the day Blood allows it.
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
typedef int32_t I;
typedef uint32_t U;
typedef uint8_t B;
typedef double D;
typedef void *P;
bool ov3_enter(bool (*f)(P),P module){return f(module);}
bool ov3_ask(bool (*f)(void)){return f();}
P ov3_make(P (*f)(void)){return f();}
I ov3_c(I (*f)(P),P p){return f(p);}
I ov3_ci(I (*f)(P,I),P p,I a){return f(p,a);}
I ov3_cb(I (*f)(P,B),P p,B a){return f(p,a);}
I ov3_cp(I (*f)(P,P),P p,P a){return f(p,a);}
I ov3_cii(I (*f)(P,I,I),P p,I a,I b){return f(p,a,b);}
I ov3_cip(I (*f)(P,I,P),P p,I a,P b){return f(p,a,b);}
I ov3_cpp(I (*f)(P,P,P),P p,P a,P b){return f(p,a,b);}
I ov3_cud(I (*f)(P,U,D),P p,U a,D b){return f(p,a,b);}
I ov3_ciip(I (*f)(P,I,I,P),P p,I a,I b,P c){return f(p,a,b,c);}
I ov3_cppp(I (*f)(P,P,P,P),P p,P a,P b,P c){return f(p,a,b,c);}
I ov3_cudp(I (*f)(P,U,D,P),P p,U a,D b,P c){return f(p,a,b,c);}
I ov3_cupp(I (*f)(P,U,P,P),P p,U a,P b,P c){return f(p,a,b,c);}
I ov3_ciiip(I (*f)(P,I,I,I,P),P p,I a,I b,I c,P d){return f(p,a,b,c,d);}
I ov3_ciiib(I (*f)(P,I,I,I,B),P p,I a,I b,I c,B d){return f(p,a,b,c,d);}
I ov3_cpipi(I (*f)(P,P,I,P,I),P p,P a,I b,P c,I d){return f(p,a,b,c,d);}
I ov3_cissp(I (*f)(P,I,int16_t,int16_t,P),P p,I a,int16_t b,int16_t c,P d){return f(p,a,b,c,d);}
D ov3_du(D (*f)(P,U),P p,U a){return f(p,a);}
D ov3_dud(D (*f)(P,U,D),P p,U a,D b){return f(p,a,b);}
// A plug-in may keep the host's name card longer than one instance lives.
// The first one made serves the whole process. Blood has no such global.
P ov3_first(P mine){static _Atomic(P) card;P was=0;return atomic_compare_exchange_strong(&card,&was,mine)?mine:was;}
