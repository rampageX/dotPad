#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _RICHEDIT_VER 0x0800
#include "storage.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>
#include <oleauto.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <windowsx.h>
#include <cwchar>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <optional>
#include <limits>
#include <climits>
#include <filesystem>

#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"comdlg32.lib")
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"uxtheme.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"oleaut32.lib")

namespace {
using namespace dp;
constexpr COLORREF BG=RGB(25,27,30), PANEL=RGB(32,35,39), INPUT_BG=RGB(39,43,48), EDIT=RGB(22,24,27),
    BORDER=RGB(53,58,64), FG=RGB(224,229,235), MUTED=RGB(150,160,174), ACCENT=RGB(94,174,216), SELECTED=RGB(42,72,91), CODE_BG=RGB(13,17,23), CODE_BORDER=RGB(48,54,61), CODE_FG=RGB(201,209,217), LEGACY_CODE_BG=RGB(12,15,18);
bool isCodeColor(COLORREF color){return color==CODE_BG||color==LEGACY_CODE_BG;}
HINSTANCE instance; HWND mainWindow; HBRUSH bgBrush,panelBrush,inputBrush,editBrush;
bool chinese=true;
const wchar_t* tr(const wchar_t* en,const wchar_t* zh){return chinese?zh:en;}
int scale(int n,UINT dpi){return MulDiv(n,int(dpi),96);}
std::wstring windowText(HWND hwnd){int n=GetWindowTextLengthW(hwnd);std::wstring s(size_t(n)+1,L'\0');int got=GetWindowTextW(hwnd,s.data(),n+1);s.resize(size_t(got));return s;}
void darkWindow(HWND w){BOOL flag=TRUE;DwmSetWindowAttribute(w,20,&flag,sizeof(flag));}
void paintText(HDC dc,std::wstring_view s,RECT r,COLORREF color,HFONT font,UINT format=DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS){
    auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);DrawTextW(dc,s.data(),int(s.size()),&r,format|DT_NOPREFIX);SelectObject(dc,old);
}
HFONT font(UINT dpi,int points,const wchar_t* face=L"Segoe UI",int weight=FW_NORMAL,DWORD quality=CLEARTYPE_QUALITY){return CreateFontW(-MulDiv(points,int(dpi),72),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,quality,DEFAULT_PITCH,face);}
void fill(HDC dc,RECT r,COLORREF c){HBRUSH b=CreateSolidBrush(c);FillRect(dc,&r,b);DeleteObject(b);}
void line(HDC dc,int x,int y,int w,int h,COLORREF c=BORDER){fill(dc,{x,y,x+w,y+h},c);}
enum Cmd:UINT {FILE_MENU=100,EDIT_MENU,PAGE_MENU,SETTINGS_MENU,HELP_MENU,NEW_BOOK,OPEN_BOOK,SAVE_BOOK,SAVE_AS,IMPORT_MEM,EXPORT_TEXT,EXPORT_RTF,ENCRYPT_BOOK,LOCK_BOOK,UNLOCK_BOOK,EXIT_APP,
    NEW_NODE,NEW_CHILD,RENAME_NODE,DELETE_NODE,MOVE_UP,MOVE_DOWN,INDENT_NODE,OUTDENT_NODE,EXPAND_ALL,COLLAPSE_ALL,BOLD_TEXT,ITALIC_TEXT,UNDERLINE_TEXT,CODE_TEXT,UNDO_TEXT,REDO_TEXT,CUT_TEXT,COPY_TEXT,PASTE_TEXT,SEARCH_TEXT,NEXT_SEARCH,FONT_SETTINGS,LANGUAGE,ABOUT_APP,GRAYSCALE_AA,TEXT_COLOR,COLOR_DEFAULT,COLOR_RED,COLOR_ORANGE,COLOR_YELLOW,COLOR_GREEN,COLOR_CYAN,COLOR_BLUE,COLOR_PURPLE,COLOR_CUSTOM,EDITOR_CONTEXT,DELETE_TEXT,AUTO_COPY};
struct TextColorOption {UINT id;COLORREF rgb;const wchar_t* en;const wchar_t* zh;};
constexpr TextColorOption textColors[]={
    {COLOR_DEFAULT,FG,L"Default",L"默认色"},
    {COLOR_RED,RGB(248,133,137),L"Red",L"红色"},
    {COLOR_ORANGE,RGB(240,168,104),L"Orange",L"橙色"},
    {COLOR_YELLOW,RGB(246,211,117),L"Yellow",L"黄色"},
    {COLOR_GREEN,RGB(137,211,153),L"Green",L"绿色"},
    {COLOR_CYAN,RGB(124,213,218),L"Cyan",L"青色"},
    {COLOR_BLUE,RGB(128,181,251),L"Blue",L"蓝色"},
    {COLOR_PURPLE,RGB(201,162,248),L"Purple",L"紫色"}
};
const TextColorOption* textColorOption(UINT id){for(const auto& c:textColors)if(c.id==id)return &c;return nullptr;}
bool setTextColor(HWND e,COLORREF color){CHARFORMAT2W c{};c.cbSize=sizeof c;c.dwMask=CFM_COLOR;c.crTextColor=color;return SendMessageW(e,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&c)!=0;}
constexpr UINT EDITOR_CONTEXT_MSG=WM_APP+10;
constexpr UINT ID_TREE=300, ID_EDITOR=301, ID_SEARCH=302;
struct Prompt {std::wstring title,label,value;bool password=false,accepted=false;HWND edit=nullptr,win=nullptr;HFONT f=nullptr;};
LRESULT CALLBACK promptProc(HWND w,UINT m,WPARAM a,LPARAM l){
    auto* p=reinterpret_cast<Prompt*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(m==WM_NCCREATE){p=(Prompt*)((CREATESTRUCTW*)l)->lpCreateParams;SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)p);p->win=w;}
    if(!p)return DefWindowProcW(w,m,a,l);
    switch(m){
    case WM_CREATE:{
        UINT dpi=GetDpiForWindow(w);auto sz=[&](int v){return scale(v,dpi);};p->f=font(dpi,10);
        auto child=[&](const wchar_t* cl,const wchar_t* t,DWORD style,int x,int y,int wi,int he,int id){HWND c=CreateWindowExW(0,cl,t,WS_CHILD|WS_VISIBLE|style,sz(x),sz(y),sz(wi),sz(he),w,(HMENU)(INT_PTR)id,instance,nullptr);SendMessageW(c,WM_SETFONT,(WPARAM)p->f,TRUE);return c;};
        child(L"STATIC",p->label.c_str(),0,16,14,390,22,0);
        p->edit=child(L"EDIT",p->value.c_str(),WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL|(p->password?ES_PASSWORD:0),16,42,388,29,201);
        SendMessageW(p->edit,EM_SETLIMITTEXT,p->password?1024:4096,0);SendMessageW(p->edit,EM_SETSEL,0,-1);
        child(L"BUTTON",tr(L"OK",L"确定"),WS_TABSTOP|BS_OWNERDRAW,228,90,83,30,IDOK);
        child(L"BUTTON",tr(L"Cancel",L"取消"),WS_TABSTOP|BS_OWNERDRAW,321,90,83,30,IDCANCEL);
        darkWindow(w);SetFocus(p->edit);return 0;
    }
    case WM_DRAWITEM:{auto* d=(DRAWITEMSTRUCT*)l;RECT r=d->rcItem;fill(d->hDC,r,(d->itemState&ODS_SELECTED)||((d->itemState&ODS_FOCUS)&&!(d->itemState&ODS_NOFOCUSRECT))?SELECTED:INPUT_BG);paintText(d->hDC,windowText(d->hwndItem),r,FG,p->f,DT_CENTER|DT_SINGLELINE|DT_VCENTER);return TRUE;}
    case WM_CTLCOLORSTATIC: SetTextColor((HDC)a,FG);SetBkColor((HDC)a,BG);return (LRESULT)bgBrush;
    case WM_CTLCOLOREDIT: SetTextColor((HDC)a,FG);SetBkColor((HDC)a,INPUT_BG);return (LRESULT)inputBrush;
    case WM_COMMAND: if(LOWORD(a)==IDOK){p->value=windowText(p->edit);p->accepted=true;if(p->password)SetWindowTextW(p->edit,L"");DestroyWindow(w);return 0;}if(LOWORD(a)==IDCANCEL){DestroyWindow(w);return 0;}break;
    case WM_CLOSE:DestroyWindow(w);return 0;
    case WM_DESTROY:if(p->f)DeleteObject(p->f);p->win=nullptr;return 0;
    }
    return DefWindowProcW(w,m,a,l);
}
std::optional<std::wstring> prompt(std::wstring title,std::wstring label,std::wstring initial={},bool pass=false){
    Prompt p{std::move(title),std::move(label),std::move(initial),pass};UINT dpi=GetDpiForWindow(mainWindow);RECT r{0,0,scale(420,dpi),scale(136,dpi)};AdjustWindowRectEx(&r,WS_CAPTION|WS_SYSMENU,FALSE,WS_EX_DLGMODALFRAME);
    RECT parent{};GetWindowRect(mainWindow,&parent);HWND w=CreateWindowExW(WS_EX_DLGMODALFRAME,L"dotPadPrompt",p.title.c_str(),WS_CAPTION|WS_SYSMENU|WS_POPUP,
        parent.left+(parent.right-parent.left-(r.right-r.left))/2,parent.top+(parent.bottom-parent.top-(r.bottom-r.top))/2,r.right-r.left,r.bottom-r.top,mainWindow,nullptr,instance,&p);
    if(!w)return std::nullopt;EnableWindow(mainWindow,FALSE);ShowWindow(w,SW_SHOW);SetFocus(p.edit);
    MSG msg{};while(p.win&&GetMessageW(&msg,nullptr,0,0)>0){if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){SendMessageW(w,WM_CLOSE,0,0);continue;}if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN){SendMessageW(w,WM_COMMAND,IDOK,0);continue;}if(!IsDialogMessageW(w,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    EnableWindow(mainWindow,TRUE);SetForegroundWindow(mainWindow);if(msg.message==WM_QUIT)PostQuitMessage(int(msg.wParam));if(!p.accepted){if(pass)clearSecret(p.value);return std::nullopt;}return std::move(p.value);
}
std::wstring chooseFile(bool save,const wchar_t* filter,const wchar_t* extension,const wchar_t* suggestion=L""){
    std::vector<wchar_t> path(32768);wcsncpy_s(path.data(),path.size(),suggestion,_TRUNCATE);
    OPENFILENAMEW f{};f.lStructSize=sizeof(f);f.hwndOwner=mainWindow;f.lpstrFilter=filter;f.lpstrFile=path.data();f.nMaxFile=DWORD(path.size());f.lpstrDefExt=extension;f.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    return (save?GetSaveFileNameW(&f):GetOpenFileNameW(&f))?std::wstring(path.data()):L"";
}
constexpr wchar_t BookFilter[]=L"dotPad (*.dpad)\0*.dpad\0All files (*.*)\0*.*\0\0";
constexpr wchar_t ImportFilter[]=L"MemPad (*.lst;*.help)\0*.lst;*.help\0All files (*.*)\0*.*\0\0";
struct FontSpec {std::wstring face;int pt;};
struct FontDialog {std::array<FontSpec,5> specs;std::array<HWND,5> rows{};HWND win=nullptr;HFONT f=nullptr;bool accepted=false;};
std::wstring fontLabel(const FontSpec& s){return s.face+L"  ·  "+std::to_wstring(s.pt)+L" pt";}
LRESULT CALLBACK fontsProc(HWND w,UINT m,WPARAM a,LPARAM l){
    auto* p=reinterpret_cast<FontDialog*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(m==WM_NCCREATE){p=(FontDialog*)((CREATESTRUCTW*)l)->lpCreateParams;SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)p);p->win=w;}
    if(!p)return DefWindowProcW(w,m,a,l);
    switch(m){
    case WM_CREATE:{
        UINT dpi=GetDpiForWindow(w);auto sc=[&](int v){return scale(v,dpi);};p->f=font(dpi,10);
        auto child=[&](const wchar_t* c,const wchar_t* t,DWORD style,int x,int y,int wi,int he,int id){auto h=CreateWindowExW(0,c,t,WS_CHILD|WS_VISIBLE|style,sc(x),sc(y),sc(wi),sc(he),w,(HMENU)(INT_PTR)id,instance,nullptr);SendMessageW(h,WM_SETFONT,(WPARAM)p->f,TRUE);return h;};
        const wchar_t* labels[]={tr(L"Menu",L"菜单"),tr(L"Toolbar",L"工具栏"),tr(L"Tree",L"树型列表"),tr(L"Body",L"正文"),tr(L"Code",L"代码")};
        for(int i=0;i<5;++i){int y=16+i*45;child(L"STATIC",labels[i],SS_CENTERIMAGE,18,y,106,32,0);p->rows[i]=child(L"BUTTON",fontLabel(p->specs[i]).c_str(),BS_OWNERDRAW|WS_TABSTOP,128,y,324,32,500+i);}
        child(L"BUTTON",tr(L"OK",L"确定"),BS_OWNERDRAW|WS_TABSTOP,256,252,94,32,IDOK);child(L"BUTTON",tr(L"Cancel",L"取消"),BS_OWNERDRAW|WS_TABSTOP,358,252,94,32,IDCANCEL);
        darkWindow(w);return 0;
    }
    case WM_CTLCOLORSTATIC:SetTextColor((HDC)a,FG);SetBkColor((HDC)a,BG);return (LRESULT)bgBrush;
    case WM_DRAWITEM:{auto* d=(DRAWITEMSTRUCT*)l;auto r=d->rcItem;fill(d->hDC,r,(d->itemState&ODS_SELECTED)||((d->itemState&ODS_FOCUS)&&!(d->itemState&ODS_NOFOCUSRECT))?SELECTED:INPUT_BG);paintText(d->hDC,windowText(d->hwndItem),r,FG,p->f,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);return TRUE;}
    case WM_COMMAND:{auto id=LOWORD(a);if(id==IDOK){p->accepted=true;DestroyWindow(w);return 0;}if(id==IDCANCEL){DestroyWindow(w);return 0;}if(id>=500&&id<505){
        auto& choice=p->specs[id-500];LOGFONTW lf{};lf.lfHeight=-MulDiv(choice.pt,int(GetDpiForWindow(w)),72);wcsncpy_s(lf.lfFaceName,LF_FACESIZE,choice.face.c_str(),_TRUNCATE);
        CHOOSEFONTW f{};f.lStructSize=sizeof f;f.hwndOwner=w;f.lpLogFont=&lf;f.Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT|CF_LIMITSIZE;f.nSizeMin=8;f.nSizeMax=id<503?18:36;
        if(ChooseFontW(&f)){choice.face=lf.lfFaceName;choice.pt=f.iPointSize/10;SetWindowTextW(p->rows[id-500],fontLabel(choice).c_str());InvalidateRect(p->rows[id-500],nullptr,TRUE);}return 0;}break;}
    case WM_CLOSE:DestroyWindow(w);return 0;
    case WM_DESTROY:if(p->f)DeleteObject(p->f);p->win=nullptr;return 0;
    }return DefWindowProcW(w,m,a,l);
}
bool editFonts(std::array<FontSpec,5>& specs){
    FontDialog p{specs};UINT dpi=GetDpiForWindow(mainWindow);RECT r{0,0,scale(470,dpi),scale(300,dpi)};AdjustWindowRectEx(&r,WS_CAPTION|WS_SYSMENU,FALSE,WS_EX_DLGMODALFRAME);
    RECT parent{};GetWindowRect(mainWindow,&parent);HWND w=CreateWindowExW(WS_EX_DLGMODALFRAME,L"dotPadFonts",tr(L"Font settings",L"字体设置"),WS_CAPTION|WS_SYSMENU|WS_POPUP,parent.left+(parent.right-parent.left-r.right+r.left)/2,parent.top+(parent.bottom-parent.top-r.bottom+r.top)/2,r.right-r.left,r.bottom-r.top,mainWindow,nullptr,instance,&p);
    if(!w)return false;EnableWindow(mainWindow,FALSE);ShowWindow(w,SW_SHOW);SetFocus(p.rows[0]);MSG msg{};
    while(p.win&&GetMessageW(&msg,nullptr,0,0)>0){if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){SendMessageW(w,WM_CLOSE,0,0);continue;}if(!IsDialogMessageW(w,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    EnableWindow(mainWindow,TRUE);SetForegroundWindow(mainWindow);if(msg.message==WM_QUIT)PostQuitMessage(int(msg.wParam));if(p.accepted)specs=std::move(p.specs);return p.accepted;
}
struct Stream{std::string data;size_t pos=0;bool fail=false;};
DWORD CALLBACK outputStream(DWORD_PTR cookie,LPBYTE data,LONG count,LONG* written){auto& s=*(Stream*)cookie;try{if(count<0||s.data.size()+size_t(count)>MaxFile)throw std::runtime_error("Rich text too large");s.data.append((char*)data,size_t(count));*written=count;return 0;}catch(...){*written=0;s.fail=true;return 1;}}
DWORD CALLBACK inputStream(DWORD_PTR cookie,LPBYTE data,LONG count,LONG* read){auto& s=*(Stream*)cookie;size_t n=std::min(size_t(count),s.data.size()-s.pos);std::memcpy(data,s.data.data()+s.pos,n);s.pos+=n;*read=LONG(n);return 0;}
std::string rtfOut(HWND e){Stream s;EDITSTREAM st{(DWORD_PTR)&s,0,outputStream};SendMessageW(e,EM_STREAMOUT,SF_RTF,(LPARAM)&st);require(!st.dwError&&!s.fail&&!s.data.empty(),"Cannot read rich text");return std::move(s.data);}
void rtfIn(HWND e,const std::string& rtf){Stream s{rtf};EDITSTREAM st{(DWORD_PTR)&s,0,inputStream};SendMessageW(e,EM_STREAMIN,SF_RTF,(LPARAM)&st);clearSecret(s.data);require(!st.dwError,"Cannot load rich text");}
std::wstring editorText(HWND e,bool crlf=true){
    GETTEXTLENGTHEX len{DWORD(GTL_NUMCHARS|GTL_PRECISE|(crlf?GTL_USECRLF:0)),1200};
    auto n=SendMessageW(e,EM_GETTEXTLENGTHEX,(WPARAM)&len,0);require(n>=0&&n<=LONG(MaxFile/2),"Page too large");
    std::wstring text(size_t(n)+1,L'\0');GETTEXTEX get{DWORD(text.size()*sizeof(wchar_t)),DWORD(crlf?GT_USECRLF:GT_DEFAULT),1200,nullptr,nullptr};
    LRESULT got=SendMessageW(e,EM_GETTEXTEX,(WPARAM)&get,(LPARAM)text.data());require(got>=0&&size_t(got)<text.size(),"Cannot get page text");text.resize(size_t(got));return text;
}
// Native RichEdit stores paragraph shading/borders but does not display them.
template<class T> struct ComRelease { T* p=nullptr; ~ComRelease(){if(p)p->Release();} };
void styleParagraphs(HWND e,const FontSpec& body,const FontSpec& code,bool fonts){
    ComRelease<IRichEditOle> ole;if(!SendMessageW(e,EM_GETOLEINTERFACE,0,(LPARAM)&ole.p)||!ole.p)return;
    ComRelease<ITextDocument> doc;if(FAILED(ole.p->QueryInterface(__uuidof(ITextDocument),(void**)&doc.p))||!doc.p)return;
    ComRelease<ITextRange> range;if(FAILED(doc.p->Range(0,0,&range.p))||!range.p)return;
    auto text=editorText(e,false);struct Paragraph {LONG a,z;bool code;};std::vector<Paragraph> paras;
    for(LONG a=0;a<LONG(text.size());){LONG z=a;while(z<LONG(text.size())&&text[z]!=L'\r'&&text[z]!=L'\n')++z;
        LONG next=z;if(next<LONG(text.size())){++next;if(text[z]==L'\r'&&next<LONG(text.size())&&text[next]==L'\n')++next;}
        bool marked=false;if(SUCCEEDED(range.p->SetRange(a,a+1))){ComRelease<ITextFont> f;if(SUCCEEDED(range.p->GetFont(&f.p))&&f.p){LONG bg=0;marked=SUCCEEDED(f.p->GetBackColor(&bg))&&isCodeColor(COLORREF(bg));}}
        paras.push_back({a,z,marked});a=next;
    }clearSecret(text);
    LONG ignored=0;bool suspended=SUCCEEDED(doc.p->Undo(tomSuspend,&ignored));
    for(size_t i=0;i<paras.size();++i){const auto& p=paras[i];if(FAILED(range.p->SetRange(p.a,p.a+1)))continue;
        ComRelease<ITextPara> para;if(SUCCEEDED(range.p->GetPara(&para.p))&&para.p){
            float before=p.code&&(i==0||!paras[i-1].code)?3.0f:0.0f,after=p.code&&(i+1==paras.size()||!paras[i+1].code)?3.0f:0.0f,old=0;
            if(SUCCEEDED(para.p->GetSpaceBefore(&old))&&old!=before)para.p->SetSpaceBefore(before);
            if(SUCCEEDED(para.p->GetSpaceAfter(&old))&&old!=after)para.p->SetSpaceAfter(after);
        }
        if(fonts&&p.z>p.a&&SUCCEEDED(range.p->SetRange(p.a,p.z))){ComRelease<ITextFont> f;if(SUCCEEDED(range.p->GetFont(&f.p))&&f.p){const auto& spec=p.code?code:body;
            BSTR old=nullptr;bool same=SUCCEEDED(f.p->GetName(&old))&&old&&spec.face==old;if(old)SysFreeString(old);
            if(!same){BSTR face=SysAllocString(spec.face.c_str());if(face){f.p->SetName(face);SysFreeString(face);}}
            float size=0;if(FAILED(f.p->GetSize(&size))||size!=float(spec.pt))f.p->SetSize(float(spec.pt));
        }}
    }
    if(suspended)doc.p->Undo(tomResume,&ignored);
}
struct CodeBand {LONG top,bottom;bool capTop,capBottom;};
DWORD dibColor(COLORREF c){return (DWORD(GetRValue(c))<<16)|(DWORD(GetGValue(c))<<8)|GetBValue(c);}
void paintCodeBands(HWND w){
    RECT client{};GetClientRect(w,&client);if(client.right<24||client.bottom<4||!IsWindowVisible(w))return;
    ComRelease<IRichEditOle> ole;
    if(!SendMessageW(w,EM_GETOLEINTERFACE,0,(LPARAM)&ole.p)||!ole.p)return;
    ComRelease<ITextDocument> document;
    if(FAILED(ole.p->QueryInterface(__uuidof(ITextDocument),(void**)&document.p))||!document.p)return;
    ComRelease<ITextRange> range;if(FAILED(document.p->Range(0,0,&range.p))||!range.p)return;
    const LONG count=LONG(SendMessageW(w,EM_GETLINECOUNT,0,0)),first=LONG(SendMessageW(w,EM_GETFIRSTVISIBLELINE,0,0));
    if(first<0||first>=count)return;
    auto index=[&](LONG i){return i>=0&&i<count?LONG(SendMessageW(w,EM_LINEINDEX,WPARAM(i),0)):-1L;};
    auto codeAt=[&](LONG i){
        LONG cp=index(i);if(cp<0||FAILED(range.p->SetRange(cp,cp+1)))return false;
        ComRelease<ITextFont> f;if(FAILED(range.p->GetFont(&f.p))||!f.p)return false;
        LONG color=0;return SUCCEEDED(f.p->GetBackColor(&color))&&isCodeColor(COLORREF(color));
    };
    auto topAt=[&](LONG i,LONG& y){LONG cp=index(i);if(cp<0)return false;POINTL point{};point.y=LONG_MIN;
        SendMessageW(w,EM_POSFROMCHAR,(WPARAM)&point,LPARAM(cp));if(point.y==LONG_MIN)return false;y=point.y;return true;};
    auto endAt=[&](LONG i,LONG top){LONG cp=index(i);LONG x=0,y=0; 
        if(cp>=0&&SUCCEEDED(range.p->SetRange(cp,cp+1))&&SUCCEEDED(range.p->GetPoint(tomStart|tomClientCoord|tomAllowOffClient|TA_BOTTOM|TA_LEFT,&x,&y))&&y>top)return y;
        return top+scale(16,GetDpiForWindow(w));
    };
    std::vector<CodeBand> bands;
    struct VisualLine {LONG cp,end,top,bottom;};std::vector<VisualLine> lines;
    bool previous=codeAt(first-1);
    for(LONG i=first;i<count;++i){
        LONG top=0;if(!topAt(i,top)||top>=client.bottom)break;
        LONG bottom=0;if(!topAt(i+1,bottom)||bottom<=top)bottom=endAt(i,top)+(codeAt(i)?scale(4,GetDpiForWindow(w)):0);
        LONG cp=index(i), nextCp=index(i+1);if(nextCp<0){GETTEXTLENGTHEX gl{GTL_NUMCHARS|GTL_PRECISE,1200};nextCp=LONG(SendMessageW(w,EM_GETTEXTLENGTHEX,(WPARAM)&gl,0));}
        lines.push_back({cp,nextCp,top,bottom});bool code=codeAt(i);
        if(code&&bottom>0){
            bool next=codeAt(i+1);
            if(!bands.empty()&&previous&&bands.back().bottom==top){bands.back().bottom=bottom;bands.back().capBottom=!next;}
            else bands.push_back({top-(previous?0:scale(4,GetDpiForWindow(w))),bottom,!previous,!next});
        }
        previous=code;
        if(bottom>=client.bottom)break;
    }
    // Match rectangles are decoration only (never written to RTF).
    std::vector<RECT> highlights;auto query=windowText(GetDlgItem(mainWindow,ID_SEARCH));
    if(!query.empty()&&!lines.empty()){
        LONG from=std::max(0L,lines.front().cp-LONG(query.size())),until=lines.back().end;
        while(from<until&&highlights.size()<4096){FINDTEXTEXW ft{};ft.chrg={from,until};ft.lpstrText=query.data();
            auto found=SendMessageW(w,EM_FINDTEXTEXW,FR_DOWN,(LPARAM)&ft);if(found<0||ft.chrgText.cpMax<=from)break;
            for(const auto& row:lines){LONG a=std::max(row.cp,ft.chrgText.cpMin),z=std::min(row.end,ft.chrgText.cpMax);if(z<=a)continue;
                POINTL p{},q{};SendMessageW(w,EM_POSFROMCHAR,(WPARAM)&p,a);SendMessageW(w,EM_POSFROMCHAR,(WPARAM)&q,z);
                if(q.y!=p.y){LONG x=0,y=0;if(SUCCEEDED(range.p->SetRange(z-1,z))&&SUCCEEDED(range.p->GetPoint(tomStart|tomClientCoord|tomAllowOffClient|TA_TOP|TA_RIGHT,&x,&y)))q.x=x;else continue;}
                if(q.x>p.x)highlights.push_back({p.x,row.top,q.x,row.bottom});
            }from=ft.chrgText.cpMax;
        }
    }clearSecret(query);
    if(bands.empty()&&highlights.empty())return;
    const int pad=scale(3,GetDpiForWindow(w));const LONG left=pad,right=client.right-pad;
    const LONG width=right-left,height=client.bottom;
    if(width<=0||height<=0||uint64_t(width)*uint64_t(height)>32000000)return;
    HDC dc=GetDC(w);if(!dc)return;HDC mem=CreateCompatibleDC(dc);
    BITMAPINFO bmi{};bmi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bmi.bmiHeader.biWidth=width;bmi.bmiHeader.biHeight=-height;bmi.bmiHeader.biPlanes=1;bmi.bmiHeader.biBitCount=32;bmi.bmiHeader.biCompression=BI_RGB;
    void* pixels=nullptr;HBITMAP bmp=mem?CreateDIBSection(dc,&bmi,DIB_RGB_COLORS,&pixels,nullptr,0):nullptr;
    if(bmp&&pixels){
        auto old=SelectObject(mem,bmp);
        // Recolor only background pixels, preserving RichEdit glyphs, selection, IME and caret.
        if(BitBlt(mem,0,0,width,height,dc,left,0,SRCCOPY)){
            GdiFlush();auto* data=static_cast<DWORD*>(pixels);
            const DWORD base=dibColor(EDIT),legacy=dibColor(LEGACY_CODE_BG),bg=dibColor(CODE_BG),border=dibColor(CODE_BORDER);
            for(const auto& b:bands){LONG t=std::clamp(b.top,0L,height),z=std::clamp(b.bottom,0L,height);if(z<=t)continue;
                for(LONG y=t;y<z;++y){DWORD* row=data+size_t(y)*size_t(width);
                    for(LONG x=0;x<width;++x){DWORD c=row[x]&0xffffff;if(c==base||c==legacy)row[x]=bg;}
                    row[0]=border;row[width-1]=border;
                }
                auto edge=[&](LONG y){DWORD* row=data+size_t(y)*size_t(width);for(LONG x=0;x<width;++x)if((row[x]&0xffffff)==bg)row[x]=border;};
                if(b.capTop&&b.top>=0)edge(t);
                if(b.capBottom&&b.bottom<=height)edge(z-1);
                
            }
            for(const auto& h:highlights){LONG x0=std::clamp(h.left-left,0L,width),x1=std::clamp(h.right-left,0L,width),y0=std::clamp(h.top,0L,height),y1=std::clamp(h.bottom,0L,height);
                const DWORD yellow=dibColor(RGB(112,82,20));for(LONG y=y0;y<y1;++y){DWORD* row=data+size_t(y)*size_t(width);for(LONG x=x0;x<x1;++x){DWORD c=row[x]&0xffffff;if(c==base||c==legacy||c==bg)row[x]=yellow;}}
            }
            BitBlt(dc,left,0,width,height,mem,0,0,SRCCOPY);GdiFlush();SecureZeroMemory(pixels,size_t(width)*size_t(height)*sizeof(DWORD));
        }
        SelectObject(mem,old);DeleteObject(bmp);
    }
    if(mem)DeleteDC(mem);ReleaseDC(w,dc);
}
CHARRANGE editorSelection(HWND e){CHARRANGE r{};SendMessageW(e,EM_EXGETSEL,0,(LPARAM)&r);return r;}
bool hasSelection(HWND e){auto r=editorSelection(e);return r.cpMin!=r.cpMax;}
bool copyUserSelection(HWND e,bool enabled){if(!enabled||!hasSelection(e))return false;SendMessageW(e,WM_COPY,0,0);return true;}
bool deleteSelection(HWND e){if(!hasSelection(e))return false;SendMessageW(e,EM_REPLACESEL,TRUE,(LPARAM)L"");return true;}
bool selectionKey(WPARAM key){return key==VK_LEFT||key==VK_RIGHT||key==VK_UP||key==VK_DOWN||key==VK_HOME||key==VK_END||key==VK_PRIOR||key==VK_NEXT;}
LRESULT CALLBACK editorSubclass(HWND w,UINT m,WPARAM a,LPARAM l,UINT_PTR id,DWORD_PTR data){
    const bool autoCopy=data&&*reinterpret_cast<const bool*>(data);
    if(m==WM_NCDESTROY){RemoveWindowSubclass(w,editorSubclass,id);return DefSubclassProc(w,m,a,l);}
    if(m==WM_RBUTTONDOWN){SetFocus(w);if(!hasSelection(w)){POINTL p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};LONG cp=LONG(SendMessageW(w,EM_CHARFROMPOS,0,(LPARAM)&p));if(cp>=0)SendMessageW(w,EM_SETSEL,cp,cp);}return 0;}
    if(m==WM_RBUTTONUP){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(w,&p);SendMessageW(GetParent(w),EDITOR_CONTEXT_MSG,0,MAKELPARAM(p.x,p.y));return 0;}
    if(m==WM_CONTEXTMENU){SendMessageW(GetParent(w),EDITOR_CONTEXT_MSG,0,l);return 0;}
    if(m==WM_PAINT&&GetUpdateRect(w,nullptr,FALSE)){
        InvalidateRect(w,nullptr,TRUE);
        bool hidden=HideCaret(w)!=FALSE;auto result=DefSubclassProc(w,m,a,l);
        try{paintCodeBands(w);}catch(...){/* Decoration never blocks editing. */}
        if(hidden)ShowCaret(w);return result;
    }
    if(m==WM_PASTE||(m==WM_KEYDOWN&&a=='V'&&(GetKeyState(VK_CONTROL)&0x8000))||(m==WM_KEYDOWN&&a==VK_INSERT&&(GetKeyState(VK_SHIFT)&0x8000))){SendMessageW(w,EM_PASTESPECIAL,CF_UNICODETEXT,0);return 0;}
    bool keyboard=autoCopy&&m==WM_KEYDOWN&&selectionKey(a)&&(GetKeyState(VK_SHIFT)<0);
    CHARRANGE before{};if(keyboard)before=editorSelection(w);
    auto result=DefSubclassProc(w,m,a,l);
    if(autoCopy&&m==WM_LBUTTONUP)copyUserSelection(w,true);
    if(keyboard){auto after=editorSelection(w);if(after.cpMin!=before.cpMin||after.cpMax!=before.cpMax)copyUserSelection(w,true);}
    if(m==WM_VSCROLL||m==WM_MOUSEWHEEL||m==EM_SCROLL||m==EM_LINESCROLL||m==EM_SCROLLCARET||m==WM_SIZE)InvalidateRect(w,nullptr,FALSE);
    return result;
}
LRESULT CALLBACK searchSubclass(HWND w,UINT m,WPARAM a,LPARAM l,UINT_PTR,DWORD_PTR){
    if(m==WM_KEYDOWN&&a==VK_RETURN){SendMessageW(mainWindow,WM_COMMAND,NEXT_SEARCH,0);return 0;}if(m==WM_KEYDOWN&&a==VK_ESCAPE){SetWindowTextW(w,L"");return 0;}return DefSubclassProc(w,m,a,l);
}
LRESULT CALLBACK ownerButtonSubclass(HWND w,UINT m,WPARAM a,LPARAM l,UINT_PTR id,DWORD_PTR hovering){
    if(m==WM_MOUSEMOVE&&!hovering){TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);SetWindowSubclass(w,ownerButtonSubclass,id,1);InvalidateRect(w,nullptr,FALSE);}
    if(m==WM_MOUSELEAVE){SetWindowSubclass(w,ownerButtonSubclass,id,0);InvalidateRect(w,nullptr,FALSE);}
    if(m==WM_NCDESTROY)RemoveWindowSubclass(w,ownerButtonSubclass,id);
    return DefSubclassProc(w,m,a,l);
}
COLORREF mixColor(COLORREF from,COLORREF to,ULONGLONG elapsed,ULONGLONG duration){
    if(!duration||elapsed>=duration)return to;
    auto mix=[&](BYTE a,BYTE b){return BYTE((ULONGLONG(a)*(duration-elapsed)+ULONGLONG(b)*elapsed)/duration);};
    return RGB(mix(GetRValue(from),GetRValue(to)),mix(GetGValue(from),GetGValue(to)),mix(GetBValue(from),GetBValue(to)));
}
struct Button {HWND hwnd=nullptr;UINT id;const wchar_t* en;const wchar_t* zh;int width;int row;};
struct UI {
    HWND w=nullptr,tree=nullptr,editor=nullptr,search=nullptr,unlock=nullptr,nextSearch=nullptr;UINT dpi=96;HFONT uiFont=nullptr,titleFont=nullptr,smallFont=nullptr,toolbarFont=nullptr,menuFont=nullptr,treeFont=nullptr,editorHostFont=nullptr;bool grayscaleAA=true,autoCopy=false,contextMenuOpen=false;
    Book b;CryptoKey key;Handle fileLock;std::array<uint8_t,32> expectedHash{};bool knownVersion=false;std::wstring path,ini;bool locked=false,dirty=false,contentDirty=false,editDirty=false,loading=false,splitDrag=false,treeDrag=false,idleLockDeferred=false;size_t dragFrom=0;
    uint32_t current=0;int split=235;ULONGLONG lastInput=0,savedAt=0;UINT openMenu=0,pendingMenu=0;POINT menuPoint{};static inline UI* menuOwner=nullptr;std::wstring status,bodyFace=L"Segoe UI",codeFace=L"Consolas";int bodyPt=12,codePt=11;FontSpec menuSpec{L"Segoe UI",9},toolbarSpec{L"Segoe UI",9},treeSpec{L"Segoe UI",10};std::wstring searchQuery;LONG searchEnd=-1;size_t searchPage=SIZE_MAX;
    std::vector<HTREEITEM> items;
    std::vector<Button> buttons{
        {nullptr,FILE_MENU,L"File",L"文件",54,0},{nullptr,EDIT_MENU,L"Edit",L"编辑",55,0},{nullptr,PAGE_MENU,L"Page",L"页面",57,0},{nullptr,SETTINGS_MENU,L"Settings",L"设置",72,0},{nullptr,HELP_MENU,L"Help",L"帮助",54,0},
        {nullptr,NEW_NODE,L"+ Page",L"+ 页面",76,1},{nullptr,NEW_CHILD,L"+ Child",L"+ 子页",76,1},{nullptr,SAVE_BOOK,L"Save",L"保存",56,1},{nullptr,UNDO_TEXT,L"↶",L"↶",35,1},{nullptr,REDO_TEXT,L"↷",L"↷",35,1},
        {nullptr,BOLD_TEXT,L"B",L"B",35,1},{nullptr,ITALIC_TEXT,L"I",L"I",35,1},{nullptr,UNDERLINE_TEXT,L"U",L"U",35,1},{nullptr,TEXT_COLOR,L"A ▾",L"A ▾",43,1},{nullptr,CODE_TEXT,L"</> Code",L"</> 代码",87,1},{nullptr,LOCK_BOOK,L"Lock",L"锁定",62,1}};
    int px(int n) const{return scale(n,dpi);}
    int menuExtra()const{return std::max(0,menuSpec.pt-9)*2;}
    int toolbarExtra()const{return std::max(0,toolbarSpec.pt-9)*2;}
    int headerExtra()const{return menuExtra()+toolbarExtra();}
    int buttonWidth(const Button& bt)const{return px(bt.width*std::max(9,bt.row?toolbarSpec.pt:menuSpec.pt)/9);}
    int minWidth()const{int menuWidth=px(24),toolbarWidth=px(24);for(const auto& bt:buttons)(bt.row?toolbarWidth:menuWidth)+=buttonWidth(bt)+px(3);return std::max(px(680),std::max(menuWidth,toolbarWidth)+px(16));}
    void error(const std::exception& e){MessageBoxW(w,wide(e.what()).c_str(),L"dotPad",MB_ICONERROR|MB_OK);}
    void setStatus(std::wstring s){status=std::move(s);InvalidateRect(w,nullptr,FALSE);}
    void redrawSave(){if(auto button=GetDlgItem(w,SAVE_BOOK))InvalidateRect(button,nullptr,FALSE);}
    void resetSavePulse(){savedAt=0;if(w)KillTimer(w,2);redrawSave();}
    void mark(bool content=true){if(loading||locked)return;dirty=true;
        if(content){contentDirty=true;resetSavePulse();status=tr(L"Unsaved changes",L"有未保存的修改");}
        InvalidateRect(w,nullptr,FALSE);redrawSave();
    }
    bool hasUnsavedContent()const{return contentDirty||editDirty;}
    void savedFeedback(){contentDirty=false;idleLockDeferred=false;savedAt=GetTickCount64();setStatus(tr(L"Saved",L"已保存"));redrawSave();SetTimer(w,2,40,nullptr);}
    void animateSave(){if(!savedAt||GetTickCount64()-savedAt>=900){resetSavePulse();return;}redrawSave();}

    void cleanBook(){for(auto& p:b.pages){clearSecret(p.title);clearSecret(p.text);clearSecret(p.rtf);clearSecret(p.legacyMeta);}clearSecret(b.quickPath);b.pages.clear();b.selected=0;}
    void config(){
        wchar_t mod[32768]{};GetModuleFileNameW(nullptr,mod,32768);ini=(std::filesystem::path(mod).parent_path()/L"dotPad.ini").wstring();
        auto get=[&](LPCWSTR name,LPCWSTR fallback){wchar_t s[512];GetPrivateProfileStringW(L"UI",name,fallback,s,512,ini.c_str());return std::wstring(s);};
        chinese=GetPrivateProfileIntW(L"UI",L"Chinese",PRIMARYLANGID(GetUserDefaultUILanguage())==LANG_CHINESE,ini.c_str())!=0;
        grayscaleAA=GetPrivateProfileIntW(L"UI",L"GrayscaleAA",1,ini.c_str())!=0;
        autoCopy=GetPrivateProfileIntW(L"UI",L"AutoCopy",0,ini.c_str())!=0;
        split=std::clamp(int(GetPrivateProfileIntW(L"UI",L"Split",235,ini.c_str())),160,600);
        menuSpec={get(L"MenuFont",L"Segoe UI"),std::clamp(int(GetPrivateProfileIntW(L"UI",L"MenuSize",9,ini.c_str())),8,18)};
        toolbarSpec={get(L"ToolbarFont",L"Segoe UI"),std::clamp(int(GetPrivateProfileIntW(L"UI",L"ToolbarSize",9,ini.c_str())),8,18)};
        treeSpec={get(L"TreeFont",L"Segoe UI"),std::clamp(int(GetPrivateProfileIntW(L"UI",L"TreeSize",10,ini.c_str())),8,18)};
        bodyFace=get(L"BodyFont",L"Segoe UI");codeFace=get(L"CodeFont",L"Consolas");bodyPt=std::clamp(int(GetPrivateProfileIntW(L"UI",L"BodySize",12,ini.c_str())),8,36);codePt=std::clamp(int(GetPrivateProfileIntW(L"UI",L"CodeSize",11,ini.c_str())),8,36);
    }
    void writeConfig(){
        if(GetFileAttributesW(ini.c_str())==INVALID_FILE_ATTRIBUTES){Handle f(CreateFileW(ini.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));if(f){WORD bom=0xfeff;DWORD got;WriteFile(f.h,&bom,sizeof bom,&got,nullptr);}}
        auto put=[&](LPCWSTR n,const std::wstring& v){WritePrivateProfileStringW(L"UI",n,v.c_str(),ini.c_str());};
        put(L"AutoCopy",autoCopy?L"1":L"0");put(L"GrayscaleAA",grayscaleAA?L"1":L"0");put(L"MenuFont",menuSpec.face);put(L"MenuSize",std::to_wstring(menuSpec.pt));put(L"ToolbarFont",toolbarSpec.face);put(L"ToolbarSize",std::to_wstring(toolbarSpec.pt));put(L"TreeFont",treeSpec.face);put(L"TreeSize",std::to_wstring(treeSpec.pt));put(L"LastNotebook",path);put(L"Chinese",chinese?L"1":L"0");put(L"Split",std::to_wstring(split));put(L"BodyFont",bodyFace);put(L"CodeFont",codeFace);put(L"BodySize",std::to_wstring(bodyPt));put(L"CodeSize",std::to_wstring(codePt));
        RECT r{};GetWindowRect(w,&r);if(!IsZoomed(w)&&!IsIconic(w)){put(L"X",std::to_wstring(r.left));put(L"Y",std::to_wstring(r.top));put(L"Width",std::to_wstring(r.right-r.left));put(L"Height",std::to_wstring(r.bottom-r.top));}put(L"Maximized",IsZoomed(w)?L"1":L"0");
    }
    void fonts(){
        if(uiFont)DeleteObject(uiFont);if(titleFont)DeleteObject(titleFont);if(smallFont)DeleteObject(smallFont);if(toolbarFont)DeleteObject(toolbarFont);if(menuFont)DeleteObject(menuFont);if(treeFont)DeleteObject(treeFont);
        uiFont=font(dpi,10);titleFont=font(dpi,18,L"Segoe UI",FW_SEMIBOLD);smallFont=font(dpi,9);toolbarFont=font(dpi,toolbarSpec.pt,toolbarSpec.face.c_str());menuFont=font(dpi,menuSpec.pt,menuSpec.face.c_str());treeFont=font(dpi,treeSpec.pt,treeSpec.face.c_str());
        for(HWND c:{search,unlock})if(c)SendMessageW(c,WM_SETFONT,(WPARAM)uiFont,TRUE);
        if(tree){SendMessageW(tree,WM_SETFONT,(WPARAM)treeFont,TRUE);TreeView_SetItemHeight(tree,px(std::max(25,treeSpec.pt*2+6)));}
    }
    void make(){
        dpi=GetDpiForWindow(w);darkWindow(w);
        tree=CreateWindowExW(0,WC_TREEVIEWW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|TVS_HASBUTTONS|TVS_LINESATROOT|TVS_SHOWSELALWAYS|TVS_FULLROWSELECT|TVS_NOHSCROLL,0,0,0,0,w,(HMENU)(INT_PTR)ID_TREE,instance,nullptr);
        TreeView_SetBkColor(tree,PANEL);TreeView_SetTextColor(tree,FG);TreeView_SetLineColor(tree,BORDER);SetWindowTheme(tree,L"DarkMode_Explorer",nullptr);
        search=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,w,(HMENU)(INT_PTR)ID_SEARCH,instance,nullptr);SetWindowSubclass(search,searchSubclass,1,0);SendMessageW(search,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));SendMessageW(search,EM_SETLIMITTEXT,1024,0);
        editor=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|ES_NOHIDESEL|ES_WANTRETURN,0,0,0,0,w,(HMENU)(INT_PTR)ID_EDITOR,instance,nullptr);
        require(tree&&search&&editor,"Cannot create native controls");
        // Request grayscale rasterization before any rich text is loaded. WM_SETFONT
        // on an existing RichEdit document can normalize styles and undo history.
        if(grayscaleAA){editorHostFont=font(dpi,bodyPt,bodyFace.c_str(),FW_NORMAL,ANTIALIASED_QUALITY);if(editorHostFont)SendMessageW(editor,WM_SETFONT,(WPARAM)editorHostFont,FALSE);}
        SendMessageW(editor,EM_SETBKGNDCOLOR,0,EDIT);SendMessageW(editor,EM_EXLIMITTEXT,0,LONG(MaxFile/4));SendMessageW(editor,EM_SETEVENTMASK,0,ENM_CHANGE|ENM_SELCHANGE|ENM_LINK);
        SendMessageW(editor,EM_AUTOURLDETECT,AURL_ENABLEURL,0);SetWindowTheme(editor,L"DarkMode_Explorer",nullptr);SetWindowSubclass(editor,editorSubclass,1,reinterpret_cast<DWORD_PTR>(&autoCopy));
        for(auto& btt:buttons){btt.hwnd=CreateWindowExW(0,L"BUTTON",L"",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW|WS_TABSTOP,0,0,0,0,w,(HMENU)(INT_PTR)btt.id,instance,nullptr);SetWindowSubclass(btt.hwnd,ownerButtonSubclass,1,0);}
        unlock=CreateWindowExW(0,L"BUTTON",L"",WS_CHILD|BS_OWNERDRAW|WS_TABSTOP,0,0,0,0,w,(HMENU)UNLOCK_BOOK,instance,nullptr);
        nextSearch=CreateWindowExW(0,L"BUTTON",L"",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW|WS_TABSTOP,0,0,0,0,w,(HMENU)(INT_PTR)NEXT_SEARCH,instance,nullptr);SetWindowSubclass(unlock,ownerButtonSubclass,1,0);SetWindowSubclass(nextSearch,ownerButtonSubclass,1,0);fonts();labels();newBook();SetTimer(w,1,1000,nullptr);lastInput=GetTickCount64();
    }
    void labels(){SendMessageW(search,EM_SETCUEBANNER,TRUE,(LPARAM)tr(L"Find notes…",L"搜索笔记…"));for(auto& x:buttons)SetWindowTextW(x.hwnd,tr(x.en,x.zh));SetWindowTextW(unlock,tr(L"Unlock notebook",L"解锁笔记"));SetWindowTextW(nextSearch,tr(L"Next · F3",L"下一项 · F3"));InvalidateRect(w,nullptr,TRUE);}
    void layout(){
        RECT r;GetClientRect(w,&r);int W=r.right,H=r.bottom,s=std::clamp(px(split),px(155),std::max(px(155),W-px(230)));
        int x=px(10),row=0;for(auto& bt:buttons){if(bt.row!=row){row=bt.row;x=px(10);}MoveWindow(bt.hwnd,x,px(row?39+menuExtra():5),buttonWidth(bt),px(row?31+toolbarExtra():26+menuExtra()),TRUE);x+=buttonWidth(bt)+px(3);}
        MoveWindow(search,s+px(22),px(88+headerExtra()),std::max(1,W-s-px(142)),px(28),TRUE);MoveWindow(nextSearch,W-px(109),px(88+headerExtra()),px(88),px(28),TRUE);MoveWindow(tree,px(6),px(116+headerExtra()),std::max(1,s-px(12)),std::max(1,H-px(146+headerExtra())),TRUE);
        MoveWindow(editor,s+px(22),px(194+headerExtra()),std::max(1,W-s-px(40)),std::max(1,H-px(226+headerExtra())),TRUE);
        RECT er{};GetClientRect(editor,&er);er.left+=px(12);er.top+=px(5);er.right=std::max(er.left+1,er.right-px(12));er.bottom=std::max(er.top+1,er.bottom-px(5));SendMessageW(editor,EM_SETRECT,0,(LPARAM)&er);
        MoveWindow(unlock,(W-px(175))/2,H/2+px(20),px(175),px(38),TRUE);InvalidateRect(w,nullptr,TRUE);
    }
    int splitPixel(){RECT r{};GetClientRect(w,&r);return std::clamp(px(split),px(155),std::max(px(155),int(r.right)-px(230)));}
    CHARFORMAT2W formatting(bool code=false){
        CHARFORMAT2W c{};c.cbSize=sizeof(c);c.dwMask=CFM_FACE|CFM_SIZE|CFM_COLOR|CFM_BACKCOLOR|CFM_BOLD|CFM_ITALIC|CFM_UNDERLINE;
        c.yHeight=(code?codePt:bodyPt)*20;c.crTextColor=code?CODE_FG:FG;c.crBackColor=code?CODE_BG:EDIT;c.bCharSet=DEFAULT_CHARSET;wcsncpy_s(c.szFaceName,LF_FACESIZE,(code?codeFace:bodyFace).c_str(),_TRUNCATE);return c;
    }
    void configureEditor(){
        SendMessageW(editor,EM_SETBKGNDCOLOR,0,EDIT);auto c=formatting();SendMessageW(editor,EM_SETCHARFORMAT,SCF_DEFAULT,(LPARAM)&c);
    }
    void applyStyles(bool fonts){bool was=loading;loading=true;try{styleParagraphs(editor,{bodyFace,bodyPt},{codeFace,codePt},fonts);}catch(...){loading=was;throw;}loading=was;InvalidateRect(editor,nullptr,FALSE);}
    void capture(){
        if(locked||!editDirty||current>=b.pages.size())return;
        applyStyles(false);auto r=rtfOut(editor);auto t=editorText(editor);auto utf=narrow(t);clearSecret(t);
        auto& p=b.pages[current];clearSecret(p.rtf);clearSecret(p.text);p.rtf=std::move(r);p.text=std::move(utf);editDirty=false;
    }
    void loadPage(size_t i){
        if(i>=b.pages.size())return;bool old=loading;loading=true;
        try{
            SendMessageW(editor,WM_SETREDRAW,FALSE,0);SetWindowTextW(editor,L"");configureEditor();
            auto& p=b.pages[i];if(p.rtf.empty()){auto t=wide(p.text);SetWindowTextW(editor,t.c_str());clearSecret(t);}else rtfIn(editor,p.rtf);applyStyles(true);
            SendMessageW(editor,EM_SETSEL,0,0);SendMessageW(editor,EM_SCROLLCARET,0,0);SendMessageW(editor,EM_EMPTYUNDOBUFFER,0,0);
            current=uint32_t(i);b.selected=current;editDirty=false;
            SendMessageW(editor,WM_SETREDRAW,TRUE,0);InvalidateRect(editor,nullptr,TRUE);loading=old;InvalidateRect(w,nullptr,FALSE);
        }catch(...){SendMessageW(editor,WM_SETREDRAW,TRUE,0);loading=old;throw;}
    }
    void rebuild(size_t select){
        bool old=loading;loading=true;SendMessageW(tree,WM_SETREDRAW,FALSE,0);TreeView_DeleteAllItems(tree);items.clear();items.reserve(b.pages.size());
        HTREEITEM parents[100]{};
        for(size_t i=0;i<b.pages.size();++i){
            const auto& p=b.pages[i];auto t=wide(p.title);TVINSERTSTRUCTW x{};x.hParent=p.level==1?TVI_ROOT:parents[p.level-1];x.hInsertAfter=TVI_LAST;x.item.mask=TVIF_TEXT|TVIF_PARAM;x.item.pszText=t.data();x.item.lParam=LPARAM(i);
            HTREEITEM item=TreeView_InsertItem(tree,&x);if(!item){SendMessageW(tree,WM_SETREDRAW,TRUE,0);loading=old;throw std::runtime_error("Cannot create tree item");}parents[p.level]=item;items.push_back(item);
        }
        for(size_t i=0;i<items.size();++i)if(b.pages[i].expanded)TreeView_Expand(tree,items[i],TVE_EXPAND);
        if(select<items.size()){TreeView_SelectItem(tree,items[select]);TreeView_EnsureVisible(tree,items[select]);}
        SendMessageW(tree,WM_SETREDRAW,TRUE,0);InvalidateRect(tree,nullptr,TRUE);loading=old;loadPage(select);
    }
    void showLocked(bool l){
        locked=l;ShowWindow(tree,l?SW_HIDE:SW_SHOW);ShowWindow(editor,l?SW_HIDE:SW_SHOW);ShowWindow(search,l?SW_HIDE:SW_SHOW);ShowWindow(nextSearch,l?SW_HIDE:SW_SHOW);ShowWindow(unlock,l?SW_SHOW:SW_HIDE);
        for(auto& bt:buttons)EnableWindow(bt.hwnd,!l||bt.id==FILE_MENU||bt.id==HELP_MENU);
        SetWindowTextW(w,L"dotPad 1.0.0");InvalidateRect(w,nullptr,TRUE);if(l)SetFocus(unlock);
    }
    void adopt(Book book,std::wstring p,CryptoKey k,Handle h,bool unsaved){
        loading=true;SetWindowTextW(editor,L"");SendMessageW(editor,EM_EMPTYUNDOBUFFER,0,0);TreeView_DeleteAllItems(tree);cleanBook();b=std::move(book);key=std::move(k);fileLock=std::move(h);path=std::move(p);knownVersion=false;loading=false;
        showLocked(false);dirty=contentDirty=unsaved;editDirty=false;resetSavePulse();idleLockDeferred=false;status.clear();SetWindowTextW(search,L"");clearSecret(searchQuery);searchPage=SIZE_MAX;searchEnd=-1;rebuild(b.selected);
    }
    void newBook(){Book book;Page p;p.title=narrow(tr(L"Untitled",L"未命名"));book.pages.push_back(std::move(p));adopt(std::move(book),L"",CryptoKey{},Handle{},false);}
    bool saveTo(const std::wstring& dest,const CryptoKey& k,bool existing){
        capture();
        if(existing){auto old=readFile(dest);auto sum=digest(old.data(),old.size());clearSecret(old);require(knownVersion&&sum==expectedHash,"Document changed outside dotPad; use Save As to preserve your changes");}
        auto data=pack(b,k);try{auto sum=digest(data.data(),data.size());atomicSave(dest,data,existing);expectedHash=sum;knownVersion=true;}catch(...){clearSecret(data);throw;}clearSecret(data);return true;
    }
    bool saveAsNew(const CryptoKey& k,std::wstring suggestion=L"Notes.dpad"){
        auto dest=chooseFile(true,BookFilter,L"dpad",suggestion.c_str());if(dest.empty())return false;
        if(GetFileAttributesW(dest.c_str())!=INVALID_FILE_ATTRIBUTES){MessageBoxW(w,tr(L"Choose a new filename. Existing notebooks are never overwritten by Save As.",L"请选择新文件名。另存为不会覆盖已有笔记。"),L"dotPad",MB_ICONWARNING);return false;}
        auto h=lockFile(dest);saveTo(dest,k,false);fileLock=std::move(h);path=dest;dirty=false;savedFeedback();return true;
    }
    bool save(){
        if(locked)return true;if(path.empty())return saveAsNew(key);if(!dirty&&!editDirty){savedFeedback();return true;}
        saveTo(path,key,true);dirty=false;savedFeedback();return true;
    }
    bool allowClose(){
        if(locked||!hasUnsavedContent())return true;
        int choice=MessageBoxW(w,tr(L"Save changes to this notebook?",L"是否保存当前笔记的修改？"),L"dotPad",MB_YESNOCANCEL|MB_ICONQUESTION);
        if(choice==IDCANCEL)return false;if(choice==IDYES)return save();return true;
    }
    bool openPath(const std::wstring& p){
        bool same=!path.empty()&&CompareStringOrdinal(p.c_str(),-1,path.c_str(),-1,TRUE)==CSTR_EQUAL;
        if(same&&!locked)return true;
        Handle h;if(!same)h=lockFile(p);auto data=readFile(p);
        Book book;CryptoKey k;std::array<uint8_t,32> sum{};
        try{
            auto header=parseHeader(data);
            if(header.encrypted){
                int failed=0;
                auto result=unlockEncrypted(data,header,[&](int attempt){
                    std::wstring label=attempt==0?tr(L"Enter password (3 attempts)",L"请输入密码（最多 3 次）"):
                        tr(L"Unable to unlock. Attempts remaining: ",L"未能解锁，请重试。剩余次数：")+std::to_wstring(PasswordAttempts-attempt);
                    return prompt(tr(L"Encrypted notebook",L"加密笔记"),std::move(label),{},true);
                },failed);
                if(!result){clearSecret(data);if(failed==PasswordAttempts)MessageBoxW(w,
                    tr(L"Unable to unlock after 3 attempts. Please check your password and try opening again. The file was not changed.",
                       L"三次尝试均未能解锁。请检查密码后重新打开笔记。文件未被修改。"),
                    L"dotPad",MB_OK|MB_ICONINFORMATION);return false;}
                book=std::move(result->book);k=std::move(result->key);
            }else book=unpack(data,k);
            sum=digest(data.data(),data.size());
        }catch(...){clearSecret(data);throw;}
        clearSecret(data);
        if(same)h=std::move(fileLock);adopt(std::move(book),p,std::move(k),std::move(h),false);expectedHash=sum;knownVersion=true;return true;
    }
    void importPath(const std::wstring& p){
        auto data=readFile(p);
        UINT cp=CP_ACP;
        if(data.size()>7&&data[6]==' '){auto code=prompt(tr(L"ANSI encoding",L"ANSI 字符编码"),tr(L"Code page (936 = GBK; 1252 = Western; 0 = system)",L"代码页（936 = GBK；1252 = 西文；0 = 系统）"),std::to_wstring(GetACP()));if(!code)return;wchar_t* end=nullptr;unsigned long n=wcstoul(code->c_str(),&end,10);require(end&&*end==0&&n<=65535&&(n==0||IsValidCodePage(UINT(n))),"Invalid code page");cp=UINT(n);}
        auto book=importLegacy(data,[cp](std::string_view s){return narrow(wide(s,cp));});clearSecret(data);
        auto count=book.pages.size();adopt(std::move(book),L"",CryptoKey{},Handle{},true);setStatus(std::to_wstring(count)+tr(L" pages imported · source unchanged",L" 页已导入 · 原文件未修改"));
    }
    void import(){if(!allowClose())return;auto p=chooseFile(false,ImportFilter,L"lst");if(!p.empty())importPath(p);}
    void openAny(const std::wstring& p){auto ext=std::filesystem::path(p).extension().wstring();if(CompareStringOrdinal(ext.c_str(),-1,L".lst",-1,TRUE)==CSTR_EQUAL||CompareStringOrdinal(ext.c_str(),-1,L".help",-1,TRUE)==CSTR_EQUAL)importPath(p);else openPath(p);}
    void encrypt(){
        if(locked)return;auto p=prompt(tr(L"Encrypt notebook",L"加密笔记"),tr(L"New password (at least 12 characters)",L"新密码（至少 12 个字符）"),{},true);if(!p)return;
        auto q=prompt(tr(L"Confirm password",L"确认密码"),tr(L"Repeat password",L"再次输入密码"),{},true);
        if(!q){clearSecret(*p);return;}if(p->size()<12||*p!=*q){clearSecret(*p);clearSecret(*q);throw std::runtime_error("Passwords differ or are shorter than 12 characters");}
        clearSecret(*q);CryptoKey k;try{k=newKey(*p);}catch(...){clearSecret(*p);throw;}clearSecret(*p);
        MessageBoxW(w,tr(L"Save an encrypted copy to a NEW file. The original and its backups are not removed.",L"请选择新文件保存加密副本。原笔记及其旧备份不会被删除。"),L"dotPad",MB_ICONINFORMATION);
        if(saveAsNew(k,L"Private.dpad")){key=std::move(k);InvalidateRect(w,nullptr,TRUE);}
    }
    void lock(bool automatic=false){
        if(locked)return;if(!key.active){if(!automatic)encrypt();return;}
        if(automatic){
            if(hasUnsavedContent()){
                if(!idleLockDeferred){idleLockDeferred=true;setStatus(tr(L"Auto-lock paused: unsaved changes",L"有未保存的修改，暂缓自动锁定"));}
                return;
            }
        }else if(!allowClose())return;
        loading=true;SetWindowTextW(editor,L"");SendMessageW(editor,EM_EMPTYUNDOBUFFER,0,0);TreeView_DeleteAllItems(tree);SetWindowTextW(search,L"");clearSecret(searchQuery);searchPage=SIZE_MAX;searchEnd=-1;items.clear();cleanBook();key.reset();loading=false;dirty=contentDirty=editDirty=false;idleLockDeferred=false;resetSavePulse();status.clear();showLocked(true);
    }
    void exportPage(bool rich){
        if(locked)return;capture();if(key.active&&MessageBoxW(w,tr(L"Export creates an UNENCRYPTED file. Continue?",L"导出会生成未加密文件。继续吗？"),L"dotPad",MB_YESNO|MB_ICONWARNING)!=IDYES)return;
        auto dest=chooseFile(true,rich?L"Rich Text (*.rtf)\0*.rtf\0\0":L"UTF-8 Text (*.txt)\0*.txt\0\0",rich?L"rtf":L"txt",rich?L"Page.rtf":L"Page.txt");if(dest.empty())return;
        if(GetFileAttributesW(dest.c_str())!=INVALID_FILE_ATTRIBUTES)throw std::runtime_error("Export requires a new filename");
        auto text=rich?rtfOut(editor):b.pages[current].text;Bytes d(text.begin(),text.end());try{atomicSave(dest,d,false);}catch(...){clearSecret(text);clearSecret(d);throw;}clearSecret(text);clearSecret(d);setStatus(tr(L"Page exported",L"页面已导出"));
    }
    void add(bool child){
        capture();size_t i=child?current+1:subtree(b,current);unsigned lvl=b.pages[current].level+(child?1:0);require(lvl<=99&&b.pages.size()<MaxPages,"Maximum tree size reached");
        auto t=prompt(tr(L"New page",L"新页面"),tr(L"Page title",L"页面标题"),tr(L"Untitled",L"未命名"));if(!t||t->empty())return;
        Page p;p.level=uint8_t(lvl);p.title=narrow(*t);if(child)b.pages[current].expanded=true;b.pages.insert(b.pages.begin()+i,std::move(p));mark();rebuild(i);SetFocus(editor);
    }
    void rename(){
        capture();auto t=prompt(tr(L"Rename page",L"重命名页面"),tr(L"Page title",L"页面标题"),wide(b.pages[current].title));if(!t||t->empty())return;b.pages[current].title=narrow(*t);auto v=wide(b.pages[current].title);TVITEMW item{};item.hItem=items[current];item.mask=TVIF_TEXT;item.pszText=v.data();TreeView_SetItem(tree,&item);mark();
    }
    void remove(){
        auto end=subtree(b,current);auto msg=tr(L"Delete this page and all its children?",L"删除当前页面及所有子页面？");if(MessageBoxW(w,msg,L"dotPad",MB_YESNO|MB_ICONWARNING)!=IDYES)return;
        capture();b.pages.erase(b.pages.begin()+current,b.pages.begin()+end);if(b.pages.empty()){Page p;p.title=narrow(tr(L"Untitled",L"未命名"));b.pages.push_back(std::move(p));}size_t select=std::min<size_t>(current,b.pages.size()-1);mark();rebuild(select);
    }
    size_t previousSibling(){size_t i=current;auto lvl=b.pages[i].level;while(i>0){--i;if(b.pages[i].level<lvl)break;if(b.pages[i].level==lvl)return i;}return b.pages.size();}
    void move(UINT id){
        capture();size_t from=current,insert=b.pages.size(),end=subtree(b,from),prev=previousSibling(),par=parent(b,from);uint8_t lvl=b.pages[from].level;
        if(id==MOVE_UP){if(prev==b.pages.size())return;insert=prev;}
        if(id==MOVE_DOWN){if(end==b.pages.size()||b.pages[end].level!=lvl)return;insert=subtree(b,end);}
        if(id==INDENT_NODE){if(prev==b.pages.size()||lvl>=99)return;insert=end;++lvl;b.pages[prev].expanded=true;}
        if(id==OUTDENT_NODE){if(par==b.pages.size())return;insert=subtree(b,par);--lvl;}
        size_t pos=moveSubtree(b,from,insert,lvl);mark();rebuild(pos);
    }
    void formatToggle(UINT id){
        CHARFORMAT2W c{};c.cbSize=sizeof c;SendMessageW(editor,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);
        DWORD mask=id==BOLD_TEXT?CFM_BOLD:id==ITALIC_TEXT?CFM_ITALIC:CFM_UNDERLINE;
        DWORD effect=id==BOLD_TEXT?CFE_BOLD:id==ITALIC_TEXT?CFE_ITALIC:CFE_UNDERLINE;
        bool on=(c.dwMask&mask)&&(c.dwEffects&effect);c.dwMask=mask;c.dwEffects=on?0:effect;SendMessageW(editor,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);editDirty=true;mark();SetFocus(editor);
    }
    void code(){
        CHARRANGE range{};SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);auto text=editorText(editor,false);long a=std::clamp<long>(range.cpMin,0,long(text.size())),z=std::clamp<long>(range.cpMax,a,long(text.size()));
        while(a>0&&text[a-1]!=L'\r'&&text[a-1]!=L'\n')--a;
        if(z>a&&z>range.cpMin&&z<=long(text.size())&&(text[z-1]==L'\r'||text[z-1]==L'\n')){if(text[--z]==L'\n'&&z>a&&text[z-1]==L'\r')--z;}else while(z<long(text.size())&&text[z]!=L'\r'&&text[z]!=L'\n')++z;
        clearSecret(text);CHARRANGE block{a,z};SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&block);
        CHARFORMAT2W old{};old.cbSize=sizeof old;SendMessageW(editor,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&old);
        bool already=(old.dwMask&CFM_BACKCOLOR)&&isCodeColor(old.crBackColor);auto c=formatting(!already);c.dwMask=CFM_FACE|CFM_SIZE|CFM_BACKCOLOR;SendMessageW(editor,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);
        SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&range);applyStyles(false);InvalidateRect(editor,nullptr,FALSE);editDirty=true;mark();SetFocus(editor);
    }
    void applyTextColor(UINT id){
        if(locked)return;
        CHARRANGE range{};SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);
        CHARFORMAT2W old{};old.cbSize=sizeof old;SendMessageW(editor,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&old);
        COLORREF rgb=FG;
        if(id==COLOR_CUSTOM){
            static COLORREF custom[16]{};CHOOSECOLORW choose{};choose.lStructSize=sizeof choose;choose.hwndOwner=w;choose.lpCustColors=custom;choose.rgbResult=(old.dwMask&CFM_COLOR)&&!(old.dwEffects&CFE_AUTOCOLOR)?old.crTextColor:FG;choose.Flags=CC_FULLOPEN|CC_RGBINIT;
            if(!ChooseColorW(&choose)){SetFocus(editor);return;}rgb=choose.rgbResult;
        }else if(const auto* option=textColorOption(id)){rgb=option->rgb;if(id==COLOR_DEFAULT&&(old.dwMask&CFM_BACKCOLOR)&&isCodeColor(old.crBackColor))rgb=CODE_FG;}else return;
        SetFocus(editor);SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&range);
        if(setTextColor(editor,rgb)&&range.cpMin!=range.cpMax){editDirty=true;mark();}
        InvalidateRect(GetDlgItem(w,TEXT_COLOR),nullptr,FALSE);
    }
    void colorMenu(){
        if(openMenu)return;CHARRANGE range{};SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);
        setOpenMenu(TEXT_COLOR);UINT choice=trackMenu(TEXT_COLOR);setOpenMenu(0);
        SetFocus(editor);SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&range);
        if(choice)applyTextColor(choice);
    }
    void fontSettings(){
        std::array<FontSpec,5> choices{menuSpec,toolbarSpec,treeSpec,FontSpec{bodyFace,bodyPt},FontSpec{codeFace,codePt}};
        if(!editFonts(choices))return;
        menuSpec=choices[0];toolbarSpec=choices[1];treeSpec=choices[2];bodyFace=choices[3].face;bodyPt=choices[3].pt;codeFace=choices[4].face;codePt=choices[4].pt;
        fonts();RECT currentRect{};GetWindowRect(w,&currentRect);if(currentRect.right-currentRect.left<minWidth()&&!IsZoomed(w))SetWindowPos(w,nullptr,0,0,minWidth(),currentRect.bottom-currentRect.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);layout();if(!locked){applyStyles(true);auto c=formatting();c.dwMask=CFM_FACE|CFM_SIZE;SendMessageW(editor,EM_SETCHARFORMAT,SCF_DEFAULT,(LPARAM)&c);}writeConfig();InvalidateRect(w,nullptr,TRUE);setStatus(tr(L"Font settings applied",L"字体设置已应用"));
    }
    std::wstring folded(std::wstring text){if(!text.empty())CharLowerBuffW(text.data(),DWORD(text.size()));return text;}
    std::wstring pageTextForSearch(size_t j){
        if(j==current)return editorText(editor,false);
        auto text=wide(b.pages[j].text);std::wstring out;out.reserve(text.size());
        for(size_t i=0;i<text.size();++i){if(text[i]==L'\r'){out+=L'\r';if(i+1<text.size()&&text[i+1]==L'\n')++i;}else out+=text[i]==L'\n'?L'\r':text[i];}
        clearSecret(text);return out;
    }
    void searchChanged(){clearSecret(searchQuery);searchPage=SIZE_MAX;searchEnd=-1;if(editor)InvalidateRect(editor,nullptr,TRUE);if(tree)InvalidateRect(tree,nullptr,TRUE);}
    void find(){
        if(locked)return;capture();auto q=folded(windowText(search));if(q.empty())return;
        bool same=searchQuery==q&&searchPage==current;size_t n=b.pages.size(),origin=current;LONG start=same?searchEnd:-1;
        clearSecret(searchQuery);searchQuery=q;
        for(size_t step=0;step<=n;++step){
            size_t j=(origin+step)%n;LONG cp=step==0?start:-1;
            if(cp<0){auto title=folded(wide(b.pages[j].title));bool match=title.find(q)!=std::wstring::npos;clearSecret(title);
                if(match){TreeView_SelectItem(tree,items[j]);TreeView_EnsureVisible(tree,items[j]);searchPage=j;searchEnd=0;SetFocus(tree);setStatus(tr(L"Title match · F3 next",L"标题匹配 · F3 下一项"));clearSecret(q);return;}}
            auto text=folded(pageTextForSearch(j));auto at=text.find(q,size_t(std::max(0L,cp)));clearSecret(text);
            if(at!=std::wstring::npos){TreeView_SelectItem(tree,items[j]);TreeView_EnsureVisible(tree,items[j]);CHARRANGE hit{LONG(at),LONG(at+q.size())};SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&hit);SendMessageW(editor,EM_SCROLLCARET,0,0);SetFocus(editor);searchPage=j;searchEnd=hit.cpMax;setStatus(tr(L"Match · F3 next",L"找到匹配 · F3 下一项"));clearSecret(q);return;}
        }
        searchPage=SIZE_MAX;searchEnd=-1;clearSecret(q);setStatus(tr(L"No match",L"没有匹配项"));
    }
    void timer(){
        if(locked||contextMenuOpen||openMenu||!IsWindowEnabled(w)||GetCapture()!=nullptr)return;auto now=GetTickCount64();
        // Idle locking never writes or discards changes without the user's consent.
        if(key.active&&now-lastInput>=300000)lock(true);
    }
    void drop(int x,int y){
        if(!treeDrag)return;treeDrag=false;ReleaseCapture();POINT pt{x,y};MapWindowPoints(w,tree,&pt,1);TVHITTESTINFO hit{};hit.pt=pt;TreeView_HitTest(tree,&hit);TreeView_SelectDropTarget(tree,nullptr);
        if(!hit.hItem)return;TVITEMW item{};item.hItem=hit.hItem;item.mask=TVIF_PARAM;TreeView_GetItem(tree,&item);size_t target=size_t(item.lParam);
        if(target>=dragFrom&&target<subtree(b,dragFrom))return;capture();if(b.pages[target].level>=99)return;size_t pos=moveSubtree(b,dragFrom,target+1,uint8_t(b.pages[target].level+1));size_t par=parent(b,pos);if(par<b.pages.size())b.pages[par].expanded=true;mark();rebuild(pos);
    }
    UINT menuAt(POINT point)const{
        for(const auto& bt:buttons)if(bt.row==0&&IsWindowEnabled(bt.hwnd)){RECT r{};GetWindowRect(bt.hwnd,&r);if(PtInRect(&r,point))return bt.id;}return 0;
    }
    UINT adjacentMenu(int direction)const{
        constexpr int count=HELP_MENU-FILE_MENU+1;int start=int(openMenu)-int(FILE_MENU);
        for(int step=1;step<count;++step){UINT id=UINT(int(FILE_MENU)+(start+direction*step+count)%count);if(IsWindowEnabled(GetDlgItem(w,id)))return id;}return 0;
    }
    static LRESULT CALLBACK menuFilter(int code,WPARAM a,LPARAM l){
        if(code==MSGF_MENU&&menuOwner&&l){
            auto* msg=reinterpret_cast<MSG*>(l);auto& self=*menuOwner;UINT next=0;
            if(msg->message==WM_MOUSEMOVE||msg->message==WM_NCMOUSEMOVE||msg->message==WM_LBUTTONDOWN){
                if(msg->pt.x!=self.menuPoint.x||msg->pt.y!=self.menuPoint.y){self.menuPoint=msg->pt;next=self.menuAt(msg->pt);}
            }else if(msg->message==WM_KEYDOWN&&(msg->wParam==VK_LEFT||msg->wParam==VK_RIGHT))next=self.adjacentMenu(msg->wParam==VK_LEFT?-1:1);
            if(next&&next!=self.openMenu){self.pendingMenu=next;if(EndMenu())return 1;self.pendingMenu=0;}
        }
        return CallNextHookEx(nullptr,code,a,l);
    }
    void setOpenMenu(UINT id){
        auto previous=openMenu;openMenu=id;for(UINT which:{previous,id})if(which){auto button=GetDlgItem(w,which);InvalidateRect(button,nullptr,FALSE);UpdateWindow(button);}
    }
    UINT trackMenu(UINT id,const POINT* anchor=nullptr){
        HMENU m=CreatePopupMenu();MENUINFO mi{};mi.cbSize=sizeof mi;mi.fMask=MIM_BACKGROUND;mi.hbrBack=panelBrush;SetMenuInfo(m,&mi);
        std::vector<std::unique_ptr<std::wstring>> labels;
        auto addTo=[&](HMENU target,UINT_PTR cmd,const wchar_t* text,UINT flags=MF_ENABLED){labels.push_back(std::make_unique<std::wstring>(text));AppendMenuW(target,MF_OWNERDRAW|flags,cmd,(LPCWSTR)labels.back().get());};
        auto item=[&](UINT cmd,const wchar_t* text,bool separator=false){addTo(m,cmd,text,separator?MF_DISABLED:MF_ENABLED);};
        auto append=[&](UINT cmd,const wchar_t* en,const wchar_t* zh){item(cmd,tr(en,zh));};auto sep=[&](){item(0,L"",true);};
        auto palette=[&](HMENU target){for(const auto& c:textColors)addTo(target,c.id,tr(c.en,c.zh));addTo(target,0,L"",MF_DISABLED);addTo(target,COLOR_CUSTOM,tr(L"Custom color…",L"自定义颜色…"));};
        auto toggleCopy=[&](){append(AUTO_COPY,autoCopy?L"Copy on selection: On":L"Copy on selection: Off",autoCopy?L"选择即复制：开":L"选择即复制：关");};
        switch(id){
        case FILE_MENU: append(NEW_BOOK,L"New notebook",L"新建笔记");append(OPEN_BOOK,L"Open…\tCtrl+O",L"打开…\tCtrl+O");if(!locked){append(SAVE_BOOK,L"Save\tCtrl+S",L"保存\tCtrl+S");append(SAVE_AS,L"Save as…",L"另存为…");sep();append(IMPORT_MEM,L"Import MemPad…",L"导入 MemPad…");append(EXPORT_TEXT,L"Export page as TXT…",L"导出当前页 TXT…");append(EXPORT_RTF,L"Export page as RTF…",L"导出当前页 RTF…");sep();append(ENCRYPT_BOOK,L"Encrypt / change password…",L"加密 / 更换密码…");append(LOCK_BOOK,L"Lock",L"锁定");}else append(UNLOCK_BOOK,L"Unlock",L"解锁");sep();append(EXIT_APP,L"Exit",L"退出");break;
        case TEXT_COLOR:palette(m);break;
        case EDITOR_CONTEXT:{
            const bool selected=hasSelection(editor);
            addTo(m,COPY_TEXT,tr(L"Copy\tCtrl+C",L"复制\tCtrl+C"),selected?MF_ENABLED:MF_GRAYED);
            addTo(m,PASTE_TEXT,tr(L"Paste\tCtrl+V",L"粘贴\tCtrl+V"),IsClipboardFormatAvailable(CF_UNICODETEXT)?MF_ENABLED:MF_GRAYED);
            addTo(m,DELETE_TEXT,tr(L"Delete\tDel",L"删除\tDel"),selected?MF_ENABLED:MF_GRAYED);
            toggleCopy();sep();
            append(BOLD_TEXT,L"Bold\tCtrl+B",L"加粗\tCtrl+B");append(ITALIC_TEXT,L"Italic\tCtrl+I",L"斜体\tCtrl+I");append(UNDERLINE_TEXT,L"Underline\tCtrl+U",L"下划线\tCtrl+U");
            HMENU colors=CreatePopupMenu();SetMenuInfo(colors,&mi);palette(colors);addTo(m,reinterpret_cast<UINT_PTR>(colors),tr(L"Text color",L"文字颜色"),MF_POPUP);
            append(CODE_TEXT,L"Code block\tCtrl+K",L"代码块\tCtrl+K");break;}
        case EDIT_MENU:append(UNDO_TEXT,L"Undo",L"撤销");append(REDO_TEXT,L"Redo",L"重做");sep();append(CUT_TEXT,L"Cut",L"剪切");append(COPY_TEXT,L"Copy",L"复制");append(PASTE_TEXT,L"Paste plain text",L"粘贴纯文本");sep();append(BOLD_TEXT,L"Bold\tCtrl+B",L"加粗\tCtrl+B");append(ITALIC_TEXT,L"Italic\tCtrl+I",L"斜体\tCtrl+I");append(UNDERLINE_TEXT,L"Underline\tCtrl+U",L"下划线\tCtrl+U");append(TEXT_COLOR,L"Text color…",L"文字颜色…");append(CODE_TEXT,L"Code block\tCtrl+K",L"代码块\tCtrl+K");append(SEARCH_TEXT,L"Find notes\tCtrl+F",L"搜索笔记\tCtrl+F");break;
        case PAGE_MENU:append(NEW_NODE,L"New sibling\tCtrl+N",L"新建同级页\tCtrl+N");append(NEW_CHILD,L"New child\tCtrl+Shift+N",L"新建子页\tCtrl+Shift+N");append(RENAME_NODE,L"Rename",L"重命名");append(DELETE_NODE,L"Delete subtree",L"删除子树");sep();append(MOVE_UP,L"Move up",L"上移");append(MOVE_DOWN,L"Move down",L"下移");append(INDENT_NODE,L"Indent",L"降级");append(OUTDENT_NODE,L"Outdent",L"升级");sep();append(EXPAND_ALL,L"Expand all",L"全部展开");append(COLLAPSE_ALL,L"Collapse all",L"全部折叠");break;
        case SETTINGS_MENU:append(FONT_SETTINGS,L"Font settings…",L"字体设置…");toggleCopy();append(GRAYSCALE_AA,grayscaleAA?L"Grayscale AA: On (restart)":L"Grayscale AA: Off (restart)",grayscaleAA?L"灰度抗锯齿：开（重启生效）":L"灰度抗锯齿：关（重启生效）");sep();append(LANGUAGE,L"中文 / English",L"English / 中文");break;
        default:append(ABOUT_APP,L"About dotPad",L"关于 dotPad");break;}
        RECT r{};if(anchor){r.left=anchor->x;r.bottom=anchor->y;}else{auto button=GetDlgItem(w,id);GetWindowRect(button,&r);}UINT cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_TOPALIGN|TPM_RIGHTBUTTON,r.left,r.bottom,0,w,nullptr);DestroyMenu(m);return cmd;
    }
    void editorContext(LPARAM position){
        if(locked||loading||openMenu||contextMenuOpen)return;
        auto selection=editorSelection(editor);POINT point{GET_X_LPARAM(position),GET_Y_LPARAM(position)};
        if(position==LPARAM(-1)){POINTL p{};SendMessageW(editor,EM_POSFROMCHAR,(WPARAM)&p,selection.cpMin);point={p.x,p.y+px(18)};ClientToScreen(editor,&point);}
        contextMenuOpen=true;UINT choice=0;
        try{choice=trackMenu(EDITOR_CONTEXT,&point);}catch(...){contextMenuOpen=false;throw;}
        contextMenuOpen=false;SetFocus(editor);SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&selection);
        if(choice){if(textColorOption(choice)||choice==COLOR_CUSTOM)applyTextColor(choice);else command(choice);}
    }
    void popup(UINT id){
        if(openMenu)return;UINT commandId=0;
        // TrackPopupMenu runs its own modal loop. A thread-local filter observes
        // pointer movement over the menu bar and switches the dropdown in-place.
        menuOwner=this;GetCursorPos(&menuPoint);
        HHOOK hook=SetWindowsHookExW(WH_MSGFILTER,menuFilter,nullptr,GetCurrentThreadId());
        try{
            do{pendingMenu=0;setOpenMenu(id);commandId=trackMenu(id);id=pendingMenu;}while(!commandId&&id);
        }catch(...){if(hook)UnhookWindowsHookEx(hook);menuOwner=nullptr;pendingMenu=0;setOpenMenu(0);throw;}
        if(hook)UnhookWindowsHookEx(hook);menuOwner=nullptr;pendingMenu=0;setOpenMenu(0);
        if(commandId)SendMessageW(w,WM_COMMAND,commandId,0);
    }
    void command(UINT id){
        if(id>=FILE_MENU&&id<=HELP_MENU){if(!locked||id==FILE_MENU||id==HELP_MENU)popup(id);return;}
        if(id==EXIT_APP){SendMessageW(w,WM_CLOSE,0,0);return;}
        if(id==ABOUT_APP){MessageBoxW(w,tr(L"dotPad 1.0.0\nNative Windows x64 notes · Local files only\nNo network, no telemetry.",L"dotPad 1.0.0\n原生 Windows x64 笔记 · 本地文件\n无网络功能、无遥测。"),L"dotPad",MB_OK|MB_ICONINFORMATION);return;}
        if(id==NEW_BOOK){if(allowClose())newBook();return;}if(id==OPEN_BOOK){if(allowClose()){auto p=chooseFile(false,BookFilter,L"dpad");if(!p.empty())openPath(p);}return;}
        if(id==UNLOCK_BOOK){if(locked)openPath(path);return;}if(locked)return;
        switch(id){
        case SAVE_BOOK:save();break;case SAVE_AS:saveAsNew(key);break;case IMPORT_MEM:import();break;case EXPORT_TEXT:exportPage(false);break;case EXPORT_RTF:exportPage(true);break;
        case ENCRYPT_BOOK:encrypt();break;case LOCK_BOOK:lock();break;case NEW_NODE:add(false);break;case NEW_CHILD:add(true);break;case RENAME_NODE:rename();break;case DELETE_NODE:remove();break;
        case MOVE_UP:case MOVE_DOWN:case INDENT_NODE:case OUTDENT_NODE:move(id);break;
        case EXPAND_ALL:case COLLAPSE_ALL:for(auto h:items)TreeView_Expand(tree,h,id==EXPAND_ALL?TVE_EXPAND:TVE_COLLAPSE);break;
        case BOLD_TEXT:case ITALIC_TEXT:case UNDERLINE_TEXT:formatToggle(id);break;case TEXT_COLOR:colorMenu();break;case CODE_TEXT:code();break;
        case UNDO_TEXT:SendMessageW(editor,EM_UNDO,0,0);break;case REDO_TEXT:SendMessageW(editor,EM_REDO,0,0);break;case CUT_TEXT:SendMessageW(editor,WM_CUT,0,0);break;case COPY_TEXT:SendMessageW(editor,WM_COPY,0,0);break;case PASTE_TEXT:SendMessageW(editor,WM_PASTE,0,0);break;case DELETE_TEXT:deleteSelection(editor);break;case AUTO_COPY:autoCopy=!autoCopy;writeConfig();setStatus(autoCopy?tr(L"Copy on selection enabled",L"选择即复制已开启"):tr(L"Copy on selection disabled",L"选择即复制已关闭"));break;
        case SEARCH_TEXT:SetFocus(search);SendMessageW(search,EM_SETSEL,0,-1);break;case NEXT_SEARCH:find();break;case FONT_SETTINGS:fontSettings();break;case GRAYSCALE_AA:grayscaleAA=!grayscaleAA;writeConfig();setStatus(tr(L"Grayscale AA setting applies on restart",L"灰度抗锯齿设置将在重启后生效"));break;case LANGUAGE:chinese=!chinese;labels();writeConfig();break;
        }
    }
    LRESULT notify(NMHDR* h){
        if(h->hwndFrom==tree){
            if(h->code==NM_CUSTOMDRAW){auto* d=(NMTVCUSTOMDRAW*)h;if(d->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;if(d->nmcd.dwDrawStage==CDDS_ITEMPREPAINT){d->clrText=FG;auto q=folded(windowText(search));if(!q.empty()&&size_t(d->nmcd.lItemlParam)<b.pages.size()){auto title=folded(wide(b.pages[size_t(d->nmcd.lItemlParam)].title));if(title.find(q)!=std::wstring::npos)d->clrText=RGB(246,203,92);clearSecret(title);}clearSecret(q);d->clrTextBk=(d->nmcd.uItemState&CDIS_SELECTED)?SELECTED:PANEL;return CDRF_NEWFONT;}return CDRF_DODEFAULT;}
            if(loading||locked)return 0;
            if(h->code==TVN_SELCHANGINGW){capture();return FALSE;}
            if(h->code==TVN_SELCHANGEDW){auto* n=(NMTREEVIEWW*)h;if(n->itemNew.hItem){loadPage(size_t(n->itemNew.lParam));mark(false);}return 0;}
            if(h->code==TVN_ITEMEXPANDEDW){auto* n=(NMTREEVIEWW*)h;size_t i=size_t(n->itemNew.lParam);if(i<b.pages.size()){b.pages[i].expanded=(n->itemNew.state&TVIS_EXPANDED)!=0;mark(false);}return 0;}
            if(h->code==TVN_BEGINDRAGW){auto* n=(NMTREEVIEWW*)h;dragFrom=size_t(n->itemNew.lParam);treeDrag=true;SetCapture(w);return 0;}
            if(h->code==NM_RCLICK){POINT p;GetCursorPos(&p);ScreenToClient(tree,&p);TVHITTESTINFO hit{};hit.pt=p;TreeView_HitTest(tree,&hit);if(hit.hItem)TreeView_SelectItem(tree,hit.hItem);popup(PAGE_MENU);return 0;}
        }
        if(h->hwndFrom==editor&&h->code==EN_SELCHANGE){for(auto& bt:buttons)if((bt.id>=BOLD_TEXT&&bt.id<=CODE_TEXT)||bt.id==TEXT_COLOR)InvalidateRect(bt.hwnd,nullptr,FALSE);return 0;}
        if(h->hwndFrom==editor&&h->code==EN_LINK&&!locked){auto* x=(ENLINK*)h;if(x->msg==WM_LBUTTONUP&&(GetKeyState(VK_CONTROL)&0x8000)){auto t=editorText(editor,false);if(x->chrg.cpMin>=0&&x->chrg.cpMax>=x->chrg.cpMin&&size_t(x->chrg.cpMax)<=t.size()){auto link=t.substr(x->chrg.cpMin,x->chrg.cpMax-x->chrg.cpMin);if(link.starts_with(L"https://")||link.starts_with(L"http://"))ShellExecuteW(w,L"open",link.c_str(),nullptr,nullptr,SW_SHOWNORMAL);}clearSecret(t);}return 0;}
        return 0;
    }
    void measureMenu(MEASUREITEMSTRUCT* m){auto* t=reinterpret_cast<std::wstring*>(m->itemData);m->itemWidth=px(260*std::max(9,menuSpec.pt)/9);m->itemHeight=px(t&&t->empty()?7:std::max(25,menuSpec.pt*2+6));}
    void drawMenu(DRAWITEMSTRUCT* d){
        auto* t=reinterpret_cast<std::wstring*>(d->itemData);if(!t)return;RECT r=d->rcItem;
        fill(d->hDC,r,(d->itemState&ODS_SELECTED)?SELECTED:PANEL);if(t->empty()){line(d->hDC,r.left+px(8),(r.top+r.bottom)/2,r.right-r.left-px(16),1);return;}
        auto tab=t->find(L'\t');auto main=t->substr(0,tab);RECT text=r;text.left+=px(12);text.right-=px(12);
        if(const auto* c=textColorOption(d->itemID)){RECT swatch{text.left,r.top+(r.bottom-r.top-px(12))/2,text.left+px(12),r.top+(r.bottom-r.top-px(12))/2+px(12)};fill(d->hDC,swatch,c->rgb);text.left+=px(22);}
        paintText(d->hDC,main,text,(d->itemState&(ODS_DISABLED|ODS_GRAYED))?MUTED:FG,menuFont);if(tab!=std::wstring::npos)paintText(d->hDC,t->substr(tab+1),text,MUTED,smallFont,DT_RIGHT|DT_SINGLELINE|DT_VCENTER);
    }
    void drawButton(DRAWITEMSTRUCT* d){
        RECT r=d->rcItem;UINT id=d->CtlID;bool down=d->itemState&ODS_SELECTED,disabled=d->itemState&ODS_DISABLED;
        POINT p;GetCursorPos(&p);ScreenToClient(d->hwndItem,&p);bool hot=PtInRect(&r,p)&&!disabled;
        bool active=false;if(!locked&&id>=BOLD_TEXT&&id<=CODE_TEXT){CHARFORMAT2W c{};c.cbSize=sizeof c;SendMessageW(editor,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);DWORD f=id==BOLD_TEXT?CFM_BOLD:id==ITALIC_TEXT?CFM_ITALIC:CFM_UNDERLINE;DWORD e=id==BOLD_TEXT?CFE_BOLD:id==ITALIC_TEXT?CFE_ITALIC:CFE_UNDERLINE;active=id==CODE_TEXT?((c.dwMask&CFM_BACKCOLOR)&&isCodeColor(c.crBackColor)):((c.dwMask&f)&&(c.dwEffects&e));}
        bool keyboardFocus=(d->itemState&ODS_FOCUS)&&!(d->itemState&ODS_NOFOCUSRECT)&&!(SendMessageW(d->hwndItem,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS);
        COLORREF base=(down||active||openMenu==id||keyboardFocus)?SELECTED:hot?INPUT_BG:(id==UNLOCK_BOOK?SELECTED:PANEL);
        BOOL pendingSave=id==SAVE_BOOK&&!disabled&&(contentDirty||editDirty);
        ULONGLONG age=savedAt?GetTickCount64()-savedAt:900;bool justSaved=id==SAVE_BOOK&&!disabled&&!pendingSave&&age<900;
        if(pendingSave)base=down?RGB(34,91,130):hot?RGB(53,126,175):RGB(42,105,150);
        if(justSaved)base=mixColor(RGB(36,105,72),base,age>600?age-600:0,300);
        fill(d->hDC,r,base);
        
        auto s=justSaved?std::wstring(tr(L"✓ Saved",L"✓ 已保存")):windowText(d->hwndItem);HFONT f=id>=FILE_MENU&&id<=HELP_MENU?menuFont:toolbarFont;
        int saved=0;if(id==BOLD_TEXT||id==ITALIC_TEXT||id==UNDERLINE_TEXT){LOGFONTW lf{};GetObjectW(toolbarFont,sizeof lf,&lf);lf.lfWeight=id==BOLD_TEXT?FW_BOLD:FW_NORMAL;lf.lfItalic=id==ITALIC_TEXT;lf.lfUnderline=id==UNDERLINE_TEXT;f=CreateFontIndirectW(&lf);saved=1;}
        paintText(d->hDC,s,r,disabled?MUTED:(id==CODE_TEXT?ACCENT:FG),f,DT_CENTER|DT_SINGLELINE|DT_VCENTER);if(saved)DeleteObject(f);
        if(id==TEXT_COLOR&&!disabled&&!locked){CHARFORMAT2W c{};c.cbSize=sizeof c;SendMessageW(editor,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);COLORREF rgb=(c.dwMask&CFM_COLOR)&&!(c.dwEffects&CFE_AUTOCOLOR)?c.crTextColor:FG;int middle=(r.left+r.right)/2;line(d->hDC,middle-px(12),r.bottom-px(5),px(24),px(2),rgb);}
    }
    void paint(HDC d){
        RECT r;GetClientRect(w,&r);int W=r.right,H=r.bottom,s=splitPixel();
        fill(d,r,BG);fill(d,{0,0,W,px(79+headerExtra())},PANEL);line(d,0,px(34+menuExtra()),W,1);line(d,0,px(79+headerExtra()),W,1);fill(d,{0,px(80+headerExtra()),s,H-px(28)},PANEL);
        line(d,s,px(80+headerExtra()),1,std::max(0,H-px(108+headerExtra())));line(d,px(12),px(110+headerExtra()),std::max(1,s-px(24)),1);if(!locked)paintText(d,tr(L"Pages",L"目录"),{px(12),px(83+headerExtra()),s-px(12),px(109+headerExtra())},MUTED,smallFont);
        if(locked){
            auto a=RECT{0,H/2-px(70),W,H/2-px(25)};paintText(d,tr(L"Notebook locked",L"笔记已锁定"),a,FG,titleFont,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        }else if(current<b.pages.size()){
            std::wstring crumbs;for(size_t i=current;i<b.pages.size();i=parent(b,i)){auto name=wide(b.pages[i].title);crumbs=name+(crumbs.empty()?L"":L"  /  "+crumbs);}
            paintText(d,crumbs,{s+px(22),px(121+headerExtra()),W-px(18),px(143+headerExtra())},MUTED,smallFont);
            paintText(d,wide(b.pages[current].title),{s+px(22),px(148+headerExtra()),W-px(18),px(182+headerExtra())},FG,titleFont);
            line(d,s+px(22),px(185+headerExtra()),std::max(1,W-s-px(40)),1);
            fill(d,{s+px(16),px(191+headerExtra()),W-px(16),H-px(32)},EDIT);
            
        }
        fill(d,{0,H-px(28),W,H},PANEL);line(d,0,H-px(28),W,1);
        auto left=locked?std::wstring(tr(L"Locked",L"已锁定")):path.empty()?std::wstring(tr(L"Unsaved notebook",L"未命名笔记")):std::filesystem::path(path).filename().wstring();
        if(!locked)left+=L"  ·  "+std::to_wstring(b.pages.size())+tr(L" pages",L" 页");
        paintText(d,left,{px(12),H-px(26),std::max(px(130),W/3),H},MUTED,smallFont);
        std::wstring right=locked?tr(L"Encrypted",L"已加密"):key.active?L"AES-256-GCM":tr(L"Not encrypted",L"未加密");if(!locked)right+=(contentDirty||editDirty)?tr(L"  ·  Modified",L"  ·  未保存"):path.empty()?tr(L"  ·  Ready",L"  ·  就绪"):tr(L"  ·  Saved",L"  ·  已保存");
        paintText(d,right,{std::max(px(130),W-px(260)),H-px(26),W-px(12),H},key.active||locked?RGB(155,201,168):MUTED,smallFont,DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        paintText(d,status,{W/3,H-px(26),std::max(W/3,W-px(265)),H},contentDirty?ACCENT:(status==tr(L"Saved",L"已保存")?RGB(155,201,168):MUTED),smallFont);
    }
};
std::unique_ptr<UI> ui;
LRESULT CALLBACK wndProc(HWND w,UINT m,WPARAM a,LPARAM l){
    try{
        switch(m){
        case WM_CREATE:mainWindow=w;ui->w=w;ui->make();return 0;
        case WM_SIZE:if(ui&&ui->tree)ui->layout();return 0;
        case WM_DPICHANGED:{ui->dpi=HIWORD(a);ui->fonts();RECT* r=(RECT*)l;SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);ui->layout();return 0;}
        case WM_GETMINMAXINFO:{auto* mmi=(MINMAXINFO*)l;mmi->ptMinTrackSize={ui?ui->minWidth():680,ui?ui->px(430+ui->headerExtra()):430};return 0;}
        case WM_PAINT:{PAINTSTRUCT p;HDC d=BeginPaint(w,&p);ui->paint(d);EndPaint(w,&p);return 0;}
        case WM_ERASEBKGND:return 1;
        case WM_MEASUREITEM:if(((MEASUREITEMSTRUCT*)l)->CtlType==ODT_MENU){ui->measureMenu((MEASUREITEMSTRUCT*)l);return TRUE;}break;
        case WM_DRAWITEM:if(((DRAWITEMSTRUCT*)l)->CtlType==ODT_MENU)ui->drawMenu((DRAWITEMSTRUCT*)l);else ui->drawButton((DRAWITEMSTRUCT*)l);return TRUE;
        case WM_CTLCOLOREDIT:SetTextColor((HDC)a,FG);SetBkColor((HDC)a,INPUT_BG);return (LRESULT)inputBrush;
        case WM_COMMAND:if(LOWORD(a)==ID_SEARCH&&HIWORD(a)==EN_CHANGE){ui->searchChanged();return 0;}if(LOWORD(a)==ID_EDITOR&&HIWORD(a)==EN_CHANGE&&!ui->loading){ui->editDirty=true;ui->searchPage=SIZE_MAX;ui->mark();return 0;}if(LOWORD(a)!=ID_EDITOR&&LOWORD(a)!=ID_SEARCH)ui->command(LOWORD(a));return 0;
        case EDITOR_CONTEXT_MSG:ui->editorContext(l);return 0;
        case WM_NOTIFY:return ui->notify((NMHDR*)l);
        case WM_TIMER:if(a==2)ui->animateSave();else if(a==1)ui->timer();return 0;
        case WM_DROPFILES:{HDROP drop=(HDROP)a;UINT n=DragQueryFileW(drop,0,nullptr,0);std::wstring p(size_t(n)+1,L'\0');DragQueryFileW(drop,0,p.data(),n+1);DragFinish(drop);p.resize(n);if(!p.empty()&&ui->allowClose())ui->openAny(p);return 0;}
        case WM_LBUTTONDOWN:if(!ui->locked&&abs(GET_X_LPARAM(l)-ui->splitPixel())<ui->px(7)&&GET_Y_LPARAM(l)>ui->px(80)){ui->splitDrag=true;SetCapture(w);return 0;}break;
        case WM_MOUSEMOVE:if(ui->splitDrag){ui->split=MulDiv(GET_X_LPARAM(l),96,ui->dpi);ui->layout();return 0;}if(ui->treeDrag){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};MapWindowPoints(w,ui->tree,&p,1);TVHITTESTINFO t{};t.pt=p;TreeView_HitTest(ui->tree,&t);TreeView_SelectDropTarget(ui->tree,t.hItem);return 0;}break;
        case WM_LBUTTONUP:if(ui->treeDrag){ui->drop(GET_X_LPARAM(l),GET_Y_LPARAM(l));return 0;}if(ui->splitDrag){ui->splitDrag=false;ReleaseCapture();ui->writeConfig();return 0;}break;
        case WM_CAPTURECHANGED:ui->splitDrag=false;if(ui->treeDrag){ui->treeDrag=false;TreeView_SelectDropTarget(ui->tree,nullptr);}return 0;
        case WM_SETCURSOR:{POINT p;GetCursorPos(&p);ScreenToClient(w,&p);if(!ui->locked&&abs(p.x-ui->splitPixel())<ui->px(7)&&p.y>ui->px(80)){SetCursor(LoadCursorW(nullptr,IDC_SIZEWE));return TRUE;}break;}
        case WM_CLOSE:if(ui->allowClose()){ui->writeConfig();DestroyWindow(w);}return 0;
        case WM_DESTROY:KillTimer(w,1);KillTimer(w,2);PostQuitMessage(0);return 0;
        }
    }catch(const std::exception& e){if(m==WM_CREATE){ui->error(e);return -1;}if(m==WM_NOTIFY&&((NMHDR*)l)->code==TVN_SELCHANGINGW){ui->error(e);return TRUE;}ui->error(e);return 0;}
    return DefWindowProcW(w,m,a,l);
}
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,PWSTR,int show){
    instance=inst;INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_TREEVIEW_CLASSES|ICC_STANDARD_CLASSES};InitCommonControlsEx(&ic);
    HMODULE rich=LoadLibraryW(L"Msftedit.dll");if(!rich){MessageBoxW(nullptr,L"Msftedit.dll is required.",L"dotPad",MB_ICONERROR);return 1;}
    bgBrush=CreateSolidBrush(BG);panelBrush=CreateSolidBrush(PANEL);inputBrush=CreateSolidBrush(INPUT_BG);editBrush=CreateSolidBrush(EDIT);ui=std::make_unique<UI>();ui->config();
    WNDCLASSEXW wc{sizeof(wc)};wc.hInstance=inst;wc.lpfnWndProc=wndProc;wc.lpszClassName=L"dotPadMain";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=bgBrush;wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));RegisterClassExW(&wc);
    wc.lpfnWndProc=promptProc;wc.lpszClassName=L"dotPadPrompt";RegisterClassExW(&wc);wc.lpfnWndProc=fontsProc;wc.lpszClassName=L"dotPadFonts";RegisterClassExW(&wc);
    auto readInt=[&](LPCWSTR k,int d){return int(GetPrivateProfileIntW(L"UI",k,d,ui->ini.c_str()));};
    int x=readInt(L"X",CW_USEDEFAULT),y=readInt(L"Y",CW_USEDEFAULT),width=std::clamp(readInt(L"Width",950),680,6000),height=std::clamp(readInt(L"Height",620),430,4000);
    if(x!=CW_USEDEFAULT){RECT proposed{x,y,x+width,y+height};if(!MonitorFromRect(&proposed,MONITOR_DEFAULTTONULL)){x=CW_USEDEFAULT;y=CW_USEDEFAULT;}}
    HWND w=CreateWindowExW(WS_EX_ACCEPTFILES,L"dotPadMain",L"dotPad 1.0.0",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,x,y,width,height,nullptr,nullptr,inst,nullptr);if(!w)return 1;
    ShowWindow(w,readInt(L"Maximized",0)?SW_SHOWMAXIMIZED:show);UpdateWindow(w);ui->layout();
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(argv&&argc>1){try{ui->openAny(argv[1]);}catch(const std::exception& e){ui->error(e);}}if(!argv||argc<=1){wchar_t last[32768]{};GetPrivateProfileStringW(L"UI",L"LastNotebook",L"",last,32768,ui->ini.c_str());if(*last&&GetFileAttributesW(last)!=INVALID_FILE_ATTRIBUTES){try{ui->openPath(last);}catch(const std::exception& e){ui->error(e);}}}if(argv)LocalFree(argv);
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){
        if((msg.message>=WM_KEYFIRST&&msg.message<=WM_KEYLAST)||(msg.message>=WM_MOUSEFIRST&&msg.message<=WM_MOUSELAST))ui->lastInput=GetTickCount64();
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F3){SendMessageW(w,WM_COMMAND,NEXT_SEARCH,0);continue;}
        if(msg.message==WM_KEYDOWN&&GetKeyState(VK_CONTROL)<0){
            if(msg.wParam=='A'&&!ui->locked&&GetFocus()==ui->editor){SendMessageW(ui->editor,EM_SETSEL,0,-1);copyUserSelection(ui->editor,ui->autoCopy);continue;}
            UINT cmd=0;switch(msg.wParam){case 'O':cmd=OPEN_BOOK;break;case 'S':cmd=SAVE_BOOK;break;case 'N':cmd=GetKeyState(VK_SHIFT)<0?NEW_CHILD:NEW_NODE;break;case 'B':cmd=BOLD_TEXT;break;case 'I':cmd=ITALIC_TEXT;break;case 'U':cmd=UNDERLINE_TEXT;break;case 'K':cmd=CODE_TEXT;break;case 'F':cmd=SEARCH_TEXT;break;case 'L':cmd=LOCK_BOOK;break;}
            if(cmd){SendMessageW(w,WM_COMMAND,cmd,0);continue;}
        }
        if(msg.message==WM_KEYDOWN&&GetFocus()==ui->tree){if(msg.wParam==VK_F2){SendMessageW(w,WM_COMMAND,RENAME_NODE,0);continue;}if(msg.wParam==VK_DELETE){SendMessageW(w,WM_COMMAND,DELETE_NODE,0);continue;}}
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    ui->cleanBook();if(ui->editorHostFont)DeleteObject(ui->editorHostFont);ui.reset();DeleteObject(bgBrush);DeleteObject(panelBrush);DeleteObject(inputBrush);DeleteObject(editBrush);FreeLibrary(rich);return int(msg.wParam);
}
