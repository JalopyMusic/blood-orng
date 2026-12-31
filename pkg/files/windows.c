// One open dialog on a thread of its own. IFileOpenDialog runs an event loop
// until the person answers. On the host's thread that loop could take the
// window or the whole plug-in away in the middle of our call.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <oleidl.h>
#include <shobjidl.h>
#include <stdint.h>
#include <stdlib.h>

enum { WAITING, CANCELLED, PICKED };
// Held by the window's side and by the thread, freed by the last of them.
typedef struct {
    volatile LONG holders,state,closed;
    HMODULE image; // keeps this code loaded until the thread has ended
    IFileOpenDialog *dialog;
    wchar_t *title,*kinds;
    char *path; int bytes;
} Job;

static SRWLOCK door=SRWLOCK_INIT; // for the three below
static uint64_t last,now;
static Job *job;

static void drop(Job *j) {
    if(InterlockedDecrement(&j->holders))return;
    free(j->title);free(j->kinds);free(j->path);free(j);
}

static wchar_t *wide(const uint8_t *s,size_t n) {
    if(n>32000)return NULL;
    int k=n?MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)s,(int)n,NULL,0):0;
    if(n && !k)return NULL;
    wchar_t *w=calloc((size_t)k+1,sizeof *w);
    if(w && n)MultiByteToWideChar(CP_UTF8,0,(const char *)s,(int)n,w,k);
    return w;
}

// "wav aif" becomes "*.wav;*.aif".
static wchar_t *pattern(const uint8_t *s,size_t n) {
    if(n>8000)return NULL;
    wchar_t *w=calloc(3*n+1,sizeof *w);
    if(!w)return NULL;
    size_t k=0;
    BOOL begins=TRUE;
    for(size_t i=0;i<n;i++) {
        if(s[i]==' '){begins=TRUE;continue;}
        if(begins){if(k)w[k++]=L';';w[k++]=L'*';w[k++]=L'.';begins=FALSE;}
        w[k++]=s[i];
    }
    return w;
}

// Presses Cancel. IFileDialog::Close did not close the dialog from here, only
// its own callbacks may call it. A box in front of the dialog ("this file does
// not exist") goes first, the dialog itself with a later tick.
static void press_cancel(IFileOpenDialog *d) {
    IOleWindow *it=NULL;
    HWND w=NULL;
    if(FAILED(IFileOpenDialog_QueryInterface(d,&IID_IOleWindow,(void **)&it)))return;
    if(SUCCEEDED(IOleWindow_GetWindow(it,&w)) && w && IsWindowVisible(w)) {
        HWND front=GetLastActivePopup(w);
        if(front && front!=w && IsWindowVisible(front))PostMessageW(front,WM_CLOSE,0,0);
        else if(IsWindowEnabled(w))PostMessageW(w,WM_COMMAND,IDCANCEL,0);
    }
    IOleWindow_Release(it);
}

// The dialog's own loop brings us here, twenty times a second. Before the
// dialog is on the screen there is nothing to press: then the next tick does.
static LRESULT CALLBACK beat(HWND w,UINT m,WPARAM a,LPARAM b) {
    if(m==WM_TIMER) {
        Job *j=(Job *)GetWindowLongPtrW(w,GWLP_USERDATA);
        if(j && j->closed)press_cancel(j->dialog);
        return 0;
    }
    return DefWindowProcW(w,m,a,b);
}

static void keep(Job *j) {
    IShellItem *item=NULL;
    wchar_t *name=NULL;
    if(FAILED(IFileOpenDialog_GetResult(j->dialog,&item)))return;
    if(SUCCEEDED(IShellItem_GetDisplayName(item,SIGDN_FILESYSPATH,&name))) {
        int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,-1,NULL,0,NULL,NULL);
        if(n>1 && (j->path=malloc((size_t)n))) {
            WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,-1,j->path,n,NULL,NULL);
            j->bytes=n-1;
        }
        CoTaskMemFree(name);
    }
    IShellItem_Release(item);
}

static void show(Job *j) {
    if(FAILED(CoCreateInstance(&CLSID_FileOpenDialog,NULL,CLSCTX_INPROC_SERVER,&IID_IFileOpenDialog,(void **)&j->dialog)))return;
    DWORD how=0;
    IFileOpenDialog_GetOptions(j->dialog,&how);
    IFileOpenDialog_SetOptions(j->dialog,how|FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR);
    if(j->title[0])IFileOpenDialog_SetTitle(j->dialog,j->title);
    if(j->kinds[0]) {
        COMDLG_FILTERSPEC only={j->kinds,j->kinds};
        IFileOpenDialog_SetFileTypes(j->dialog,1,&only);
    }
    HWND clock=CreateWindowExW(0,L"STATIC",NULL,0,0,0,0,0,HWND_MESSAGE,NULL,NULL,NULL);
    if(clock) {
        SetWindowLongPtrW(clock,GWLP_USERDATA,(LONG_PTR)j);
        SetWindowLongPtrW(clock,GWLP_WNDPROC,(LONG_PTR)beat);
        // Without the clock nobody could close the dialog, so there is none.
        if(SetTimer(clock,1,50,NULL) && !j->closed && SUCCEEDED(IFileOpenDialog_Show(j->dialog,NULL)) && !j->closed)keep(j);
        DestroyWindow(clock);
    }
    IFileOpenDialog_Release(j->dialog);
}

static DWORD WINAPI run(void *it) {
    Job *j=it;
    HMODULE image=j->image;
    if(SUCCEEDED(CoInitializeEx(NULL,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE))){show(j);CoUninitialize();}
    InterlockedExchange(&j->state,j->bytes?PICKED:CANCELLED);
    drop(j);
    FreeLibraryAndExitThread(image,0);
}

uint64_t ofl_ask(const uint8_t *title,size_t n,const uint8_t *kinds,size_t m) {
    uint64_t mine=0;
    AcquireSRWLockExclusive(&door);
    Job *j=now?NULL:calloc(1,sizeof *j);
    if(j) {
        j->holders=2;j->title=wide(title,n);j->kinds=pattern(kinds,m);
        HANDLE thread=NULL;
        if(j->title && j->kinds && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)(void *)run,&j->image)) {
            thread=CreateThread(NULL,0,run,j,0,NULL);
            if(!thread)FreeLibrary(j->image);
        }
        if(thread){CloseHandle(thread);job=j;mine=now=++last;}
        else {j->holders=1;drop(j);}
    }
    ReleaseSRWLockExclusive(&door);
    return mine;
}

int64_t ofl_answer(uint64_t ticket,uint8_t *to,size_t room) {
    int64_t n=-1;
    AcquireSRWLockExclusive(&door);
    if(ticket && ticket==now) {
        LONG state=InterlockedCompareExchange(&job->state,0,0);
        if(state==WAITING)n=0;
        else {
            if(state==PICKED && (size_t)job->bytes<=room){n=job->bytes;memcpy(to,job->path,(size_t)n);}
            drop(job);job=NULL;now=0;
        }
    }
    ReleaseSRWLockExclusive(&door);
    return n;
}

void ofl_forget(uint64_t ticket) {
    AcquireSRWLockExclusive(&door);
    if(ticket && ticket==now){InterlockedExchange(&job->closed,1);drop(job);job=NULL;now=0;}
    ReleaseSRWLockExclusive(&door);
}
