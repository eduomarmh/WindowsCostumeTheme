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
int wmain(int c, wchar_t** v){
  if(c>1) return RunServer();
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WCHAR exe[MAX_PATH]; GetModuleFileNameW(nullptr,exe,MAX_PATH);
  Reg(L"AppUserModelId\\Test.App",L"CustomActivator",kTestText); Reg(std::wstring(L"CLSID\\")+kTestText+L"\\LocalServer32",nullptr,std::wstring(L"\"")+exe+L"\"");
  g_fakeShell=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
  g_settings.themeMode=ThemeMode::Dark; g_settings.liquidGlass=false; g_settings.ambientMode=false; g_settings.widthDip=340; g_settings.heightDip=56; g_settings.cornerRadiusDip=28; g_settings.topOffsetDip=12; g_settings.durationMs=20000; g_settings.showInFullscreen=true; ParseHexColor(L"#07141899",g_settings.customTintColor); g_settings.hasCustomTint=true;
  g_stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr); g_wakeEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);
  HANDLE t=CreateThread(nullptr,0,UiThreadProc,nullptr,0,nullptr); for(int i=0;i<100&&!g_notchHwnd.load();i++) Sleep(100); Sleep(500);
  if(!g_notchHwnd.load()||!g_renderer){ printf("MOD no window\n"); return 1; }
  const wchar_t* chat=L"<toast launch=\"chat=7&amp;x&gt;1\"><visual><binding template=\"ToastGeneric\"><text>Ahmed Zahran</text><text>Are you coming tomorrow at eight, or should I tell everybody that we start later than planned?</text></binding></visual><actions><input id=\"reply\" type=\"text\" placeHolderContent=\"Type a reply\"/><action content=\"Send\" arguments=\"send=7\" activationType=\"background\" hint-inputId=\"reply\"/><action content=\"Mark as read\" arguments=\"read=7\"/><action content=\"Mute\" arguments=\"mute=7\"/><action content=\"Settings\" placement=\"contextMenu\" arguments=\"s\"/></actions></toast>";
  Go({200,600}); Feed(chat); Sleep(1800); Say("shown"); Shot("shot1.bmp");
  Go(At(170,28)); Sleep(1200); Say("hovered"); Shot("shot2.bmp");
  Btn(MOUSEEVENTF_RIGHTDOWN); Btn(MOUSEEVENTF_RIGHTUP); Sleep(1300); Say("right click"); Shot("shot3.bmp");
  Type(L"Yes, see you \x0628\x0643\x0631\x0629"); Sleep(500); { auto r=g_renderer->panelButtons[1].rect; Go(At((r.left+r.right)/2,(r.top+r.bottom)/2)); } Sleep(500); Say("typed"); Shot("shot4.bmp");
  Key(VK_RETURN); Sleep(3000); Say("sent");
  Go({200,600}); Feed(chat); Sleep(1800); Go(At(170,28)); Sleep(700); Btn(MOUSEEVENTF_RIGHTDOWN); Btn(MOUSEEVENTF_RIGHTUP); Sleep(1000); { auto r=g_renderer->panelButtons[2].rect; Go(At((r.left+r.right)/2,(r.top+r.bottom)/2)); } Sleep(200); Btn(MOUSEEVENTF_LEFTDOWN); Sleep(60); Btn(MOUSEEVENTF_LEFTUP); Sleep(2500); Say("second button");
  Go({200,600}); Feed(L"<toast launch=\"open=9\"><visual><binding><text>Snipping Tool</text><text>Screenshot copied</text></binding></visual></toast>"); Sleep(1800); POINT p=At(170,28); Go(p); Sleep(700); Btn(MOUSEEVENTF_RIGHTDOWN); Btn(MOUSEEVENTF_RIGHTUP); Sleep(1000); Say("without actions"); Shot("shot5.bmp"); Btn(MOUSEEVENTF_RIGHTDOWN); Btn(MOUSEEVENTF_RIGHTUP); Sleep(1000); Say("right click again"); Shot("shot6.bmp");
  Btn(MOUSEEVENTF_LEFTDOWN); for(int i=1;i<=8;i++){ Go({p.x,p.y-i}); Sleep(40);} Btn(MOUSEEVENTF_LEFTUP); Sleep(700); Say("short drag");
  Go(p); Sleep(300); Btn(MOUSEEVENTF_LEFTDOWN); for(int i=1;i<=9;i++){ Go({p.x,p.y-i*3}); Sleep(30);} Shot("shot7.bmp"); Btn(MOUSEEVENTF_LEFTUP); Sleep(1800); Say("dragged up");
  Go({200,600}); Feed(L"<toast launch=\"open=9\"><visual><binding><text>A</text><text>B</text></binding></visual></toast>"); Sleep(1800); Go(At(170,28)); Sleep(300); Btn(MOUSEEVENTF_LEFTDOWN); Sleep(60); Btn(MOUSEEVENTF_LEFTUP); Sleep(2500); Say("clicked");
  g_unloading=true; SetEvent(g_stopEvent); printf("MOD thread ended %d\n",WaitForSingleObject(t,5000)==0);
  std::ifstream f((Dir()+L"received.txt").c_str()); std::string line; while(std::getline(f,line)) printf("MOD received %s\n",line.c_str());
  return 0; }
