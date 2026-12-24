#ifdef BMS_ENABLE_SKIN_BINDINGS
namespace {
constexpr wchar_t lr2SetupSite[]=L"https://m1spark20beta.sakura.ne.jp/skin_Download.php";
constexpr wchar_t lr2SetupMessage[]=L"Soluthm는 LR2 스킨이 필요합니다.\nAssets\\Skins에 LR2 스킨 파일을 넣어주세요";

struct Lr2StartupWindow {
    RECT link{};
    HWND retry{};
    bool complete{};
};

LRESULT CALLBACK lr2StartupWindowProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam) {
    if(message==WM_NCCREATE) {
        const auto* create=reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* state=reinterpret_cast<Lr2StartupWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(!state)return DefWindowProcW(window,message,wParam,lParam);
    switch(message) {
    case WM_CREATE:
        state->retry=CreateWindowW(L"BUTTON",uiText(L"다시 검색 (F5)").c_str(),WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,
            0,0,0,0,window,reinterpret_cast<HMENU>(1),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(state->retry,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
        return 0;
    case WM_SIZE: {
        RECT area{};GetClientRect(window,&area);
        const int dpi=GetDpiForWindow(window);
        const int width=MulDiv(130,dpi,96),height=MulDiv(32,dpi,96);
        MoveWindow(state->retry,(area.right-width)/2,area.bottom*4/5,width,height,TRUE);
        InvalidateRect(window,nullptr,TRUE);
        return 0;
    }
    case WM_PRINTCLIENT:
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc=message==WM_PAINT?BeginPaint(window,&paint):reinterpret_cast<HDC>(wParam);
        RECT area{};GetClientRect(window,&area);
        FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        const int dpi=GetDpiForWindow(window);
        const auto messageFont=CreateFontW(-MulDiv(24,dpi,96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Malgun Gothic");
        const auto linkFont=CreateFontW(-MulDiv(17,dpi,96),0,0,0,FW_NORMAL,FALSE,TRUE,FALSE,
            DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        const auto original=SelectObject(dc,messageFont);
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,RGB(245,245,245));
        const int margin=MulDiv(20,dpi,96);
        RECT notice{margin,area.bottom*3/10,area.right-margin,area.bottom};
        DrawTextW(dc,uiText(lr2SetupMessage).c_str(),-1,&notice,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
        SelectObject(dc,linkFont);
        SetTextColor(dc,RGB(115,190,255));
        RECT link{margin,area.bottom*13/20,area.right-margin,area.bottom};
        DrawTextW(dc,lr2SetupSite,-1,&link,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
        RECT measured{0,0,area.right-2*margin,0};
        DrawTextW(dc,lr2SetupSite,-1,&measured,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        state->link={(area.right-measured.right)/2,link.top,(area.right+measured.right)/2,link.top+measured.bottom};
        SelectObject(dc,original);
        DeleteObject(linkFont);
        DeleteObject(messageFont);
        if(message==WM_PAINT)EndPaint(window,&paint);
        return 0;
    }
    case WM_SETCURSOR: {
        POINT cursor{};GetCursorPos(&cursor);ScreenToClient(window,&cursor);
        if(PtInRect(&state->link,cursor)){SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
        break;
    }
    case WM_LBUTTONUP: {
        const POINT cursor{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
        if(PtInRect(&state->link,cursor))ShellExecuteW(window,L"open",lr2SetupSite,nullptr,nullptr,SW_SHOWNORMAL);
        return 0;
    }
    case WM_COMMAND:
        if(reinterpret_cast<HWND>(lParam)!=state->retry)break;
        [[fallthrough]];
    case WM_APP:
        if(finishLr2StartupSetup()) {
            state->complete=true;
            DestroyWindow(window);
        } else MessageBeep(MB_ICONINFORMATION);
        return 0;
    case WM_KEYDOWN:
        if(wParam==VK_F5)SendMessageW(window,WM_APP,0,0);
        if(wParam==VK_RETURN)ShellExecuteW(window,L"open",lr2SetupSite,nullptr,nullptr,SW_SHOWNORMAL);
        if(wParam==VK_ESCAPE)DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window,message,wParam,lParam);
}

bool showLr2StartupSetup(HINSTANCE instance,int show) {
    constexpr wchar_t className[]=L"SoluthmLr2StartupWindow";
    WNDCLASSW cls{};
    cls.lpfnWndProc=lr2StartupWindowProc;
    cls.hInstance=instance;
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.hbrBackground=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    cls.lpszClassName=className;
    if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    Lr2StartupWindow state;
    const auto window=CreateWindowW(className,L"Soluthm",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,960,640,nullptr,nullptr,instance,&state);
    if(!window)return false;
    ShowWindow(window,show);
    UpdateWindow(window);
    MSG message{};
    while(IsWindow(window)) {
        const int result=GetMessageW(&message,nullptr,0,0);
        if(result<=0) {
            if(!result)PostQuitMessage(static_cast<int>(message.wParam));
            DestroyWindow(window);
            break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return state.complete;
}
}
#endif
