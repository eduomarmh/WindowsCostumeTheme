#include <unknwn.h>
#include <windows.h>
static HWND g_fakeShell;
static HWND FakeShell(){ return g_fakeShell; }
#define GetShellWindow FakeShell
#include "../shell-theme/notify-enhanced-hover.wh.cpp"
#undef GetShellWindow
#include <cstdio>
#include <fstream>
static const CLSID kTest={0x6b1c3a52,0x8d0e,0x4c0f,{0x9a,0x11,0x35,0x5e,0x77,0x10,0x42,0x01}};
static const wchar_t* kTestText=L"{6B1C3A52-8D0E-4C0F-9A11-355E77104201}";
static std::wstring Dir(){ WCHAR p[MAX_PATH]; GetModuleFileNameW(nullptr,p,MAX_PATH); std::wstring s=p; return s.substr(0,s.find_last_of(L'\\')+1);}
using namespace NotifyIsland;
struct Server: IToastActivationCallback, IClassFactory {
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** o) override { if(IsEqualIID(i,kToastActivationCallbackIid)||IsEqualIID(i,IID_IUnknown)) *o=static_cast<IToastActivationCallback*>(this); else if(IsEqualIID(i,IID_IClassFactory)) *o=static_cast<IClassFactory*>(this); else {*o=nullptr; return E_NOINTERFACE;} return S_OK; }
  ULONG STDMETHODCALLTYPE AddRef() override {return 2;} ULONG STDMETHODCALLTYPE Release() override {return 1;}
  HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown*, REFIID i, void** o) override { return QueryInterface(i,o); }
  HRESULT STDMETHODCALLTYPE LockServer(BOOL) override {return S_OK;}
  HRESULT STDMETHODCALLTYPE Activate(LPCWSTR a, LPCWSTR args, const ToastUserInput* d, ULONG n) override {
    std::wstring t=std::wstring(L"aumid=")+a+L" args="+args; for(ULONG i=0;i<n;i++) t+=std::wstring(L" [")+d[i].key+L"="+d[i].value+L"]"; t+=L"\n";
    FILE* f=_wfopen((Dir()+L"received.txt").c_str(),L"ab"); auto u=WideToUtf8(t); fwrite(u.data(),1,u.size(),f); fclose(f); return S_OK; }
};
static int RunServer(){ CoInitializeEx(nullptr,COINIT_MULTITHREADED); static Server s; DWORD c; HRESULT hr=CoRegisterClassObject(kTest,static_cast<IClassFactory*>(&s),CLSCTX_LOCAL_SERVER,REGCLS_MULTIPLEUSE,&c); if(FAILED(hr)) return 1; Sleep(60000); return 0; }
static void Reg(const std::wstring& k,const wchar_t* n,const std::wstring& v){ RegSetKeyValueW(HKEY_LOCAL_MACHINE,(L"Software\\Classes\\"+k).c_str(),n,REG_SZ,v.c_str(),DWORD((v.size()+1)*2)); }
static void Shot(const char* name){ int W=620,H=300; int x=(GetSystemMetrics(SM_CXSCREEN)-W)/2; HDC s=GetDC(nullptr),m=CreateCompatibleDC(s); BITMAPINFO b{}; b.bmiHeader={sizeof(BITMAPINFOHEADER),W,-H,1,32,BI_RGB}; void* px; HBITMAP h=CreateDIBSection(s,&b,0,&px,nullptr,0); SelectObject(m,h); BitBlt(m,0,0,W,H,s,x,0,SRCCOPY|CAPTUREBLT); GdiFlush();
  BITMAPFILEHEADER f{0x4D42,DWORD(54+W*H*4),0,0,54}; std::ofstream o(name,std::ios::binary); o.write((char*)&f,14); o.write((char*)&b.bmiHeader,40); o.write((char*)px,W*H*4); DeleteDC(m); DeleteObject(h); ReleaseDC(nullptr,s);} 
static void Say(const char* t){ auto* r=g_renderer; printf("MOD %-24s phase %d hover %d panel %d buttons %zu reply %d visible %d card %.0fx%.0f fg %d\n",t,int(r->phase),r->hoverOpen,r->panelOpen,r->panelButtons.size(),r->replyEdit!=nullptr,r->replyWnd&&IsWindowVisible(r->replyWnd),r->curTotalW,r->curTotalH,r->replyWnd&&GetForegroundWindow()==r->replyWnd); fflush(stdout);} 
static void Feed(const wchar_t* xml){ NotificationItem i; std::vector<std::wstring> l; std::wstring img; ParseToastXml(xml,l,i.launchArgs,i.activationType,img,i.silentAudio,i.loopingAudio); ParseToastActions(xml,i); i.aumid=L"Test.App"; i.appName=L"WhatsApp"; i.title=l[0]; for(size_t k=1;k<l.size();k++) i.body+=l[k]; {std::lock_guard<std::mutex> g(g_queueMutex); g_pendingNotifications.push_back(i);} PostMessageW(g_notchHwnd,WM_APP_NOTIFY,0,0);} 
static POINT At(float x,float y){ auto* r=g_renderer; return {LONG(r->frameRect.left+r->curMarginX+x*r->scale),LONG(r->frameRect.top+r->curTopY+y*r->scale)}; }
static void Go(POINT p){ SetCursorPos(p.x,p.y); }
static void Btn(DWORD f){ mouse_event(f,0,0,0,0); }
static void Type(const wchar_t* t){ for(;*t;t++){ INPUT i[2]{}; i[0].type=i[1].type=INPUT_KEYBOARD; i[0].ki.wScan=i[1].ki.wScan=*t; i[0].ki.dwFlags=KEYEVENTF_UNICODE; i[1].ki.dwFlags=KEYEVENTF_UNICODE|KEYEVENTF_KEYUP; SendInput(2,i,sizeof(INPUT)); Sleep(30);} }
static void Key(WORD k){ keybd_event(BYTE(k),0,0,0); keybd_event(BYTE(k),0,KEYEVENTF_KEYUP,0);} 

static LRESULT CALLBACK GameProc(HWND h,UINT m,WPARAM w,LPARAM l){ if(m==WM_CLOSE){PostQuitMessage(0);return 0;} return DefWindowProcW(h,m,w,l);} 
static int RunGame(){ WNDCLASSW c{}; c.lpfnWndProc=GameProc; c.lpszClassName=L"Game"; c.hbrBackground=(HBRUSH)GetStockObject(GRAY_BRUSH); RegisterClassW(&c); HWND h=CreateWindowExW(WS_EX_TOPMOST,L"Game",L"Game",WS_POPUP|WS_VISIBLE,0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),nullptr,nullptr,nullptr,nullptr); keybd_event(VK_MENU,0,0,0); SetForegroundWindow(h); keybd_event(VK_MENU,0,KEYEVENTF_KEYUP,0); MSG m; while(GetMessageW(&m,nullptr,0,0)) DispatchMessageW(&m); return 0; }
static HANDLE Start(const wchar_t* name){ WCHAR exe[MAX_PATH]; GetModuleFileNameW(nullptr,exe,MAX_PATH); std::wstring to=Dir()+name; CopyFileW(exe,to.c_str(),FALSE); std::wstring cmd=L"\""+to+L"\" game"; STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{}; CreateProcessW(nullptr,cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi); AllowSetForegroundWindow(pi.dwProcessId); Sleep(2500); HWND g=FindWindowW(L"Game",nullptr); SetForegroundWindow(g); Sleep(300); return pi.hProcess; }
static void Stop(HANDLE p){ PostMessageW(FindWindowW(L"Game",nullptr),WM_CLOSE,0,0); WaitForSingleObject(p,5000); Sleep(900); }
static bool Quiet(ULONG v){ using Up=LONG(NTAPI*)(const ULONGLONG*,const void*,ULONG,const void*,const void*,ULONG,ULONG); auto up=(Up)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtUpdateWnfStateData"); ULONGLONG n=0x0D83063EA3BF1C75ULL; LONG r=up(&n,&v,4,nullptr,nullptr,0,0); Sleep(800); printf("MOD set quiet %lu -> %08lx, active %d\n",v,(unsigned long)r,QuietHoursActive()); return r>=0; }
static void State(const char* t){ bool full=false; Policy p=CurrentPolicy(&full); WCHAR m[24]{}; InternalGetWindowText(g_markerHwnd,m,24); const char* n[]={"show","windows","silent"}; QUERY_USER_NOTIFICATION_STATE q{}; SHQueryUserNotificationState(&q); printf("MOD quns %d quiet %d ",int(q),QuietHoursActive()); printf("%-34s policy %-8s allowed %d fullscreen %d marker %ls phase %d\n",t,n[int(p)],BannerAllowed(L"Test.App"),full,m,int(g_renderer->phase)); fflush(stdout);} 
int wmain(int c, wchar_t** v){
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  if(c>1) return RunGame();
  g_fakeShell=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
  g_settings.themeMode=ThemeMode::Dark; g_settings.liquidGlass=false; g_settings.durationMs=20000; g_settings.showInFullscreen=true; g_showInFullscreen=true;
  g_quietApps=SplitList(L" VALORANT-Win64-Shipping.exe,, \"fortniteclient-win64-shipping.exe\" ");
  printf("MOD list %zu\n",g_quietApps.size());
  g_stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr); g_wakeEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);
  HANDLE t=CreateThread(nullptr,0,UiThreadProc,nullptr,0,nullptr); for(int i=0;i<100&&!g_notchHwnd.load();i++) Sleep(100); Sleep(900);
  const wchar_t* toast=L"<toast><visual><binding><text>A</text><text>B</text></binding></visual></toast>";
  Quiet(0); Go({200,600}); State("desktop"); Feed(toast); Sleep(1800); State("desktop, notification"); 
  HANDLE g=Start(L"FortniteClient-Win64-Shipping.exe"); Sleep(2500); State("Fortnite started below it"); Stop(g);
  State("back on the desktop");
  Quiet(0); g=Start(L"Player.exe"); Quiet(0); State("other full screen app"); Feed(toast); Sleep(1500); State("other app, notification"); Shot("shot1.bmp");
  if(Quiet(1)){ Sleep(2500); State("other app, do not disturb"); }
  Stop(g); State("desktop, do not disturb"); Quiet(0); State("desktop, disturb again");
  g=Start(L"VALORANT-Win64-Shipping.exe"); State("Valorant"); LARGE_INTEGER f,a,b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); for(int i=0;i<200;i++) CurrentPolicy(); QueryPerformanceCounter(&b); printf("MOD one check %.1f us\n",(b.QuadPart-a.QuadPart)*1e6/f.QuadPart/200); Stop(g); State("end");
  g_unloading=true; SetEvent(g_stopEvent); printf("MOD thread ended %d\n",WaitForSingleObject(t,5000)==0); return 0; }
