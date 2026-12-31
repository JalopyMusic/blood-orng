// Uses the dialog as a window does, and answers it without a person. Needs a
// desktop, and puts dialogs on it. Argument: the library with ofl_ask in it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
typedef uint64_t (*Ask)(const uint8_t *,size_t,const uint8_t *,size_t);
typedef int64_t (*Answer)(uint64_t,uint8_t *,size_t);
typedef void (*Forget)(uint64_t);
static Ask ask; static Answer answer; static Forget forget;
static uint8_t room[131072];
static int bad;
// What comes after a dialog that stays open would say nothing.
#define GONE() do { if(!goes()){printf("NO line %d: the dialog is still open, stopped here\n",__LINE__);puts("RED");fflush(stdout);ExitProcess(1);} } while(0)
#define CHECK(x) do { if(!(x)){printf("NO line %d: %s\n",__LINE__,#x);bad++;} } while(0)
static void run(DWORD ms) {
    DWORD end=GetTickCount()+ms;
    while((LONG)(end-GetTickCount())>0) {
        MSG m;
        while(PeekMessageW(&m,NULL,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
        Sleep(10);
    }
}
static BOOL CALLBACK mine(HWND w,LPARAM to) {
    DWORD process=0;
    wchar_t name[32]={0};
    GetWindowThreadProcessId(w,&process);GetClassNameW(w,name,32);
    if(process==GetCurrentProcessId() && IsWindowVisible(w) && !wcscmp(name,L"#32770")){*(HWND *)to=w;return FALSE;}
    return TRUE;
}
static HWND shown(void) { HWND w=NULL;EnumWindows(mine,(LPARAM)&w);return w; }
static HWND appears(void) { HWND w=NULL;for(int i=0;i<200 && !(w=shown());i++)run(50);run(700);return w; }
static BOOL goes(void) { for(int i=0;i<100 && shown();i++)run(50);return !shown(); }
static BOOL CALLBACK edit(HWND w,LPARAM to) {
    wchar_t name[32]={0};
    GetClassNameW(w,name,32);
    if(!wcscmp(name,L"Edit") && IsWindowVisible(w) && GetDlgCtrlID(w)==1148){*(HWND *)to=w;return FALSE;}
    return TRUE;
}
static uint64_t open_one(void) { return ask((const uint8_t *)"Open a sound",12,(const uint8_t *)"wav aif",7); }
static int64_t wait_for(uint64_t t) { int64_t n=0;for(int i=0;i<100 && !(n=answer(t,room,sizeof room));i++)run(50);return n; }
static HMODULE image;
static BOOL load(const wchar_t *path) {
    image=LoadLibraryW(path);
    if(!image){printf("not loaded: %lu\n",GetLastError());return FALSE;}
    ask=(Ask)(void *)GetProcAddress(image,"ofl_ask");answer=(Answer)(void *)GetProcAddress(image,"ofl_answer");forget=(Forget)(void *)GetProcAddress(image,"ofl_forget");
    return ask && answer && forget;
}
int wmain(int c,wchar_t **v) {
    if(c!=2)return 2;
    setvbuf(stdout,NULL,_IONBF,0);
    if(!load(v[1]))return 2;

    DWORD before=GetTickCount();
    uint64_t one=open_one();
    printf("ask came back after %lu ms\n",GetTickCount()-before);
    CHECK(one);CHECK(!open_one());
    HWND w=appears();
    CHECK(w);CHECK(answer(one,room,sizeof room)==0);CHECK(answer(one+1,room,sizeof room)==-1);
    if(w)PostMessageW(w,WM_COMMAND,IDCANCEL,0);
    CHECK(wait_for(one)==-1);CHECK(answer(one,room,sizeof room)==-1);GONE();puts("cancel");

    // A name with an accent, an ideograph and a space.
    wchar_t name[MAX_PATH+32];
    GetTempPathW(MAX_PATH,name);wcscat(name,L"Gr\u00f6\u00dfe \u97f3 a.wav");
    HANDLE f=CreateFileW(name,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,0,NULL);
    CHECK(f!=INVALID_HANDLE_VALUE);CloseHandle(f);
    uint64_t two=open_one();CHECK(two && two!=one);
    w=appears();
    HWND box=NULL;
    if(w)EnumChildWindows(w,edit,(LPARAM)&box);
    CHECK(box);
    if(box){SendMessageW(box,WM_SETTEXT,0,(LPARAM)name);run(300);PostMessageW(w,WM_COMMAND,IDOK,0);}
    int64_t n=wait_for(two);
    CHECK(n>0);
    if(n>0) {
        wchar_t got[MAX_PATH+32]={0};
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)room,(int)n,got,MAX_PATH+31);
        HANDLE same=CreateFileW(got,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
        CHECK(same!=INVALID_HANDLE_VALUE);
        if(same!=INVALID_HANDLE_VALUE)CloseHandle(same);
        CHECK(wcslen(got)>12 && !wcscmp(got+wcslen(got)-11,name+wcslen(name)-11));puts("picked");
    } else forget(two);
    GONE();DeleteFileW(name);

    // A name that does not exist brings a box in front of the dialog. Both have to go.
    uint64_t lost=open_one();CHECK(lost);w=appears();box=NULL;
    if(w)EnumChildWindows(w,edit,(LPARAM)&box);
    if(box){SendMessageW(box,WM_SETTEXT,0,(LPARAM)L"not there.wav");run(300);PostMessageW(w,WM_COMMAND,IDOK,0);run(1500);}
    CHECK(answer(lost,room,sizeof room)==0);CHECK(w && !IsWindowEnabled(w));
    forget(lost);GONE();puts("forget with a box in front");

    uint64_t three=open_one();CHECK(three);CHECK(appears());
    forget(three);GONE();CHECK(answer(three,room,sizeof room)==-1);forget(three);
    // Forgotten before the dialog is there. It may come up for a moment, then it has to go.
    uint64_t four=open_one();CHECK(four);forget(four);run(3000);GONE();puts("forget, also at once");

    // The host takes the window away while the dialog is open, and the plug-in right after it. Later it loads it again.
    uint64_t five=open_one();CHECK(five);CHECK(appears());
    forget(five);FreeLibrary(image);GONE();run(1000);CHECK(!GetModuleHandleW(v[1]));
    if(!load(v[1]))return 2;
    uint64_t six=open_one();CHECK(six);w=appears();CHECK(w);
    if(w)PostMessageW(w,WM_COMMAND,IDCANCEL,0);
    CHECK(wait_for(six)==-1);GONE();puts("window closed, unloaded, loaded again");

    // A window that broke its duty and never called forget. The dialog stays, but nothing may crash when the person answers.
    CHECK(open_one());w=appears();CHECK(w);
    FreeLibrary(image);run(500);CHECK(GetModuleHandleW(v[1]));
    if(w)PostMessageW(w,WM_COMMAND,IDCANCEL,0);
    GONE();run(1000);CHECK(!GetModuleHandleW(v[1]));puts("without forget: no crash");
    puts(bad?"RED":"YES");return bad?1:0;
}
