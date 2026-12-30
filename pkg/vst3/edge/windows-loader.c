// Load only our own Blood image. The pre-runtime loader must pin it
// before the first call that can register a thread-exit callback.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef void *(*Factory)(void);
static Factory factory;
static SRWLOCK lifecycle=SRWLOCK_INIT;
static HMODULE engine;
static uint32_t visits;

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
    FARPROC address=GetProcAddress(dll,"GetPluginFactory");
    if(!address)return 0;
    // Blood registers a thread-exit callback in the engine. Even
    // blood_thread_leave does not revoke it. Keep that code mapped until
    // process exit, including when a host unloads its VST3 between scans.
    HMODULE pinned;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_PIN,(LPCWSTR)dll,&pinned))return 0;
    memcpy(&factory,&address,sizeof address);
    return 1;
}
__declspec(dllexport) bool InitDll(void){
    AcquireSRWLockExclusive(&lifecycle);
    if(!visits){
        factory=NULL;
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
        factory=NULL;
        FreeLibrary(engine);
        engine=NULL;
    }
    ReleaseSRWLockExclusive(&lifecycle);
    return ok;
}
__declspec(dllexport) void *GetPluginFactory(void){
    AcquireSRWLockShared(&lifecycle);
    Factory make=factory;
    ReleaseSRWLockShared(&lifecycle);
    return make?make():NULL;
}
