#include "voice/Speech.h"
#include <filesystem>
#include "Session.h"
#include "ConsoleInput.h"
#include "tools/AppCatalog.h"
#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>
#include <atomic>
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <iomanip>

namespace {
enum Control { Chat=101, Input, Send, Mic, Tools, Apps, Windows, Reset, Preview, Cancel, Route, Speak, Silence };
enum class State { Loading, Idle, Busy, Recording, Question, Failed };
enum class Event { Ready, Recording, Processing, Transcript, Draft, Question, Answer, Notice, Error, Fatal, Done, Quit };
constexpr UINT Update = WM_APP+1;
constexpr COLORREF ink = RGB(27,40,58), muted = RGB(85,103,123), teal = RGB(0,105,97),
    bg = RGB(241,245,249), white = RGB(255,255,255), rose = RGB(181,39,57);

std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);
    std::wstring out(n,0);
    if (n) MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),out.data(),n);
    return out;
}
std::string readText(HWND edit) {
    std::wstring w(GetWindowTextLengthW(edit)+1,0);
    int n = GetWindowTextW(edit,w.data(),int(w.size()));
    int size = WideCharToMultiByte(CP_UTF8,0,w.data(),n,nullptr,0,nullptr,nullptr);
    std::string s(size,0);
    if (size) WideCharToMultiByte(CP_UTF8,0,w.data(),n,s.data(),size,nullptr,nullptr);
    return s;
}

struct Desktop {
    HWND win{}, chat{}, edit{};
    HFONT normal{}, bold{}, title{};
    HBRUSH paper = CreateSolidBrush(white), background = CreateSolidBrush(bg);
    int dpi=96;
    State state = State::Loading;
    std::wstring status = L"Загрузка модели…";
    ULONGLONG started{}, voiceEnd{};
    std::wstring voiceTime;
    Speech speech;
    bool speaking=true;
    bool dry = false, preview = false;
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::atomic<bool> closing{false};
    std::mutex lock;
    std::condition_variable cv;
    std::string pending;
    bool available=false, review=false;
    std::thread worker;
    std::ostringstream log;
    ~Desktop() {
        if (worker.joinable()) worker.join();
        CloseHandle(stop);
        for (auto f : {normal,bold,title}) DeleteObject(f);
        DeleteObject(paper);
        DeleteObject(background);
    }
    int px(int v) const { return MulDiv(v,dpi,96); }
    HWND item(int id) { return GetDlgItem(win,id); }

    // Synchronous delivery keeps the string alive. The UI thread never waits
    // for the worker while the window is alive.
    void emit(Event type, const std::string& s = {}) {
        SendMessageW(win, Update, WPARAM(type), reinterpret_cast<LPARAM>(&s));
    }
    bool receive(std::string& s, bool& check) {
        std::unique_lock guard(lock);
        cv.wait(guard,[&]{return available || closing.load();});
        if (closing) return false;
        s = std::move(pending);
        check = review;
        available = false;
        return true;
    }
    void submit(std::string text) {
        {
            std::lock_guard guard(lock);
            pending = std::move(text);
            review = preview;
            available = true;
        }
        cv.notify_one();
    }
    bool prompt(std::string& answer, const VoiceInput& voice) {
        if (closing) return false;
        auto question = log.str();
        while (question.starts_with("[") && question.find('\n') != std::string::npos)
            question.erase(0,question.find('\n')+1);
        log.str("");
        log.clear();
        emit(Event::Question,question);
        bool ignored;
        while (receive(answer,ignored)) {
            if (answer!="/voice") return true;
            try {
                auto phrase=voice.transcribe("",stop,[this](bool on) {
                    emit(on ? Event::Recording : Event::Processing);
                });
                if (closing) return false;
                emit(Event::Transcript,phrase);
                auto w=wide(phrase);
                w.erase(0,w.find_first_not_of(L" \t"));
                CharLowerBuffW(w.data(),DWORD(w.size()));
                w.erase(w.find_last_not_of(L" .!?,")+1);
                if (w==L"отмена" || w==L"отменить") return false;
                if (w==L"в пустой" || w==L"пустой" || w==L"пустое" || w==L"в пустое") {
                    answer="пустой";
                    return true;
                }
                std::replace(w.begin(),w.end(),L'ё',L'е');
                for (std::wstring prefix : {L"во ",L"в ",L"окно ",L"номер "})
                    if (w.starts_with(prefix)) w.erase(0,prefix.size());
                if (w.ends_with(L" окно")) w.resize(w.size()-5);
                static const std::wstring words[][5]={
                    {L"один",L"первый",L"первое",L"первая",L"первую"},{L"два",L"второй",L"второе",L"вторая",L"вторую"},
                    {L"три",L"третий",L"третье",L"третья",L"третью"},{L"четыре",L"четвертый",L"четвертое",L"четвертая",L"четвертую"},
                    {L"пять",L"пятый",L"пятое",L"пятая",L"пятую"},{L"шесть",L"шестой",L"шестое",L"шестая",L"шестую"},
                    {L"семь",L"седьмой",L"седьмое",L"седьмая",L"седьмую"},{L"восемь",L"восьмой",L"восьмое",L"восьмая",L"восьмую"},
                    {L"девять",L"девятый",L"девятое",L"девятая",L"девятую"},{L"десять",L"десятый",L"десятое",L"десятая",L"десятую"}};
                for (size_t i=0;i<std::size(words);++i)
                    for (const auto& word:words[i]) if (word==w) w=std::to_wstring(i+1);
                if (!w.empty() && w.size()<6 && w.find_first_not_of(L"0123456789")==std::wstring::npos) {
                    answer=std::to_string(std::stoul(w));
                    return true;
                }
                emit(Event::Error,"Не понял номер. Повторите или нажмите «Отмена».");
            } catch (const std::exception& ex) { emit(Event::Error,ex.what()); }
            emit(Event::Question,question);
        }
        return false;
    }
    void handle(Session& session, std::string input, bool check) {
        if (input == "/reset") { session.loop->reset(); return; }
        if (input == "/tools") {
            std::string text;
            for (const auto& id : session.tools.names())
                text += id + "   " + session.tools.find(id)->description() + "\n";
            emit(Event::Notice,text);
            return;
        }
        if (input == "/apps" || input.starts_with("/apps ")) {
            emit(Event::Notice,AppCatalog::list(input.size()>5 ? input.substr(6) : ""));
            return;
        }
        if (input == "/windows" || input.starts_with("/windows ")) {
            emit(Event::Notice,session.windows(input.size()>8 ? input.substr(9) : ""));
            return;
        }
        if (input.starts_with("/route ")) {
            emit(Event::Notice,session.router->route(input.substr(7)).describe());
            return;
        }
        if (input == "/voice" || input.starts_with("/voice ")) {
            auto path = input.size()>7 ? input.substr(7) : "";
            if (path.size()>=2 && path.front()=='"' && path.back()=='"') path=path.substr(1,path.size()-2);
            input = session.voice.transcribe(path,stop,[this](bool recording) {
                emit(recording ? Event::Recording : Event::Processing);
            });
            if (closing) return;
            if (check) { emit(Event::Draft,input); return; }
            emit(Event::Transcript,input);
        }
        log.str("");
        log.clear();
        if (!closing) emit(Event::Answer,session.loop->run(input,session.prompt));
    }
    void run() {
        auto previous = std::cout.rdbuf(log.rdbuf());
        try {
            AgentConfig agent;
            agent.dry_run = dry;
            Session session(agent);
            interactiveInput = [&](std::string& answer){return prompt(answer,session.voice);};
            emit(Event::Ready);
            bool check;
            std::string input;
            while (receive(input,check)) {
                try { handle(session,input,check); }
                catch (const std::exception& e) { emit(Event::Error,e.what()); }
                emit(Event::Done);
            }
        } catch (const std::exception& e) { emit(Event::Fatal,e.what()); }
        interactiveInput = {};
        std::cout.rdbuf(previous);
        emit(Event::Quit);
    }

    void append(const wchar_t* label, const std::string& text, COLORREF color) {
        auto write = [&](const std::wstring& str, bool heading, COLORREF fg) {
            CHARFORMAT2W fmt{};
            fmt.cbSize=sizeof(fmt);
            fmt.dwMask=CFM_COLOR|CFM_BOLD|CFM_SIZE|CFM_FACE;
            fmt.dwEffects=heading ? CFE_BOLD : 0;
            fmt.yHeight=heading ? 185 : 225;
            fmt.crTextColor=fg;
            wcscpy_s(fmt.szFaceName,L"Segoe UI");
            SendMessageW(chat,EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&fmt));
            SendMessageW(chat,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(str.c_str()));
        };
        SendMessageW(chat,EM_SETSEL,-1,-1);
        write(std::wstring(label)+L"\r",true,color);
        auto body=wide(text);
        while (!body.empty() && (body.back()==L'\n'||body.back()==L'\r')) body.pop_back();
        write(body+L"\r\r",false,ink);
        SendMessageW(chat,WM_VSCROLL,SB_BOTTOM,0);
    }

    void set(State next, const wchar_t* line) {
        state=next;
        status=line;
        bool idle=next==State::Idle, ask=next==State::Question, rec=next==State::Recording;
        for (int id : {Tools,Apps,Windows,Reset,Preview,Route}) EnableWindow(item(id),idle);
        EnableWindow(item(Mic),idle||rec||ask);
        EnableWindow(edit,idle||ask);
        EnableWindow(item(Send),idle||ask);
        ShowWindow(item(Cancel),ask?SW_SHOW:SW_HIDE);
        ShowWindow(item(Mic),SW_SHOW);
        SetWindowTextW(item(Mic),rec ? L"Стоп" : L"Запись");
        SetWindowTextW(item(Send),ask ? L"Ответить" : L"Отправить");
        SendMessageW(edit,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(ask ? L"Введите номер или ответ…" : L"Сообщение или команда…"));
        if (idle||ask) SetFocus(edit);
        InvalidateRect(win,nullptr,FALSE);
    }
    bool ended=false;
    void update(Event e, const std::string& text) {
        if (e==Event::Quit) {
            ended=true;
            if (closing) DestroyWindow(win);
            return;
        }
        if (closing) return;
        if (e==Event::Draft || e==Event::Transcript) {
            std::wostringstream t;
            t << std::fixed << std::setprecision(2) << (GetTickCount64()-voiceEnd)/1000.0 << L" с";
            voiceTime=t.str();
        }
        switch(e) {
        case Event::Ready:
            append(L"АССИСТЕНТ","Напишите сообщение или нажмите «Запись». После «Стоп» я сразу обработаю фразу. Чтобы сначала проверить текст, переключите «Автоотправку» слева.",teal);
            set(State::Idle,L"Готов"); break;
        case Event::Recording:
            started=GetTickCount64();
            set(State::Recording,L"Идёт запись"); SetTimer(win,1,200,nullptr); break;
        case Event::Processing:
            if (!voiceEnd) voiceEnd=GetTickCount64();
            KillTimer(win,1);
            set(State::Busy,L"Распознаю речь…"); break;
        case Event::Transcript:
            append((L"ВЫ  /  ГОЛОС  •  " + voiceTime).c_str(),text,muted); set(State::Busy,L"Обрабатываю…"); break;
        case Event::Draft:
            append(L"ГОЛОС", "Текст в поле ввода. Проверьте и отправьте. Распознавание: " + std::to_string(GetTickCount64()-voiceEnd) + " мс.",teal);
            draft=text;
            SetWindowTextW(edit,wide(text).c_str());
            SendMessageW(edit,EM_SETSEL,-1,-1);
            break;
        case Event::Question:
            SetWindowTextW(edit,L"");
            if (speaking && !dry) {
                auto prompt = text.substr(text.find_last_of('\n') + 1);
                if (prompt.starts_with("Номер окна")) prompt=text.substr(0,text.find_last_of('\n')+1)+
                    (prompt.starts_with("Номер окна для сохранения") ? "Из какого окна сохранить текст? Назовите номер." :
                                                                  "В какое окно добавить текст? Назовите номер.");
                else if (prompt.starts_with("Номер калькулятора")) prompt="Какой калькулятор выбрать? Укажите номер.";
                else if (prompt.starts_with("Номер для запуска")) prompt="Какое приложение открыть? Укажите номер.";
                speech.say(prompt);
            }
            append(L"УТОЧНЕНИЕ",text,teal); set(State::Question,L"Жду ответа"); break;
        case Event::Answer:
            append(L"АССИСТЕНТ",text,teal);
            if (speaking && !dry && !text.empty() && !speech.say(text))
                append(L"ГОЛОС","Не удалось запустить Silero. Проверьте окружение build/tts-env.",rose);
            break;
        case Event::Notice: append(L"СПРАВКА",text,muted); break;
        case Event::Fatal: set(State::Failed,L"Ошибка запуска"); [[fallthrough]];
        case Event::Error: append(L"ОШИБКА",text,rose); break;
        case Event::Done:
            if (state==State::Busy && !draft.empty() && !GetWindowTextLengthW(edit)) SetWindowTextW(edit,wide(draft).c_str());
            KillTimer(win,1); set(State::Idle,L"Готов"); break;
        default: break;
        }
    }

    std::string draft;
    void action(int id) {
        if (id==Silence) { speech.stop(); return; }
        if (id==Speak) {
            speaking=!speaking;
            if (!speaking) speech.stop();
            SetWindowTextW(item(Speak),speaking?L"Озвучка вкл.":L"Озвучка выкл.");
            InvalidateRect(item(Speak),nullptr,TRUE);
            return;
        }
        if (id==Mic && state==State::Recording) {
            KillTimer(win,1);
            set(State::Busy,L"Завершаю запись…");
            voiceEnd=GetTickCount64();
            SetEvent(stop);
            return;
        }
        bool ask=state==State::Question;
        if (state!=State::Idle && !(ask && (id==Send || id==Cancel || id==Mic))) return;
        if (id==Preview) {
            preview=!preview;
            SetWindowTextW(item(Preview),preview?L"Сначала в поле":L"Автоотправка");
            status=preview?L"Сначала проверьте текст":L"Отправка после остановки";
            InvalidateRect(win,nullptr,FALSE);
            InvalidateRect(item(Preview),nullptr,TRUE);
            return;
        }
        std::string input;
        switch(id) {
        case Route:
            input=readText(edit);
            if (input.empty()) {
                append(L"ПРОВЕРКА КОМАНДЫ","Введите запрос в поле и нажмите «Проверить». Ассистент покажет выбранный инструмент без выполнения.",muted);
                SetFocus(edit);
                return;
            }
            input="/route " + input;
            break;
        case Tools: input="/tools"; break;
        case Apps: input="/apps"; break;
        case Windows: input="/windows"; break;
        case Reset: input="/reset"; break;
        case Mic: input="/voice"; break;
        case Cancel: break;
        case Send:
            input=readText(edit);
            if (!ask && input.find_first_not_of(" \t\r\n")==std::string::npos) return;
            SetWindowTextW(edit,L"");
            break;
        default: return;
        }
        if (!ask && (input=="/exit" || input=="\\exit")) { SendMessageW(win,WM_CLOSE,0,0); return; }
        if (!ask && input=="/reset") {
            SetWindowTextW(chat,L"");
            SetWindowTextW(edit,L"");
            append(L"АССИСТЕНТ","Начат новый чат.",teal);
        } else if (id==Send && !input.empty() && !input.starts_with("/voice")) append(L"ВЫ",input,muted);
        if (ask && id==Mic) { ResetEvent(stop); voiceEnd=0; }
        if (!ask) {
            draft=readText(edit);
            if (input=="/voice" || input.starts_with("/voice ")) {
                if (preview && !draft.empty()) {
                    append(L"ЧЕРНОВИК","Отправьте или очистите текст перед записью.",muted);
                    return;
                }
                voiceEnd=input=="/voice" ? 0 : GetTickCount64();
                ResetEvent(stop);
            }
        }
        set(State::Busy,input=="/voice"?L"Включаю микрофон…":L"Обрабатываю…");
        speech.stop();
        submit(input);
    }

    static LRESULT CALLBACK editProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
        if (msg==WM_KEYDOWN && w==VK_RETURN) {
            SendMessageW(GetParent(hwnd),WM_COMMAND,Send,0);
            return 0;
        }
        if (msg==WM_CHAR && w==VK_RETURN) return 0;
        return DefSubclassProc(hwnd,msg,w,l);
    }

    void create() {
        dpi=GetDpiForWindow(win);
        auto font=[&](int size,int weight) {
            return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        };
        normal=font(16,400); bold=font(15,600); title=font(24,600);
        auto child=[&](int id,const wchar_t* cls,const wchar_t* text,DWORD style) {
            HWND h=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,
                0,0,0,0,win,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(normal),FALSE);
            return h;
        };
        chat=child(Chat,MSFTEDIT_CLASS,L"",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL);
        SendMessageW(chat,EM_SETBKGNDCOLOR,0,white);
        SendMessageW(chat,EM_EXLIMITTEXT,0,8000000);
        edit=child(Input,L"EDIT",L"",ES_AUTOHSCROLL);
        SetWindowSubclass(edit,editProc,1,0);
        child(Mic,L"BUTTON",L"Запись",BS_OWNERDRAW);
        child(Send,L"BUTTON",L"Отправить",BS_OWNERDRAW);
        child(Tools,L"BUTTON",L"Инструменты",BS_OWNERDRAW);
        child(Apps,L"BUTTON",L"Приложения",BS_OWNERDRAW);
        child(Windows,L"BUTTON",L"Окна",BS_OWNERDRAW);
        child(Route,L"BUTTON",L"Проверить",BS_OWNERDRAW);
        child(Reset,L"BUTTON",L"+   Новый чат",BS_OWNERDRAW);
        child(Speak,L"BUTTON",L"Озвучка вкл.",BS_OWNERDRAW);
        child(Silence,L"BUTTON",L"Стоп",BS_OWNERDRAW);
        SetTimer(win,2,500,nullptr);
        child(Preview,L"BUTTON",L"Автоотправка",BS_OWNERDRAW);
        child(Cancel,L"BUTTON",L"Отмена",BS_OWNERDRAW);
        set(State::Loading,L"Загрузка модели…");
        worker=std::thread([this]{run();});
    }

    void layout(int width,int height) {
        auto move=[&](int id,int x,int y,int w,int h) { MoveWindow(item(id),x,y,w,h,TRUE); };
        for (int i=0;i<3;i++) move(Tools+i,px(16),px(180+50*i),px(176),px(42));
        move(Route,px(16),px(330),px(176),px(42));
        move(Reset,px(16),px(76),px(176),px(44));
        move(Speak,px(12),height-px(156),px(123),px(42));
        move(Silence,px(140),height-px(156),px(57),px(42));
        move(Preview,px(12),height-px(108),px(185),px(42));
        move(Chat,px(250),px(92),width-px(288),height-px(216));
        move(Input,px(249),height-px(68),width-px(519),px(27));
        move(Cancel,px(16),px(378),px(176),px(42));
        move(Mic,width-px(254),height-px(78),px(101),px(44));
        move(Send,width-px(144),height-px(78),px(114),px(44));
        InvalidateRect(win,nullptr,TRUE);
    }

    void box(HDC dc,RECT r,COLORREF color,int radius=12) {
        auto brush=CreateSolidBrush(color);
        auto old=SelectObject(dc,brush), pen=SelectObject(dc,GetStockObject(NULL_PEN));
        if (radius) RoundRect(dc,r.left,r.top,r.right,r.bottom,px(radius),px(radius));
        else FillRect(dc,&r,brush);
        SelectObject(dc,old); SelectObject(dc,pen); DeleteObject(brush);
    }
    void label(HDC dc,RECT r,const wchar_t* text,HFONT f,COLORREF color,UINT align=DT_LEFT) {
        auto old=SelectObject(dc,f);
        SetTextColor(dc,color); SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,text,-1,&r,align|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
        SelectObject(dc,old);
    }
    void button(DRAWITEMSTRUCT& b) {
        int id=b.CtlID;
        bool pressed=b.itemState&ODS_SELECTED, disabled=b.itemState&ODS_DISABLED;
        bool primary=id==Send || id==Reset;
        bool recording=id==Mic && state==State::Recording;
        RECT rect=b.rcItem;
        wchar_t text[80]{};
        GetWindowTextW(b.hwndItem,text,80);
        box(b.hDC,rect,bg,0);
        auto color=disabled?RGB(226,232,239):pressed?RGB(171,218,212):recording?rose:
            primary?teal:id==Mic?RGB(208,240,234):white;
        box(b.hDC,rect,color);
        COLORREF fg=disabled?muted:pressed?ink:(primary||recording)?white:id==Mic?teal:ink;
        if (id==Preview || id==Mic) {
            int cy=rect.bottom/2;
            box(b.hDC,{px(12),cy-px(6),px(24),cy+px(6)},id==Mic?fg:preview?RGB(199,210,222):teal,recording?2:12);
            rect.left+=px(31);
            label(b.hDC,rect,text,bold,fg);
        } else label(b.hDC,rect,text,bold,fg,DT_CENTER);
        if (b.itemState&ODS_FOCUS) { RECT focus=b.rcItem; InflateRect(&focus,-4,-4); DrawFocusRect(b.hDC,&focus); }
    }
    void paint() {
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(win,&ps);
        RECT r; GetClientRect(win,&r);
        int w=r.right,h=r.bottom;
        FillRect(dc,&r,background);
        box(dc,{px(224),px(69),w-px(20),h-px(103)},white,22);
        box(dc,{px(224),h-px(89),w-px(20),h-px(23)},white,22);
        int bars[]={12,24,34,18,9};
        for (int i=0;i<5;i++) {
            int x=20+i*6,y=37-bars[i]/2;
            box(dc,{px(x),px(y),px(x+4),px(y+bars[i])},teal,4);
        }
        label(dc,{px(60),0,px(218),px(73)},L"Ассистент",title,ink);
        label(dc,{px(25),px(137),px(200),px(177)},L"СПРАВКА",bold,muted);
        label(dc,{px(25),h-px(194),px(205),h-px(158)},L"ГОЛОС",bold,muted);
        label(dc,{px(23),h-px(63),px(208),h-px(29)},L"Whisper  •  до 30 с",normal,muted);
        label(dc,{px(232),0,px(455),px(70)},dry?L"Чат  /  Симуляция":L"Чат",title,ink);
        auto line=status;
        if (state==State::Recording) line+=L"   "+std::to_wstring((GetTickCount64()-started)/1000)+L" с";
        label(dc,{px(438),0,w-px(28),px(70)},line.c_str(),bold,state==State::Recording?rose:teal,DT_RIGHT);
        EndPaint(win,&ps);
    }

    static LRESULT CALLBACK proc(HWND window,UINT msg,WPARAM w,LPARAM l) {
        auto* self=reinterpret_cast<Desktop*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            self=static_cast<Desktop*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->win=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window,msg,w,l);
        switch(msg) {
        case WM_CREATE: self->create(); return 0;
        case WM_GETMINMAXINFO: reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={self->px(735),self->px(680)}; return 0;
        case WM_SIZE: if (w!=SIZE_MINIMIZED) self->layout(LOWORD(l),HIWORD(l)); return 0;
        case WM_PAINT: self->paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_DRAWITEM: self->button(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC:
            SetBkColor(reinterpret_cast<HDC>(w),white); SetTextColor(reinterpret_cast<HDC>(w),ink);
            return reinterpret_cast<LRESULT>(self->paper);
        case WM_COMMAND:
            if (HIWORD(w)==BN_CLICKED) self->action(LOWORD(w));
            return 0;
        case WM_TIMER: {
            if (w==2) {
                if (self->speech.failed()) self->append(L"ГОЛОС","Ошибка Silero. Проверьте модель и устройство вывода.",rose);
                return 0;
            }
            RECT area{0,0,30000,self->px(68)};
            InvalidateRect(window,&area,FALSE);
            return 0;
        }
        case Update: self->update(Event(w),*reinterpret_cast<const std::string*>(l)); return 0;
        case WM_CLOSE:
            self->speech.stop();
            if (self->ended) DestroyWindow(window);
            else {
                { std::lock_guard guard(self->lock); self->closing=true; }
                self->cv.notify_one();
                SetEvent(self->stop);
                self->set(State::Busy,L"Завершаю работу…");
            }
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(window,msg,w,l);
    }
};
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR command,int show) {
    SetProcessDPIAware();
    if (!LoadLibraryW(L"Msftedit.dll")) return 1;
    wchar_t executable[MAX_PATH]{};
    GetModuleFileNameW(nullptr,executable,MAX_PATH);
    auto root=std::filesystem::path(executable).parent_path().parent_path().parent_path().parent_path();
    if (std::filesystem::exists(root / "config/config.json")) std::filesystem::current_path(root);
    Desktop app;
    app.dry=std::wstring(command).find(L"--dry-run")!=std::wstring::npos;
    WNDCLASSW cls{};
    cls.lpfnWndProc=Desktop::proc;
    cls.hInstance=instance;
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.lpszClassName=L"LocalAssistantDesktop";
    RegisterClassW(&cls);
    HWND window=CreateWindowW(cls.lpszClassName,L"Локальный ассистент",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,MulDiv(980,GetDpiForSystem(),96),MulDiv(690,GetDpiForSystem(),96),
        nullptr,nullptr,instance,&app);
    if (!window) return 1;
    ShowWindow(window,show);
    MSG msg;
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_TAB) {
            SetFocus(GetNextDlgTabItem(window,GetFocus(),GetKeyState(VK_SHIFT)<0));
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
