// Uses the dialog as a window does, and answers it without a person. Needs a
// desktop, and puts dialogs on it. Argument: the library with ofl_ask in it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
typedef uint64_t (*Ask)(const uint8_t *,size_t,const uint8_t *,size_t);
typedef uint64_t (*Save)(const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,size_t,const uint8_t *,size_t);
typedef int64_t (*Answer)(uint64_t,uint8_t *,size_t);
typedef void (*Forget)(uint64_t);
static Ask ask; static Save save; static Answer answer; static Forget forget;
static uint8_t room[131072];
static int bad;
// What comes after a dialog that stays open would say nothing.
#define GONE() do { if(!goes()){printf("NO line %d: the dialog is still open, stopped here\n",__LINE__);puts("RED");fflush(stdout);ExitProcess(1);} } while(0)
#define CHECK(x) do { if(!(x)){printf("NO line %d: %s\n",__LINE__,#x);bad++;} } while(0)
// For what the test writes or deletes: it goes on only with a file of its own, in a folder of its own.
#define MUST(x) do { if(!(x)){printf("NO line %d: %s, stopped here\nRED\n",__LINE__,#x);fflush(stdout);ExitProcess(1);} } while(0)
static wchar_t folder[MAX_PATH+64];
static void path(wchar_t *to,const wchar_t *name) { wcscpy(to,folder);wcscat(to,name); }
static void make(const wchar_t *file) { HANDLE f=CreateFileW(file,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);MUST(f!=INVALID_HANDLE_VALUE);DWORD n=0;MUST(WriteFile(f,"old",3,&n,NULL) && n==3);CloseHandle(f); }
static BOOL old(const wchar_t *file) { // is it still what make wrote?
    char in[8];DWORD n=0;
    HANDLE f=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return FALSE;
    BOOL same=ReadFile(f,in,sizeof in,&n,NULL) && n==3 && !memcmp(in,"old",3);
    CloseHandle(f);return same;
}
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
static int field=1148; // the name in an open dialog; 1001 in one that saves
static BOOL CALLBACK edit(HWND w,LPARAM to) {
    wchar_t name[32]={0};
    GetClassNameW(w,name,32);
    if(!wcscmp(name,L"Edit") && IsWindowVisible(w) && GetDlgCtrlID(w)==field){*(HWND *)to=w;return FALSE;}
    return TRUE;
}
static uint64_t open_one(void) { return ask((const uint8_t *)"Open a sound",12,(const uint8_t *)"wav aif",7); }
static uint64_t save_in(const char *name,const wchar_t *where) {
    char f[3*MAX_PATH+400]="";
    WideCharToMultiByte(CP_UTF8,0,where,-1,f,sizeof f,NULL,NULL);
    return save((const uint8_t *)"Save the beat",13,(const uint8_t *)name,strlen(name),(const uint8_t *)"wav",3,(const uint8_t *)f,strlen(f));
}
static uint64_t save_one(const char *name) { return save_in(name,L""); }
static int64_t wait_for(uint64_t t) { int64_t n=0;for(int i=0;i<100 && !(n=answer(t,room,sizeof room));i++)run(50);return n; }
static HMODULE image;
static BOOL load(const wchar_t *path) {
    image=LoadLibraryW(path);
    if(!image){printf("not loaded: %lu\n",GetLastError());return FALSE;}
    ask=(Ask)(void *)GetProcAddress(image,"ofl_ask");save=(Save)(void *)GetProcAddress(image,"ofl_save");answer=(Answer)(void *)GetProcAddress(image,"ofl_answer");forget=(Forget)(void *)GetProcAddress(image,"ofl_forget");
    return ask && save && answer && forget;
}
// Types a whole path into the dialog that saves and presses its button.
static HWND give(const wchar_t *path) {
    HWND w=appears(),box=NULL;
    field=1001;if(w)EnumChildWindows(w,edit,(LPARAM)&box);field=1148;
    CHECK(box);
    if(box){SendMessageW(box,WM_SETTEXT,0,(LPARAM)path);run(300);PostMessageW(w,WM_COMMAND,IDOK,0);}
    return w;
}
static BOOL is(int64_t n,const wchar_t *path) {
    wchar_t got[MAX_PATH+128]={0};
    if(n<=0)return FALSE;
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)room,(int)n,got,MAX_PATH+127);
    const wchar_t *a=wcsrchr(got,L'\\'),*b=wcsrchr(path,L'\\'); // the folder may come back with its long name
    return a && b && !wcscmp(a,b);
}
int wmain(int c,wchar_t **v) {
    if(c!=2)return 2;
    setvbuf(stdout,NULL,_IONBF,0);
    if(!load(v[1]))return 2;
    GetTempPathW(MAX_PATH,folder);
    swprintf(folder+wcslen(folder),60,L"orng-files-%lu-%llu",GetCurrentProcessId(),(unsigned long long)GetTickCount64());
    MUST(CreateDirectoryW(folder,NULL)); // fails when it is there already
    wcscat(folder,L"\\");

    DWORD before=GetTickCount();
    uint64_t one=open_one();
    printf("ask came back after %lu ms\n",GetTickCount()-before);
    CHECK(one);CHECK(!open_one());
    HWND w=appears();
    CHECK(w);CHECK(answer(one,room,sizeof room)==0);CHECK(answer(one+1,room,sizeof room)==-1);
    if(w)PostMessageW(w,WM_COMMAND,IDCANCEL,0);
    CHECK(wait_for(one)==-1);CHECK(answer(one,room,sizeof room)==-1);GONE();puts("cancel");

    // A name with an accent, an ideograph and a space.
    wchar_t name[MAX_PATH+96];
    path(name,L"Gr\u00f6\u00dfe \u97f3 a.wav");make(name);
    uint64_t two=open_one();CHECK(two && two!=one);
    w=appears();
    HWND box=NULL;
    if(w)EnumChildWindows(w,edit,(LPARAM)&box);
    CHECK(box);
    if(box){SendMessageW(box,WM_SETTEXT,0,(LPARAM)name);run(300);PostMessageW(w,WM_COMMAND,IDOK,0);}
    int64_t n=wait_for(two);
    CHECK(n>0);
    if(n>0) {
        wchar_t got[MAX_PATH+128]={0};
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)room,(int)n,got,MAX_PATH+127);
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

    // Saving. The name that the plug-in offers stands there, with its ending.
    wchar_t beat[MAX_PATH+96],other[MAX_PATH+96],text[64]={0};
    path(beat,L"Gr\u00f6\u00dfe \u97f3 b.wav");path(other,L"other.mp3");
    uint64_t s=save_one("Gr\xc3\xb6\xc3\x9f" "e \xe9\x9f\xb3");CHECK(s);CHECK(!open_one());CHECK(!save_one("b"));w=appears();CHECK(w);box=NULL;
    field=1001;if(w)EnumChildWindows(w,edit,(LPARAM)&box);field=1148;
    if(box)SendMessageW(box,WM_GETTEXT,64,(LPARAM)text);
    CHECK(!wcsncmp(text,L"Gr\u00f6\u00dfe \u97f3",7)); // Windows may hide the ending here
    if(w)PostMessageW(w,WM_COMMAND,IDCANCEL,0);
    CHECK(wait_for(s)==-1);GONE();puts("save: cancel");
    s=save_one("x");give(beat);n=wait_for(s);CHECK(is(n,beat));if(n<=0)forget(s);GONE();
    CHECK(GetFileAttributesW(beat)==INVALID_FILE_ATTRIBUTES);puts("save: a new file, not written by the dialog"); // the plug-in writes
    // It begins in the folder that the plug-in names. A folder that is not there, or is a file, or is no whole path, changes nothing.
    wchar_t own[MAX_PATH+96],in[MAX_PATH+128],none[MAX_PATH+96];
    path(own,L"Gr\u00f6\u00dfe \u97f3 folder");MUST(CreateDirectoryW(own,NULL));wcscpy(in,own);wcscat(in,L"\\in it.wav");
    for(int slash=0;slash<2;slash++) {
        if(slash)for(wchar_t *q=own;*q;q++)if(*q==L'\\')*q=L'/';
        s=save_in("in it",own);w=appears();CHECK(w);if(w)PostMessageW(w,WM_COMMAND,IDOK,0);
        n=wait_for(s);CHECK(is(n,in));if(n<=0)forget(s);GONE();
        if(n>0) { // the folder too, not only the name
            wchar_t back[MAX_PATH+128]={0};
            MultiByteToWideChar(CP_UTF8,0,(const char *)room,(int)n,back,MAX_PATH+127);
            wchar_t *end=wcsrchr(back,L'\\');if(end)*end=0;
            wchar_t *last=wcsrchr(back,L'\\');CHECK(last && !wcscmp(last+1,L"Gr\u00f6\u00dfe \u97f3 folder"));
        }
    }
    path(own,L"Gr\u00f6\u00dfe \u97f3 folder");CHECK(RemoveDirectoryW(own));puts("save: begins in the folder it was given"); // empty: the dialog wrote nothing
    path(none,L"file.txt");make(none);
    const wchar_t *no[]={own,none,L"Music",L"C",L"\\\\localhost\\nothing"};
    for(int i=0;i<5;i++){s=save_in("in it",no[i]);CHECK(s);w=appears();CHECK(w);if(w)PostMessageW(w,WM_COMMAND,IDCANCEL,0);CHECK(wait_for(s)==-1);GONE();}
    DeleteFileW(none);puts("save: a folder that is none");
    // Another ending: whatever Windows says to it, only a .wav may come back.
    s=save_one("x");give(other);run(1500);n=answer(s,room,sizeof room);
    if(n==0){puts("save: other.mp3 is refused with a box");forget(s);}
    else {CHECK(n<0 || !memcmp(room+n-4,".wav",4));if(n>0)printf("save: other.mp3 became %.*s\n",(int)n,room);}
    GONE();
    // A file of that name: Windows asks. The window closes in the middle of it, then once more with Yes.
    make(beat);
    s=save_one("x");w=give(beat);run(1500);
    CHECK(answer(s,room,sizeof room)==0);CHECK(w && !IsWindowEnabled(w));
    forget(s);uint64_t next=open_one();CHECK(next); // at once, while the old one may still be going
    CHECK(answer(s,room,sizeof room)==-1);CHECK(answer(next,room,sizeof room)==0);forget(next);run(1000);GONE();CHECK(old(beat));puts("save: forget while it asks whether to replace");
    s=save_one("x");w=give(beat);run(1500);
    HWND front=w?GetLastActivePopup(w):NULL;CHECK(front && front!=w);
    if(front && front!=w){PostMessageW(front,WM_USER+102,IDYES,0);PostMessageW(front,WM_COMMAND,IDYES,0);}
    n=wait_for(s);CHECK(is(n,beat));if(n<=0)forget(s);GONE();CHECK(old(beat));DeleteFileW(beat);puts("save: replace");

    // A window that broke its duty and never called forget. The dialog stays, but nothing may crash when the person answers.
    CHECK(open_one());w=appears();CHECK(w);
    FreeLibrary(image);run(500);CHECK(GetModuleHandleW(v[1]));
    if(w)PostMessageW(w,WM_COMMAND,IDCANCEL,0);
    GONE();run(1000);CHECK(!GetModuleHandleW(v[1]));puts("without forget: no crash");
    folder[wcslen(folder)-1]=0;CHECK(RemoveDirectoryW(folder)); // empty again: the dialogs wrote nothing
    puts(bad?"RED":"YES");return bad?1:0;
}
