#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace WindowManager {
struct Target {
    HWND window, edit;
    DWORD pid;
    std::wstring title;
    bool minimized;
};

Target inspect(HWND window);
std::vector<Target> list(const std::string& filter = {});
std::string label(const Target& target);
}
