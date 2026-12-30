// InitDll and ExitDll belong to the host, outside DllMain. Resolve only
// callbacks declared by this build's Blood header, from this bundle.
static SRWLOCK lifecycle=SRWLOCK_INIT;
static HMODULE engine;
static U visits;

static HMODULE open_engine(void){
    HMODULE self;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)&engine,&self))return NULL;
    WCHAR path[32768];
    DWORD n=GetModuleFileNameW(self,path,32768);
    if(!n || n>=32768)return NULL;
    for(int depth=0;depth<2;depth++){
        if(!n)return NULL;
        n--;
        while(n && path[n-1]!=L'\\')n--;
    }
    static const WCHAR file[]=L"Resources\\engine.dll";
    if(!n || n+sizeof file/sizeof *file>32768)return NULL;
    memcpy(path+n,file,sizeof file);
    return LoadLibraryExW(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
}
static int bind_engine(HMODULE dll){
#define ORNG_BIND(name) do { \
    FARPROC f=GetProcAddress(dll,#name); \
    if(!f)return 0; \
    memcpy(&name,&f,sizeof f); \
} while(0)
#include "symbols.h"
#undef ORNG_BIND
    // Blood registers a thread-exit callback in the engine. Even
    // blood_thread_leave does not revoke it. Keep that code mapped until
    // process exit, including when a host unloads its VST3 between scans.
    HMODULE pinned;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_PIN,(LPCWSTR)dll,&pinned))return 0;
    describe();
    return ready;
}
__declspec(dllexport) bool InitDll(void){
    AcquireSRWLockExclusive(&lifecycle);
    if(!visits){
        ready=0;
        HMODULE dll=open_engine();
        if(dll){
            if(bind_engine(dll))engine=dll;
            else FreeLibrary(dll);
        }
    }
    bool ok=engine && visits!=UINT32_MAX;
    if(ok)visits++;
    ReleaseSRWLockExclusive(&lifecycle);
    return ok;
}
__declspec(dllexport) bool ExitDll(void){
    AcquireSRWLockExclusive(&lifecycle);
    bool ok=visits!=0;
    if(ok && !--visits){
        ready=0;
        FreeLibrary(engine);
        engine=NULL;
    }
    ReleaseSRWLockExclusive(&lifecycle);
    return ok;
}
__declspec(dllexport) void *GetPluginFactory(void){
    AcquireSRWLockShared(&lifecycle);
    void *result=ready?&handle:NULL;
    ReleaseSRWLockShared(&lifecycle);
    return result;
}
