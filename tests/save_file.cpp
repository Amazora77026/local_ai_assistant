// From a VS Developer Command Prompt at the repository root:
// cl /std:c++20 /utf-8 /EHsc /Isrc /Ithird_party\nlohmann_json /Fobuild\ /Febuild\save_test.exe tests\save_file.cpp src\window\WindowManager.cpp src\agent\ToolRegistry.cpp user32.lib shell32.lib ole32.lib uuid.lib
#include "tools/SaveFileTool.cpp"
#include <cassert>
#include <fstream>
#include <iostream>

int main() {
    SaveFileTool tool;
    for (auto bad : {L"../x",L"..\\x",L"NUL.py",L"com1.txt",L"a:b",L"test.",L""})
        assert(!validName(bad));
    std::string request="сохрани эту программу из блокнота на рабочий стол под названием hello.py";
    auto call=tool.match(request,request,false);
    assert(call.args.at("filename")=="hello.py");
    assert(tool.execute(call.args,{true,true,request}).ok);
    assert(!tool.execute(call.args,{false,false,request}).ok);

    // Isolated editor outside the visible desktop. Do not enumerate user windows.
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"Test",
        WS_POPUP|WS_VISIBLE,-30000,-30000,100,100,nullptr,nullptr,nullptr,nullptr);
    HWND edit=CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_MULTILINE,
        0,0,100,100,window,nullptr,nullptr,nullptr);
    auto target=WindowManager::inspect(window);
    assert(edit && target.edit==edit);
    auto path=fs::path("build")/(L"тест-"+std::to_wstring(GetCurrentProcessId())+L".py");
    assert(!fs::exists(path));
    assert(!saveCopy(target,path).ok && !fs::exists(path));
    SetWindowTextW(edit,L"# тест\r\nprint('Привет, мир!')\r\n");
    assert(saveCopy(target,path).ok);
    SetWindowTextW(edit,L"changed");
    assert(!saveCopy(target,path).ok);
    std::ifstream file(path,std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(file),{}};
    assert(bytes=="# тест\r\nprint('Привет, мир!')\r\n");
    file.close();
    fs::remove(path);
    DestroyWindow(window);
    std::cout<<"PASS save_file\n";
}
