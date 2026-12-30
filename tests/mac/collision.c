// The host exports all four names. On an older system the library has none.
// prepare.sh renames only the lookup strings to simulate this on newer Macs.
#include "lookup.c"
#include <stdio.h>
int foreign_wait_on_address(void){return 77;}
int foreign_wait_on_address_with_timeout(void){return 77;}
int foreign_wake_by_address_any(void){return 77;}
int foreign_wake_by_address_all(void){return 77;}
int main(void){
    if(!dlsym(RTLD_DEFAULT,"foreign_wait_on_address") ||
       !dlsym(RTLD_DEFAULT,"foreign_wait_on_address_with_timeout") ||
       !dlsym(RTLD_DEFAULT,"foreign_wake_by_address_any") ||
       !dlsym(RTLD_DEFAULT,"foreign_wake_by_address_all")){
        fputs("Missing test exports\n",stderr);
        return 1;
    }
    if(native || apple_wait || apple_timeout || apple_any || apple_all){
        fputs("Foreign wait functions selected\n",stderr);
        return 2;
    }
    _Atomic uint32_t word=1;
    if(os_sync_wait_on_address(&word,0,4,0)!=0)return 3;
    puts("Ignored foreign wait functions");
    return 0;
}
