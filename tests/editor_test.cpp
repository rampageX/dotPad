// Exercise native RichEdit in Windows CI without requiring an interactive desktop.
#include "../src/main.cpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
int main(){
    assert(mixColor(RGB(10,20,30),RGB(20,40,60),0,300)==RGB(10,20,30));
    assert(mixColor(RGB(10,20,30),RGB(20,40,60),150,300)==RGB(15,30,45));
    assert(mixColor(RGB(10,20,30),RGB(20,40,60),300,300)==RGB(20,40,60));
    auto rich=LoadLibraryW(L"Msftedit.dll");assert(rich);
    HWND e=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_POPUP|ES_MULTILINE,0,0,600,400,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);assert(e);
    // Navigating the tree is not a content edit. Idle lock must never save dirty content.
    UI preview;preview.w=e;preview.dirty=true;
    assert(!preview.hasUnsavedContent());
    preview.path=L"dotPad-nonexistent-for-manual-save-test.dpad";
    preview.contentDirty=true;preview.status=L"pending";
    preview.timer();
    assert(preview.hasUnsavedContent()&&preview.dirty&&preview.status==L"pending");
    preview.key.active=true;preview.lock(true);
    assert(preview.idleLockDeferred&&!preview.locked&&preview.key.active&&preview.hasUnsavedContent());
    preview.contentDirty=false;preview.editDirty=true;
    assert(preview.hasUnsavedContent());preview.lock(true);
    assert(!preview.locked&&preview.editDirty);
    preview.editDirty=false;assert(!preview.hasUnsavedContent());
    auto gray=font(96,12,L"Segoe UI",FW_NORMAL,ANTIALIASED_QUALITY);assert(gray);LOGFONTW lf{};assert(GetObjectW(gray,sizeof lf,&lf)&&lf.lfQuality==ANTIALIASED_QUALITY);
    SendMessageW(e,WM_SETFONT,(WPARAM)gray,FALSE);
    SetWindowTextW(e,L"abc\r\ncode one\r\ncode two\r\nend");
    auto content=editorText(e,false);auto at=content.find(L"code one"),last=content.find(L"code two")+8;assert(at!=std::wstring::npos&&last<=content.size());
    CHARRANGE selection{LONG(at),LONG(last)};SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&selection);
    CHARFORMAT2W c{};c.cbSize=sizeof c;c.dwMask=CFM_BACKCOLOR|CFM_FACE|CFM_SIZE|CFM_BOLD;c.crBackColor=CODE_BG;c.yHeight=220;c.dwEffects=CFE_BOLD;wcscpy_s(c.szFaceName,L"Consolas");assert(SendMessageW(e,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&c));
    styleParagraphs(e,{L"Segoe UI",12},{L"Courier New",14},true);
    CHARRANGE one{LONG(at),LONG(at+1)};SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&one);
    c={};c.cbSize=sizeof c;SendMessageW(e,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);
    assert(c.yHeight==280&&isCodeColor(c.crBackColor)&&(c.dwEffects&CFE_BOLD));assert(std::wstring(c.szFaceName)==L"Courier New");
    PARAFORMAT2 para{};para.cbSize=sizeof para;SendMessageW(e,EM_GETPARAFORMAT,0,(LPARAM)&para);assert(para.dySpaceBefore==60&&para.dySpaceAfter==0);
    CHARRANGE two{LONG(last-1),LONG(last)};SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&two);para={};para.cbSize=sizeof para;SendMessageW(e,EM_GETPARAFORMAT,0,(LPARAM)&para);assert(para.dySpaceAfter==60&&para.dySpaceBefore==0);
    // Foreground color survives font refresh, RTF storage/reload, and leaves other styles intact.
    SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&one);
    auto color=textColorOption(COLOR_RED)->rgb;assert(setTextColor(e,color));
    styleParagraphs(e,{L"Segoe UI",13},{L"Courier New",15},true);
    auto rtf=rtfOut(e);SetWindowTextW(e,L"");rtfIn(e,rtf);
    SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&one);c={};c.cbSize=sizeof c;SendMessageW(e,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);
    assert((c.dwMask&CFM_COLOR)&&c.crTextColor==color&&isCodeColor(c.crBackColor)&&(c.dwEffects&CFE_BOLD)&&c.yHeight==300);
    // Code style changes do not wipe manually chosen foreground or bold.
    preview.editor=e;preview.key.reset();preview.code();
    SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&one);c={};c.cbSize=sizeof c;SendMessageW(e,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);
    assert(c.crTextColor==color&&(c.dwEffects&CFE_BOLD)&&!isCodeColor(c.crBackColor));
    preview.code();SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&one);c={};c.cbSize=sizeof c;SendMessageW(e,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);
    assert(c.crTextColor==color&&(c.dwEffects&CFE_BOLD)&&isCodeColor(c.crBackColor));
    assert(setTextColor(e,CODE_FG));c={};c.cbSize=sizeof c;SendMessageW(e,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&c);assert(c.crTextColor==CODE_FG);
    // Search does not require setting document character formatting.
    FINDTEXTEXW ft{};ft.chrg={0,-1};wchar_t query[]=L"CODE";ft.lpstrText=query;assert(SendMessageW(e,EM_FINDTEXTEXW,FR_DOWN,(LPARAM)&ft)==LONG(at));
    assert(editorText(e,false)==content);
    // Context delete only removes a selected range, and is undoable. Disabled
    // selection-copy never touches the clipboard; an empty selection never copies.
    SendMessageW(e,EM_SETSEL,0,0);assert(!hasSelection(e)&&!deleteSelection(e)&&!copyUserSelection(e,true));
    CHARRANGE prefix{0,3};SendMessageW(e,EM_EXSETSEL,0,(LPARAM)&prefix);assert(hasSelection(e)&&!copyUserSelection(e,false));
    assert(deleteSelection(e));assert(editorText(e,false)==content.substr(3));
    assert(SendMessageW(e,EM_UNDO,0,0));assert(editorText(e,false)==content);
    assert(!preview.autoCopy&&selectionKey(VK_LEFT)&&selectionKey(VK_END)&&!selectionKey('A'));
    DestroyWindow(e);DeleteObject(gray);FreeLibrary(rich);std::cout<<"Native RichEdit style and search tests passed\n";
}
