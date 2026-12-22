// Player-owned utility windows share a palette. Game skins retain their own colours.
bool gLightUi{};
constexpr int ID_WINDOW_THEME=1496;
void repaintThemedPopups(); // SongMemoHost.inl
COLORREF uiBackground(){return gLightUi?RGB(250,250,250):RGB(34,34,34);}
COLORREF uiForeground(){return gLightUi?RGB(32,35,40):RGB(235,237,240);}
COLORREF uiBorder(){return gLightUi?RGB(205,209,214):RGB(65,65,65);}
COLORREF uiMuted(){return gLightUi?RGB(90,90,90):RGB(150,150,150);}
COLORREF uiButton(){return gLightUi?RGB(236,238,241):RGB(48,48,48);}
COLORREF uiHover(){return gLightUi?RGB(224,232,241):RGB(56,56,56);}
HBRUSH uiBrush(){
    struct Brushes {
        HBRUSH dark=CreateSolidBrush(RGB(34,34,34)),light=CreateSolidBrush(RGB(250,250,250));
        ~Brushes(){DeleteObject(dark);DeleteObject(light);}
    };
    static Brushes brushes;
    return gLightUi?brushes.light:brushes.dark;
}
void themeCaption(HWND window){
    const BOOL dark=!gLightUi;
    const COLORREF background=uiBackground(),text=uiForeground();
    DwmSetWindowAttribute(window,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    DwmSetWindowAttribute(window,DWMWA_CAPTION_COLOR,&background,sizeof(background));
    DwmSetWindowAttribute(window,DWMWA_TEXT_COLOR,&text,sizeof(text));
}
LRESULT CALLBACK themeProc(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    switch(msg){
    case WM_ERASEBKGND:{
        RECT r{};GetClientRect(window,&r);
        FillRect(reinterpret_cast<HDC>(wp),&r,uiBrush());
        return 1;
    }
    case WM_CTLCOLORDLG:case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:case WM_CTLCOLORBTN:{
        auto dc=reinterpret_cast<HDC>(wp);
        SetTextColor(dc,IsWindowEnabled(reinterpret_cast<HWND>(lp))?uiForeground():RGB(130,130,130));
        SetBkColor(dc,uiBackground());
        return reinterpret_cast<LRESULT>(uiBrush());
    }
    case WM_NCDESTROY:RemoveWindowSubclass(window,themeProc,id);break;
    }
    return DefSubclassProc(window,msg,wp,lp);
}
void themeUtility(HWND window,bool regularFont=false){
    themeCaption(window);
    SetWindowSubclass(window,themeProc,1,0);
    EnumChildWindows(window,[](HWND child,LPARAM regular)->BOOL{
        wchar_t type[64]{};
        GetClassNameW(child,type,64);
        if(regular)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(gSmallFont),FALSE);
        const bool button=!_wcsicmp(type,L"Button");
        const auto style=GetWindowLongPtrW(child,GWL_STYLE)&BS_TYPEMASK;
        if(button&&(style==BS_AUTOCHECKBOX||style==BS_CHECKBOX||style==BS_AUTORADIOBUTTON||style==BS_GROUPBOX))
            SetWindowTheme(child,L"",L"");
        else if(button||!_wcsicmp(type,L"Edit")||!_wcsicmp(type,L"ListBox"))
            SetWindowTheme(child,gLightUi?L"Explorer":L"DarkMode_Explorer",nullptr);
        else if(!_wcsicmp(type,L"ComboBox")){
            // The closed box has its own dark theme class; the drop-down list is a separate window.
            SetWindowTheme(child,gLightUi?L"Explorer":L"DarkMode_CFD",nullptr);
            COMBOBOXINFO info{sizeof(info)};
            if(GetComboBoxInfo(child,&info)&&info.hwndList)
                SetWindowTheme(info.hwndList,gLightUi?L"Explorer":L"DarkMode_Explorer",nullptr);
        }
        return TRUE;
    },regularFont);
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME);
}
