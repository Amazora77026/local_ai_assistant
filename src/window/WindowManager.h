#pragma once
#include <windows.h>
#include <functional>
#include "agent/Tool.h"
#include <string>
#include <vector>

namespace WindowManager {
struct Target {
    HWND window, edit;
    DWORD pid;
    std::wstring title;
    bool minimized;
};

ToolResult withEditor(bool notepad, const std::string& purpose,
                      const std::function<ToolResult(const Target&)>& action);
Target inspect(HWND window);
std::vector<Target> list(const std::string& filter = {});
std::string label(const Target& target);
}
