// Win32 boundary of IPlugView. The scale interface follows Steinberg's
// VST 3.8 pluginterfaces. Keep STEINBERG-LICENSE.txt with this file.
GUID(scaleID,0x65ed9690,0x8ac44525,0x8aadef7a,0x72ea703f);
typedef struct { UNKNOWN; I (*scale)(void *,float); } Scale;
typedef struct { UNKNOWN; I (*resize)(void *,void *,ViewRect *); } Frame;
static I view_query(void *,ID,void **);
static Panel *panel_of(void *p){return CONTAINING_RECORD(p,Panel,scale_vt);}
static I scale_query(void *p,ID id,void **out){return view_query(panel_of(p),id,out);}
static U scale_add(void *p){return view_add(panel_of(p));}
static U scale_drop(void *p){return view_drop(panel_of(p));}
static bool pixels(Panel *v,I size[2]){
    if(!extent(size))return false;
    for(int i=0;i<2;i++){
        size[i]=(I)(size[i]*v->scale+0.5f);
        if(size[i]<1 || size[i]>4096)return false;
    }
    return true;
}
static I set_scale(void *p,float scale){
    Panel *v=panel_of(p);
    if(!on_ui(v->owner) || v->owner->panel!=v || !(scale>0 && scale<=8))return NO;
    float old=v->scale;
    if(old==scale)return OK;
    v->scale=scale;
    I size[2];
    if(!pixels(v,size)){v->scale=old;return NO;}
    void *frame=v->frame;
    if(!frame && !v->child)return OK;
    if(!frame){v->scale=old;return NO;}
    ViewRect rect={0,0,size[0],size[1]};
    view_add(v);
    VT(Frame,frame)->retain(frame);
    I result=VT(Frame,frame)->resize(frame,v,&rect);
    if(result!=OK && v->scale==scale)v->scale=old;
    VT(Frame,frame)->release(frame);
    view_drop(v);
    return result;
}
static const Scale scale_table={scale_query,scale_add,scale_drop,set_scale};

// A message-only child has no screen area. Its lifetime includes the time
// between removed and the last release, even when no editor is showing.
static LRESULT CALLBACK wake_message(HWND w,UINT msg,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR owner){
    if(msg==WM_APP){reap(((Panel *)owner)->owner);return 0;}
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(w,wake_message,id);
    return DefSubclassProc(w,msg,a,b);
}
static HWND make_wake(Panel *v){
    // Its message can arrive after a host has closed this module. Like the engine, stay.
    HMODULE pinned;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,(LPCWSTR)wake_message,&pinned))return NULL;
    HWND w=CreateWindowExW(0,L"STATIC",NULL,0,0,0,0,0,HWND_MESSAGE,NULL,NULL,NULL);
    if(w && !SetWindowSubclass(w,wake_message,1,(DWORD_PTR)v)){DestroyWindow(w);return NULL;}
    return w;
}

static double orng_child_key_time(void){return (DWORD)GetMessageTime();}
static void orng_child_redraw(void *child){InvalidateRect(child,NULL,FALSE);}
static void orng_child_close(void *child){DestroyWindow(child);}
static I key_code(WPARAM key){
    if(GetKeyState(VK_CONTROL)<0 || GetKeyState(VK_SHIFT)<0 || GetKeyState(VK_MENU)<0)return 0;
    switch(key){
        case VK_ESCAPE:return 6;
        case VK_END:return 9;
        case VK_HOME:return 10;
        case VK_LEFT:return 11;
        case VK_UP:return 12;
        case VK_RIGHT:return 13;
        case VK_DOWN:return 14;
        default:return 0;
    }
}
static bool paint_pixels(Panel *v,HDC dc){
    I size[2];
    if(!pixels(v,size))return false;
    I w=size[0],h=size[1];
    U *rgb=malloc((size_t)w*h*sizeof *rgb);
    if(!rgb)return false;
    BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=w,.biHeight=-h,
                                 .biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
    bool ok=child_paint(v,rgb,w,h) &&
            (!dc || SetDIBitsToDevice(dc,0,0,w,h,0,0,0,h,rgb,&info,DIB_RGB_COLORS)==h);
    free(rgb);
    return ok;
}
static LRESULT CALLBACK message(HWND w,UINT msg,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR owner){
    Panel *v=(Panel *)owner;
    if(msg==WM_NCDESTROY){
        RemoveWindowSubclass(w,message,id);
        if(v->child==w){
            v->child=NULL;v->closed=true;
            child_input(v,CANCEL,0,0,0);
        }
        return DefSubclassProc(w,msg,a,b);
    }
    if(v->child!=w)return DefSubclassProc(w,msg,a,b);
    // Each host call can detach the window and release the view.
    view_add(v);
    bool used=true;
    switch(msg){
        case WM_PRINTCLIENT:paint_pixels(v,(HDC)a);break;
        case WM_PAINT:{
            PAINTSTRUCT ps;
            HDC dc=BeginPaint(w,&ps);
            if(dc && v->child==w)paint_pixels(v,dc);
            EndPaint(w,&ps);
            break;
        }
        case WM_ERASEBKGND:break;
        case WM_LBUTTONDOWN:
        case WM_MOUSEMOVE:
        case WM_LBUTTONUP:{
            if(msg!=WM_LBUTTONDOWN && GetCapture()!=w){used=false;break;}
            I x=(I)floor((short)LOWORD(b)/v->scale),y=(I)floor((short)HIWORD(b)/v->scale);
            I kind=msg==WM_LBUTTONDOWN?PRESS:msg==WM_MOUSEMOVE?DRAG:RELEASE;
            if(kind==PRESS)SetFocus(w);
            if(v->child!=w)break;
            used=child_input(v,kind,x,y,0)!=0;
            if(v->child==w && kind==PRESS && v->open)SetCapture(w);
            if(kind==RELEASE && GetCapture()==w)ReleaseCapture();
            break;
        }
        case WM_KEYDOWN:{
            I key=key_code(a);
            used=key && child_input(v,key,0,0,orng_child_key_time());
            if(key==6 && GetCapture()==w)ReleaseCapture();
            break;
        }
        case WM_KILLFOCUS:
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            child_input(v,CANCEL,0,0,0);
            if(GetCapture()==w)ReleaseCapture();
            used=false;break;
        default:used=false;
    }
    LRESULT result=used || v->child!=w?0:DefSubclassProc(w,msg,a,b);
    view_drop(v);
    return result;
}
static bool place_child(Panel *v,HWND parent,I size[2]){
    if(GetWindowThreadProcessId(parent,NULL)!=GetCurrentThreadId() || !paint_pixels(v,NULL))return false;
    HWND w=CreateWindowExW(0,L"STATIC",NULL,WS_CHILD|SS_NOTIFY,0,0,size[0],size[1],parent,NULL,NULL,NULL);
    if(!w)return false;
    if(v->closed || !SetWindowSubclass(w,message,1,(DWORD_PTR)v)){DestroyWindow(w);return false;}
    v->child=w;
    ShowWindow(w,SW_SHOWNOACTIVATE);
    return v->child==w;
}
