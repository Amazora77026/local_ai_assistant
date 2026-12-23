#pragma once
#include <windows.h>
#include <string>
#include <nlohmann/json.hpp>

class Speech {
    HANDLE process{}, input{}, output{};
    static void close(HANDLE& handle) {
        if (handle) CloseHandle(handle);
        handle=nullptr;
    }
    void shutdown() {
        close(input);
        if (process && WaitForSingleObject(process, 150) == WAIT_TIMEOUT)
            TerminateProcess(process, 0);
        close(process);
        close(output);
    }
    bool start() {
        if (process && WaitForSingleObject(process,0)==WAIT_TIMEOUT) return true;
        shutdown();
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        HANDLE reader{},writer{};
        if (!CreatePipe(&reader,&input,&sa,65536) || !CreatePipe(&output,&writer,&sa,4096)) {
            close(reader); close(writer); shutdown(); return false;
        }
        SetHandleInformation(input,HANDLE_FLAG_INHERIT,0);
        SetHandleInformation(output,HANDLE_FLAG_INHERIT,0);
        STARTUPINFOW si{};
        si.cb=sizeof(si);
        si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdInput=reader;
        si.hStdOutput=writer;
        si.hStdError=writer;
        PROCESS_INFORMATION info{};
        wchar_t cmd[]=L"\"build\\tts-env\\Scripts\\python.exe\" -I -u src\\voice\\silero.py";
        BOOL ok=CreateProcessW(L"build\\tts-env\\Scripts\\python.exe",cmd,nullptr,nullptr,TRUE,
            CREATE_NO_WINDOW,nullptr,nullptr,&si,&info);
        close(reader); close(writer);
        if (!ok) { shutdown(); return false; }
        CloseHandle(info.hThread);
        process=info.hProcess;
        return true;
    }
    bool send(const nlohmann::json& msg) {
        auto data=msg.dump()+"\n";
        DWORD n{};
        if (data.size()>32000 || !WriteFile(input,data.data(),DWORD(data.size()),&n,nullptr) || n!=data.size()) {
            shutdown(); return false;
        }
        return true;
    }
public:
    Speech()=default;
    Speech(const Speech&)=delete;
    ~Speech() { shutdown(); }
    bool say(const std::string& text) {
        return start() && send({{"text",text}});
    }
    void stop() {
        if (input) send(nlohmann::json::object());
    }
    bool failed() {
        if (!process) return false;
        if (WaitForSingleObject(process,0)!=WAIT_TIMEOUT) { shutdown(); return true; }
        DWORD available{},n{};
        char buffer[4096];
        if (PeekNamedPipe(output,nullptr,0,nullptr,&available,nullptr) && available &&
            ReadFile(output,buffer,sizeof(buffer),&n,nullptr))
            return std::string(buffer,n).find("error")!=std::string::npos;
        return false;
    }
};
