// Modal editors owned by the selection window. Stage identities survive library reordering.
namespace play_editor {
using bms::course::Course;
constexpr int search=101, library=102, stages=103, nameBox=104, slots=105, save=106, load=107,
    removeStage=108, addStage=109, threshold=110, ruleBase=120;
struct Editor {
    bool course{};
    Course draft;
    HWND dialog{};
    int dragSource{}, dragRow{};
    HWND item(int id) const { return GetDlgItem(dialog,id); }
    std::wstring value(int id) const {
        wchar_t buffer[128]{};
        GetDlgItemTextW(dialog,id,buffer,128);
        return buffer;
    }
    HWND control(int id,const wchar_t* type,const std::wstring& text,int x,int y,int w,int h,DWORD style=0) {
        const bool ours=type==std::wstring_view(L"STATIC")||type==std::wstring_view(L"BUTTON"); // not what the user typed
        auto child=CreateWindowExW(0,type,(ours?uiText(text):text).c_str(),WS_CHILD|WS_VISIBLE|style,x,y,w,h,dialog,
            reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(gFont),TRUE);
        return child;
    }
    void button(int id,const wchar_t* text,int x,int y,int w) {
        control(id,L"BUTTON",text,x,y,w,32,WS_TABSTOP|BS_PUSHBUTTON);
    }
    void warn(const wchar_t* text) const { uiMessageBox(dialog,text,L"Soluthm",MB_ICONINFORMATION); }
    void rules() {
        control(0,L"STATIC",L"FAST / SLOW 추가 표시 기준 (ms)",18,20,310,24);
        auto edit=control(threshold,L"EDIT",std::to_wstring(gTimingThresholdMs),330,18,70,26,WS_BORDER|WS_TABSTOP|ES_NUMBER);
        SendMessageW(edit,EM_SETLIMITTEXT,3,0);
        control(0,L"STATIC",L"0은 추가 표시 끔. 1~500ms 이상이면 판정 범위 안에서도 표시합니다.\n표시 설정이 ‘없음’이면 항상 숨깁니다.",18,56,470,54);
        control(0,L"STATIC",L"리플레이 자동 저장 · 수동 슬롯의 기존 파일을 덮어씁니다.",18,122,470,26);
        for(int i=0;i<4;++i){
            control(0,L"STATIC",uiFormat(L"슬롯 {0}",i+1),18,164+42*i,94,26);
            auto combo=control(ruleBase+i,L"COMBOBOX",L"",114,160+42*i,350,250,CBS_DROPDOWNLIST|WS_TABSTOP);
            for(auto label:{L"끔",L"EX SCORE 갱신",L"클리어 램프 갱신",L"BP 감소",L"MAX COMBO 갱신",L"하나라도 갱신",L"항상"})
                SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(uiText(label).c_str()));
            SendMessageW(combo,CB_SETCURSEL,gReplayRules[i],0);
        }
        button(IDOK,L"적용",250,338,100);
        button(IDCANCEL,L"취소",358,338,124);
    }
    std::wstring title(int i) const {
        if(i<0||i>=int(gCharts.size()))return uiText(L"[누락된 채보]");
        const auto& c=gCharts[i];
        return L"["+c.playLevel+L"] "+c.title+L" "+c.subtitle+L" / "+c.artist+L"  "+c.path.filename().wstring();
    }
    void refreshLibrary() {
        const auto word=bms::toLower(value(search));
        auto box=item(library);
        SendMessageW(box,WM_SETREDRAW,FALSE,0);
        SendMessageW(box,LB_RESETCONTENT,0,0);
        int count=0;
        for(int i=0;i<int(gCharts.size())&&count<500;++i){
            const auto& c=gCharts[i];
            if(!c.playable||(c.md5.empty()&&c.sha256.empty()))continue;
            auto text=title(i);
            if(!word.empty()&&bms::toLower(text).find(word)==std::wstring::npos)continue;
            const auto row=SendMessageW(box,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
            if(row>=0)SendMessageW(box,LB_SETITEMDATA,row,i);
            ++count;
        }
        SendMessageW(box,WM_SETREDRAW,TRUE,0);
        InvalidateRect(box,nullptr,TRUE);
    }
    void refreshStages(int selected=-1) {
        auto box=item(stages);
        SendMessageW(box,LB_RESETCONTENT,0,0);
        int n=0;
        for(const auto& stage:draft.stages){
            auto line=std::to_wstring(++n)+L". "+title(gCourseLibrary.find(stage));
            SendMessageW(box,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line.c_str()));
        }
        SendMessageW(box,LB_SETCURSEL,selected,0);
    }
    void insert(int source,int row,int pos) {
        if(row<0)return;
        auto& list=draft.stages;
        if(source==library){
            if(list.size()>=32){warn(L"최대 32곡까지 추가할 수 있습니다.");return;}
            const int i=int(SendMessageW(item(library),LB_GETITEMDATA,row,0));
            if(i<0||i>=int(gCharts.size()))return;
            list.insert(list.begin()+pos,{gCharts[i].md5,gCharts[i].sha256});
        }else if(row<int(list.size())){
            auto stage=list[row];
            list.erase(list.begin()+row);
            pos=std::min(pos,int(list.size()));
            list.insert(list.begin()+pos,std::move(stage));
        }
        refreshStages(pos);
    }
    void storage(bool writing) {
        const auto file=courseRecordFile().parent_path()/L"custom-courses.ini";
        const auto key=std::to_wstring(1+int(SendMessageW(item(slots),CB_GETCURSEL,0,0)));
        wchar_t data[4096]{};
        const auto length=GetPrivateProfileStringW(L"Courses",key.c_str(),L"",data,4096,file.c_str());
        if(writing){
            if(length&&uiMessageBox(dialog,L"선택한 코스를 덮어쓸까요?",L"Soluthm",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
            // Store a single value, preserving Unicode names even in ANSI profile files.
            std::wstring line;
            for(wchar_t ch:draft.name){
                for(int shift:{12,8,4,0})line+=L"0123456789abcdef"[(ch>>shift)&15];
            }
            for(const auto& stage:draft.stages)line+=L"|"+stage.md5+L","+stage.sha256;
            if(!WritePrivateProfileStringW(L"Courses",key.c_str(),line.c_str(),file.c_str()))warn(L"저장 실패");
            else warn(L"코스를 저장했습니다.");
            return;
        }
        if(!length){warn(L"빈 슬롯입니다.");return;}
        Course result;
        std::wstring line(data);
        size_t at=line.find(L'|');
        if(at>4*60||at%4||!at||length==4095){warn(L"코스 파일 오류");return;}
        for(size_t i=0;i<at;i+=4)result.name+=wchar_t(wcstoul(line.substr(i,4).c_str(),nullptr,16));
        while(at!=std::wstring::npos){
            auto next=line.find(L'|',at+1);
            auto hashes=line.substr(at+1,next-at-1);
            const auto comma=hashes.find(L',');
            if(comma==std::wstring::npos||hashes.size()>97||result.stages.size()>=32){warn(L"코스 파일 오류");return;}
            result.stages.push_back({hashes.substr(0,comma),hashes.substr(comma+1)});
            at=next;
        }
        draft=std::move(result);
        SetDlgItemTextW(dialog,nameBox,draft.name.c_str());
        refreshStages();
    }
};

LRESULT CALLBACK listProc(HWND box,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref) {
    auto& ed=*reinterpret_cast<Editor*>(ref);
    if(msg==WM_LBUTTONDOWN){
        const auto hit=SendMessageW(box,LB_ITEMFROMPOINT,0,l);
        if(!HIWORD(hit)&&LOWORD(hit)<SendMessageW(box,LB_GETCOUNT,0,0)){
            ed.dragSource=GetDlgCtrlID(box);
            ed.dragRow=LOWORD(hit);
            SetFocus(box);
            SendMessageW(box,LB_SETCURSEL,ed.dragRow,0);
            SetCapture(ed.dialog);
            return 0;
        }
    }
    return DefSubclassProc(box,msg,w,l);
}

void courseControls(Editor& ed) {
    ed.control(0,L"STATIC",L"채보 검색 · 제목, 아티스트, 파일명 (최대 500개)",16,16,390,25);
    ed.control(0,L"STATIC",L"코스 이름",424,16,360,25);
    for(int id:{search,nameBox}){
        auto edit=ed.control(id,L"EDIT",L"",id==search?16:424,44,388,28,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL);
        SendMessageW(edit,EM_SETLIMITTEXT,id==search?100:60,0);
    }
    for(int id:{library,stages}){
        auto box=ed.control(id,L"LISTBOX",L"",id==library?16:424,84,388,314,
            WS_BORDER|WS_VSCROLL|WS_HSCROLL|WS_TABSTOP|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT);
        SendMessageW(box,LB_SETHORIZONTALEXTENT,1600,0);
        SetWindowSubclass(box,listProc,1,reinterpret_cast<DWORD_PTR>(&ed));
    }
    ed.control(0,L"STATIC",L"오른쪽으로 드래그해 추가하고 코스 안에서 끌어 순서를 바꾸세요.",16,413,550,26);
    ed.button(addStage,L"추가 →",606,408,100);
    ed.button(removeStage,L"제거",712,408,100);
    auto combo=ed.control(slots,L"COMBOBOX",L"",16,466,130,310,WS_TABSTOP|CBS_DROPDOWNLIST);
    for(int i=1;i<=10;++i)SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(uiFormat(L"코스 {0}",i).c_str()));
    SendMessageW(combo,CB_SETCURSEL,0,0);
    ed.button(load,L"불러오기",154,464,114);
    ed.button(save,L"저장",276,464,100);
    ed.button(IDOK,L"코스 시작",572,464,134);
    ed.button(IDCANCEL,L"닫기",712,464,100);
    ed.refreshLibrary();
}

INT_PTR CALLBACK dialogProc(HWND dialog,UINT msg,WPARAM w,LPARAM l) {
    if(msg==WM_INITDIALOG){
        auto& ed=*reinterpret_cast<Editor*>(l);
        ed.dialog=dialog;
        SetWindowLongPtrW(dialog,DWLP_USER,l);
        SetWindowTextW(dialog,uiText(ed.course?L"커스텀 코스 제작":L"판정 · 리플레이 자동 저장").c_str());
        RECT r{0,0,ed.course?830:490,ed.course?514:390};
        AdjustWindowRect(&r,DWORD(GetWindowLongPtrW(dialog,GWL_STYLE)),FALSE);
        SetWindowPos(dialog,nullptr,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER);
        if(ed.course)courseControls(ed);else ed.rules();
        themeUtility(dialog);
        return TRUE;
    }
    auto ptr=reinterpret_cast<Editor*>(GetWindowLongPtrW(dialog,DWLP_USER));
    if(!ptr)return FALSE;
    auto& ed=*ptr;
    if(msg==WM_LBUTTONUP&&GetCapture()==dialog){
        ReleaseCapture();
        POINT p{short(LOWORD(l)),short(HIWORD(l))};
        auto box=ed.item(stages);
        MapWindowPoints(dialog,box,&p,1);
        RECT rect{};
        GetClientRect(box,&rect);
        if(PtInRect(&rect,p)){
            int pos=int(ed.draft.stages.size());
            if(pos){
                const int row=LOWORD(SendMessageW(box,LB_ITEMFROMPOINT,0,MAKELPARAM(p.x,p.y)));
                RECT bounds{};
                if(SendMessageW(box,LB_GETITEMRECT,row,reinterpret_cast<LPARAM>(&bounds))!=LB_ERR&&p.y<bounds.bottom)
                    pos=std::min(pos,row);
            }
            ed.insert(ed.dragSource,ed.dragRow,pos);
        }
        return TRUE;
    }
    if(msg!=WM_COMMAND)return FALSE;
    int id=LOWORD(w);
    if(id==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(!ed.course){
        if(id!=IDOK)return FALSE;
        BOOL valid{};
        const auto ms=GetDlgItemInt(dialog,threshold,&valid,FALSE);
        if(!valid||ms>500){ed.warn(L"0~500 사이의 값을 입력하세요.");return TRUE;}
        gTimingThresholdMs=int(ms);
        for(int i=0;i<4;++i)gReplayRules[i]=std::clamp(int(SendMessageW(ed.item(ruleBase+i),CB_GETCURSEL,0,0)),0,6);
        saveDisplaySettings();
        EndDialog(dialog,IDOK);
        return TRUE;
    }
    if(id==search&&HIWORD(w)==EN_CHANGE)ed.refreshLibrary();
    else if(id==load)ed.storage(false);
    else if(id==addStage||(id==library&&HIWORD(w)==LBN_DBLCLK))
        ed.insert(library,int(SendMessageW(ed.item(library),LB_GETCURSEL,0,0)),int(ed.draft.stages.size()));
    else if(id==removeStage){
        int row=int(SendMessageW(ed.item(stages),LB_GETCURSEL,0,0));
        if(row>=0&&row<int(ed.draft.stages.size())){
            ed.draft.stages.erase(ed.draft.stages.begin()+row);
            ed.refreshStages(std::min(row,int(ed.draft.stages.size())-1));
        }
    }else if(id==save||id==IDOK){
        ed.draft.name=bms::course::detail::cleanText(ed.value(nameBox));
        if(ed.draft.name.empty()||ed.draft.stages.empty())ed.warn(L"코스 이름을 입력하고 채보를 추가하세요.");
        else if(id==save)ed.storage(true);
        else if(bms::course::ownedStages(bms::course::resolve(ed.draft,gCourseLibrary))!=ed.draft.stages.size())
            ed.warn(L"누락된 채보를 교체하세요.");
        else EndDialog(dialog,IDOK);
    }else return FALSE;
    return TRUE;
}
}

void openPlayEditor(bool course) {
    play_editor::Editor ed;
    ed.course=course;
    struct alignas(4) Template { DLGTEMPLATE dialog; WORD menu, windowClass, title; } form{};
    form.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    form.dialog.cx=course?420:250;
    form.dialog.cy=course?260:195;
    const auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&form.dialog,gWindow,
        play_editor::dialogProc,reinterpret_cast<LPARAM>(&ed));
    if(result==IDOK&&course)startResolvedCourse(&ed.draft);
    if(result==-1)setStatus(L"편집 창을 열 수 없습니다.");
}
