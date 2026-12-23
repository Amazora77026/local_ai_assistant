// From a VS Developer Command Prompt at the repository root:
// cl /std:c++20 /utf-8 /EHsc /Isrc /Ithird_party\nlohmann_json /Fobuild\ /Febuild\save_test.exe tests\save_file.cpp src\window\NotepadSave.cpp src\window\WindowManager.cpp src\agent\ToolRegistry.cpp user32.lib shell32.lib ole32.lib uuid.lib
#include "tools/SaveFileTool.cpp"
#include <cassert>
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

    assert(call.args.at("folder")=="рабочий стол");
    for (auto phrase : {L"сохрани текущий файл",L"сохрани изменения",L"сохрани файл в блокноте"})
        assert(parseSave(phrase).args.at("current")==true);
    auto dest=parseSave(L"Сохрани программу из блокнота в папку «D:\\Мои проекты» как Hello.py.");
    assert(dest.args.at("folder")=="D:\\Мои проекты" && dest.args.at("filename")=="Hello.py");
    assert(parseSave(L"сохрани как D:\\Мои проекты\\Hello.py").args==dest.args);
    assert(parseSave(L"сохрани в документы под именем hello точка пай.").args.at("filename")=="hello.py");
    assert(parseSave(L"сохрани в загрузки").args.at("filename")=="");
    for (auto bad : {L"сохрани в документы как ../x.py",L"сохрани в папку .. как x.py",
                     L"сохрани в загрузки как NUL.txt",L"сохрани в папку D:\\Test как «foo.txt"})
        assert(!runSave(parseSave(bad).args,true).ok);
    std::cout<<"PASS save_file\n";
}
